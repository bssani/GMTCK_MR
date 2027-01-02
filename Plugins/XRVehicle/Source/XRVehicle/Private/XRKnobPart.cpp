#include "XRKnobPart.h"

#include "Components/BoxComponent.h"
#include "XRPartGuide.h"

namespace
{
	constexpr double StepHysteresis = 0.1; // Of one step, past the halfway point
	constexpr double ShowSeconds = 0.03;
}

void FXRKnobMotion::SetAngle(double Angle)
{
	Raw = FMath::Clamp(Angle, Min, Max);
	Step = HasSteps() ? FMath::RoundToInt32((Raw - Min) / StepSize()) : 0;
	Settle();
}

void FXRKnobMotion::Turn(double DeltaDeg)
{
	// Turn past the end is dropped, so turning back answers at once
	Raw = FMath::Clamp(Raw + DeltaDeg, Min, Max);
	if (!HasSteps()) { return; }
	const double Position = (Raw - Min) / StepSize();
	if (FMath::Abs(Position - Step) > 0.5 + StepHysteresis) { Step = FMath::Clamp(FMath::RoundToInt32(Position), 0, Steps - 1); }
}

double FXRKnobMotion::TwistDeg(const FQuat& From, const FQuat& To)
{
	const FQuat Delta = To * From.Inverse();
	return FMath::RadiansToDegrees(FMath::UnwindRadians(2 * FMath::Atan2(Delta.Z, Delta.W)));
}

AXRKnobPart::AXRKnobPart()
{
	Grab.bPalm = false;
	bSolidBack = false; // Panel is there
	GrabBox->SetBoxExtent(FVector(2, 1, 2));
	GrabBox->SetRelativeLocationAndRotation(FVector(0, 0, 1), FQuat::FindBetweenNormals(FVector::YAxisVector, FVector::ZAxisVector));
}

void AXRKnobPart::Configure()
{
	Motion.Min = FMath::Min(MinAngle, MaxAngle);
	Motion.Max = FMath::Max(MinAngle, MaxAngle);
	Motion.Steps = Steps;
	Motion.SetAngle(StartAngle);
	ShownAngle = Motion.GetAngle();
}

void AXRKnobPart::HoldMoved(int32 Grip, const FVector& Point, const FQuat& Palm, bool bNewReference)
{
	const double Delta = bNewReference ? 0 : Input == EXRKnobInput::Wrist ? FXRKnobMotion::TwistDeg(LastPalm, Palm) * WristGain : (Point.Y - LastPoint.Y) * DegreesPerCm;
	LastPoint = Point;
	LastPalm = Palm;
	const double Angle = Motion.GetAngle();
	const int32 Step = Motion.Step;
	Motion.Turn(Delta);
	Report(Angle, Step, true);
}

void AXRKnobPart::Report(double AngleBefore, int32 StepBefore, bool bSound)
{
	if (Motion.GetAngle() != AngleBefore) { OnAngleChanged.Broadcast(GetAngle()); }
	if (Motion.Step != StepBefore)
	{
		if (bSound) { PlaySound(StepSound, *Mover); }
		OnStepChanged.Broadcast(Motion.Step);
	}
}

void AXRKnobPart::TickPart(float DeltaSeconds)
{
	ShownAngle = FMath::Lerp(ShownAngle, Motion.GetAngle(), 1 - FMath::Exp(-DeltaSeconds / ShowSeconds));
}

void AXRKnobPart::WriteState(FXRPartState& Out) const
{
	Super::WriteState(Out);
	Out.Value = GetAngle();
}

void AXRKnobPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	const double Angle = Motion.GetAngle();
	const int32 Step = Motion.Step;
	if (In.Value != GetAngle()) { Motion.SetAngle(In.Value); }
	Report(Angle, Step, !bFirst);
	// The drawn angle already follows softly
	if (bFirst) { ShownAngle = Motion.GetAngle(); } else { TickPart(DeltaSeconds); }
	Super::ShowState(In, DeltaSeconds, bFirst);
}

#if WITH_EDITOR
void AXRKnobPart::UsePreviewAsMin() { if (bPreview) { Modify(); MinAngle = PreviewValue; RerunConstructionScripts(); } }
void AXRKnobPart::UsePreviewAsMax() { if (bPreview) { Modify(); MaxAngle = PreviewValue; RerunConstructionScripts(); } }
void AXRKnobPart::UsePreviewAsStart() { if (bPreview) { Modify(); StartAngle = PreviewValue; RerunConstructionScripts(); } }

void AXRKnobPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	if (MinAngle >= MaxAngle) { Out.Add(TEXT("Min Angle must be below Max Angle")); }
	if (StartAngle < MinAngle || StartAngle > MaxAngle) { Out.Add(TEXT("Start Angle is outside Min and Max")); }
	if (Steps == 1) { Out.Add(TEXT("Steps: use 0 for smooth, or 2 and more")); }
	if (BoxInAxisSpace(*GrabBox).GetRotation().GetAxisY().Z < 0.5) { Out.Add(TEXT("GrabBox front (+Y, green) must look along the yellow arrow, out of the panel")); }
}

void AXRKnobPart::DescribeGuide(FXRGuideLines& Out) const
{
	Super::DescribeGuide(Out);
	const FVector Half = GrabBox->GetScaledBoxExtent().GetAbs();
	const double Radius = FMath::Max(Half.X, Half.Z) * 1.3, Height = BoxInAxisSpace(*GrabBox).GetLocation().Z;
	const FVector Zero(Radius, 0, Height);
	Out.Arc(Zero, FVector::UpVector, Motion.Min, Motion.Max, FColor::Yellow);
	auto Mark = [&](double Angle, double Long, const FColor& Color, float Thickness)
	{
		const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Angle));
		Out.Line(Turn.RotateVector(Zero), Turn.RotateVector(Zero + FVector(Radius * Long, 0, 0)), Color, Thickness);
	};
	if (Steps >= 2 && Steps <= 200) { for (int32 I = 0; I < Steps; ++I) { Mark(FMath::Lerp(Motion.Min, Motion.Max, static_cast<double>(I) / (Steps - 1)), 0.2, FColor::Yellow, 0.08f); } }
	Mark(Motion.GetAngle(), 0.45, FColor::White, 0.2f); // Start
	// Hand travel that turns it toward Max
	if (Input == EXRKnobInput::Sideways) { Out.Arrow(FVector(-Radius * 1.8, -Radius, Height), FVector(-Radius * 1.8, Radius, Height), FColor::Magenta); }
}
#endif
