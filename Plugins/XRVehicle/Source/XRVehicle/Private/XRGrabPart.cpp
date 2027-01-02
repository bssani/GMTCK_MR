#include "XRGrabPart.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "XRPartGuide.h"

AXRGrabPart::AXRGrabPart()
{
	GrabBox = CreateDefaultSubobject<UBoxComponent>(TEXT("GrabBox"));
	GrabBox->SetupAttachment(Mover);
	GrabBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GrabBox->SetGenerateOverlapEvents(false);
#if WITH_EDITORONLY_DATA
	FrontArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("FrontArrow"));
	if (FrontArrow)
	{
		FrontArrow->SetupAttachment(Axis);
		FrontArrow->ArrowSize = 0.4f;
		FrontArrow->ArrowColor = FColor::Cyan;
	}
#endif
}

void AXRGrabPart::ApplyPose() { Mover->SetRelativeRotation(GetMoverRotation()); }

#if WITH_EDITOR
void AXRGrabPart::GetGuideBoxes(TArray<UBoxComponent*>& Out) const { Out.Add(GrabBox); }
void AXRGrabPart::DescribeGuide(FXRGuideLines& Out) const { DescribeGrab(Out, *GrabBox, Grab); }

void AXRGrabPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	if (!Grab.bPinch && !Grab.bPalm) { Out.Add(TEXT("Grab: Pinch and Whole hand are both off, it cannot be grabbed")); }
	if (GrabBox->GetAttachParent() != Mover) { Out.Add(TEXT("GrabBox must stay directly under Mover")); }
}
#endif

void AXRGrabPart::BeginPlay()
{
	Super::BeginPlay();
	Surface.bLocked = true;
	Surface.Value = Surface.Min = Surface.Max = 0;
	Surface.Box = FTransform(GrabBox->GetRelativeRotation(), GrabBox->GetRelativeLocation() * Mover->GetComponentScale().GetAbs());
	Surface.HalfSizeCm = GrabBox->GetScaledBoxExtent().GetAbs();
	Surface.bAllowFace[0] = bSolidFront;
	Surface.bAllowFace[1] = bSolidBack;
	ConfigureSurface(Surface);
	Surface.Reset();
}

double AXRGrabPart::GetGrabDistance(const FXRHandSample& Hand, EXRGrab Kind) const
{
	bool bFree = false;
	for (int32 G = 0; G < MaxHands; ++G) { bFree |= Grips[G].Hold.Hand == INDEX_NONE; }
	return bLocked || !bFree ? MAX_dbl : ReachDistance(Hand, Kind);
}

void AXRGrabPart::SetHeld(int32 Hand, bool bHeld)
{
	if (!bHeld) { HoldEnded(); }
	OnGrabChanged.Broadcast(Hand, bHeld);
}

void AXRGrabPart::UpdateGrab(FXRHandFrame& Frame, float DeltaSeconds)
{
	for (int32 G = 0; G < MaxHands; ++G)
	{
		FGrip& Grip = Grips[G];
		Grip.HandBefore = Grip.Hold.Hand;
		Grip.Phase = bLocked && Grip.HandBefore != INDEX_NONE ? EXRHoldPhase::Ended
			: Grip.Hold.Update(*this, [this](const FXRHandSample& Hand, EXRGrab Kind) { return ReachDistance(Hand, Kind); }, Frame, DeltaSeconds);
		if (Grip.Phase == EXRHoldPhase::Ended) { Grip.Hold.Release(Frame); }
	}
}

