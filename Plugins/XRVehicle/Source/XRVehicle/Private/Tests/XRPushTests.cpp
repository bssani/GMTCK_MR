#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "XRHandTarget.h"
#include "XRPushButton.h"
#include "XRPushMotion.h"

namespace XRPushTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Dt = 1.f / 72;

	// Palm at P, fingers spread around it. Middle fingertip placed separately to model a curled hand
	FXRHandSample HandAt(const FVector& P, double Radius = 0.8)
	{
		FXRHandSample Hand;
		Hand.bTracked = true;
		for (int32 I = 0; I < XRHandPointCount; ++I) { Hand.Points[I] = P + FVector(I % 5 - 2, 0, I / 5 - 2); Hand.Radii[I] = Radius; }
		return Hand;
	}

	struct FRun
	{
		FXRPushMotion Motion;
		FXRHandSample Hands[2];
		void Step(double Seconds = Dt) { Motion.Advance(Hands, Seconds); }
		// Move left hand along box normal through rest pose, small steps
		void Move(double FromY, double ToY, double X = 20, double StepCm = 0.5)
		{
			const int32 Count = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(ToY - FromY) / StepCm));
			for (int32 I = 0; I <= Count; ++I) { Hands[0] = HandAt(FVector(X, FMath::Lerp(FromY, ToY, double(I) / Count), 0)); Step(); }
		}
	};

	// Panel 40 x 2 x 20 cm, hinge at one end. Front push (+Y face) turns it negative
	FRun Panel(double Min = -60, double Max = 60)
	{
		FRun Run;
		Run.Motion.Box = FTransform(FVector(20, 0, 0));
		Run.Motion.HalfSizeCm = FVector(20, 1, 10);
		Run.Motion.Min = Min; Run.Motion.Max = Max;
		return Run;
	}

#define VR_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "VRProjectKit.Push." Name, Flags) bool Class::RunTest(const FString&)

VR_TEST(FXRPushMoves, "MovesWithHandAndStays")
{
	FRun Run = Panel();
	Run.Move(10, -8);
	TestTrue("Front push turns panel", Run.Motion.Value < -10);
	TestTrue("Visible hand follows tracked hand", Run.Motion.GetStop(0).Size() < 0.05);
	const double Pushed = Run.Motion.Value;
	Run.Move(-8, 15);
	TestEqual("Stays where it was left", Run.Motion.Value, Pushed, 0.01);
	TestFalse("Touch ended", Run.Motion.IsTouching(0));
	return true;
}

VR_TEST(FXRPushBothFaces, "BackFacePushesOtherWay")
{
	FRun Run = Panel();
	Run.Move(-10, 8);
	TestTrue("Back push turns panel the other way", Run.Motion.Value > 10);
	return true;
}

VR_TEST(FXRPushLimit, "HandStopsAtLimit")
{
	FRun Run = Panel(0, 60);
	Run.Move(10, -6);
	TestEqual("Panel stays at its limit", Run.Motion.Value, 0.0);
	// Front plane y=1, radius 0.8, palm at -6
	TestEqual("Visible hand held at the surface", Run.Motion.GetStop(0), FVector(0, 7.8, 0), 0.02f);
	return true;
}

VR_TEST(FXRPushNoPullBack, "PassedThroughHandDoesNotPullBack")
{
	FRun Run = Panel(-20, 60);
	Run.Move(10, -18);
	TestEqual("Panel at limit", Run.Motion.Value, -20.0, 0.001);
	Run.Move(-18, 20);
	TestEqual("Withdrawal through the panel leaves it alone", Run.Motion.Value, -20.0, 0.001);
	TestFalse("Free again", Run.Motion.IsIgnored(0));
	return true;
}

VR_TEST(FXRPushCurled, "CurledFingerBehindEdgeDoesNotPullBack")
{
	// Palm pushes the front, one fingertip hangs over the free edge behind the panel
	FRun Run = Panel(-20, 60);
	auto Curled = [](double Y, double TipX) { FXRHandSample Hand = HandAt(FVector(30, Y, 0)); Hand.Points[15] = FVector(TipX, Y - 6, 0); return Hand; };
	for (double Y = 10; Y > -2; Y -= 0.5) { Run.Hands[0] = Curled(Y, 46); Run.Step(); }
	const double Pushed = Run.Motion.Value;
	TestTrue("Pushed", Pushed < -1);
	for (double X = 46; X > 34; X -= 1) { Run.Hands[0] = Curled(-1.5, X); Run.Step(); }
	TestEqual("Finger arriving over the edge does not push", Run.Motion.Value, Pushed, 0.5);
	const double BeforeExit = Run.Motion.Value;
	for (double Y = -1.5; Y < 25; Y += 0.5) { Run.Hands[0] = Curled(Y, 34); Run.Step(); }
	TestEqual("Finger does not drag the panel on the way out", Run.Motion.Value, BeforeExit, 0.01);
	return true;
}

