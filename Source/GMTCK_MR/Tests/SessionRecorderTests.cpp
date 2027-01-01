// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRAdvancedSettings.h"
#include "MRAlignPointComponent.h"
#include "MRHandTestTracker.h"
#include "MRPointAlignmentComponent.h"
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
	TestEqual(TEXT("Rows in the settings window"), Shown, 4);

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
#endif
