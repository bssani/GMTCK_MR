#include "XRWheelPart.h"

#include "Components/BoxComponent.h"
#include "XRNetEase.h"
#include "XRPartGuide.h"

namespace { constexpr double LimitRearmDeg = 5; } // Trembling at the end is one hit

void FXRWheelMotion::Move(int32 Grip, const FVector& Point, bool bNewReference)
{
	if (bNewReference) { HandsChanged(); }
	double Delta;
	Trackers[Grip].MinRadiusCm = MinRadiusCm;
	if (Trackers[Grip].Step(Point, bNewReference, Delta)) { Sum += Delta; ++Count; Moving |= 1u << Grip; }
}

int32 FXRWheelMotion::Advance()
{
	// Two hands: what both do together. A hand that only waits (opening, lost) does not hold the other back
	// Also when one of them only pauses: the other must not make up for its travel past an end
	if (Count > 0 && Moving != MovedBefore) { HandsChanged(); MovedBefore = Moving; }
	if (Count > 0) { HandAngle += Sum / Count; Angle = FMath::Clamp(HandAngle, -Max, Max); }
	Sum = 0;
	Count = 0;
	Moving = 0;
	if (AtEnd != 0 && AtEnd * Angle < Max - LimitRearmDeg) { AtEnd = 0; }
	const int32 End = Angle >= Max ? 1 : Angle <= -Max ? -1 : 0;
	if (End == 0 || End == AtEnd) { return 0; }
	AtEnd = End;
	return End;
}

AXRWheelPart::AXRWheelPart()
{
	MaxHands = 2;
	Grab.bPinch = false; // Closing on a lever next to the rim must not take the wheel
	GrabBox->SetBoxExtent(FVector(18.5f, 1.5f, 18.5f));
	GrabBox->SetRelativeRotation(FQuat::FindBetweenNormals(FVector::YAxisVector, FVector::ZAxisVector));
}

void AXRWheelPart::Configure()
{
	Motion = FXRWheelMotion();
	Motion.Max = FMath::Max(MaxAngle, 1.f);
	Motion.MinRadiusCm = FMath::Max(OuterRadius() * 0.3, 1.0);
}

double AXRWheelPart::OuterRadius() const { return GrabBox->GetScaledBoxExtent().GetAbs().X; }

double AXRWheelPart::ReachDistance(const FXRHandSample& Hand, EXRGrab Kind) const
{
	if (!Grab.Allows(Kind)) { return MAX_dbl; }
	const FVector Local = FTransform(GrabBox->GetComponentQuat(), GrabBox->GetComponentLocation()).InverseTransformPositionNoScale(FXRHandGrab::Point(Hand, Kind));
	const double Across = FMath::Abs(FMath::Sqrt(Local.X * Local.X + Local.Z * Local.Z) - RimRadius()) - RimWidthCm * 0.5;
	const double Along = FMath::Abs(Local.Y) - GrabBox->GetScaledBoxExtent().GetAbs().Y;
	const double Out = FVector2D(FMath::Max(Across, 0.0), FMath::Max(Along, 0.0)).Size();
	return Out <= Grab.ReachCm ? Out : MAX_dbl;
}

FVector AXRWheelPart::SnapPoint(const FVector& Point) const
{
	const double Height = GetAxisSpace().InverseTransformPositionNoScale(GrabBox->GetComponentLocation()).Z;
	return FVector(Point.X, Point.Y, 0).GetSafeNormal() * RimRadius() + FVector(0, 0, Height);
}

void AXRWheelPart::TickPart(float DeltaSeconds)
{
	const double Before = Motion.Angle;
	const int32 End = Motion.Advance();
	if (Motion.Angle != Before) { OnAngleChanged.Broadcast(GetAngle()); }
	if (End == 0) { return; }
	Ends.Add(End);
	ReportEnd(End);
}

void AXRWheelPart::ReportEnd(int32 End)
{
	PlaySound(LimitSound, *Axis);
	OnLimitReached.Broadcast(End);
}

void AXRWheelPart::WriteState(FXRPartState& Out) const
{
	Super::WriteState(Out);
	Out.Value = GetAngle();
	Ends.Write(Out);
}

void AXRWheelPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	const double Before = Motion.Angle;
	Motion.Angle = bFirst ? In.Value : FXRNetEase::Step(Before, In.Value, DeltaSeconds);
	if (Motion.Angle != Before) { OnAngleChanged.Broadcast(GetAngle()); }
	Ends.Show(In, bFirst, [this](int32 End) { ReportEnd(End); });
	Super::ShowState(In, DeltaSeconds, bFirst);
}

#if WITH_EDITOR
void AXRWheelPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	const FVector Half = GrabBox->GetScaledBoxExtent().GetAbs();
	const FTransform Box = BoxInAxisSpace(*GrabBox);
	if (!FMath::IsNearlyEqual(Half.X, Half.Z, 0.5)) { Out.Add(TEXT("GrabBox must be as wide (X) as high (Z): the radius of the wheel")); }
	if (Box.GetLocation().Size2D() > 1) { Out.Add(TEXT("GrabBox is off the axis: put Axis in the middle of the wheel")); }
	if (Box.GetRotation().GetAxisY().Z < 0.99) { Out.Add(TEXT("GrabBox front (+Y, green) must look along the yellow arrow, toward the driver")); }
	if (RimWidthCm >= Half.X) { Out.Add(TEXT("Rim Width must be smaller than the radius")); }
}

void AXRWheelPart::DescribeGuide(FXRGuideLines& Out) const
{
	const double Outer = OuterRadius(), Middle = RimRadius(), Height = BoxInAxisSpace(*GrabBox).GetLocation().Z;
	const double Deep = GrabBox->GetScaledBoxExtent().GetAbs().Y;
	// ── Grab zone: ring around the rim ──
	for (const double Radius : {FMath::Max(Outer - RimWidthCm - Grab.ReachCm, 0.0), Outer + Grab.ReachCm}) { Out.Arc(FVector(Radius, 0, Height), FVector::UpVector, 0, 360, FColor::Cyan, false); }
	for (const double Side : {-1.0, 1.0}) { Out.Arc(FVector(Middle, 0, Height + Side * (Deep + Grab.ReachCm)), FVector::UpVector, 0, 360, FColor::Cyan, false); }
	// ── Both hands at a quarter to three, fingers around the rim from outside ──
	if (Grab.bPinch || Grab.bPalm)
	{
		for (const double Side : {-1.0, 1.0})
		{
			const FQuat Turn = FRotationMatrix::MakeFromXZ(-FVector::UpVector, FVector(0, Side, 0)).ToQuat();
			Out.Hand(FTransform(Turn, FVector(0, Side * Middle, Height)), !Grab.bPalm, FColor(255, 170, 120), Side < 0);
		}
	}
	// ── Both directions from straight ahead. Several turns are not drawn ──
	const FVector Top(Outer + Grab.ReachCm + 2, 0, Height);
	for (const double Side : {-1.0, 1.0}) { Out.Arc(Top, FVector::UpVector, 0, Side * FMath::Min(Motion.Max, 150.0), FColor::Yellow); }
	Out.Line(Top - FVector(1.5, 0, 0), Top + FVector(1.5, 0, 0), FColor::White, 0.3f);
}
#endif
