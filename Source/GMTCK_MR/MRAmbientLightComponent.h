// Copyright GMTCK CX.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MRAmbientLightComponent.generated.h"

class ULightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMRInfotainmentSubsystem;

/** 차량 Blueprint에 하나 붙임. 태그가 붙은 조명과 라이트 바 메시가 터치 화면에서 고른 색을 따라감. */
UCLASS(ClassGroup=(MR), meta=(BlueprintSpawnableComponent, DisplayName="MR Ambient Light"))
class GMTCK_MR_API UMRAmbientLightComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UMRAmbientLightComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Ambient Light", meta=(ToolTip="Lights and meshes of this car with this component tag follow the touch screen. The intensity set on a light is its value at 100 %"))
	FName PartTag = TEXT("Ambient");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Ambient Light", meta=(ToolTip="Brightness of the light strips at 100 %. Far above 1 they no longer look like the color on the touch screen", ClampMin="0"))
	float StripGlow = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="MR|Ambient Light", meta=(ToolTip="Put on every tagged mesh while playing. Needs a vector parameter named Color"))
	TObjectPtr<UMaterialInterface> StripMaterial;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Apply();

	struct FLamp
	{
		TWeakObjectPtr<ULightComponent> Light;
		/** Blueprint에 넣은 밝기. 100%일 때의 값임. */
		float Intensity = 0.f;
	};
	TArray<FLamp> Lamps;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Strip;
	UPROPERTY(Transient) TObjectPtr<UMRInfotainmentSubsystem> Infotainment;
};
