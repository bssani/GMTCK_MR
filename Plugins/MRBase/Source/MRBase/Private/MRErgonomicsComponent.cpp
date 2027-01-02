// Copyright GMTCK CX.

#include "MRErgonomicsComponent.h"
#include "MRErgonomicsProfile.h"
#include "MRSubsystem.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "MRPlacementComponent.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRErgo, Log, All);

UMRErgonomicsComponent::UMRErgonomicsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UMRSubsystem* UMRErgonomicsComponent::GetMR() const
{
	if (const UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UMRSubsystem>();
		}
	}
	return nullptr;
}

void UMRErgonomicsComponent::BeginPlay()
{
	Super::BeginPlay();

	Subsystem = GetMR();
	if (Subsystem)
	{
		Subsystem->OnErgonomicsStepRequested.AddDynamic(this, &UMRErgonomicsComponent::HandleErgonomicsStep);
	}

	// The loader on the same actor may have loaded the vehicle before this ran, and its refresh call found no
	// subsystem to report to — the panel then showed "-" until the first press. Report now; it moves nothing.
	RefreshForNewVehicle();
}

void UMRErgonomicsComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Subsystem)
	{
		Subsystem->OnErgonomicsStepRequested.RemoveDynamic(this, &UMRErgonomicsComponent::HandleErgonomicsStep);
	}
	Super::EndPlay(Reason);
}

void UMRErgonomicsComponent::HandleErgonomicsStep(int32 Step)
{
	Cycle(Step);
}

UMRVehicleLoaderComponent* UMRErgonomicsComponent::GetLoader() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UMRVehicleLoaderComponent>() : nullptr;
}

UMRErgonomicsProfile* UMRErgonomicsComponent::ResolveProfile() const
{
	if (ProfileOverride)
	{
		return ProfileOverride;
	}
	// Otherwise take it from the loaded vehicle, so it swaps with the car.
	if (const UMRVehicleLoaderComponent* Loader = GetLoader())
	{
		if (Loader->Profile && !Loader->Profile->Ergonomics.IsNull())
		{
			return Loader->Profile->Ergonomics.LoadSynchronous();
		}
	}
	return nullptr;
}

FName UMRErgonomicsComponent::GetManikinName() const
{
	const UMRErgonomicsProfile* Profile = ResolveProfile();
	if (Profile && Profile->IsValidPosition(CurrentIndex))
	{
		return Profile->Positions[CurrentIndex].Name;
	}
	return NAME_None;
}

bool UMRErgonomicsComponent::ComputeEyeWorld(FTransform& OutEyeWorld) const
{
	const UMRErgonomicsProfile* Profile = ResolveProfile();
	const UMRVehicleLoaderComponent* Loader = GetLoader();
	if (!Profile || !Loader || !Profile->IsValidPosition(CurrentIndex))
	{
		return false;
	}

	const AActor* Vehicle = Loader->GetSpawnedVehicle();
	if (!Vehicle)
	{
		return false;   // the eye point is vehicle-local and means nothing without the vehicle
	}

	// childWorld = childLocal * parentWorld — the eye point is authored in the vehicle's own frame.
	OutEyeWorld = Profile->Positions[CurrentIndex].EyePoint * Vehicle->GetActorTransform();
	return true;
}

bool UMRErgonomicsComponent::GetPlayer(APawn*& OutPawn, UCameraComponent*& OutCamera) const
{
	OutPawn = nullptr;
	OutCamera = nullptr;

	const UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	OutPawn = PC ? PC->GetPawn() : nullptr;
	if (!OutPawn)
	{
		return false;
	}

	OutCamera = OutPawn->FindComponentByClass<UCameraComponent>();
	return OutCamera != nullptr;
}

void UMRErgonomicsComponent::MoveViewpointToEye(const FTransform& EyeWorld)
{
	APawn* Pawn = nullptr;
	UCameraComponent* Camera = nullptr;
	if (!GetPlayer(Pawn, Camera))
	{
		return;
	}

	// Seated recentre: first rotate the pawn about the head so the view faces vehicle-forward, then
	// slide it so the head lands on the eye point. Yaw only — the pawn must stay level under the HMD.
	const FVector  CamLoc     = Camera->GetComponentLocation();
	const float    CamYaw     = Camera->GetComponentRotation().Yaw;
	const float    DesiredYaw = EyeWorld.Rotator().Yaw;
	const float    DeltaYaw   = FMath::FindDeltaAngleDegrees(CamYaw, DesiredYaw);

	const FVector  PawnLoc = Pawn->GetActorLocation();
	const FRotator PawnRot = Pawn->GetActorRotation();
	const FVector  Rel     = FRotator(0.0f, DeltaYaw, 0.0f).RotateVector(PawnLoc - CamLoc);

	Pawn->SetActorLocationAndRotation(CamLoc + Rel, FRotator(PawnRot.Pitch, PawnRot.Yaw + DeltaYaw, PawnRot.Roll));

	// Camera moved with the rotation; close the remaining gap, height included.
	const FVector Offset = EyeWorld.GetLocation() - Camera->GetComponentLocation();
	Pawn->AddActorWorldOffset(Offset);
}

