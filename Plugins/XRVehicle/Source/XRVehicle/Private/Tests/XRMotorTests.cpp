#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "XRHandScene.h"
#include "XRMotorPart.h"
#include "XRPushButton.h"
#include "XRVehiclePower.h"

namespace XRMotorTests
{
	using namespace XRHandScene;

	// Gate 40 cm long, hinge at the origin, 0 = along +X. Opening turns it toward +Y: the front leads when opening, the back when closing
	struct FMotorScene : FHandScene
	{
		AXRMotorPart* Gate = nullptr;
		AXRMotorPart* Make(TFunctionRef<void(AXRMotorPart&)> Setup)
		{
			Gate = Spawn<AXRMotorPart>(FTransform::Identity, [&](AXRMotorPart& Part)
			{
				Part.MaxValue = 90;
				Part.OpenSeconds = Part.CloseSeconds = 2;
				Setup(Part);
			});
			return Gate;
		}
		AXRMotorPart* Make() { return Make([](AXRMotorPart&) {}); }
		void Run(double Seconds, double FrameSeconds = Dt)
		{
			for (double Time = 0; Time < Seconds - FrameSeconds * 0.5; Time += FrameSeconds)
			{
				World->TimeSeconds += FrameSeconds;
				if (Gate) { Gate->Tick(FrameSeconds); }
				Step();
			}
		}
		// Fingers flat along +X, palm down; the turn puts the back or the inside of the hand toward the part
		void Place(const FVector& Point, int32 H = 0) { Hand(Point, OpenGap, FRotator(0, 0, 90), H); }
		AActor* Obstacle(const FVector& Point, FName Tag = TEXT("VRObstacle"))
		{
			AActor* Actor = World->SpawnActor<AActor>();
			auto* Box = NewObject<UBoxComponent>(Actor);
			Box->SetBoxExtent(FVector(3));
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Actor->SetRootComponent(Box);
			Box->SetWorldTransform(FTransform(Point) * FHandScene::Place);
			Box->RegisterComponent();
			Actor->Tags.Add(Tag);
			return Actor;
		}
		double Angle() const { return Gate->GetValue(); }
	};
	FVector At(double AngleDeg, double Radius) { return FRotator(0, AngleDeg, 0).RotateVector(FVector(Radius, 0, 0)); }

#define VR_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "VRProjectKit.Motor." Name, Flags) bool Class::RunTest(const FString&)

VR_TEST(FXRMotorTimes, "OpensAndShutsInTime")
{
	for (const double Frame : {1.0 / 72, 1.0 / 15, 0.4})
	{
		FMotorScene Scene;
		auto* Gate = Scene.Make([](AXRMotorPart& Part) { Part.DelaySeconds = 1; Part.CloseSeconds = 4; });
		Gate->Open();
		TestTrue("Accepted", Gate->GetState() == EXRMotorState::Opening);
		Scene.Run(0.8, Frame);
		TestEqual("Waits first", Scene.Angle(), 0.0, 0.01);
		Scene.Run(1.2, Frame);
		TestEqual("Halfway after 1 s of travel", Scene.Angle(), 45.0, 45 * Frame + 1);
		Scene.Run(1.6, Frame);
		TestTrue("Open", Gate->GetState() == EXRMotorState::Open && Scene.Angle() == 90);
		Gate->Close();
		Scene.Run(3, Frame);
		TestEqual("Own closing time", Scene.Angle(), 45.0, 22.5 * Frame + 1);
		Scene.Run(2.8, Frame);
		TestTrue("Shut", Gate->GetState() == EXRMotorState::Shut && Scene.Angle() == 0);
	}
	return true;
}

VR_TEST(FXRMotorCommands, "ToggleStopsAndTurnsBack")
{
	FMotorScene Scene;
	auto* Gate = Scene.Make();
	Gate->Toggle();
	Gate->Toggle();
	TestTrue("Button and key at the same time count once", Gate->GetState() == EXRMotorState::Opening);
	Scene.Run(1);
	Gate->Toggle();
	const double Stopped = Scene.Angle();
	TestTrue("Stopped on the way", Gate->GetState() == EXRMotorState::Stopped && Stopped > 40 && Stopped < 50);
	Scene.Run(0.5);
	TestEqual("Stays", Scene.Angle(), Stopped);
	Gate->Toggle();
	Scene.Run(0.5);
	TestTrue("Back the other way", Gate->GetState() == EXRMotorState::Closing && Scene.Angle() < Stopped - 10);
	Gate->Open();
	Scene.Run(0.1);
	TestTrue("Open turns it around at once", Gate->GetState() == EXRMotorState::Opening);
	Scene.Run(2);
	Gate->Open();
	TestTrue("Already open", Gate->GetState() == EXRMotorState::Open);
	Gate->Close();
	Gate->bLocked = true;
	Scene.Run(0.2);
	TestTrue("Locked: does not move", Gate->GetState() == EXRMotorState::Open && Scene.Angle() == 90);
	Gate->Toggle();
	Gate->Close();
	TestTrue("Locked: takes no command", Gate->GetState() == EXRMotorState::Open);
	return true;
}

VR_TEST(FXRMotorHandClosing, "HandInTheWayOpensItAgain")
{
	for (const bool bFull : {false, true}) // Holding something else at the same time
	{
		FMotorScene Scene;
		auto* Gate = Scene.Make([](AXRMotorPart& Part) { Part.StartValue = 90; });
		TestTrue("Starts open", Gate->GetState() == EXRMotorState::Open);
		if (bFull) { Scene.Frame.Holder[0] = Scene.World->GetWorldSettings(); }
		Scene.Place(At(30, 25));
		Gate->Close();
		Scene.Run(0.3);
		TestTrue("Still closing before it reaches the hand", Gate->GetState() == EXRMotorState::Closing);
		double Lowest = 90, Held = 0;
		for (int32 I = 0; I < 100 && Gate->GetObstructedCount() == 0; ++I) { Scene.Run(Dt); Lowest = FMath::Min(Lowest, Scene.Angle()); Held = FMath::Max(Held, Scene.Offset().Size()); }
		TestEqual("Caught", Gate->GetObstructedCount(), 1);
		TestTrue("Opens again", Gate->GetState() == EXRMotorState::Opening);
		TestTrue("Did not go through the hand", Lowest > 25);
		TestTrue("Visible hand was carried, a little", Held > 1 && Held < 4);
		Scene.Run(2.5);
		TestTrue("Open again, once", Gate->GetState() == EXRMotorState::Open && Gate->GetObstructedCount() == 1);
	}
	return true;
}

VR_TEST(FXRMotorHandLast, "HandCaughtInTheLastFrame")
{
	FMotorScene Scene;
	auto* Gate = Scene.Make([](AXRMotorPart& Part) { Part.StartValue = 90; });
	Scene.Place(At(-4, 25));
	Gate->Close();
	Scene.Run(1.5, 0.5);
	TestTrue("Not reached yet", Gate->GetState() == EXRMotorState::Closing && Gate->GetObstructedCount() == 0 && Scene.Angle() > 20);
	Scene.Run(0.5, 0.5);
	TestTrue("Opens again", Gate->GetState() == EXRMotorState::Opening && Gate->GetObstructedCount() == 1);
	return true;
}

VR_TEST(FXRMotorHandDeep, "SlowFrameDoesNotSkipTheHand")
{
	FMotorScene Scene;
	auto* Gate = Scene.Make([](AXRMotorPart& Part) { Part.StartValue = 90; Part.CloseSeconds = 0.5; });
	Scene.Place(At(40, 33));
	Scene.Run(Dt);
	Gate->Close();
	Scene.Run(0.5, 0.5);
	TestEqual("All the way in one frame", Scene.Angle(), 0.0, 0.01);
	TestTrue("Deeper than Break Depth in one frame", Scene.Offset().Size() > Gate->BreakDepthCm);
	TestTrue("Opens again", Gate->GetState() == EXRMotorState::Opening && Gate->GetObstructedCount() == 1);
	return true;
}

VR_TEST(FXRMotorHandOther, "HandsStopOnItAndDoNotMoveIt")
{
	FMotorScene Scene;
	auto* Gate = Scene.Make();
	for (double Y = 12; Y >= -3; Y -= 0.5) { Scene.Place(FVector(25, Y, 0)); Scene.Run(Dt); }
	TestTrue("At rest: hand stopped, gate did not move", Scene.Angle() == 0 && Scene.Offset().Y > 2);
	// In front of the gate that wants to open: it waits for the hand
	Gate->Open();
	Scene.Run(0.5);
	TestTrue("Waits for the hand", Gate->GetState() == EXRMotorState::Opening && Scene.Angle() == 0 && Gate->GetObstructedCount() == 0);
	for (double Y = -3; Y <= 45; Y += 0.5) { Scene.Place(FVector(25, Y, 0)); Scene.Run(Dt); }
	TestTrue("Starts when it is gone", Scene.Angle() > 5);

	// Opening into a hand: stops there
	FMotorScene Second;
	auto* Other = Second.Make();
	Second.Place(At(60, 25));
	Other->Open();
	Second.Run(3);
	TestTrue("Opening stops at a hand", Other->GetState() == EXRMotorState::Stopped && Other->GetObstructedCount() == 1 && Second.Angle() < 65);

	// Hand behind the moving gate is no obstacle
	FMotorScene Third;
	auto* Last = Third.Make([](AXRMotorPart& Part) { Part.StartValue = 90; Part.CloseSeconds = 6; });
	Last->Close();
	Third.Run(1);
	for (double Ahead = 20; Ahead >= -6; Ahead -= 1) { Third.Place(At(Third.Angle() + Ahead, 25)); Third.Run(Dt); }
	TestTrue("Hand on the far side", Third.Offset().Size() > 0.5);
	TestTrue("Closing goes on", Last->GetState() == EXRMotorState::Closing && Last->GetObstructedCount() == 0);

	FMotorScene Fourth;
	auto* Deaf = Fourth.Make([](AXRMotorPart& Part) { Part.StartValue = 90; Part.bStopAtHands = false; });
	Fourth.Place(At(30, 25));
	Deaf->Close();
	Fourth.Run(3);
	TestTrue("Switched off", Deaf->GetState() == EXRMotorState::Shut && Deaf->GetObstructedCount() == 0);
	return true;
}

VR_TEST(FXRMotorObstacle, "ObstacleOpensItAgain")
{
	for (const double Frame : {1.0 / 72, 0.5})
	{
		FMotorScene Scene;
		auto* Gate = Scene.Make([](AXRMotorPart& Part) { Part.StartValue = 90; });
		AActor* Box = Scene.Obstacle(At(40, 30));
		Gate->Close();
		double Lowest = 90;
		for (int32 I = 0; I < 1000 && Gate->GetObstructedCount() == 0 && Gate->IsMoving(); ++I) { Scene.Run(Frame, Frame); Lowest = FMath::Min(Lowest, Scene.Angle()); }
		TestTrue("Caught before it is touched, also with slow frames", Gate->GetObstructedCount() == 1 && Lowest > 45 && Lowest < 55);
		Scene.Run(3);
		TestTrue("Open again", Gate->GetState() == EXRMotorState::Open);
		Box->Tags.Reset();
		Gate->Close();
		Scene.Run(3);
		TestTrue("Without the tag it is no obstacle", Gate->GetState() == EXRMotorState::Shut);
	}
	// Behind the shut gate, as cargo in the trunk
	FMotorScene Scene;
	auto* Gate = Scene.Make([](AXRMotorPart& Part) { Part.StartValue = 90; });
	Scene.Obstacle(FVector(30, -6, 0));
	Gate->Close();
	Scene.Run(3);
	TestTrue("Cargo inside lets it shut", Gate->GetState() == EXRMotorState::Shut);

	// Curved gate: its own boxes decide, not the hand surface
	FMotorScene Curved;
	auto* Other = Curved.Make([](AXRMotorPart& Part) { Part.StartValue = 90; });
	auto* Own = NewObject<UXRObstacleBoxComponent>(Other);
	Own->SetupAttachment(Other->Mover);
	Own->SetRelativeLocation(FVector(60, 0, 0));
	Own->RegisterComponent();
	AActor* Near = Curved.Obstacle(At(40, 20));
	Other->Close();
	Curved.Run(3);
	TestTrue("Hand surface is not used", Other->GetState() == EXRMotorState::Shut);
	Other->Open();
	Curved.Run(3);
	Near->Destroy();
	Curved.Obstacle(At(40, 60));
	Other->Close();
	Curved.Run(1.5);
	TestEqual("Obstacle box is", Other->GetObstructedCount(), 1);
	return true;
}

VR_TEST(FXRMotorSlide, "SlidingPart")
{
	FMotorScene Scene;
	auto* Door = Scene.Make([](AXRMotorPart& Part)
	{
		Part.Movement = EXRPushMovement::Slide;
		Part.MaxValue = 50;
		Part.StartValue = 50;
		Part.ContactBox->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0, 0, 90)); // Leading edge looks along the slide
	});
	Scene.Obstacle(FVector(0, 0, 20));
	Door->Close();
	Scene.Run(1.8);
	TestTrue("Obstacle", Door->GetObstructedCount() == 1 && Door->GetState() == EXRMotorState::Opening);
	return true;
}

