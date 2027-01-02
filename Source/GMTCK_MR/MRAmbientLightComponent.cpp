// Copyright GMTCK CX.
#include "MRAmbientLightComponent.h"

#include "Components/LocalLightComponent.h"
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
			Lamps.Add({ Light, Light->Intensity });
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
	const FLinearColor Color(State.Color);
	const float Level = State.bOn ? State.Brightness / 100.f : 0.f;
	for (const FLamp& Lamp : Lamps)
	{
		if (ULightComponent* Light = Lamp.Light.Get())
		{
			Light->SetLightColor(Color);
			const ULocalLightComponent* Local = Cast<ULocalLightComponent>(Light);
			// EV는 로그 단위라 곱하면 안 되고, 0도 꺼진 값이 아님. -30 EV면 안 보임.
			const bool bExposure = Local && Local->IntensityUnits == ELightUnits::EV;
			Light->SetIntensity(bExposure ? Lamp.Intensity + FMath::Log2(FMath::Max(Level, 1.e-9f)) : Lamp.Intensity * Level);
		}
	}
	if (Strip)
	{
		FLinearColor Glow = Color * (StripGlow * Level);
		Glow.A = 1.f;
		Strip->SetVectorParameterValue(TEXT("Color"), Glow);
	}
}
