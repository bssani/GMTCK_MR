// Copyright GMTCK CX.

#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "MRMarkerProfile.h"
#include "MRPlacementComponent.h"
#include "MRErgonomicsComponent.h"

#include "Components/SceneComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "MRSubsystem.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRVehicle, Log, All);

namespace
{
	bool IsOwnedVehicleActor(const AActor* Actor, const AActor* Vehicle)
	{
		if (Actor == Vehicle) { return true; }
		TSet<const AActor*> Seen;
		TArray<const AActor*> Pending { Actor->GetOwner(), Actor->GetParentActor() };
		while (!Pending.IsEmpty())
		{
			const AActor* Next = Pending.Pop(EAllowShrinking::No);
			if (!Next || Seen.Contains(Next)) { continue; }
			if (Next == Vehicle) { return true; }
			Seen.Add(Next);
			Pending.Add(Next->GetOwner());
			Pending.Add(Next->GetParentActor());
		}
		return false;
	}

	TArray<AActor*> GetOwnedVehicleActors(AActor* Vehicle)
	{
		TArray<AActor*> Actors;
		if (!Vehicle || !Vehicle->GetWorld()) { return Actors; }
		if (IsValid(Vehicle)) { Actors.Add(Vehicle); }
		for (TActorIterator<AActor> It(Vehicle->GetWorld()); It; ++It)
		{
			if (*It != Vehicle && IsValid(*It) && IsOwnedVehicleActor(*It, Vehicle)) { Actors.Add(*It); }
		}
		return Actors;
	}

	void DestroyOwnedVehicle(AActor* Vehicle)
	{
		// 외부에서 붙인 액터는 소유하지 않으므로 보존함.
		TArray<AActor*> Actors = GetOwnedVehicleActors(Vehicle);
		for (AActor* Actor : Actors)
		{
			TArray<AActor*> Attached;
			Actor->GetAttachedActors(Attached, true, false);
			for (AActor* Child : Attached)
			{
				if (IsValid(Child) && !IsOwnedVehicleActor(Child, Vehicle)) { Child->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform); }
			}
			Actor->SetActorHiddenInGame(true);
			Actor->SetActorEnableCollision(false);
			Actor->SetActorTickEnabled(false);
		}
		for (int32 Index = Actors.Num() - 1; Index >= 0; --Index)
		{
			if (IsValid(Actors[Index])) { Actors[Index]->Destroy(); }
		}
	}

	struct FVehicleActivity
	{
		TWeakObjectPtr<AActor> Actor;
		bool bHidden;
		bool bCollision;
		bool bTick;
	};

	struct FVehicleComponentActivity
	{
		TWeakObjectPtr<UActorComponent> Component;
		bool bTick;
	};

	FVehicleActivity CaptureActivity(AActor* Actor)
	{
		return {Actor, Actor->IsHidden(), Actor->GetActorEnableCollision(), Actor->IsActorTickEnabled()};
	}

	void SetVehicleActivity(const FVehicleActivity& State, bool bActive)
	{
		if (AActor* Actor = State.Actor.Get())
		{
			Actor->SetActorHiddenInGame(!bActive || State.bHidden);
			Actor->SetActorEnableCollision(bActive && State.bCollision);
			Actor->SetActorTickEnabled(bActive && State.bTick);
		}
	}

	bool IsUsableVehicleTransform(const FTransform& Transform)
	{
		const FVector Scale = Transform.GetScale3D();
		return Transform.IsValid() && FMath::Abs(Scale.X) > SMALL_NUMBER && FMath::Abs(Scale.Y) > SMALL_NUMBER && FMath::Abs(Scale.Z) > SMALL_NUMBER;
	}
}

UMRVehicleLoaderComponent::UMRVehicleLoaderComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UMRVehicleLoaderComponent::BeginPlay()
{
	Super::BeginPlay();

	if (const UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			Subsystem = GI->GetSubsystem<UMRSubsystem>();
		}
	}
	if (Subsystem)
	{
		Subsystem->OnViewerAction.AddDynamic(this, &UMRVehicleLoaderComponent::HandleViewerAction);
	}

	if (bLoadOnBeginPlay && Profile)
	{
		LoadVehicle(Profile);
	}
}

void UMRVehicleLoaderComponent::HandleViewerAction(EMRViewerAction Action)
{
	switch (Action)
	{
	case EMRViewerAction::NextVehicle:     NextVehicle();     break;
	case EMRViewerAction::PreviousVehicle: PreviousVehicle(); break;
	default: break;
	}
}

void UMRVehicleLoaderComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Subsystem)
	{
		Subsystem->OnViewerAction.RemoveDynamic(this, &UMRVehicleLoaderComponent::HandleViewerAction);
	}
	UnloadVehicle();
	Super::EndPlay(Reason);
}

USceneComponent* UMRVehicleLoaderComponent::ResolveAttachTarget()
{
	if (AttachTarget)
	{
		return AttachTarget;
	}
	// VehicleRoot의 루트가 보정 기준 앵커임.
	return GetOwner() ? GetOwner()->GetRootComponent() : nullptr;
}

void UMRVehicleLoaderComponent::LoadVehicle(UMRVehicleProfile* NewProfile)
{
	TryLoadVehicle(NewProfile);
}

bool UMRVehicleLoaderComponent::Fail(const FString& Reason)
{
	LastFailureReason = Reason;
	UE_LOG(LogMRVehicle, Warning, TEXT("%s"), *Reason);
	return false;
}

bool UMRVehicleLoaderComponent::TryLoadVehicle(UMRVehicleProfile* NewProfile)
{
	if (!IsValid(NewProfile))
	{
		return Fail(TEXT("No vehicle profile supplied."));
	}

	UClass* VehicleClass = NewProfile->VehicleActor.LoadSynchronous();
	if (!VehicleClass || !VehicleClass->IsChildOf(AActor::StaticClass()) || VehicleClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return Fail(FString::Printf(TEXT("Vehicle profile '%s' has no loadable vehicle actor."), *NewProfile->GetName()));
	}

	if (!IsUsableVehicleTransform(NewProfile->VehicleRootOffset))
	{
		return Fail(TEXT("Vehicle root offset must be finite with normalized rotation and nonzero scale."));
	}

	USceneComponent* Target = ResolveAttachTarget();
	UWorld* World = GetWorld();
	if (!IsValid(Target) || !World || !IsUsableVehicleTransform(Target->GetComponentTransform()))
	{
		return Fail(TEXT("Vehicle world or anchor is unavailable."));
	}

	const FTransform CandidateTransform = NewProfile->VehicleRootOffset * Target->GetComponentTransform();
	if (!IsUsableVehicleTransform(CandidateTransform)) { return Fail(TEXT("Vehicle offset and anchor produce an invalid transform.")); }
	AActor* Candidate = World->SpawnActorDeferred<AActor>(VehicleClass, CandidateTransform, GetOwner(), nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Candidate)) { return Fail(TEXT("Vehicle candidate could not be spawned.")); }

	// 동기 생성이 끝난 실제 설정을 캡처함. 준비와 교체 사이에는 프레임을 넘기지 않음.
	Candidate->FinishSpawning(CandidateTransform);
	if (!IsValid(Candidate))
	{
		DestroyOwnedVehicle(Candidate);
		return Fail(TEXT("Vehicle candidate was destroyed during construction."));
	}

	TArray<FVehicleActivity> Activity;
	TArray<FVehicleComponentActivity> ComponentActivity;
	for (AActor* Actor : GetOwnedVehicleActors(Candidate))
	{
		const FVehicleActivity State = CaptureActivity(Actor);
		Activity.Add(State);
		SetVehicleActivity(State, false);
		TArray<UActorComponent*> Components;
		Actor->GetComponents(Components);
		for (UActorComponent* Component : Components)
		{
			ComponentActivity.Add({Component, Component->IsComponentTickEnabled()});
			Component->SetComponentTickEnabled(false);
		}
	}

	if (!Candidate->GetRootComponent() || !Candidate->AttachToComponent(Target, FAttachmentTransformRules::KeepWorldTransform))
	{
		DestroyOwnedVehicle(Candidate);
		return Fail(TEXT("Vehicle candidate has no attachable root component."));
	}
	Candidate->SetActorRelativeTransform(NewProfile->VehicleRootOffset);
	for (const FVehicleActivity& State : Activity)
	{
		AActor* Actor = State.Actor.Get();
		if (!IsValid(Actor) || !IsUsableVehicleTransform(Actor->GetActorTransform()))
		{
			DestroyOwnedVehicle(Candidate);
			return Fail(TEXT("Vehicle contains an invalid actor transform."));
		}
		TArray<USceneComponent*> Scenes;
		Actor->GetComponents(Scenes);
		for (USceneComponent* Scene : Scenes)
		{
			if (!IsUsableVehicleTransform(Scene->GetRelativeTransform()))
			{
				DestroyOwnedVehicle(Candidate);
				return Fail(TEXT("Vehicle contains an invalid component transform."));
			}
		}
	}

	// 새 차량 준비 후 기존 차량과 선택 상태 교체함.
	UnloadVehicle();
	SpawnedVehicle = Candidate;
	Profile = NewProfile;
	for (const FVehicleActivity& State : Activity) { SetVehicleActivity(State, true); }
	for (const FVehicleComponentActivity& State : ComponentActivity)
	{
		if (UActorComponent* Component = State.Component.Get()) { Component->SetComponentTickEnabled(State.bTick); }
	}

	SyncMarkerProfile();
	SyncVehicleIndex();

	// 차량 교체 시 착좌 프로필과 순번도 갱신함.

	if (AActor* Owner = GetOwner())
	{
		if (UMRErgonomicsComponent* Ergonomics = Owner->FindComponentByClass<UMRErgonomicsComponent>())
		{
			Ergonomics->RefreshForNewVehicle();
		}
	}

	LastFailureReason.Reset();
	ReportStatus();
	OnVehicleLoaded.Broadcast(Profile);
	return true;
}