VR_TEST(FXRMotorButton, "ButtonOnTheGateRidesAndWorks")
{
	FMotorScene Scene;
	auto* Gate = Scene.Make([](AXRMotorPart&) {});
	// Under the gate in the Outliner: hangs on its root. Face toward +Y, 3 cm out of the gate
	auto MakeButton = [&](AXRMotorPart& Owner)
	{
		return Scene.Spawn<AXRPushButton>(FTransform(FRotationMatrix::MakeFromZ(-FVector::YAxisVector).ToQuat(), FVector(30, 3, 0)), [&](AXRPushButton& Item)
		{
			Item.AttachToActor(&Owner, FAttachmentTransformRules::KeepWorldTransform);
		});
	};
	Gate->Destroy();
	Scene.Gate = Scene.World->SpawnActorDeferred<AXRMotorPart>(AXRMotorPart::StaticClass(), Scene.FHandScene::Place);
	Gate = Scene.Gate;
	auto* Button = MakeButton(*Gate);
	Gate->MaxValue = 90;
	Gate->OpenSeconds = Gate->CloseSeconds = 2;
	Gate->Buttons.Add({Button, EXRMotorCommand::Toggle});
	Gate->FinishSpawning(Scene.FHandScene::Place);
	const FVector Before = Button->GetActorLocation();
	// Index fingertip onto the button, pointing along -Y
	auto Finger = [&](double Y)
	{
		FXRHandSample& Hand = Scene.Frame.Hands[0];
		Hand = MakeHand(FTransform::Identity, OpenGap);
		const FTransform Turn(FRotator(0, -90, 0));
		const FVector Tip = Turn.TransformPosition(Hand.Points[XRHandIndexTip]);
		for (FVector& Point : Hand.Points) { Point = (FTransform(FVector(30, Y, 0) - Tip)).TransformPosition(Turn.TransformPosition(Point)); Point = Scene.FHandScene::Place.TransformPosition(Point); }
		Scene.Run(Dt);
	};
	for (double Y = 10; Y >= 3; Y -= 0.1) { Finger(Y); }
	TestEqual("Pressed", Button->GetPressCount(), 1);
	Scene.Run(0.5);
	TestTrue("Accepted, waits while the finger stays on the button", Gate->GetState() == EXRMotorState::Opening && Scene.Angle() == 0 && !Gate->IsTouched());
	for (double Y = 3; Y <= 40; Y += 1) { Finger(Y); }
	Scene.Frame.Hands[0].bTracked = false;
	Scene.Run(3);
	TestTrue("Open", Gate->GetState() == EXRMotorState::Open);
	TestTrue("Button rode along", FVector::Dist(Button->GetActorLocation(), Before) > 30);
	TestEqual("Pressed once", Button->GetPressCount(), 1);
	return true;
}

