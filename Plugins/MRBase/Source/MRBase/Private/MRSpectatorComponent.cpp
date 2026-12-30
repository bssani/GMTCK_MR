// Copyright GMTCK CX.

#include "MRSpectatorComponent.h"
#include "MRHandTracking.h"
#include "MRTuningSubsystem.h"
#include "MRVehicleRoot.h"
#include "MRVehicleLoaderComponent.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HeadMountedDisplayTypes.h"
#include "IHeadMountedDisplay.h"
#include "ISpectatorScreenController.h"
#include "IXRTrackingSystem.h"

#define LOCTEXT_NAMESPACE "MRSpectator"

DEFINE_LOG_CATEGORY_STATIC(LogMRSpectator, Log, All);

namespace
{
	/** The headset's spectator screen, or null without an enabled headset (PIE on a monitor, no XR runtime). */
	ISpectatorScreenController* FindSpectatorScreenController()
	{
		if (!GEngine || !GEngine->XRSystem.IsValid())
		{
			return nullptr;
		}
		IHeadMountedDisplay* HMD = GEngine->XRSystem->GetHMDDevice();
		return (HMD && HMD->IsHMDEnabled()) ? HMD->GetSpectatorScreenController() : nullptr;
	}
}

UMRSpectatorComponent::UMRSpectatorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // runs only while a camera mode is on
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;   // after everything has moved this frame
}

UMRTuningSubsystem* UMRSpectatorComponent::GetTuning() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UMRTuningSubsystem>() : nullptr;
}

void UMRSpectatorComponent::BeginPlay()
{
	Super::BeginPlay();

	// A saved mode comes back through its row, which starts the camera.
	RegisterTunables();
}

void UMRSpectatorComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UMRTuningSubsystem* Tuning = GetTuning())
	{
		Tuning->UnregisterOwner(this);
	}
	StopCapture();
	Super::EndPlay(Reason);
}

void UMRSpectatorComponent::SetMode(EMRSpectatorMode NewMode)
{
	if (Mode == NewMode)
	{
		return;
	}
	Mode = NewMode;

	if (Mode == EMRSpectatorMode::Off)
	{
		StopCapture();
	}
	else
	{
		bFollowStarted = false;

		FTransform Head;
		if (Mode == EMRSpectatorMode::Orbit && MRHands::GetHeadTransform(GetWorld(), Head))
		{
			FVector Forward = Head.GetRotation().GetForwardVector();
			Forward.Z = 0.0;
			if (!Forward.Normalize())
			{
				Forward = FVector::ForwardVector;
			}
			FallbackOrbitCentre = Head.GetLocation() + Forward * 300.0;

			// Start the orbit from where the wearer stands, so the picture does not jump to the far side.
			FVector Centre = FallbackOrbitCentre;
			double GroundZ = 0.0;
			FindOrbitTarget(Centre, GroundZ);
			OrbitAngle = static_cast<float>((Head.GetLocation() - Centre).Rotation().Yaw);
		}
		StartCapture();
	}

	SetComponentTickEnabled(Mode != EMRSpectatorMode::Off);

	UE_LOG(LogMRSpectator, Log, TEXT("Spectator camera: %s (%s)"),
		*UEnum::GetDisplayValueAsText(Mode).ToString(),
		Mode == EMRSpectatorMode::Off ? TEXT("headset mirror")
			: bOnSpectatorScreen ? TEXT("on the spectator screen") : TEXT("no headset spectator screen - render target only"));
}

