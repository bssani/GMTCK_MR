// Copyright GMTCK CX.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MRTypes.h"
#include "MRMarkerFollower.generated.h"

class UMRSubsystem;
class UTextRenderComponent;
struct FMRMarkerEntry;

UENUM(BlueprintType)
enum class EMRMarkerWhenLost : uint8
{
	Hold,
	Hide
};

UCLASS(Blueprintable, meta=(DisplayName="MR Marker Follower"))
class MRBASE_API AMRMarkerFollower : public AActor
{
	GENERATED_BODY()

public:
	AMRMarkerFollower();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Marker Follower", meta=(ToolTip="Marker number printed on the physical marker. Zero leaves this actor inactive.", ClampMin="0"))
	int32 MarkerId = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Marker Follower", meta=(ToolTip="Requested tracking mode. Dynamic follows moving objects; Stationary favors fixed objects."))
	EMRMarkerTrackingMode TrackingMode = EMRMarkerTrackingMode::Dynamic;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Marker Follower", meta=(ToolTip="Follow marker poses. Turn off to hold the current actor transform."))
	bool bFollow = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Marker Follower", meta=(ToolTip="Actor origin relative to the marker, in centimeters and degrees. Applied before the marker world pose."))
	FTransform MarkerToActor = FTransform::Identity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Marker Follower", meta=(ToolTip="Hold the last pose or hide until the marker is observed again."))
	EMRMarkerWhenLost WhenLost = EMRMarkerWhenLost::Hold;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Marker Follower", meta=(ToolTip="Show the marker number and runtime tracking mode above the actor."))
	bool bShowLabel = true;

	UFUNCTION(BlueprintCallable, Category="MR|Marker Follower", meta=(ToolTip="Resume on the next marker pose, or hold the current actor transform."))
	void SetFollow(bool bEnable);
	UFUNCTION(BlueprintCallable, Category="MR|Marker Follower", meta=(ToolTip="Request a tracking mode after this marker has been detected. Failed requests retry on the next pose."))
	void SetTrackingMode(EMRMarkerTrackingMode Mode);
	UFUNCTION(BlueprintPure, Category="MR|Marker Follower", meta=(ToolTip="Whether this actor has observed its marker without a subsequent loss."))
	bool IsMarkerTracked() const { return bTracked; }
	UFUNCTION(BlueprintImplementableEvent, Category="MR|Marker Follower")
	void OnMarkerFound();
	UFUNCTION(BlueprintImplementableEvent, Category="MR|Marker Follower")
	void OnMarkerLost();

	virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 자기 마커를 관측할 때마다 불림. 기본은 액터 전체가 마커를 따라감. */
	virtual void ReceiveMarkerPose(const FTransform& Marker);
	UFUNCTION() virtual void HandleMarkerLost(int32 Id);
	/** 라벨 끝에 덧붙일 상태. */
	virtual FString GetLabelNote() const { return FString(); }

private:
	UPROPERTY(Transient) TObjectPtr<UMRSubsystem> Subsystem;
	UPROPERTY(VisibleAnywhere, Category="MR|Marker Follower") TObjectPtr<UTextRenderComponent> Label;
	bool bTracked = false;
	bool bObserved = false;
	bool bCanConfigure = false;
	bool bModePending = true;
	bool bModeApplied = false;
	bool bWarnedTrackingOff = false;
	bool bTrackingEnabled = false;

	UFUNCTION() void HandleMarkerPose(int32 Id, FVector Position, FRotator Rotation, FVector2D Size);
	UFUNCTION() void HandleTrackingChanged(bool bEnabled);
	void TryApplyTrackingMode();
	void UpdateLabel();
	bool FindCalibrationEntry(FMRMarkerEntry& OutEntry) const;
};
