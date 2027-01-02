// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRMarkerCargo.h"
#include "MRVehicleRoot.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

// 예제 짐을 예제 트렁크에 실제로 넣어 봄. 크기·원점·충돌 설정은 애셋에만 있어 코드 시험으로는 알 수 없음.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrunkLoadingExampleTest, "GMTCK_MR.TrunkLoading.ExampleAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTrunkLoadingExampleTest::RunTest(const FString& Parameters)
{
	UClass* CargoClass = LoadClass<AMRMarkerCargo>(nullptr, TEXT("/Game/Examples/BP_MarkerCargo.BP_MarkerCargo_C"));
	UClass* TrunkClass = LoadClass<AActor>(nullptr, TEXT("/Game/Examples/BP_ExampleTrunk.BP_ExampleTrunk_C"));
	if (!TestNotNull(TEXT("Cargo asset"), CargoClass) || !TestNotNull(TEXT("Trunk asset"), TrunkClass)) { return false; }

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();

	const FTransform Place(FRotator(0, 130, 0), FVector(300, -50, 0));
	AActor* Vehicle = World->SpawnActor<AMRVehicleRoot>(AMRVehicleRoot::StaticClass(), Place);
	World->SpawnActor<AActor>(TrunkClass, Place)->AttachToActor(Vehicle, FAttachmentTransformRules::KeepWorldTransform);
	AMRMarkerCargo* Cargo = World->SpawnActor<AMRMarkerCargo>(CargoClass, Place);
	Cargo->SetActorScale3D(FVector(0.4, 0.55, 0.2));

	// 트렁크 좌표: 바닥 윗면 Z 70, 짐 원점은 윗면 가운데라 놓인 높이는 90임.
	const auto At = [&](const FVector& Location)
	{
		Cargo->SetActorLocationAndRotation(Place.TransformPosition(Location), Place.GetRotation());
		for (int32 Index = 0; Index < 25; ++Index)
		{
			++GFrameCounter; // 같은 프레임 번호로는 다시 Tick되지 않음.
			World->Tick(LEVELTICK_All, 0.02f);
		}
		return Cargo->GetTouchedPart();
	};
	const UStaticMeshComponent* Mesh = Cargo->FindComponentByClass<UStaticMeshComponent>();
	TestEqual(TEXT("Cargo resting on the trunk floor is clear"), At(FVector(-45, 0, 90)), FString());
	TestEqual(TEXT("Cargo pushed into the left side"), At(FVector(-45, 25, 90)), FString(TEXT("SideLeft")));
	TestTrue(TEXT("Contact overlay is set"), Cargo->ContactOverlay && Mesh->GetOverlayMaterial() == Cargo->ContactOverlay);
	TestEqual(TEXT("Cargo pushed into the right side"), At(FVector(-45, -25, 90)), FString(TEXT("SideRight")));
	TestEqual(TEXT("Cargo pushed into the seat back"), At(FVector(-74, 0, 90)), FString(TEXT("SeatBack")));
	TestEqual(TEXT("Cargo dragged over the lip"), At(FVector(0, 0, 95)), FString(TEXT("Lip")));
	TestEqual(TEXT("Cargo lifted over the lip is clear"), At(FVector(0, 0, 101)), FString());
	TestEqual(TEXT("Cargo set below the floor"), At(FVector(-45, 0, 86)), FString(TEXT("Floor")));

	// 시작한 월드를 끝내지 않고 지우면 다음 GC에서 엔진 Water 플러그인이 죽음.
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
