// Copyright GMTCK CX.

// 작업 메뉴별로 통합 창 표시함.
// 기능에서 등록한 설정으로 행을 만듦.
// 다른 입력으로 바뀐 값도 현재 상태를 읽어 표시함.
// MR·깊이·노출·속도는 여기서 등록함.
// MR.Tuning으로 열고 닫음.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "MRTuningWindowComponent.generated.h"

class SWidget;
class SWindow;
class UMRTuningSubsystem;
class UMRControlPanelWidget;
class UMRPlacementComponent;
class UMRMarkerProfile;
class UMRVehicleProfile;
class UMRVehicleLoaderComponent;
class APostProcessVolume;

UENUM(BlueprintType)
enum class EMRControlPage : uint8
{
	Vehicle, Calibration
};

/** 정렬 상태 표시등 등급. 표시 전용. */
enum class EMRAlignmentTone : uint8 { Pending, Attention, Aligned, Error };

UCLASS(ClassGroup = (MR), meta = (BlueprintSpawnableComponent), DisplayName = "MR Tuning Window")
class MRBASE_API UMRTuningWindowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMRTuningWindowComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Tuning Window") bool bOpenOnBeginPlay = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Tuning Window") FVector2D WindowSize = FVector2D(480.f, 820.f);
	/** 통합 창 시작 위치(픽셀). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Tuning Window", meta=(ToolTip="Initial desktop position of the unified control window, in pixels.")) FVector2D WindowPosition = FVector2D(40.f, 60.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Tuning Window") FText WindowTitle;

	UFUNCTION(BlueprintCallable, Category = "MR|Tuning Window") void OpenWindow();
	UFUNCTION(BlueprintCallable, Category = "MR|Tuning Window") void CloseWindow();
	UFUNCTION(BlueprintCallable, Category = "MR|Tuning Window") void ToggleWindow();
	UFUNCTION(BlueprintPure,     Category = "MR|Tuning Window") bool IsWindowOpen() const;
	UFUNCTION(BlueprintCallable, Category = "MR|UI") void SelectPage(EMRControlPage Page);
	UFUNCTION(BlueprintPure, Category = "MR|UI") EMRControlPage GetActivePage() const { return ActivePage; }
	void OpenAdvancedWindow();
	void HideAdvancedWindow();
	bool IsAdvancedWindowOpen() const { return AdvancedWindow.IsValid() && bAdvancedVisible; }
	int32 AdvancedTab = 0;
	void StartCalibration();
	UFUNCTION(BlueprintCallable, Category = "MR|UI", meta=(ToolTip="Click twice within five seconds to delete the loaded group alignment. Vehicle-specific saves remain unchanged.")) void ResetSharedAlignment();
	bool IsSharedAlignmentResetArmed() const;
	FText GetSharedAlignmentResetLabel() const;
	void StartInitialAlignment();
	void CancelInitialAlignment();
	bool IsInitialAlignmentPending() const;
	bool CanStartInitialAlignment() const;
	void PlaceManually();
	bool ConfirmCalibration();
	bool SaveCalibration();
	void RequestAlignmentSave();
	bool CanConfirmCalibration() const;
	bool CanSaveCalibration() const;
	int32 GetCalibrationPhase() const;
	FText GetCalibrationMessage() const;
	FText GetAlignmentStatus(const UMRVehicleLoaderComponent* Loader) const;
	/** 헤더 표시등용 정렬 상태와 등급. */
	FText GetAlignmentState(const UMRVehicleLoaderComponent* Loader, EMRAlignmentTone& OutTone) const;
	UMRPlacementComponent* FindPlacement() const;
	bool HasCalibrationError() const { return bAlignmentSaveFailed; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void FinishInitialAlignment();
	void CaptureSessionIdentity(UMRPlacementComponent* Placement);
	UFUNCTION() void HandleDisplayModeChanged(bool bMixedReality);
	void CaptureExposureBaseline();
	float GetExposurePreset(bool bMR) const;
	void SetExposurePreset(bool bMR, float Value);
	TWeakObjectPtr<APostProcessVolume> ExposureVolume;
	float BaselineExposure = 0.f;
	bool bBaselineExposureOverride = false;
	bool bHasMRExposure = false;
	bool bHasVRExposure = false;
	float MRExposure = 0.f;
	float VRExposure = 0.f;
	bool bExposureModeMR = false;
	FTimerHandle InitialAlignmentTimer;
	FTransform InitialEyeReference;
	FTransform InitialModelOffset;
	FTransform InitialVehicleRelativePose;
	FSoftObjectPath InitialModelClass;
	UFUNCTION() void HandleManualPlacementRequest();
	UMRTuningSubsystem* GetTuning() const;
	void RegisterCoreTunables();
	void RebuildContent();
	TSharedRef<SWidget> BuildPanel();

	/** Slate 창은 EndPlay에서 직접 닫음. */
	TSharedPtr<SWindow> Window;
	TSharedPtr<SWindow> AdvancedWindow;
	bool bAdvancedVisible = false;
	FDelegateHandle TunablesChangedHandle;
	EMRControlPage ActivePage = EMRControlPage::Calibration;
	mutable TWeakObjectPtr<UMRPlacementComponent> CachedPlacement;
	TWeakObjectPtr<UMRPlacementComponent> ResetPlacement;
	FName ResetGroup;
	double ResetDeadline = 0.0;
	// 기준이 바뀌면 확인 무효화함. 옛 위치로 돌아와도 복구하지 않음.
	mutable int32 CalibrationPhase = 0;
	mutable FText CalibrationMessage;
	FText DoorsMessage;
	bool bAlignmentSaveFailed = false;
	TWeakObjectPtr<UMRPlacementComponent> CalibrationPlacement;
	TWeakObjectPtr<UMRMarkerProfile> CalibrationProfile;
	TWeakObjectPtr<UMRVehicleProfile> CalibrationVehicleProfile;
	TWeakObjectPtr<AActor> CalibrationVehicle;
	FTransform ConfirmedPose;
	UPROPERTY(Transient) TObjectPtr<UMRControlPanelWidget> ControlWidget;
};
