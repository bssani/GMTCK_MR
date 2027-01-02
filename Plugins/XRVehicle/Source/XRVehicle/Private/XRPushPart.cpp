#include "XRPushPart.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "XRNetEase.h"
#include "XRPartGuide.h"

AXRPushPart::AXRPushPart()
{
	ContactBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ContactBox"));
	ContactBox->SetupAttachment(Mover);
	ContactBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ContactBox->SetGenerateOverlapEvents(false);
	ContactBox->SetBoxExtent(FVector(20, 1, 10));
	ContactBox->SetRelativeLocation(FVector(20, 0, 0));
}

void AXRPushPart::Configure()
{
	const FVector Scale = Axis->GetComponentScale().GetAbs();
	Motion.bSlide = Movement == EXRPushMovement::Slide;
	Motion.Box = FTransform(ContactBox->GetRelativeRotation(), ContactBox->GetRelativeLocation() * Scale);
	// Box size follows its own rotation; exact for uniform part scale
	Motion.HalfSizeCm = ContactBox->GetScaledBoxExtent().GetAbs();
	Motion.Min = FMath::Min(MinValue, MaxValue);
	Motion.Max = FMath::Max(MinValue, MaxValue);
	Motion.RestValue = Motion.Value = FMath::Clamp(static_cast<double>(StartValue), Motion.Min, Motion.Max);
	Motion.bAllowFace[0] = bPushFront;
	Motion.bAllowFace[1] = bPushBack;
	Motion.bIndexTipOnly = bIndexTipOnly;
	Motion.bReturn = bReturnToStart;
	Motion.ReturnSpeed = ReturnSpeed;
	Motion.BreakDepthCm = BreakDepthCm;
	Motion.Reset();
	LastEnd = 0;
	UpdateEnd(false);
}

FTransform AXRPushPart::MoverPose(double Value) const
{
	FTransform Pose = Motion.ValueTransform(Value);
	if (Motion.bSlide)
	{
		const double Scale = Axis->GetComponentScale().Z; // Slide is world cm
		Pose.SetTranslation(Pose.GetTranslation() / (FMath::IsNearlyZero(Scale) ? 1.0 : Scale));
	}
	return Pose;
}

void AXRPushPart::SetValue(double Value)
{
	if (Motion.Value == Value) { return; }
	Motion.Value = Value;
	ApplyPose();
	ValueChanged();
	OnValueChanged.Broadcast(GetValue());
}

void AXRPushPart::ApplyPose() { Mover->SetRelativeTransform(MoverPose(Motion.Value)); }

#if WITH_EDITOR
void AXRPushPart::ApplyPreview() { Motion.Value = PreviewValue; }
void AXRPushPart::UsePreviewAsMin() { if (bPreview) { Modify(); MinValue = PreviewValue; RerunConstructionScripts(); } }
void AXRPushPart::UsePreviewAsMax() { if (bPreview) { Modify(); MaxValue = PreviewValue; RerunConstructionScripts(); } }
void AXRPushPart::UsePreviewAsStart() { if (bPreview) { Modify(); StartValue = PreviewValue; RerunConstructionScripts(); } }
void AXRPushPart::GetGuideBoxes(TArray<UBoxComponent*>& Out) const { Out.Add(ContactBox); }
void AXRPushPart::GetGhostPoses(TArray<FTransform>& Out) const { Out = {MoverPose(Motion.Min), MoverPose(Motion.Max)}; }

void AXRPushPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	if (MinValue >= MaxValue) { Out.Add(TEXT("Min Value must be below Max Value")); }
	if (StartValue < MinValue || StartValue > MaxValue) { Out.Add(TEXT("Start Value is outside Min and Max")); }
	if (ContactBox->GetAttachParent() != Mover) { Out.Add(TEXT("ContactBox must stay directly under Mover")); }
	if (!IsPushable()) { return; }
	if (!bPushFront && !bPushBack) { Out.Add(TEXT("Push Front and Push Back are both off, hands cannot move it")); }
	const TCHAR* Names[] = {TEXT("front"), TEXT("back")};
	for (int32 Face = 0; Face < 2; ++Face)
	{
		if (Motion.bAllowFace[Face] && Motion.PushPoints(Face).IsEmpty())
		{
			Out.Add(FString::Printf(TEXT("Pushing the %s face cannot move it: turn ContactBox (+Y = front) or Axis (+Z = %s)"), Names[Face], Motion.bSlide ? TEXT("slide direction") : TEXT("hinge")));
		}
	}
}

FVector AXRPushPart::TravelEdge() const
{
	const FVector Half = Motion.HalfSizeCm;
	if (Motion.bSlide) { return Motion.Box.TransformPositionNoScale(FVector(Half.X, 0, 0)) * FVector(1, 1, 0); }
	FVector Edge = FVector::ZeroVector;
	for (const FVector& End : {FVector(Half.X, 0, 0), FVector(-Half.X, 0, 0), FVector(0, 0, Half.Z), FVector(0, 0, -Half.Z)})
	{
		const FVector Point = Motion.Box.TransformPositionNoScale(End);
		if (Point.SizeSquared2D() > Edge.SizeSquared2D()) { Edge = Point; }
	}
	return Edge + FVector(Edge.X, Edge.Y, 0).GetSafeNormal() * 1.5; // Just outside the mesh
}

