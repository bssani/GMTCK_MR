// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRAdvancedSettings.h"
#include "MRAlignPointComponent.h"
#include "MRHandTestTracker.h"
#include "MRPointAlignmentComponent.h"
#include "../MRSessionRecorder.h"
#include "MRSubsystem.h"
#include "MRTuningSubsystem.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "MRVehicleRoot.h"
#include "XRRecordSubsystem.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSessionRecorderTest, "GMTCK_MR.Record.CarHandsAndAlignment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSessionRecorderTest::RunTest(const FString& Parameters)
{
	FMRHandTestTracker Hands;
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	UMRSubsystem* MR = GI->GetSubsystem<UMRSubsystem>();
	UMRTuningSubsystem* Tuning = GI->GetSubsystem<UMRTuningSubsystem>();
	UXRRecordSubsystem* Record = GI->GetSubsystem<UXRRecordSubsystem>();
	Record->RootFolder = FPaths::ProjectSavedDir() / TEXT("Automation") / FGuid::NewGuid().ToString();
	MR->SessionRunningForTest = true;
	MR->SetMarkerTracking(true);

	// 창에 행이 없으면 조작할 방법이 없음.
	int32 Shown = 0;
	for (const FMRAdvancedRow& Row : MRAdvancedSettings::Rows())
	{
		const FString Id = FName(Row.Id).ToString();
		if (Id.StartsWith(TEXT("Record."))) { ++Shown; TestTrue(Id, Tuning->GetTunableIds().Contains(FName(*Id))); }
	}
	TestEqual(TEXT("Rows in the settings window"), Shown, 10);

	// 차량보다 먼저 시작해도 나중에 온 차량을 따라감.
	TestFalse(TEXT("Nothing to stop yet"), Tuning->IsTunableEnabled("Record.Stop"));
	Tuning->SetTunableValue("Record.Participant", 12);
	Tuning->InvokeTunable("Record.Start");
	TestTrue(TEXT("The window starts a recording"), Record->IsRecording() && !Tuning->IsTunableEnabled("Record.Start"));
	const FString Folder = Record->GetFolder();
	TestTrue(TEXT("The folder carries the participant number"), FPaths::GetCleanFilename(Folder).StartsWith(TEXT("P012_")));
	const auto Tick = [World] { FWorldDelegates::OnWorldTickEnd.Broadcast(World, LEVELTICK_All, 0.01f); };
	Tick();

	AMRVehicleRoot* Root = World->SpawnActor<AMRVehicleRoot>();
	if (!Root->HasActorBegunPlay()) { Root->DispatchBeginPlay(); }
	UMRVehicleProfile* Profile = NewObject<UMRVehicleProfile>(GetTransientPackage(), "RecorderTestCar");
	// 메시 없이 움직일 수 있는 액터면 충분함.
	Profile->VehicleActor = ACameraActor::StaticClass();
	Root->Loader->LoadVehicle(Profile);
	AActor* Vehicle = Root->Loader->GetSpawnedVehicle();
	UMRPointAlignmentComponent* Points = Root->FindComponentByClass<UMRPointAlignmentComponent>();
	if (TestNotNull(TEXT("Vehicle"), Vehicle) && TestNotNull(TEXT("Point alignment"), Points))
	{
		Points->MeasuringMarkerId = 500;
		Points->SamplesPerView = 1;
		Points->MinViewAngle = 0.f;
		const auto AddPoint = [&](const TCHAR* Label, const FVector& Where, bool bCheckOnly)
		{
			UMRAlignPointComponent* Point = NewObject<UMRAlignPointComponent>(Vehicle);
			Point->Label = FText::FromString(Label);
			Point->bCheckOnly = bCheckOnly;
			Point->SetupAttachment(Vehicle->GetRootComponent());
			Point->SetRelativeLocation(Where);
			Point->RegisterComponent();
			return Point;
		};
		UMRAlignPointComponent* Front = AddPoint(TEXT("Front"), FVector(100, 0, 0), false);
		UMRAlignPointComponent* Rear = AddPoint(TEXT("Rear"), FVector(-100, 0, 0), false);
		UMRAlignPointComponent* Wheel = AddPoint(TEXT("Wheel"), FVector(40, -35, 90), true);
		AddPoint(TEXT("Seat"), FVector(0, -35, 40), true); // 재지 않음
		Hands.Show(1, FTransform(FVector(10, 20, 30)));
		Tick();
		Hands.Hands[1].bTracked = false;
		Tick();

		// 실물은 30cm 앞에 있고, 핸들만 1cm 더 위에 있음.
		const auto Measure = [Points](UMRAlignPointComponent* Point, const FVector& Off)
		{
			Points->StartMeasure(Point);
			Points->AddSample(Point->GetComponentLocation() + Off, FVector(0, 0, 500));
		};
		Measure(Front, FVector(30, 0, 0));
		Measure(Rear, FVector(30, 0, 0));
		Measure(Wheel, FVector(30, 0, 1));
		TestTrue(TEXT("Car aligns"), Points->AlignVehicle());
		MR->OnMarkerMoved.Broadcast(3, FVector(5, 0, 0), FRotator::ZeroRotator, FVector2D(5, 5));
		MR->OnMarkerMoved.Broadcast(3, FVector(5, 0, 0), FRotator::ZeroRotator, FVector2D(5, 5));
		MR->OnMarkerLost.Broadcast(3);
		MR->OnMarkerMoved.Broadcast(4, FVector(6, 0, 0), FRotator::ZeroRotator, FVector2D(5, 5));
		MR->SetMarkerTracking(false);
		MR->SetMarkerTracking(true);
		MR->OnMarkerMoved.Broadcast(4, FVector(6, 0, 0), FRotator::ZeroRotator, FVector2D(5, 5));
		Tuning->InvokeTunable("Record.Stop");
		TestFalse(TEXT("The window stops the recording"), Record->IsRecording());

		// 이미 잰 점이 있는 채로 시작하고, 도중에 원점이 바뀜.
		Tuning->InvokeTunable("Record.Start");
		const FString Second = Record->GetFolder();
		FCoreDelegates::VRHeadsetRecenter.Broadcast();
		Tuning->InvokeTunable("Record.Stop");

		// 멈추지 않고 닫으면 차량이 먼저 내려감.
		Points->StartMeasure(Front);
		Points->AddSample(Front->GetComponentLocation(), FVector(0, 0, 500));
		Tuning->InvokeTunable("Record.Start");
		const FString Third = Record->GetFolder();
		FWorldDelegates::OnWorldBeginTearDown.Broadcast(World);
		Root->Loader->UnloadVehicle();
		Tick();
		Record->StopRecording();

		TArray<FString> Lines;
		const auto Count = [&Lines](const TCHAR* Text) { int32 N = 0; for (const FString& Line : Lines) { N += Line.Contains(Text) ? 1 : 0; } return N; };
		FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("events.csv")));
		TestEqual(TEXT("Car change"), Count(TEXT(",vehicle,RecorderTestCar,")), 1);
		TestEqual(TEXT("Error before aligning"), Count(TEXT(",align_point,1. Front,30.0000,30.000,0.000,0.000,reason=measured spread_cm=0.000")), 1);
		TestEqual(TEXT("Alignment points land on the car"), Count(TEXT(",align_point,1. Rear,0.0000,")), 2);
		TestEqual(TEXT("Remaining error at a check point, after aligning and at the end"), Count(TEXT(",align_check,1. Wheel,1.0000,0.000,0.000,1.000,reason=")), 2);
		TestEqual(TEXT("Points that were not measured have no row"), Count(TEXT("Seat")), 0);
		TestEqual(TEXT("A marker in view is noted once"), Count(TEXT(",marker_found,3,")), 1);
		TestEqual(TEXT("A lost marker is noted"), Count(TEXT(",marker_lost,3,")), 1);
		TestEqual(TEXT("Turning tracking off loses the marker"), Count(TEXT(",marker_lost,4,")), 1);
		TestEqual(TEXT("It is found again afterwards"), Count(TEXT(",marker_found,4,")), 2);

		FFileHelper::LoadFileToStringArray(Lines, *(Second / TEXT("events.csv")));
		TestEqual(TEXT("Earlier measurements are saved at the start"), Count(TEXT("reason=start")), 3);
		TestEqual(TEXT("The recenter is noted"), Count(TEXT(",recenter,")), 1);
		TestEqual(TEXT("Old measurements are not reported as errors after it"), Count(TEXT("reason=stop")), 0);

		FFileHelper::LoadFileToStringArray(Lines, *(Third / TEXT("events.csv")));
		TestEqual(TEXT("Closing the app keeps the last error"), Count(TEXT("reason=stop")), 1);
		TestEqual(TEXT("An unloaded car is noted"), Count(TEXT(",vehicle,none,")), 1);

		FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("frames.csv")));
		if (TestEqual(TEXT("Frame rows"), Lines.Num(), 4))
		{
			TestTrue(TEXT("No car yet"), Lines[1].EndsWith(TEXT(",0,,,,,,")));
			TestTrue(TEXT("Car and right hand"), Lines[2].Contains(TEXT(",1,0.000,0.000,0.000,0.000,0.000,")) && Lines[2].Contains(TEXT(",1,16.000,20.000,30.000,10.000,20.000,30.000,")));
			TestTrue(TEXT("A lost hand leaves no frozen position"), !Lines[3].Contains(TEXT("16.000,20.000,30.000")));
		}
	}
	IFileManager::Get().DeleteDirectory(*Record->RootFolder, false, true);
	Root->Destroy();
	GI->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSessionFullDiskTest, "GMTCK_MR.Record.FullDisk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSessionFullDiskTest::RunTest(const FString& Parameters)
{
	AddExpectedError(TEXT("Recording stopped. Could not write files."), EAutomationExpectedErrorFlags::Contains, 1);
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	UMRSessionRecorder* Defaults = GetMutableDefault<UMRSessionRecorder>();
	const TArray<FString> RealTasks = Defaults->Tasks;
	Defaults->Tasks.Reset(); // Task 1~5
	GI->InitializeStandalone();
	Defaults->Tasks = RealTasks;
	UWorld* World = GI->GetWorld();
	UMRTuningSubsystem* Tuning = GI->GetSubsystem<UMRTuningSubsystem>();
	UXRRecordSubsystem* Record = GI->GetSubsystem<UXRRecordSubsystem>();
	Record->RootFolder = FPaths::ProjectSavedDir() / TEXT("Automation") / FGuid::NewGuid().ToString();

	Tuning->InvokeTunable("Record.Start");
	const FString Task = TEXT("Task 1");
	TestTrue(TEXT("A task runs"), Record->StartTask(Task));
	Record->bFailWritesForTest = true;
	Tuning->SetTunableText("Record.Comment", TEXT("too far"));
	Tuning->InvokeTunable("Record.Comment");
	TestEqual(TEXT("A comment that was not written stays in the box"), Tuning->GetTunableText("Record.Comment"), FString(TEXT("too far")));
	TestFalse(TEXT("The end of the task is not reported as saved"), Record->EndTask());
	TestFalse(TEXT("nor is a rating, pressed twice"), Record->RateTask(Task, 3) || Record->RateTask(Task, 3));
	Tuning->SetTunableValue("Record.Task", 1);
	TestEqual(TEXT("The comment stays with its own task"), Tuning->GetTunableValue("Record.Task"), 0.f);
	Tuning->InvokeTunable("Record.TaskStart");
	TestTrue(TEXT("No next attempt, which would take the comment and hide the rating"), !Record->IsTaskRunning() && Record->GetTask(Task).Attempt == 1 && Record->GetTask(Task).Rating == 3);
	TestFalse(TEXT("nor is the next start"), Record->StartTask(Task));
	FWorldDelegates::OnWorldTickEnd.Broadcast(World, LEVELTICK_All, 0.01f);
	TestFalse(TEXT("Recording stops"), Record->IsRecording());
	TestTrue(TEXT("The operator is told"), Record->GetStatus().ToString().StartsWith(TEXT("Recording stopped.")));
	TestFalse(TEXT("The task is not left running"), Record->IsTaskRunning() || Record->GetTask(Task).bRunning);

	TestTrue(TEXT("also about the comment"), Tuning->GetTunableText("Record.TaskStatus").StartsWith(TEXT("The comment was not saved.")));
	TestTrue(TEXT("which can still be selected and copied"), Tuning->IsTunableEnabled("Record.Comment"));

	Record->bFailWritesForTest = false;
	TestFalse(TEXT("The next recording would throw it away"), Tuning->IsTunableEnabled("Record.Start"));
	Tuning->InvokeTunable("Record.Start");
	Tuning->InvokeTunable("Record.Comment");
	TestTrue(TEXT("so it does not start and the comment stays"), !Record->IsRecording() && Tuning->GetTunableText("Record.Comment") == TEXT("too far"));
	Tuning->SetTunableText("Record.Comment", TEXT(" "));
	TestTrue(TEXT("Emptied by the operator"), Tuning->IsTunableEnabled("Record.Start") && !Tuning->IsTunableEnabled("Record.Comment"));
	TestEqual(TEXT("nothing is left to do"), Tuning->GetTunableText("Record.TaskStatus"), FString(TEXT("Not recording")));
	Tuning->InvokeTunable("Record.Start");
	TestTrue(TEXT("Recording works again once there is room"), Record->IsRecording() && Record->StartTask(Task));
	TestEqual(TEXT("The next session starts with an empty box"), Tuning->GetTunableText("Record.Comment"), FString());

	// 아무도 복사할 수 없게 되면 로그에 남김.
	Record->bFailWritesForTest = true;
	Tuning->SetTunableText("Record.Comment", TEXT("last words"));
	AddExpectedMessage(TEXT("Last recording is incomplete. Could not write files."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessage(TEXT("on \"Task 1\": last words"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	IFileManager& Files = IFileManager::Get();
	const FString RootFolder = Record->RootFolder;
	GI->Shutdown();
	Files.DeleteDirectory(*RootFolder, false, true);
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSessionTaskRowsTest, "GMTCK_MR.Record.TasksRatingsComments",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSessionTaskRowsTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	UMRSessionRecorder* Defaults = GetMutableDefault<UMRSessionRecorder>();
	const TArray<FString> RealTasks = Defaults->Tasks;
	// 빈 이름과 같은 이름은 버림.
	Defaults->Tasks = { TEXT("Reach, cup holder"), TEXT(" "), TEXT("Open door"), TEXT("Open door ") };
	GI->InitializeStandalone();
	Defaults->Tasks = RealTasks;
	UWorld* World = GI->GetWorld();
	UMRTuningSubsystem* Tuning = GI->GetSubsystem<UMRTuningSubsystem>();
	UXRRecordSubsystem* Record = GI->GetSubsystem<UXRRecordSubsystem>();
	Record->RootFolder = FPaths::ProjectSavedDir() / TEXT("Automation") / FGuid::NewGuid().ToString();
	const auto Enabled = [Tuning](const TCHAR* Id) { return Tuning->IsTunableEnabled(Id); };
	const auto Press = [Tuning](const TCHAR* Id) { Tuning->InvokeTunable(Id); };

	const TArray<const FMRTunable*> Rows = Tuning->GetTunables();
	const FMRTunable* const* Which = Rows.FindByPredicate([](const FMRTunable* T) { return T->Id == "Record.Task"; });
	if (TestNotNull(TEXT("Task row"), Which)) { TestEqual(TEXT("Blank and repeated names are left out"), (*Which)->Options.Num(), 2); }
	TestFalse(TEXT("Nothing can be saved before recording"), Enabled(TEXT("Record.TaskStart")) || Enabled(TEXT("Record.TaskEnd")) || Enabled(TEXT("Record.Rating")) || Enabled(TEXT("Record.Comment")));

	Press(TEXT("Record.Start"));
	const FString Folder = Record->GetFolder();
	TestFalse(TEXT("A task that was not done cannot be rated"), Enabled(TEXT("Record.Rating")));
	TestEqual(TEXT("No number is selected"), Tuning->GetTunableValue("Record.Rating"), -1.f);
	Press(TEXT("Record.TaskStart"));
	TestTrue(TEXT("The operator sees it running"), Tuning->GetTunableText("Record.TaskStatus").StartsWith(TEXT("Running 0:0")));
	TestFalse(TEXT("It cannot be rated while it runs"), Enabled(TEXT("Record.Rating")));
	Tuning->SetTunableValue("Record.Task", 1);
	TestEqual(TEXT("The task cannot be switched while it runs"), Tuning->GetTunableValue("Record.Task"), 0.f);
	Press(TEXT("Record.TaskEnd"));
	TestTrue(TEXT("A missing rating is visible"), Tuning->GetTunableText("Record.TaskStatus").EndsWith(TEXT("not rated")));
	Tuning->SetTunableValue("Record.Rating", 4);
	Tuning->SetTunableValue("Record.Rating", 4);
	Tuning->SetTunableValue("Record.Rating", 5);
	TestTrue(TEXT("The last rating is shown"), Tuning->GetTunableText("Record.TaskStatus").EndsWith(TEXT("rated 6")));

	// 초기화 버튼은 설정만 되돌림.
	const int32 Changed = MRAdvancedSettings::ChangedCount(Tuning, TEXT("Diagnostics"));
	MRAdvancedSettings::ResetTab(Tuning, TEXT("Diagnostics"));
	TestEqual(TEXT("A rating is not a changed setting"), Changed, 0);
	TestEqual(TEXT("Reset keeps the rating"), Tuning->GetTunableValue("Record.Rating"), 5.f);

	Tuning->SetTunableText("Record.Comment", TEXT("  팔이 \"조금\" 모자라요, 그래도 됨 "));
	Press(TEXT("Record.Comment"));
	Press(TEXT("Record.Comment"));
	TestEqual(TEXT("The box is empty after saving"), Tuning->GetTunableText("Record.Comment"), FString());
	// 저장을 누르지 않고 다음 과제로 넘어감.
	Tuning->SetTunableText("Record.Comment", TEXT("unsaved"));
	Tuning->SetTunableValue("Record.Task", 1);
	TestEqual(TEXT("The next task starts with an empty box"), Tuning->GetTunableText("Record.Comment"), FString());
	TestFalse(TEXT("The rating of the last task is not carried over"), Enabled(TEXT("Record.Rating")));
	Press(TEXT("Record.TaskStart"));
	Press(TEXT("Record.TaskEnd"));
	Press(TEXT("Record.TaskStart"));
	TestTrue(TEXT("The second attempt is shown"), Tuning->GetTunableText("Record.TaskStatus").EndsWith(TEXT("attempt 2")));
	Tuning->SetTunableText("Record.Comment", TEXT("at the end"));
	Press(TEXT("Record.Stop"));

	Press(TEXT("Record.Start"));
	TestEqual(TEXT("The next participant starts at the first task"), Tuning->GetTunableValue("Record.Task"), 0.f);
	TestEqual(TEXT("with no rating"), Tuning->GetTunableValue("Record.Rating"), -1.f);
	TestEqual(TEXT("and nothing done"), Tuning->GetTunableText("Record.TaskStatus"), FString(TEXT("Not started")));
	Press(TEXT("Record.Stop"));

	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("events.csv")));
	const auto Count = [&Lines](const TCHAR* Text) { int32 N = 0; for (const FString& Line : Lines) { N += Line.Contains(Text) ? 1 : 0; } return N; };
	TestEqual(TEXT("Task names with a comma stay in one cell"), Count(TEXT(",task_start,\"Reach, cup holder\",1.0000,")), 1);
	TestEqual(TEXT("A corrected rating adds one row, a repeated one does not"), Count(TEXT(",rating,")), 2);
	TestEqual(TEXT("Rating row"), Count(TEXT(",rating,\"Reach, cup holder\",6.0000,0.000,0.000,0.000,attempt=1 scale=1-7")), 1);
	TestEqual(TEXT("Comment row"), Count(TEXT(",comment,\"Reach, cup holder\",1.0000,0.000,0.000,0.000,\"팔이 \"\"조금\"\" 모자라요, 그래도 됨\"")), 1);
	TestEqual(TEXT("An unsaved comment stays with its own task"), Count(TEXT(",comment,\"Reach, cup holder\",1.0000,0.000,0.000,0.000,unsaved")), 1);
	TestEqual(TEXT("Every start has an end"), Count(TEXT(",task_end,")), 3);
	TestEqual(TEXT("Stopping ends the running attempt"), Count(TEXT("attempt=2 reason=stop")), 1);
	TestEqual(TEXT("The last comment is kept"), Count(TEXT(",comment,Open door,2.0000,0.000,0.000,0.000,at the end")), 1);
	TestEqual(TEXT("Three comments in total"), Count(TEXT(",comment,")), 3);

	IFileManager::Get().DeleteDirectory(*Record->RootFolder, false, true);
	GI->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