VR_TEST(FXRMotorPower, "PowerIsNeededOrFollowed")
{
	FMotorScene Scene;
	auto* Button = Scene.Spawn<AXRPushButton>(FTransform(FVector(0, 100, 0)), [](AXRPushButton&) {});
	auto* Power = Scene.Spawn<AXRVehiclePower>(FTransform::Identity, [&](AXRVehiclePower& Item) { Item.StartButton = Button; });
	auto* Window = Scene.Make([](AXRMotorPart& Part) { Part.PowerUse = EXRPowerUse::Needed; });
	auto* Mirror = Scene.Make([](AXRMotorPart& Part) { Part.PowerUse = EXRPowerUse::Follow; Part.StartValue = 90; });
	TestTrue("Found by itself, off = folded", Mirror->Power == Power && Mirror->GetState() == EXRMotorState::Shut && Mirror->GetValue() == 0);
	Window->Open();
	TestTrue("Off: no command", Window->GetState() == EXRMotorState::Shut);
	Button->OnButtonPressed.Broadcast();
	Power->TogglePower();
	TestTrue("On. Button and key at the same time count once", Power->IsOn());
	TestTrue("Mirror unfolds", Mirror->GetState() == EXRMotorState::Opening);
	Window->Open();
	TestTrue("On: works", Window->GetState() == EXRMotorState::Opening);
	Scene.Run(1);
	Button->OnButtonPressed.Broadcast();
	TestTrue("Mirror folds from where it is", !Power->IsOn() && Mirror->GetState() == EXRMotorState::Closing && Mirror->GetValue() > 30);
	Window->Tick(Dt);
	TestTrue("A move that began is finished", Window->GetState() == EXRMotorState::Opening);
	Scene.Run(3);
	TestTrue("Folded", Mirror->GetState() == EXRMotorState::Shut);

	FMotorScene On;
	On.Spawn<AXRVehiclePower>(FTransform::Identity, [](AXRVehiclePower& Item) { Item.bStartOn = true; });
	TestTrue("Starts on: unfolded", On.Make([](AXRMotorPart& Part) { Part.PowerUse = EXRPowerUse::Follow; })->GetState() == EXRMotorState::Open);
	return true;
}

#undef VR_TEST
}
#endif
