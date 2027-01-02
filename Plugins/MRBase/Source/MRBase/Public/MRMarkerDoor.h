// Copyright GMTCK CX.
// 실물 문에 붙인 마커에서 열린 각도만 뽑아 가상 문을 경첩으로 돌림.
// 마커 자세를 그대로 따라가면 문이 떨리거나 경첩에서 벗어나 보임.
#pragma once

#include "CoreMinimal.h"
#include "MRMarkerFollower.h"
#include "MRMarkerDoor.generated.h"

UCLASS(Blueprintable, meta=(DisplayName="MR Marker Door"))
class MRBASE_API AMRMarkerDoor : public AMRMarkerFollower
{
	GENERATED_BODY()

public:
	AMRMarkerDoor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MR|Marker Door", meta=(ToolTip="Put the door mesh here, in its closed position. This part turns around the actor's Z axis."))
	TObjectPtr<USceneComponent> Mover;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Marker Door", meta=(ToolTip="Smallest angle in degrees. 0 is closed.", ClampMin="-180", ClampMax="180"))
	float MinAngle = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Marker Door", meta=(ToolTip="Largest angle in degrees. 0 is closed.", ClampMin="-180", ClampMax="180"))
	float MaxAngle = 90.f;

	/** 실물 문이 닫힌 지금의 마커 위치를 0도로 잡고 저장함. 실패하면 이전 기준 유지함. */
	UFUNCTION(BlueprintCallable, Category="MR|Marker Door", meta=(ToolTip="Use the marker's position now as closed, and save it on this PC. Close the real door first."))
	bool SetClosed(FString& OutProblem);
	UFUNCTION(BlueprintPure, Category="MR|Marker Door") bool HasClosedPosition() const { return bHasClosed; }
	UFUNCTION(BlueprintPure, Category="MR|Marker Door", meta=(ToolTip="Angle from closed, in degrees.")) float GetOpenAngle() const { return OpenAngle; }

	/** 월드의 모든 문에 SetClosed를 부르고 창에 보일 결과를 돌려줌. */
	static FText SetAllClosed(UWorld* World);

	virtual void BeginPlay() override;
#if WITH_EDITOR
	virtual bool CanEditChange(const FProperty* Property) const override;
#endif

protected:
	virtual void ReceiveMarkerPose(const FTransform& Marker) override;
	virtual void HandleMarkerLost(int32 Id) override;
	virtual FString GetLabelNote() const override;

private:
	/** 최근 마커 월드 위치. 한 프레임 값의 흔들림이 닫힌 기준에 굳지 않게 평균 냄. */
	TArray<FVector> Samples;
	double LastSampleTime = 0.0;
	bool bHasClosed = false;
	bool bClosedLoaded = false;
	float ClosedAngle = 0.f;
	float OpenAngle = 0.f;

	/** 경첩 둘레에서 본 마커 방향(deg). 경첩에 너무 가까우면 false. */
	bool FindMarkerAngle(const FVector& MarkerWorld, float& OutAngle) const;
	void UpdateDoor(const FVector& MarkerWorld);
	void LoadClosed();
	FName GetSaveKey() const;
};
