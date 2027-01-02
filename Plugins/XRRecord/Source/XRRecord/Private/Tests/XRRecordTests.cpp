// Copyright GMTCK CX.
#include "XRRecordSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EyeTrackerTypes.h"
#include "HAL/FileManager.h"
#include "IEyeTracker.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	/** 놓친 뒤에도 마지막 시선을 계속 주는 추적기. */
	class FXRRecordTestEyes : public IEyeTracker
	{
	public:
		bool bTracking = true;
		virtual void SetEyeTrackedPlayer(APlayerController*) override {}
		virtual bool GetEyeTrackerGazeData(FEyeTrackerGazeData& Out) const override
		{
			Out.GazeOrigin = FVector(1, 2, 3);
			Out.GazeDirection = FVector(0, 2, 0);
			return true;
		}
		virtual bool GetEyeTrackerStereoGazeData(FEyeTrackerStereoGazeData&) const override { return false; }
		virtual EEyeTrackerStatus GetEyeTrackerStatus() const override { return bTracking ? EEyeTrackerStatus::Tracking : EEyeTrackerStatus::NotTracking; }
		virtual bool IsStereoGazeDataAvailable() const override { return false; }
	};

	struct FXRRecordFixture
	{
		TStrongObjectPtr<UGameInstance> GI{NewObject<UGameInstance>(GEngine)};
		UWorld* World = nullptr;
		UXRRecordSubsystem* Record = nullptr;
		FString Root = FPaths::ProjectSavedDir() / TEXT("Automation") / FGuid::NewGuid().ToString();
		TSharedPtr<IEyeTracker, ESPMode::ThreadSafe> RealEyes = GEngine->EyeTrackingDevice;
		bool bShutDown = false;
		FXRRecordFixture()
		{
			GEngine->EyeTrackingDevice.Reset();
			GI->InitializeStandalone();
			World = GI->GetWorld();
			Record = GI->GetSubsystem<UXRRecordSubsystem>();
			Record->RootFolder = Root;
			// 프로젝트가 붙인 기록을 빼고 이 플러그인만 시험함.
			Record->OnGather.Clear();
			Record->OnStarted.Clear();
			Record->OnStopping.Clear();
		}
		~FXRRecordFixture()
		{
			ShutDown();
			GEngine->EyeTrackingDevice = RealEyes;
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			IFileManager::Get().DeleteDirectory(*Root, false, true);
		}
		void ShutDown()
		{
			if (!bShutDown) { bShutDown = true; GI->Shutdown(); }
		}
		void Tick(UWorld* Which = nullptr) { FWorldDelegates::OnWorldTickEnd.Broadcast(Which ? Which : World, LEVELTICK_All, 0.01f); }
		static TArray<FString> Lines(const FString& Folder, const TCHAR* Name)
		{
			// 기록 중인 파일도 읽음.
			FString Text;
			FFileHelper::LoadFileToString(Text, *(Folder / Name), FFileHelper::EHashOptions::None, FILEREAD_AllowWrite);
			TArray<FString> Out;
			Text.ParseIntoArrayLines(Out);
			return Out;
		}
		static TSharedPtr<FJsonObject> Session(const FString& Folder)
		{
			FString Text;
			TSharedPtr<FJsonObject> Json;
			FFileHelper::LoadFileToString(Text, *(Folder / TEXT("session.json")));
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
			return Json.IsValid() ? Json : MakeShared<FJsonObject>();
		}
	};

	/** 열 이름으로 값을 찾음. 열이 밀리면 시험이 실패함. */
	FString XRRecordCell(const TArray<FString>& Lines, int32 Row, const TCHAR* Column)
	{
		if (!Lines.IsValidIndex(Row)) { return TEXT("no row"); }
		TArray<FString> Names, Cells;
		Lines[0].ParseIntoArray(Names, TEXT(","), false);
		Lines[Row].ParseIntoArray(Cells, TEXT(","), false);
		const int32 Index = Names.IndexOfByKey(Column);
		return Names.Num() == Cells.Num() && Cells.IsValidIndex(Index) ? Cells[Index] : TEXT("no column");
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXRRecordFilesTest, "VRProjectKit.Record.Files",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FXRRecordFilesTest::RunTest(const FString& Parameters)
{
	FXRRecordFixture F;
	bool bTracked = true;
	F.Record->OnGather.AddLambda([&bTracked](const UWorld&, FXRRecordFrame& Frame)
	{
		// 놓친 뒤에도 좌표는 남아 있음. 파일에는 쓰지 않아야 함.
		Frame.Hands[1].bTracked = bTracked;
		Frame.Hands[1].IndexTip = FVector(11, -22, 33);
		Frame.bCar = bTracked;
		Frame.Car = FTransform(FRotator(0, 90, 0), FVector(100, 200, 300));
	});
	F.Record->OnStarted.AddLambda([&F] { F.Record->AddEvent(TEXT("first"), FString(), 0, FVector::ZeroVector, FString()); });
	F.Record->OnStopping.AddLambda([&F] { F.Record->AddEvent(TEXT("last"), FString(), 0, FVector::ZeroVector, FString()); });

	F.Record->AddEvent(TEXT("early"), FString(), 0, FVector::ZeroVector, FString());
	TestTrue(TEXT("Recording starts without a headset"), F.Record->StartRecording(7));
	const FString Folder = F.Record->GetFolder();
	TestFalse(TEXT("A second start is refused"), F.Record->StartRecording(8));
	TestEqual(TEXT("The running session is kept"), F.Record->GetFolder(), Folder);
	TestFalse(TEXT("An unfinished session says so"), FXRRecordFixture::Session(Folder)->GetBoolField(TEXT("complete")));

	F.Tick();
	bTracked = false;
	F.Tick();
	UWorld* Other = UWorld::CreateWorld(EWorldType::Game, false);
	F.Tick(Other);
	Other->DestroyWorld(false);
	F.Record->AddEvent(TEXT("point"), TEXT("Wheel, \"left\"\nrim"), 1.25, FVector(1, -2, 3), TEXT("note"));
	TestEqual(TEXT("Rows reach the disk before the end"), FXRRecordFixture::Lines(Folder, TEXT("frames.csv")).Num(), 3);
	F.Record->StopRecording();
	F.Record->StopRecording();
	F.Tick();
	F.Record->AddEvent(TEXT("late"), FString(), 0, FVector::ZeroVector, FString());

	const TArray<FString> Frames = FXRRecordFixture::Lines(Folder, TEXT("frames.csv"));
	TestEqual(TEXT("One header and one row per frame of this world"), Frames.Num(), 3);
	TestEqual(TEXT("Tracked hand flag"), XRRecordCell(Frames, 1, TEXT("right_ok")), FString(TEXT("1")));
	TestEqual(TEXT("Tracked hand position"), XRRecordCell(Frames, 1, TEXT("right_index_y")), FString(TEXT("-22.000")));
	TestEqual(TEXT("Car heading"), XRRecordCell(Frames, 1, TEXT("car_yaw")), FString(TEXT("90.000")));
	TestEqual(TEXT("Missing hand flag"), XRRecordCell(Frames, 1, TEXT("left_ok")), FString(TEXT("0")));
	TestEqual(TEXT("Lost hand leaves no frozen position"), XRRecordCell(Frames, 2, TEXT("right_index_y")), FString());
	TestEqual(TEXT("Missing car leaves no position"), XRRecordCell(Frames, 2, TEXT("car_x")), FString());
	TestEqual(TEXT("No headset means the head is not tracked"), XRRecordCell(Frames, 1, TEXT("head_ok")), FString(TEXT("0")));
	TestEqual(TEXT("No eye tracker means no gaze"), XRRecordCell(Frames, 1, TEXT("gaze_dx")), FString());
	const double Unix = FCString::Atod(*XRRecordCell(Frames, 1, TEXT("unix_ms")));
	TestTrue(TEXT("Time can be matched with other logs"), FMath::Abs(Unix - (FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTotalMilliseconds()) < 60000.0);

	const TArray<FString> Events = FXRRecordFixture::Lines(Folder, TEXT("events.csv"));
	if (TestEqual(TEXT("Only events from inside the session"), Events.Num(), 5))
	{
		TestTrue(TEXT("The first event is from the start"), Events[1].Contains(TEXT(",level,")) && Events[2].Contains(TEXT(",first,")));
		TestTrue(TEXT("Commas and quotes in a label stay in one cell"), Events[3].EndsWith(TEXT(",point,\"Wheel, \"\"left\"\" rim\",1.2500,1.000,-2.000,3.000,note")));
		TestTrue(TEXT("The last event is from the end"), Events[4].Contains(TEXT(",last,")));
	}
	const TSharedPtr<FJsonObject> Session = FXRRecordFixture::Session(Folder);
	TestTrue(TEXT("A finished session says so"), Session->GetBoolField(TEXT("complete")));
	TestEqual(TEXT("Participant is a number"), Session->GetStringField(TEXT("participant")), FString(TEXT("P007")));
	TestEqual(TEXT("Frame count"), Session->GetIntegerField(TEXT("frames")), 2);
	TestEqual(TEXT("Share of frames with the right hand"), Session->GetObjectField(TEXT("tracked_share"))->GetNumberField(TEXT("right_hand")), 0.5);

	TestTrue(TEXT("The next session starts"), F.Record->StartRecording(7));
	TestNotEqual(TEXT("It never overwrites the previous one"), F.Record->GetFolder(), Folder);
	F.Record->StopRecording();

	// 프레임을 모으는 도중과 끝내는 도중에 다시 끝냄.
	F.Record->OnGather.AddLambda([&F](const UWorld&, FXRRecordFrame&) { F.Record->StopRecording(); });
	F.Record->OnStopping.AddLambda([&F] { F.Record->StopRecording(); });
	TestTrue(TEXT("A third session starts"), F.Record->StartRecording(7));
	F.Tick();
	TestFalse(TEXT("It can be stopped from inside a frame"), F.Record->IsRecording());
	TestTrue(TEXT("It still finishes"), FXRRecordFixture::Session(F.Record->GetFolder())->GetBoolField(TEXT("complete")));

	// 폴더 자리에 파일이 있어 만들 수 없는 경우.
	F.Record->RootFolder = Folder / TEXT("frames.csv");
	TestFalse(TEXT("No recording without files"), F.Record->StartRecording(7));
	TestFalse(TEXT("It does not look like recording"), F.Record->IsRecording());
	TestTrue(TEXT("The operator is told"), F.Record->GetStatus().ToString().StartsWith(TEXT("Not started.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXRRecordGazeTest, "VRProjectKit.Record.GazeAndQuit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FXRRecordGazeTest::RunTest(const FString& Parameters)
{
	FXRRecordFixture F;
	const TSharedRef<FXRRecordTestEyes, ESPMode::ThreadSafe> Eyes = MakeShared<FXRRecordTestEyes, ESPMode::ThreadSafe>();
	GEngine->EyeTrackingDevice = Eyes;
	TestTrue(TEXT("Recording starts"), F.Record->StartRecording(1));
	const FString Folder = F.Record->GetFolder();
	F.Tick();
	Eyes->bTracking = false;
	F.Tick();
	// 멈추지 않고 앱을 닫음.
	F.ShutDown();

	const TArray<FString> Frames = FXRRecordFixture::Lines(Folder, TEXT("frames.csv"));
	TestEqual(TEXT("Gaze flag"), XRRecordCell(Frames, 1, TEXT("gaze_ok")), FString(TEXT("1")));
	TestEqual(TEXT("Gaze origin"), XRRecordCell(Frames, 1, TEXT("gaze_z")), FString(TEXT("3.000")));
	TestEqual(TEXT("Gaze direction has length 1"), XRRecordCell(Frames, 1, TEXT("gaze_dy")), FString(TEXT("1.00000")));
	TestEqual(TEXT("Closed eyes flag"), XRRecordCell(Frames, 2, TEXT("gaze_ok")), FString(TEXT("0")));
	TestEqual(TEXT("Closed eyes leave no frozen gaze"), XRRecordCell(Frames, 2, TEXT("gaze_dy")), FString());
	const TSharedPtr<FJsonObject> Session = FXRRecordFixture::Session(Folder);
	TestTrue(TEXT("Quitting finishes the session"), Session->GetBoolField(TEXT("complete")));
	TestTrue(TEXT("The eye tracker is noted"), Session->GetBoolField(TEXT("eye_tracker")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXRRecordTaskTest, "VRProjectKit.Record.Tasks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FXRRecordTaskTest::RunTest(const FString& Parameters)
{
	FXRRecordFixture F;
	TestFalse(TEXT("No task without a recording"), F.Record->StartTask(TEXT("A")) || F.Record->AddComment(TEXT("A"), TEXT("x")));
	F.Record->StartRecording(3);
	const FString Folder = F.Record->GetFolder();
	TestFalse(TEXT("A task needs a name"), F.Record->StartTask(FString()));
	TestFalse(TEXT("No end without a start"), F.Record->EndTask());
	TestFalse(TEXT("No rating before the task"), F.Record->RateTask(TEXT("A"), 4));
	TestTrue(TEXT("It starts"), F.Record->StartTask(TEXT("A")));
	TestFalse(TEXT("Only one task runs at a time"), F.Record->StartTask(TEXT("B")));
	TestFalse(TEXT("No rating while it runs"), F.Record->RateTask(TEXT("A"), 4));
	FPlatformProcess::Sleep(0.05f);
	TestTrue(TEXT("The running time counts up"), F.Record->GetTask(TEXT("A")).Seconds >= 0.04f);
	TestTrue(TEXT("It ends"), F.Record->EndTask());
	const float Seconds = F.Record->GetTask(TEXT("A")).Seconds;
	FPlatformProcess::Sleep(0.02f);
	TestEqual(TEXT("The time stops with the task"), F.Record->GetTask(TEXT("A")).Seconds, Seconds);
	TestFalse(TEXT("Ratings outside the scale are refused"), F.Record->RateTask(TEXT("A"), 0) || F.Record->RateTask(TEXT("A"), 8));
	TestTrue(TEXT("Rating"), F.Record->RateTask(TEXT("A"), 7));
	TestFalse(TEXT("A blank comment is not saved"), F.Record->AddComment(TEXT("A"), TEXT("  ")));
	F.Record->StartTask(TEXT("A"));
	TestEqual(TEXT("A new attempt has no rating yet"), F.Record->GetTask(TEXT("A")).Rating, 0);
	// 과제 도중에 앱을 닫음.
	F.ShutDown();

	const TArray<FString> Events = FXRRecordFixture::Lines(Folder, TEXT("events.csv"));
	if (TestEqual(TEXT("Rows"), Events.Num(), 7))
	{
		TestTrue(TEXT("Start"), Events[2].EndsWith(TEXT(",task_start,A,1.0000,0.000,0.000,0.000,")));
		TestEqual(TEXT("The end carries the seconds"), FCString::Atof(*XRRecordCell(Events, 3, TEXT("value"))), Seconds, 0.001f);
		TestTrue(TEXT("Rating row"), Events[4].EndsWith(TEXT(",rating,A,7.0000,0.000,0.000,0.000,attempt=1 scale=1-7")));
		TestTrue(TEXT("Quitting ends the task"), Events[6].Contains(TEXT(",task_end,A,")) && Events[6].EndsWith(TEXT("attempt=2 reason=stop")));
	}
	TestTrue(TEXT("The session is complete"), FXRRecordFixture::Session(Folder)->GetBoolField(TEXT("complete")));
	return true;
}
#endif
