// Copyright GMTCK CX.
//
// MRHands — the one place MRBase reads tracked hand joints.
//
// The engine's hand tracker (XR_EXT_hand_tracking) reports joints in world space. On the XR-4 the joints were seen
// sitting off the real hand in passthrough (2026-09-14: the H skeleton floated above the hand), although the pawn,
// its camera and the joints were checked to share one tracking origin — so the gap comes from the tracking data or
// the render position, not from MRBase's transforms. Every hand consumer reads through here, so one correction,
// measured against a marker, moves the debug skeleton and any virtual hand together.
//
// The correction is a translation in the viewer's head frame (X forward, Y right, Z up, cm): a sensor that sits off
// the eyes shifts the hands along with the head, not along with the room.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class UWorld;

namespace MRHands
{
	struct FBone { int32 Start; int32 End; };

	/** 손 표시에서 같은 뼈 연결과 반지름 사용함. */
	MRBASE_API const TArray<FBone>& GetBones();
	MRBASE_API float GetJointRadius(const TArray<float>& Radii, int32 Index, float Scale);

	/** Tracked joints of one hand in world space, correction applied. False while the hand is not tracked — the
	 *  tracker keeps returning the last pose after a loss, and a frozen hand drawn in the air reads as a working one. */
	MRBASE_API bool GetJoints(const UWorld* World, EControllerHand Hand, TArray<FVector>& OutPositions, TArray<FQuat>& OutRotations, TArray<float>& OutRadii);

	/** Correction in the head frame (X forward, Y right, Z up), cm. */
	MRBASE_API FVector GetOffset();
	MRBASE_API void SetOffset(const FVector& HeadFrameOffset);

	/** The player's view in world space. False before a player camera exists. */
	MRBASE_API bool GetHeadTransform(const UWorld* World, FTransform& OutHead);

	/** True when a hand tracker plugin is present at all (not whether a hand is in view). */
	MRBASE_API bool IsTrackerPresent();

	/** True once the runtime has sent this hand's joints at least once this session, even if the hand is lost now.
	 *  False with a tracker present means the runtime has never reported the hand active — a runtime or headset
	 *  setting, not something the app can fix. */
	MRBASE_API bool HasReceivedHandData(EControllerHand Hand);
}
