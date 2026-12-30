// Copyright GMTCK CX.

#include "MRHandTracking.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Features/IModularFeatures.h"
#include "HeadMountedDisplayTypes.h"
#include "IHandTracker.h"
#include "IOpenXRHMD.h"
#include "IXRTrackingSystem.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// Not a console variable: a value typed at the console outranks one set by code, and the tuning window would then
	// silently stop moving the hands.
	FVector GHeadFrameOffset = FVector::ZeroVector;

	IHandTracker* FindTracker()
	{
		IModularFeatures& Features = IModularFeatures::Get();
		const FName Feature = IHandTracker::GetModularFeatureName();
		if (Features.GetModularFeatureImplementationCount(Feature) == 0)
		{
			return nullptr;
		}
		return &Features.GetModularFeature<IHandTracker>(Feature);
	}

	// 세션이 멈추면 엔진이 추적 여부를 갱신하지 않아 마지막 손이 계속 잡힌 것으로 남음(OpenXRHandTracking.cpp:248).
	bool IsHandSessionStopped()
	{
		const IOpenXRHMD* OpenXR = GEngine && GEngine->XRSystem.IsValid() ? GEngine->XRSystem->GetIOpenXRHMD() : nullptr;
		return OpenXR && !OpenXR->IsRunning();
	}
}

bool MRHands::IsTrackerPresent()
{
	return FindTracker() != nullptr;
}

bool MRHands::HasReceivedHandData(EControllerHand Hand)
{
	IHandTracker* Tracker = FindTracker();
	if (!Tracker)
	{
		return false;
	}

	// OpenXRHandTracking answers false here until the runtime has marked the hand active once (XrHandJointLocationsEXT
	// isActive), and true from then on even while the hand is lost — exactly the difference this reports.
	TArray<FVector> Positions;
	TArray<FQuat> Rotations;
	TArray<float> Radii;
	bool bIsTracked = false;
	return Tracker->GetAllKeypointStates(Hand, Positions, Rotations, Radii, bIsTracked);
}

FVector MRHands::GetOffset()
{
	return GHeadFrameOffset;
}

void MRHands::SetOffset(const FVector& HeadFrameOffset)
{
	GHeadFrameOffset = HeadFrameOffset;
}

bool MRHands::GetHeadTransform(const UWorld* World, FTransform& OutHead)
{
	const APlayerCameraManager* Camera = World ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr;
	if (!Camera)
	{
		return false;
	}
	OutHead = FTransform(Camera->GetCameraRotation(), Camera->GetCameraLocation());
	return true;
}

bool MRHands::GetJoints(const UWorld* World, EControllerHand Hand, TArray<FVector>& OutPositions, TArray<FQuat>& OutRotations, TArray<float>& OutRadii)
{
	IHandTracker* Tracker = FindTracker();
	if (!Tracker || IsHandSessionStopped())
	{
		return false;
	}

	bool bIsTracked = false;
	if (!Tracker->GetAllKeypointStates(Hand, OutPositions, OutRotations, OutRadii, bIsTracked)
		|| !bIsTracked || OutPositions.Num() < EHandKeypointCount)
	{
		return false;
	}

	if (!GHeadFrameOffset.IsNearlyZero())
	{
		FTransform Head;
		if (GetHeadTransform(World, Head))
		{
			const FVector WorldOffset = Head.GetRotation().RotateVector(GHeadFrameOffset);
			for (FVector& Position : OutPositions)
			{
				Position += WorldOffset;
			}
		}
	}
	return true;
}

const TArray<MRHands::FBone>& MRHands::GetBones()
{
	static const TArray<FBone> Bones = []
	{
		TArray<FBone> Result;
		const EHandKeypoint Runs[][2] = {
			{EHandKeypoint::ThumbMetacarpal, EHandKeypoint::ThumbTip},
			{EHandKeypoint::IndexMetacarpal, EHandKeypoint::IndexTip},
			{EHandKeypoint::MiddleMetacarpal, EHandKeypoint::MiddleTip},
			{EHandKeypoint::RingMetacarpal, EHandKeypoint::RingTip},
			{EHandKeypoint::LittleMetacarpal, EHandKeypoint::LittleTip}
		};
		for (const auto& Run : Runs)
		{
			const int32 First = static_cast<int32>(Run[0]);
			const int32 Last = static_cast<int32>(Run[1]);
			Result.Add({static_cast<int32>(EHandKeypoint::Wrist), First});
			for (int32 Index = First; Index < Last; ++Index) { Result.Add({Index, Index + 1}); }
		}
		return Result;
	}();
	return Bones;
}

float MRHands::GetJointRadius(const TArray<float>& Radii, int32 Index, float Scale)
{
	const float Radius = Radii.IsValidIndex(Index) && FMath::IsFinite(Radii[Index]) && Radii[Index] >= 0.f ? Radii[Index] : 0.5f;
	return FMath::Max(Radius, 0.15f) * (FMath::IsFinite(Scale) ? FMath::Clamp(Scale, 0.1f, 5.f) : 1.f);
}
