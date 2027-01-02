// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MRSubsystem.h"
#include "MRMarkerFollower.h"
#include "MRMarkerProfile.h"
#include "VarjoMarkersEvent.h"
#include "MRControlStatus.h"
#include "MRAdvancedSettings.h"
#include "MRTuningSubsystem.h"
#include "MRTuningWindowComponent.h"
#include "MRPlacementComponent.h"
#include "SMRAdvancedPanel.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SEditableText.h"
#include "MRHandDebugComponent.h"
#include "MRSpectatorComponent.h"
#include "MRVarjoInputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/SceneComponent.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRControlStatusTest,"MRBase.Panels.ControlStatusText",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRControlStatusTest::RunTest(const FString&)
{
	FMRControlStatus S;S.RequiredMarkers={3,7};S.MissingMarkers={7};S.SettleSeconds=1.5f;S.OriginMovement=0.12f;
	auto Check=[this,&S](EMRControlStage Stage,const TCHAR* Title,const TCHAR* Detail)
	{S.Stage=Stage;const auto Text=MRDescribeControlStatus(S);TestEqual(TEXT("Status title matches prototype"),Text.Title,FString(Title));TestEqual(TEXT("Status detail matches prototype"),Text.Detail,FString(Detail));};
	Check(EMRControlStage::Starting,TEXT("Starting the headset session"),TEXT("MR switches on as soon as the headset is ready."));
	Check(EMRControlStage::NoHeadset,TEXT("Headset not running"),TEXT("MR and markers need a running headset session. Showing VR until it starts."));
	Check(EMRControlStage::Waiting,TEXT("Waiting for markers · 1 of 2 in view"),TEXT("Show marker 7 to the headset. The car stays where it is until every marker is in view."));
	Check(EMRControlStage::Settling,TEXT("Reading markers"),TEXT("Hold the view steady. Averaging every marker for 1.5 s."));
	Check(EMRControlStage::Saving,TEXT("Saving alignment"),TEXT("Averaging every marker. Hold the view steady."));
	Check(EMRControlStage::Adjusted,TEXT("Adjusted · not saved"),TEXT("Show marker 7 to save."));
	S.MissingMarkers.Reset();Check(EMRControlStage::Adjusted,TEXT("Adjusted · not saved"),TEXT("Save alignment to reuse this position next session."));
	S.Restore=EMRControlRestore::World;Check(EMRControlStage::Aligned,TEXT("Aligned · saved position reused"),TEXT("Tracking origin unchanged. Largest marker shift 0.12 cm."));
	S.Restore=EMRControlRestore::Markers;S.OriginMovement=1.4f;Check(EMRControlStage::Aligned,TEXT("Aligned · recalculated from markers"),TEXT("Tracking origin moved 1.40 cm since the save, so the position came from 2 markers."));
	S.Restore=EMRControlRestore::Saved;Check(EMRControlStage::Aligned,TEXT("Aligned · saved"),TEXT("Saved just now. The next session reuses this position."));
	S.Restore=EMRControlRestore::New;Check(EMRControlStage::Aligned,TEXT("Aligned from markers"),TEXT("Nothing saved for this vehicle yet. Fine-adjust if needed, then save."));
	Check(EMRControlStage::Idle,TEXT("Not calibrated"),TEXT(""));
	S.MissingMarkers={3,7};TestEqual(TEXT("Multiple missing IDs"),MRMissingMarkerNames(S),FString(TEXT("3 and 7")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRControlAdjustmentTest,"MRBase.Panels.AdjustmentReadout",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRControlAdjustmentTest::RunTest(const FString&)
{
	UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	AActor* Owner=World->SpawnActor<AActor>();USceneComponent* Root=NewObject<USceneComponent>(Owner);Owner->SetRootComponent(Root);Root->RegisterComponent();
	UMRPlacementComponent* P=NewObject<UMRPlacementComponent>(Owner);P->RegisterComponent();P->bCalibrated=true;
	P->NudgeVehicleInFrame(FVector(1,-0.5,0),0.5f,0.f,FVector::ZeroVector);
	TestTrue(TEXT("Button and keyboard path accumulates in operator directions"),P->AdjustmentSinceSave.Equals(FVector(1,-0.5,0)));
	TestEqual(TEXT("Turn accumulation in degrees"),P->TurnSinceSave,0.5f);TestEqual(TEXT("Nudge shows unsaved status"),P->GetControlStatus().Stage,EMRControlStage::Adjusted);
	P->ResetMarkerOffset();TestTrue(TEXT("Discard zeroes the readout"),P->AdjustmentSinceSave.IsZero() && P->TurnSinceSave==0.f);
	TestTrue(TEXT("Discard retains the existing manual placement lock"),P->IsManualAlignment());TestEqual(TEXT("Discard returns to aligned status"),P->GetControlStatus().Stage,EMRControlStage::Aligned);
	P->NudgeVehicleInFrame(FVector(2,0,0),1.f,0.f,FVector::ZeroVector);TestEqual(TEXT("Next adjustment becomes dirty again"),P->GetControlStatus().Stage,EMRControlStage::Adjusted);
	P->Recalibrate();TestTrue(TEXT("Recalibration zeroes the readout"),P->AdjustmentSinceSave.IsZero() && P->TurnSinceSave==0.f);
	Owner->Destroy();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRControlStartupTest,"MRBase.Panels.ControlStartup",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRControlStartupTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>());
	TStrongObjectPtr<UMRSubsystem> X(NewObject<UMRSubsystem>(GI.Get()));
	TArray<FName> Calls;X->SessionRunningForTest=false;X->RuntimeCallForTest=[&Calls](FName Call){Calls.Add(Call);};
	X->StartHeadsetSessionWait();X->SetMixedReality(true);X->SetDepthTest(true);X->SetEnvironmentDepthEstimation(true);X->SetMarkerTracking(true);X->SetViewOffset(1.f);
	TestTrue(TEXT("MR requested while waiting"),X->IsMRRequested());TestFalse(TEXT("MR has not been applied"),X->IsMixedRealityOn());TestEqual(TEXT("No runtime calls without session"),Calls.Num(),0);
	X->AdvanceSessionForTest(19.f);TestTrue(TEXT("Still starting before timeout"),X->IsHeadsetStarting());X->AdvanceSessionForTest(1.f);TestFalse(TEXT("No headset after 20 seconds"),X->IsHeadsetStarting());TestEqual(TEXT("Timeout makes no runtime call"),Calls.Num(),0);
	X->SessionRunningForTest=true;X->AdvanceSessionForTest(0.f);
	const TArray<FName> Expected={"MR","Depth.Test","Depth.Range","Depth.EnvEstimation","Diagnostics.MarkerTracking"};TestTrue(TEXT("Late session applies ordered MR startup"),Calls==Expected);TestTrue(TEXT("MR running"),X->IsMixedRealityOn());
	X->SetRequestedVRBackground(false);TestFalse(TEXT("Background stays hidden during MR"),X->IsVRBackgroundVisible());X->SetMixedReality(false);TestFalse(TEXT("VR applies background preference"),X->IsVRBackgroundVisible());TestTrue(TEXT("VR keeps depth preference"),X->bRequestedDepthTest);
	X->SetRequestedVRBackground(true);TestTrue(TEXT("VR background preference applies immediately"),X->IsVRBackgroundVisible());X->SetMixedReality(true);TestFalse(TEXT("MR hides actual background"),X->IsVRBackgroundVisible());TestTrue(TEXT("MR keeps background preference"),X->bRequestedVRBackground);X->ToggleVRBackground();TestTrue(TEXT("B in MR temporarily shows background"),X->IsVRBackgroundVisible());TestTrue(TEXT("B in MR keeps preference"),X->bRequestedVRBackground);X->SetMixedReality(false);X->ToggleVRBackground();TestFalse(TEXT("B in VR changes preference"),X->bRequestedVRBackground);
	X->SetMixedReality(true);Calls.Reset();X->SetDepthTest(false);
	TestTrue(TEXT("Disabling depth stops active environment depth"),Calls.Contains("Depth.EnvEstimation"));
	TestFalse(TEXT("Environment depth state is off"),X->IsEnvironmentDepthEstimationOn());
	TestTrue(TEXT("Environment depth preference is retained"),X->bRequestedEnvironmentDepth);
	Calls.Reset();X->SetMixedReality(true);TestFalse(TEXT("No environment-depth call when already off"),Calls.Contains("Depth.EnvEstimation"));
	Calls.Reset();X->SetDepthTest(true);
	TestTrue(TEXT("Re-enabling depth reapplies environment depth preference"),Calls.Contains("Depth.EnvEstimation") && X->IsEnvironmentDepthEstimationOn());
	X->SessionRunningForTest=false;Calls.Reset();X->SetDepthTest(false);
	TestEqual(TEXT("Disabling depth without a session makes no runtime calls"),Calls.Num(),0);
	X->SessionRunningForTest=false;X->bStartInMR=false;X->SetMarkerTracking(false);X->StartHeadsetSessionWait();Calls.Reset();X->SessionRunningForTest=true;X->AdvanceSessionForTest(0.f);TestFalse(TEXT("StartInMR off starts in VR"),X->IsMixedRealityOn());TestFalse(TEXT("Tracking off stays off at startup"),Calls.Contains("Diagnostics.MarkerTracking"));
	X->Deinitialize();return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRDepthDefaultOffTest,"MRBase.Panels.DepthDefaultOff",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRDepthDefaultOffTest::RunTest(const FString&)
{
	const FString Path=FPaths::ProjectSavedDir()/TEXT("MRBase/Tuning.json");
	const bool bHadFile=IFileManager::Get().FileExists(*Path);
	TArray<uint8> Original;
	if(bHadFile && !TestTrue(TEXT("Back up operator settings"),FFileHelper::LoadFileToArray(Original,*Path))){return false;}
	// 시험 저장값이 실제 PC 설정을 덮어쓰지 않도록 복원함.
	ON_SCOPE_EXIT
	{
		if(bHadFile){TestTrue(TEXT("Restore operator settings"),FFileHelper::SaveArrayToFile(Original,*Path));}
		else{TestTrue(TEXT("Remove test settings"),IFileManager::Get().Delete(*Path));}
	};
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
	for(bool bSavedOn:{false,true})
	{
		const FString Settings=bSavedOn?TEXT("{\"values\":{\"Depth.Test\":1}}"):TEXT("{\"values\":{}}");
		if(!TestTrue(TEXT("Write isolated settings"),FFileHelper::SaveStringToFile(Settings,*Path))){return false;}
		TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();
		UWorld* World=GI->GetWorld();UMRSubsystem* X=GI->GetSubsystem<UMRSubsystem>();
		TestFalse(TEXT("Subsystem starts with depth preference off"),X->bRequestedDepthTest);
		TArray<FName> Calls;X->SessionRunningForTest=false;X->RuntimeCallForTest=[&Calls](FName Call){Calls.Add(Call);};
		AActor* Owner=World->SpawnActor<AActor>();
		UMRTuningWindowComponent* Control=NewObject<UMRTuningWindowComponent>(Owner);Control->bOpenOnBeginPlay=false;Control->RegisterComponent();Owner->DispatchBeginPlay();
		UMRTuningSubsystem* R=GI->GetSubsystem<UMRTuningSubsystem>();
		TestEqual(TEXT("Registry restores saved depth preference"),X->bRequestedDepthTest,bSavedOn);
		TestEqual(TEXT("MR changed count reflects restored value"),MRAdvancedSettings::ChangedCount(R,TEXT("MR")),bSavedOn?1:0);
		X->AdvanceSessionForTest(21.f);TestTrue(TEXT("No runtime calls before late session"),Calls.IsEmpty());
		X->SessionRunningForTest=true;X->AdvanceSessionForTest(0.f);
		TArray<FName> Expected={"MR","Depth.Test","Depth.Range"};
		if(bSavedOn){Expected.Add("Depth.EnvEstimation");}Expected.Add("Diagnostics.MarkerTracking");
		TestTrue(TEXT("Late session applies requested startup order"),Calls==Expected);
		TestEqual(TEXT("Applied depth state follows preference"),X->IsDepthTestOn(),bSavedOn);
		TestEqual(TEXT("Environment depth only applies with depth test"),X->IsEnvironmentDepthEstimationOn(),bSavedOn);
		MRAdvancedSettings::ResetTab(R,TEXT("MR"));
		TestFalse(TEXT("Reset MR turns depth off"),X->bRequestedDepthTest);
		TestEqual(TEXT("Reset MR clears changed count"),MRAdvancedSettings::ChangedCount(R,TEXT("MR")),0);
		X->ToggleDepthTest();
		TestTrue(TEXT("T enables depth and default environment depth"),X->IsDepthTestOn() && X->IsEnvironmentDepthEstimationOn());
		TestEqual(TEXT("Depth enabled changes one MR setting"),MRAdvancedSettings::ChangedCount(R,TEXT("MR")),1);
		MRAdvancedSettings::ResetTab(R,TEXT("MR"));
		TestFalse(TEXT("Reset MR stops environment depth"),X->IsEnvironmentDepthEstimationOn());
		TestEqual(TEXT("Default MR changed count returns to zero"),MRAdvancedSettings::ChangedCount(R,TEXT("MR")),0);
		X->RuntimeCallForTest=nullptr;Owner->Destroy();GI->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRDynamicMarkerCallsTest,"MRBase.Panels.DynamicMarkerCalls",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRDynamicMarkerCallsTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	GI->InitializeStandalone();
	UMRSubsystem* X=GI->GetSubsystem<UMRSubsystem>();
	UWorld* World=GI->GetWorld();
	AActor* Owner=World->SpawnActor<AActor>();
	UMRPlacementComponent* Placement=NewObject<UMRPlacementComponent>(Owner);
	Owner->AddInstanceComponent(Placement);
	Placement->MarkerProfile=NewObject<UMRMarkerProfile>(Owner);
	FMRMarkerEntry Entry; Entry.MarkerId=3; Entry.TrackingMode=EMRMarkerTrackingMode::Stationary;
	Placement->MarkerProfile->Markers.Add(Entry);
	AMRMarkerFollower* Follower=World->SpawnActor<AMRMarkerFollower>();
	Follower->MarkerId=7; Follower->TrackingMode=EMRMarkerTrackingMode::Dynamic;
	TArray<FName> Calls;
	X->SessionRunningForTest=false;
	X->RuntimeCallForTest=[&Calls](FName Call) { Calls.Add(Call); };
	TestFalse(TEXT("Mode setter is guarded before the session"),X->SetMarkerTrackingMode(3,EMRMarkerTrackingMode::Dynamic));
	TestTrue(TEXT("No mode call before the session"),Calls.IsEmpty());
	X->SessionRunningForTest=true;
	auto Moved=[](int32 Id) { UVarjoMarkerDelegates::VarjoMarkerMoved.Broadcast(Id,FVector::ZeroVector,FRotator::ZeroRotator,FVector2D(10)); };
	auto Detected=[](int32 Id) { UVarjoMarkerDelegates::NewVarjoMarkerDetected.Broadcast(Id,FVector::ZeroVector,FRotator::ZeroRotator,FVector2D(10)); };
	Detected(3); X->SetDynamicMarkers(true);
	TestEqual(TEXT("Enabling applies once to an existing marker"),Calls.Num(),1);
	TestEqual(TEXT("Existing marker uses Dynamic override"),Calls.Last(),FName("Markers.Dynamic"));
	Calls.Reset();
	for(int32 I=0; I<5; ++I) { Moved(3); }
	TestTrue(TEXT("Existing marker movement does not reapply mode"),Calls.IsEmpty());
	Moved(9); Moved(9); Detected(9);
	TestEqual(TEXT("Moved-only new marker is configured once"),Calls.Num(),1);
	Detected(7); Detected(7); Moved(7);
	TestEqual(TEXT("New Detected marker is configured once"),Calls.Num(),2);
	TestTrue(TEXT("New markers both receive Dynamic"),Calls[0]=="Markers.Dynamic" && Calls[1]=="Markers.Dynamic");
	X->SetDynamicMarkers(true);
	TestEqual(TEXT("Repeated enable does not reapply modes"),Calls.Num(),2);
	Calls.Reset(); X->SetDynamicMarkers(false);
	TestEqual(TEXT("Disabling restores each known marker once"),Calls.Num(),3);
	TestEqual(TEXT("Profile and unconfigured marker return to Stationary"),Calls.FilterByPredicate([](FName Call) { return Call=="Markers.Stationary"; }).Num(),2);
	TestEqual(TEXT("Follower returns to its Dynamic mode"),Calls.FilterByPredicate([](FName Call) { return Call=="Markers.Dynamic"; }).Num(),1);
	Calls.Reset(); X->SetDynamicMarkers(false); Moved(3); Moved(7); Moved(9);
	TestTrue(TEXT("Disabled override does not reapply on movement"),Calls.IsEmpty());
	X->SetDynamicMarkers(true); X->SetMarkerTracking(false); X->SetMarkerTracking(true); Calls.Reset(); Moved(3); Moved(3);
	TestEqual(TEXT("Tracking restart configures rediscovered ID once"),Calls.Num(),1);
	X->RuntimeCallForTest=nullptr;
	Follower->Destroy(); Owner->Destroy(); GI->Shutdown(); World->DestroyWorld(false); GEngine->DestroyWorldContext(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRAdvancedChangedTest,"MRBase.Panels.AdvancedChangedAndReset",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRAdvancedChangedTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>());
	TStrongObjectPtr<UMRTuningSubsystem> R(NewObject<UMRTuningSubsystem>(GI.Get()));
	float Depth=1,Dynamic=0,Hidden=0,Choice=0,Float=0;int Actions=0;
	auto Add=[&R](const TCHAR* Id,float& Value,float Default,EMRTunableKind Kind,bool Persist)
	{FMRTunable T;T.Id=Id;T.Get=[&Value]{return Value;};T.Set=[&Value](float V){Value=V;};T.Default=Default;T.Kind=Kind;T.Min=0;T.Max=10;T.bPersist=Persist;if(Kind==EMRTunableKind::Choice){T.Options={FText::FromString(TEXT("A")),FText::FromString(TEXT("B"))};}R->Register(MoveTemp(T));};
	Add(TEXT("Depth.Test"),Depth,1,EMRTunableKind::Bool,true);Add(TEXT("Diagnostics.DynamicMarkers"),Dynamic,0,EMRTunableKind::Bool,false);Add(TEXT("Hands.OffsetUp"),Hidden,0,EMRTunableKind::Float,true);Add(TEXT("Vehicle.NudgeFrame"),Choice,0,EMRTunableKind::Choice,true);Add(TEXT("Display.MRExposure"),Float,0,EMRTunableKind::Float,true);
	FMRTunable Action;Action.Id="Diagnostics.MRState";Action.Kind=EMRTunableKind::Action;Action.Invoke=[&Actions]{++Actions;};R->Register(MoveTemp(Action));
	TestEqual(TEXT("At defaults"),MRAdvancedSettings::ChangedCount(R.Get()),0);R->ApplyValue("Depth.Test",0,false);R->ApplyValue("Diagnostics.DynamicMarkers",1,false);R->ApplyValue("Hands.OffsetUp",5,false);R->ApplyValue("Vehicle.NudgeFrame",1,false);R->ApplyValue("Display.MRExposure",1,false);R->InvokeTunable("Diagnostics.MRState");
	TestEqual(TEXT("Saved and session settings counted; hidden result excluded"),MRAdvancedSettings::ChangedCount(R.Get()),4);TestEqual(TEXT("Action ran without changing count"),Actions,1);TestEqual(TEXT("MR count"),MRAdvancedSettings::ChangedCount(R.Get(),TEXT("MR")),2);
	MRAdvancedSettings::ResetTab(R.Get(),TEXT("MR"));TestEqual(TEXT("MR reset restores boolean"),Depth,1.f);TestEqual(TEXT("MR reset restores number"),Float,0.f);TestEqual(TEXT("Other tab still changed"),MRAdvancedSettings::ChangedCount(R.Get()),2);TestEqual(TEXT("Hidden hand result survives reset"),Hidden,5.f);
	MRAdvancedSettings::ResetTab(R.Get(),TEXT("Diagnostics"));MRAdvancedSettings::ResetTab(R.Get(),TEXT("Calibration"));TestEqual(TEXT("Tab reset includes session settings and choices"),MRAdvancedSettings::ChangedCount(R.Get()),0);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRAdvancedWordingTest,"MRBase.Panels.AdvancedPrototypeWording",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRAdvancedWordingTest::RunTest(const FString&)
{
	struct FExpected{const TCHAR* Id;const TCHAR* Label;const TCHAR* Help;};
	const FExpected Expected[]={
		{TEXT("MR.StartInMR"),TEXT("Start in MR"),TEXT("Switch to MR as soon as the headset session is running.")},
		{TEXT("Depth.Test"),TEXT("Real objects in front of the car"),TEXT("Hands and nearby real objects cover the virtual car instead of disappearing behind it. Leave off when Occlusion is on in Varjo Base.")},
		{TEXT("Depth.EnvEstimation"),TEXT("Estimate real-world depth"),TEXT("Cleaner hand edges. Works only with the setting above.")},
		{TEXT("Depth.FarZ"),TEXT("Depth range, far edge"),TEXT("Real objects closer than this cover the car; beyond it the car is always on top. A wider range can flicker where real and virtual surfaces meet, such as a physical steering wheel.")},
		{TEXT("Depth.NearZ"),TEXT("Depth range, near edge"),TEXT("Usually 0. Raise it only if something right in front of the headset should not cover the car.")},
		{TEXT("Display.MRExposure"),TEXT("Virtual exposure"),TEXT("Brightness of the virtual car over the camera image. Camera exposure itself is set in Varjo Base.")},
		{TEXT("MR.ViewOffset"),TEXT("Render from"),TEXT("Cameras matches the camera image best for objects within reach. Eyes matches your real eye position.")},
		{TEXT("MR.ViewOffsetGlide"),TEXT("Render-from change time"),TEXT("How long the switch between Eyes and Cameras takes. 0 switches at once.")},
		{TEXT("MR.Masking"),TEXT("Scene masks"),TEXT("Lets marked real objects show through the virtual scene.")},
		{TEXT("Display.VRExposure"),TEXT("Virtual exposure"),TEXT("Brightness of the virtual scene in VR. Kept separately from MR.")},
		{TEXT("MR.VRBackground"),TEXT("Virtual background"),TEXT("Show the virtual room around the car.")},
		{TEXT("Vehicle.Markers"),TEXT("Calibration markers"),TEXT("")},
		{TEXT("Vehicle.Steadiness"),TEXT("Marker steadiness"),TEXT("How much the marker readings shook while averaging. Large values mean poor light, distance or viewing angle.")},
		{TEXT("Vehicle.LayoutFit"),TEXT("Fit to saved layout"),TEXT("How far the markers in view are from the saved layout. This is the size of the session-to-session error.")},
		{TEXT("Vehicle.Pose"),TEXT("Vehicle position"),TEXT("")},
		{TEXT("Vehicle.KeepLevel"),TEXT("Keep the car level"),TEXT("Follow the markers' heading only and ignore their tilt.")},
		{TEXT("Vehicle.CalibrationSettleSeconds"),TEXT("Marker averaging time"),TEXT("How long marker readings are averaged before the car is placed or saved.")},
		{TEXT("Vehicle.OriginReuseTolerance"),TEXT("Reuse the saved position within"),TEXT("If every marker is at most this far from where it was when saved, the saved position is used as is. Otherwise it is recalculated from the markers.")},
		{TEXT("Vehicle.OriginReuseYawTolerance"),TEXT("Heading tolerance, one-marker profiles"),TEXT("With a single marker, its heading must also match within this angle before the saved position is reused.")},
		{TEXT("Vehicle.YawStep"),TEXT("Turn per press"),TEXT("Rotation for each Turn button or numpad press.")},
		{TEXT("Vehicle.NudgeFrame"),TEXT("Keys move along"),TEXT("Where I first faced keeps Away fixed even when you turn your head.")},
		{TEXT("Vehicle.NudgeHeading"),TEXT("Away from me is"),TEXT("")},
		{TEXT("Vehicle.RetakeHeading"),TEXT("Use the way I face now"),TEXT("")},
		{TEXT("Vehicle.Pivot"),TEXT("Turn around"),TEXT("The point the car rotates around when you press Turn.")},
		{TEXT("Input.OffsetAdjustSpeed"),TEXT("Numpad speed"),TEXT("Movement while a numpad key is held, per second (cm or °).")},
		{TEXT("Doors.SetClosed"),TEXT("Set doors closed"),TEXT("Close every real door that has a marker, keep the markers in view, then press. Press again after moving a marker or placing the car again.")},
		{TEXT("Vehicle.LearnMarkers"),TEXT("Learn marker layout"),TEXT("Records where each marker sits on the car, from the car's current position. Needs every marker in view.")},
		{TEXT("Vehicle.PlaceInFront"),TEXT("Place car in front of me"),TEXT("For a walk-around without markers. The car is placed 2.5 m ahead, facing you.")},
		{TEXT("Vehicle.ResetGroupAlignment"),TEXT("Delete saved alignment for {0}"),TEXT("Affects every vehicle in the group. The second click must come within 5 seconds.")},
		{TEXT("Diagnostics.HandSkeleton"),TEXT("Hand skeleton"),TEXT("Draw tracked hand joints.")},
		{TEXT("Diagnostics.MarkerLabels"),TEXT("Marker axes and labels"),TEXT("Draw each marker's axes and ID where the headset sees it.")},
		{TEXT("Hands.RightTip"),TEXT("Right index tip"),TEXT("")},
		{TEXT("Hands.LeftTip"),TEXT("Left index tip"),TEXT("")},
		{TEXT("Hands.TipToMarker"),TEXT("Tip minus marker"),TEXT("")},
		{TEXT("Hands.SnapToMarker"),TEXT("Snap hand to marker"),TEXT("Touch a marker's centre with your index tip, then press. Corrects the hand offset.")},
		{TEXT("Spectator.Mode"),TEXT("Monitor shows"),TEXT("")},
		{TEXT("Spectator.FieldOfView"),TEXT("Monitor field of view"),TEXT("")},
		{TEXT("Spectator.FollowSpeed"),TEXT("Smoothing"),TEXT("Lower is calmer.")},
		{TEXT("Spectator.OrbitDistance"),TEXT("Orbit distance"),TEXT("")},
		{TEXT("Spectator.OrbitSpeed"),TEXT("Orbit speed"),TEXT("")},
		{TEXT("Spectator.Output"),TEXT("Monitor picture"),TEXT("")},
		{TEXT("Diagnostics.MarkerTracking"),TEXT("Marker tracking"),TEXT("Leave on. Turning it off stops calibration and restore.")},
		{TEXT("Diagnostics.DynamicMarkers"),TEXT("Dynamic tracking for all markers"),TEXT("For checking moving markers only. Markers follow movement faster but jitter more, so calibration is less accurate while this is on. Marker labels show each marker's mode. Not saved.")},
		{TEXT("Diagnostics.DumpMarkers"),TEXT("Write marker positions to log"),TEXT("")},
		{TEXT("Diagnostics.MRState"),TEXT("Write MR state to log"),TEXT("")},
	};
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();UWorld* World=GI->GetWorld();
	AActor* Owner=World->SpawnActor<AActor>();
	UMRPlacementComponent* P=NewObject<UMRPlacementComponent>(Owner);P->bStartMarkerTrackingOnBeginPlay=false;P->RegisterComponent();
	UMRHandDebugComponent* Hands=NewObject<UMRHandDebugComponent>(Owner);Hands->RegisterComponent();
	UMRSpectatorComponent* Spectator=NewObject<UMRSpectatorComponent>(Owner);Spectator->RegisterComponent();
	UMRVarjoInputComponent* Input=NewObject<UMRVarjoInputComponent>(Owner);Input->RegisterComponent();
	UMRTuningWindowComponent* Control=NewObject<UMRTuningWindowComponent>(Owner);Control->RegisterComponent();Owner->DispatchBeginPlay();
	const UMRTuningSubsystem* R=GI->GetSubsystem<UMRTuningSubsystem>();const auto Rows=R->GetTunables();
	for(const FExpected& E:Expected)
	{
		const FMRTunable* const* Found=Rows.FindByPredicate([&E](const FMRTunable* T){return T->Id==E.Id;});
		if(!TestTrue(E.Id,Found!=nullptr)){continue;}TestEqual(TEXT("Registry label equals prototype"),(*Found)->Label.ToString(),FString(E.Label));TestEqual(TEXT("Registry help equals prototype"),(*Found)->Help.ToString(),FString(E.Help));
	}
	for(FName Id:{FName("MR.VRBackground"),FName("Diagnostics.MarkerTracking"),FName("Depth.EnvEstimation")})
	{const auto* const* Found=Rows.FindByPredicate([Id](const FMRTunable* T){return T->Id==Id;});if(TestTrue(TEXT("Default metadata exists"),Found!=nullptr)){TestEqual(TEXT("True default matches prototype"),(*Found)->Default,1.f);}}
	UMRSubsystem* X=GI->GetSubsystem<UMRSubsystem>();
	const auto* const* DepthRow=Rows.FindByPredicate([](const FMRTunable* T){return T->Id=="Depth.Test";});
	if(TestTrue(TEXT("Depth default metadata exists"),DepthRow!=nullptr)){TestEqual(TEXT("False depth default matches prototype"),(*DepthRow)->Default,0.f);}
	TestEqual(TEXT("No headset keeps default depth preference"),R->GetTunableValue("Depth.Test"),X->bRequestedDepthTest?1.f:0.f);
	TestEqual(TEXT("No headset keeps tracking preference"),R->GetTunableValue("Diagnostics.MarkerTracking"),1.f);
	X->SessionRunningForTest=false;
	UMRTuningSubsystem* Registry=GI->GetSubsystem<UMRTuningSubsystem>();
	for(const FMRTunable* T:Registry->GetTunables()){if(T->Set){Registry->ApplyValue(T->Id,T->Default,false);}}
	TestEqual(TEXT("No headset at defaults"),MRAdvancedSettings::ChangedCount(Registry),0);
	X->SessionRunningForTest=true;X->SetMixedReality(true);TestEqual(TEXT("Normal MR startup at defaults"),MRAdvancedSettings::ChangedCount(Registry),0);
	X->SetMixedReality(false);TestEqual(TEXT("VR immediately after MR at defaults"),MRAdvancedSettings::ChangedCount(Registry),0);
	Owner->Destroy();GI->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRAdvancedEntryTest,"MRBase.Panels.AdvancedEntry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FMRAdvancedEntryTest::RunTest(const FString&)
{
	if(!FSlateApplication::IsInitialized()){AddError(TEXT("Needs Slate"));return false;}
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>());
	TStrongObjectPtr<UMRTuningSubsystem> R(NewObject<UMRTuningSubsystem>(GI.Get()));
	FString Draft;TArray<FString> Saved;bool bOn=true;
	FMRTunable T;T.Id="Record.Comment";T.Kind=EMRTunableKind::Entry;T.Text=[&Draft]{return FText::FromString(Draft);};T.SetText=[&Draft](const FString& V){Draft=V;};
	T.Invoke=[&Draft,&Saved]{Saved.Add(Draft);Draft.Reset();};T.IsEnabled=[&bOn]{return bOn;};R->Register(MoveTemp(T));
	TStrongObjectPtr<UMRTuningWindowComponent> Control(NewObject<UMRTuningWindowComponent>());Control->AdvancedTab=3;
	const TSharedRef<SWindow> Window=SNew(SWindow).ClientSize(FVector2D(480,400));
	FSlateApplication& App=FSlateApplication::Get();App.AddWindow(Window,true);
	const TFunction<TSharedPtr<SWidget>(const TSharedRef<SWidget>&)> Find=[&Find](const TSharedRef<SWidget>& W)->TSharedPtr<SWidget>
	{
		if(W->GetType()=="SEditableText"){return W;}
		FChildren* Children=W->GetChildren();
		for(int32 I=0;I<Children->Num();++I){if(TSharedPtr<SWidget> Found=Find(Children->GetChildAt(I))){return Found;}}
		return nullptr;
	};
	const auto Open=[&]{Window->SetContent(SNew(SMRAdvancedPanel).Control(Control.Get()).Tuning(R.Get()));App.Tick();Window->SlatePrepass();return StaticCastSharedPtr<SEditableText>(Find(Window->GetContent()));};
	const auto Type=[&](const TSharedPtr<SEditableText>& Box,const TCHAR* Text)
	{for(const TCHAR* C=Text;*C;++C){static_cast<SWidget&>(*Box).OnKeyChar(Box->GetCachedGeometry(),FCharacterEvent(*C,FModifierKeysState(),0,false));}};
	TSharedPtr<SEditableText> Box=Open();
	if(TestTrue(TEXT("Text box"),Box.IsValid()))
	{
		App.SetKeyboardFocus(Box,EFocusCause::SetDirectly);
		Type(Box,TEXT("팔이 짧아요"));
		TestEqual(TEXT("Every letter reaches the owner"),Draft,FString(TEXT("팔이 짧아요")));
		// 차량을 바꾸면 창 내용이 새로 만들어짐.
		Box=Open();
		TestEqual(TEXT("Rebuilding the window keeps the text"),Box->GetText().ToString(),FString(TEXT("팔이 짧아요")));
		App.SetKeyboardFocus(Box,EFocusCause::SetDirectly);
		static_cast<SWidget&>(*Box).OnKeyDown(Box->GetCachedGeometry(),FKeyEvent(EKeys::Enter,FModifierKeysState(),0,false,0,0));
		App.Tick();
		TestEqual(TEXT("Enter saves once"),Saved.Num(),1);TestEqual(TEXT("The box is empty"),Box->GetText().ToString(),FString());TestEqual(TEXT("Nothing is left over"),Draft,FString());
		Type(Box,TEXT("next"));App.ClearKeyboardFocus(EFocusCause::Mouse);
		TestEqual(TEXT("Clicking elsewhere keeps the text"),Draft,FString(TEXT("next")));
		// 다른 과제를 고르면 소유자가 비움.
		Draft.Reset();App.Tick();
		TestEqual(TEXT("The box follows the owner"),Box->GetText().ToString(),FString());
		TestEqual(TEXT("Nothing more was saved"),Saved.Num(),1);
		bOn=false;Window->SlatePrepass();bool bUsable=true;
		for(TSharedPtr<SWidget> W=Box;W.IsValid();W=W->GetParentWidget()){bUsable&=W->IsEnabled();}
		TestFalse(TEXT("Locked when it cannot be saved"),bUsable);
	}
	App.DestroyWindowImmediately(Window);return true;
}
#endif
