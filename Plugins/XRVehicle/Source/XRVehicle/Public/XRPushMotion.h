#pragma once

#include "CoreMinimal.h"
#include "XRHandTarget.h"

// One-axis part pushed by tracked hands. No engine objects, so every rule is testable.
// Axis space: +Z = rotation axis (deg) or slide direction (cm). Box: +Y = front face, -Y = back face.
struct XRVEHICLE_API FXRPushMotion
{
	// ── Setup ──
	bool bSlide = false;
	FTransform Box; // Contact box at value 0, axis space, no scale
	FVector HalfSizeCm = FVector(20, 1, 10);
	double RingWidthCm = 0; // Above 0: round, open in the middle (steering wheel). Outer radius = HalfSizeCm.X
	double Min = 0, Max = 90, Value = 0;
	bool bAllowFace[2] = {true, true}; // Front, back
	bool bIndexTipOnly = false;
	bool bLocked = false;
	bool bBusy[2] = {false, false}; // Hand holds something: no push now, nor until it is clear of the box
	bool bReturn = false;
	double RestValue = 0, ReturnSpeed = 10, MaxSpeed = 720; // Value units per second
	double MinLeverCm = 3; // Closer to the axis a push has no useful direction
	double EdgeMarginCm = 0.5;
	double BreakDepthCm = 20; // Deeper than this: visible hand lets go
	double RearmCm = 2; // Hand must be this far from the box before a new push
	double ResumeDistanceCm = 5, LostHoldSeconds = 0.5;

	// ── Result ──
	bool IsTouching(int32 Hand) const { return Hands[Hand].Face != INDEX_NONE; }
	bool IsIgnored(int32 Hand) const { return Hands[Hand].bIgnored; }
	int32 GetFace(int32 Hand) const { return Hands[Hand].Face; }
	FVector GetStop(int32 Hand) const { return Hands[Hand].Stop; } // Axis space, cm
	int32 GetPushDirection(int32 Hand) const { return Hands[Hand].Direction; } // This touch pushes toward Max = +1, Min = -1. Also when locked. 0 = neither

	void Advance(const FXRHandSample (&Input)[2], double DeltaSeconds); // Points in axis space
	void Reset();
	// Thumb and index on opposite sides of the box: about to pinch, not a push. Points in axis space
	bool IsStraddled(const FXRHandSample& Hand) const;
	FTransform ValueTransform(double InValue) const;
	// Value change per cm of push at a box point, 0 = axis goes through the face there. deg/cm or cm/cm
	double PushEffect(int32 Face, const FVector& BoxPoint = FVector::ZeroVector) const;
	// Box points to push, with the direction there: +1 toward Max, -1 toward Min. Middle of the face, or
	// both ends when the axis runs through the middle. Empty = this face cannot move the part
	TArray<TPair<FVector, int32>, TInlineAllocator<4>> PushPoints(int32 Face) const;

private:
	struct FHandState
	{
		int32 Face = INDEX_NONE;
		uint32 Crossed = 0; // Points that entered through Face; others never push
		bool bIgnored = false, bHavePrevious = false;
		double LostSeconds = 0;
		int32 Direction = 0;
		FVector Previous[XRHandPointCount] = {};
		FVector Stop = FVector::ZeroVector;
	};
	FHandState Hands[2];
	double PreviousValue = 0;
	int32 Driver = INDEX_NONE;

	bool Uses(int32 Point) const { return !bIndexTipOnly || Point == XRHandIndexTip; }
	FVector ToBox(const FVector& Point, double InValue) const;
	double Gap(const FVector& BoxPoint, int32 Face, double Radius) const;
	double Slope(int32 Face, const FVector& Point) const; // Gap change by value: cm/cm or cm/rad. 0 = too close to the axis
	bool Beside(const FVector& BoxPoint, double Margin) const;
	bool NearBox(const FXRHandSample& Hand, double Margin) const;
	void Release(FHandState& State, const FXRHandSample& Hand);
	void UpdateContact(FHandState& State, const FXRHandSample& Hand, bool bHandBusy, double DeltaSeconds);
	bool SolvePush(const FHandState& State, const FXRHandSample& Hand, double& OutValue) const;
};
