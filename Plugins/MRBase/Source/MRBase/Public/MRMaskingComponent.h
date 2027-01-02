// Copyright GMTCK CX.
//
// UMRMaskingComponent — applies the masking state to the PP_MR material.
// The subsystem owns the on/off state; this component owns the ASSET reference (Material Parameter
// Collection), keeping the subsystem asset-agnostic / portable.
//
// Masking = the Custom-Depth "window into the real world". It does NOT use depth estimation, so it is
// immune to the reflective / dark-interior problems that make depth occlusion unusable in a car.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MRMaskingComponent.generated.h"

class UMRSubsystem;
class UMaterialParameterCollection;

UCLASS(ClassGroup = (MR), meta = (BlueprintSpawnableComponent), DisplayName = "MR Masking")
class MRBASE_API UMRMaskingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMRMaskingComponent();

	/** The PP_MRParameters collection that PP_MR reads (MRBase content: /MRBase/Core/Materials/). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Masking") TObjectPtr<UMaterialParameterCollection> MaskParameters;

	/** Scalar parameter name inside that collection. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Masking") FName MaskParameterName = TEXT("MRMask");

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UMRSubsystem* GetMR() const;

	UFUNCTION() void HandleMaskingChanged(bool bEnabled);
	void ApplyMasking(bool bEnabled);

	UPROPERTY(Transient) TObjectPtr<UMRSubsystem> Subsystem;
};
