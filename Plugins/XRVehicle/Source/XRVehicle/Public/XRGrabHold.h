#pragma once

#include "CoreMinimal.h"
#include "XRHandTarget.h"
#include "XRGrabHold.generated.h"

class UBoxComponent;

// Where and how a part can be grabbed
USTRUCT(BlueprintType)
struct FXRGrabRule
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab", meta=(DisplayName="Pinch")) bool bPinch = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab", meta=(DisplayName="Whole hand")) bool bPalm = true;
	// Grab zone reaches this far around the grab box
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab", meta=(Units="cm", ClampMin="0")) float ReachCm = 3;

	bool Allows(EXRGrab Kind) const { return Kind == EXRGrab::Pinch ? bPinch : bPalm; }
	double Distance(const UBoxComponent& Box, const FXRHandSample& Hand, EXRGrab Kind) const; // MAX_dbl = out of reach
};

enum class EXRHoldPhase : uint8 { Idle, Started, Moving, Paused, Ended };

// Which hand holds a part. Paused = tracking lost or fingers opening: the part waits
struct XRVEHICLE_API FXRGrabHold
{
	double LostHoldSeconds = 0.5;
	int32 Hand = INDEX_NONE;
	FTransform Palm = FTransform::Identity; // World
	FVector Point = FVector::ZeroVector; // World, rigid with the palm so finger motion does not count
	bool bResumed = false; // First moving frame after a pause: take a new reference, no jump
	bool bPointValid = false; // False while tracking is lost

	// Distance: from a hand to the grab zone, MAX_dbl = out of reach
	EXRHoldPhase Update(UObject& Self, TFunctionRef<double(const FXRHandSample&, EXRGrab)> Distance, FXRHandFrame& Frame, double DeltaSeconds);
	void Release(FXRHandFrame& Frame);
private:
	EXRGrab Kind = EXRGrab::Pinch;
	FVector LocalPoint = FVector::ZeroVector; // Palm space
	double LostSeconds = 0;
	bool bWaiting = false;
};

// Where the visible hand sits on the held part: from the grab point quickly onto the part. Part space
struct FXRHeldPoint
{
	FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
	double Seconds = 0;
	void Start(const FVector& InFrom, const FVector& InTo) { From = InFrom; To = InTo; Seconds = 0; }
	FVector Advance(double DeltaSeconds) { Seconds += DeltaSeconds; return FMath::Lerp(From, To, FMath::Clamp(Seconds / 0.1, 0.0, 1.0)); }
};

// Turn of a held point about +Z, frame by frame
struct XRVEHICLE_API FXRTurnTracker
{
	double MinRadiusCm = 3; // Closer to the axis the direction means nothing
	// deg. False = nothing to compare with yet, too close, or a tracking jump
	bool Step(const FVector& Point, bool bNewReference, double& OutDeg);
private:
	FVector Last = FVector::ZeroVector;
	bool bHaveLast = false;
};
