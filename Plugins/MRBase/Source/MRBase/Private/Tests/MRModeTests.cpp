// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRTuningWindowComponent.h"
#include "MRTuningSubsystem.h"
#include "MRSubsystem.h"
#include "MRControlPanelWidget.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/PostProcessVolume.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRModeExposureTest, "MRBase.Panels.ModeExposureIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRModeExposureTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>();
	Volume->bUnbound = true;
	AActor* Owner = World->SpawnActor<AActor>();
	UMRTuningWindowComponent* Control = NewObject<UMRTuningWindowComponent>(Owner);
	Control->RegisterComponent();
	Owner->DispatchBeginPlay();
	UMRTuningSubsystem* Tuning = GI->GetSubsystem<UMRTuningSubsystem>();
	const TArray<FName> Ids = Tuning->GetTunableIds();
	const bool bMR = TestTrue(TEXT("MR exposure has its own persisted registry identity"), Ids.Contains("Display.MRExposure"));
	const bool bVR = TestTrue(TEXT("VR exposure has its own persisted registry identity"), Ids.Contains("Display.VRExposure"));
	if (bMR && bVR)
	{
		for (const FMRTunable* Row : Tuning->GetTunables())
		{
			if (Row->Id == "Display.MRExposure" || Row->Id == "Display.VRExposure") { TestTrue(TEXT("Each exposure preset participates in registry persistence"), Row->bPersist); }
		}
		const float OldMR = Tuning->GetTunableValue("Display.MRExposure");
		const float OldVR = Tuning->GetTunableValue("Display.VRExposure");
		Tuning->ApplyValue("Display.MRExposure", 1.7f, false);
		Tuning->ApplyValue("Display.VRExposure", -0.8f, false);
		TestEqual(TEXT("Editing VR does not replace MR preset"), Tuning->GetTunableValue("Display.MRExposure"), 1.7f);
		TestEqual(TEXT("Editing MR does not replace VR preset"), Tuning->GetTunableValue("Display.VRExposure"), -0.8f);
		UMRSubsystem* MR = GI->GetSubsystem<UMRSubsystem>();
		if (TestNotNull(TEXT("Display mode event source is available"), MR))
		{
			MR->OnMixedRealityChanged.Broadcast(true);
			TestEqual(TEXT("MR applies MR preset to the virtual scene"), Volume->Settings.AutoExposureBias, 1.7f);
			MR->OnMixedRealityChanged.Broadcast(false);
			TestEqual(TEXT("VR applies VR preset to the virtual scene"), Volume->Settings.AutoExposureBias, -0.8f);
			MR->OnMixedRealityChanged.Broadcast(true);
			TestEqual(TEXT("Returning to MR retains its exposure"), Volume->Settings.AutoExposureBias, 1.7f);
		}
		Tuning->ApplyValue("Display.MRExposure", OldMR, false);
		Tuning->ApplyValue("Display.VRExposure", OldVR, false);
	}
	Owner->Destroy();
	GI->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRReviewAssetLifetimeTest, "MRBase.Panels.ReviewAssetLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRReviewAssetLifetimeTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	TStrongObjectPtr<AActor> Owner(World->SpawnActor<AActor>());
	UMRVehicleLoaderComponent* Loader = NewObject<UMRVehicleLoaderComponent>(Owner.Get());
	Loader->bLoadOnBeginPlay = false;
	Loader->RegisterComponent();
	Loader->Catalog = NewObject<UMRVehicleCatalog>(Owner.Get());
	Loader->Profile = NewObject<UMRVehicleProfile>(Owner.Get());
	UMRVehicleProfile* InactiveVehicle = NewObject<UMRVehicleProfile>(Owner.Get());
	InactiveVehicle->DisplayName = FText::FromString(TEXT("Inactive vehicle"));
	Loader->Catalog->Vehicles.Add(Loader->Profile.Get());
	Loader->Catalog->Vehicles.Add(InactiveVehicle);
	const TWeakObjectPtr<UMRVehicleProfile> WeakVehicle(InactiveVehicle);
	TStrongObjectPtr<UMRControlPanelWidget> Viewer(CreateWidget<UMRControlPanelWidget>(World, UMRControlPanelWidget::StaticClass()));
	if (TestNotNull(TEXT("Review helper is created"), Viewer.Get()))
	{
		const TSharedRef<SWidget> Page = Viewer->BuildViewerPage();
		// 소프트 참조만 남은 비활성 행의 GC 생존을 검사함.
		CollectGarbage(RF_NoFlags);
		TestTrue(TEXT("Visible inactive vehicle survives garbage collection"), WeakVehicle.IsValid());
		TestEqual(TEXT("Review still resolves the current loader after GC"), Viewer->FindLoader(), Loader);
		Loader->DestroyComponent();
		UMRVehicleLoaderComponent* Replacement = NewObject<UMRVehicleLoaderComponent>(Owner.Get());
		Replacement->bLoadOnBeginPlay = false;
		Replacement->RegisterComponent();
		TestEqual(TEXT("Invalid cached loader is rediscovered"), Viewer->FindLoader(), Replacement);
	}
	Viewer.Reset();
	Owner->Destroy();
	Owner.Reset();
	GI->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
