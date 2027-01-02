// Copyright GMTCK CX.
// 마커 하나를 실물의 기준점마다 대서 재고, 잰 점에 맞춰 차량을 배치함.
// 재는 동안에는 차가 움직이지 않음. AlignVehicle을 부를 때만 옮김.
// 결과는 수동 배치와 같아서 기존 저장·복원을 그대로 씀. 잰 값은 저장하지 않음.
#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "MRPointAlignmentComponent.generated.h"

class UMRAlignPointComponent;
class UMRPlacementComponent;
class UMRSubsystem;
class IXRTrackingSystem;

UCLASS(ClassGroup = (MR), meta=(BlueprintSpawnableComponent), DisplayName="MR Point Alignment")
class MRBASE_API UMRPointAlignmentComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UMRPointAlignmentComponent();

	/** 손에 들고 옮기는 마커 번호. 0이면 측정 안 함. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Point Alignment", meta=(ToolTip="Number of the marker held against each reference point. 0 turns measuring off. Use a number no other marker uses.", ClampMin="0")) int32 MeasuringMarkerId = 0;
	/** 한 방향에서 모을 표본 수. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Point Alignment", meta=(ToolTip="Marker samples taken from each viewing direction.", ClampMin="1")) int32 SamplesPerView = 30;
	/** 마커 깊이 오차는 보는 방향을 따라 생김. 두 방향에서 재서 줄임. 0이면 한 방향만 씀. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Point Alignment", meta=(ToolTip="Angle in degrees between the two viewing directions. 0 measures from one direction only.", ClampMin="0", ClampMax="90")) float MinViewAngle = 15.f;
	/** 표본의 RMS 흩어짐이 이보다 크면 버림(cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Point Alignment", meta=(ToolTip="Reject a measurement whose samples scatter more than this RMS distance, in cm.", ClampMin="0.01")) float MaxSpread = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Point Alignment", meta=(ToolTip="Seconds before an unfinished measurement is cancelled.", ClampMin="1")) float MeasureTimeout = 20.f;

	/** 불러온 차량의 기준점. Order 순서. */
	UFUNCTION(BlueprintPure, Category="MR|Point Alignment") TArray<UMRAlignPointComponent*> GetPoints() const;
	UFUNCTION(BlueprintCallable, Category="MR|Point Alignment", meta=(ToolTip="Measure the real position of this point with the measuring marker. The car does not move.")) bool StartMeasure(UMRAlignPointComponent* Point);
	UFUNCTION(BlueprintCallable, Category="MR|Point Alignment") void CancelMeasure();
	UFUNCTION(BlueprintPure, Category="MR|Point Alignment") bool IsMeasuring() const { return bMeasuring; }
	/** 정렬용 점을 모두 쟀는지 확인함. */
	UFUNCTION(BlueprintPure, Category="MR|Point Alignment") bool CanAlign() const;
	/** 잰 점에 차량을 맞춤. 점끼리 안 맞으면 차를 옮기지 않음. */
	UFUNCTION(BlueprintCallable, Category="MR|Point Alignment", meta=(ToolTip="Move the car so its reference points land on the measured points. Refused when the measurements disagree with the car's dimensions.")) bool AlignVehicle();
	UFUNCTION(BlueprintCallable, Category="MR|Point Alignment") void ClearReadings();
	/** 지금 차 위치 기준으로 실물 점이 얼마나 벗어났는지 구함. X 앞, Y 오른쪽, Z 위(cm). */
	UFUNCTION(BlueprintPure, Category="MR|Point Alignment", meta=(ToolTip="Offset from the car's point to the measured real point, along the car's axes in cm. False until the point is measured.")) bool GetPointError(const UMRAlignPointComponent* Point, FVector& Error) const;

	/** 점을 잴 때 표본의 RMS 흩어짐(cm). 재지 않았으면 음수. */
	float GetPointSpread(const UMRAlignPointComponent* Point) const;
	/** 잰 뒤에 추적 원점이 바뀌었으면 false. 그때의 오차 값은 뜻이 없음. */
	bool AreReadingsCurrent() const;
	/** 점 하나를 새로 잰 뒤, 차를 잰 점에 맞춘 뒤에 알림. 오차를 기록하는 쪽에서 씀. */
	TMulticastDelegate<void(const UMRAlignPointComponent&)> OnPointMeasured;
	FSimpleMulticastDelegate OnVehicleAligned;

	bool HasReadings() const { return !Readings.IsEmpty(); }
	FText GetMessage() const { return Message; }
	FText GetPointStatus(const UMRAlignPointComponent* Point) const;
	/** 마커와 보는 사람의 월드 위치로 표본 하나 추가함. */
	void AddSample(const FVector& MarkerWorld, const FVector& ViewerWorld);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION() void HandleMarkerPose(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size);
	UMRPlacementComponent* FindPlacement() const;
	void FinishMeasure();
	void TimeoutMeasure();
	void StopMeasure();
	void Report(const FString& Text);
	/** 월드 좌표가 실물의 같은 자리를 가리키는 조건. 하나라도 바뀌면 이전 측정은 쓸 수 없음. */
	struct FTrackingOrigin
	{
		FTransform Pawn;
		int32 Session = 0;
		int32 Recenter = 0;
	};
	FTrackingOrigin CurrentOrigin() const;
	/** 측정 뒤 기준이 바뀌었으면 표본과 측정값을 버리고 true. */
	bool DropReadingsIfOriginMoved();
	void HandleRecenter() { ++RecenterCount; }
	void HandleTrackingOriginChanged(const IXRTrackingSystem*) { ++RecenterCount; }

	struct FReading
	{
		FVector Position = FVector::ZeroVector;
		float Spread = 0.f;
	};
	TMap<TWeakObjectPtr<const UMRAlignPointComponent>, FReading> Readings;
	FTrackingOrigin ReadingOrigin;
	int32 RecenterCount = 0;
	FDelegateHandle RecenterHandle;
	FDelegateHandle OriginHandle;
	TWeakObjectPtr<const UMRAlignPointComponent> ActivePoint;
	bool bMeasuring = false;
	TArray<FVector> FirstSamples;
	TArray<FVector> SecondSamples;
	FVector FirstView = FVector::ZeroVector;
	FTimerHandle TimeoutTimer;
	FText Message;
	UPROPERTY(Transient) TObjectPtr<UMRSubsystem> Subsystem;
};
