// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRHandInteractionComponent.h"
#include "MRHandTestTracker.h"
#include "MRVehicleRoot.h"
#include "XRPushPart.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

namespace
{
	// 예제 문 애셋을 추적기부터 문 각도까지 실제 경로로 움직임.
	struct FVirtualDoorFixture
	{
		FMRHandTestTracker Tracker;
		UWorld* World;
		AXRPushPart* Door = nullptr;
		FTransform Place = FTransform(FRotator(0, 130, 0), FVector(300, -50, 90));

		FVirtualDoorFixture()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay();
			AActor* Viewer = World->SpawnActor<AActor>();
			NewObject<UMRHandInteractionComponent>(Viewer)->RegisterComponent();
			if (UClass* Class = LoadClass<AXRPushPart>(nullptr, TEXT("/Game/Examples/BP_VirtualDoor.BP_VirtualDoor_C")))
			{
				Door = World->SpawnActor<AXRPushPart>(Class, Place);
			}
		}
		~FVirtualDoorFixture()
		{
			// 시작한 월드를 끝내지 않고 지우면 다음 GC에서 엔진 Water 플러그인이 죽음.
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick()
		{
			++GFrameCounter; // 같은 프레임 번호로는 컴포넌트가 다시 Tick되지 않음.
			World->Tick(LEVELTICK_All, 1.f / 90);
		}
		// 문 좌표: X는 경첩에서 손잡이 쪽, +Y는 사용자 쪽. 손가락은 위로, 손바닥은 문을 향함.
		void Palm(double Y, int32 Hand = 1)
		{
			const FTransform Pose(FRotationMatrix::MakeFromXZ(FVector::UpVector, FVector::YAxisVector).ToQuat(), FVector(70, Y, -8));
			Tracker.Show(Hand, Pose * Place);
			Tick();
		}
		void Slide(double From, double To)
		{
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(To - From) / 0.5));
			for (int32 Index = 0; Index <= Steps; ++Index) { Palm(FMath::Lerp(From, To, double(Index) / Steps)); }
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVirtualDoorPushTest, "GMTCK_MR.VirtualDoor.PalmPushesDoor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FVirtualDoorPushTest::RunTest(const FString& Parameters)
{
	FVirtualDoorFixture Fixture;
	AXRPushPart* Door = Fixture.Door;
	if (!TestNotNull(TEXT("Example door loads"), Door)) { return false; }
	Fixture.Tick();
	TestEqual(TEXT("Door starts closed"), Door->GetValue(), 0.f);
	Fixture.Slide(12, 4);
	TestEqual(TEXT("A near hand does not move it"), Door->GetValue(), 0.f);
	TestFalse(TEXT("A near hand is not a touch"), Door->IsTouched());

	Fixture.Slide(4, -20);
	const float Pushed = Door->GetValue();
	TestTrue(TEXT("Palm swings the door away from the person"), Pushed < -10 && Pushed > -30);
	TestTrue(TEXT("Touch is reported"), Door->IsTouched());
	const FVector Contact = Door->ContactBox->GetComponentTransform().InverseTransformPositionNoScale(Fixture.Tracker.Hands[1].Points[0]);
	TestTrue(TEXT("Palm stays in front of the surface"), Contact.Y >= Door->ContactBox->GetScaledBoxExtent().Y);

	Fixture.Slide(-20, 12);
	TestEqual(TEXT("Door stays where it was left"), Door->GetValue(), Pushed);
	TestFalse(TEXT("Touch ends"), Door->IsTouched());

	// 문 뒤로 돌아가서 되밀기. 손이 문을 지나가지 않게 추적을 끊고 옮김.
	Fixture.Tracker.Hands[1].bTracked = false;
	for (int32 Index = 0; Index < 60; ++Index) { Fixture.Tick(); }
	Fixture.Slide(-60, 5);
	TestEqual(TEXT("Pushing from behind closes it and stops at closed"), Door->GetValue(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVirtualDoorTrackingTest, "GMTCK_MR.VirtualDoor.TrackingLossKeepsDoor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FVirtualDoorTrackingTest::RunTest(const FString& Parameters)
{
	FVirtualDoorFixture Fixture;
	AXRPushPart* Door = Fixture.Door;
	if (!TestNotNull(TEXT("Example door loads"), Door)) { return false; }
	Fixture.Slide(12, -10);
	const float Before = Door->GetValue();
	TestTrue(TEXT("Door was pushed"), Before < -3);

	Fixture.Tracker.Hands[1].bTracked = false;
	Fixture.Tick();
	TestEqual(TEXT("One lost frame does not move it"), Door->GetValue(), Before);
	Fixture.Slide(-10.5, -20);
	TestTrue(TEXT("Push goes on after one lost frame"), Door->GetValue() < Before - 3);

	const float Left = Door->GetValue();
	Fixture.Tracker.Hands[1].bTracked = false;
	for (int32 Index = 0; Index < 90; ++Index) { Fixture.Tick(); }
	TestEqual(TEXT("Long loss does not move it"), Door->GetValue(), Left);
	TestFalse(TEXT("Long loss ends the touch"), Door->IsTouched());
	Fixture.Palm(-45);
	TestEqual(TEXT("Hand that comes back behind the door does not drag it"), Door->GetValue(), Left);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVirtualDoorAnchorTest, "GMTCK_MR.VirtualDoor.FollowsAnchorAndUnload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FVirtualDoorAnchorTest::RunTest(const FString& Parameters)
{
	FVirtualDoorFixture Fixture;
	AXRPushPart* Door = Fixture.Door;
	if (!TestNotNull(TEXT("Example door loads"), Door)) { return false; }
	AMRVehicleRoot* Root = Fixture.World->SpawnActor<AMRVehicleRoot>();
	Door->AttachToActor(Root, FAttachmentTransformRules::KeepWorldTransform);
	const FTransform Move(FRotator(0, 40, 0), FVector(100, 30, 5));
	Root->SetActorTransform(Move);
	Fixture.Place = Fixture.Place * Move;
	Fixture.Tick();
	TestTrue(TEXT("Door moves with the placed anchor"), Door->GetActorLocation().Equals(Fixture.Place.GetLocation(), 0.01));
	TestEqual(TEXT("Placing does not open it"), Door->GetValue(), 0.f);
	Fixture.Slide(12, -15);
	TestTrue(TEXT("Hand works at the new place"), Door->GetValue() < -5);

	Door->Destroy();
	Fixture.Slide(-15, -20);
	TestTrue(TEXT("Door removed while touched leaves no target behind"), !IsValid(Door));
	return true;
}
#endif
