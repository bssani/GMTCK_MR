#include "XRLatchPart.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "XRPartGuide.h"

AXRLatchPart::AXRLatchPart()
{
	Handle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Handle"));
	Handle->SetupAttachment(Mover);
	Handle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HandleBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HandleBox"));
	HandleBox->SetupAttachment(Mover);
	HandleBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HandleBox->SetGenerateOverlapEvents(false);
	HandleBox->SetBoxExtent(FVector(1.5, 1.5, 5));
	HandleBox->SetRelativeLocation(FVector(35, 2, 0));
	HandleBox->ShapeColor = FColor::Yellow;
}

void AXRLatchPart::BeginPlay()
{
	Super::BeginPlay();
	bLatched = Motion.Value <= Motion.Min + ShutWithin;
	if (bLatched) { Motion.Value = Motion.Min; Motion.Reset(); ApplyPose(); }
}

double AXRLatchPart::GetGrabDistance(const FXRHandSample& Hand, EXRGrab Kind) const
{
	return bLocked || !bLatched || Hold.Hand != INDEX_NONE ? MAX_dbl : Grab.Distance(*HandleBox, Hand, Kind);
}

void AXRLatchPart::Open()
{
	if (bLocked || !bLatched || IsViewer()) { return; }
	bLatched = false;
	bOpening = true;
	OpenedTo = Motion.Value;
	ReportLatch(true);
}

void AXRLatchPart::ReportLatch(bool bSound)
{
	if (bSound) { PlaySound(bLatched ? ShutSound : OpenSound, *HandleBox); }
	OnLatchChanged.Broadcast(!bLatched);
}

void AXRLatchPart::UpdateGrab(FXRHandFrame& Frame, float DeltaSeconds)
{
	// Grab = open. No pull needed; the hand stays free but pushes nothing until it lets go
	const EXRHoldPhase Phase = Hold.Update(*this, [this](const FXRHandSample& Hand, EXRGrab Kind) { return Grab.Distance(*HandleBox, Hand, Kind); }, Frame, DeltaSeconds);
	if (Phase == EXRHoldPhase::Started) { Open(); }
	else if (Phase == EXRHoldPhase::Ended) { Hold.Release(Frame); }
}

void AXRLatchPart::UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2])
{
	// ── 1) Swing open by itself, waiting for a hand in the way ──
	Motion.bReturn = bOpening || bReturnToStart;
	Motion.RestValue = bOpening ? Motion.Max : FMath::Clamp(static_cast<double>(StartValue), Motion.Min, Motion.Max);
	Motion.ReturnSpeed = bOpening ? OpenSpeed : ReturnSpeed;
	Super::UpdateHands(Frame, DeltaSeconds, Stops);
	OpenedTo = FMath::Max(OpenedTo, Motion.Value);
	// A touch only makes it wait; pushed clearly back means the user wants it shut, also just after it opened
	const double PushedBack = FMath::Clamp((OpenedTo - Motion.Min) * 0.5, ShutWithin * 0.25, static_cast<double>(ShutWithin));
	if (bOpening && (Motion.Value >= Motion.Max || Motion.Value < OpenedTo - PushedBack)) { bOpening = false; }

	// ── 2) Pushed shut ──
	if (!bLatched && !bOpening && Motion.Value <= Motion.Min + ShutWithin)
	{
		bLatched = true;
		SetValue(Motion.Min);
		ReportLatch(true);
	}
	const bool bHover = Frame.Hover[0].Get() == this || Frame.Hover[1].Get() == this;
	UMaterialInterface* Overlay = bHover ? HoverOverlay.Get() : nullptr;
	if (Handle->GetOverlayMaterial() != Overlay) { Handle->SetOverlayMaterial(Overlay); }
}

void AXRLatchPart::WriteState(FXRPartState& Out) const { Super::WriteState(Out); Out.Mode = bLatched; }

void AXRLatchPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	Super::ShowState(In, DeltaSeconds, bFirst);
	if (bLatched == (In.Mode != 0)) { return; }
	bLatched = In.Mode != 0;
	ReportLatch(!bFirst);
}

#if WITH_EDITOR
void AXRLatchPart::GetGuideBoxes(TArray<UBoxComponent*>& Out) const { Super::GetGuideBoxes(Out); Out.Add(HandleBox); }

void AXRLatchPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	if (!Grab.bPinch && !Grab.bPalm) { Out.Add(TEXT("Grab: Pinch and Whole hand are both off, it cannot be opened by hand")); }
	if (HandleBox->GetAttachParent() != Mover) { Out.Add(TEXT("HandleBox must stay directly under Mover")); }
	bool bShuts = false;
	for (int32 Face = 0; Face < 2; ++Face)
	{
		if (Motion.bAllowFace[Face]) { for (const TPair<FVector, int32>& Push : Motion.PushPoints(Face)) { bShuts |= Push.Value < 0; } }
	}
	if (!bShuts) { Out.Add(TEXT("No allowed push goes toward Min (shut): turn Axis around or allow the other face")); }
}

void AXRLatchPart::DescribeGuide(FXRGuideLines& Out) const
{
	Super::DescribeGuide(Out);
	DescribeGrab(Out, *HandleBox, Grab);
}
#endif