VR_TEST(FXRPushFast, "FastHandCannotSkipThinPanel")
{
	FRun Run = Panel();
	Run.Hands[0] = HandAt(FVector(20, 8, 0)); Run.Step();
	Run.Hands[0] = HandAt(FVector(20, -8, 0)); Run.Step();
	TestEqual("Front face touched", Run.Motion.GetFace(0), 0);
	Run.Step(); Run.Step();
	TestTrue("Panel pushed", Run.Motion.Value < -10);
	TestTrue("Hand not inside", Run.Motion.GetStop(0).Size() < 0.05);
	return true;
}

VR_TEST(FXRPushBreak, "DeepHandLetsGo")
{
	FRun Run = Panel(0, 60);
	Run.Move(10, -25);
	TestFalse("Let go", Run.Motion.IsTouching(0));
	TestEqual("Visible hand returns to the tracked hand", Run.Motion.GetStop(0), FVector::ZeroVector);
	Run.Move(-25, 0);
	TestTrue("Clear hand may push the back on purpose", Run.Motion.Value > 1);
	return true;
}

VR_TEST(FXRPushBreakNear, "LetGoHandNearPanelIsIgnored")
{
	FRun Run = Panel(0, 60);
	Run.Motion.BreakDepthCm = 2;
	Run.Move(10, -2);
	TestTrue("Ignored while still inside", Run.Motion.IsIgnored(0));
	Run.Move(-2, 12);
	TestEqual("No pull back", Run.Motion.Value, 0.0);
	TestFalse("Ready for the next push", Run.Motion.IsIgnored(0));
	return true;
}

VR_TEST(FXRPushLost, "TrackingLossIsAPause")
{
	FRun Run = Panel();
	Run.Move(10, -5);
	const double Held = Run.Motion.Value;
	Run.Hands[0].bTracked = false;
	for (int32 I = 0; I < 5; ++I) { Run.Step(); }
	TestEqual("Panel waits", Run.Motion.Value, Held);
	TestTrue("Touch kept", Run.Motion.IsTouching(0));
	Run.Hands[0] = HandAt(FVector(20, -6, 0)); Run.Step();
	TestTrue("Near return continues", Run.Motion.Value < Held);
	const double Continued = Run.Motion.Value;
	Run.Hands[0].bTracked = false; Run.Step();
	Run.Hands[0] = HandAt(FVector(20, -16, 0)); Run.Step(); Run.Step();
	TestEqual("Far return is not applied at once", Run.Motion.Value, Continued);
	Run.Hands[0].bTracked = false;
	for (int32 I = 0; I < 60; ++I) { Run.Step(); }
	TestFalse("Long loss ends the touch", Run.Motion.IsTouching(0));
	return true;
}

VR_TEST(FXRPushAppear, "HandAppearingInsideDoesNotPush")
{
	FRun Run = Panel();
	Run.Hands[0] = HandAt(FVector(20, 0, 0)); Run.Step(); Run.Step();
	TestEqual("No push", Run.Motion.Value, 0.0);
	TestTrue("Ignored until clear", Run.Motion.IsIgnored(0));
	return true;
}

