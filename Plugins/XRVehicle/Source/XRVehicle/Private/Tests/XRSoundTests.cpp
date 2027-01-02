#if WITH_DEV_AUTOMATION_TESTS

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Sound/SoundAttenuation.h"
#include "XRHandScene.h"
#include "XRHeard.h"
#include "XRKnobPart.h"
#include "XRLatchPart.h"
#include "XRMotorPart.h"
#include "XRPushButton.h"
#include "XRVehiclePower.h"

namespace XRSoundTests
{
using namespace XRHandScene;

#define VR_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "VRProjectKit.Sound." Name, Flags) bool Class::RunTest(const FString&)

VR_TEST(FXRSoundPushed, "ButtonAndEnds")
{
	FHandScene Scene;
	auto* Button = Scene.Spawn<AXRPushButton>(FTransform::Identity, [](AXRPushButton& Part) { Part.PressSound = FXRHeard::Sound(TEXT("Press")); Part.ReleaseSound = FXRHeard::Sound(TEXT("Release")); });
	FXRHeard Heard;
	auto Finger = [&](double From, double To)
	{
		for (double T = 0; T <= 1; T += 0.03) { Scene.Frame.Hands[0] = MakeHand(FTransform(FRotator(90, 0, 0), FVector(0, 0, FMath::Lerp(From, To, T))) * Scene.Place, OpenGap); Scene.Step(); }
	};
	Finger(-6, 3);
	TestEqual("Press", Heard.Take(), FString(TEXT("Press")));
	Scene.Step(20);
	Finger(3, -8);
	Scene.Step(20);
	TestEqual("Release", Heard.Take(), FString(TEXT("Release")));
	TestTrue("Heard from the part, unless changed", Button->SoundAttenuation && Button->SoundAttenuation->Attenuation.bSpatialize && Button->SoundAttenuation->Attenuation.bAttenuate);
	Button->Destroy();

	// Hinge at the origin, 0 = along +X. A hand on the back face turns it toward Max
	auto* Visor = Scene.Spawn<AXRPushPart>(FTransform::Identity, [](AXRPushPart& Part) { Part.MaxValue = 20; Part.EndSound = FXRHeard::Sound(TEXT("End")); });
	const FRotator Flat(0, 0, 90);
	Scene.Step(5);
	Scene.Move(FVector(25, -20, 0), FVector(25, -3, 0), OpenGap, Flat);
	TestTrue("On the way", Visor->GetValue() > 0 && Visor->GetValue() < 20);
	TestEqual("Placed at Min and on the way: silent", Heard.Take(), FString());
	Scene.Move(FVector(25, -3, 0), FVector(25, 14, 0), OpenGap, Flat);
	TestTrue("At Max", Visor->GetValue() == 20);
	TestEqual("Max", Heard.Take(), FString(TEXT("End")));
	Scene.Move(FVector(25, 14, 0), FVector(25, -20, 0), OpenGap, Flat);
	Scene.Hand(FVector(25, 40, 0), OpenGap, Flat);
	Scene.Frame.Hands[0] = FXRHandSample();
	Scene.Step(60);
	// Other face, all the way back
	Scene.Move(FVector(25, 40, 0), FVector(25, 9.5, 0), OpenGap, FRotator(0, 0, -90));
	TestTrue("A little off Max", Visor->GetValue() < 20 && Visor->GetValue() > 0);
	TestEqual("Leaving is silent", Heard.Take(), FString());
	Scene.Move(FVector(25, 9.5, 0), FVector(25, -6, 0), OpenGap, FRotator(0, 0, -90));
	TestTrue("At Min", Visor->GetValue() == 0);
	TestEqual("Min, once", Heard.Take(), FString(TEXT("End")));
	return true;
}

VR_TEST(FXRSoundLatch, "LidOpensAndShuts")
{
	FHandScene Scene;
	auto* Lid = Scene.Spawn<AXRLatchPart>(FTransform::Identity, [](AXRLatchPart& Part)
	{
		Part.MaxValue = 60;
		Part.OpenSound = FXRHeard::Sound(TEXT("Open"));
		Part.ShutSound = FXRHeard::Sound(TEXT("Shut"));
		Part.EndSound = FXRHeard::Sound(TEXT("End"));
	});
	FXRHeard Heard;
	Scene.Step(5);
	Lid->Open();
	Lid->Open();
	TestEqual("Handle", Heard.Take(), FString(TEXT("Open")));
	Scene.Step(80);
	TestTrue("Open", Lid->GetValue() == 60);
	TestEqual("Fully open", Heard.Take(), FString(TEXT("End")));
	auto OnArc = [](double Deg, double Out) { return FRotator(0, Deg, 0).RotateVector(FVector(25, Out, 0)); };
	Scene.Move(OnArc(60, 40), OnArc(60, 3), OpenGap, FRotator(0, -30, 0));
	for (double Deg = 60; Deg > -10; Deg -= 1) { Scene.Hand(OnArc(Deg, 3), OpenGap, FRotator(0, Deg - 90, 0)); }
	Scene.Step(10);
	TestTrue("Shut", Lid->IsShut());
	TestEqual("Shut, without the end sound on top", Heard.Take(), FString(TEXT("Shut")));
	return true;
}

VR_TEST(FXRSoundMotor, "MotorAndPower")
{
	FHandScene Scene;
	auto* Power = Scene.Spawn<AXRVehiclePower>(FTransform::Identity, [](AXRVehiclePower& Item)
	{
		Item.OnSound = FXRHeard::Sound(TEXT("On"));
		Item.OffSound = FXRHeard::Sound(TEXT("Off"));
		Item.RunningSound = FXRHeard::Sound(TEXT("Running"));
		Item.RunningDelay = 0.5f;
	});
	auto* Gate = Scene.Spawn<AXRMotorPart>(FTransform::Identity, [](AXRMotorPart& Part)
	{
		Part.OpenSeconds = Part.CloseSeconds = 1;
		Part.DelaySeconds = 0.3f;
		Part.MotorSound = FXRHeard::Sound(TEXT("Motor"));
		Part.ClosingSound = FXRHeard::Sound(TEXT("Closing"));
		Part.OpenedSound = FXRHeard::Sound(TEXT("Opened"));
		Part.ShutSound = FXRHeard::Sound(TEXT("Shut"));
		Part.ObstructedSound = FXRHeard::Sound(TEXT("Obstructed"));
	});
	FXRHeard Heard;
	auto Run = [&](AActor& Actor, double Seconds)
	{
		for (double Time = 0; Time < Seconds; Time += Dt) { Scene.World->TimeSeconds += Dt; Actor.Tick(Dt); Scene.Step(); }
	};
	// ── Motor ──
	Gate->Open();
	Run(*Gate, 0.2);
	TestEqual("Waiting is silent", Heard.Take(), FString());
	Run(*Gate, 0.5);
	TestEqual("Loop starts once", Heard.Take(), FString(TEXT("Motor")));
	Run(*Gate, 1);
	TestEqual("Arrived", Heard.Take(), FString(TEXT("Opened -")));
	Gate->Close();
	Run(*Gate, 0.8);
	TestEqual("Other loop back", Heard.Take(), FString(TEXT("Closing")));
	AActor* Thing = Scene.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Thing);
	Box->SetBoxExtent(FVector(3));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Thing->SetRootComponent(Box);
	Box->SetWorldTransform(FTransform(FVector(30, 5, 0)) * Scene.Place);
	Box->RegisterComponent();
	Thing->Tags.Add(TEXT("VRObstacle"));
	Run(*Gate, 1.5);
	TestEqual("Caught, opens again", Heard.Take(), FString(TEXT("Obstructed Motor Opened -")));
	Thing->Destroy();
	Gate->ClosingSound = nullptr;
	Gate->Close();
	Run(*Gate, 0.8);
	TestEqual("One loop for both", Heard.Take(), FString(TEXT("Motor")));
	Gate->Stop();
	TestEqual("Stop", Heard.Take(), FString(TEXT("-")));

