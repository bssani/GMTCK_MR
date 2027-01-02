#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "XRKnobPart.h"
#include "XRLatchPart.h"
#include "XRLeverPart.h"
#include "XRMirrorPart.h"
#include "XRMotorPart.h"
#include "XRPartGuide.h"
#include "XRPushButton.h"
#include "XRVehiclePower.h"
#include "XRWheelPart.h"

namespace XRGuideTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FEditorScene
	{
		UWorld* World;
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		FEditorScene()
		{
			World = UWorld::CreateWorld(EWorldType::Editor, false);
			GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
		}
		~FEditorScene() { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
		template<class T> T* Spawn(bool bMesh = true)
		{
			T* Actor = World->SpawnActor<T>(T::StaticClass(), FTransform(FRotator(0, 40, 0), FVector(100, 50, 20)));
			if (bMesh) { Actor->Mesh->SetStaticMesh(Cube); }
			Actor->RerunConstructionScripts();
			return Actor;
		}
	};
	bool Has(const AXRPart& Part, const TCHAR* Text) { return Part.Problems.ContainsByPredicate([&](const FString& P) { return P.Contains(Text); }); }

#define VR_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "VRProjectKit.Guide." Name, Flags) bool Class::RunTest(const FString&)

VR_TEST(FXRGuideDefaults, "DefaultPartsAreExplained")
{
	FEditorScene Scene;
	AXRPart* Parts[] = {Scene.Spawn<AXRPushPart>(), Scene.Spawn<AXRPushButton>(), Scene.Spawn<AXRMirrorPart>(), Scene.Spawn<AXRKnobPart>(), Scene.Spawn<AXRLeverPart>(), Scene.Spawn<AXRWheelPart>(), Scene.Spawn<AXRMotorPart>()};
	for (const AXRPart* Part : Parts)
	{
		const FString Name = Part->GetClass()->GetName();
		TestEqual(Name + TEXT(": no problems"), FString::Join(Part->Problems, TEXT(", ")), FString());
		TestTrue(Name + TEXT(": lines"), Part->GetGuide() && Part->GetGuide()->GetLines().Num() > 5);
		for (const FXRGuideLine& Line : Part->GetGuide()->GetLines()) { if (Line.A.ContainsNaN() || Line.B.ContainsNaN()) { AddError(Name + TEXT(": bad line")); break; } }
	}
	TestTrue("First and last pose shown", Parts[0]->GetGhostCount() == 2 && Parts[2]->GetGhostCount() == 2);
	TestEqual("Knob needs no copies", Parts[3]->GetGhostCount(), 0);
	// Saved level opened: registered, not constructed
	auto* Loaded = Scene.World->SpawnActorDeferred<AXRPushPart>(AXRPushPart::StaticClass(), FTransform::Identity);
	TestTrue("Explained without construction", Loaded->GetGuide()->GetLines().Num() > 5);
	Loaded->Destroy();
	Parts[0]->RerunConstructionScripts();
	TestEqual("Copies do not pile up", Parts[0]->GetGhostCount(), 2);
	TArray<UXRGhostComponent*> Found;
	Parts[0]->GetComponents(Found);
	TestEqual("Old copies are gone", Found.Num(), 2);
	return true;
}

VR_TEST(FXRGuidePreview, "PreviewMovesAndSetsLimits")
{
	FEditorScene Scene;
	auto* Part = Scene.Spawn<AXRPushPart>();
	auto Yaw = [&] { return Part->Mover->GetRelativeRotation().Yaw; };
	Part->UsePreviewAsMax();
	TestEqual("Buttons need Preview", Part->MaxValue, 90.f);
	Part->bPreview = true;
	Part->PreviewValue = 120;
	Part->RerunConstructionScripts();
	TestEqual("May pass the limit, to find it", Yaw(), 120.0, 0.01);
	Part->UsePreviewAsMax();
	TestEqual("Max taken", Part->MaxValue, 120.f);
	Part->PreviewValue = 30;
	Part->RerunConstructionScripts();
	Part->UsePreviewAsStart();
	Part->PreviewValue = -10;
	Part->RerunConstructionScripts();
	Part->UsePreviewAsMin();
	TestTrue("Start and Min taken", Part->StartValue == 30 && Part->MinValue == -10);
	Part->bPreview = false;
	Part->RerunConstructionScripts();
	TestEqual("Back at Start", Yaw(), 30.0, 0.01);
	auto* Mirror = Scene.Spawn<AXRMirrorPart>();
	Mirror->bPreview = true;
	Mirror->PreviewYaw = 15;
	Mirror->PreviewPitch = -8;
	Mirror->RerunConstructionScripts();
	TestTrue("Mirror", Mirror->Mover->GetRelativeRotation().Equals(FRotator(-8, 15, 0), 0.01));
	auto* Knob = Scene.Spawn<AXRKnobPart>();
	Knob->bPreview = true;
	Knob->PreviewValue = 45;
	Knob->RerunConstructionScripts();
	TestEqual("Knob", Knob->Mover->GetRelativeRotation().Yaw, 45.0, 0.01);
	auto* Wheel = Scene.Spawn<AXRWheelPart>();
	Wheel->bPreview = true;
	Wheel->PreviewAngle = 90;
	Wheel->RerunConstructionScripts();
	TestEqual("Wheel", Wheel->Mover->GetRelativeRotation().Yaw, 90.0, 0.01);
	auto* Lever = Scene.Spawn<AXRLeverPart>();
	Lever->AddPreviewToPositions();
	TestEqual("Adding needs Preview", Lever->Positions.Num(), 3);
	Lever->bPreview = true;
	Lever->PreviewValue = 8;
	Lever->AddPreviewToPositions();
	Lever->AddPreviewToPositions();
	TestTrue("Added once, in order", Lever->Positions.Num() == 4 && Lever->Positions[2].Value == 8 && Lever->Problems.IsEmpty());
	return true;
}

VR_TEST(FXRGuideDrag, "DraggedBoxRedraws")
{
	FEditorScene Scene;
	auto* Part = Scene.Spawn<AXRPushPart>();
	const FVector Before = Part->GetGuide()->GetLines()[0].A;
	Part->ContactBox->SetRelativeLocation(FVector(40, 0, 0));
	TestTrue("Range line follows", Part->GetGuide()->GetLines()[0].A.Size2D() > Before.Size2D() + 15);
	// Hinge through the middle of the face still turns at its ends; along the push direction it cannot
	Part->ContactBox->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0, 0, 90));
	TestTrue("Found while dragging", Has(*Part, TEXT("front face cannot move")));
	Part->ContactBox->SetRelativeLocationAndRotation(FVector(20, 0, 0), FRotator::ZeroRotator);
	TestTrue("Solved while dragging", Part->Problems.IsEmpty());
	return true;
}