void AXRGrabPart::UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2])
{
	// ── 1) Hold and turn. Part may ride on another moving part, so read the axis every frame ──
	const FTransform AxisSpace = GetAxisSpace();
	auto Turn = [this] { return HeldPointTurns() ? GetMoverRotation() : FQuat::Identity; };
	for (int32 G = 0; G < MaxHands; ++G)
	{
		FGrip& Grip = Grips[G];
		const FVector Point = AxisSpace.InverseTransformPositionNoScale(Grip.Hold.Point);
		const FQuat Palm = AxisSpace.InverseTransformRotation(Grip.Hold.Palm.GetRotation());
		if (Grip.Phase == EXRHoldPhase::Started)
		{
			const FTransform BoxSpace(GrabBox->GetComponentQuat(), GrabBox->GetComponentLocation());
			const FVector Half = GrabBox->GetScaledBoxExtent().GetAbs();
			const FVector OnBox = BoxSpace.InverseTransformPositionNoScale(Grip.Hold.Point).BoundToBox(-Half, Half);
			Grip.Held.Start(Turn().UnrotateVector(Point), Turn().UnrotateVector(SnapPoint(AxisSpace.InverseTransformPositionNoScale(BoxSpace.TransformPositionNoScale(OnBox)))));
			HoldMoved(G, Point, Palm, true);
			SetHeld(Grip.Hold.Hand, true);
		}
		else if (Grip.Phase == EXRHoldPhase::Moving) { HoldMoved(G, Point, Palm, Grip.Hold.bResumed); }
		else if (Grip.Phase == EXRHoldPhase::Ended) { SetHeld(Grip.HandBefore, false); }
	}
	TickPart(DeltaSeconds);
	ApplyPose();

	// ── 2) Visible hand stays on the part ──
	for (int32 G = 0; G < MaxHands; ++G)
	{
		FGrip& Grip = Grips[G];
		if (Grip.Hold.Hand == INDEX_NONE || !Grip.Hold.bPointValid) { continue; }
		const FVector Slip = Turn().RotateVector(Grip.Held.Advance(DeltaSeconds)) - AxisSpace.InverseTransformPositionNoScale(Grip.Hold.Point);
		if (RemoveInputTravel(Slip).Size() > BreakDistanceCm)
		{
			const int32 Hand = Grip.Hold.Hand;
			Grip.Hold.Release(Frame);
			SetHeld(Hand, false);
		}
		else { Stops[Grip.Hold.Hand].Hold(AxisSpace.TransformVectorNoScale(Slip)); }
	}

	// ── 3) Free hand stops on the faces ──
	const FTransform MoverSpace(Mover->GetComponentQuat(), Mover->GetComponentLocation());
	FXRHandSample Hands[2] = {Frame.Hands[0], Frame.Hands[1]};
	for (int32 H = 0; H < 2; ++H)
	{
		for (FVector& P : Hands[H].Points) { P = MoverSpace.InverseTransformPositionNoScale(P); }
		// Let go this frame counts as busy, so the hand must leave first
		Surface.bBusy[H] = Frame.bAway || Frame.Holder[H].IsValid() || H == Grips[0].HandBefore || H == Grips[1].HandBefore;
	}
	Surface.Advance(Hands, DeltaSeconds);
	for (int32 H = 0; H < 2; ++H)
	{
		if (Surface.IsTouching(H) && Hands[H].bTracked) { Stops[H].Add(MoverSpace.TransformVectorNoScale(Surface.GetStop(H))); }
	}

	ShowLook(Frame.Hover[0].Get() == this || Frame.Hover[1].Get() == this);
}

void AXRGrabPart::ShowLook(bool bHover)
{
	UMaterialInterface* Overlay = IsHeld() ? HoldOverlay.Get() : bHover ? HoverOverlay.Get() : nullptr;
	if (Mesh->GetOverlayMaterial() != Overlay) { Mesh->SetOverlayMaterial(Overlay); }
}

// ── Viewers ──

void AXRGrabPart::WriteState(FXRPartState& Out) const
{
	for (int32 H = 0; H < 2; ++H) { if (IsHeldBy(H)) { Out.Held |= 1 << H; } }
}

void AXRGrabPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	const bool bBefore[2] = {IsHeldBy(0), IsHeldBy(1)};
	for (int32 H = 0; H < 2; ++H) { Grips[H].Hold.Hand = In.Held & (1 << H) ? H : INDEX_NONE; }
	for (int32 H = 0; H < 2; ++H) { if (IsHeldBy(H) != bBefore[H]) { SetHeld(H, IsHeldBy(H)); } }
	ApplyPose();
	ShowLook(false);
}