	// ── Power ──
	Power->SetPower(true);
	Power->SetPower(true);
	Run(*Power, 0.3);
	TestEqual("On, once", Heard.Take(), FString(TEXT("On")));
	Run(*Power, 0.5);
	TestEqual("Then running", Heard.Take(), FString(TEXT("Running")));
	Power->SetPower(false);
	Run(*Power, 0.1);
	TestEqual("Off", Heard.Take(), FString(TEXT("Off -")));
	return true;
}

VR_TEST(FXRSoundAssets, "SuppliedSoundsLoad")
{
	for (const TCHAR* Name : {TEXT("S_Press"), TEXT("S_Release"), TEXT("S_Step"), TEXT("S_Open"), TEXT("S_Shut"), TEXT("S_End"), TEXT("S_Beep"), TEXT("S_PowerOn"), TEXT("S_PowerOff"), TEXT("S_Motor"), TEXT("S_Running")})
	{
		const auto* Wave = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/XRVehicle/Sounds/%s.%s"), Name, Name));
		const bool bLoop = FString(Name) == TEXT("S_Motor") || FString(Name) == TEXT("S_Running");
		if (TestNotNull(Name, Wave)) { TestTrue(FString(Name) + TEXT(" loops only if it should"), Wave->NumChannels == 1 && Wave->IsLooping() == bLoop); }
	}
	// Only in a run with a sound device
	if (!GEngine->UseSound()) { return true; }
	FHandScene Scene;
	auto* Part = Scene.Spawn<AXRPushPart>(FTransform::Identity, [](AXRPushPart&) {});
	FXRLoopSound Loop;
	Loop.Set(LoadObject<USoundWave>(nullptr, TEXT("/XRVehicle/Sounds/S_Motor.S_Motor")), *Part->ContactBox, 0.01f, Part->SoundAttenuation);
	TestTrue("Really plays, attached to the part", Loop.GetAudio() && Loop.GetAudio()->IsPlaying() && Loop.GetAudio()->GetAttachParent() == Part->ContactBox && Loop.GetAudio()->AttenuationSettings == Part->SoundAttenuation);
	Loop.Stop();
	AddInfo(TEXT("SOUND DEVICE USED"));
	return true;
}

#undef VR_TEST
}

#endif
