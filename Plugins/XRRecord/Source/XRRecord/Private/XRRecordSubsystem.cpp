// Copyright GMTCK CX.
#include "XRRecordSubsystem.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EyeTrackerTypes.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "IEyeTracker.h"
#include "IOpenXRHMD.h"
#include "IHeadMountedDisplay.h"
#include "IXRTrackingSystem.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogXRRecord, Log, All);

namespace
{
	/** 열 이름이나 뜻을 바꾸면 올림. 읽는 쪽이 이 번호로 구분함. */
	constexpr int32 XRRecordFormat = 1;

	const TCHAR* const XRRecordFrameHeader =
		TEXT("t,unix_ms,frame,head_ok,head_x,head_y,head_z,head_pitch,head_yaw,head_roll,")
		TEXT("gaze_ok,gaze_x,gaze_y,gaze_z,gaze_dx,gaze_dy,gaze_dz,")
		TEXT("left_ok,left_palm_x,left_palm_y,left_palm_z,left_wrist_x,left_wrist_y,left_wrist_z,left_thumb_x,left_thumb_y,left_thumb_z,left_index_x,left_index_y,left_index_z,")
		TEXT("right_ok,right_palm_x,right_palm_y,right_palm_z,right_wrist_x,right_wrist_y,right_wrist_z,right_thumb_x,right_thumb_y,right_thumb_z,right_index_x,right_index_y,right_index_z,")
		TEXT("car_ok,car_x,car_y,car_z,car_pitch,car_yaw,car_roll");
	const TCHAR* const XRRecordEventHeader = TEXT("t,unix_ms,type,name,value,x,y,z,note");

	FString XRRecordVector(bool bValid, const FVector& V, int32 Digits = 3)
	{
		// 0을 쓰면 원점에 있었던 것으로 읽힘.
		return bValid && !V.ContainsNaN() ? FString::Printf(TEXT(",%.*f,%.*f,%.*f"), Digits, V.X, Digits, V.Y, Digits, V.Z) : FString(TEXT(",,,"));
	}
	FString XRRecordPose(bool bValid, const FTransform& Pose)
	{
		const FRotator R = Pose.Rotator();
		return XRRecordVector(bValid, Pose.GetLocation()) + XRRecordVector(bValid, FVector(R.Pitch, R.Yaw, R.Roll));
	}
	/** 세션이 끝난 뒤에도 엔진은 마지막 머리와 시선을 추적 중인 것처럼 줌. */
	bool XRRecordSessionStopped()
	{
		IXRTrackingSystem* XR = GEngine->XRSystem.Get();
		const IOpenXRHMD* OpenXR = XR ? XR->GetIOpenXRHMD() : nullptr;
		return OpenXR && !OpenXR->IsRunning();
	}
	FString XRRecordText(const FString& In)
	{
		// 쉼표·따옴표·줄바꿈이 든 라벨이 열을 밀지 않게 함.
		FString Out = In.Replace(TEXT("\r"), TEXT(" ")).Replace(TEXT("\n"), TEXT(" "));
		return Out.Contains(TEXT(",")) || Out.Contains(TEXT("\"")) ? TEXT("\"") + Out.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"") : Out;
	}
}

void UXRRecordSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// 손과 부품이 이번 프레임 값을 다 정한 뒤에 읽음. 일시정지 중에도 불림.
	TickHandle = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &UXRRecordSubsystem::HandleWorldTick);
}

void UXRRecordSubsystem::Deinitialize()
{
	StopRecording();
	FWorldDelegates::OnWorldTickEnd.Remove(TickHandle);
	Super::Deinitialize();
}

double UXRRecordSubsystem::SessionSeconds() const
{
	// 일시정지와 시간 배율에 영향받지 않음.
	return FPlatformTime::Seconds() - StartSeconds;
}

FString UXRRecordSubsystem::TimeCells() const
{
	// 다른 프로그램의 기록(Varjo Base 시선 로그, 영상)과 맞추려고 표준 시각도 씀.
	const double Seconds = SessionSeconds();
	const double UnixStart = (StartUtc - FDateTime(1970, 1, 1)).GetTotalMilliseconds();
	return FString::Printf(TEXT("%.4f,%.1f"), Seconds, UnixStart + Seconds * 1000.0);
}

