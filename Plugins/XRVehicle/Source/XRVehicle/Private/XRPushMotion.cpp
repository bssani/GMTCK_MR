#include "XRPushMotion.h"

namespace
{
	constexpr double TouchToleranceCm = 0.01;
	constexpr double ReleaseGapCm = 0.2; // Avoid touch flicker on the surface
	constexpr double EdgeHysteresisCm = 1;
	double FaceSign(int32 Face) { return Face == 0 ? 1 : -1; }
}

FTransform FXRPushMotion::ValueTransform(double InValue) const
{
	return bSlide ? FTransform(FVector(0, 0, InValue)) : FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(InValue)));
}

FVector FXRPushMotion::ToBox(const FVector& Point, double InValue) const
{
	return Box.InverseTransformPositionNoScale(ValueTransform(InValue).InverseTransformPositionNoScale(Point));
}

double FXRPushMotion::Gap(const FVector& BoxPoint, int32 Face, double Radius) const
{
	return FaceSign(Face) * BoxPoint.Y - HalfSizeCm.Y - Radius;
}

double FXRPushMotion::Slope(int32 Face, const FVector& Point) const
{
	const FVector N = Box.GetRotation().RotateVector(FVector(0, FaceSign(Face), 0));
	const double Radians = FMath::DegreesToRadians(Value);
	const double A = N.X * Point.X + N.Y * Point.Y, B = N.X * Point.Y - N.Y * Point.X;
	const double Result = bSlide ? -N.Z : -A * FMath::Sin(Radians) + B * FMath::Cos(Radians);
	return FMath::Abs(Result) < (bSlide ? 0.1 : MinLeverCm) ? 0 : Result;
}

bool FXRPushMotion::Beside(const FVector& BoxPoint, double Margin) const
{
	if (RingWidthCm > 0)
	{
		const double Radius = FMath::Sqrt(BoxPoint.X * BoxPoint.X + BoxPoint.Z * BoxPoint.Z);
		return Radius <= HalfSizeCm.X + Margin && Radius >= HalfSizeCm.X - RingWidthCm - Margin;
	}
	return FMath::Abs(BoxPoint.X) <= HalfSizeCm.X + Margin && FMath::Abs(BoxPoint.Z) <= HalfSizeCm.Z + Margin;
}

bool FXRPushMotion::NearBox(const FXRHandSample& Hand, double Margin) const
{
	for (int32 I = 0; I < XRHandPointCount; ++I)
	{
		if (!Uses(I)) { continue; }
		const FVector P = ToBox(Hand.Points[I], Value);
		const double Reach = Margin + Hand.Radii[I];
		if (Beside(P, Reach) && FMath::Abs(P.Y) < HalfSizeCm.Y + Reach) { return true; }
	}
	return false;
}

bool FXRPushMotion::IsStraddled(const FXRHandSample& Hand) const
{
	const FVector Thumb = ToBox(Hand.Points[XRHandThumbTip], Value), Index = ToBox(Hand.Points[XRHandIndexTip], Value);
	return Hand.bTracked && Thumb.Y * Index.Y < 0 && Beside(Thumb, 1) && Beside(Index, 1);
}

double FXRPushMotion::PushEffect(int32 Face, const FVector& BoxPoint) const
{
	const FVector N = Box.GetRotation().RotateVector(FVector(0, FaceSign(Face), 0));
	if (bSlide) { return FMath::Abs(N.Z) < 0.1 ? 0 : -1 / N.Z; }
	const FVector Point = Box.TransformPositionNoScale(BoxPoint + FVector(0, FaceSign(Face) * HalfSizeCm.Y, 0));
	const double Lever = -FVector::DotProduct(N, FVector::CrossProduct(FVector::UpVector, Point)); // cm/rad
	return FMath::Abs(Lever) < MinLeverCm ? 0 : FMath::RadiansToDegrees(1 / Lever);
}

TArray<TPair<FVector, int32>, TInlineAllocator<4>> FXRPushMotion::PushPoints(int32 Face) const
{
	TArray<TPair<FVector, int32>, TInlineAllocator<4>> Points;
	auto Try = [&](const FVector& Point) { if (const double Effect = PushEffect(Face, Point); Effect != 0) { Points.Emplace(Point, Effect > 0 ? 1 : -1); } };
	Try(FVector::ZeroVector);
	if (!Points.IsEmpty()) { return Points; }
	for (const FVector& End : {FVector(HalfSizeCm.X, 0, 0), FVector(-HalfSizeCm.X, 0, 0), FVector(0, 0, HalfSizeCm.Z), FVector(0, 0, -HalfSizeCm.Z)}) { Try(End * 0.8); }
	return Points;
}