VR_TEST(FXRGuideProblems, "WrongSetupIsNamed")
{
	FEditorScene Scene;
	TestTrue("No mesh", Has(*Scene.Spawn<AXRPushPart>(false), TEXT("No mesh")));
	auto* Part = Scene.Spawn<AXRPushPart>();
	Part->MinValue = 90; Part->StartValue = 100;
	Part->bPushFront = Part->bPushBack = false;
	Part->SetActorScale3D(FVector(1, 2, 1));
	Part->RerunConstructionScripts();
	TestTrue("Limits", Has(*Part, TEXT("Min Value must")) && Has(*Part, TEXT("Start Value")));
	TestTrue("Faces and scale", Has(*Part, TEXT("both off")) && Has(*Part, TEXT("Scale")));

	auto* Latch = Scene.Spawn<AXRLatchPart>();
	TestTrue("Front push shuts by default", Latch->Problems.IsEmpty());
	Latch->bPushBack = false;
	Latch->Axis->SetRelativeRotation(FRotator::ZeroRotator);
	Latch->ContactBox->SetRelativeRotation(FRotator(0, 180, 0)); // Front looks the wrong way
	Latch->RerunConstructionScripts();
	TestTrue("Lid that cannot be pushed shut", Has(*Latch, TEXT("toward Min")));

	auto* Lever = Scene.Spawn<AXRLeverPart>();
	Lever->Positions = {{20, true}, {-30, true}};
	Lever->RerunConstructionScripts();
	TestTrue("Lever", Has(*Lever, TEXT("lowest to the highest")) && Has(*Lever, TEXT("outside Min")) && Has(*Lever, TEXT("must stay")) && Has(*Lever, TEXT("Start Value is not")));
	auto* Wheel = Scene.Spawn<AXRWheelPart>();
	Wheel->GrabBox->SetBoxExtent(FVector(18, 1, 10));
	Wheel->GrabBox->SetRelativeLocation(FVector(5, 0, 0));
	Wheel->RimWidthCm = 20;
	Wheel->RerunConstructionScripts();
	TestTrue("Wheel", Has(*Wheel, TEXT("as wide")) && Has(*Wheel, TEXT("off the axis")) && Has(*Wheel, TEXT("Rim Width")));

	auto* Motor = Scene.Spawn<AXRMotorPart>();
	Motor->Buttons.AddDefaulted();
	Motor->PowerUse = EXRPowerUse::Needed;
	Motor->RerunConstructionScripts();
	TestTrue("Motor", Has(*Motor, TEXT("no button")) && Has(*Motor, TEXT("no XR Vehicle Power")));
	auto* Power = Scene.World->SpawnActor<AXRVehiclePower>();
	Motor->Buttons.Reset();
	Motor->RerunConstructionScripts();
	TestTrue("Finds the only power", Motor->Problems.IsEmpty());
	Scene.World->SpawnActor<AXRVehiclePower>();
	Motor->RerunConstructionScripts();
	TestTrue("Two powers", Has(*Motor, TEXT("several")));
	Motor->Power = Power;
	Motor->RerunConstructionScripts();
	TestTrue("Chosen", Motor->Problems.IsEmpty());
	Motor->ContactBox->SetRelativeRotation(FRotator(0, 0, 90)); // A pushed part would need another face
	TestTrue("Needs no pushable face", Motor->Problems.IsEmpty());

	auto* Knob = Scene.Spawn<AXRKnobPart>();
	Knob->Steps = 1;
	Knob->Grab.bPinch = false;
	Knob->GrabBox->SetRelativeRotation(FRotator::ZeroRotator);
	Knob->RerunConstructionScripts();
	TestTrue("Knob", Has(*Knob, TEXT("Steps")) && Has(*Knob, TEXT("both off")) && Has(*Knob, TEXT("yellow arrow")));
	return true;
}

