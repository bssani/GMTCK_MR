#include "XRSeatsComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "Net/UnrealNetwork.h"
#include "XRHandSource.h"
#include "XRSeat.h"

UXRSeatsComponent::UXRSeatsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

void UXRSeatsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UXRSeatsComponent, Wanted, COND_OwnerOnly);
}

void UXRSeatsComponent::BeginPlay()
{
	Super::BeginPlay();
	// Pawn first, then the hands on it
	if (auto* Hands = GetOwner()->FindComponentByInterface(UXRHandSource::StaticClass())) { Hands->AddTickPrerequisiteComponent(this); }
}

void UXRSeatsComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Cancel();
	Super::EndPlay(Reason);
}

void UXRSeatsComponent::Cancel()
{
	if (!IsMoving()) { return; }
	bMoving = false;
	SetHandsAway(false);
	FadeIn();
}

bool UXRSeatsComponent::IsLocal() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && (GetNetMode() == NM_Standalone || Pawn->IsLocallyControlled());
}

UXRSeatsComponent* UXRSeatsComponent::FindLocal(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) { return nullptr; }
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		if (Player && Player->IsLocalController() && Player->GetPawn()) { return Player->GetPawn()->FindComponentByClass<UXRSeatsComponent>(); }
	}
	return nullptr;
}

bool UXRSeatsComponent::MoveToNumber(int32 Number) { return MoveTo(AXRSeat::Find(GetWorld(), Number)); }

bool UXRSeatsComponent::MoveTo(AXRSeat* To)
{
	if (!IsValid(To) || GetNetMode() == NM_Client || !IsLocal() || IsMoving()) { return false; }
	if (!Seat) { Seat = AXRSeat::FindStart(GetWorld()); }
	if (To == Seat) { return false; }
	Wanted = To;
	Begin(To);
	return true;
}

void UXRSeatsComponent::PawnWasPlaced()
{
	Seat = AXRSeat::FindStart(GetWorld());
	bPlaced = true;
}

void UXRSeatsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsLocal())
	{
		Cancel(); // The person has just gone to another Pawn
		// Host's side of a viewer: the operator's seat goes to everybody, also to who joins later
		if (GetOwner()->HasAuthority()) { if (const auto* Operator = FindLocal(this)) { Wanted = Operator->Wanted; } }
		return;
	}
	if (IsMoving()) { Advance(DeltaTime); }
	if (!Seat) { Seat = AXRSeat::FindStart(GetWorld()); }
	if (!Seat) { return; }
	if (!IsMoving() && IsValid(Wanted) && Wanted != Seat) { Begin(Wanted); }
	PlaceWhenWorn(DeltaTime);
}

// ── Moving ──

void UXRSeatsComponent::FadeOut()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const auto* Player = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	// A monitor that shows a fixed camera stays as it is
	if (!Player || !Player->PlayerCameraManager || !Cast<APawn>(Player->GetViewTarget())) { return; }
	Dark = Player->PlayerCameraManager;
	Dark->StartCameraFade(0, 1, FadeSeconds, FLinearColor::Black, false, true);
}

void UXRSeatsComponent::FadeIn()
{
	if (Dark.IsValid()) { Dark->StartCameraFade(1, 0, FadeSeconds, FLinearColor::Black); }
	Dark.Reset();
}

void UXRSeatsComponent::SetHandsAway(bool bAway) const
{
	if (auto* Hands = Cast<IXRHandSource>(GetOwner()->FindComponentByInterface(UXRHandSource::StaticClass()))) { Hands->SetAway(bAway); }
}

void UXRSeatsComponent::Begin(AXRSeat* To)
{
	Goal = To;
	bMoving = true;
	bArrived = false;
	Elapsed = 0;
	BlackFrames = 0;
	SetHandsAway(true);
	FadeOut();
}

void UXRSeatsComponent::Advance(float DeltaSeconds)
{
	Elapsed += DeltaSeconds;
	// ── 1) Black: move ──
	if (!bArrived)
	{
		if (Elapsed < FadeSeconds) { return; }
		if (IsValid(Goal) && IsValid(Seat))
		{
			const FTransform Pawn(GetOwner()->GetActorQuat(), GetOwner()->GetActorLocation());
			const FTransform Moved = Pawn.GetRelativeTransform(Seat->GetEyes()) * Goal->GetEyes();
			GetOwner()->SetActorLocationAndRotation(Moved.GetLocation(), Moved.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
			Seat = Goal;
			OnSeatChanged.Broadcast(Seat);
		}
		bArrived = true;
		Elapsed = 0;
		return;
	}
	// ── 2) Stay black for some frames: tracked poses still come from the old place right after the move ──
	if (BlackFrames >= 0)
	{
		if (++BlackFrames < 3 || Elapsed < BlackSeconds) { return; }
		BlackFrames = -1;
		Elapsed = 0;
		FadeIn();
		return;
	}
	// ── 3) Hands work again when everything can be seen ──
	if (Elapsed < FadeSeconds) { return; }
	bMoving = false;
	SetHandsAway(false);
}

// ── First place ──

void UXRSeatsComponent::PlaceWhenWorn(float DeltaSeconds)
{
	if (bPlaced || !bPlaceEyes) { return; }
	if (UHeadMountedDisplayFunctionLibrary::IsHeadMountedDisplayEnabled())
	{
		// Camera stays at 0 until the headset is tracked
		const auto* Camera = GetOwner()->FindComponentByClass<UCameraComponent>();
		WornSeconds = Camera && !Camera->GetRelativeLocation().IsNearlyZero(1) ? WornSeconds + DeltaSeconds : 0;
		if (WornSeconds <= 1) { return; }
	}
	Recenter();
}

void UXRSeatsComponent::Recenter()
{
	if (!Seat) { Seat = AXRSeat::FindStart(GetWorld()); }
	const auto* Camera = GetOwner()->FindComponentByClass<UCameraComponent>();
	if (!bPlaceEyes || !IsLocal() || !Seat || !Camera) { return; }
	bPlaced = true;
	FTransform Eyes = Seat->GetEyes();
	if (GetNetMode() == NM_Client) { Eyes.AddToTranslation(Eyes.TransformVectorNoScale(ViewerOffset)); }
	const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Eyes.Rotator().Yaw - Camera->GetComponentRotation().Yaw));
	const FVector FromEyes = GetOwner()->GetActorLocation() - Camera->GetComponentLocation();
	GetOwner()->SetActorLocationAndRotation(Eyes.GetLocation() + Turn.RotateVector(FromEyes), Turn * GetOwner()->GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics);
}
