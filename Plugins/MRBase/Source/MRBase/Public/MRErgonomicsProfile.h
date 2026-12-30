// Copyright GMTCK CX.
//
// UMRErgonomicsProfile — the percentile seating references for one vehicle (Evaluation / HF).
//
// Package data, authored per program alongside the vehicle. Linked from UMRVehicleProfile so it
// swaps with the car. The eye/hip points are vehicle-local; the ergonomics component turns them into
// a viewpoint move (VR) or a vehicle move (MR).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MRTypes.h"
#include "MRErgonomicsProfile.generated.h"

UCLASS(BlueprintType, DisplayName = "MR Ergonomics Profile")
class MRBASE_API UMRErgonomicsProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Ordered so cycling reads naturally, e.g. 5th → 50th → 95th. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MR|Ergonomics") TArray<FMRManikinPosition> Positions;

	UFUNCTION(BlueprintPure, Category = "MR|Ergonomics") bool IsValidPosition(int32 Index) const
	{
		return Positions.IsValidIndex(Index);
	}
};
