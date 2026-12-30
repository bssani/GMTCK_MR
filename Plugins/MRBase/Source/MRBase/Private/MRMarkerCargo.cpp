// Copyright GMTCK CX.
#include "MRMarkerCargo.h"
#include "MRVehicleRoot.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace
{
	/** 경계에서 마커 떨림으로 색이 깜빡이지 않게 유지하는 시간(초). */
	constexpr double MRCargoHoldSeconds = 0.3;

	bool MRCargoIsOnVehicle(const AActor* Actor)
	{
		for (; Actor; Actor = Actor->GetAttachParentActor())
		{
			if (Actor->IsA<AMRVehicleRoot>()) { return true; }
		}
		return false;
	}
}

const UMeshComponent* AMRMarkerCargo::FindTouchedMesh() const
{
	const UWorld* World = GetWorld();
	if (!World || IsHidden()) { return nullptr; }
	// 차량 CAD의 단순 충돌은 트렁크 속까지 채우는 경우가 많아 실제 면으로 판정함.
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(MRMarkerCargo), true, this);
	const UMeshComponent* Found = nullptr;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		if (!Mesh->GetStaticMesh() || !Mesh->IsVisible()) { continue; }
		const FBox Bounds = Mesh->GetStaticMesh()->GetBoundingBox();
		const FTransform& Pose = Mesh->GetComponentTransform();
		const FVector Half = (Bounds.GetExtent() * Pose.GetScale3D().GetAbs() - FVector(Tolerance)).ComponentMax(FVector(0.1));
		TArray<FOverlapResult> Hits;
		World->OverlapMultiByObjectType(Hits, Pose.TransformPosition(Bounds.GetCenter()), Pose.GetRotation(),
			FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeBox(Half), Params);
		for (const FOverlapResult& Hit : Hits)
		{
			// 손 판정 상자·마스크처럼 화면에 안 보이는 것과 다른 짐은 제외함.
			const UMeshComponent* Part = Cast<UMeshComponent>(Hit.GetComponent());
			const AActor* PartOwner = Part ? Part->GetOwner() : nullptr;
			// ShouldRender는 숨긴 Child Actor 안의 메시까지 걸러 냄.
			if (!PartOwner || !Part->ShouldRender() || !Part->bRenderInMainPass
				|| PartOwner->IsA<AMRMarkerCargo>() || !MRCargoIsOnVehicle(PartOwner)) { continue; }
			if (Part == TouchedMesh.Get()) { return Part; }
			if (!Found) { Found = Part; }
		}
	}
	return Found;
}

void AMRMarkerCargo::Tick(float DeltaSeconds)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (const UMeshComponent* Part = FindTouchedMesh())
	{
		LastTouchTime = Now;
		TouchedMesh = Part;
		TouchedPart = Part->GetName();
		SetTouching(true);
	}
	else if (bTouching && Now - LastTouchTime > MRCargoHoldSeconds)
	{
		TouchedMesh = nullptr;
		TouchedPart.Reset();
		SetTouching(false);
	}
	// 라벨이 이번 판정을 쓰도록 나중에 부름.
	Super::Tick(DeltaSeconds);
}

void AMRMarkerCargo::SetTouching(bool bNewTouching)
{
	if (bTouching == bNewTouching) { return; }
	bTouching = bNewTouching;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* Mesh : Meshes) { Mesh->SetOverlayMaterial(bTouching ? ContactOverlay.Get() : nullptr); }
}

FString AMRMarkerCargo::GetLabelNote() const
{
	return bTouching ? FString::Printf(TEXT(" · touching %s"), *TouchedPart) : FString();
}