void UMRErgonomicsComponent::MoveVehicleToEye(const FTransform& EyeWorld)
{
	// With a real seat (marker-anchored) the eye point is already physical — moving the car would
	// fight both the calibration and the real seat, so leave it.
	UMRPlacementComponent* Placement =
		GetOwner() ? GetOwner()->FindComponentByClass<UMRPlacementComponent>() : nullptr;
	if (Placement && Placement->Mode == EMRPlacementMode::MarkerAnchor)
	{
		UE_LOG(LogMRErgo, Warning,
			TEXT("Ergonomics: vehicle is marker-anchored to a real seat; the eye point is physical. Not moving the car."));
		return;
	}

	APawn* Pawn = nullptr;
	UCameraComponent* Camera = nullptr;
	if (!GetPlayer(Pawn, Camera))
	{
		return;
	}

	USceneComponent* Anchor = GetOwner()->GetRootComponent();
	if (!Anchor)
	{
		return;
	}

	// Target: the user's real head, yaw only (keep the car level).
	const FTransform Head(FRotator(0.0f, Camera->GetComponentRotation().Yaw, 0.0f), Camera->GetComponentLocation());

	// Everything below the anchor (turntable, offset, eye-local) is baked into this relative transform,
	// so solving for the anchor moves the eye point to the head without disturbing that chain.
	//   EyeWorld = EyeRelAnchor * AnchorWorld   ->   AnchorNew = EyeRelAnchor^-1 * Head
	const FTransform EyeRelAnchor = EyeWorld.GetRelativeTransform(Anchor->GetComponentTransform());
	Anchor->SetWorldTransform(EyeRelAnchor.Inverse() * Head);

	// The anchor is calibration's transform to own (see AMRVehicleRoot). Having written it from the
	// outside, hand the new pose back — otherwise the next marker-offset nudge would snap the car to
	// wherever calibration last put it, undoing this snap.
	if (Placement)
	{
		Placement->RebaseToCurrentTransform();
	}
}

void UMRErgonomicsComponent::ApplyManikin(int32 Index)
{
	const UMRErgonomicsProfile* Profile = ResolveProfile();
	if (!Profile || !Profile->IsValidPosition(Index))
	{
		return;
	}
	CurrentIndex = Index;

	FTransform EyeWorld;
	if (ComputeEyeWorld(EyeWorld))
	{
		const bool bMR = Subsystem && Subsystem->IsMixedRealityOn();
		if (bMR)
		{
			MoveVehicleToEye(EyeWorld);
		}
		else
		{
			MoveViewpointToEye(EyeWorld);
		}
	}

	if (Subsystem)
	{
		Subsystem->ReportManikin(FText::FromName(Profile->Positions[CurrentIndex].Name), CurrentIndex, Profile->Positions.Num());
	}
}

void UMRErgonomicsComponent::Cycle(int32 Step)
{
	const UMRErgonomicsProfile* Profile = ResolveProfile();
	if (!Profile || Profile->Positions.Num() == 0)
	{
		return;
	}
	const int32 Count = Profile->Positions.Num();
	ApplyManikin(((CurrentIndex + Step) % Count + Count) % Count);
}

void UMRErgonomicsComponent::RefreshForNewVehicle()
{
	const UMRErgonomicsProfile* Profile = ResolveProfile();
	const int32 Count = Profile ? Profile->Positions.Num() : 0;

	CurrentIndex = (Count > 0) ? FMath::Clamp(CurrentIndex, 0, Count - 1) : 0;

	if (Subsystem)
	{
		const FText Name = (Count > 0) ? FText::FromName(Profile->Positions[CurrentIndex].Name) : FText::GetEmpty();
		Subsystem->ReportManikin(Name, CurrentIndex, Count);
	}
}

void UMRErgonomicsComponent::SetManikin(int32 Index)   { ApplyManikin(Index); }
void UMRErgonomicsComponent::NextManikin()             { Cycle(1); }
void UMRErgonomicsComponent::PreviousManikin()         { Cycle(-1); }
void UMRErgonomicsComponent::ReapplyCurrent()          { ApplyManikin(CurrentIndex); }