void UMRSpectatorComponent::StartCapture()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (!Capture)
	{
		RenderTarget = NewObject<UTextureRenderTarget2D>(this);
		RenderTarget->RenderTargetFormat = RTF_RGBA8;
		// A new render target forces linear gamma and InitAutoFormat does not undo it, so the tonemapper would write linear
		// values into 8 bits and the monitor picture came out as dark as viewport^2.2 (measured). Encode like the back buffer.
		RenderTarget->TargetGamma = 2.2f;
		RenderTarget->ClearColor = FLinearColor::Black;
		RenderTarget->InitAutoFormat(FMath::Max(Resolution.X, 64), FMath::Max(Resolution.Y, 64));
		RenderTarget->UpdateResourceImmediate(true);

		Capture = NewObject<USceneCaptureComponent2D>(Owner);
		if (USceneComponent* Root = Owner->GetRootComponent())
		{
			Capture->SetupAttachment(Root);
		}
		// Placed in the world every frame; it must not ride along with the pawn on top of that.
		Capture->SetUsingAbsoluteLocation(true);
		Capture->SetUsingAbsoluteRotation(true);
		Capture->SetUsingAbsoluteScale(true);
		Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Capture->TextureTarget = RenderTarget;
		Capture->FOVAngle = FieldOfView;
		Capture->bCaptureEveryFrame = true;   // before registering: that is when the scene picks it up
		Capture->bCaptureOnMovement = false;
		Capture->RegisterComponent();
	}

	if (ISpectatorScreenController* Screen = FindSpectatorScreenController())
	{
		if (!bOnSpectatorScreen)
		{
			PreviousScreenMode = static_cast<uint8>(Screen->GetSpectatorScreenMode());
		}
		Screen->SetSpectatorScreenTexture(RenderTarget);
		Screen->SetSpectatorScreenMode(ESpectatorScreenMode::Texture);
		bOnSpectatorScreen = true;
	}
}

void UMRSpectatorComponent::StopCapture()
{
	if (bOnSpectatorScreen)
	{
		if (ISpectatorScreenController* Screen = FindSpectatorScreenController())
		{
			Screen->SetSpectatorScreenMode(static_cast<ESpectatorScreenMode>(PreviousScreenMode));
			Screen->SetSpectatorScreenTexture(nullptr);
		}
		bOnSpectatorScreen = false;
	}

	if (Capture)
	{
		Capture->DestroyComponent();
		Capture = nullptr;
	}
	RenderTarget = nullptr;   // left to garbage collection; the next start makes a new one at the current resolution
}

void UMRSpectatorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!Capture)
	{
		return;
	}
	Capture->FOVAngle = FieldOfView;

	if (Mode == EMRSpectatorMode::FirstPerson)
	{
		UpdateFirstPerson(DeltaTime);
	}
	else if (Mode == EMRSpectatorMode::Orbit)
	{
		UpdateOrbit(DeltaTime);
	}
}

void UMRSpectatorComponent::UpdateFirstPerson(float DeltaTime)
{
	FTransform Head;
	if (!MRHands::GetHeadTransform(GetWorld(), Head))
	{
		return;
	}

	// Roll dropped: a tilting horizon is what makes a mirrored headset view hard to watch.
	FRotator Level = Head.Rotator();
	Level.Roll = 0.0;

	if (!bFollowStarted)
	{
		Capture->SetWorldLocationAndRotation(Head.GetLocation(), Level);
		bFollowStarted = true;
		return;
	}

	// Exponential smoothing: the same calm at any frame rate.
	const float Alpha = 1.0f - FMath::Exp(-FollowSpeed * DeltaTime);
	const FVector Location = FMath::Lerp(Capture->GetComponentLocation(), Head.GetLocation(), static_cast<double>(Alpha));
	const FQuat Rotation = FQuat::Slerp(Capture->GetComponentQuat(), Level.Quaternion(), Alpha);
	Capture->SetWorldLocationAndRotation(Location, Rotation);
}

void UMRSpectatorComponent::UpdateOrbit(float DeltaTime)
{
	FVector Centre;
	double GroundZ = 0.0;
	if (!FindOrbitTarget(Centre, GroundZ))
	{
		Centre = FallbackOrbitCentre;
		GroundZ = FallbackOrbitCentre.Z - OrbitHeight;   // keeps the camera at the height the orbit started from
	}

	OrbitAngle = FMath::Fmod(OrbitAngle + OrbitDegreesPerSecond * DeltaTime, 360.0f);

	FVector Location = Centre + FRotator(0.0, OrbitAngle, 0.0).Vector() * OrbitDistance;
	Location.Z = GroundZ + OrbitHeight;
	Capture->SetWorldLocationAndRotation(Location, (Centre - Location).Rotation());
}

