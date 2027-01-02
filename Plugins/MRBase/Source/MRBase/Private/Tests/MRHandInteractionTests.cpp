// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRHandInteractionComponent.h"
#include "MRHandTestTracker.h"
#include "MRHandTestTypes.h"
#include "MRPawn.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	struct FHandInteractionFixture
	{
		UWorld* World;
		UMRHandInteractionComponent* Hands;
		TStrongObjectPtr<UMRHandTestTarget> Target;
		FHandInteractionFixture()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay();
			AActor* Owner = World->SpawnActor<AActor>();
			Hands = NewObject<UMRHandInteractionComponent>(Owner);
			Hands->RegisterComponent();
			Target.Reset(NewObject<UMRHandTestTarget>());
			World->GetSubsystem<UXRHandTargetSubsystem>()->Register(Target.Get());
		}
		~FHandInteractionFixture()
		{
			// 시작한 월드를 끝내지 않고 지우면 다음 GC에서 엔진 Water 플러그인이 죽음.
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		const FXRHandFrame& Tick()
		{
			++GFrameCounter; // 같은 프레임 번호로는 컴포넌트가 다시 Tick되지 않음.
			World->Tick(LEVELTICK_All, 1.f / 90);
			return Target->Last;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRHandInteractionReadTest, "MRBase.Hands.JointsReachTargets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRHandInteractionReadTest::RunTest(const FString& Parameters)
{
	FMRHandTestTracker Tracker;
	FHandInteractionFixture Fixture;
	Fixture.Tick();
	TestEqual(TEXT("Targets are asked once per frame"), Fixture.Target->Calls, 1);
	TestFalse(TEXT("No hand data yet is not a hand"), Fixture.Target->Last.Hands[0].bTracked || Fixture.Target->Last.Hands[1].bTracked);

	const FTransform Place(FRotator(20, 40, 60), FVector(50, -20, 110));
	Tracker.Show(1, Place);
	Tracker.Hands[1].Radii[0] = 0.f;
	Tracker.Hands[1].Radii[1] = 9.f;
	const FXRHandFrame& Frame = Fixture.Tick();
	TestTrue(TEXT("Right hand arrives as the right hand only"), Frame.Hands[1].bTracked && !Frame.Hands[0].bTracked);
	for (int32 Index = 0; Index < XRHandPointCount; ++Index)
	{
		TestTrue(TEXT("Every joint keeps its place and order"), Frame.Hands[1].Points[Index].Equals(Tracker.Hands[1].Points[Index]));
	}
	TestEqual(TEXT("Unmeasured radius gets a usable size"), Frame.Hands[1].Radii[0], 0.8f);
	TestEqual(TEXT("Oversized radius is limited"), Frame.Hands[1].Radii[1], 2.f);
	TestTrue(TEXT("Targets know whose hands these are"), Frame.Owner == Fixture.Hands->GetOwner());

	Fixture.Hands->SetAway(true);
	TestTrue(TEXT("Away is passed on"), Fixture.Tick().bAway);
	Fixture.Hands->SetAway(false);
	TestFalse(TEXT("Away ends"), Fixture.Tick().bAway);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRHandInteractionBadDataTest, "MRBase.Hands.BadDataIsNoHand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRHandInteractionBadDataTest::RunTest(const FString& Parameters)
{
	FMRHandTestTracker Tracker;
	FHandInteractionFixture Fixture;
	Tracker.Show(0, FTransform::Identity);
	TestTrue(TEXT("Good data is a hand"), Fixture.Tick().Hands[0].bTracked);

	Tracker.Hands[0].bTracked = false;
	TestFalse(TEXT("Lost hand is not used although its last pose is still sent"), Fixture.Tick().Hands[0].bTracked);
	Tracker.Show(0, FTransform::Identity);
	TestTrue(TEXT("Hand returns"), Fixture.Tick().Hands[0].bTracked);

	Tracker.Hands[0].Points[25].X = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("NaN joint rejects the hand"), Fixture.Tick().Hands[0].bTracked);
	Tracker.Show(0, FTransform::Identity);
	Tracker.Hands[0].Points.SetNum(20);
	TestFalse(TEXT("Too few joints reject the hand"), Fixture.Tick().Hands[0].bTracked);
	Tracker.Show(0, FTransform::Identity);
	Tracker.Hands[0].Radii.Reset();
	TestTrue(TEXT("Missing radii still give a hand"), Fixture.Tick().Hands[0].bTracked);
	TestEqual(TEXT("Missing radii use the default size"), Fixture.Target->Last.Hands[0].Radii[10], 0.8f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRHandInteractionPawnTest, "MRBase.Hands.PawnHasOneSource",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMRHandInteractionPawnTest::RunTest(const FString& Parameters)
{
	const UClass* PawnClass = LoadClass<AMRPawn>(nullptr, TEXT("/MRBase/Core/Pawn/BP_MRPawn.BP_MRPawn_C"));
	if (!TestNotNull(TEXT("Bundled Pawn loads"), PawnClass)) { return false; }
	const AMRPawn* Pawn = GetDefault<AMRPawn>(PawnClass);
	TArray<UActorComponent*> Sources = Pawn->GetComponentsByInterface(UXRHandSource::StaticClass());
	TestEqual(TEXT("Saved Pawn asset gets exactly one hand source"), Sources.Num(), 1);
	TestNotNull(TEXT("It is reachable from the Pawn"), Pawn->HandInteraction.Get());
	return true;
}
#endif
