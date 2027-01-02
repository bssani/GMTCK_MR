// Copyright GMTCK CX.
#include "MRSessionRecorder.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HeadMountedDisplayTypes.h"
#include "Misc/CoreDelegates.h"
#include "MRAlignPointComponent.h"
#include "MRHandTracking.h"
#include "MRPlacementComponent.h"
#include "MRPointAlignmentComponent.h"
#include "MRSubsystem.h"
#include "MRTuningSubsystem.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "MRVehicleRoot.h"
#include "XRRecordSubsystem.h"
#include "XRTrackingSystemBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRSessionRecorder, Log, All);

void UMRSessionRecorder::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Record = Collection.InitializeDependency<UXRRecordSubsystem>();
	MR = Collection.InitializeDependency<UMRSubsystem>();
	Collection.InitializeDependency<UMRTuningSubsystem>();
	if (!Record || !MR) { return; }
	Record->OnGather.AddUObject(this, &UMRSessionRecorder::HandleGather);
	Record->OnStarted.AddUObject(this, &UMRSessionRecorder::HandleStarted);
	Record->OnStopping.AddUObject(this, &UMRSessionRecorder::HandleStopping);
	MR->OnMarkerDetected.AddDynamic(this, &UMRSessionRecorder::HandleMarkerPose);
	MR->OnMarkerMoved.AddDynamic(this, &UMRSessionRecorder::HandleMarkerPose);
	MR->OnMarkerLost.AddDynamic(this, &UMRSessionRecorder::HandleMarkerLost);
	MR->OnMarkerTrackingChanged.AddDynamic(this, &UMRSessionRecorder::HandleMarkerTracking);
	FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UMRSessionRecorder::HandleWorldTearDown);
	FCoreDelegates::VRHeadsetRecenter.AddUObject(this, &UMRSessionRecorder::HandleRecenter);
	FXRTrackingSystemDelegates::OnXRTrackingOriginChanged.AddUObject(this, &UMRSessionRecorder::HandleTrackingOriginChanged);
	// 같은 이름이 둘이면 기록에서 구분할 수 없음.
	for (const FString& Name : Tasks) { if (!Name.TrimStartAndEnd().IsEmpty()) { TaskNames.AddUnique(Name.TrimStartAndEnd()); } }
	if (TaskNames.IsEmpty()) { for (int32 Index = 1; Index <= 5; ++Index) { TaskNames.Add(FString::Printf(TEXT("Task %d"), Index)); } }
	RegisterRows();
	RegisterTaskRows();
}

void UMRSessionRecorder::Deinitialize()
{
	if (Record)
	{
		Record->StopRecording();
		DropComment();
		Record->OnGather.RemoveAll(this);
		Record->OnStarted.RemoveAll(this);
		Record->OnStopping.RemoveAll(this);
	}
	if (MR)
	{
		MR->OnMarkerDetected.RemoveAll(this);
		MR->OnMarkerMoved.RemoveAll(this);
		MR->OnMarkerLost.RemoveAll(this);
		MR->OnMarkerTrackingChanged.RemoveAll(this);
	}
	FWorldDelegates::OnWorldBeginTearDown.RemoveAll(this);
	FCoreDelegates::VRHeadsetRecenter.RemoveAll(this);
	FXRTrackingSystemDelegates::OnXRTrackingOriginChanged.RemoveAll(this);
	WatchPoints(nullptr);
	if (UMRTuningSubsystem* Tuning = GetGameInstance()->GetSubsystem<UMRTuningSubsystem>()) { Tuning->UnregisterOwner(this); }
	Super::Deinitialize();
}

void UMRSessionRecorder::RegisterRows()
{
	UMRTuningSubsystem* Tuning = GetGameInstance()->GetSubsystem<UMRTuningSubsystem>();
	if (!Tuning) { return; }
	const auto Make = [this](FName Id, EMRTunableKind Kind)
	{
		FMRTunable T;
		T.Id = Id;
		T.Kind = Kind;
		T.Owner = this;
		return T;
	};
	FMRTunable Status = Make("Record.Status", EMRTunableKind::Readout);
	Status.Text = [this] { return Record->GetStatus(); };
	Tuning->Register(MoveTemp(Status));

	// 저장하지 않음. 지난번 번호가 남아 있으면 다른 사람의 기록으로 섞임.
	FMRTunable Number = Make("Record.Participant", EMRTunableKind::Float);
	Number.Min = 1.f; Number.Max = 999.f; Number.Delta = 1.f; Number.Default = 1.f;
	Number.Get = [this] { return static_cast<float>(Participant); };
	Number.Set = [this](float Value) { Participant = FMath::RoundToInt(Value); };
	Tuning->Register(MoveTemp(Number));

	FMRTunable Start = Make("Record.Start", EMRTunableKind::Action);
	// 시작하면 의견 칸이 비므로, 저장하지 못한 의견을 먼저 옮겨 적게 함.
	Start.Invoke = [this] { if (!HasLostComment()) { Record->StartRecording(Participant); } };
	Start.IsEnabled = [this] { return !Record->IsRecording() && !HasLostComment(); };
	Tuning->Register(MoveTemp(Start));

	FMRTunable Stop = Make("Record.Stop", EMRTunableKind::Action);
	Stop.Invoke = [this] { Record->StopRecording(); };
	Stop.IsEnabled = [this] { return Record->IsRecording(); };
	Tuning->Register(MoveTemp(Stop));
}

