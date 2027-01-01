// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRMarkerFollower.h"
#include "MRSubsystem.h"
#include "AssetCompilingManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "UObject/StrongObjectPtr.h"

// 마스크 설정과 구멍 모양은 애셋에만 있어 코드 시험으로는 알 수 없음.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCupHolderExampleTest, "GMTCK_MR.CupHolder.ExampleAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCupHolderExampleTest::RunTest(const FString& Parameters)
{
	UClass* CupClass = LoadClass<AMRMarkerFollower>(nullptr, TEXT("/Game/Examples/BP_MarkerCup.BP_MarkerCup_C"));
	UClass* HolderClass = LoadClass<AActor>(nullptr, TEXT("/Game/Examples/BP_ExampleCupHolder.BP_ExampleCupHolder_C"));
	if (!TestNotNull(TEXT("Cup asset"), CupClass) || !TestNotNull(TEXT("Cup holder asset"), HolderClass)) { return false; }
	// 막 불러온 메시는 뒤에서 준비 중이라, 끝나기 전에 만들면 충돌이 없음.
	FAssetCompilingManager::Get().FinishAllCompilation();

	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();

	AActor* Holder = World->SpawnActor<AActor>(HolderClass);
	AMRMarkerFollower* Cup = World->SpawnActor<AMRMarkerFollower>(CupClass);
	Cup->SetActorScale3D(FVector(0.08, 0.08, 0.12));
	const UStaticMeshComponent* Mask = Cup->FindComponentByClass<UStaticMeshComponent>();
	const UTextRenderComponent* Label = Cup->FindComponentByClass<UTextRenderComponent>();
	const UStaticMeshComponent* Body = Holder->FindComponentByClass<UStaticMeshComponent>();
	if (TestNotNull(TEXT("Cup mask"), Mask) && TestNotNull(TEXT("Cup label"), Label) && TestNotNull(TEXT("Holder mesh"), Body))
	{
		// 하나라도 틀리면 가짜 컵이 보이거나 구멍이 안 뚫림.
		TestTrue(TEXT("Mask writes custom depth"), Mask->bRenderCustomDepth != 0);
		TestFalse(TEXT("Mask is not drawn"), Mask->bRenderInMainPass != 0);
		TestFalse(TEXT("Mask does not write scene depth"), Mask->bRenderInDepthPass != 0);
		TestFalse(TEXT("Mask casts no shadow"), Mask->CastShadow != 0);
		TestTrue(TEXT("The marker label stays visible"), Label->bRenderInMainPass && !Label->bRenderCustomDepth);
		TestTrue(TEXT("The holder is drawn"), Body->bRenderInMainPass && !Body->bRenderCustomDepth);

		// 바닥 Z 70에 놓인 높이 12 cm 컵의 뚜껑 마커.
		GI->GetSubsystem<UMRSubsystem>()->OnMarkerMoved.Broadcast(200, FVector(0, 6.5, 82), FRotator::ZeroRotator, FVector2D(5, 5));
		TestTrue(TEXT("The label names the marker"), Label->IsVisible() && Label->Text.ToString().StartsWith(TEXT("Marker 200")));
		const FBox Bounds = Mask->Bounds.GetBox();
		TestTrue(TEXT("Cup stands on the holder floor under its marker"),
			Bounds.Min.Equals(FVector(-4, 2.5, 70), 0.1) && Bounds.Max.Equals(FVector(4, 10.5, 82), 0.1));

		const auto SurfaceHeight = [&](double X, double Y)
		{
			FHitResult Hit;
			const FCollisionQueryParams Query(SCENE_QUERY_STAT(CupHolderTest), true);
			return World->LineTraceSingleByObjectType(Hit, FVector(X, Y, 120), FVector(X, Y, 0), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), Query)
				? Hit.ImpactPoint.Z : -1.0;
		};
		TestNearlyEqual(TEXT("Hole for the cup"), SurfaceHeight(0, 6.5), 70.0, 0.1);
		TestNearlyEqual(TEXT("Hole is wide enough for the cup"), SurfaceHeight(4.2, 6.5), 70.0, 0.1);
		TestNearlyEqual(TEXT("Second hole"), SurfaceHeight(0, -6.5), 70.0, 0.1);
		TestNearlyEqual(TEXT("Solid between the holes"), SurfaceHeight(0, 0), 77.0, 0.1);
	}

	// 시작한 월드를 끝내지 않고 지우면 다음 GC에서 엔진 Water 플러그인이 죽음.
	World->EndPlay(EEndPlayReason::Quit);
	World->DestroyWorld(false);
	GI->Shutdown();
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