VR_TEST(FXRGuideDirection, "ShownPushDirectionIsTheRealOne")
{
	for (const double BoxYaw : {0.0, 180.0, 30.0})
	{
		for (int32 Face = 0; Face < 2; ++Face)
		{
			FXRPushMotion Motion;
			Motion.Min = -60; Motion.Max = 60;
			Motion.Box = FTransform(FRotator(0, BoxYaw, 0), FVector(20, 0, 0));
			const FVector Normal = Motion.Box.TransformVectorNoScale(FVector(0, Face == 0 ? 1 : -1, 0));
			for (double Out = 8; Out > -4; Out -= 0.25)
			{
				FXRHandSample Hands[2];
				Hands[0].bTracked = true;
				for (FVector& Point : Hands[0].Points) { Point = FVector(20, 0, 0) + Normal * Out; }
				Motion.Advance(Hands, 1.0 / 72);
			}
			TestTrue("Pushed", FMath::Abs(Motion.Value) > 1);
			const auto Points = Motion.PushPoints(Face);
			TestTrue("Direction", Points.Num() == 1 && Points[0].Value == (Motion.Value > 0 ? 1 : -1));
		}
	}
	// Hinge through the middle: each end turns its own way
	FXRPushMotion Middle;
	Middle.Box = FTransform::Identity;
	const auto Ends = Middle.PushPoints(1);
	TestTrue("Both ends", Ends.Num() == 2 && Ends[0].Value == -Ends[1].Value && Ends[0].Key.X == -Ends[1].Key.X);
	return true;
}

VR_TEST(FXRGuideSave, "PreviewPoseIsNotSaved")
{
	// Real save into Saved/, then read back
	const FString File = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XRGuideTest.umap"));
	IFileManager::Get().Delete(*File); // From a stopped run
	UPackage* Package = CreatePackage(TEXT("/Temp/XRGuideTest"));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("XRGuideTest"), Package);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	World->SetFlags(RF_Public | RF_Standalone);
	auto* Part = World->SpawnActor<AXRPushPart>();
	Part->Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Part->StartValue = 10;
	Part->bPreview = true;
	Part->PreviewValue = 60;
	Part->RerunConstructionScripts();
	TestEqual("Previewed", Part->Mover->GetRelativeRotation().Yaw, 60.0, 0.01);
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	TestTrue("Saved", UPackage::SavePackage(Package, World, *File, Args));
	TestTrue("Preview off after saving", !Part->bPreview && FMath::IsNearlyEqual(Part->Mover->GetRelativeRotation().Yaw, 10.0, 0.01));
	GEngine->DestroyWorldContext(World);
	World->ClearFlags(RF_Public | RF_Standalone);
	World->DestroyWorld(false);

	UPackage* Copy = CreatePackage(TEXT("/Temp/XRGuideTestCopy"));
	UPackage* Loaded = LoadPackage(Copy, *File, LOAD_None);
	const AXRPushPart* Found = nullptr;
	if (Loaded) { ForEachObjectWithPackage(Loaded, [&](UObject* Object) { if (auto* Item = Cast<AXRPushPart>(Object)) { Found = Item; } return true; }); }
	if (TestNotNull("Part in the file", Found))
	{
		TestEqual("Saved at Start", Found->Mover->GetRelativeRotation().Yaw, 10.0, 0.01);
		TestTrue("No guide copies in the file", Found->GetGhostCount() == 0 && !Found->bPreview);
	}
	if (Loaded) { ResetLoaders(Loaded); } // Closes the file
	TestTrue("Test file removed", IFileManager::Get().Delete(*File));
	return true;
}

#undef VR_TEST
}
#endif
