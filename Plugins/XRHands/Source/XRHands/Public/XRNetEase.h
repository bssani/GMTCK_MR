#pragma once

#include "CoreMinimal.h"

// Values received over the network arrive in steps. Parts and hands use the same time, so a hand stays on the part it moves
struct FXRNetEase
{
	static constexpr double Seconds = 0.06;
	static double Alpha(float DeltaSeconds) { return 1 - FMath::Exp(-DeltaSeconds / Seconds); }
	static double Step(double Now, double Target, float DeltaSeconds)
	{
		const double Next = FMath::Lerp(Now, Target, Alpha(DeltaSeconds));
		return FMath::Abs(Next - Target) < 0.001 ? Target : Next;
	}
};
