// Copyright GMTCK CX.
#include "MRVehicleRoot.h"
#include "MRPlacementComponent.h"
#include "MRVehicleLoaderComponent.h"
AMRVehicleRoot::AMRVehicleRoot()
{
	PrimaryActorTick.bCanEverTick = false;
	VehicleAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("VehicleAnchor"));
	SetRootComponent(VehicleAnchor);
	Placement = CreateDefaultSubobject<UMRPlacementComponent>(TEXT("Placement"));
	Loader = CreateDefaultSubobject<UMRVehicleLoaderComponent>(TEXT("Loader"));
	Loader->AttachTarget = VehicleAnchor;
}

void AMRVehicleRoot::PostLoad()
{
	Super::PostLoad();
	// 이전 턴테이블 참조를 고정 앵커로 옮김.
	if (Loader && (!Loader->AttachTarget || !GetComponents().Contains(Loader->AttachTarget.Get())))
	{
		Loader->AttachTarget = VehicleAnchor;
	}
}
