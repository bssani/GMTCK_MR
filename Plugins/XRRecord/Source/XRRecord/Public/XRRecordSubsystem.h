// Copyright GMTCK CX.
// 세션 하나를 Saved/XRRecord/<참가자_시각>/ 폴더에 저장함. VR과 MR이 같은 형식을 씀.
//   session.json  기기·런타임·시작 시각, 끝나면 추적 비율
//   frames.csv    매 프레임의 머리·시선·손·차량
//   events.csv    정렬 오차, 마커 끊김처럼 가끔 생기는 일
// 머리와 시선은 직접 읽고, 손과 차량은 프로젝트마다 달라 OnGather로 받음.
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "XRRecordSubsystem.generated.h"

/** 한 프레임. 월드 좌표, cm. 추적하지 못한 값은 빈칸으로 저장함. */
struct FXRRecordFrame
{
	struct FHand
	{
		bool bTracked = false;
		FVector Palm = FVector::ZeroVector;
		FVector Wrist = FVector::ZeroVector;
		FVector ThumbTip = FVector::ZeroVector;
		FVector IndexTip = FVector::ZeroVector;
	};
	bool bHead = false;
	FTransform Head;
	/** 두 눈을 합친 시선 하나. */
	bool bGaze = false;
	FVector GazeOrigin = FVector::ZeroVector;
	FVector GazeDirection = FVector::ForwardVector;
	FHand Hands[2]; // 왼손, 오른손
	/** 차량 원점. 실물 벅과 비교할 때 모든 값을 이 좌표로 바꿈. */
	bool bCar = false;
	FTransform Car;
};

UCLASS(DisplayName = "XR Record")
class XRRECORD_API UXRRecordSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 이름 대신 번호만 받음. 파일에 개인을 알 수 있는 글자를 남기지 않기 위함. */
	UFUNCTION(BlueprintCallable, Category="XR|Record", meta=(ToolTip="Start a new session folder for this participant number. Refused while recording or when the files cannot be created.")) bool StartRecording(int32 Participant);
	UFUNCTION(BlueprintCallable, Category="XR|Record") void StopRecording();
	UFUNCTION(BlueprintPure, Category="XR|Record") bool IsRecording() const { return Frames.IsValid(); }
	/** 기록 중이 아니면 버림. */
	UFUNCTION(BlueprintCallable, Category="XR|Record", meta=(ToolTip="Add a row to events.csv. Ignored when not recording.")) void AddEvent(FName Type, const FString& Name, double Value, FVector Vector, const FString& Note);
	/** 지금 또는 마지막 세션의 폴더. */
	UFUNCTION(BlueprintPure, Category="XR|Record") FString GetFolder() const { return Folder; }
	UFUNCTION(BlueprintPure, Category="XR|Record") FText GetStatus() const;

	/** 프로젝트가 손과 차량을 채움. */
	TMulticastDelegate<void(const UWorld&, FXRRecordFrame&)> OnGather;
	/** 기록이 열려 있는 동안 불림. 시작과 끝의 상태를 AddEvent로 남기는 곳임. */
	FSimpleMulticastDelegate OnStarted;
	FSimpleMulticastDelegate OnStopping;

	/** 비우면 Saved/XRRecord. 시험에서 바꿈. */
	FString RootFolder;

private:
	void HandleWorldTick(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void ReadHeadAndGaze(FXRRecordFrame& Frame) const;
	double SessionSeconds() const;
	FString TimeCells() const;
	void Write(IFileHandle& File, const FString& Line);
	bool WriteSession(bool bComplete) const;
	void Close();

	TUniquePtr<IFileHandle> Frames;
	TUniquePtr<IFileHandle> Events;
	bool bWriteFailed = false;
	bool bStopping = false;
	FString Folder;
	FString ParticipantCode;
	FString StartMap;
	FString MapName;
	FString Problem;
	FDateTime StartUtc;
	double StartSeconds = 0;
	int64 FrameCount = 0;
	/** 머리, 시선, 왼손, 오른손을 추적한 프레임 수. */
	int64 TrackedCounts[4] = {};
	FDelegateHandle TickHandle;
};
