#include "XRPart.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Logging/MessageLog.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/UObjectToken.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ObjectSaveContext.h"
#include "XRGrabHold.h"
#include "XRPartGuide.h"
#include "XRPartSound.h"
#include "XRShownName.h"

DEFINE_LOG_CATEGORY_STATIC(LogXRPart, Log, All);

AXRPart::AXRPart()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false); // Every PC has the same level; only the state is sent
	SetNetUpdateFrequency(60);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Axis = CreateDefaultSubobject<USceneComponent>(TEXT("Axis"));
	Axis->SetupAttachment(RootComponent);
	Mover = CreateDefaultSubobject<USceneComponent>(TEXT("Mover"));
	Mover->SetupAttachment(Axis);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Mover);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SoundAttenuation = FXRPartSound::DefaultAttenuation();
#if WITH_EDITORONLY_DATA
	AxisArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("AxisArrow"));
	if (AxisArrow)
	{
		AxisArrow->SetupAttachment(Axis);
		AxisArrow->SetRelativeRotation(FRotator(90, 0, 0)); // Arrow +X onto axis +Z
		AxisArrow->ArrowSize = 0.4f;
		AxisArrow->ArrowColor = FColor::Yellow;
	}
	Guide = CreateEditorOnlyDefaultSubobject<UXRGuideComponent>(TEXT("Guide"));
	if (Guide) { Guide->SetupAttachment(Axis); }
#endif
}

void AXRPart::PlaySound(USoundBase* Sound, const USceneComponent& At) const { FXRPartSound::Play(*this, Sound, At.GetComponentLocation(), SoundVolume, SoundAttenuation); }

FText AXRPart::GetShownName() const { return XRShownName::Get(*this, ShownName, SavedLabel); }

bool AXRPart::IsInUse() const
{
	FXRPartState State;
	WriteState(State);
	return State.Touched || State.Held;
}

FTransform AXRPart::GetAxisSpace() const { return FTransform(Axis->GetComponentQuat(), Axis->GetComponentLocation()); }

void AXRPart::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	if (IsEditorView()) { RebuildGuide(); return; }
#endif
	Configure();
	ApplyPose();
}

void AXRPart::BeginPlay()
{
	Super::BeginPlay();
	Configure();
	ApplyPose();
	// Actors placed under the part in the Outliner hang on its root: let them ride on what moves (handle, button, mirror on a door)
	TArray<AActor*> Riders;
	GetAttachedActors(Riders);
	for (AActor* Rider : Riders)
	{
		if (Rider->GetRootComponent()->GetAttachParent() == RootComponent) { Rider->AttachToComponent(Mover, FAttachmentTransformRules::KeepWorldTransform); }
	}
#if WITH_EDITOR
	ClearGhosts();
	TArray<FString> Found;
	FindProblems(Found);
	for (const FString& Problem : Found) { UE_LOG(LogXRPart, Warning, TEXT("%s: %s"), *GetName(), *Problem); }
#endif
	if (auto* Targets = GetWorld()->GetSubsystem<UXRHandTargetSubsystem>()) { Targets->Register(this); }
}

void AXRPart::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Targets = GetWorld()->GetSubsystem<UXRHandTargetSubsystem>()) { Targets->Unregister(this); }
	Super::EndPlay(Reason);
}

void AXRPart::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Not when it arrives: that can be before the listeners' BeginPlay
	if (!IsViewer() || !NetState.bSet) { return; }
	const bool bFirst = !bStateShown;
	bStateShown = true;
	ShowState(NetState, DeltaSeconds, bFirst);
}

void AXRPart::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);
	// Riders attach to Mover on every PC by themselves; the sent offset is rounded
	DOREPLIFETIME_ACTIVE_OVERRIDE_FAST(AActor, AttachmentReplication, false);
	NetState = FXRPartState();
	NetState.bSet = true;
	WriteState(NetState);
}

void AXRPart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXRPart, NetState);
}