void FXRPushMotion::Reset()
{
	Hands[0] = Hands[1] = FHandState();
	Driver = INDEX_NONE;
	PreviousValue = Value;
}

void FXRPushMotion::Release(FHandState& State, const FXRHandSample& Hand)
{
	const int32 Face = State.Face;
	State.Face = INDEX_NONE;
	State.Crossed = 0;
	State.bIgnored = false;
	if (Face == INDEX_NONE || !NearBox(Hand, RearmCm)) { return; }
	// A finger still behind the face would pull the part back on the way out
	for (int32 I = 0; I < XRHandPointCount; ++I)
	{
		if (Uses(I) && Gap(ToBox(Hand.Points[I], Value), Face, Hand.Radii[I]) < -TouchToleranceCm) { State.bIgnored = true; return; }
	}
}

void FXRPushMotion::UpdateContact(FHandState& State, const FXRHandSample& Hand, bool bHandBusy, double DeltaSeconds)
{
	if (bHandBusy) { State = FHandState(); State.bIgnored = true; return; }
	if (!Hand.bTracked)
	{
		// Lost tracking is a pause, not a release
		State.LostSeconds += DeltaSeconds;
		if (State.LostSeconds > LostHoldSeconds) { State = FHandState(); }
		return;
	}
	const bool bResumed = State.LostSeconds > 0;
	State.LostSeconds = 0;
	double Moved = 0;
	for (int32 I = 0; I < XRHandPointCount; ++I)
	{
		if (Uses(I)) { Moved = FMath::Max(Moved, FVector::Dist(Hand.Points[I], State.Previous[I])); }
	}
	if (State.bIgnored) { State.bIgnored = NearBox(Hand, RearmCm); return; }
	if (!State.bHavePrevious || (bResumed && (State.Face == INDEX_NONE || Moved > ResumeDistanceCm)))
	{
		// Path unknown: only a touch that was already there may go on
		const bool bWasTouching = State.Face != INDEX_NONE;
		State = FHandState();
		State.bIgnored = NearBox(Hand, bWasTouching ? RearmCm : 0);
		return;
	}

	uint32 Crossing[2] = {0, 0};
	double FirstEntry[2] = {2, 2}; // Fraction of this frame
	for (int32 I = 0; I < XRHandPointCount; ++I)
	{
		if (!Uses(I)) { continue; }
		const FVector Now = ToBox(Hand.Points[I], Value), Before = ToBox(State.Previous[I], PreviousValue);
		for (int32 Face = 0; Face < 2; ++Face)
		{
			const double GapNow = Gap(Now, Face, Hand.Radii[I]), GapBefore = Gap(Before, Face, Hand.Radii[I]);
			if (State.Face == Face && (GapNow > ReleaseGapCm || !Beside(Now, EdgeMarginCm + EdgeHysteresisCm))) { State.Crossed &= ~(1u << I); }
			if (!bAllowFace[Face] || GapBefore < -TouchToleranceCm || GapNow >= 0) { continue; }
			// Entry point on the face plane, so a fast hand cannot skip a thin part
			const double Fraction = FMath::Clamp(GapBefore / (GapBefore - GapNow), 0.0, 1.0);
			if (Beside(FMath::Lerp(Before, Now, Fraction), 0) && Beside(Now, EdgeMarginCm + EdgeHysteresisCm))
			{
				Crossing[Face] |= 1u << I;
				FirstEntry[Face] = FMath::Min(FirstEntry[Face], Fraction);
			}
		}
	}
	if (State.Face != INDEX_NONE)
	{
		State.Crossed |= Crossing[State.Face];
		if (State.Crossed == 0) { Release(State, Hand); }
	}
	else if (Crossing[0] || Crossing[1])
	{
		State.Face = FirstEntry[0] <= FirstEntry[1] ? 0 : 1;
		State.Crossed = Crossing[State.Face];
	}
}