void AXRPushPart::DescribeGuide(FXRGuideLines& Out) const
{
	const FVector Half = Motion.HalfSizeCm;
	const double Length = FMath::Clamp(Half.GetMax(), 2.0, 10.0);
	// ── Travel: free edge from Min to Max, arrow at Max. Short line = Start ──
	if (Motion.bSlide)
	{
		const FVector Side = TravelEdge();
		Out.Arrow(Side + FVector(0, 0, Motion.Min), Side + FVector(0, 0, Motion.Max), FColor::Yellow);
	}
	else
	{
		const FVector Edge = TravelEdge();
		Out.Arc(Edge, FVector::UpVector, Motion.Min, Motion.Max, FColor::Yellow);
		const FVector Start = FQuat(FVector::UpVector, FMath::DegreesToRadians(Motion.RestValue)).RotateVector(Edge);
		Out.Line(Start * FVector(0.93, 0.93, 1), Start * FVector(1.07, 1.07, 1), FColor::White, 0.3f);
		Out.Line(FVector(0, 0, Edge.Z), Start, FColor::Yellow, 0.05f);
	}
	if (!IsPushable()) { return; }
	// ── Faces: straight arrow = push here, curved = part goes this way. Green front, blue back ──
	const FTransform Pose = Motion.ValueTransform(Motion.Value);
	for (int32 Face = 0; Face < 2; ++Face)
	{
		if (!Motion.bAllowFace[Face]) { continue; }
		const double Sign = Face == 0 ? 1 : -1;
		const FColor Color = Face == 0 ? FColor::Green : FColor(80, 140, 255);
		for (const TPair<FVector, int32>& Push : Motion.PushPoints(Face))
		{
			const FVector From = Pose.TransformPositionNoScale(Motion.Box.TransformPositionNoScale(Push.Key + FVector(0, Sign * (Half.Y + Length), 0)));
			const FVector Touch = Pose.TransformPositionNoScale(Motion.Box.TransformPositionNoScale(Push.Key + FVector(0, Sign * Half.Y, 0)));
			Out.Arrow(From, Touch, Color);
			if (Motion.bSlide) { continue; }
			const double Turn = FMath::Clamp(FMath::RadiansToDegrees(Length / FMath::Max(Touch.Size2D(), 1.0)), 8.0, 25.0);
			Out.Arc(Touch, FVector::UpVector, 0, Push.Value * Turn, Color);
		}
	}
}
#endif

void AXRPushPart::UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2])
{
	// Part may ride on another moving part, so read the axis every frame
	const FTransform AxisSpace(Axis->GetComponentQuat(), Axis->GetComponentLocation());
	FXRHandSample Hands[2] = {Frame.Hands[0], Frame.Hands[1]};
	for (FXRHandSample& Hand : Hands)
	{
		if (!Hand.bTracked) { continue; }
		for (FVector& Point : Hand.Points) { Point = AxisSpace.InverseTransformPositionNoScale(Point); }
	}
	const double Before = Motion.Value;
	Motion.bLocked = bLocked || bLatched;
	for (int32 H = 0; H < 2; ++H) { Motion.bBusy[H] = Frame.bAway || (IsPushable() && Frame.Holder[H].IsValid()) || IsBusy(Hands[H]); } // A full hand can still be caught by a motor
	Motion.Advance(Hands, DeltaSeconds);
	for (int32 H = 0; H < 2; ++H)
	{
		if (Motion.IsTouching(H) && Hands[H].bTracked) { Stops[H].Add(AxisSpace.TransformVectorNoScale(Motion.GetStop(H))); }
	}
	if (Motion.Value != Before)
	{
		ApplyPose();
		ValueChanged();
		OnValueChanged.Broadcast(GetValue());
	}
	const bool bTouching[2] = {Motion.IsTouching(0), Motion.IsTouching(1)};
	SetTouching(bTouching);
	UpdateEnd(true);
}

void AXRPushPart::UpdateEnd(bool bSound)
{
	const double Value = Motion.Value;
	const int32 End = Value <= Motion.Min ? -1 : Value >= Motion.Max ? 1 : 0;
	const double Left = (Motion.Max - Motion.Min) * 0.1; // A trembling hand at the end is one hit
	if (End != 0)
	{
		if (End == LastEnd) { return; }
		LastEnd = End;
		if (bSound && (End > 0 || SoundsAtMin())) { ++EndHits; PlaySound(EndSound, *ContactBox); }
	}
	else if (LastEnd < 0 ? Value > Motion.Min + Left : Value < Motion.Max - Left) { LastEnd = 0; }
}

bool AXRPushPart::IsTouched() const
{
	// Not bWasTouching: half updated while events are sent
	return IsViewer() ? GetNetState().Touched != 0 : Motion.IsTouching(0) || Motion.IsTouching(1);
}

void AXRPushPart::SetTouching(const bool (&bTouching)[2])
{
	const bool bAnyBefore = bWasTouching[0] || bWasTouching[1];
	for (int32 H = 0; H < 2; ++H)
	{
		if (bTouching[H] != bWasTouching[H]) { bWasTouching[H] = bTouching[H]; OnTouchChanged.Broadcast(H, bTouching[H]); }
	}
	if (const bool bAny = bWasTouching[0] || bWasTouching[1]; bAny != bAnyBefore) { Mesh->SetOverlayMaterial(bAny ? TouchOverlay.Get() : nullptr); }
}

// ── Viewers ──

void AXRPushPart::WriteState(FXRPartState& Out) const
{
	Out.Value = static_cast<float>(Motion.Value);
	Out.Ends = EndHits;
	for (int32 H = 0; H < 2; ++H) { if (bWasTouching[H]) { Out.Touched |= 1 << H; } }
}

void AXRPushPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	SetValue(bFirst ? In.Value : FXRNetEase::Step(Motion.Value, In.Value, DeltaSeconds));
	const bool bTouching[2] = {(In.Touched & 1) != 0, (In.Touched & 2) != 0};
	SetTouching(bTouching);
	// Several hits at once sound as one
	if (In.Ends != EndHits && !bFirst) { PlaySound(EndSound, *ContactBox); }
	EndHits = In.Ends;
}