bool UXRRecordSubsystem::StartRecording(int32 Participant)
{
	if (IsRecording()) { return false; }
	Problem.Reset();
	bWriteFailed = false;
	const UWorld* World = GetGameInstance()->GetWorld();
	ParticipantCode = FString::Printf(TEXT("P%03d"), FMath::Max(0, Participant));
	StartMap = MapName = World ? UWorld::RemovePIEPrefix(World->GetMapName()) : FString();
	const FString Root = RootFolder.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("XRRecord") : RootFolder;
	const FString Base = Root / ParticipantCode + TEXT("_") + FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"));
	IFileManager& Files = IFileManager::Get();
	// 같은 초에 다시 시작해도 앞 세션을 덮어쓰지 않음.
	Folder = Base;
	for (int32 Index = 2; Files.DirectoryExists(*Folder); ++Index) { Folder = FString::Printf(TEXT("%s_%d"), *Base, Index); }

	StartUtc = FDateTime::UtcNow();
	StartSeconds = FPlatformTime::Seconds();
	FrameCount = 0;
	FMemory::Memzero(TrackedCounts);
	Tasks.Reset();
	RunningTask.Reset();
	if (Files.MakeDirectory(*Folder, true))
	{
		IPlatformFile& Disk = FPlatformFileManager::Get().GetPlatformFile();
		Frames.Reset(Disk.OpenWrite(*(Folder / TEXT("frames.csv")), false, true));
		Events.Reset(Disk.OpenWrite(*(Folder / TEXT("events.csv")), false, true));
	}
	if (Frames && Events)
	{
		Write(*Frames, XRRecordFrameHeader);
		Write(*Events, XRRecordEventHeader);
	}
	if (!Frames || !Events || bWriteFailed || !WriteSession(false))
	{
		Close();
		Problem = TEXT("Not started. Could not write files.");
		UE_LOG(LogXRRecord, Warning, TEXT("%s %s"), *Problem, *FPaths::ConvertRelativePathToFull(Folder));
		Folder.Reset();
		return false;
	}
	UE_LOG(LogXRRecord, Log, TEXT("Recording to %s"), *FPaths::ConvertRelativePathToFull(Folder));
	AddEvent(TEXT("level"), MapName, 0, FVector::ZeroVector, FString());
	OnStarted.Broadcast();
	return true;
}

void UXRRecordSubsystem::StopRecording()
{
	if (!IsRecording() || bStopping) { return; }
	{
		TGuardValue<bool> Guard(bStopping, true);
		// 시작만 있고 끝이 없는 과제를 남기지 않음.
		FinishTask(TEXT("stop"));
		OnStopping.Broadcast();
	}
	if (bWriteFailed || !WriteSession(true))
	{
		Problem = TEXT("Last recording is incomplete. Could not write files.");
		UE_LOG(LogXRRecord, Warning, TEXT("%s %s"), *Problem, *FPaths::ConvertRelativePathToFull(Folder));
	}
	else
	{
		UE_LOG(LogXRRecord, Log, TEXT("Recorded %lld frames in %.1f s to %s"), FrameCount, SessionSeconds(), *FPaths::ConvertRelativePathToFull(Folder));
	}
	Close();
}

void UXRRecordSubsystem::Close()
{
	// 쓰기에 실패해 닫힐 때도 과제 시간이 계속 늘지 않게 함.
	if (FXRRecordTask* State = Tasks.Find(RunningTask); State && State->bRunning)
	{
		State->Seconds = static_cast<float>(SessionSeconds() - TaskStartSeconds);
		State->bRunning = false;
	}
	RunningTask.Reset();
	Frames.Reset();
	Events.Reset();
}

