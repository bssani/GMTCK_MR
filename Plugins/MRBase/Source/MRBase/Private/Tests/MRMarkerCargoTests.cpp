// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRMarkerCargo.h"
#include "MRSubsystem.h"
#include "MRVehicleRoot.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/Material.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	struct FMarkerCargoFixture
	{
		TStrongObjectPtr<UGameInstance> GI;
		UWorld* World = nullptr;
		UMRSubsystem* Subsystem = nullptr;
		AMRVehicleRoot* Vehicle = nullptr;

		FMarkerCargoFixture()
		{
			GI.Reset(NewObject<UGameInstance>(GEngine));
			GI->InitializeStandalone();
			World = GI->GetWorld();
			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay();
			Subsystem = GI->GetSubsystem<UMRSubsystem>();
			Vehicle = World->SpawnActor<AMRVehicleRoot>();
		}
		~FMarkerCargoFixture()
		{
			// 시작한 월드를 끝내지 않고 지우면 다음 GC에서 엔진 Water 플러그인이 죽음.
			World->EndPlay(EEndPlayReason::Quit);
			World->DestroyWorld(false);
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
		}
		/** 크기(cm)의 상자 메시. */
		UStaticMeshComponent* AddMesh(AActor* Owner, const TCHAR* Name, const FVector& Center, const FVector& Size)
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Owner, Name);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			if (Owner->GetRootComponent()) { Mesh->SetupAttachment(Owner->GetRootComponent()); }
			else { Owner->SetRootComponent(Mesh); }
			Mesh->SetRelativeLocation(Center);
			Mesh->SetRelativeScale3D(Size / 100.0);
			Mesh->RegisterComponent();
			return Mesh;
		}
		UStaticMeshComponent* AddPart(const TCHAR* Name, const FVector& Center, const FVector& Size, bool bOnVehicle = true)
		{
			AActor* Part = World->SpawnActor<AActor>();
			UStaticMeshComponent* Mesh = AddMesh(Part, Name, Center, Size);
			if (bOnVehicle) { Part->AttachToActor(Vehicle, FAttachmentTransformRules::KeepWorldTransform); }
			return Mesh;
		}
		/** 한 변 20 cm, 원점이 중심인 짐. */
		AMRMarkerCargo* AddCargo(const FVector& Location, int32 Id = 42)
		{
			// 번호 0으로 시작하면 꺼지므로 BeginPlay 전에 넣음.
			AMRMarkerCargo* Cargo = World->SpawnActorDeferred<AMRMarkerCargo>(AMRMarkerCargo::StaticClass(), FTransform(Location));
			Cargo->MarkerId = Id;
			Cargo->FinishSpawning(FTransform(Location));
			AddMesh(Cargo, TEXT("Cargo"), FVector::ZeroVector, FVector(20))->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Cargo->ContactOverlay = UMaterial::GetDefaultMaterial(MD_Surface);
			return Cargo;
		}
		void Tick(double Seconds = 0.02)
		{
			for (; Seconds > 0; Seconds -= 0.02)
			{
				++GFrameCounter; // 같은 프레임 번호로는 다시 Tick되지 않음.
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}
		/** 짐을 옮기고 표시 유지 시간이 지난 결과. */
		bool TouchesAt(AMRMarkerCargo* Cargo, const FVector& Location, const FRotator& Rotation = FRotator::ZeroRotator)
		{
			Cargo->SetActorLocationAndRotation(Location, Rotation);
			Tick(0.5);
			return Cargo->IsTouching();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRMarkerCargoVehicleTest, "MRBase.MarkerCargo.TouchesOnlyVisibleVehicleMeshes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRMarkerCargoVehicleTest::RunTest(const FString& Parameters)
{
	FMarkerCargoFixture Fixture;
	UStaticMeshComponent* Wall = Fixture.AddPart(TEXT("Wall"), FVector(100, 0, 0), FVector(4, 100, 100));
	AMRMarkerCargo* Cargo = Fixture.AddCargo(FVector(0, 0, 0));
	UStaticMeshComponent* Mesh = Cargo->FindComponentByClass<UStaticMeshComponent>();
	const UTextRenderComponent* Label = Cargo->FindComponentByClass<UTextRenderComponent>();
	TestFalse(TEXT("Cargo away from the vehicle is clear"), Fixture.TouchesAt(Cargo, FVector::ZeroVector));
	TestTrue(TEXT("Cargo in the wall touches"), Fixture.TouchesAt(Cargo, FVector(95, 0, 0)));
	TestEqual(TEXT("Touched part name"), Cargo->GetTouchedPart(), FString(TEXT("Wall")));
	TestTrue(TEXT("Contact overlay is shown"), Mesh->GetOverlayMaterial() == Cargo->ContactOverlay);
	TestEqual(TEXT("Label names the part"), Label->Text.ToString(), FString(TEXT("Marker 42 · waiting · touching Wall")));

	Cargo->SetActorLocation(FVector::ZeroVector);
	Fixture.Tick(0.1);
	TestTrue(TEXT("A short gap keeps the contact shown"), Cargo->IsTouching());
	Fixture.Tick(0.4);
	TestFalse(TEXT("Contact clears after the hold"), Cargo->IsTouching());
	TestNull(TEXT("Contact overlay is removed"), Mesh->GetOverlayMaterial());
	TestEqual(TEXT("Label clears"), Label->Text.ToString(), FString(TEXT("Marker 42 · waiting")));

	// 짐은 그대로 두고 차를 옮겨도 판정이 따라감.
	Fixture.Vehicle->SetActorLocation(FVector(-95, 0, 0));
	Fixture.Tick(0.1);
	TestTrue(TEXT("Moving the vehicle into the cargo touches"), Cargo->IsTouching());
	Fixture.Vehicle->SetActorLocation(FVector::ZeroVector);

	Fixture.AddPart(TEXT("RoomFloor"), FVector(0, 300, 0), FVector(100, 100, 4), false);
	TestFalse(TEXT("Meshes outside the vehicle are ignored"), Fixture.TouchesAt(Cargo, FVector(0, 300, 0)));

	UBoxComponent* Box = NewObject<UBoxComponent>(Fixture.Vehicle);
	Box->SetupAttachment(Fixture.Vehicle->GetRootComponent());
	Box->SetRelativeLocation(FVector(0, 600, 0));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->RegisterComponent();
	TestFalse(TEXT("Hand boxes on the vehicle are ignored"), Fixture.TouchesAt(Cargo, FVector(0, 600, 0)));

	Wall->SetRenderInMainPass(false);
	TestFalse(TEXT("Mask meshes are ignored"), Fixture.TouchesAt(Cargo, FVector(95, 0, 0)));
	Wall->SetRenderInMainPass(true);
	Wall->SetVisibility(false);
	TestFalse(TEXT("Hidden meshes are ignored"), Fixture.TouchesAt(Cargo, FVector(95, 0, 0)));
	Wall->SetVisibility(true);
	Wall->GetOwner()->SetActorHiddenInGame(true);
	TestFalse(TEXT("Hidden vehicle actors are ignored"), Fixture.TouchesAt(Cargo, FVector(95, 0, 0)));
	Wall->GetOwner()->SetActorHiddenInGame(false);
	TestTrue(TEXT("Showing the wall touches again"), Fixture.TouchesAt(Cargo, FVector(95, 0, 0)));

	// 차량 BP 안에 Child Actor로 넣은 파트.
	UChildActorComponent* Slot = NewObject<UChildActorComponent>(Fixture.Vehicle);
	Slot->SetupAttachment(Fixture.Vehicle->GetRootComponent());
	Slot->SetChildActorClass(AActor::StaticClass());
	Slot->RegisterComponent();
	AActor* Child = Slot->GetChildActor();
	if (!TestNotNull(TEXT("Child actor"), Child)) { return false; }
	Fixture.AddMesh(Child, TEXT("ChildWall"), FVector(0, 1200, 0), FVector(4, 100, 100));
	Child->AttachToComponent(Slot, FAttachmentTransformRules::KeepWorldTransform);
	TestTrue(TEXT("Child actor meshes touch"), Fixture.TouchesAt(Cargo, FVector(0, 1200, 0)));
	Slot->SetVisibility(false);
	TestFalse(TEXT("Meshes of a hidden child actor are ignored"), Fixture.TouchesAt(Cargo, FVector(0, 1200, 0)));

	AMRMarkerCargo* Other = Fixture.AddCargo(FVector(0, 900, 0), 43);
	Other->AttachToActor(Fixture.Vehicle, FAttachmentTransformRules::KeepWorldTransform);
	TestFalse(TEXT("Other cargo is ignored"), Fixture.TouchesAt(Cargo, FVector(0, 900, 0)));

	Fixture.TouchesAt(Cargo, FVector(95, 0, 0));
	Wall->GetOwner()->Destroy();
	Fixture.Tick(0.5);
	TestFalse(TEXT("Removing the vehicle clears the contact"), Cargo->IsTouching());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRMarkerCargoToleranceTest, "MRBase.MarkerCargo.ToleranceAndRealSurfaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRMarkerCargoToleranceTest::RunTest(const FString& Parameters)
{
	FMarkerCargoFixture Fixture;
	// 윗면이 Z 0인 바닥. 짐 중심이 10이면 딱 놓인 자리임.
	Fixture.AddPart(TEXT("Floor"), FVector(0, 0, -2), FVector(200, 200, 4));
	AMRMarkerCargo* Cargo = Fixture.AddCargo(FVector(0, 0, 50));
	TestFalse(TEXT("Resting on the floor is clear"), Fixture.TouchesAt(Cargo, FVector(0, 0, 10)));
	TestFalse(TEXT("Marker noise inside the tolerance is clear"), Fixture.TouchesAt(Cargo, FVector(0, 0, 9)));
	TestTrue(TEXT("Deeper than the tolerance touches"), Fixture.TouchesAt(Cargo, FVector(0, 0, 8)));
	Cargo->Tolerance = 3.f;
	TestFalse(TEXT("A larger tolerance clears the same pose"), Fixture.TouchesAt(Cargo, FVector(0, 0, 8)));
	Cargo->Tolerance = 1.5f;
	TestFalse(TEXT("Level cargo at this height is clear"), Fixture.TouchesAt(Cargo, FVector(0, 0, 11)));
	TestTrue(TEXT("Tilted cargo touches with its edge"), Fixture.TouchesAt(Cargo, FVector(0, 0, 11), FRotator(45, 0, 0)));
	Cargo->Tolerance = 100.f;
	TestFalse(TEXT("A tolerance larger than the cargo stays valid"), Fixture.TouchesAt(Cargo, FVector(0, 0, 8)));
	Cargo->Tolerance = 1.5f;

	// 속까지 채운 단순 충돌이 있어도 실제 면에 닿을 때만 접촉임.
	Fixture.AddPart(TEXT("Shell"), FVector(1000, 0, 0), FVector(200, 200, 200));
	TestFalse(TEXT("Cargo inside a shell is clear"), Fixture.TouchesAt(Cargo, FVector(1000, 0, 0)));
	TestTrue(TEXT("Cargo through the shell surface touches"), Fixture.TouchesAt(Cargo, FVector(1100, 0, 0)));

	// 마커 추종은 액터 Scale로 크기를 정함.
	Cargo->SetActorScale3D(FVector(1, 1, 3));
	TestTrue(TEXT("Actor scale changes the checked size"), Fixture.TouchesAt(Cargo, FVector(0, 0, 20)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRMarkerCargoMarkerTest, "MRBase.MarkerCargo.FollowsMarkerAndLoss",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRMarkerCargoMarkerTest::RunTest(const FString& Parameters)
{
	FMarkerCargoFixture Fixture;
	Fixture.AddPart(TEXT("Wall"), FVector(100, 0, 0), FVector(4, 100, 100));
	AMRMarkerCargo* Cargo = Fixture.AddCargo(FVector::ZeroVector);
	const auto Show = [&Fixture](const FVector& Location, int32 Id = 42)
	{
		Fixture.Subsystem->OnMarkerMoved.Broadcast(Id, Location, FRotator::ZeroRotator, FVector2D(5, 5));
		Fixture.Tick(0.5);
	};
	Show(FVector(95, 0, 0), 43);
	TestFalse(TEXT("Another marker does not move this cargo"), Cargo->IsTouching());
	Show(FVector(95, 0, 0));
	TestTrue(TEXT("The marker carries the cargo into the wall"), Cargo->IsTouching());
	Fixture.Subsystem->OnMarkerLost.Broadcast(42);
	Fixture.Tick(0.5);
	TestTrue(TEXT("Held cargo keeps its contact"), Cargo->IsTouching());
	Cargo->WhenLost = EMRMarkerWhenLost::Hide;
	Show(FVector(95, 0, 0));
	Fixture.Subsystem->OnMarkerLost.Broadcast(42);
	Fixture.Tick(0.5);
	TestFalse(TEXT("Hidden cargo has no contact"), Cargo->IsTouching());
	Show(FVector(95, 0, 0));
	TestTrue(TEXT("Contact returns with the marker"), Cargo->IsTouching());
	return true;
}
#endif
