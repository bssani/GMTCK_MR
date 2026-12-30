#include "XRHandTarget.h"

#include "Engine/World.h"

namespace
{
	constexpr double UnseenLimitSeconds = 0.25;
	constexpr double HoverKeepCm = 0.5; // Avoid flicker between neighbours

	// Joint bends of one finger added up, FirstPoint = metacarpal
	double FingerBend(const FXRHandSample& Hand, int32 FirstPoint)
	{
		double Sum = 0;
		for (int32 I = FirstPoint; I < FirstPoint + 3; ++I)
		{
			const FVector A = (Hand.Points[I + 1] - Hand.Points[I]).GetSafeNormal(), B = (Hand.Points[I + 2] - Hand.Points[I + 1]).GetSafeNormal();
			Sum += FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A, B), -1.0, 1.0)));
		}
		return Sum;
	}
}

bool FXRHandSample::GetPalmFrame(FTransform& Out) const
{
	const FVector& Wrist = Points[XRHandWrist];
	const FVector Forward = (Points[XRHandIndexProximal] + Points[XRHandLittleProximal]) * 0.5 - Wrist;
	const FVector Side = Points[XRHandLittleProximal] - Points[XRHandIndexProximal];
	if (!bTracked || FVector::CrossProduct(Forward, Side).Size() < 1) { return false; }
	Out = FTransform(FRotationMatrix::MakeFromXY(Forward, Side).ToQuat(), Wrist);
	return true;
}

FVector FXRHandGrab::Point(const FXRHandSample& Hand, EXRGrab Kind)
{
	return Kind == EXRGrab::Pinch ? (Hand.Points[XRHandThumbTip] + Hand.Points[XRHandIndexTip]) * 0.5
		: (Hand.Points[XRHandPalm] + Hand.Points[XRHandMiddleIntermediate]) * 0.5;
}

void FXRHandGrab::Update(const FXRHandSample& Hand, const FXRHandGrabSettings& Settings, double DeltaSeconds)
{
	if (!Hand.bTracked) { UnseenSeconds += DeltaSeconds; return; }
	const double Pinch = FVector::Dist(Hand.Points[XRHandThumbTip], Hand.Points[XRHandIndexTip]);
	const double Bends[] = {FingerBend(Hand, 6), FingerBend(Hand, 11), FingerBend(Hand, 16)};
	const double Mean = (Bends[0] + Bends[1] + Bends[2]) / 3;
	const double PinchOpen = FMath::Max(Settings.PinchOpenCm, Settings.PinchCloseCm + 0.2f);
	const double PalmOpen = FMath::Min(Settings.PalmOpenDeg, Settings.PalmCloseDeg - 5);
	// Pointing finger is not a palm grab, so every finger must bend
	const bool bClose[] = {Pinch <= Settings.PinchCloseCm, Mean >= Settings.PalmCloseDeg && FMath::Min3(Bends[0], Bends[1], Bends[2]) >= PalmOpen};
	const bool bOpen[] = {Pinch >= PinchOpen, Mean <= PalmOpen};
	bFirm[0] = Pinch <= (Settings.PinchCloseCm + PinchOpen) * 0.5;
	bFirm[1] = Mean >= (Settings.PalmCloseDeg + PalmOpen) * 0.5;
	if (UnseenSeconds > UnseenLimitSeconds) { Use(); }
	for (int32 K = 0; K < 2; ++K)
	{
		if (bClosed[K]) { ClosedSeconds[K] += DeltaSeconds; if (bOpen[K]) { bClosed[K] = false; } }
		// Closed while out of sight is no new grab
		else if (bClose[K]) { bClosed[K] = true; ClosedSeconds[K] = UnseenSeconds > UnseenLimitSeconds ? 1000 : 0; }
	}
	UnseenSeconds = 0;
}

void UXRHandTargetSubsystem::Register(UObject* Target)
{
	if (Cast<IXRHandTarget>(Target)) { Targets.AddUnique(Target); }
}

void UXRHandTargetSubsystem::Unregister(UObject* Target) { Targets.Remove(Target); }

void UXRHandTargetSubsystem::Update(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2])
{
	if (GetWorld()->GetNetMode() == NM_Client) { return; } // Only the host's hands operate anything, viewers watch
	// Copy: events fired by a target may spawn or destroy other targets
	const TArray<TWeakObjectPtr<UObject>> Current = Targets;
	// Nearest wins, independent of update order
	for (int32 H = 0; H < 2; ++H)
	{
		const UObject* Previous = Frame.Hover[H].Get();
		Frame.Hover[H] = nullptr;
		if (Frame.bAway) { Frame.Grabs[H].Use(); continue; } // Closed on the way is no grab at the new place
		if (!Frame.Hands[H].bTracked || Frame.Holder[H].IsValid()) { continue; }
		// Hand that just closed: only what this grab can take. Open hand: whatever is near
		const bool bPinch = Frame.Grabs[H].JustClosed(EXRGrab::Pinch), bPalm = Frame.Grabs[H].JustClosed(EXRGrab::Palm);
		double Best = MAX_dbl;
		for (const TWeakObjectPtr<UObject>& Item : Current)
		{
			const IXRHandTarget* Target = Cast<IXRHandTarget>(Item.Get());
			double Distance = MAX_dbl;
			if (Target && (bPinch || !bPalm)) { Distance = Target->GetGrabDistance(Frame.Hands[H], EXRGrab::Pinch); }
			if (Target && (bPalm || !bPinch)) { Distance = FMath::Min(Distance, Target->GetGrabDistance(Frame.Hands[H], EXRGrab::Palm)); }
			if (Distance == MAX_dbl) { continue; }
			if (Item.Get() == Previous) { Distance -= HoverKeepCm; }
			if (Distance < Best) { Best = Distance; Frame.Hover[H] = Item; }
		}
	}
	for (const TWeakObjectPtr<UObject>& Item : Current)
	{
		if (IXRHandTarget* Target = Cast<IXRHandTarget>(Item.Get())) { Target->UpdateGrab(Frame, DeltaSeconds); }
	}
	for (const TWeakObjectPtr<UObject>& Item : Current)
	{
		if (IXRHandTarget* Target = Cast<IXRHandTarget>(Item.Get())) { Target->UpdateHands(Frame, DeltaSeconds, Stops); }
	}
}