void UMRSessionRecorder::RegisterTaskRows()
{
	UMRTuningSubsystem* Tuning = GetGameInstance()->GetSubsystem<UMRTuningSubsystem>();
	if (!Tuning) { return; }
	const auto Make = [this](FName Id, EMRTunableKind Kind)
	{
		FMRTunable T;
		T.Id = Id;
		T.Kind = Kind;
		T.Owner = this;
		return T;
	};
	FMRTunable Which = Make("Record.Task", EMRTunableKind::Choice);
	for (const FString& Name : TaskNames) { Which.Options.Add(FText::FromString(Name)); }
	Which.Get = [this] { return static_cast<float>(SelectedTask); };
	Which.Set = [this](float Value)
	{
		const int32 Index = FMath::RoundToInt(Value);
		if (Record->IsTaskRunning() || Index == SelectedTask || !TaskNames.IsValidIndex(Index)) { return; }
		SaveComment();
		// 쓰지 못한 의견이 다른 과제의 것으로 보이지 않게 함.
		if (!Comment.IsEmpty()) { return; }
		SelectedTask = Index;
	};
	Which.IsEnabled = [this] { return !Record->IsTaskRunning(); };
	Tuning->Register(MoveTemp(Which));

	FMRTunable Status = Make("Record.TaskStatus", EMRTunableKind::Readout);
	Status.Text = [this] { return GetTaskStatus(); };
	Tuning->Register(MoveTemp(Status));

	FMRTunable Start = Make("Record.TaskStart", EMRTunableKind::Action);
	Start.Invoke = [this]
	{
		SaveComment();
		// 쓰지 못한 의견이 다음 시도의 것으로 저장되지 않게 함.
		if (!Comment.IsEmpty()) { return; }
		Record->StartTask(Task());
	};
	Start.IsEnabled = [this] { return Record->IsRecording() && !Record->IsTaskRunning(); };
	Tuning->Register(MoveTemp(Start));

	FMRTunable End = Make("Record.TaskEnd", EMRTunableKind::Action);
	End.Invoke = [this] { Record->EndTask(); };
	End.IsEnabled = [this] { return Record->IsTaskRunning(); };
	Tuning->Register(MoveTemp(End));

	FMRTunable Rating = Make("Record.Rating", EMRTunableKind::Choice);
	for (int32 Value = 1; Value <= UXRRecordSubsystem::RatingMax; ++Value) { Rating.Options.Add(FText::AsNumber(Value)); }
	// 받지 않았으면 -1이라 아무것도 선택되지 않음.
	Rating.Get = [this] { return static_cast<float>(Record->GetTask(Task()).Rating - 1); };
	Rating.Set = [this](float Value) { Record->RateTask(Task(), FMath::RoundToInt(Value) + 1); };
	Rating.IsEnabled = [this] { const FXRRecordTask State = Record->GetTask(Task()); return Record->IsRecording() && State.Attempt > 0 && !State.bRunning; };
	Tuning->Register(MoveTemp(Rating));

	FMRTunable Said = Make("Record.Comment", EMRTunableKind::Entry);
	Said.Text = [this] { return FText::FromString(Comment); };
	Said.SetText = [this](const FString& Value) { Comment = Value; };
	Said.Invoke = [this] { SaveComment(); };
	// 꺼진 칸에서는 글자를 선택해 복사할 수 없음.
	Said.IsEnabled = [this] { return Record->IsRecording() || HasLostComment(); };
	Tuning->Register(MoveTemp(Said));
}