VR_TEST(FXRPushFingerLost, "FingerMovedWhileLostDoesNotPress")
{
	FRun Run = Panel(0, 60);
	Run.Motion.bIndexTipOnly = true;
	auto Tip = [](double Y) { FXRHandSample Hand = HandAt(FVector(20, 12, 0)); Hand.Points[XRHandIndexTip] = FVector(20, Y, 0); return Hand; };
	Run.Hands[0] = Tip(3); Run.Step();
	Run.Hands[0].bTracked = false; Run.Step();
	Run.Hands[0] = Tip(0); Run.Step(); Run.Step();
	TestFalse("Unseen path is no touch", Run.Motion.IsTouching(0));
	for (double Y = 0; Y < 6; Y += 0.5) { Run.Hands[0] = Tip(Y); Run.Step(); }
	for (double Y = 6; Y > 1; Y -= 0.5) { Run.Hands[0] = Tip(Y); Run.Step(); }
	TestTrue("Next touch works", Run.Motion.IsTouching(0));
	// Short loss in front of the part must not cost a touch
	FRun Near = Panel(0, 60);
	Near.Hands[0] = HandAt(FVector(20, 3, 0)); Near.Step();
	Near.Hands[0].bTracked = false; Near.Step();
	Near.Move(2.5, 0);
	TestTrue("Touch after a short loss", Near.Motion.IsTouching(0));
	return true;
}

VR_TEST(FXRPushFirstFace, "FirstTouchedFaceWins")
{
	// One finger meets the front early, more fingers meet the back late in the same frame
	FRun Run = Panel();
	FXRHandSample Before = HandAt(FVector(20, -10, 0)), After = HandAt(FVector(20, 0, 0));
	Before.Points[XRHandIndexTip] = FVector(20, 2, 0);
	After.Points[XRHandIndexTip] = FVector(20, -4, 0);
	Run.Hands[0] = Before; Run.Step();
	Run.Hands[0] = After; Run.Step();
	TestEqual("Front", Run.Motion.GetFace(0), 0);
	return true;
}

VR_TEST(FXRPushWide, "LargeTurnIsNotDropped")
{
	FRun Run = Panel(-170, 170);
	Run.Motion.bIndexTipOnly = true;
	Run.Motion.Box = FTransform(FVector(20, 10, 0));
	Run.Hands[0] = HandAt(FVector(10, 14, 0));
	Run.Hands[0].Points[XRHandIndexTip] = FVector(10, 14, 0); Run.Step();
	Run.Hands[0].Points[XRHandIndexTip] = FVector(10, -8, 0);
	for (int32 I = 0; I < 20; ++I) { Run.Step(); }
	TestTrue("Turned past 90 deg", Run.Motion.Value < -90);
	return true;
}

VR_TEST(FXRPushLockedReturn, "LockedPartDoesNotReturn")
{
	FRun Run = Panel();
	Run.Motion.bReturn = true;
	Run.Motion.Value = 30;
	Run.Motion.Reset();
	Run.Motion.bLocked = true;
	Run.Step();
	TestEqual("Holds", Run.Motion.Value, 30.0);
	Run.Motion.bLocked = false;
	Run.Step();
	TestTrue("Returns after unlock", Run.Motion.Value < 30);
	return true;
}

VR_TEST(FXRPushTwoHands, "OppositeHandOnlyStops")
{
	FRun Run = Panel();
	Run.Move(10, -4);
	const double Held = Run.Motion.Value;
	for (double Y = -25; Y < 0; Y += 0.5) { Run.Hands[1] = HandAt(FVector(20, Y, 0)); Run.Step(); }
	TestEqual("First hand keeps the panel", Run.Motion.Value, Held, 0.01);
	TestTrue("Second hand is held back", Run.Motion.IsTouching(1) && Run.Motion.GetStop(1).Size() > 1);
	return true;
}

VR_TEST(FXRPushLocked, "LockedPanelStopsHand")
{
	FRun Run = Panel();
	Run.Motion.bLocked = true;
	Run.Move(10, -4);
	TestEqual("Locked", Run.Motion.Value, 0.0);
	TestEqual("Hand held", Run.Motion.GetStop(0).Y, 5.8, 0.02);
	return true;
}

VR_TEST(FXRPushRate, "SameResultAtAnyFrameRate")
{
	FRun Fine = Panel(), Coarse = Panel();
	Fine.Move(10, -8, 20, 0.1);
	Coarse.Move(10, -8, 20, 3);
	TestEqual("Same angle", Fine.Motion.Value, Coarse.Motion.Value, 0.05);
	return true;
}