bool FXRPushMotion::SolvePush(const FHandState& State, const FXRHandSample& Hand, double& OutValue) const
{
	// Gap(v) = N·(point moved into the part at v) - K. Find v where the gap becomes 0
	const FVector N = Box.GetRotation().RotateVector(FVector(0, FaceSign(State.Face), 0));
	const double Plane = FVector::DotProduct(N, Box.GetLocation()) + HalfSizeCm.Y;
	const double Radians = FMath::DegreesToRadians(Value);
	double Direction = 0, Deepest = 0, Best = 0;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 I = 0; I < XRHandPointCount; ++I)
		{
			if (!(State.Crossed & (1u << I))) { continue; }
			const FVector& Q = Hand.Points[I];
			const double Depth = -Gap(ToBox(Q, Value), State.Face, Hand.Radii[I]);
			if (Depth <= 0) { continue; }
			const double K = Plane + Hand.Radii[I];
			const double A = N.X * Q.X + N.Y * Q.Y, B = N.X * Q.Y - N.Y * Q.X;
			const double PointSlope = Slope(State.Face, Q);
			if (PointSlope == 0) { continue; }
			// Pass 0: deepest point sets the direction. Pass 1: farthest move in that direction
			if (Pass == 0) { if (Depth > Deepest) { Deepest = Depth; Direction = FMath::Sign(PointSlope); } continue; }
			if (FMath::Sign(PointSlope) != Direction) { continue; }
			double Step;
			if (bSlide) { Step = Depth / FMath::Abs(PointSlope); }
			else
			{
				const double Reach = FMath::Sqrt(A * A + B * B), Target = K - N.Z * Q.Z;
				if (Reach <= FMath::Abs(Target)) { continue; }
				// Slope is non-zero with the gap negative: next root in Direction is at Phase -/+ acos
				const double Root = FMath::Atan2(B, A) - Direction * FMath::Acos(Target / Reach);
				double Delta = FMath::Fmod((Root - Radians) * Direction, UE_DOUBLE_TWO_PI);
				if (Delta < 0) { Delta += UE_DOUBLE_TWO_PI; }
				Step = FMath::RadiansToDegrees(Delta);
				if (Step > 180) { continue; }
			}
			Best = FMath::Max(Best, Step);
		}
		if (Direction == 0) { return false; }
	}
	OutValue = Value + Direction * Best;
	return Best > 0;
}

void FXRPushMotion::Advance(const FXRHandSample (&Input)[2], double DeltaSeconds)
{
	const double Step = MaxSpeed * DeltaSeconds;
	const bool bHeldWhileLost = (Hands[0].Face != INDEX_NONE && !Input[0].bTracked) || (Hands[1].Face != INDEX_NONE && !Input[1].bTracked);
	if (bReturn && !bLocked && !bHeldWhileLost) { Value = FMath::FInterpConstantTo(Value, RestValue, DeltaSeconds, ReturnSpeed); }

	// ── 1) Which face does each hand touch ──
	for (int32 H = 0; H < 2; ++H) { UpdateContact(Hands[H], Input[H], bBusy[H], DeltaSeconds); }
	if (Driver != INDEX_NONE && (Hands[Driver].Face == INDEX_NONE || !Input[Driver].bTracked)) { Driver = INDEX_NONE; }
	for (int32 H = 0; H < 2 && Driver == INDEX_NONE; ++H)
	{
		if (Hands[H].Face != INDEX_NONE && Input[H].bTracked) { Driver = H; }
	}

	// ── 2) Move the part out of the hand. First hand decides the face; the other face only stops ──
	if (Driver != INDEX_NONE && !bLocked)
	{
		const double Start = Value;
		double Target = Value;
		for (int32 H = 0; H < 2; ++H)
		{
			double Solved;
			if (Input[H].bTracked && Hands[H].Face == Hands[Driver].Face && SolvePush(Hands[H], Input[H], Solved)
				&& FMath::Abs(Solved - Start) > FMath::Abs(Target - Start)) { Target = Solved; }
		}
		Value = FMath::Clamp(FMath::Clamp(Target, Start - Step, Start + Step), Min, Max);
	}

	// ── 3) What is left is how far the visible hand must stay back ──
	for (int32 H = 0; H < 2; ++H)
	{
		FHandState& State = Hands[H];
		State.Stop = FVector::ZeroVector;
		if (!Input[H].bTracked) { continue; }
		if (State.Face != INDEX_NONE)
		{
			double Depth = 0;
			for (int32 I = 0; I < XRHandPointCount; ++I)
			{
				if (!(State.Crossed & (1u << I))) { continue; }
				const double PointDepth = -Gap(ToBox(Input[H].Points[I], Value), State.Face, Input[H].Radii[I]);
				if (PointDepth <= Depth) { continue; }
				Depth = PointDepth;
				State.Direction = FMath::RoundToInt32(FMath::Sign(Slope(State.Face, Input[H].Points[I])));
			}
			if (Depth > BreakDepthCm) { Release(State, Input[H]); State.bIgnored = true; }
			else
			{
				const FVector Normal = ValueTransform(Value).TransformVectorNoScale(Box.TransformVectorNoScale(FVector(0, FaceSign(State.Face), 0)));
				State.Stop = Normal * Depth;
			}
		}
		for (int32 I = 0; I < XRHandPointCount; ++I) { State.Previous[I] = Input[H].Points[I]; }
		State.bHavePrevious = true;
	}
	PreviousValue = Value;
}
