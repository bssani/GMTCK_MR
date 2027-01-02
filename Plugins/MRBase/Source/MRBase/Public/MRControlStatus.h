// Copyright GMTCK CX.
#pragma once
#include "CoreMinimal.h"
enum class EMRControlStage : uint8 { Starting, NoHeadset, Waiting, Settling, Aligned, Adjusted, Saving, Idle };
enum class EMRControlRestore : uint8 { World, Markers, New, Saved };
struct FMRControlStatus
{
	EMRControlStage Stage = EMRControlStage::Idle;
	EMRControlRestore Restore = EMRControlRestore::New;
	TArray<int32> RequiredMarkers;
	TArray<int32> MissingMarkers;
	float OriginMovement = 0.f;
	float Progress = 0.f;
	float SettleSeconds = 1.5f;
};
struct FMRControlStatusText
{
	FString Title;
	FString Detail;
};
MRBASE_API FMRControlStatusText MRDescribeControlStatus(const FMRControlStatus& State);
MRBASE_API FString MRMissingMarkerNames(const FMRControlStatus& State);
