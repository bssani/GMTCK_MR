#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "XRHandScene.h"
#include "XRKnobPart.h"
#include "XRLatchPart.h"
#include "XRMirrorPart.h"

namespace XRGrabTests
{
using namespace XRHandScene;

#define VR_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "VRProjectKit.Grab." Name, Flags) bool Class::RunTest(const FString&)

VR_TEST(FXRGrabDetect, "PinchAndPalmDetection")
{
	const FXRHandGrabSettings Settings;
	FXRHandGrab Grab;
	auto Feed = [&](const FXRHandSample& Hand) { Grab.Update(Hand, Settings, Dt); };
	const FTransform Origin;
	Feed(MakeHand(Origin, OpenGap));
	TestFalse("Open", Grab.bClosed[0] || Grab.bClosed[1]);
	Feed(MakeHand(Origin, 1.5));
	TestTrue("Pinch", Grab.JustClosed(EXRGrab::Pinch) && Grab.bFirm[0] && !Grab.bClosed[1]);
	Feed(MakeHand(Origin, 3));
	TestTrue("Opening: still closed, no longer firm", Grab.bClosed[0] && !Grab.bFirm[0]);
	Feed(MakeHand(Origin, 4));
	TestFalse("Pinch open", Grab.bClosed[0]);
	Feed(MakeHand(Origin, OpenGap, 60, EXRGrab::Palm, 5));
	TestFalse("Pointing finger is no palm grab", Grab.bClosed[1]);
	Feed(MakeHand(Origin, OpenGap, 50, EXRGrab::Palm));
	TestTrue("Hand around a handle", Grab.JustClosed(EXRGrab::Palm));
	Feed(MakeHand(Origin, OpenGap, 15, EXRGrab::Palm));
	TestFalse("Palm open", Grab.bClosed[1]);
	// Loss
	FXRHandSample Lost;
	Feed(MakeHand(Origin, OpenGap)); Feed(Lost); Feed(MakeHand(Origin, 1));
	TestTrue("Short loss does not cost a grab", Grab.JustClosed(EXRGrab::Pinch));
	Feed(MakeHand(Origin, OpenGap));
	for (int32 I = 0; I < 30; ++I) { Feed(Lost); }
	Feed(MakeHand(Origin, 1));
	TestTrue("Closed out of sight: no new grab", Grab.bClosed[0] && !Grab.JustClosed(EXRGrab::Pinch));
	return true;
}

VR_TEST(FXRTiltTurns, "MirrorFollowsHandEverywhere")
{
	// Middle and both ends must answer alike: no wild turn close to the joint
	for (const double Y : {-12.0, 0.0, 12.0})
	{
		FXRTiltMotion Up;
		Up.SetReference(FVector(3, Y, 0));
		Up.Move(FVector(3, Y, 0));
		TestTrue("No jump when grabbed", FMath::IsNearlyZero(Up.Yaw, 1.e-6) && FMath::IsNearlyZero(Up.Pitch, 1.e-6));
		Up.Move(FVector(3, Y, 2));
		TestTrue("Hand up tilts the front up", Up.Pitch > 5 && Up.Pitch < 15);
		TestTrue("Little sideways turn", FMath::Abs(Up.Yaw) < 3);
	}
	FXRTiltMotion Side;
	Side.SetReference(FVector(3, 0, 0));
	Side.Move(FVector(3, 2, 0));
	TestTrue("Hand to +Y turns the front to +Y", Side.Yaw > 5 && Side.Yaw < 15 && FMath::Abs(Side.Pitch) < 0.5);
	for (double Y = 2; Y <= 30; Y += 0.5) { Side.Move(FVector(3, Y, 0)); }
	TestEqual("Yaw limit", Side.Yaw, Side.MaxYaw);
	for (double Z = 0; Z <= 2; Z += 0.25) { Side.Move(FVector(3, 30, Z)); }
	TestTrue("Pitch still answers at the yaw limit", Side.Pitch > 5);
	Side.Move(FVector(3, 29, 2));
	TestTrue("Turning back answers at once", Side.Yaw < Side.MaxYaw - 2);
	Side.SetReference(FVector(3, 20, 5));
	const double Yaw = Side.Yaw, Pitch = Side.Pitch;
	Side.Move(FVector(3, 20, 5));
	TestTrue("New reference keeps the pose", FMath::IsNearlyEqual(Side.Yaw, Yaw, 1.e-6) && FMath::IsNearlyEqual(Side.Pitch, Pitch, 1.e-6));
	return true;
}

VR_TEST(FXRKnobClicks, "KnobClicksAndEnds")
{
	FXRKnobMotion Knob;
	Knob.Max = 270;
	Knob.Steps = 10; // 30 deg apart
	Knob.SetAngle(0);
	Knob.Turn(16);
	TestEqual("Halfway is not enough", Knob.Step, 0);
	Knob.Turn(3);
	TestEqual("Click", Knob.Step, 1);
	Knob.Turn(-5);
	TestEqual("Trembling does not click back", Knob.Step, 1);
	Knob.Turn(1000);
	TestEqual("End", Knob.GetAngle(), 270.0);
	Knob.Turn(-20);
	TestEqual("Turning back answers at once", Knob.Step, 8);
	const FQuat Tilted = FRotator(20, 50, 10).Quaternion();
	TestEqual("Wrist turn about the axis", FXRKnobMotion::TwistDeg(Tilted, FQuat(FVector::UpVector, FMath::DegreesToRadians(35)) * Tilted), 35.0, 0.001);
	TestEqual("Other wrist turns do not count", FXRKnobMotion::TwistDeg(Tilted, FQuat(FVector::XAxisVector, 0.5) * Tilted), 0.0, 0.001);
	return true;
}

VR_TEST(FXRMirrorActor, "MirrorGrabOnlyAndStaysWhenReleased")
{
	FHandScene Scene;
	auto* Mirror = Scene.Spawn<AXRMirrorPart>(FTransform::Identity, [](AXRMirrorPart&) {});
	const FVector Edge(3, 0, -3.5);
	// ── Pushing does nothing, visible hand stops ──
	Scene.Move(FVector(18, 0, 0), FVector(0, 0, 0), OpenGap, FRotator(0, 180, 0));
	TestTrue("Push does not turn it", Mirror->GetYaw() == 0 && Mirror->GetPitch() == 0);
	TestTrue("Visible hand stops in front", Scene.Stops[0].bContact && Scene.Offset().X > 3);
	Scene.Move(FVector(0, 0, 0), FVector(25, 0, 0), OpenGap, FRotator(0, 180, 0));
	// ── Grab the lower edge ──
	Scene.Move(FVector(15, 0, -15), Edge, OpenGap, FRotator(40, 180, 0));
	TestTrue("Shown as grabbable", Scene.Frame.Hover[0].Get() == Mirror);
	Scene.Pinch(Edge, true, FRotator(40, 180, 0));
	TestTrue("Held", Mirror->IsHeld() && Scene.Frame.Holder[0].Get() == Mirror);
	Scene.Move(Edge, Edge + FVector(0, 3, 1), ShutGap, FRotator(40, 180, 0));
	const float Yaw = Mirror->GetYaw(), Pitch = Mirror->GetPitch();
	TestTrue("Turned", Yaw > 5 && Pitch > 1);
	const FVector Shown = Scene.Frame.Hands[0].Points[XRHandIndexTip] + Scene.Stops[0].Offset;
	const UBoxComponent* Box = Mirror->GrabBox;
	const FVector OnMirror = FTransform(Box->GetComponentQuat(), Box->GetComponentLocation()).InverseTransformPosition(Shown);
	TestTrue("Visible fingers stay on the mirror", OnMirror.GetAbs().Y < 2.5 && OnMirror.Z < -2);
	// ── Let go, fingers and hand cross the mirror on the way out ──
	Scene.Pinch(Edge + FVector(0, 3, 1), false, FRotator(40, 180, 0));
	TestFalse("Released", Mirror->IsHeld());
	Scene.Move(Edge + FVector(0, 3, 1), FVector(-4, 2, 1), OpenGap, FRotator(40, 180, 0));
	Scene.Move(FVector(-4, 2, 1), FVector(25, 0, 0), OpenGap, FRotator(40, 180, 0));
	TestEqual("Yaw kept", Mirror->GetYaw(), Yaw, 0.01f);
	TestEqual("Pitch kept", Mirror->GetPitch(), Pitch, 0.01f);
	TestFalse("Hand free", Scene.Stops[0].bContact || Scene.Frame.Holder[0].IsValid());
	return true;
}

VR_TEST(FXRHoldLoss, "HeldPartWaitsWhileTrackingIsLost")
{
	FHandScene Scene;
	auto* Mirror = Scene.Spawn<AXRMirrorPart>(FTransform::Identity, [](AXRMirrorPart&) {});
	const FVector Edge(3, 0, -3.5);
	Scene.Hand(Edge, OpenGap);
	Scene.Pinch(Edge, true);
	Scene.Move(Edge, Edge + FVector(0, 1, 0), ShutGap);
	const float Yaw = Mirror->GetYaw();
	Scene.Frame.Hands[0].bTracked = false;
	Scene.Step(10);
	TestTrue("Still held", Mirror->IsHeld());
	Scene.Hand(Edge + FVector(0, 5, 0), ShutGap);
	TestEqual("Unseen travel is not applied", Mirror->GetYaw(), Yaw, 0.001f);
	Scene.Move(Edge + FVector(0, 5, 0), Edge + FVector(0, 6, 0), ShutGap);
	TestTrue("Goes on from there", Mirror->GetYaw() > Yaw + 2 && Mirror->GetYaw() < Yaw + 10);
	Scene.Frame.Hands[0].bTracked = false;
	Scene.Step(60);
	TestFalse("Long loss lets go", Mirror->IsHeld() || Scene.Frame.Holder[0].IsValid());
	Scene.Hand(Edge, ShutGap);
	Scene.Step(3);
	TestFalse("Closed hand coming back does not grab", Mirror->IsHeld());
	// ── Too far ──
	Scene.Pinch(Edge, false);
	Scene.Pinch(Edge, true);
	TestTrue("Grab again", Mirror->IsHeld());
	Scene.Move(Edge, Edge + FVector(30, 0, 0), ShutGap);
	TestFalse("Lets go when far", Mirror->IsHeld());
	Scene.Move(Edge + FVector(30, 0, 0), Edge, ShutGap);
	TestFalse("Closed hand entering does not grab", Mirror->IsHeld());
	return true;
}

VR_TEST(FXRHoldBusy, "HoldingHandPushesNothing")
{
	FHandScene Scene;
	auto* Mirror = Scene.Spawn<AXRMirrorPart>(FTransform::Identity, [](AXRMirrorPart&) {});
	// Panel crossing the space next to the mirror
	auto* Panel = Scene.Spawn<AXRPushPart>(FTransform(FVector(-10, 6, -3.5)), [](AXRPushPart& Part) { Part.MinValue = -80; Part.MaxValue = 80; });
	const FVector Edge(3, 0, -3.5);
	Scene.Hand(Edge, OpenGap, FRotator(0, -90, 0));
	Scene.Pinch(Edge, true, FRotator(0, -90, 0));
	TestTrue("Held", Mirror->IsHeld());
	Scene.Move(Edge, Edge + FVector(0, 6, 0), ShutGap, FRotator(0, -90, 0));
	TestEqual("Holding hand passes", Panel->GetValue(), 0.f);
	Scene.Pinch(Edge + FVector(0, 6, 0), false, FRotator(0, -90, 0));
	TestFalse("Released", Mirror->IsHeld());
	Scene.Move(Edge + FVector(0, 6, 0), Edge + FVector(0, 30, 0), OpenGap, FRotator(0, -90, 0));
	TestEqual("Withdrawing hand does not drag the panel", Panel->GetValue(), 0.f);
	Scene.Move(Edge + FVector(0, 30, 0), Edge + FVector(0, 4, 0), OpenGap, FRotator(0, -90, 0));
	TestTrue("Next push works", FMath::Abs(Panel->GetValue()) > 2);
	return true;
}

VR_TEST(FXRGrabOrder, "GrabComesBeforePushAndMatchesTheHand")
{
	FHandScene Scene;
	// Panel registered first and in the way of the closing thumb
	auto* Panel = Scene.Spawn<AXRPushPart>(FTransform(FRotator(90, 0, 0), FVector(-2, 6, -3.5)), [](AXRPushPart& Part) { Part.MinValue = -80; Part.MaxValue = 80; });
	auto* Mirror = Scene.Spawn<AXRMirrorPart>(FTransform::Identity, [](AXRMirrorPart& Part) { Part.Grab.bPalm = false; });
	auto* Palm = Scene.Spawn<AXRMirrorPart>(FTransform(FVector(20, 0, 0)), [](AXRMirrorPart& Part) { Part.Grab.bPinch = false; });
	const FVector Edge(3, 0, -3.5);
	const FRotator Reach(0, -90, 0);
	Scene.Hand(Edge + FVector(0, 4, 0), OpenGap, Reach);
	Scene.Hand(Edge + FVector(0, 4, 0), ShutGap, Reach);
	TestTrue("Grabbed", Mirror->IsHeld());
	// Same frame as the grab: hand jumps through the panel while closing
	Scene.Pinch(Edge, false, Reach);
	Scene.Move(Edge, FVector(3, 40, -3.5), OpenGap, Reach);
	const float Rest = Panel->GetValue();
	Scene.Hand(FVector(3, 9.5, -3.5), OpenGap, Reach);
	Scene.Hand(FVector(3, 4, -3.5), ShutGap, Reach);
	TestTrue("Grabbed again", Mirror->IsHeld());
	TestEqual("Panel not pushed in the grab frame", Panel->GetValue(), Rest);
	Scene.Pinch(FVector(3, 4, -3.5), false, Reach);
	Scene.Move(FVector(3, 4, -3.5), FVector(3, 40, -3.5), OpenGap, Reach);

	// Whole-hand-only part right in the palm, pinch part a little off the fingertips: a pinch takes the second
	Panel->Destroy();
	const FTransform Hand(FVector(3, 0, -5.5));
	const FXRHandSample Open = MakeHand(Hand * Scene.Place, OpenGap);
	Palm->SetActorLocation(FXRHandGrab::Point(Open, EXRGrab::Palm) - Palm->GrabBox->GetComponentLocation() + Palm->GetActorLocation());
	Scene.Hand(Hand.GetLocation(), OpenGap);
	TestTrue("Open hand: palm part is nearer", Scene.Frame.Hover[0].Get() == Palm);
	Scene.Pinch(Hand.GetLocation(), true);
	TestTrue("Pinch takes the pinch part", Mirror->IsHeld() && !Palm->IsHeld());
	return true;
}

VR_TEST(FXRLatchActor, "HandleGrabOpensAndPushShuts")
{
	FHandScene Scene;
	// Hinge below, lid 40 cm along +X, front face +Y
	auto* Lid = Scene.Spawn<AXRLatchPart>(FTransform::Identity, [](AXRLatchPart& Part) { Part.MaxValue = 60; });
	const FRotator Reach(0, -90, 0); // Fingers toward -Y
	const FVector HandlePoint(35, 2, 0);
	TestTrue("Starts shut", Lid->IsShut());
	Scene.Move(FVector(15, 14, 0), FVector(15, -3, 0), OpenGap, Reach);
	TestTrue("Shut lid stops the hand", Lid->GetValue() == 0 && Scene.Stops[0].bContact);
	Scene.Move(FVector(15, -3, 0), FVector(15, 25, 0), OpenGap, Reach);
	Scene.Move(FVector(35, 25, 0), HandlePoint, OpenGap, Reach);
	Scene.Pinch(HandlePoint, true, Reach);
	TestFalse("Grab alone opens", Lid->IsShut());
	Scene.Step(80);
	TestEqual("Swings fully open with the hand still there", Lid->GetValue(), 60.f, 0.01f);
	Scene.Pinch(HandlePoint, false, Reach);
	Scene.Move(HandlePoint, FVector(35, 60, 0), OpenGap, Reach);
	Scene.Move(FVector(35, 60, 0), FVector(-30, 60, 0), OpenGap, Reach);
	TestEqual("Withdrawing hand leaves it open", Lid->GetValue(), 60.f, 0.01f);
	// ── Push the front face back along its arc ──
	auto OnArc = [](double Deg, double Out) { return FRotator(0, Deg, 0).RotateVector(FVector(25, Out, 0)); };
	auto Arc = [&](double From, double To)
	{
		for (double Deg = From; Deg > To; Deg -= 1) { Scene.Hand(OnArc(Deg, 3), OpenGap, FRotator(0, Deg - 90, 0)); }
	};
	Scene.Move(OnArc(60, 40), OnArc(60, 12), OpenGap, FRotator(0, -30, 0));
	Arc(110, 30);
	TestTrue("Pushed partly", Lid->GetValue() > 5 && Lid->GetValue() < 45 && !Lid->IsShut());
	Arc(30, -30);
	TestTrue("Shut", Lid->IsShut() && Lid->GetValue() == 0);
	// ── A hand in the way only makes it wait ──
	Lid->Open();
	Scene.Hand(OnArc(30, 6), OpenGap, FRotator(0, -60, 0));
	Scene.Step(60);
	TestTrue("Waits at the hand", Lid->GetValue() > 5 && Lid->GetValue() < 45);
	Scene.Move(OnArc(30, 6), OnArc(30, 60), OpenGap, FRotator(0, -60, 0));
	Scene.Step(80);
	TestEqual("Goes on when the hand is gone", Lid->GetValue(), 60.f, 0.01f);
	Scene.Move(OnArc(60, 60), OnArc(60, 12), OpenGap, FRotator(0, -30, 0));
	Arc(110, -30);
	TestTrue("Shut again", Lid->IsShut());
	// ── Pushed shut right after it began to open ──
	Scene.Move(OnArc(0, 12), OnArc(0, 1.9), OpenGap, FRotator(0, -90, 0));
	Lid->Open();
	Scene.Step(20);
	TestFalse("Hand resting on the lid only makes it wait", Lid->IsShut());
	Scene.Move(OnArc(0, 1.9), OnArc(0, 2.9), OpenGap, FRotator(0, -90, 0));
	TestTrue("Barely open", Lid->GetValue() > 1 && Lid->GetValue() < 4);
	Scene.Move(OnArc(0, 2.9), OnArc(0, 0), OpenGap, FRotator(0, -90, 0));
	TestTrue("Stays shut", Lid->IsShut() && Lid->GetValue() == 0);
	Lid->bLocked = true;
	Lid->Open();
	TestTrue("Locked stays shut", Lid->IsShut());
	return true;
}

VR_TEST(FXRKnobActor, "KnobWristAndSideways")
{
	FHandScene Scene;
	auto Setup = [](EXRKnobInput Input) { return [Input](AXRKnobPart& Part) { Part.Input = Input; Part.WristGain = 2; Part.DegreesPerCm = 20; Part.StartAngle = 90; }; };
	auto* Wrist = Scene.Spawn<AXRKnobPart>(FTransform::Identity, Setup(EXRKnobInput::Wrist));
	auto* Side = Scene.Spawn<AXRKnobPart>(FTransform(FVector(0, 7, 0)), Setup(EXRKnobInput::Sideways));
	const FQuat Down = FRotator(-90, 0, 0).Quaternion(); // Fingers toward the panel
	auto Turned = [&](double Deg) { return (FQuat(FVector::UpVector, FMath::DegreesToRadians(Deg)) * Down).Rotator(); };

	// ── Wrist. Reach overlaps the neighbour: the nearer one wins ──
	const FVector A(0, 3, 1);
	Scene.Hand(A, OpenGap, Turned(0));
	TestTrue("Nearest knob", Scene.Frame.Hover[0].Get() == Wrist);
	Scene.Pinch(A, true, Turned(0));
	TestTrue("Only one held", Wrist->IsHeld() && !Side->IsHeld());
	TestTrue("No turn from grabbing", FMath::IsNearlyEqual(Wrist->GetAngle(), 90.f, 0.01f));
	Scene.Step(10);
	// Shut happens at 2 cm, so the model is up to half a cm off the asked point
	TestEqual("Visible hand is drawn to the knob", Scene.Offset(), FVector(0, -3, 0), 0.6f);
	for (int32 I = 0; I <= 30; ++I) { Scene.Hand(A, ShutGap, Turned(I)); }
	TestEqual("Wrist turn times gain", Wrist->GetAngle(), 150.f, 0.1f);
	Scene.Pinch(A, false, Turned(30));
	TestEqual("Letting go does not turn it", Wrist->GetAngle(), 150.f, 0.1f);

	// ── Sideways ──
	const FVector B(0, 7, 1);
	Scene.Hand(B, OpenGap, Turned(0));
	Scene.Pinch(B, true, Turned(0));
	Scene.Move(B, B + FVector(0, 4, 0), ShutGap, Turned(0));
	TestEqual("4 cm to the right", Side->GetAngle(), 170.f, 0.1f);
	Scene.Move(B + FVector(0, 4, 0), B + FVector(0, 30, 0), ShutGap, Turned(0));
	TestTrue("Long travel is input, not a break", Side->IsHeld() && Side->GetAngle() == 270);
	Scene.Hand(B + FVector(0, 29, 0), ShutGap, Turned(0));
	TestTrue("Turning back answers at once", Side->GetAngle() < 255);
	// ── Clicks on the part itself. Any int32 function works as a listener ──
	auto* Clicks = Scene.Spawn<AXRKnobPart>(FTransform(FVector(0, 60, 0)), [](AXRKnobPart& Part) { Part.Steps = 10; });
	FScriptDelegate Listener;
	Listener.BindUFunction(Clicks->Mesh, TEXT("SetCustomDepthStencilValue"));
	Clicks->OnStepChanged.Add(Listener);
	const FVector C(0, 60, 1);
	Scene.Hand(C, OpenGap, Turned(0), 1);
	Scene.Pinch(C, true, Turned(0), 1);
	for (int32 I = 0; I <= 45; ++I) { Scene.Hand(C, ShutGap, Turned(I), 1); }
	TestTrue("Two clicks at 67 deg", Clicks->GetStep() == 2 && Clicks->GetAngle() == 60);
	TestEqual("Step event", Clicks->Mesh->CustomDepthStencilValue, 2);
	Side->bLocked = true;
	Scene.Step();
	TestFalse("Locking lets go", Side->IsHeld());
	return true;
}

VR_TEST(FXRHoldStop, "HeldHandIgnoresSurfaces")
{
	FXRHandStop Stop;
	Stop.Add(FVector(0, 3, 0));
	Stop.Hold(FVector(1, 0, 0));
	Stop.Add(FVector(0, 0, 5));
	TestEqual("Hold decides", Stop.Offset, FVector(1, 0, 0));
	return true;
}

#undef VR_TEST
}
#endif
