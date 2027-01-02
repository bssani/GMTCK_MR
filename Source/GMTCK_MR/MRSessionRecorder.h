// Copyright GMTCK CX.
// XRRecord에 이 프로젝트의 손·차량·정렬 오차를 넘기고, 조작을 고급 설정 창에 등록함.
// MRBase와 XRRecord는 서로 모르므로 둘을 잇는 코드는 여기에 둠.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MRSessionRecorder.generated.h"

class AMRVehicleRoot;
class IXRTrackingSystem;
class UMRAlignPointComponent;
class UMRPointAlignmentComponent;
class UMRSubsystem;
class UXRRecordSubsystem;
struct FXRRecordFrame;

UCLASS(Config=Game)
class GMTCK_MR_API UMRSessionRecorder : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 과제 이름. 파일에도 이 이름으로 남음. 비우면 Task 1~5. */
	UPROPERTY(Config) TArray<FString> Tasks;

private:
	void RegisterRows();
	void RegisterTaskRows();
	const FString& Task() const { return TaskNames[SelectedTask]; }
	FText GetTaskStatus() const;
	/** 저장 버튼을 누르지 않은 의견도 다음 과제나 다음 사람에게 넘어가기 전에 남김. */
	void SaveComment();
	/** 디스크가 차서 기록이 멈췄고 의견만 창에 남음. */
	bool HasLostComment() const;
	void DropComment();
	void HandleGather(const UWorld& World, FXRRecordFrame& Frame);
	void HandleStarted();
	void HandleStopping();
	void HandleWorldTearDown(UWorld* World);
	void HandlePointMeasured(const UMRAlignPointComponent& Point);
	void HandleVehicleAligned();
	void HandleRecenter();
	void HandleTrackingOriginChanged(const IXRTrackingSystem*) { HandleRecenter(); }
	UFUNCTION() void HandleMarkerPose(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size);
	UFUNCTION() void HandleMarkerLost(int32 MarkerId);
	UFUNCTION() void HandleMarkerTracking(bool bOn);

	/** 맵이나 차량이 바뀌면 새 것을 따라감. */
	void FindVehicle(const UWorld& World);
	void WatchPoints(UMRPointAlignmentComponent* NewPoints);
	void WriteState();
	void WriteAlignment(const TCHAR* Reason);
	void WritePoint(const UMRAlignPointComponent& Point, const TCHAR* Reason);

	UPROPERTY(Transient) TObjectPtr<UXRRecordSubsystem> Record;
	UPROPERTY(Transient) TObjectPtr<UMRSubsystem> MR;
	TWeakObjectPtr<AMRVehicleRoot> Root;
	TWeakObjectPtr<UMRPointAlignmentComponent> Points;
	TWeakObjectPtr<const AActor> RecordedVehicle;
	bool bVehicleRecorded = false;
	TOptional<bool> RecordedMR;
	TSet<int32> VisibleMarkers;
	int32 RecordedSession = 0;
	int32 Participant = 1;
	TArray<FString> TaskNames;
	int32 SelectedTask = 0;
	FString Comment;
};
