#include "XRLeverPart.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "XRPartGuide.h"

namespace { constexpr double ClickAt = 0.6; } // Of the way to the next position. Above half, so trembling does not click back

void FXRLeverClicks::Setup(const TArray<FXRLeverPosition>& Positions, double Min, double Max, double Start)
{
	Values.Reset();
	Springs.Reset();
	Home = 0;
	Index = INDEX_NONE;
	SpringsOff = 0;
	if (Positions.Num() < 2) { return; }
	TArray<FXRLeverPosition> Sorted = Positions;
	Sorted.StableSort([](const FXRLeverPosition& A, const FXRLeverPosition& B) { return A.Value < B.Value; });
	double Best = MAX_dbl;
	for (const FXRLeverPosition& Position : Sorted)
	{
		const double Value = FMath::Clamp(static_cast<double>(Position.Value), Min, Max);
		const double Distance = FMath::Abs(Value - Start) + (Position.bSpringBack ? 1.e6 : 0); // Rests where it can stay
		if (Distance < Best) { Best = Distance; Home = Values.Num(); }
		Values.Add(Value);
		Springs.Add(Position.bSpringBack);
	}
	Index = Home;
}

int32 FXRLeverClicks::Staying(int32 From) const
{
	while (From != Home && Springs[From]) { From += Home > From ? 1 : -1; }
	return From;
}

int32 FXRLeverClicks::Next(int32 Direction) const
{
	int32 To = Index + Direction;
	if (!Values.IsValidIndex(To)) { return INDEX_NONE; }
	if (Index != Home && (Home > Index) == (Direction > 0)) { return Staying(To); }
	if (SpringsOff == Direction) { while (Values.IsValidIndex(To) && Springs[To]) { To += Direction; } }
	return Values.IsValidIndex(To) ? To : INDEX_NONE;
}

bool FXRLeverClicks::Follow(double Value)
{
	if (!IsUsed()) { return false; }
	const int32 Before = Index;
	for (int32 Pass = 0; Pass < Values.Num(); ++Pass)
	{
		const int32 From = Index;
		for (const int32 Direction : {-1, 1})
		{
			const int32 To = Next(Direction);
			if (To == INDEX_NONE || (Value - Values[From]) * Direction <= FMath::Abs(Values[To] - Values[From]) * ClickAt) { continue; }
			if (From != Home && (Home > From) == (Direction > 0) && FMath::Abs(To - From) > 1) { SpringsOff = -Direction; }
			Index = To;
			break;
		}
		if (Index == From) { break; }
	}
	ArmSprings(Value);
	return Index != Before;
}

void FXRLeverClicks::ArmSprings(double Value)
{
	// Back near the position itself, or past it: the spring position counts again
	double Near = MAX_dbl;
	for (const int32 To : {Index - 1, Index + 1}) { if (Values.IsValidIndex(To)) { Near = FMath::Min(Near, FMath::Abs(Values[To] - Values[Index]) * (1 - ClickAt)); } }
	const double From = Value - Values[Index];
	if (FMath::Abs(From) < Near || From * SpringsOff < 0) { SpringsOff = 0; }
}

bool FXRLeverClicks::LetGo(double Value)
{
	if (!IsUsed()) { return false; }
	const int32 Before = Index;
	Index = Staying(Index);
	if (Index != Before) { SpringsOff = Before > Index ? 1 : -1; } // A finger touching it on its way back is no new lane change
	ArmSprings(Value);
	return Index != Before;
}

AXRLeverPart::AXRLeverPart()
{
	MinValue = -20;
	MaxValue = 20;
	Positions = {{-20, false}, {0, false}, {20, false}};
	Grab.bPalm = false; // A hand closing around the steering wheel must not take the lever
	ContactBox->SetBoxExtent(FVector(6, 0.8f, 0.8f));
	ContactBox->SetRelativeLocation(FVector(12, 0, 0));
}

