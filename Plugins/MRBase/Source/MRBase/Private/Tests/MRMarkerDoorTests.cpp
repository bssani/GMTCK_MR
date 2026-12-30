// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRMarkerDoor.h"
#include "MRMarkerProfile.h"
#include "MRPlacementComponent.h"
#include "MRSubsystem.h"
#include "MRTuningSubsystem.h"
#include "MRTuningWindowComponent.h"
#include "MRVehicleRoot.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	struct FMarkerDoorFixture
	{
		FString Path = FPaths::ProjectSavedDir() / TEXT("MRBase/Tuning.json");
		TArray<uint8> Original;
		bool bHadFile = false;
		TStrongObjectPtr<UGameInstance> GI;
		UWorld* World = nullptr;
		UMRSubsystem* Subsystem = nullptr;
		// 기울어진 경첩에서도 경첩 축 둘레의 각도만 써야 함.
		FTransform Hinge = FTransform(FRotator(8, 130, -5), FVector(300, -50, 90));
		FVector MarkerOnDoor = FVector(70, 4, 35);

		FMarkerDoorFixture()
		{
			// 실제 PC 설정은 바이트 그대로 복원함.
			bHadFile = FFileHelper::LoadFileToArray(Original, *Path, FILEREAD_Silent);
			IFileManager::Get().Delete(*Path, false, false, true);
			Start();
		}
		void Start()
		{
			GI.Reset(NewObject<UGameInstance>(GEngine));
			GI->InitializeStandalone();
			World = GI->GetWorld();
			World->InitializeActorsForPlay(FURL());
			Subsystem = GI->GetSubsystem<UMRSubsystem>();
		}
		void Stop()
		{
			World->DestroyWorld(false);
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
		}
		~FMarkerDoorFixture()
		{
			Stop();
			if (bHadFile) { FFileHelper::SaveArrayToFile(Original, *Path); }
			else { IFileManager::Get().Delete(*Path, false, false, true); }
		}
		AMRMarkerDoor* Spawn(AActor* Parent = nullptr, int32 Id = 42)
		{
			AMRMarkerDoor* Door = World->SpawnActor<AMRMarkerDoor>(AMRMarkerDoor::StaticClass(), Hinge);
			Door->MarkerId = Id;
			Door->MinAngle = -80;
			Door->DispatchBeginPlay();
			// 차량 로더처럼 BeginPlay 뒤에 붙임.
			if (Parent) { Door->AttachToActor(Parent, FAttachmentTransformRules::KeepWorldTransform); }
			return Door;
		}
		/** 실물 문이 Angle만큼 열렸을 때의 마커. 비스듬히 붙은 마커로 봄. */
		void Show(double Angle, int32 Count = 1, int32 Id = 42)
		{
			const FTransform Marker = FTransform(FRotator(20, -35, 12), MarkerOnDoor) * FTransform(FRotator(0, Angle, 0)) * Hinge;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Subsystem->OnMarkerMoved.Broadcast(Id, Marker.GetLocation(), Marker.Rotator(), FVector2D(15, 15));
			}
		}
	};
	FString MarkerDoorLabel(const AActor* Door) { return Door->FindComponentByClass<UTextRenderComponent>()->Text.ToString(); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRMarkerDoorSwingTest, "MRBase.MarkerDoor.SwingsOnItsHinge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRMarkerDoorSwingTest::RunTest(const FString& Parameters)
{
	FMarkerDoorFixture Fixture;
	AMRMarkerDoor* Door = Fixture.Spawn();
	const FTransform Placed = Door->GetActorTransform();
	Fixture.Show(-30, 10);
	TestEqual(TEXT("Without a closed position the door stays closed"), Door->GetOpenAngle(), 0.f);
	TestEqual(TEXT("Label tells what is missing"), MarkerDoorLabel(Door), FString(TEXT("Marker 42 · mode ? · closed position not set")));

	Fixture.Show(0, 10);
	FString Problem;
	TestTrue(TEXT("Closed position is taken"), Door->SetClosed(Problem));
	TestEqual(TEXT("Closed is 0"), Door->GetOpenAngle(), 0.f, 0.01f);
	for (const double Angle : {-5.0, -40.0, -75.0, -20.0})
	{
		Fixture.Show(Angle);
		TestEqual(TEXT("Door opens as far as the real door"), Door->GetOpenAngle(), static_cast<float>(Angle), 0.05f);
		const FVector Edge = Door->Mover->GetComponentTransform().TransformPosition(FVector(90, 0, 50));
		const FVector Real = (FTransform(FRotator(0, Angle, 0)) * Fixture.Hinge).TransformPosition(FVector(90, 0, 50));
		TestTrue(TEXT("Free edge is on the real edge"), Edge.Equals(Real, 0.1));
	}
	TestTrue(TEXT("Hinge never moves"), Door->GetActorTransform().Equals(Placed));
	TestEqual(TEXT("Label shows the angle"), MarkerDoorLabel(Door), FString(TEXT("Marker 42 · mode ? · -20°")));
	Fixture.Show(-100);
	TestEqual(TEXT("Stops at Min Angle"), Door->GetOpenAngle(), -80.f);
	Fixture.Show(100);
	TestEqual(TEXT("Stops at Max Angle"), Door->GetOpenAngle(), 90.f);
	Fixture.Show(-40, 1, 43);
	TestEqual(TEXT("Other markers are ignored"), Door->GetOpenAngle(), 90.f);

	Door->SetFollow(false);
	Fixture.Show(-40);
	TestEqual(TEXT("Follow off holds the door"), Door->GetOpenAngle(), 90.f);

	// 마커가 뒤쪽(±180도 경계)에 있어도 각도가 튀지 않아야 함.
	Door->SetFollow(true);
	Fixture.MarkerOnDoor = FVector(-70, 0.5, 0);
	Fixture.Show(0, 10);
	TestTrue(TEXT("Closed again"), Door->SetClosed(Problem));
	Fixture.Show(10);
	TestEqual(TEXT("Angle crosses 180 without a jump"), Door->GetOpenAngle(), 10.f, 0.05f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRMarkerDoorClosedTest, "MRBase.MarkerDoor.ClosedNeedsSteadyMarker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRMarkerDoorClosedTest::RunTest(const FString& Parameters)
{
	FMarkerDoorFixture Fixture;
	TestEqual(TEXT("No door in the level"), AMRMarkerDoor::SetAllClosed(Fixture.World).ToString(), FString(TEXT("No doors")));
	AMRMarkerDoor* Door = Fixture.Spawn();
	FString Problem;
	TestFalse(TEXT("Never seen"), Door->SetClosed(Problem));
	Fixture.Show(0, 9);
	TestFalse(TEXT("Too few readings"), Door->SetClosed(Problem));
	TestEqual(TEXT("Reason: view"), Problem, FString(TEXT("not in view")));
	Fixture.Show(0, 10);
	TestTrue(TEXT("Steady marker is accepted"), Door->SetClosed(Problem));

	for (int32 Index = 0; Index < 10; ++Index) { Fixture.Show(-Index); }
	TestFalse(TEXT("Moving door is refused"), Door->SetClosed(Problem));
	TestEqual(TEXT("Reason: moving"), Problem, FString(TEXT("moving")));
	Fixture.Show(-30);
	TestEqual(TEXT("Refusal keeps the earlier closed position"), Door->GetOpenAngle(), -30.f, 0.05f);

	Fixture.Subsystem->OnMarkerLost.Broadcast(42);
	TestFalse(TEXT("Lost marker is refused"), Door->SetClosed(Problem));
	Fixture.Show(-30, 3);
	TestFalse(TEXT("Readings from before the loss are not mixed in"), Door->SetClosed(Problem));
	Fixture.Show(-30, 10);
	Fixture.World->Tick(LEVELTICK_TimeOnly, 1.f);
	TestFalse(TEXT("Old readings are refused"), Door->SetClosed(Problem));
	Fixture.Show(-30);
	TestFalse(TEXT("One new reading does not revive old ones"), Door->SetClosed(Problem));

	const FVector OnDoor = Fixture.MarkerOnDoor;
	Fixture.MarkerOnDoor = FVector(5, 0, 40);
	Fixture.Show(0, 10);
	TestFalse(TEXT("Marker at the hinge is refused"), Door->SetClosed(Problem));
	TestEqual(TEXT("Reason: hinge"), Problem, FString(TEXT("too close to the hinge")));
	TestEqual(TEXT("Marker at the hinge does not turn the door"), Door->GetOpenAngle(), -30.f, 0.05f);
	const FVector BadPosition(NAN, 0, 0);
	Fixture.Subsystem->OnMarkerMoved.Broadcast(42, BadPosition, FRotator::ZeroRotator, FVector2D(15, 15));
	TestEqual(TEXT("Bad data does not turn the door"), Door->GetOpenAngle(), -30.f, 0.05f);

	Fixture.MarkerOnDoor = OnDoor;
	Fixture.Show(0, 10);
	Fixture.Spawn(nullptr, 43);
	TestEqual(TEXT("Result names the missing marker"), AMRMarkerDoor::SetAllClosed(Fixture.World).ToString(), FString(TEXT("1 of 2 set · Marker 43 not in view")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRMarkerDoorLossTest, "MRBase.MarkerDoor.LossHoldsAndCarMoves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRMarkerDoorLossTest::RunTest(const FString& Parameters)
{
	FMarkerDoorFixture Fixture;
	AMRVehicleRoot* Root = Fixture.World->SpawnActor<AMRVehicleRoot>();
	AMRMarkerDoor* Door = Fixture.Spawn(Root);
	FString Problem;
	Fixture.Show(0, 10);
	Door->SetClosed(Problem);
	Fixture.Show(-35);
	Fixture.Subsystem->OnMarkerLost.Broadcast(42);
	TestEqual(TEXT("One lost frame holds the angle"), Door->GetOpenAngle(), -35.f, 0.05f);
	TestFalse(TEXT("Door stays visible"), Door->IsHidden());
	Fixture.Show(-50);
	TestEqual(TEXT("Seen again, it goes on"), Door->GetOpenAngle(), -50.f, 0.05f);

	const FTransform Move(FRotator(0, 25, 0), FVector(40, -20, 3));
	Root->SetActorTransform(Move);
	TestTrue(TEXT("Hinge moves with the car"), Door->GetActorLocation().Equals((Fixture.Hinge * Move).GetLocation(), 0.01));
	Fixture.Hinge = Fixture.Hinge * Move;
	Fixture.Show(-20);
	TestEqual(TEXT("Angle is read at the new hinge"), Door->GetOpenAngle(), -20.f, 0.05f);

	UMRMarkerProfile* Profile = NewObject<UMRMarkerProfile>(Root);
	FMRMarkerEntry Entry;
	Entry.MarkerId = 42;
	Profile->Markers.Add(Entry);
	Root->Placement->MarkerProfile = Profile;
	TestTrue(TEXT("Door marker never places the car"), Root->Placement->IsFollowerMarker(42));
	TestEqual(TEXT("Door marker is not required for calibration"), Root->Placement->GetRequiredAlignmentMarkerCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRMarkerDoorSavedTest, "MRBase.MarkerDoor.ClosedIsSavedPerCar",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRMarkerDoorSavedTest::RunTest(const FString& Parameters)
{
	FMarkerDoorFixture Fixture;
	Fixture.GI->GetSubsystem<UMRTuningSubsystem>()->SaveValue("Depth.FarZ", 1.25f);
	AMRMarkerDoor* Door = Fixture.Spawn(Fixture.World->SpawnActor<AMRVehicleRoot>());
	// 창의 버튼과 같은 경로로 저장함.
	AActor* Owner = Fixture.World->SpawnActor<AActor>();
	UMRTuningWindowComponent* Control = NewObject<UMRTuningWindowComponent>(Owner);
	Control->bOpenOnBeginPlay = false;
	Control->RegisterComponent();
	Owner->DispatchBeginPlay();
	UMRTuningSubsystem* Tuning = Fixture.GI->GetSubsystem<UMRTuningSubsystem>();
	TestTrue(TEXT("Button is available with a door"), Tuning->IsTunableEnabled("Doors.SetClosed"));
	Fixture.Show(0, 10);
	Tuning->InvokeTunable("Doors.SetClosed");
	TestEqual(TEXT("Button reports the result"), Tuning->GetTunableText("Doors.SetClosed"), FString(TEXT("1 of 1 set")));

	// 차량 교체: 새 차량이 먼저 생기고 이전 것이 사라짐.
	AddExpectedError(TEXT("Multiple actors follow Marker 42."), EAutomationExpectedErrorFlags::Contains, 1);
	AMRMarkerDoor* Reloaded = Fixture.Spawn(Fixture.World->SpawnActor<AMRVehicleRoot>());
	Door->Destroy();
	TestFalse(TEXT("Button is still available"), !Tuning->IsTunableEnabled("Doors.SetClosed"));
	Fixture.Show(-25);
	TestEqual(TEXT("Same car keeps its closed position"), Reloaded->GetOpenAngle(), -25.f, 0.05f);
	Reloaded->Destroy();
	TestFalse(TEXT("Button is off without doors"), Tuning->IsTunableEnabled("Doors.SetClosed"));

	Owner->Destroy();
	Fixture.Stop();
	Fixture.Start();
	AMRMarkerDoor* NextDay = Fixture.Spawn(Fixture.World->SpawnActor<AMRVehicleRoot>());
	Fixture.Show(-60);
	TestEqual(TEXT("Closed position survives a restart"), NextDay->GetOpenAngle(), -60.f, 0.05f);
	float FarZ = 0.f;
	TestTrue(TEXT("Other settings are kept"), Fixture.GI->GetSubsystem<UMRTuningSubsystem>()->GetSavedValue("Depth.FarZ", FarZ) && FarZ == 1.25f);
	NextDay->Destroy();
	AMRMarkerDoor* OtherCar = Fixture.Spawn(Fixture.World->SpawnActor<AActor>());
	Fixture.Show(-60);
	TestFalse(TEXT("Another car does not use it"), OtherCar->HasClosedPosition());
	TestEqual(TEXT("Another car's door stays closed"), OtherCar->GetOpenAngle(), 0.f);
	return true;
}
#endif
