#include "Tests/MRVehicleTestTypes.h"
// Copyright GMTCK CX.

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AMRVehicleTestActor::AMRVehicleTestActor()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("VehicleRoot")));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMeshComponent* First = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstMesh"));
	First->SetupAttachment(GetRootComponent());
	First->SetStaticMesh(Cube);
	UStaticMeshComponent* Second = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SecondMesh"));
	Second->SetupAttachment(GetRootComponent());
	Second->SetStaticMesh(Cube);
	Second->SetRelativeLocation(FVector(4, 7, 11));
}

AMRVehicleActivityTestActor::AMRVehicleActivityTestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}
void AMRVehicleActivityTestActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetActorTickEnabled(true);
}

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "MRPlacementComponent.h"
#include "MRMarkerProfile.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "MRSpectatorComponent.h"
#include "MRVehicleRoot.h"
#include "Components/SceneCaptureComponent2D.h"
#include "HAL/FileManager.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Light.h"

namespace
{
	struct FTestWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, false);
		AActor* Anchor = nullptr;
		UMRPlacementComponent* Placement = nullptr;

		FTestWorld()
		{
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Anchor = World->SpawnActor<AActor>();
			USceneComponent* Root = NewObject<USceneComponent>(Anchor);
			Anchor->SetRootComponent(Root);
			Root->RegisterComponent();
			Placement = NewObject<UMRPlacementComponent>(Anchor);
			Placement->RegisterComponent();
			Placement->bFreezeAfterCalibration = false;
		}

		~FTestWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}
	};

	UMRMarkerProfile* MakeMarkerProfile()
	{
		UMRMarkerProfile* Profile = NewObject<UMRMarkerProfile>();
		// 현장 저장값이 테스트에 섞이지 않게 함.
		Profile->CalibrationId = FGuid::NewGuid().ToString();
		FMRMarkerEntry Entry;
		Entry.MarkerId = 1;
		Profile->Markers.Add(Entry);
		return Profile;
	}

	void SendMarker(UMRPlacementComponent* Placement, int32 Id, FVector Position, float Yaw = 0.f)
	{
		// 헤드셋 없이 실제 수신 함수에 마커 이벤트를 넣음.
		struct FMarkerParams
		{
			int32 MarkerId;
			FVector Position;
			FRotator Rotation;
			FVector2D Size;
		} Params{Id, Position, FRotator(0, Yaw, 0), FVector2D(10, 10)};
		Placement->ProcessEvent(Placement->FindFunctionChecked(TEXT("HandleMarkerMoved")), &Params);
	}

	void SendMarkerLost(UMRPlacementComponent* Placement, int32 Id)
	{
		Placement->ProcessEvent(Placement->FindFunctionChecked(TEXT("HandleMarkerLost")), &Id);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRNudgeLatchTest, "MRBase.Regression.NudgeLatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRNudgeLatchTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	Fixture.Placement->NudgeVehicleInFrame(FVector(10, 0, 0), 0, 0, FVector::ZeroVector);
	Fixture.Placement->NudgeVehicleInFrame(FVector(-10, 0, 0), 0, 90, FVector::ZeroVector);
	TestTrue(TEXT("Direct nudges latch the first heading"), Fixture.Placement->HasNudgeHeading());
	TestTrue(TEXT("Opposite nudges cancel after the viewer turns"), Fixture.Anchor->GetActorLocation().IsNearlyZero());
	Fixture.Placement->Recalibrate();
	TestFalse(TEXT("Recalibration releases the heading"), Fixture.Placement->HasNudgeHeading());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRWorldYawTest, "MRBase.Regression.WorldYaw",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRWorldYawTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	Fixture.Placement->SetMarkerProfile(MakeMarkerProfile());
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0), 3.f);
	Fixture.Placement->NudgeVehicleInFrame(FVector::ZeroVector, 5.f, 0.f, FVector::ZeroVector);
	const FRotator Rotation = Fixture.Anchor->GetActorRotation();
	TestTrue(TEXT("World yaw 3 plus 5 becomes 8"), FMath::IsNearlyEqual(Rotation.Yaw, 8.0, 0.001));
	TestTrue(TEXT("Yaw nudge does not introduce world pitch"), FMath::IsNearlyZero(Rotation.Pitch, 0.001));
	TestTrue(TEXT("Yaw nudge does not introduce world roll"), FMath::IsNearlyZero(Rotation.Roll, 0.001));
	Fixture.Placement->SaveMarkerOffsetToProfile();
	const FRotator SavedRotation = Fixture.Anchor->GetActorRotation();
	TestTrue(TEXT("Saving marker calibration preserves world rotation"), SavedRotation.Equals(Rotation, 0.001));
	IFileManager::Get().Delete(*Fixture.Placement->GetCalibrationFilePath());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRProfileSwapTest, "MRBase.Regression.ProfileSwap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRProfileSwapTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	Fixture.Placement->SetMarkerProfile(MakeMarkerProfile());
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0));
	SendMarker(Fixture.Placement, 99, FVector(150, 0, 0));
	Fixture.Placement->NudgeVehicleInFrame(FVector(10, 0, 0), 0, 0, FVector::ZeroVector);
	const FTransform BeforeSwap = Fixture.Anchor->GetActorTransform();
	Fixture.Placement->SetMarkerProfile(MakeMarkerProfile());
	TestTrue(TEXT("Swapping preserves the visible anchor pose"), Fixture.Anchor->GetActorTransform().Equals(BeforeSwap));
	TestTrue(TEXT("Previous manual offsets are consumed"), Fixture.Placement->GetMarkerLocationOffset().IsNearlyZero());
	SendMarker(Fixture.Placement, 1, FVector(200, 0, 0));
	TestTrue(TEXT("A reused ID starts with fresh samples and no old offset"),
		Fixture.Anchor->GetActorLocation().Equals(FVector(200, 0, 0), 0.01));
	Fixture.Placement->LearnMarkerLayout();
	TestEqual(TEXT("Learning excludes markers from the outgoing profile"), Fixture.Placement->MarkerProfile->Markers.Num(), 1);
	IFileManager::Get().Delete(*Fixture.Placement->GetCalibrationFilePath());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRDegenerateMarkersTest, "MRBase.Regression.DegenerateMarkers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRDegenerateMarkersTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	UMRMarkerProfile* Profile = MakeMarkerProfile();
	FMRMarkerEntry Second = Profile->Markers[0];
	Second.MarkerId = 2;
	Profile->Markers.Add(Second);
	Fixture.Placement->SetMarkerProfile(Profile);
	Fixture.Placement->CalibrationSettleSeconds = 0.f;
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0), 45);
	SendMarker(Fixture.Placement, 2, FVector(100, 0, 0), 45);
	TestTrue(TEXT("Degenerate full set cannot move the anchor"), Fixture.Anchor->GetActorTransform().Equals(FTransform::Identity, 0.001));
	TestFalse(TEXT("Fallback placement cannot complete a two-marker calibration"), Fixture.Placement->bCalibrated);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRManualBaseTest, "MRBase.Regression.ManualBase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRManualBaseTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	Fixture.Placement->SetMarkerProfile(MakeMarkerProfile());
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0));
	// 새 기준으로 조정할 때 옛 마커 위치로 돌아가면 안 됨.
	Fixture.Anchor->SetActorLocation(FVector(500, 0, 0));
	Fixture.Placement->RebaseToCurrentTransform();
	Fixture.Placement->NudgeVehicleInFrame(FVector(10, 0, 0), 0, 0, FVector::ZeroVector);
	TestTrue(TEXT("Nudge stays on the manual base"), Fixture.Anchor->GetActorLocation().Equals(FVector(510, 0, 0), 0.01));
	Fixture.Placement->ResetMarkerOffset();
	TestTrue(TEXT("Discard returns to the manual base"), Fixture.Anchor->GetActorLocation().Equals(FVector(500, 0, 0), 0.01));
	Fixture.Placement->AdjustMarkerOffset(FVector(5, 0, 0), FRotator::ZeroRotator);
	TestTrue(TEXT("Script offset stays on the manual base"), Fixture.Anchor->GetActorLocation().Equals(FVector(495, 0, 0), 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPlaceThenNudgeTest, "MRBase.Regression.PlaceThenNudge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPlaceThenNudgeTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	APlayerController* Controller = Fixture.World->SpawnActor<APlayerController>();
	Fixture.World->AddController(Controller);
	APawn* Pawn = Fixture.World->SpawnActor<APawn>();
	USceneComponent* PawnRoot = NewObject<USceneComponent>(Pawn);
	Pawn->SetRootComponent(PawnRoot);
	PawnRoot->RegisterComponent();
	Controller->Possess(Pawn);
	if (!Controller->PlayerCameraManager)
	{
		Controller->PlayerCameraManager = Fixture.World->SpawnActor<APlayerCameraManager>();
		// 주인 없는 카메라 매니저는 UE 5.8 렌더 경로에서 assert로 멈춤.
		Controller->PlayerCameraManager->InitializeFor(Controller);
	}
	Fixture.Placement->SetMarkerProfile(MakeMarkerProfile());
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0));
	Fixture.Placement->PlaceInFrontOfPawn();
	const FVector Placed = Fixture.Anchor->GetActorLocation();
	TestTrue(TEXT("Place in front establishes a new base"), Placed.Equals(FVector(350, 0, 0), 0.01));
	Fixture.Placement->NudgeVehicleInFrame(FVector(10, 0, 0), 0, 0, FVector::ZeroVector);
	TestTrue(TEXT("Nudge follows the new placement"), Fixture.Anchor->GetActorLocation().Equals(FVector(360, 0, 0), 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRStaleLearnTest, "MRBase.Regression.StaleLearn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRStaleLearnTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	UMRMarkerProfile* Profile = MakeMarkerProfile();
	Fixture.Placement->SetMarkerProfile(Profile);
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0));
	Fixture.Anchor->SetActorLocation(FVector(500, 0, 0));
	Fixture.Placement->RebaseToCurrentTransform();
	Fixture.World->RealTimeSeconds += 10.0;
	Fixture.Placement->LearnMarkerLayout();
	TestTrue(TEXT("Stale observation cannot change the layout"), Profile->Markers[0].LocalOffset.Equals(FTransform::Identity));
	TestFalse(TEXT("Stale observation cannot create a calibration file"), IFileManager::Get().FileExists(*Fixture.Placement->GetCalibrationFilePath()));
	TestTrue(TEXT("Rejected learn preserves manual placement"), Fixture.Anchor->GetActorLocation().Equals(FVector(500, 0, 0), 0.01));
	IFileManager::Get().Delete(*Fixture.Placement->GetCalibrationFilePath());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRLostLearnTest, "MRBase.Regression.LostLearn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRLostLearnTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	UMRMarkerProfile* Profile = MakeMarkerProfile();
	Fixture.Placement->SetMarkerProfile(Profile);
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0));
	SendMarkerLost(Fixture.Placement, 1);
	Fixture.Anchor->SetActorLocation(FVector(500, 0, 0));
	Fixture.Placement->RebaseToCurrentTransform();
	Fixture.Placement->LearnMarkerLayout();
	TestTrue(TEXT("Lost marker cannot change its authored offset"), Profile->Markers[0].LocalOffset.Equals(FTransform::Identity));
	TestFalse(TEXT("Lost marker cannot write calibration"), IFileManager::Get().FileExists(*Fixture.Placement->GetCalibrationFilePath()));
	// 재관측 좌표에 이전 평균이 섞이면 안 됨.
	SendMarker(Fixture.Placement, 1, FVector(700, 0, 0));
	TestTrue(TEXT("Reacquisition discards samples from before loss"), Fixture.Anchor->GetActorLocation().Equals(FVector(700, 0, 0), 0.01));
	Fixture.Anchor->SetActorLocation(FVector(500, 0, 0));
	Fixture.Placement->RebaseToCurrentTransform();
	Fixture.Placement->LearnMarkerLayout();
	TestTrue(TEXT("Fresh reacquisition learns the new marker position"), Profile->Markers[0].LocalOffset.GetLocation().Equals(FVector(200, 0, 0), 0.01));
	TestTrue(TEXT("Fresh learning writes calibration"), IFileManager::Get().FileExists(*Fixture.Placement->GetCalibrationFilePath()));
	TestTrue(TEXT("Fresh learning keeps the aligned vehicle in place"), Fixture.Anchor->GetActorLocation().Equals(FVector(500, 0, 0), 0.01));
	IFileManager::Get().Delete(*Fixture.Placement->GetCalibrationFilePath());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRExpiredSettleTest, "MRBase.Regression.ExpiredSettle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRExpiredSettleTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	UMRMarkerProfile* Profile = MakeMarkerProfile();
	FMRMarkerEntry Second = Profile->Markers[0];
	Second.MarkerId = 2;
	Second.LocalOffset.SetLocation(FVector(100, 0, 0));
	Profile->Markers.Add(Second);
	Fixture.Placement->SetMarkerProfile(Profile);
	Fixture.Placement->CalibrationSettleSeconds = 1.f;
	SendMarker(Fixture.Placement, 1, FVector(0, 0, 0));
	SendMarker(Fixture.Placement, 2, FVector(100, 0, 0));
	TestFalse(TEXT("Calibration waits for settling"), Fixture.Placement->bCalibrated);
	Fixture.World->RealTimeSeconds += 2.0;
	Fixture.World->GetTimerManager().Tick(2.f);
	TestFalse(TEXT("Expired observations cannot complete at the end of settling"), Fixture.Placement->bCalibrated);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRTrackingStoppedLearnTest, "MRBase.Regression.TrackingStoppedLearn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRTrackingStoppedLearnTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	UMRMarkerProfile* Profile = MakeMarkerProfile();
	Fixture.Placement->SetMarkerProfile(Profile);
	SendMarker(Fixture.Placement, 1, FVector(100, 0, 0));
	bool bEnabled = false;
	Fixture.Placement->ProcessEvent(Fixture.Placement->FindFunctionChecked(TEXT("HandleMarkerTrackingChanged")), &bEnabled);
	Fixture.Anchor->SetActorLocation(FVector(500, 0, 0));
	Fixture.Placement->LearnMarkerLayout();
	TestTrue(TEXT("Stopping tracking invalidates previous observations"), Profile->Markers[0].LocalOffset.Equals(FTransform::Identity));
	TestFalse(TEXT("Tracking stop cannot save old observations"), IFileManager::Get().FileExists(*Fixture.Placement->GetCalibrationFilePath()));
	IFileManager::Get().Delete(*Fixture.Placement->GetCalibrationFilePath());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRFitQualityTest, "MRBase.Regression.FitQuality",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRFitQualityTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	UMRMarkerProfile* Profile = MakeMarkerProfile();
	FMRMarkerEntry Second = Profile->Markers[0];
	Second.MarkerId = 2;
	Second.LocalOffset.SetLocation(FVector(100, 0, 0));
	Profile->Markers.Add(Second);
	Fixture.Placement->SetMarkerProfile(Profile);
	Fixture.Placement->CalibrationSettleSeconds = 0.f;
	SendMarker(Fixture.Placement, 1, FVector(0, 0, 0));
	SendMarker(Fixture.Placement, 2, FVector(200, 0, 0));
	TestFalse(TEXT("A successful fit with large residual cannot calibrate"), Fixture.Placement->bCalibrated);
	Fixture.Placement->Recalibrate();
	SendMarker(Fixture.Placement, 1, FVector(0, 0, 0));
	SendMarker(Fixture.Placement, 2, FVector(100, 0, 0));
	TestTrue(TEXT("A valid fit completes calibration"), Fixture.Placement->bCalibrated);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRFailedVehicleSwapTest, "MRBase.Regression.FailedVehicleSwap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRFailedVehicleSwapTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	UMRVehicleLoaderComponent* Loader = NewObject<UMRVehicleLoaderComponent>(Fixture.Anchor);
	Loader->RegisterComponent();
	UMRVehicleProfile* Good = NewObject<UMRVehicleProfile>();
	Good->VehicleActor = AMRVehicleTestActor::StaticClass();
	UMRVehicleProfile* Bad = NewObject<UMRVehicleProfile>();
	Loader->Catalog = NewObject<UMRVehicleCatalog>();
	Loader->Catalog->Vehicles = {Good, Bad};
	Loader->LoadVehicle(Good);
	AActor* Original = Loader->GetSpawnedVehicle();
	if (!TestNotNull(TEXT("Initial vehicle spawned"), Original)) { return false; }
	Loader->NextVehicle();
	TestTrue(TEXT("Failed cycle preserves the actor"), Loader->GetSpawnedVehicle() == Original && IsValid(Original));
	TestTrue(TEXT("Failed cycle preserves the profile"), Loader->Profile == Good);
	TestEqual(TEXT("Failed cycle preserves the catalog index"), Loader->GetVehicleIndex(), 0);
	Loader->LoadVehicle(nullptr);
	TestTrue(TEXT("Null replacement preserves the actor"), Loader->GetSpawnedVehicle() == Original && IsValid(Original));
	Bad->VehicleActor = ALight::StaticClass();
	Loader->LoadVehicle(Bad);
	TestTrue(TEXT("Spawn failure preserves the actor and profile"), Loader->GetSpawnedVehicle() == Original && IsValid(Original) && Loader->Profile == Good);
	Bad->VehicleActor = AActor::StaticClass();
	Loader->LoadVehicle(Bad);
	TestTrue(TEXT("Attachment failure preserves the actor and profile"), Loader->GetSpawnedVehicle() == Original && IsValid(Original) && Loader->Profile == Good);
	Bad->VehicleActor = AMRVehicleTestActor::StaticClass();
	Bad->VehicleRootOffset.SetScale3D(FVector(1, 0, 1));
	Loader->LoadVehicle(Bad);
	TestTrue(TEXT("Zero scale rejects replacement without changing accepted actor"), Loader->GetSpawnedVehicle() == Original && Loader->Profile == Good);
	TestFalse(TEXT("Invalid transform exposes a reason"), Loader->GetLastFailureReason().IsEmpty());
	Loader->UnloadVehicle();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRVehicleSelectionsTest, "MRBase.Regression.VehicleSelections",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRVehicleSelectionsTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	Fixture.Placement->SetMarkerProfile(MakeMarkerProfile());
	UMRVehicleLoaderComponent* Loader = NewObject<UMRVehicleLoaderComponent>(Fixture.Anchor);
	Loader->RegisterComponent();
	UMRVehicleProfile* First = NewObject<UMRVehicleProfile>();
	First->VehicleActor = AMRVehicleTestActor::StaticClass();
	UMRVehicleProfile* Second = NewObject<UMRVehicleProfile>();
	Second->VehicleActor = AMRVehicleTestActor::StaticClass();
	Second->VehicleRootOffset = FTransform(FRotator(0, 17, 0), FVector(120, -30, 45));
	Loader->Catalog = NewObject<UMRVehicleCatalog>();
	Loader->Catalog->Vehicles = {First, Second};
	const FTransform AnchorPose(FRotator(0, 32, 0), FVector(500, 200, 80));
	Fixture.Anchor->SetActorTransform(AnchorPose);
	TestTrue(TEXT("Direct catalog selection succeeds"), Loader->SelectVehicle(1));
	TestEqual(TEXT("Direct selection publishes index"), Loader->GetVehicleIndex(), 1);
	TestNull(TEXT("Vehicle without marker profile clears prior profile"), Fixture.Placement->MarkerProfile.Get());
	AActor* Vehicle = Loader->GetSpawnedVehicle();
	if (!TestNotNull(TEXT("Selected vehicle spawned"), Vehicle)) { return false; }
	TestTrue(TEXT("CAD offset applied once below anchor"), Vehicle->GetActorTransform().Equals(Second->VehicleRootOffset * AnchorPose, 0.01f));
	TestTrue(TEXT("Catalog selection preserves anchor"), Fixture.Anchor->GetActorTransform().Equals(AnchorPose, 0.01f));
	TestFalse(TEXT("Invalid direct selection rejected"), Loader->SelectVehicle(2));
	TestTrue(TEXT("Rejected selection preserves vehicle and profile"), Loader->GetSpawnedVehicle() == Vehicle && Loader->Profile == Second);
	TestEqual(TEXT("Rejected selection preserves index"), Loader->GetVehicleIndex(), 1);
	TestFalse(TEXT("Rejected selection exposes reason"), Loader->GetLastFailureReason().IsEmpty());
	TestTrue(TEXT("Next wraps catalog"), (Loader->NextVehicle(), Loader->Profile == First));
	TestTrue(TEXT("Successful selection clears failure"), Loader->GetLastFailureReason().IsEmpty());
	AActor* Accepted = Loader->GetSpawnedVehicle();
	TestFalse(TEXT("Committed vehicle restores authored visibility"), Accepted->IsHidden());
	TestTrue(TEXT("Committed vehicle restores authored collision"), Accepted->GetActorEnableCollision());
	FActorSpawnParameters OwnedParams;
	OwnedParams.Owner = Accepted;
	AMRVehicleTestActor* OwnedActor = Fixture.World->SpawnActor<AMRVehicleTestActor>(AMRVehicleTestActor::StaticClass(), FTransform::Identity, OwnedParams);
	OwnedActor->AttachToComponent(Accepted->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
	AMRVehicleTestActor* ForeignActor = Fixture.World->SpawnActor<AMRVehicleTestActor>();
	ForeignActor->AttachToComponent(Accepted->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
	const FTransform ForeignPose = ForeignActor->GetActorTransform();
	Loader->UnloadVehicle();
	TestFalse(TEXT("Unload destroys owned descendants"), IsValid(OwnedActor));
	TestTrue(TEXT("Unload preserves externally attached actors"), IsValid(ForeignActor));
	TestTrue(TEXT("Preserved external actor retains world transform"), ForeignActor->GetActorTransform().Equals(ForeignPose, 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRVehicleRootContractTest, "MRBase.Regression.VehicleRootContract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRVehicleRootContractTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	AMRVehicleRoot* Root = Fixture.World->SpawnActor<AMRVehicleRoot>();
	if (!TestNotNull(TEXT("Vehicle root spawned"), Root)) { return false; }
	TestTrue(TEXT("Anchor is the root"), Root->GetRootComponent() == Root->VehicleAnchor);
	TestTrue(TEXT("Loader attaches directly to anchor"), Root->Loader->AttachTarget == Root->VehicleAnchor);
	TArray<UActorComponent*> Components;
	Root->GetComponents(Components);
	TestEqual(TEXT("Root owns anchor, placement and loader only"), Components.Num(), 3);
	const FTransform AnchorPose(FRotator(0, 45, 0), FVector(100, -150, 70));
	Root->SetActorTransform(AnchorPose);
	UMRVehicleProfile* Profile = NewObject<UMRVehicleProfile>();
	Profile->VehicleActor = AMRVehicleTestActor::StaticClass();
	Profile->VehicleRootOffset = FTransform(FRotator(0, -20, 0), FVector(300, 40, 15));
	Root->Loader->LoadVehicle(Profile);
	AActor* Vehicle = Root->Loader->GetSpawnedVehicle();
	if (!TestNotNull(TEXT("Vehicle spawned under minimal root"), Vehicle)) { return false; }
	TestTrue(TEXT("Vehicle parent is calibrated anchor"), Vehicle->GetRootComponent()->GetAttachParent() == Root->VehicleAnchor);
	TestTrue(TEXT("Root preserves accepted anchor"), Root->GetActorTransform().Equals(AnchorPose, 0.01f));
	TestTrue(TEXT("Vehicle preserves imported offset"), Vehicle->GetActorTransform().Equals(Profile->VehicleRootOffset * AnchorPose, 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRVehicleConstructedStateTest, "MRBase.Regression.ConstructedVehicleState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRVehicleConstructedStateTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	AMRVehicleRoot* Root = Fixture.World->SpawnActor<AMRVehicleRoot>();
	UMRVehicleProfile* Profile = NewObject<UMRVehicleProfile>();
	Profile->VehicleActor = AMRVehicleActivityTestActor::StaticClass();
	Root->Loader->LoadVehicle(Profile);
	AActor* Vehicle = Root->Loader->GetSpawnedVehicle();
	if (!TestNotNull(TEXT("Constructed vehicle accepted"), Vehicle)) { return false; }
	TestTrue(TEXT("Construction hidden state preserved"), Vehicle->IsHidden());
	TestFalse(TEXT("Construction collision state preserved"), Vehicle->GetActorEnableCollision());
	TestTrue(TEXT("Construction tick state preserved"), Vehicle->IsActorTickEnabled());
	Root->Loader->UnloadVehicle();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRSpectatorBoundsTest, "MRBase.Regression.SpectatorBounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRSpectatorBoundsTest::RunTest(const FString& Parameters)
{
	FTestWorld Fixture;
	AMRVehicleRoot* Root = Fixture.World->SpawnActor<AMRVehicleRoot>();
	UMRVehicleProfile* Profile = NewObject<UMRVehicleProfile>();
	Profile->VehicleActor = AMRVehicleTestActor::StaticClass();
	Profile->VehicleRootOffset.SetLocation(FVector(1000, 500, 200));
	Root->Loader->LoadVehicle(Profile);
	AActor* Vehicle = Root->Loader->GetSpawnedVehicle();
	if (!TestNotNull(TEXT("Vehicle spawned for bounds test"), Vehicle)) { return false; }
	FVector Centre, Extent;
	Vehicle->GetActorBounds(false, Centre, Extent, true);
	UMRSpectatorComponent* Spectator = NewObject<UMRSpectatorComponent>(Fixture.Anchor);
	Spectator->RegisterComponent();
	Spectator->Resolution = FIntPoint(64, 64);
	Spectator->OrbitDegreesPerSecond = 0.f;
	Spectator->SetMode(EMRSpectatorMode::Orbit);
	Spectator->TickComponent(0.016f, LEVELTICK_All, nullptr);
	USceneCaptureComponent2D* Camera = Fixture.Anchor->FindComponentByClass<USceneCaptureComponent2D>();
	if (!TestNotNull(TEXT("Orbit camera created"), Camera)) { return false; }
	FVector Expected = Centre + FVector(Spectator->OrbitDistance, 0, 0);
	Expected.Z = Centre.Z - Extent.Z + Spectator->OrbitHeight;
	TestTrue(TEXT("Orbit centres on the loaded geometry and uses its ground height"),
		Camera->GetComponentLocation().Equals(Expected, 0.01));
	TestTrue(TEXT("Orbit camera looks at the vehicle centre"),
		Camera->GetForwardVector().Equals((Centre - Expected).GetSafeNormal(), 0.001));
	Spectator->SetMode(EMRSpectatorMode::Off);
	Root->Loader->UnloadVehicle();
	return true;
}

#endif
