// Copyright GMTCK CX.
#include "Tests/MRVehicleTestTypes.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRAlignPointComponent.h"
#include "MRMarkerFollower.h"
#include "MRMarkerProfile.h"
#include "MRPlacementComponent.h"
#include "MRPointAlignmentComponent.h"
#include "MRSubsystem.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "MRVehicleRoot.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "XRTrackingSystemBase.h"

namespace
{
	constexpr int32 PointTestMarker = 500;

	struct FPointFixture
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		AMRVehicleRoot* Root = nullptr;
		UMRVehicleProfile* Profile = nullptr;
		UMRPointAlignmentComponent* Points = nullptr;
		FPointFixture()
		{
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Root = World->SpawnActor<AMRVehicleRoot>();
			Profile = NewObject<UMRVehicleProfile>();
			Profile->VehicleActor = AMRVehicleTestActor::StaticClass();
			Profile->VehicleRootOffset = FTransform(FRotator(0, 25, 0), FVector(90, -45, 5));
			UMRMarkerProfile* Markers = NewObject<UMRMarkerProfile>();
			Markers->CalibrationId = TEXT("PointTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
			for (int32 Id : {1, 2})
			{
				FMRMarkerEntry Entry;
				Entry.MarkerId = Id;
				Markers->Markers.Add(Entry);
			}
			Profile->MarkerProfile = Markers;
			Root->Loader->LoadVehicle(Profile);
			Root->Placement->CalibrationSettleSeconds = 0.f;
			Root->Placement->AlignmentCaptureMinSamples = 1;
			Points = NewObject<UMRPointAlignmentComponent>(Root);
			Points->RegisterComponent();
			Points->MeasuringMarkerId = PointTestMarker;
			Points->SamplesPerView = 4;
		}
		~FPointFixture()
		{
			const FString Path = Root->Placement->GetCalibrationFilePath();
			IFileManager::Get().Delete(*Path);
			IFileManager::Get().Delete(*FPaths::ChangeExtension(Path, TEXT("startup.json")));
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}
		UMRAlignPointComponent* AddPoint(int32 Order, const TCHAR* Label, const FVector& VehicleLocal, bool bCheckOnly = false)
		{
			AActor* Vehicle = Root->Loader->GetSpawnedVehicle();
			UMRAlignPointComponent* Point = NewObject<UMRAlignPointComponent>(Vehicle);
			Point->Order = Order; Point->Label = FText::FromString(Label); Point->bCheckOnly = bCheckOnly;
			Point->SetupAttachment(Vehicle->GetRootComponent());
			Point->SetRelativeLocation(VehicleLocal);
			Point->RegisterComponent();
			return Point;
		}
		void Sample(const FVector& Marker, const FVector& Viewer, int32 Count)
		{
			for (int32 I = 0; I < Count; ++I) { Points->AddSample(Marker, Viewer); }
		}
		/** 정면과 옆에서 한 번씩 봄. */
		bool Measure(UMRAlignPointComponent* Point, const FVector& Real)
		{
			if (!Points->StartMeasure(Point)) { return false; }
			Sample(Real, Real + FVector(-60, 0, 20), 4);
			Sample(Real, Real + FVector(-60, 30, 20), 4);
			return !Points->IsMeasuring();
		}
		/** 차량 Root가 Truth에 있을 때 그 점의 월드 위치. */
		FVector RealPosition(const UMRAlignPointComponent* Point, const FTransform& Truth) const
		{
			return Truth.TransformPosition(Root->GetActorTransform().InverseTransformPosition(Point->GetComponentLocation()));
		}
		void FixedMarker(int32 Id, const FTransform& Pose)
		{
			struct FParams { int32 Id; FVector Location; FRotator Rotation; FVector2D Size; } Params{Id, Pose.GetLocation(), Pose.Rotator(), FVector2D(10, 10)};
			Root->Placement->ProcessEvent(Root->Placement->FindFunctionChecked(TEXT("HandleMarkerMoved")), &Params);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPointAlignTest, "MRBase.PointAlignment.AlignCheckAndSave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPointAlignTest::RunTest(const FString& Parameters)
{
	FPointFixture F;
	UMRAlignPointComponent* Third = F.AddPoint(3, TEXT("Rear"), FVector(-150, 10, 40));
	UMRAlignPointComponent* First = F.AddPoint(1, TEXT("Front left"), FVector(120, -80, 30));
	UMRAlignPointComponent* Second = F.AddPoint(2, TEXT("Front right"), FVector(120, 80, 30));
	UMRAlignPointComponent* Wheel = F.AddPoint(4, TEXT("Steering wheel"), FVector(40, -35, 90), true);
	const TArray<UMRAlignPointComponent*> Ordered = F.Points->GetPoints();
	TestTrue(TEXT("Points follow their authored order"), Ordered.Num() == 4 && Ordered[0] == First && Ordered[2] == Third && Ordered[3] == Wheel);

	const FTransform Truth(FRotator(0, 40, 0), FVector(230, -60, 12));
	const FTransform Before = F.Root->GetActorTransform();
	const FVector RealFirst = F.RealPosition(First, Truth), RealSecond = F.RealPosition(Second, Truth), RealThird = F.RealPosition(Third, Truth);
	const FVector WheelOnCar = F.RealPosition(Wheel, Truth);
	TestTrue(TEXT("First point measured"), F.Measure(First, RealFirst));
	TestTrue(TEXT("Second point measured"), F.Measure(Second, RealSecond));
	TestFalse(TEXT("A missing alignment point blocks alignment"), F.Points->CanAlign());
	TestFalse(TEXT("Alignment refuses missing points"), F.Points->AlignVehicle());
	TestTrue(TEXT("Third point measured"), F.Measure(Third, RealThird));
	TestTrue(TEXT("Measuring never moves the car"), F.Root->GetActorTransform().Equals(Before, 0.0001));
	TestTrue(TEXT("Check-only points are not required"), F.Points->CanAlign());
	TestTrue(TEXT("Car aligns"), F.Points->AlignVehicle());
	TestTrue(TEXT("Car lands on the real pose, model offset included"), F.Root->GetActorTransform().Equals(Truth, 0.01));
	TestTrue(TEXT("Alignment is a manual placement ready to save"), F.Root->Placement->IsManualAlignment());

	// 핸들 위치가 앞으로 1.2cm, 아래로 0.5cm 틀어진 벅.
	const FVector Off(1.2, 0, -0.5);
	const FQuat VehicleRotation = F.Root->Loader->GetSpawnedVehicle()->GetActorQuat();
	TestTrue(TEXT("Adjustable part measured"), F.Measure(Wheel, WheelOnCar + VehicleRotation.RotateVector(Off)));
	FVector Error;
	TestTrue(TEXT("Error is available"), F.Points->GetPointError(Wheel, Error));
	TestTrue(TEXT("Error is expressed along the car's axes"), Error.Equals(Off, 0.01));
	TestTrue(TEXT("Status names the directions"), F.Points->GetPointStatus(Wheel).ToString().Contains(TEXT("1.2 forward")) && F.Points->GetPointStatus(Wheel).ToString().Contains(TEXT("0.5 down")));
	TestTrue(TEXT("Realigning ignores the check-only error"), F.Points->AlignVehicle() && F.Root->GetActorTransform().Equals(Truth, 0.01));

	// 저장과 복원은 기존 고정 마커 경로를 그대로 씀.
	const FTransform MarkerA(FVector(300, 50, 80)), MarkerB(FVector(180, -120, 80));
	F.FixedMarker(1, MarkerA); F.FixedMarker(2, MarkerB);
	TestTrue(TEXT("Fixed markers do not move a point alignment"), F.Root->GetActorTransform().Equals(Truth, 0.01));
	F.Root->Placement->RequestAlignmentSave();
	F.FixedMarker(1, MarkerA); F.FixedMarker(2, MarkerB);
	TestTrue(TEXT("Point alignment saves"), F.Root->Placement->WasLastCalibrationSaveSuccessful());
	F.Root->SetActorTransform(FTransform::Identity);
	F.Root->Placement->SetMarkerProfile(F.Profile->MarkerProfile.Get(), true);
	F.FixedMarker(1, MarkerA); F.FixedMarker(2, MarkerB);
	TestTrue(TEXT("Next session restores it from the fixed markers"), F.Root->GetActorTransform().Equals(Truth, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPointSetupTest, "MRBase.PointAlignment.AddedAtPlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPointSetupTest::RunTest(const FString& Parameters)
{
	FPointFixture F;
	AMRVehicleRoot* Plain = F.World->SpawnActor<AMRVehicleRoot>();
	TestNull(TEXT("Root carries no extra component before play"), Plain->FindComponentByClass<UMRPointAlignmentComponent>());
	Plain->DispatchBeginPlay();
	TestNotNull(TEXT("Play adds point alignment"), Plain->FindComponentByClass<UMRPointAlignmentComponent>());
	F.Root->DispatchBeginPlay();
	TArray<UMRPointAlignmentComponent*> Found;
	F.Root->GetComponents(Found);
	TestTrue(TEXT("An authored component is used as is"), Found.Num() == 1 && Found[0] == F.Points);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPointRejectTest, "MRBase.PointAlignment.RejectsBadPoints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPointRejectTest::RunTest(const FString& Parameters)
{
	FPointFixture F;
	UMRAlignPointComponent* A = F.AddPoint(1, TEXT("A"), FVector(120, -80, 30));
	const FTransform Before = F.Root->GetActorTransform();
	const FTransform Truth(FRotator(0, -30, 0), FVector(50, 20, 0));
	F.Measure(A, F.RealPosition(A, Truth));
	TestFalse(TEXT("One point cannot give a heading"), F.Points->AlignVehicle());
	UMRAlignPointComponent* B = F.AddPoint(2, TEXT("B"), FVector(120, 80, 30));
	UMRAlignPointComponent* C = F.AddPoint(3, TEXT("C"), FVector(-150, 0, 30));
	F.Measure(B, F.RealPosition(B, Truth));
	F.Measure(C, F.RealPosition(C, Truth) + FVector(0, 0, 12));
	TestFalse(TEXT("Points that disagree with the car are refused"), F.Points->AlignVehicle());
	TestTrue(TEXT("Refusal leaves the car in place"), F.Root->GetActorTransform().Equals(Before, 0.0001));
	TestTrue(TEXT("Refusal names a point"), F.Points->GetMessage().ToString().Contains(TEXT("largest")));
	F.Measure(C, F.RealPosition(C, Truth));
	TestTrue(TEXT("Measuring one point again is enough to recover"), F.Points->AlignVehicle() && F.Root->GetActorTransform().Equals(Truth, 0.01));

	FPointFixture Stacked;
	UMRAlignPointComponent* Low = Stacked.AddPoint(1, TEXT("Low"), FVector(100, 0, 0));
	UMRAlignPointComponent* High = Stacked.AddPoint(2, TEXT("High"), FVector(100, 5, 120));
	Stacked.Measure(Low, Stacked.RealPosition(Low, Truth)); Stacked.Measure(High, Stacked.RealPosition(High, Truth));
	TestFalse(TEXT("Vertically stacked points are refused"), Stacked.Points->AlignVehicle());
	TestTrue(TEXT("Stacked refusal leaves the car in place"), Stacked.Root->GetActorTransform().Equals(FTransform::Identity, 0.0001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPointSamplingTest, "MRBase.PointAlignment.Sampling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPointSamplingTest::RunTest(const FString& Parameters)
{
	FPointFixture F;
	UMRAlignPointComponent* P = F.AddPoint(1, TEXT("P"), FVector(100, 0, 0));
	const FVector Real(200, 100, 50), Front(-60, 0, 0), Side(-60, 30, 0);
	F.Points->AddSample(Real, Real + Front);
	TestFalse(TEXT("Samples outside a measurement are ignored"), F.Points->HasReadings());
	F.Points->StartMeasure(P);
	F.Sample(Real, Real + Front, 50);
	TestTrue(TEXT("One viewing direction is not enough"), F.Points->IsMeasuring());
	F.Sample(Real, Real + Side, 3);
	TestTrue(TEXT("The second direction needs its own samples"), F.Points->IsMeasuring());
	F.Sample(Real, Real + Side, 1);
	TestTrue(TEXT("Two directions complete the point"), !F.Points->IsMeasuring() && F.Points->HasReadings());

	// 다른 곳에서 옮겨 오는 동안의 표본이 섞이지 않아야 함.
	F.Points->StartMeasure(P);
	F.Sample(Real + FVector(0, 0, 40), Real + Front, 4);
	for (int32 I = 0; I < 10; ++I) { F.Points->AddSample(Real + FVector(0, 0, 40 - 4 * I), Real + Front); }
	F.Sample(Real, Real + Front, 4); F.Sample(Real, Real + Side, 4);
	FVector Error;
	F.Points->GetPointError(P, Error);
	const AActor* Vehicle = F.Root->Loader->GetSpawnedVehicle();
	TestTrue(TEXT("Moving the marker restarts sampling"), !F.Points->IsMeasuring() && Error.Equals(Vehicle->GetActorQuat().UnrotateVector(Real - P->GetComponentLocation()), 0.001));

	const FVector Kept = Error;
	F.Points->MaxSpread = 0.2f;
	F.Points->StartMeasure(P);
	F.Sample(Real, Real + Front, 4); F.Sample(Real + FVector(0.9, 0, 0), Real + Side, 4);
	TestFalse(TEXT("Unsteady measurement ends"), F.Points->IsMeasuring());
	TestTrue(TEXT("Unsteady measurement is reported"), F.Points->GetMessage().ToString().StartsWith(TEXT("Not measured")));
	F.Points->GetPointError(P, Error);
	TestTrue(TEXT("A failed repeat keeps the earlier reading"), Error.Equals(Kept, 0.001));

	F.Points->MinViewAngle = 0.f;
	F.Points->StartMeasure(P); F.Sample(Real, Real + Front, 4);
	TestFalse(TEXT("Zero angle measures from one direction"), F.Points->IsMeasuring());

	F.Points->StartMeasure(P);
	F.World->GetTimerManager().Tick(0.f);
	F.Points->CancelMeasure();
	TestFalse(TEXT("Cancelling stops the measurement"), F.Points->IsMeasuring());
	F.Points->ClearReadings();
	TestFalse(TEXT("Clearing removes the readings"), F.Points->HasReadings() || F.Points->GetPointError(P, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPointMarkerTest, "MRBase.PointAlignment.MeasuringMarkerStaysSeparate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPointMarkerTest::RunTest(const FString& Parameters)
{
	FPointFixture F;
	UMRAlignPointComponent* P = F.AddPoint(1, TEXT("P"), FVector(100, 0, 0));
	F.FixedMarker(1, FTransform(FVector(100, 0, 0))); F.FixedMarker(2, FTransform(FVector(0, 100, 0)));
	F.FixedMarker(PointTestMarker, FTransform(FVector(50, 50, 0)));
	F.Root->Placement->LearnMarkerLayout();
	FMRMarkerEntry Entry;
	TestFalse(TEXT("The hand-held marker is never learned as a fixed marker"), F.Profile->MarkerProfile->FindEntry(PointTestMarker, Entry));
	TestEqual(TEXT("Fixed marker count is unchanged"), F.Root->Placement->GetRequiredAlignmentMarkerCount(), 2);

	F.Points->MeasuringMarkerId = 1;
	TestFalse(TEXT("A calibration marker cannot measure"), F.Points->StartMeasure(P));
	TestFalse(TEXT("A conflicting number does not drop the calibration marker"), F.Root->Placement->IsMeasuringMarker(1));
	TestEqual(TEXT("Calibration still requires both markers"), F.Root->Placement->GetRequiredAlignmentMarkerCount(), 2);
	F.Points->MeasuringMarkerId = 0;
	TestFalse(TEXT("Zero turns measuring off"), F.Points->StartMeasure(P));
	AMRMarkerFollower* Follower = F.World->SpawnActor<AMRMarkerFollower>();
	Follower->MarkerId = PointTestMarker;
	F.Points->MeasuringMarkerId = PointTestMarker;
	TestFalse(TEXT("A followed marker cannot measure"), F.Points->StartMeasure(P));
	TestFalse(TEXT("A missing point cannot be measured"), F.Points->StartMeasure(nullptr));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPointStaleTest, "MRBase.PointAlignment.VehicleAndViewpointChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPointStaleTest::RunTest(const FString& Parameters)
{
	FPointFixture F;
	APlayerController* Controller = F.World->SpawnActor<APlayerController>();
	F.World->AddController(Controller);
	APawn* Pawn = F.World->SpawnActor<APawn>();
	USceneComponent* PawnRoot = NewObject<USceneComponent>(Pawn);
	Pawn->SetRootComponent(PawnRoot); PawnRoot->RegisterComponent();
	Controller->SetPawn(Pawn);
	UMRAlignPointComponent* A = F.AddPoint(1, TEXT("A"), FVector(100, 0, 0));
	UMRAlignPointComponent* B = F.AddPoint(2, TEXT("B"), FVector(-100, 0, 0));
	const FTransform Truth(FRotator(0, 15, 0), FVector(20, 0, 0));
	F.Measure(A, F.RealPosition(A, Truth)); F.Measure(B, F.RealPosition(B, Truth));
	const FTransform Before = F.Root->GetActorTransform();
	Pawn->SetActorLocation(FVector(30, 0, 0));
	TestFalse(TEXT("Readings taken before the viewpoint moved are not used"), F.Points->AlignVehicle());
	TestFalse(TEXT("Stale readings are cleared"), F.Points->HasReadings());
	TestTrue(TEXT("Stale readings do not move the car"), F.Root->GetActorTransform().Equals(Before, 0.0001));

	F.Measure(A, F.RealPosition(A, Truth)); F.Measure(B, F.RealPosition(B, Truth));
	Pawn->SetActorRotation(FRotator(0, 1, 0));
	TestFalse(TEXT("One degree of viewpoint rotation also discards the readings"), F.Points->AlignVehicle() || F.Points->HasReadings());

	// 첫 방향을 재고 조금 움직인 뒤 둘째 방향을 재는 경우. 1cm보다 작아 재시작 거리로는 안 걸림.
	const FVector Real = F.RealPosition(A, Truth);
	F.Points->StartMeasure(A);
	F.Sample(Real, Real + FVector(-60, 0, 20), 4);
	Pawn->SetActorLocation(FVector(30.8, 0, 0));
	F.Sample(Real + FVector(0.8, 0, 0), Real + FVector(-60, 30, 20), 4);
	TestTrue(TEXT("Samples from before the move do not complete a point"), F.Points->IsMeasuring() && !F.Points->HasReadings());
	F.Points->CancelMeasure();

	F.Measure(A, F.RealPosition(A, Truth)); F.Measure(B, F.RealPosition(B, Truth));
	TestTrue(TEXT("Both points are ready"), F.Points->CanAlign());
	F.Points->StartMeasure(A);
	F.Root->Loader->LoadVehicle(F.Profile);
	F.Points->AddSample(FVector(10, 0, 0), FVector(-50, 0, 0));
	TestFalse(TEXT("Replacing the car stops the measurement"), F.Points->IsMeasuring());
	F.AddPoint(1, TEXT("A"), FVector(100, 0, 0)); F.AddPoint(2, TEXT("B"), FVector(-100, 0, 0));
	TestFalse(TEXT("The new car does not inherit the old car's readings"), F.Points->CanAlign());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRPointSessionTest, "MRBase.PointAlignment.SessionAndRecenter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRPointSessionTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	UMRSubsystem* Session = GI->GetSubsystem<UMRSubsystem>();
	Session->SessionRunningForTest = true;
	Session->AdvanceSessionForTest(0.f);
	Session->SetMarkerTracking(true);
	AMRVehicleRoot* Root = World->SpawnActor<AMRVehicleRoot>();
	if (!Root->HasActorBegunPlay()) { Root->DispatchBeginPlay(); }
	UMRVehicleProfile* Profile = NewObject<UMRVehicleProfile>();
	Profile->VehicleActor = AMRVehicleTestActor::StaticClass();
	Root->Loader->LoadVehicle(Profile);
	UMRPointAlignmentComponent* Points = Root->FindComponentByClass<UMRPointAlignmentComponent>();
	if (TestNotNull(TEXT("Play adds point alignment"), Points))
	{
		Points->MeasuringMarkerId = PointTestMarker;
		Points->SamplesPerView = 1;
		Points->MinViewAngle = 0.f;
		TArray<UMRAlignPointComponent*> Made;
		for (int32 I = 0; I < 2; ++I)
		{
			AActor* Vehicle = Root->Loader->GetSpawnedVehicle();
			UMRAlignPointComponent* Point = NewObject<UMRAlignPointComponent>(Vehicle);
			Point->Order = I + 1;
			Point->SetupAttachment(Vehicle->GetRootComponent());
			Point->SetRelativeLocation(FVector(I ? -100 : 100, 0, 0));
			Point->RegisterComponent();
			Made.Add(Point);
		}
		const FVector Shift(30, 0, 0);
		auto MeasureBoth = [&]
		{
			for (UMRAlignPointComponent* Point : Made)
			{
				Points->StartMeasure(Point);
				Points->AddSample(Point->GetComponentLocation() + Shift, FVector(0, 0, 500));
			}
			return Points->CanAlign();
		};
		const FTransform Before = Root->GetActorTransform();
		TestTrue(TEXT("Points measured in the first session"), MeasureBoth());
		Session->SessionRunningForTest = false;
		TestFalse(TEXT("No alignment without a session"), Points->AlignVehicle());
		Session->AdvanceSessionForTest(0.f);
		Session->SessionRunningForTest = true;
		Session->AdvanceSessionForTest(0.f);
		TestFalse(TEXT("Readings from the previous session are not used"), Points->AlignVehicle() || Points->HasReadings());
		TestTrue(TEXT("Points measured again"), MeasureBoth());
		FCoreDelegates::VRHeadsetRecenter.Broadcast();
		TestFalse(TEXT("Readings from before a recenter are not used"), Points->AlignVehicle() || Points->HasReadings());
		TestTrue(TEXT("Points measured after a recenter"), MeasureBoth());
		FXRTrackingSystemDelegates::OnXRTrackingOriginChanged.Broadcast(nullptr);
		TestFalse(TEXT("Readings from before an app-side origin reset are not used"), Points->AlignVehicle() || Points->HasReadings());
		TestTrue(TEXT("The car stayed in place"), Root->GetActorTransform().Equals(Before, 0.0001));
		TestTrue(TEXT("Fresh readings align"), MeasureBoth() && Points->AlignVehicle());
		TestTrue(TEXT("The car moves to the measured points"), Root->GetActorLocation().Equals(Before.GetLocation() + Shift, 0.01));
		Session->SetMarkerTracking(false);
		TestFalse(TEXT("Measuring needs marker tracking"), Points->StartMeasure(Made[0]));
	}
	Root->Destroy();
	GI->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRLayoutFitErrorTest, "MRBase.PointAlignment.LayoutFitError",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRLayoutFitErrorTest::RunTest(const FString& Parameters)
{
	FPointFixture F;
	F.Profile->MarkerProfile->Markers[1].LocalOffset = FTransform(FVector(200, 0, 0));
	TestTrue(TEXT("No value before markers are seen"), F.Root->Placement->GetLayoutFitError() < 0.f);
	// 두 마커의 실제 간격이 배치보다 0.2cm 넓음.
	F.FixedMarker(1, FTransform::Identity);
	F.FixedMarker(2, FTransform(FVector(200.2, 0, 0)));
	TestEqual(TEXT("Half the extra distance is left at each marker"), F.Root->Placement->GetLayoutFitError(), 0.1f, 0.01f);
	F.Root->Placement->MoveVehicleTo(FTransform(FVector(10, 0, 0)));
	TestTrue(TEXT("No value once the car was placed by hand"), F.Root->Placement->GetLayoutFitError() < 0.f);
	return true;
}
#endif