void UMRVehicleLoaderComponent::UnloadVehicle()
{
	if (SpawnedVehicle)
	{
		DestroyOwnedVehicle(SpawnedVehicle);
		SpawnedVehicle = nullptr;
	}
	ReportStatus();
}

void UMRVehicleLoaderComponent::SyncMarkerProfile()
{
	// 차량의 마커 프로필로 전환함.
	if (AActor* Owner = GetOwner())
	{
		if (UMRPlacementComponent* Placement = Owner->FindComponentByClass<UMRPlacementComponent>())
		{
			// Setter로 이전 원본 복원과 새 보정 파일 적용을 함께 처리함.

			Placement->SetMarkerProfile(Profile->MarkerProfile.LoadSynchronous(), true);
		}
	}
}

void UMRVehicleLoaderComponent::SyncVehicleIndex()
{
	if (!Catalog || !Profile)
	{
		return;
	}

	// 로드 전 카탈로그 항목도 찾을 수 있게 경로로 비교함.
	const FSoftObjectPath Wanted(Profile);
	const int32 Found = Catalog->Vehicles.IndexOfByPredicate(
		[&Wanted](const TSoftObjectPtr<UMRVehicleProfile>& Entry) { return Entry.ToSoftObjectPath() == Wanted; });

	if (Found != INDEX_NONE)
	{
		VehicleIndex = Found;
	}
}

void UMRVehicleLoaderComponent::ReportStatus()
{
	if (!Subsystem)
	{
		return;
	}

	Subsystem->ReportVehicleStatus(IsValid(SpawnedVehicle) && Profile ? Profile->DisplayName : FText::GetEmpty(), IsValid(SpawnedVehicle) ? VehicleIndex : INDEX_NONE,
		Catalog ? Catalog->Vehicles.Num() : 0);
}

bool UMRVehicleLoaderComponent::SelectVehicle(int32 Index)
{
	if (!Catalog || !Catalog->Vehicles.IsValidIndex(Index))
	{
		return Fail(TEXT("Vehicle catalog index is invalid."));
	}
	UMRVehicleProfile* Selected = Catalog->Vehicles[Index].LoadSynchronous();
	if (!Selected) { return Fail(TEXT("Vehicle catalog profile cannot be loaded.")); }
	if (!TryLoadVehicle(Selected)) { return false; }
	VehicleIndex = Index;
	ReportStatus();
	return true;
}

// 차량 순환

// 목록 끝에서는 처음 항목으로 돌아감.

void UMRVehicleLoaderComponent::CycleVehicle(int32 Step)
{
	if (!Catalog || Catalog->Vehicles.Num() == 0)
	{
		return;
	}

	const int32 Count = Catalog->Vehicles.Num();
	const int32 NextIndex = ((VehicleIndex + Step) % Count + Count) % Count;

	SelectVehicle(NextIndex);
}

void UMRVehicleLoaderComponent::NextVehicle() { CycleVehicle(1); }
void UMRVehicleLoaderComponent::PreviousVehicle() { CycleVehicle(-1); }