#if WITH_EDITOR
namespace
{
	constexpr int32 MaxGhostMeshes = 40; // A door may carry many meshes

	void MeshesUnder(const USceneComponent& Mover, TArray<UStaticMeshComponent*>& Out)
	{
		TArray<USceneComponent*> Children;
		Mover.GetChildrenComponents(true, Children); // Attached actors too
		for (USceneComponent* Child : Children)
		{
			auto* Item = Cast<UStaticMeshComponent>(Child);
			if (Item && Item->GetStaticMesh() && !Item->IsA<UXRGhostComponent>() && !Item->IsVisualizationComponent()) { Out.Add(Item); }
		}
	}
}

bool AXRPart::IsEditorView() const
{
	const UWorld* World = GetWorld();
	return World && !World->IsGameWorld() && !IsTemplate();
}

void AXRPart::ShowEditorPose()
{
	Configure();
	if (bPreview) { ApplyPreview(); }
	ApplyPose();
}

void AXRPart::RebuildGuide()
{
	TArray<UBoxComponent*> Boxes;
	GetGuideBoxes(Boxes);
	for (UBoxComponent* Box : Boxes)
	{
		Box->TransformUpdated.RemoveAll(this);
		Box->TransformUpdated.AddUObject(this, &AXRPart::BoxMoved);
	}
	RefreshGuide();
	MakeGhosts();
}

void AXRPart::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	// Opening a saved level runs no construction
	if (IsEditorView() && Guide && Guide->GetLines().IsEmpty()) { RebuildGuide(); }
}

void AXRPart::RefreshGuide()
{
	if (bRefreshing) { return; }
	TGuardValue<bool> Guard(bRefreshing, true);
	ShowEditorPose();
	Problems.Reset();
	FindProblems(Problems);
	if (!Guide) { return; }
	FXRGuideLines Out;
	DescribeGuide(Out);
	if (!Problems.IsEmpty())
	{
		// Red cross on the axis: see Setup > Problems
		for (const FVector& D : {FVector(1, 1, 1), FVector(-1, 1, 1), FVector(1, -1, 1), FVector(1, 1, -1)}) { Out.Line(D * -3, D * 3, FColor::Red, 0.4f); }
	}
	Guide->SetLines(MoveTemp(Out.Lines));
}

void AXRPart::BoxMoved(USceneComponent*, EUpdateTransformFlags, ETeleportType)
{
	if (!bRefreshing && !IsRunningUserConstructionScript() && IsEditorView()) { RefreshGuide(); }
}

void AXRPart::ClearGhosts()
{
	for (UXRGhostComponent* Ghost : Ghosts) { if (IsValid(Ghost)) { Ghost->DestroyComponent(); } }
	Ghosts.Reset();
}

void AXRPart::MakeGhosts()
{
	ClearGhosts();
	TArray<FTransform> Poses;
	GetGhostPoses(Poses);
	TArray<UStaticMeshComponent*> Meshes;
	MeshesUnder(*Mover, Meshes);
	if (Meshes.Num() * Poses.Num() > MaxGhostMeshes) { return; }
	auto* Material = Poses.IsEmpty() || Meshes.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/XRVehicle/M_Ghost.M_Ghost"));
	if (!Material) { return; }
	for (int32 P = 0; P < Poses.Num(); ++P)
	{
		auto* Tint = UMaterialInstanceDynamic::Create(Material, this);
		Tint->SetVectorParameterValue(TEXT("Color"), P == 0 ? FLinearColor(0.1f, 0.4f, 1) : FLinearColor(1, 0.45f, 0.05f));
		for (UStaticMeshComponent* Source : Meshes)
		{
			auto* Ghost = NewObject<UXRGhostComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
			Ghost->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			Ghost->SetIsVisualizationComponent(true);
			Ghost->SetStaticMesh(Source->GetStaticMesh());
			for (int32 M = 0; M < Source->GetNumMaterials(); ++M) { Ghost->SetMaterial(M, Tint); }
			Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Ghost->SetCastShadow(false);
			Ghost->SetHiddenInGame(true);
			Ghost->SetupAttachment(Axis);
			Ghost->SetRelativeTransform(Source->GetComponentTransform().GetRelativeTransform(Mover->GetComponentTransform()) * Poses[P]);
			Ghost->RegisterComponent();
			Ghosts.Add(Ghost);
		}
	}
}