FText UMRSessionRecorder::GetTaskStatus() const
{
	if (HasLostComment()) { return FText::FromString(TEXT("The comment was not saved. Copy it, then empty the box.")); }
	if (!Record->IsRecording()) { return FText::FromString(TEXT("Not recording")); }
	const FXRRecordTask State = Record->GetTask(Task());
	if (State.Attempt == 0) { return FText::FromString(TEXT("Not started")); }
	const int32 Seconds = FMath::FloorToInt32(State.Seconds);
	FString Out = FString::Printf(TEXT("%s %d:%02d"), State.bRunning ? TEXT("Running") : TEXT("Done in"), Seconds / 60, Seconds % 60);
	if (!State.bRunning) { Out += State.Rating > 0 ? FString::Printf(TEXT(" · rated %d"), State.Rating) : FString(TEXT(" · not rated")); }
	if (State.Attempt > 1) { Out += FString::Printf(TEXT(" · attempt %d"), State.Attempt); }
	return FText::FromString(Out);
}

void UMRSessionRecorder::SaveComment()
{
	// 쓰지 못한 의견은 지우지 않음. 진행자가 옮겨 적을 수 있어야 함.
	if (Record->AddComment(Task(), Comment) || Comment.TrimStartAndEnd().IsEmpty()) { Comment.Reset(); }
}

bool UMRSessionRecorder::HasLostComment() const
{
	return !Record->IsRecording() && !Comment.TrimStartAndEnd().IsEmpty();
}

void UMRSessionRecorder::DropComment()
{
	// 기록에 넣지 못한 의견을 찾을 수 있는 마지막 곳임.
	if (!Comment.TrimStartAndEnd().IsEmpty()) { UE_LOG(LogMRSessionRecorder, Warning, TEXT("Comment that was not saved, on \"%s\": %s"), *Task(), *Comment); }
	Comment.Reset();
}

void UMRSessionRecorder::FindVehicle(const UWorld& World)
{
	if (!Root.IsValid() || Root->GetWorld() != &World)
	{
		Root.Reset();
		for (TActorIterator<AMRVehicleRoot> It(&World); It; ++It) { Root = *It; break; }
	}
	WatchPoints(Root.IsValid() ? Root->FindComponentByClass<UMRPointAlignmentComponent>() : nullptr);
}

void UMRSessionRecorder::WatchPoints(UMRPointAlignmentComponent* NewPoints)
{
	if (Points.Get() == NewPoints) { return; }
	if (Points.IsValid())
	{
		Points->OnPointMeasured.RemoveAll(this);
		Points->OnVehicleAligned.RemoveAll(this);
	}
	Points = NewPoints;
	if (NewPoints)
	{
		NewPoints->OnPointMeasured.AddUObject(this, &UMRSessionRecorder::HandlePointMeasured);
		NewPoints->OnVehicleAligned.AddUObject(this, &UMRSessionRecorder::HandleVehicleAligned);
	}
}

void UMRSessionRecorder::HandleGather(const UWorld& World, FXRRecordFrame& Frame)
{
	FindVehicle(World);
	WriteState();
	if (const AActor* Vehicle = RecordedVehicle.Get())
	{
		// 모델 원점 기준. 캐드 좌표와 바로 비교할 수 있음.
		Frame.bCar = true;
		Frame.Car = Vehicle->GetActorTransform();
	}
	const EControllerHand Sides[] = { EControllerHand::Left, EControllerHand::Right };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TArray<FVector> Joints;
		TArray<FQuat> Rotations;
		TArray<float> Radii;
		if (!MRHands::GetJoints(&World, Sides[Side], Joints, Rotations, Radii) || Joints.Num() < EHandKeypointCount) { continue; }
		FXRRecordFrame::FHand& Hand = Frame.Hands[Side];
		Hand.bTracked = true;
		Hand.Palm = Joints[static_cast<int32>(EHandKeypoint::Palm)];
		Hand.Wrist = Joints[static_cast<int32>(EHandKeypoint::Wrist)];
		Hand.ThumbTip = Joints[static_cast<int32>(EHandKeypoint::ThumbTip)];
		Hand.IndexTip = Joints[static_cast<int32>(EHandKeypoint::IndexTip)];
	}
}