void AXRLeverPart::Configure()
{
	Super::Configure();
	Clicks.Setup(Positions, Motion.Min, Motion.Max, StartValue);
	if (Clicks.IsUsed()) { Motion.Value = Motion.RestValue = Clicks.RestValue(); Motion.Reset(); }
}

double AXRLeverPart::GetGrabDistance(const FXRHandSample& Hand, EXRGrab Kind) const
{
	return bLocked || IsHeld() ? MAX_dbl : Grab.Distance(*ContactBox, Hand, Kind);
}

void AXRLeverPart::UpdateGrab(FXRHandFrame& Frame, float DeltaSeconds)
{
	Phase = bLocked && IsHeld() ? EXRHoldPhase::Ended
		: Hold.Update(*this, [this](const FXRHandSample& Hand, EXRGrab Kind) { return Grab.Distance(*ContactBox, Hand, Kind); }, Frame, DeltaSeconds);
	if (Phase == EXRHoldPhase::Ended) { Hold.Release(Frame); }
}

void AXRLeverPart::UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2])
{
	// ── 1) Held: the lever goes with the hand ──
	const FTransform AxisSpace = GetAxisSpace();
	const FVector Point = AxisSpace.InverseTransformPositionNoScale(Hold.Point);
	if (Phase == EXRHoldPhase::Started || Phase == EXRHoldPhase::Moving)
	{
		const bool bNew = Phase == EXRHoldPhase::Started;
		if (bNew)
		{
			HandValue = Motion.Value;
			const FVector From = Motion.ValueTransform(Motion.Value).InverseTransformPositionNoScale(Point);
			Held.Start(From, Motion.Box.TransformPositionNoScale(Motion.Box.InverseTransformPositionNoScale(From).BoundToBox(-Motion.HalfSizeCm, Motion.HalfSizeCm)));
		}
		const bool bNewReference = bNew || Hold.bResumed;
		if (bNewReference) { HandValue = Motion.Value; }
		double Delta = 0;
		if (Motion.bSlide) { Delta = bNewReference ? 0 : Point.Z - LastZ; } else { Tracker.Step(Point, bNewReference, Delta); }
		LastZ = Point.Z;
		HandValue += Delta;
		SetValue(FMath::Clamp(HandValue, Motion.Min, Motion.Max));
	}

	// ── 2) Free: pushed by hands, otherwise it clicks into its position. While held, a push only stops the hand ──
	bLatched = IsHeld();
	if (Clicks.IsUsed())
	{
		// A spring position presses back against the finger, so it needs no second touch to return
		Motion.bReturn = true;
		Motion.RestValue = Clicks.RestValue();
		Motion.ReturnSpeed = ClickSpeed;
	}
	Super::UpdateHands(Frame, DeltaSeconds, Stops);
	const bool bTouched = Motion.IsTouching(0) || Motion.IsTouching(1);
	if (IsHeld() || bTouched ? Clicks.Follow(Motion.Value) : Clicks.LetGo(Motion.Value))
	{
		Changes.Add(Clicks.Index);
		ReportPosition(true);
	}

	// ── 3) Visible hand stays on the lever ──
	if (IsHeld() && Hold.bPointValid)
	{
		const FVector Slip = Motion.ValueTransform(Motion.Value).TransformPositionNoScale(Held.Advance(DeltaSeconds)) - Point;
		if (Slip.Size() > BreakDepthCm) { Hold.Release(Frame); }
		else { Stops[Hold.Hand].Hold(AxisSpace.TransformVectorNoScale(Slip)); }
	}
	ShowLook(Frame.Hover[0].Get() == this || Frame.Hover[1].Get() == this);
}

void AXRLeverPart::ReportPosition(bool bSound)
{
	if (bSound) { PlaySound(ClickSound, *ContactBox); }
	OnPositionChanged.Broadcast(Clicks.Index);
}

void AXRLeverPart::ShowLook(bool bHover)
{
	UMaterialInterface* Overlay = IsHeld() ? HoldOverlay.Get() : IsTouched() ? TouchOverlay.Get() : bHover ? HoverOverlay.Get() : nullptr;
	if (Mesh->GetOverlayMaterial() != Overlay) { Mesh->SetOverlayMaterial(Overlay); }
}

