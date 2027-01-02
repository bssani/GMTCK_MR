// Copyright GMTCK CX.
#include "MRAmbientLightComponent.h"

#include "Components/LightComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MRInfotainmentSubsystem.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRAmbientLight, Log, All);

UMRAmbientLightComponent::UMRAmbientLightComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// 쿠킹에 들어가게 직접 참조함.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Found(TEXT("/MRBase/Core/Materials/M_MRUnlitColor.M_MRUnlitColor"));
	StripMaterial = Found.Object;
}

void UMRAmbientLightComponent::BeginPlay()
{
	Super::BeginPlay();
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	Infotainment = Game ? Game->GetSubsystem<UMRInfotainmentSubsystem>() : nullptr;
	if (!Infotainment) { return; }

	Strip = StripMaterial ? UMaterialInstanceDynamic::Create(StripMaterial, this) : nullptr;
	int32 StripCount = 0;
	TInlineComponentArray<USceneComponent*> Parts;
	GetOwner()->GetComponents(Parts, true);
	for (USceneComponent* Part : Parts)
	{
		if (!Part->ComponentHasTag(PartTag)) { continue; }
		if (ULightComponent* Light = Cast<ULightComponent>(Part))
		{
			if (Light->Mobility == EComponentMobility::Static) { UE_LOG(LogMRAmbientLight, Warning, TEXT("%s is Static and cannot change. Set its Mobility to Movable"), *Light->GetName()); continue; }
			Lamps.Add(Light);
		}
		else if (UMeshComponent* Mesh = Cast<UMeshComponent>(Part); Mesh && Strip)
		{
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot) { Mesh->SetMaterial(Slot, Strip); }
			++StripCount;
		}
	}
	if (Lamps.IsEmpty() && StripCount == 0) { UE_LOG(LogMRAmbientLight, Warning, TEXT("%s has no light or mesh with the component tag %s"), *GetOwner()->GetName(), *PartTag.ToString()); }

	Infotainment->OnAmbientLightChanged.AddUObject(this, &UMRAmbientLightComponent::Apply);
	Infotainment->Open();
	// 차를 바꿔도 고른 색이 이어짐.
	Apply();
}

void UMRAmbientLightComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Infotainment) { Infotainment->OnAmbientLightChanged.RemoveAll(this); }
	Super::EndPlay(Reason);
}

void UMRAmbientLightComponent::Apply()
{
	const FMRAmbientLight State = Infotainment->GetAmbientLight();
	// 밝기를 색에 곱함. Intensity는 EV에서는 로그 값이고 IES 밝기를 쓰면 무시되어, 바꿔도 안 꺼지는 조명이 있음.
	const FLinearColor Color = FLinearColor(State.Color) * (State.bOn ? State.Brightness / 100.f : 0.f);
	for (const TWeakObjectPtr<ULightComponent>& Lamp : Lamps)
	{
		if (ULightComponent* Light = Lamp.Get()) { Light->SetLightColor(Color); }
	}
	if (Strip)
	{
		FLinearColor Glow = Color * StripGlow;
		Glow.A = 1.f;
		Strip->SetVectorParameterValue(TEXT("Color"), Glow);
	}
}
