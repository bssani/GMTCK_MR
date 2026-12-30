// Copyright GMTCK CX.
// 앵커 아래 차량을 교체함. 앵커 위치는 유지함.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MRTypes.h"
#include "MRVehicleLoaderComponent.generated.h"

class UMRVehicleProfile;
class UMRVehicleCatalog;
class UMRSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMROnVehicleLoaded, UMRVehicleProfile*, Profile);

UCLASS(ClassGroup = (MR), meta = (BlueprintSpawnableComponent), DisplayName = "MR Vehicle Loader")
class MRBASE_API UMRVehicleLoaderComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMRVehicleLoaderComponent();

	/** 로드할 차량 프로필. 프로젝트 애셋 사용함. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Vehicle", meta=(ToolTip="Vehicle profile to load beneath the calibrated anchor.")) TObjectPtr<UMRVehicleProfile> Profile;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Vehicle") bool bLoadOnBeginPlay = true;

	/** 차량 순환에 사용할 목록. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Vehicle", meta=(ToolTip="Available vehicles for direct selection or cycling.")) TObjectPtr<UMRVehicleCatalog> Catalog;

	/** 차량 부착 대상. 비우면 소유자의 루트 사용함. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "MR|Vehicle", meta=(ToolTip="Attachment anchor. Empty uses the owning actor root.")) TObjectPtr<USceneComponent> AttachTarget;

	/** 새 차량 준비 후 교체함. 앵커는 유지함. */
	UFUNCTION(BlueprintCallable, Category = "MR|Vehicle", meta=(ToolTip="Prepare a replacement before changing the current vehicle. Failure preserves the accepted vehicle.")) void LoadVehicle(UMRVehicleProfile* NewProfile);
	UFUNCTION(BlueprintCallable, Category = "MR|Vehicle") void UnloadVehicle();

	// 목록 끝에서는 처음 항목으로 돌아감.
	UFUNCTION(BlueprintCallable, Category = "MR|Vehicle") void NextVehicle();
	UFUNCTION(BlueprintCallable, Category = "MR|Vehicle") void PreviousVehicle();

	UFUNCTION(BlueprintPure, Category = "MR|Vehicle") AActor* GetSpawnedVehicle() const { return SpawnedVehicle; }
	UFUNCTION(BlueprintPure, Category = "MR|Vehicle") int32 GetVehicleIndex() const { return VehicleIndex; }

	UFUNCTION(BlueprintCallable, Category = "MR|Vehicle") bool SelectVehicle(int32 Index);
	UFUNCTION(BlueprintPure, Category = "MR|Vehicle") FString GetLastFailureReason() const { return LastFailureReason; }
	UPROPERTY(BlueprintAssignable, Category = "MR|Vehicle") FMROnVehicleLoaded OnVehicleLoaded;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool TryLoadVehicle(UMRVehicleProfile* NewProfile);
	bool Fail(const FString& Reason);
	USceneComponent* ResolveAttachTarget();

	/** 새 마커 프로필 적용함. 없으면 이전 값도 비움. */
	void SyncMarkerProfile();

	/** 로드한 프로필에 맞춰 목록 순번 갱신함. */
	void SyncVehicleIndex();

	/** 현재 선택을 Subsystem에 게시함. */
	void ReportStatus();

	UPROPERTY(Transient) TObjectPtr<AActor> SpawnedVehicle;
	UPROPERTY(Transient) FString LastFailureReason;
	UPROPERTY(Transient) TObjectPtr<UMRSubsystem> Subsystem;

	UFUNCTION() void HandleViewerAction(EMRViewerAction Action);

	void CycleVehicle(int32 Step);

	UPROPERTY(Transient) int32 VehicleIndex = 0;
};