void UXRRecordSubsystem::Write(IFileHandle& File, const FString& Line)
{
	// 줄마다 바로 넘겨서 앱이 죽어도 남음. Flush는 디스크를 기다리며 화면을 멈추므로 쓰지 않음.
	const FTCHARToUTF8 Utf8(*(Line + TEXT("\n")));
	bWriteFailed |= bFailWritesForTest || !File.Write(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
}

void UXRRecordSubsystem::AddEvent(FName Type, const FString& Name, double Value, FVector Vector, const FString& Note)
{
	if (!IsRecording()) { return; }
	Write(*Events, TimeCells() + TEXT(",") + XRRecordText(Type.ToString()) + TEXT(",") + XRRecordText(Name)
		+ FString::Printf(TEXT(",%.4f"), Value) + XRRecordVector(true, Vector) + TEXT(",") + XRRecordText(Note));
}

bool UXRRecordSubsystem::StartTask(const FString& Task)
{
	if (!IsRecording() || IsTaskRunning() || Task.IsEmpty()) { return false; }
	FXRRecordTask& State = Tasks.FindOrAdd(Task);
	++State.Attempt;
	State.Seconds = 0.f;
	State.Rating = 0;
	State.bRunning = true;
	RunningTask = Task;
	TaskStartSeconds = SessionSeconds();
	AddEvent(TEXT("task_start"), Task, State.Attempt, FVector::ZeroVector, FString());
	return !bWriteFailed;
}

bool UXRRecordSubsystem::EndTask()
{
	if (!IsTaskRunning()) { return false; }
	FinishTask(TEXT("end"));
	return !bWriteFailed;
}

void UXRRecordSubsystem::FinishTask(const TCHAR* Reason)
{
	if (!IsTaskRunning()) { return; }
	const FString Task = RunningTask;
	FXRRecordTask& State = Tasks.FindChecked(Task);
	State.Seconds = static_cast<float>(SessionSeconds() - TaskStartSeconds);
	State.bRunning = false;
	RunningTask.Reset();
	AddEvent(TEXT("task_end"), Task, State.Seconds, FVector::ZeroVector, FString::Printf(TEXT("attempt=%d reason=%s"), State.Attempt, Reason));
}

bool UXRRecordSubsystem::RateTask(const FString& Task, int32 Rating)
{
	FXRRecordTask* State = Tasks.Find(Task);
	// 하지 않은 과제를 고른 채 누른 평점을 막음.
	if (!IsRecording() || !State || State->bRunning || Rating < 1 || Rating > RatingMax) { return false; }
	if (State->Rating == Rating) { return !bWriteFailed; }
	State->Rating = Rating;
	AddEvent(TEXT("rating"), Task, Rating, FVector::ZeroVector, FString::Printf(TEXT("attempt=%d scale=1-%d"), State->Attempt, RatingMax));
	return !bWriteFailed;
}

bool UXRRecordSubsystem::AddComment(const FString& Task, const FString& Comment)
{
	const FString Text = Comment.TrimStartAndEnd();
	if (!IsRecording() || Text.IsEmpty()) { return false; }
	// note를 의견만으로 채우려고 몇 번째 시도인지는 value에 씀.
	AddEvent(TEXT("comment"), Task, GetTask(Task).Attempt, FVector::ZeroVector, Text);
	return !bWriteFailed;
}

FXRRecordTask UXRRecordSubsystem::GetTask(const FString& Task) const
{
	FXRRecordTask State = Tasks.FindRef(Task);
	if (State.bRunning) { State.Seconds = static_cast<float>(SessionSeconds() - TaskStartSeconds); }
	return State;
}

void UXRRecordSubsystem::ReadHeadAndGaze(FXRRecordFrame& Frame) const
{
	if (XRRecordSessionStopped()) { return; }
	// 플레이어 카메라는 일시정지하면 멈추므로 추적값을 직접 읽음.
	IXRTrackingSystem* XR = GEngine->XRSystem.Get();
	FQuat Rotation;
	FVector Position;
	if (XR && XR->IsTracking(IXRTrackingSystem::HMDDeviceId) && XR->GetCurrentPose(IXRTrackingSystem::HMDDeviceId, Rotation, Position))
	{
		Frame.bHead = true;
		Frame.Head = FTransform(Rotation, Position) * XR->GetTrackingToWorldTransform();
	}
	FEyeTrackerGazeData Gaze;
	// 놓친 뒤에도 마지막 시선을 계속 주므로 상태를 같이 봄.
	if (GEngine->EyeTrackingDevice.IsValid() && GEngine->EyeTrackingDevice->GetEyeTrackerStatus() == EEyeTrackerStatus::Tracking
		&& GEngine->EyeTrackingDevice->GetEyeTrackerGazeData(Gaze) && !Gaze.GazeDirection.IsNearlyZero())
	{
		Frame.bGaze = true;
		Frame.GazeOrigin = Gaze.GazeOrigin;
		Frame.GazeDirection = Gaze.GazeDirection.GetSafeNormal();
	}
}

void UXRRecordSubsystem::HandleWorldTick(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (!IsRecording() || !World || World != GetGameInstance()->GetWorld()) { return; }
	const FString NowMap = UWorld::RemovePIEPrefix(World->GetMapName());
	if (NowMap != MapName)
	{
		MapName = NowMap;
		AddEvent(TEXT("level"), MapName, 0, FVector::ZeroVector, FString());
	}

	FXRRecordFrame Frame;
	ReadHeadAndGaze(Frame);
	OnGather.Broadcast(*World, Frame);
	// 받는 쪽에서 기록을 끝낼 수 있음.
	if (!IsRecording()) { return; }

	FString Line = TimeCells() + FString::Printf(TEXT(",%lld,%d"), FrameCount, Frame.bHead ? 1 : 0);
	Line += XRRecordPose(Frame.bHead, Frame.Head);
	Line += FString::Printf(TEXT(",%d"), Frame.bGaze ? 1 : 0) + XRRecordVector(Frame.bGaze, Frame.GazeOrigin);
	Line += XRRecordVector(Frame.bGaze, Frame.GazeDirection, 5);
	for (const FXRRecordFrame::FHand& Hand : Frame.Hands)
	{
		Line += FString::Printf(TEXT(",%d"), Hand.bTracked ? 1 : 0);
		for (const FVector* Point : { &Hand.Palm, &Hand.Wrist, &Hand.ThumbTip, &Hand.IndexTip }) { Line += XRRecordVector(Hand.bTracked, *Point); }
	}
	Line += FString::Printf(TEXT(",%d"), Frame.bCar ? 1 : 0) + XRRecordPose(Frame.bCar, Frame.Car);
	Write(*Frames, Line);

	++FrameCount;
	const bool Tracked[] = { Frame.bHead, Frame.bGaze, Frame.Hands[0].bTracked, Frame.Hands[1].bTracked };
	for (int32 Index = 0; Index < 4; ++Index) { TrackedCounts[Index] += Tracked[Index] ? 1 : 0; }

	if (bWriteFailed)
	{
		// 디스크가 찬 채로 기록 중이라고 보이면 세션을 통째로 잃음.
		Close();
		Problem = TEXT("Recording stopped. Could not write files.");
		UE_LOG(LogXRRecord, Error, TEXT("%s %s"), *Problem, *FPaths::ConvertRelativePathToFull(Folder));
	}
}

bool UXRRecordSubsystem::WriteSession(bool bComplete) const
{
	const TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetNumberField(TEXT("format"), XRRecordFormat);
	// 이 값이 false로 남아 있으면 정상 종료하지 못한 세션임.
	Json->SetBoolField(TEXT("complete"), bComplete);
	Json->SetStringField(TEXT("participant"), ParticipantCode);
	Json->SetStringField(TEXT("start_utc"), StartUtc.ToIso8601());
	Json->SetStringField(TEXT("level"), StartMap);
	IXRTrackingSystem* XR = GEngine->XRSystem.Get();
	IHeadMountedDisplay* Headset = XR ? XR->GetHMDDevice() : nullptr;
	Json->SetStringField(TEXT("headset"), Headset ? Headset->GetHMDName().ToString() : TEXT("none"));
	Json->SetStringField(TEXT("runtime"), XR ? XR->GetVersionString() : TEXT("none"));
	Json->SetBoolField(TEXT("eye_tracker"), GEngine->EyeTrackingDevice.IsValid() && GEngine->EyeTrackingDevice->GetEyeTrackerStatus() != EEyeTrackerStatus::NotConnected);
	Json->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString());
	Json->SetStringField(TEXT("units"), TEXT("cm, degrees, Unreal world axes (X forward, Y right, Z up)"));
	if (bComplete)
	{
		Json->SetNumberField(TEXT("seconds"), SessionSeconds());
		Json->SetNumberField(TEXT("frames"), static_cast<double>(FrameCount));
		const TCHAR* Names[] = { TEXT("head"), TEXT("gaze"), TEXT("left_hand"), TEXT("right_hand") };
		const TSharedRef<FJsonObject> Share = MakeShared<FJsonObject>();
		for (int32 Index = 0; Index < 4; ++Index) { Share->SetNumberField(Names[Index], FrameCount > 0 ? double(TrackedCounts[Index]) / FrameCount : 0.0); }
		Json->SetObjectField(TEXT("tracked_share"), Share);
	}
	FString Text;
	// 바로 덮어쓰다 실패하면 시작할 때 쓴 내용까지 잃음.
	const FString Path = Folder / TEXT("session.json"), Temporary = Path + TEXT(".tmp");
	return FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Text))
		&& FFileHelper::SaveStringToFile(Text, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& IFileManager::Get().Move(*Path, *Temporary);
}

FText UXRRecordSubsystem::GetStatus() const
{
	if (!Problem.IsEmpty()) { return FText::FromString(Problem); }
	if (!IsRecording()) { return FText::FromString(Folder.IsEmpty() ? FString(TEXT("Not recording")) : TEXT("Saved ") + FPaths::GetCleanFilename(Folder)); }
	// 시선이나 손이 0%인 것을 세션이 끝나기 전에 알 수 있게 함.
	const auto Share = [this](int32 Index) { return FrameCount > 0 ? FMath::RoundToInt(100.0 * TrackedCounts[Index] / FrameCount) : 0; };
	const int32 Seconds = FMath::FloorToInt32(SessionSeconds());
	return FText::FromString(FString::Printf(TEXT("%s · %d:%02d · gaze %d%% · hands L %d%% R %d%%"), *ParticipantCode, Seconds / 60, Seconds % 60, Share(1), Share(2), Share(3)));
}