VR_TEST(FXRPushTilted, "TiltedAndFlippedBoxes")
{
	for (const FRotator& Rotation : {FRotator(0, 180, 0), FRotator(0, 0, 25), FRotator(0, 20, 0)})
	{
		FRun Run = Panel(-80, 80);
		Run.Motion.Box = FTransform(Rotation, FVector(20, 0, 0));
		const FVector Normal = Rotation.RotateVector(FVector::YAxisVector);
		for (double D = 10; D > -6; D -= 0.5) { Run.Hands[0] = HandAt(FVector(20, 0, 0) + Normal * D); Run.Step(); }
		TestTrue("Moved away from the hand", FMath::Sign(Run.Motion.Value) == -FMath::Sign(Normal.Y) && FMath::Abs(Run.Motion.Value) > 5);
		TestTrue("Hand outside", Run.Motion.GetStop(0).Size() < 0.05);
	}
	return true;
}

VR_TEST(FXRPushActors, "ActorsInRotatedWorld")
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay(); // No game mode in this world
	auto* Targets = World->GetSubsystem<UXRHandTargetSubsystem>();
	const FTransform Place(FRotator(20, 130, 10), FVector(300, -50, 90));

	// ── Button ──
	auto* Button = World->SpawnActor<AXRPushButton>(AXRPushButton::StaticClass(), Place);
	if (!TestTrue("Play started", Button->HasActorBegunPlay())) { return false; }
	FXRHandFrame Frame;
	FXRHandStop Last[2];
	auto Finger = [&](double Z, int32 Tip = XRHandIndexTip, double Side = 0)
	{
		FXRHandSample& Hand = Frame.Hands[1];
		Hand = HandAt(Place.TransformPosition(FVector(0, 30, -30)));
		Hand.Points[Tip] = Place.TransformPosition(FVector(Side, 0, Z));
		FXRHandStop Stops[2];
		Targets->Update(Frame, Dt, Stops);
		Last[1] = Stops[1];
	};
	for (double Z = -6; Z < 3; Z += 0.25) { Finger(Z); }
	TestTrue("Pressed once", Button->IsPressed() && Button->GetPressCount() == 1);
	TestEqual("Full travel only", Button->GetValue(), 0.8f, 0.001f);
	TestTrue("Visible finger held at the button", Last[1].bContact
		&& Place.InverseTransformVectorNoScale(Last[1].Offset).Equals(FVector(0, 0, -(2.75 + 0.8 + 0.5 - 0.8)), 0.02));
	for (double Z = 3; Z > -6; Z -= 0.25) { Finger(Z); }
	for (int32 I = 0; I < 20; ++I) { Finger(-6); }
	TestTrue("Released and returned", !Button->IsPressed() && FMath::IsNearlyZero(Button->GetValue()) && Button->GetPressCount() == 1);
	// Go around the button, not through it
	for (double Side = 0; Side < 10; Side += 0.5) { Finger(-6, XRHandIndexTip, Side); }
	for (double Z = -6; Z < 6; Z += 0.5) { Finger(Z, XRHandIndexTip, 10); }
	for (double Side = 10; Side > 0; Side -= 0.5) { Finger(6, XRHandIndexTip, Side); }
	for (double Z = 6; Z > -6; Z -= 0.25) { Finger(Z); }
	TestEqual("Back side does not press", Button->GetPressCount(), 1);
	Finger(-6, 15);
	for (double Z = -6; Z < 3; Z += 0.25) { Finger(Z, 15); }
	TestEqual("Other fingers do not press", Button->GetPressCount(), 1);
	Button->Destroy();

	// ── Scaled panel ──
	auto* Part = World->SpawnActorDeferred<AXRPushPart>(AXRPushPart::StaticClass(), Place);
	Part->MinValue = -60;
	Part->FinishSpawning(FTransform(Place.GetRotation(), Place.GetLocation(), FVector(2)));
	for (double Y = 12; Y > -6; Y -= 0.5)
	{
		Frame.Hands[0] = HandAt(FVector(40, Y, 0));
		for (FVector& Point : Frame.Hands[0].Points) { Point = Place.TransformPosition(Point); }
		FXRHandStop Stops[2];
		Targets->Update(Frame, Dt, Stops);
	}
	// Palm at (40,-6): front face 2 + 0.8 cm above the hinge line
	const FVector Local = Part->Mover->GetComponentTransform().InverseTransformPosition(Frame.Hands[0].Points[12]);
	TestTrue("Panel turned", Part->GetValue() < -5);
	TestTrue("Mover pose clears the hand", Local.Y * 2 >= 2.8 - 0.05);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#undef VR_TEST
}

#endif