void AXRLeverPart::WriteState(FXRPartState& Out) const
{
	Super::WriteState(Out);
	Out.Mode = Clicks.Index;
	Changes.Write(Out);
	if (IsHeld()) { Out.Held = 1 << Hold.Hand; }
}

void AXRLeverPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	Super::ShowState(In, DeltaSeconds, bFirst);
	Hold.Hand = In.Held & 1 ? 0 : In.Held & 2 ? 1 : INDEX_NONE;
	Changes.Show(In, bFirst, [this](int32 Index) { Clicks.Index = Index; ReportPosition(true); });
	if (Clicks.Index != In.Mode) { Clicks.Index = In.Mode; ReportPosition(!bFirst); }
	ShowLook(false);
}

#if WITH_EDITOR
void AXRLeverPart::AddPreviewToPositions()
{
	if (!bPreview) { return; }
	Modify();
	const int32 At = Positions.IndexOfByPredicate([this](const FXRLeverPosition& Position) { return Position.Value >= PreviewValue; });
	if (At != INDEX_NONE && FMath::IsNearlyEqual(Positions[At].Value, PreviewValue, 0.01f)) { return; }
	Positions.Insert({PreviewValue, false}, At == INDEX_NONE ? Positions.Num() : At);
	RerunConstructionScripts();
}

void AXRLeverPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	if (!Grab.bPinch && !Grab.bPalm && !bPushFront && !bPushBack) { Out.Add(TEXT("Grab is off too, the lever cannot be used at all")); }
	if (Positions.IsEmpty()) { return; }
	if (Positions.Num() == 1) { Out.Add(TEXT("Positions: use none, or 2 and more")); }
	bool bOrder = true, bInside = true, bStays = false;
	for (int32 I = 0; I < Positions.Num(); ++I)
	{
		bOrder &= I == 0 || Positions[I].Value > Positions[I - 1].Value;
		bInside &= Positions[I].Value >= MinValue && Positions[I].Value <= MaxValue;
		bStays |= !Positions[I].bSpringBack;
	}
	if (!bOrder) { Out.Add(TEXT("Positions must go from the lowest to the highest value, all different")); }
	if (!bInside) { Out.Add(TEXT("A position is outside Min and Max")); }
	if (!bStays) { Out.Add(TEXT("Every position springs back: at least one must stay")); }
	if (Clicks.IsUsed() && !FMath::IsNearlyEqual(Clicks.RestValue(), static_cast<double>(StartValue), 0.01)) { Out.Add(TEXT("Start Value is not a position that stays, the nearest one is used")); }
}

void AXRLeverPart::DescribeGuide(FXRGuideLines& Out) const
{
	Super::DescribeGuide(Out);
	// Click positions. Magenta = springs back
	const FVector Edge = TravelEdge();
	const FVector Outward = FVector(Edge.X, Edge.Y, 0).GetSafeNormal() * 2;
	for (const FXRLeverPosition& Position : Positions)
	{
		const FTransform Pose = Motion.ValueTransform(Position.Value);
		Out.Line(Pose.TransformPositionNoScale(Edge), Pose.TransformPositionNoScale(Edge + Outward), Position.bSpringBack ? FColor::Magenta : FColor::Yellow, 0.2f);
	}
	// Column lever: hand comes from the driver, along the axis. Floor lever: from above
	const FVector Inward = -Motion.ValueTransform(Motion.Value).TransformVectorNoScale(Outward.GetSafeNormal());
	const bool bFromAbove = !Motion.bSlide && GetAxisSpace().TransformVectorNoScale(Inward).Z < -0.7;
	DescribeGrab(Out, *ContactBox, Grab, bFromAbove ? Inward : Motion.bSlide ? -BoxInAxisSpace(*ContactBox).GetRotation().GetAxisZ() : -FVector::UpVector);
}
#endif
