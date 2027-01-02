#pragma once
#include "GameFramework/Actor.h"
#include "MRVehicleTestTypes.generated.h"
// 제거된 옵션 fixture에서 일반 차량·수명 검사만 남김.
UCLASS(Transient, NotBlueprintable)
class AMRVehicleTestActor : public AActor
{
	GENERATED_BODY()
public:
	AMRVehicleTestActor();
};
UCLASS(Transient, NotBlueprintable)
class AMRVehicleActivityTestActor : public AMRVehicleTestActor
{
	GENERATED_BODY()
public:
	AMRVehicleActivityTestActor();
	virtual void OnConstruction(const FTransform& Transform) override;
};