bool UMRSpectatorComponent::FindOrbitTarget(FVector& OutCentre, double& OutGroundZ) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	for (TActorIterator<AMRVehicleRoot> It(World); It; ++It)
	{
		FVector Origin;
		FVector Extent;
		// 차량은 별도로 생성해서 붙인 액터임. 실제 차량의 크기로 카메라 중심을 잡음.
		const AActor* Vehicle = It->Loader ? It->Loader->GetSpawnedVehicle() : nullptr;
		const AActor* Target = Vehicle ? Vehicle : *It;
		Target->GetActorBounds(/*bOnlyCollidingComponents*/ false, Origin, Extent, /*bIncludeFromChildActors*/ true);
		if (Extent.IsNearlyZero())
		{
			Origin = Target->GetActorLocation();
		}
		OutCentre = Origin;
		OutGroundZ = Origin.Z - Extent.Z;
		return true;
	}
	return false;
}

// ---- Tuning window rows ----

void UMRSpectatorComponent::RegisterTunables()
{
	UMRTuningSubsystem* Tuning = GetTuning();
	if (!Tuning)
	{
		return;
	}

	const FText Category = LOCTEXT("CatMonitor", "Monitor");
	auto Make = [this, &Category](FName Id, const FText& Label, EMRTunableKind Kind)
	{
		FMRTunable Tunable;
		Tunable.Id = Id;
		Tunable.Category = Category;
		Tunable.Label = Label;
		Tunable.Kind = Kind;
		Tunable.Owner = this;
		return Tunable;
	};

	// Sizes first: a saved mode starts the camera the moment its row registers.
	{
		FMRTunable T = Make("Spectator.FieldOfView", FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 40.0f; T.Max = 120.0f; T.Delta = 1.0f; T.Default = 90.0f; T.bPersist = true;
		T.Get = [this] { return FieldOfView; };
		T.Set = [this](float Value) { FieldOfView = Value; };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Spectator.FollowSpeed", FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 0.5f; T.Max = 20.0f; T.Delta = 0.1f; T.Default = 4.0f; T.bPersist = true;
		T.Get = [this] { return FollowSpeed; };
		T.Set = [this](float Value) { FollowSpeed = Value; };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Spectator.OrbitDistance", FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 150.0f; T.Max = 2000.0f; T.Delta = 10.0f; T.Default = 600.0f; T.bPersist = true;
		T.Get = [this] { return OrbitDistance; };
		T.Set = [this](float Value) { OrbitDistance = Value; };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Spectator.OrbitSpeed", FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = -45.0f; T.Max = 45.0f; T.Delta = 0.5f; T.Default = 8.0f; T.bPersist = true;
		T.Get = [this] { return OrbitDegreesPerSecond; };
		T.Set = [this](float Value) { OrbitDegreesPerSecond = Value; };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Spectator.Mode", FText::GetEmpty(), EMRTunableKind::Choice);
		T.Options = { LOCTEXT("ModeOff", "Headset mirror"), LOCTEXT("ModeFirstPerson", "Wearer's view, smoothed"), LOCTEXT("ModeOrbit", "Orbit the vehicle") };
		T.Default = 0.0f; T.bPersist = true;
		T.Get = [this] { return static_cast<float>(Mode); };
		T.Set = [this](float Value) { SetMode(static_cast<EMRSpectatorMode>(FMath::Clamp(FMath::RoundToInt(Value), 0, 2))); };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Spectator.Output", FText::GetEmpty(), EMRTunableKind::Readout);
		T.Text = [this] { return DescribeOutput(); };
		Tuning->Register(MoveTemp(T));
	}
}

FText UMRSpectatorComponent::DescribeOutput() const
{
	if (Mode == EMRSpectatorMode::Off || !RenderTarget)
	{
		return LOCTEXT("OutputMirror", "Headset mirror");
	}
	if (bOnSpectatorScreen)
	{
		return FText::FromString(FString::Printf(TEXT("Spectator camera, %d × %d"), RenderTarget->SizeX, RenderTarget->SizeY));
	}
	return LOCTEXT("OutputNoScreen", "rendering, but no headset spectator screen to show it on");
}

#undef LOCTEXT_NAMESPACE
