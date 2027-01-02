// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "XRStudyMarksComponent.h"

// 예제 위치 파일과 예제 차가 같이 맞아야 하는데, 둘 다 코드 시험으로는 알 수 없음.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStudyMarksExampleTest, "GMTCK_MR.StudyMarks.ExampleAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FStudyMarksExampleTest::RunTest(const FString& Parameters)
{
	UClass* CarClass = LoadClass<AActor>(nullptr, TEXT("/Game/Examples/BP_ExampleStudyCar.BP_ExampleStudyCar_C"));
	if (!TestNotNull(TEXT("Example car"), CarClass)) { return false; }
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();

	AActor* Car = World->SpawnActor<AActor>(CarClass);
	TArray<UStaticMeshComponent*> Meshes;
	Car->GetComponents(Meshes);
	int32 Targets = 0, Cards = 0;
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->ComponentTags.IsEmpty()) { continue; }
		(Mesh->ComponentTags[0].ToString().StartsWith(TEXT("target")) ? Targets : Cards)++;
		TestTrue(Mesh->ComponentTags[0].ToString() + TEXT(" is in the car"), Mesh->IsVisible() && Mesh->GetAttachParent() == Car->FindComponentByClass<UXRStudyMarksComponent>());
	}
	TestEqual(TEXT("Targets"), Targets, 5);
	TestEqual(TEXT("Number cards"), Cards, 8);
	// 실제 차에서는 커밋하지 않는 파일을 읽어야 예제 위치가 섞이지 않음.
	TestEqual(TEXT("The example reads the example file"), Car->FindComponentByClass<UXRStudyMarksComponent>()->File, FString(TEXT("Config/StudyMarks.example.csv")));
	TestEqual(TEXT("A real car reads its own"), GetDefault<UXRStudyMarksComponent>()->File, FString(TEXT("Saved/StudyMarks.csv")));

	World->EndPlay(EEndPlayReason::Quit);
	World->DestroyWorld(false);
	GI->Shutdown();
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
