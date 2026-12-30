// Copyright GMTCK CX.
// 실물 짐의 마커를 따라가며 가상 차량에 닿으면 빨갛게 표시함.
// 가상 트렁크는 실물 짐을 막지 못하므로 눈으로 알 수 있게 함.
#pragma once

#include "CoreMinimal.h"
#include "MRMarkerFollower.h"
#include "MRMarkerCargo.generated.h"

class UMaterialInterface;
class UMeshComponent;

UCLASS(Blueprintable, meta=(DisplayName="MR Marker Cargo"))
class MRBASE_API AMRMarkerCargo : public AMRMarkerFollower
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Marker Cargo", meta=(ToolTip="Contact shallower than this is not shown, in cm. Keeps cargo resting on the trunk floor from turning red when the marker shakes. Measured in from each cargo face, so tilted edges and corners allow up to 1.7 times this.", ClampMin="0"))
	float Tolerance = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Marker Cargo", meta=(ToolTip="Drawn over the cargo while it touches the vehicle. Empty shows contact on the label only."))
	TObjectPtr<UMaterialInterface> ContactOverlay;

	UFUNCTION(BlueprintPure, Category="MR|Marker Cargo", meta=(ToolTip="Whether this cargo touches the vehicle."))
	bool IsTouching() const { return bTouching; }
	UFUNCTION(BlueprintPure, Category="MR|Marker Cargo", meta=(ToolTip="Name of the vehicle mesh this cargo touches. Empty when nothing is touched."))
	FString GetTouchedPart() const { return TouchedPart; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual FString GetLabelNote() const override;

private:
	bool bTouching = false;
	FString TouchedPart;
	TWeakObjectPtr<const UMeshComponent> TouchedMesh;
	double LastTouchTime = 0.0;

	/** 지금 닿은 차량 메시. 여럿이면 표시하던 것을 유지함. */
	const UMeshComponent* FindTouchedMesh() const;
	void SetTouching(bool bNewTouching);
};
