#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "XRHandScene.h"
#include "XRLeverPart.h"
#include "XRWheelPart.h"

namespace XRDriveTests
{
using namespace XRHandScene;

const TArray<FXRLeverPosition> TurnSignal = {{-20, false}, {-8, true}, {0, false}, {8, true}, {20, false}};
// Seen from the driver: X = up, Y = right, Z = toward the driver. Both reach away from the driver
const FRotator Reach(-90, 0, 0); // Back of the hand up
const FRotator Pinching = FRotationMatrix::MakeFromXZ(FVector(0, 0, -1), FVector(0, 1, 0)).Rotator(); // Index on the +Y side, thumb on the -Y side

FVector Around(double Radius, double Deg, double Z = 0) { return FRotator(0, Deg, 0).RotateVector(FVector(Radius, 0, Z)); }

// Any int32 event into a number that a test can read
void Listen(AXRPart& Part, FMulticastScriptDelegate& Event)
{
	FScriptDelegate Listener;
	Listener.BindUFunction(Part.Mesh, TEXT("SetCustomDepthStencilValue"));
	Event.Add(Listener);
}

#define VR_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "VRProjectKit.Drive." Name, Flags) bool Class::RunTest(const FString&)

VR_TEST(FXRLeverClickRules, "LeverClickPositions")
{
	FXRLeverClicks Clicks;
	Clicks.Setup(TurnSignal, -20, 20, 0);
	TestEqual("Starts in the middle", Clicks.Index, 2);
	auto Go = [&](double From, double To)
	{
		TArray<int32> Seen;
		const int32 Count = FMath::CeilToInt32(FMath::Abs(To - From) / 0.25);
		for (int32 I = 0; I <= Count; ++I) { if (Clicks.Follow(FMath::Lerp(From, To, double(I) / Count))) { Seen.Add(Clicks.Index); } }
		return Seen;
	};
	TestTrue("Lane change", Go(0, 7) == TArray<int32>{3});
	TestEqual("Its rest is the middle", Clicks.RestValue(), 0.0);
	TestTrue("Trembling is no change", Go(7, 4).IsEmpty() && Go(4, 7).IsEmpty());
	TestTrue("Let go: back to the middle", Clicks.LetGo(7) && Clicks.Index == 2);
	TestTrue("Touched while going back: no second lane change", Go(7, 5).IsEmpty() && Go(5, 0).IsEmpty());
	TestTrue("Counts again from the middle", Go(0, 7) == TArray<int32>{3});
	TestTrue("On to the full signal", Go(7, 18) == TArray<int32>{4});
	TestFalse("Stays there", Clicks.LetGo(18));
	TestTrue("Straight to off, no lane change on the way", Go(20, 0) == TArray<int32>{2});
	TestTrue("Nor to the other side", Go(0, 3) .IsEmpty() && Go(3, -7) == TArray<int32>{1});
	Clicks.Follow(20);
	Clicks.Follow(7);
	TestTrue("Fast hand through the middle: other lane change", Clicks.Index == 2 && Clicks.Follow(-7) && Clicks.Index == 1);
	Clicks.Setup({{-15, false}, {0, false}, {15, false}, {30, false}}, -15, 30, -15);
	TestTrue("Gear: every position on the way", Go(-15, 30) == TArray<int32>({1, 2, 3}) && Go(30, -15) == TArray<int32>({2, 1, 0}));
	Clicks.Follow(30);
	TestEqual("Fast hand skips to the right one", Clicks.Index, 3);
	return true;
}

VR_TEST(FXRLeverPinch, "LeverPinchMovesAndClicks")
{
	FHandScene Scene;
	auto* Lever = Scene.Spawn<AXRLeverPart>(FTransform::Identity, [](AXRLeverPart&) {});
	Listen(*Lever, Lever->OnPositionChanged);
	TestTrue("Starts in the middle", Lever->GetPosition() == 1 && Lever->GetValue() == 0);
	// Index above, thumb below: closing must not push it
	auto At = [](double Deg) { return Around(12, Deg) + FRotator(0, Deg, 0).RotateVector(FVector(0, 1.5, 0)); };
	Scene.Move(At(0) + FVector(0, 0, 15), At(0), OpenGap, Pinching);
	TestTrue("Shown as grabbable", Scene.Frame.Hover[0].Get() == Lever);
	double Most = 0;
	for (int32 I = 0; I <= 20; ++I) { Scene.Hand(At(0), FMath::Lerp(OpenGap, ShutGap, I / 20.0), Pinching); Most = FMath::Max(Most, FMath::Abs(Lever->GetValue())); }
	TestTrue("Held", Lever->IsHeld());
	TestTrue("Closing fingers did not push it", Most < 0.5);
	for (double Deg = 0; Deg <= 10; Deg += 0.5) { Scene.Hand(At(Deg), ShutGap, Pinching); }
	TestEqual("Goes with the hand", Lever->GetValue(), 10.f, 0.5f);
	TestEqual("Not far enough", Lever->GetPosition(), 1);
	Scene.Pinch(At(10), false, Pinching);
	Scene.Step(20);
	TestEqual("Clicks back", Lever->GetValue(), 0.f);
	TestFalse("Released", Lever->IsHeld());
	// ── All the way, past the end, and back ──
	Scene.Move(At(10), At(0) + FVector(0, 0, 15), OpenGap, Pinching);
	Scene.Move(At(0) + FVector(0, 0, 15), At(0), OpenGap, Pinching);
	Scene.Pinch(At(0), true, Pinching);
	for (double Deg = 0; Deg <= 35; Deg += 0.5) { Scene.Hand(At(Deg), ShutGap, Pinching); }
	TestTrue("End", Lever->GetValue() == 20 && Lever->GetPosition() == 2 && Lever->Mesh->CustomDepthStencilValue == 2);
	TestTrue("Visible hand waits at the lever", Scene.Stops[0].bContact && Scene.Offset().Size() > 2);
	Scene.Hand(At(25), ShutGap, Pinching);
	TestEqual("Lever waits for the hand", Lever->GetValue(), 20.f);
	for (double Deg = 25; Deg >= 15; Deg -= 0.5) { Scene.Hand(At(Deg), ShutGap, Pinching); }
	TestEqual("Together again", Lever->GetValue(), 15.f, 0.6f);
	Scene.Pinch(At(15), false, Pinching);
	Scene.Step(20);
	TestTrue("Clicks to the end", Lever->GetValue() == 20 && Lever->GetPosition() == 2);
	// ── Hand leaving does not take it along ──
	Scene.Move(At(15), At(-40), OpenGap, Pinching);
	Scene.Move(At(-40), At(-40) + FVector(0, 0, 30), OpenGap, Pinching);
	TestEqual("Stays", Lever->GetPosition(), 2);
	Scene.Move(At(-40) + FVector(0, 0, 30), At(20) + FVector(0, 0, 15), OpenGap, Pinching);
	Scene.Move(At(20) + FVector(0, 0, 15), At(20), OpenGap, Pinching);
	Scene.Pinch(At(20), true, Pinching);
	TestTrue("Held at the end", Lever->IsHeld());
	Lever->bLocked = true;
	Scene.Step();
	TestFalse("Locking lets go", Lever->IsHeld() || Scene.Frame.Holder[0].IsValid());
	return true;
}

VR_TEST(FXRLeverPush, "LeverPushedByAnOpenHand")
{
	FHandScene Scene;
	auto* Lever = Scene.Spawn<AXRLeverPart>(FTransform::Identity, [](AXRLeverPart& Part) { Part.Positions = TurnSignal; });
	int32 Lanes = 0, Before = Lever->GetPosition();
	auto Sweep = [&](double From, double To)
	{
		const int32 Count = FMath::CeilToInt32(FMath::Abs(To - From) / 0.1);
		for (int32 I = 0; I <= Count; ++I)
		{
			Scene.Hand(FVector(12, FMath::Lerp(From, To, double(I) / Count), 0), OpenGap, Reach);
			if (Lever->GetPosition() != Before) { Before = Lever->GetPosition(); Lanes += Before == 3 ? 1 : 0; }
		}
	};
	auto LaneChange = [&](double& Y) { while (Lever->GetPosition() == 2 && Y < 10) { Sweep(Y, Y + 0.1); Y += 0.1; } };
	double Y = -20;
	LaneChange(Y);
	TestTrue("Lane change", Lever->GetPosition() == 3 && Lanes == 1);
	Scene.Step(40);
	TestTrue("Finger keeps it there", Lever->GetPosition() == 3 && Lever->GetValue() > 3);
	Sweep(Y, -20);
	Scene.Step(20);
	TestTrue("Springs back alone, reported once", Lever->GetPosition() == 2 && Lever->GetValue() == 0 && Lanes == 1);
	// ── Full signal: clicks ahead of the hand, stays when the hand goes ──
	Y = -20;
	while (Lever->GetPosition() != 4 && Y < 10) { Sweep(Y, Y + 0.1); Y += 0.1; }
	Scene.Step(20);
	TestTrue("Full signal", Lever->GetPosition() == 4 && Lever->GetValue() == 20);
	Sweep(Y, -20);
	Scene.Step(20);
	TestTrue("Stays", Lever->GetPosition() == 4 && Lever->GetValue() == 20);
	// ── From above back to off ──
	Lanes = 0;
	Scene.Hand(FVector(40, -20, 0), OpenGap, Reach);
	Scene.Move(FVector(40, -20, 0), FVector(40, 30, 0), OpenGap, Reach);
	Scene.Move(FVector(40, 30, 0), FVector(12, 30, 0), OpenGap, Reach);
	Y = 30;
	while (Lever->GetPosition() == 4 && Y > -10) { Sweep(Y, Y - 0.1); Y -= 0.1; }
	Sweep(Y, Y - 0.5);
	Scene.Step(20);
	TestTrue("Off", Lever->GetPosition() == 2 && FMath::Abs(Lever->GetValue()) < 1);
	TestEqual("No lane change on the way", Lanes, 0);
	return true;
}

VR_TEST(FXRWheelTurns, "WheelTurnsAndEnds")
{
	FXRWheelMotion Wheel;
	int32 Hits = 0;
	Wheel.Move(0, Around(18, 0), true);
	auto Turn = [&](double From, double To)
	{
		const int32 Count = FMath::CeilToInt32(FMath::Abs(To - From) / 3);
		for (int32 I = 1; I <= Count; ++I) { Wheel.Move(0, Around(18, FMath::Lerp(From, To, double(I) / Count)), false); Hits += FMath::Abs(Wheel.Advance()); }
	};
	Turn(0, 400);
	TestEqual("More than one turn", Wheel.Angle, 400.0, 0.001);
	Turn(400, 470);
	TestTrue("End, told once", Wheel.Angle == 450 && Hits == 1);
	Turn(470, 455);
	TestEqual("Waits for the hand", Wheel.Angle, 450.0);
	Turn(455, 430);
	TestEqual("Together again", Wheel.Angle, 430.0, 0.001);
	Turn(430, 460);
	TestEqual("Second hit", Hits, 2);
	Wheel.HandsChanged();
	Wheel.Move(0, Around(18, 90), true);
	Turn(90, 60);
	TestEqual("After letting go it answers at once", Wheel.Angle, 420.0, 0.001);
	Wheel.Move(0, Around(18, 200), false);
	Wheel.Advance();
	TestEqual("Tracking jump does not turn it", Wheel.Angle, 420.0, 0.001);
	Wheel.Move(0, Around(2, 230), false);
	Wheel.Advance();
	Wheel.Move(0, Around(18, 260), false);
	Wheel.Advance();
	TestEqual("Nor does a hand over the hub", Wheel.Angle, 420.0, 0.001);

	// ── Two hands at the end, one goes on and lets go: the other must not wait for travel it never made ──
	FXRWheelMotion Pair;
	Pair.Angle = 440;
	auto Both = [&](double Left, double Right) { Pair.Move(0, Around(18, Left), false); Pair.Move(1, Around(18, Right), false); Pair.Advance(); };
	Pair.Move(0, Around(18, -90), true);
	Pair.Move(1, Around(18, 90), true);
	Both(-80, 100);
	for (double Deg = 0; Deg <= 40; Deg += 5) { Both(-80, 100 + Deg); }
	TestEqual("At the end", Pair.Angle, 450.0);
	Pair.HandsChanged();
	Pair.Move(0, Around(18, -90), false);
	Pair.Advance();
	TestEqual("Remaining hand turns back at once", Pair.Angle, 440.0, 0.001);
	// Same, but the hand past the end only pauses
	Pair.Move(1, Around(18, 90), true);
	Both(-80, 100);
	Both(-80, 140);
	TestEqual("At the end again", Pair.Angle, 450.0);
	Pair.Move(0, Around(18, -90), false);
	Pair.Advance();
	TestEqual("Pausing hand holds nothing back", Pair.Angle, 440.0, 0.001);
	return true;
}

VR_TEST(FXRWheelActor, "WheelWithOneAndTwoHands")
{
	FHandScene Scene;
	constexpr float Near = 0.2f; // deg. The modelled hand shifts a few mm while its fingers close
	auto* Wheel = Scene.Spawn<AXRWheelPart>(FTransform::Identity, [](AXRWheelPart&) {});
	auto Rim = [](double Deg) { return Around(17, Deg); };
	// ── Only the rim can be taken, only by the whole hand ──
	Scene.Close(FVector::ZeroVector, true, Reach);
	TestFalse("Not in the middle", Wheel->IsHeld());
	Scene.Close(FVector::ZeroVector, false, Reach);
	Scene.Hand(Rim(-90), OpenGap, Reach);
	Scene.Pinch(Rim(-90), true, Reach);
	TestFalse("Not by pinching", Wheel->IsHeld());
	Scene.Pinch(Rim(-90), false, Reach);
	// ── One hand ──
	Scene.Close(Rim(-90), true, Reach, 0);
	TestTrue("Left hand holds", Wheel->IsHeldBy(0) && !Wheel->IsHeldBy(1) && Wheel->GetAngle() == 0);
	auto Both = [&](double Left, double Right)
	{
		Scene.Fist(Rim(Left), FistBend, Reach, 0, false);
		Scene.Fist(Rim(Right), FistBend, Reach, 1);
	};
	for (double Deg = 0; Deg <= 30; Deg += 1) { Scene.Fist(Rim(-90 + Deg), FistBend, Reach, 0); }
	TestEqual("Up on the left = to the right", Wheel->GetAngle(), 30.f, Near);
	// ── Second hand joins ──
	Scene.Close(Rim(90), true, Reach, 1);
	TestTrue("Both hold", Wheel->IsHeldBy(0) && Wheel->IsHeldBy(1));
	TestEqual("Joining does not turn it", Wheel->GetAngle(), 30.f, Near);
	for (double Deg = 0; Deg <= 40; Deg += 1) { Both(-60 + Deg, 90 + Deg); }
	TestEqual("Both together", Wheel->GetAngle(), 70.f, Near);
	TestTrue("Visible hands stay on the rim", Scene.Offset(0).Size() < 1 && Scene.Offset(1).Size() < 1);
	for (double Deg = 0; Deg <= 20; Deg += 1) { Both(-20 + Deg, 130); }
	TestEqual("One waits: half", Wheel->GetAngle(), 80.f, Near);
	// ── Left opens and moves back while right goes on ──
	Scene.Close(Rim(0), false, Reach, 0);
	TestTrue("Left let go, right holds", !Wheel->IsHeldBy(0) && Wheel->IsHeldBy(1));
	TestEqual("Letting go does not turn it", Wheel->GetAngle(), 80.f, Near);
	for (double Deg = 0; Deg <= 30; Deg += 1)
	{
		Scene.Fist(Rim(-3 * Deg), 10, Reach, 0, false);
		Scene.Fist(Rim(130 + Deg), FistBend, Reach, 1);
	}
	TestEqual("Right hand turns alone, free hand does not matter", Wheel->GetAngle(), 110.f, Near);
	Scene.Close(Rim(-90), true, Reach, 0);
	TestTrue("Left takes a new hold", Wheel->IsHeldBy(0));
	// ── Lost tracking of one hand ──
	Scene.Frame.Hands[0].bTracked = false;
	for (double Deg = 0; Deg <= 10; Deg += 1) { Scene.Fist(Rim(160 + Deg), FistBend, Reach, 1); }
	TestEqual("Other hand goes on", Wheel->GetAngle(), 120.f, Near);
	Both(-40, 170);
	TestEqual("Hand coming back does not turn it", Wheel->GetAngle(), 120.f, Near);
	Scene.Close(Rim(-40), false, Reach, 0);
	Scene.Close(Rim(170), false, Reach, 1);
	TestTrue("Stays where it is left", !Wheel->IsHeld() && FMath::IsNearlyEqual(Wheel->GetAngle(), 120.f, Near));
	return true;
}

VR_TEST(FXRWheelOpenMiddle, "WheelStopsHandsAtTheRimOnly")
{
	FHandScene Scene;
	auto* Wheel = Scene.Spawn<AXRWheelPart>(FTransform::Identity, [](AXRWheelPart&) {});
	// Flat hand pushed away from the driver
	Scene.Move(FVector(17, 0, 20), FVector(17, 0, -4), OpenGap, Reach);
	TestTrue("Rim stops the hand", Scene.Stops[0].bContact && Scene.Offset().Z > 3 && Wheel->GetAngle() == 0);
	Scene.Move(FVector(17, 0, -4), FVector(17, 0, 20), OpenGap, Reach);
	// Corner of the box, outside the round rim: where the levers are
	Scene.Move(FVector(20, 20, 20), FVector(20, 20, -6), OpenGap, Reach);
	TestFalse("Nothing next to the rim", Scene.Stops[0].bContact);
	return true;
}

VR_TEST(FXRWheelLever, "HandOnTheWheelLeavesTheLeverAlone")
{
	FHandScene Scene;
	auto* Wheel = Scene.Spawn<AXRWheelPart>(FTransform::Identity, [](AXRWheelPart&) {});
	// Behind the rim on the left, crossing the way of the fingers
	auto* Lever = Scene.Spawn<AXRLeverPart>(FTransform(FRotator(0, -90, 0), FVector(0, 0, -3)), [](AXRLeverPart&) {});
	Scene.Fist(Around(17, -60), 10, Reach);
	Scene.Close(Around(17, -60), true, Reach);
	TestTrue("Whole hand takes the wheel", Wheel->IsHeld() && !Lever->IsHeld());
	for (double Deg = -60; Deg >= -120; Deg -= 1) { Scene.Fist(Around(17, Deg), FistBend, Reach); }
	TestTrue("Fingers cross the lever, only the wheel turns", FMath::IsNearlyEqual(Wheel->GetAngle(), -60.f, 0.2f) && Lever->GetValue() == 0);
	return true;
}

#undef VR_TEST
}
#endif