void UMRSessionRecorder::WriteState()
{
	const AActor* Vehicle = Root.IsValid() ? Root->Loader->GetSpawnedVehicle() : nullptr;
	if (!IsValid(Vehicle)) { Vehicle = nullptr; }
	// 내린 차량은 약한 참조도 비므로 있었는지를 따로 기억함.
	if (RecordedVehicle.Get() != Vehicle || bVehicleRecorded != (Vehicle != nullptr))
	{
		RecordedVehicle = Vehicle;
		bVehicleRecorded = Vehicle != nullptr;
		const UMRVehicleProfile* Profile = Root.IsValid() ? Root->Loader->Profile.Get() : nullptr;
		Record->AddEvent(TEXT("vehicle"), Vehicle && Profile ? Profile->GetName() : TEXT("none"), 0, FVector::ZeroVector, FString());
	}
	if (RecordedSession != MR->GetSessionCount())
	{
		// 헤드셋 세션이 새로 시작되면 원점도 새로 잡힘.
		RecordedSession = MR->GetSessionCount();
		VisibleMarkers.Reset();
		HandleRecenter();
	}
	const bool bMR = MR->IsMixedRealityOn();
	if (!RecordedMR.IsSet() || RecordedMR.GetValue() != bMR)
	{
		RecordedMR = bMR;
		Record->AddEvent(TEXT("mode"), bMR ? TEXT("MR") : TEXT("VR"), 0, FVector::ZeroVector, FString());
	}
}

void UMRSessionRecorder::HandleStarted()
{
	// 앞 사람의 과제와 의견이 섞이지 않게 함.
	DropComment();
	SelectedTask = 0;
	RecordedVehicle.Reset();
	bVehicleRecorded = false;
	RecordedMR.Reset();
	VisibleMarkers.Reset();
	RecordedSession = MR->GetSessionCount();
	if (const UWorld* World = GetGameInstance()->GetWorld())
	{
		FindVehicle(*World);
		WriteState();
		WriteAlignment(TEXT("start"));
	}
}

void UMRSessionRecorder::HandleStopping()
{
	SaveComment();
	WriteAlignment(TEXT("stop"));
}

void UMRSessionRecorder::HandleWorldTearDown(UWorld* World)
{
	if (!Root.IsValid() || Root->GetWorld() != World) { return; }
	// 앱 종료와 레벨 이동은 차량을 먼저 내리므로, 그 전에 마지막 오차를 남김.
	WriteAlignment(TEXT("stop"));
	Root.Reset();
	WatchPoints(nullptr);
}

void UMRSessionRecorder::WriteAlignment(const TCHAR* Reason)
{
	// 세션 중에 어긋났는지는 시작과 끝의 값을 비교해서 알 수 있음.
	const float Fit = Root.IsValid() ? Root->Placement->GetLayoutFitError() : -1.f;
	if (Fit >= 0.f) { Record->AddEvent(TEXT("marker_fit"), TEXT("layout"), Fit, FVector::ZeroVector, FString::Printf(TEXT("reason=%s"), Reason)); }
	if (!Points.IsValid()) { return; }
	for (const UMRAlignPointComponent* Point : Points->GetPoints()) { WritePoint(*Point, Reason); }
}

void UMRSessionRecorder::WritePoint(const UMRAlignPointComponent& Point, const TCHAR* Reason)
{
	FVector Error;
	// 원점이 바뀐 뒤의 값은 오차가 아니라 원점이 움직인 거리임.
	if (!Points.IsValid() || !Points->AreReadingsCurrent() || !Points->GetPointError(&Point, Error)) { return; }
	Record->AddEvent(Point.bCheckOnly ? TEXT("align_check") : TEXT("align_point"), Point.GetDisplayLabel(), Error.Size(), Error,
		FString::Printf(TEXT("reason=%s spread_cm=%.3f"), Reason, Points->GetPointSpread(&Point)));
}

void UMRSessionRecorder::HandlePointMeasured(const UMRAlignPointComponent& Point)
{
	WritePoint(Point, TEXT("measured"));
}

void UMRSessionRecorder::HandleVehicleAligned()
{
	WriteAlignment(TEXT("aligned"));
}

void UMRSessionRecorder::HandleRecenter()
{
	Record->AddEvent(TEXT("recenter"), FString(), 0, FVector::ZeroVector, FString());
}

void UMRSessionRecorder::HandleMarkerPose(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size)
{
	if (!Record->IsRecording() || VisibleMarkers.Contains(MarkerId)) { return; }
	VisibleMarkers.Add(MarkerId);
	Record->AddEvent(TEXT("marker_found"), LexToString(MarkerId), 0, Position, FString());
}

void UMRSessionRecorder::HandleMarkerLost(int32 MarkerId)
{
	VisibleMarkers.Remove(MarkerId);
	Record->AddEvent(TEXT("marker_lost"), LexToString(MarkerId), 0, FVector::ZeroVector, FString());
}

void UMRSessionRecorder::HandleMarkerTracking(bool bOn)
{
	if (bOn) { return; }
	// 추적을 끄면 마커마다 오던 알림이 오지 않음.
	for (const int32 MarkerId : VisibleMarkers.Array()) { HandleMarkerLost(MarkerId); }
}
