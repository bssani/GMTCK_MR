#include "XRGrabHold.h"

#include "Components/BoxComponent.h"

double FXRGrabRule::Distance(const UBoxComponent& Box, const FXRHandSample& Hand, EXRGrab Kind) const
{
	if (!Allows(Kind)) { return MAX_dbl; }
	const FVector Local = FTransform(Box.GetComponentQuat(), Box.GetComponentLocation()).InverseTransformPositionNoScale(FXRHandGrab::Point(Hand, Kind));
	const FVector Outside = (Local.GetAbs() - Box.GetScaledBoxExtent().GetAbs()).ComponentMax(FVector::ZeroVector);
	const double Out = Outside.Size();
	return Out <= ReachCm ? Out : MAX_dbl;
}

void FXRGrabHold::Release(FXRHandFrame& Frame)
{
	if (Hand != INDEX_NONE) { Frame.Holder[Hand] = nullptr; }
	Hand = INDEX_NONE;
	bPointValid = bResumed = bWaiting = false;
	LostSeconds = 0;
}

bool FXRTurnTracker::Step(const FVector& Point, bool bNewReference, double& OutDeg)
{
	const FVector Now(Point.X, Point.Y, 0), Before = Last;
	const bool bCompare = bHaveLast && !bNewReference;
	Last = Now;
	bHaveLast = Now.Size() >= MinRadiusCm;
	OutDeg = 0;
	if (!bCompare || !bHaveLast) { return false; }
	const double Deg = FMath::RadiansToDegrees(FMath::Atan2(Before.X * Now.Y - Before.Y * Now.X, FVector::DotProduct(Before, Now)));
	if (FMath::Abs(Deg) > 60) { return false; }
	OutDeg = Deg;
	return true;
}

EXRHoldPhase FXRGrabHold::Update(UObject& Self, TFunctionRef<double(const FXRHandSample&, EXRGrab)> Distance, FXRHandFrame& Frame, double DeltaSeconds)
{
	bResumed = false;
	if (Hand == INDEX_NONE)
	{
		for (int32 H = 0; H < 2; ++H)
		{
			if (Frame.Hover[H].Get() != &Self || Frame.Holder[H].IsValid() || !Frame.Hands[H].GetPalmFrame(Palm)) { continue; }
			for (const EXRGrab Try : {EXRGrab::Pinch, EXRGrab::Palm})
			{
				if (!Frame.Grabs[H].JustClosed(Try) || Distance(Frame.Hands[H], Try) == MAX_dbl) { continue; }
				Hand = H;
				Kind = Try;
				Frame.Holder[H] = &Self;
				Frame.Grabs[H].Use();
				Point = FXRHandGrab::Point(Frame.Hands[H], Kind);
				LocalPoint = Palm.InverseTransformPositionNoScale(Point);
				bPointValid = true;
				bWaiting = false;
				LostSeconds = 0;
				return EXRHoldPhase::Started;
			}
		}
		return EXRHoldPhase::Idle;
	}

	const int32 K = static_cast<int32>(Kind);
	if (Frame.bAway) { return EXRHoldPhase::Ended; }
	bPointValid = Frame.Hands[Hand].GetPalmFrame(Palm);
	if (!bPointValid)
	{
		bWaiting = true;
		LostSeconds += DeltaSeconds;
		if (LostSeconds <= LostHoldSeconds) { return EXRHoldPhase::Paused; }
		return EXRHoldPhase::Ended;
	}
	LostSeconds = 0;
	Point = Palm.TransformPositionNoScale(LocalPoint);
	if (!Frame.Grabs[Hand].bClosed[K]) { return EXRHoldPhase::Ended; }
	if (!Frame.Grabs[Hand].bFirm[K]) { bWaiting = true; return EXRHoldPhase::Paused; }
	bResumed = bWaiting;
	bWaiting = false;
	return EXRHoldPhase::Moving;
}