FTransform AXRPart::BoxInAxisSpace(const UBoxComponent& Box) const
{
	return FTransform(Box.GetComponentQuat(), Box.GetComponentLocation()).GetRelativeTransform(GetAxisSpace());
}

void AXRPart::DescribeGrab(FXRGuideLines& Out, const UBoxComponent& Box, const FXRGrabRule& Rule, FVector Fingers) const
{
	const FTransform Pose = BoxInAxisSpace(Box);
	const FVector Half = Box.GetScaledBoxExtent().GetAbs();
	Out.Box(Pose, Half + FVector(Rule.ReachCm), FColor::Cyan);
	if (!Rule.bPinch && !Rule.bPalm) { return; }
	// Hand closes over the thinner side, back of the hand up
	if (Fingers.IsNearlyZero()) { Fingers = -Pose.GetRotation().GetAxisY(); }
	const FVector Local = Pose.GetRotation().UnrotateVector(Fingers).GetAbs();
	const int32 Along = Local.Y >= Local.GetMax() - 0.01 ? 1 : Local.X > Local.Z ? 0 : 2;
	const int32 A = Along == 0 ? 1 : 0, B = Along == 2 ? 1 : 2; // Sides across the fingers
	FVector Side = FVector::ZeroVector;
	Side[Half[A] < Half[B] ? A : B] = 1;
	FVector Back = Pose.GetRotation().RotateVector(Side);
	const FVector Up = GetAxisSpace().InverseTransformVectorNoScale(FVector::UpVector);
	const FVector UpAcross = Up - Fingers * FVector::DotProduct(Up, Fingers);
	// Round part has no thinner side: hand upright, whatever the part's angle
	if (FMath::Min(Half[A], Half[B]) > FMath::Max(Half[A], Half[B]) * 0.8 && UpAcross.Size() > 0.1) { Back = UpAcross; }
	else if (FVector::DotProduct(Back, Up) < -0.01) { Back *= -1; }
	Out.Hand(FTransform(FRotationMatrix::MakeFromXZ(Fingers, Back).ToQuat(), Pose.GetLocation()), Rule.bPinch, FColor(255, 170, 120));
}

void AXRPart::FindProblems(TArray<FString>& Out) const
{
	TArray<UStaticMeshComponent*> Meshes;
	MeshesUnder(*Mover, Meshes);
	if (Meshes.IsEmpty()) { Out.Add(TEXT("No mesh under Mover")); }
	if (Mover->Mobility != EComponentMobility::Movable) { Out.Add(TEXT("Mover must be Movable")); }
	if (Mover->GetAttachParent() != Axis) { Out.Add(TEXT("Mover must stay under Axis")); }
	const FVector Scale = Axis->GetComponentScale().GetAbs();
	if (!FMath::IsNearlyEqual(Scale.X, Scale.Y, 0.01) || !FMath::IsNearlyEqual(Scale.X, Scale.Z, 0.01)) { Out.Add(TEXT("Scale of the part and Axis must be the same in X, Y and Z")); }
}

void AXRPart::CheckForErrors()
{
	Super::CheckForErrors();
	TArray<FString> Found;
	FindProblems(Found);
	for (const FString& Problem : Found)
	{
		FMessageLog("MapCheck").Warning()->AddToken(FUObjectToken::Create(this))->AddToken(FTextToken::Create(FText::FromString(Problem)));
	}
}

void AXRPart::PreSave(FObjectPreSaveContext Context)
{
	// Preview pose must not end up in the level
	if (bPreview && IsEditorView()) { bPreview = false; RefreshGuide(); }
	XRShownName::Save(*this, SavedLabel);
	Super::PreSave(Context);
}
#endif
