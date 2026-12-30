#include "XRPartGuide.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PrimitiveDrawingUtils.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"
#include "StaticMeshResources.h"
#include "StaticMeshSceneProxy.h"

#if WITH_EDITOR
namespace
{
	bool IsBlueprintPreview(const UPrimitiveComponent& Component)
	{
		const UWorld* World = Component.GetWorld();
		return World && World->WorldType == EWorldType::EditorPreview;
	}

	class FXRGuideProxy final : public FPrimitiveSceneProxy
	{
	public:
		FXRGuideProxy(const UXRGuideComponent& Component) : FPrimitiveSceneProxy(&Component), Lines(Component.GetLines()), bAlways(IsBlueprintPreview(Component))
		{
			bWillEverBeLit = false;
		}
		virtual SIZE_T GetTypeHash() const override { static size_t Unique; return reinterpret_cast<SIZE_T>(&Unique); }
		virtual uint32 GetMemoryFootprint() const override { return static_cast<uint32>(sizeof(*this) + Lines.GetAllocatedSize()); }
		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			for (int32 V = 0; V < Views.Num(); ++V)
			{
				if (!(VisibilityMap & (1u << V))) { continue; }
				FPrimitiveDrawInterface* PDI = Collector.GetPDI(V);
				for (const FXRGuideLine& L : Lines)
				{
					// Foreground: seen through the part
					PDI->DrawLine(GetLocalToWorld().TransformPosition(L.A), GetLocalToWorld().TransformPosition(L.B), L.Color, SDPG_Foreground, L.Thickness);
				}
			}
		}
		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View) && (bAlways || IsSelected());
			Result.bDynamicRelevance = true;
			Result.bEditorPrimitiveRelevance = UseEditorCompositing(View);
			return Result;
		}
	private:
		TArray<FXRGuideLine> Lines;
		bool bAlways;
	};

	class FXRGhostProxy final : public FStaticMeshSceneProxy
	{
	public:
		FXRGhostProxy(UXRGhostComponent* Component) : FStaticMeshSceneProxy(Component, false), bAlways(IsBlueprintPreview(*Component)) {}
		virtual SIZE_T GetTypeHash() const override { static size_t Unique; return reinterpret_cast<SIZE_T>(&Unique); }
		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result = FStaticMeshSceneProxy::GetViewRelevance(View);
			Result.bDrawRelevance = Result.bDrawRelevance && (bAlways || IsSelected());
			return Result;
		}
	private:
		bool bAlways;
	};
}
#endif

void FXRGuideLines::Arrow(const FVector& From, const FVector& To, const FColor& Color)
{
	Line(From, To, Color);
	const FVector Along = To - From;
	const double Head = FMath::Min(Along.Size() * 0.35, 2.0);
	FVector Side, Up;
	Along.GetSafeNormal().FindBestAxisVectors(Side, Up);
	for (const FVector& Out : {Side, -Side, Up, -Up}) { Line(To, To - Along.GetSafeNormal() * Head + Out * Head * 0.5, Color); }
}

void FXRGuideLines::Arc(const FVector& Point, const FVector& Axis, double FromDeg, double ToDeg, const FColor& Color, bool bArrow)
{
	const int32 Count = FMath::Clamp(FMath::CeilToInt32(FMath::Abs(ToDeg - FromDeg) / 5), 1, 144);
	auto At = [&](int32 I) { return FQuat(Axis, FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, static_cast<double>(I) / Count))).RotateVector(Point); };
	for (int32 I = 0; I < Count; ++I)
	{
		if (bArrow && I == Count - 1) { Arrow(At(I), At(I + 1), Color); } else { Line(At(I), At(I + 1), Color); }
	}
}

void FXRGuideLines::Box(const FTransform& Pose, const FVector& Half, const FColor& Color)
{
	auto Corner = [&](int32 I) { return Pose.TransformPositionNoScale(Half * FVector(I & 1 ? 1 : -1, I & 2 ? 1 : -1, I & 4 ? 1 : -1)); };
	for (int32 I = 0; I < 8; ++I)
	{
		for (int32 Bit = 1; Bit < 8; Bit <<= 1) { if (!(I & Bit)) { Line(Corner(I), Corner(I | Bit), Color, 0.05f); } }
	}
}

void FXRGuideLines::Hand(const FTransform& Pose, bool bPinch, const FColor& Color, bool bLeft)
{
	const FVector Wrist(0, 0, 0);
	const double Side[] = {-2.5, -0.5, 1.5, 3.5}, Length[] = {4, 2.5, 2};
	TArray<TPair<FVector, FVector>> Bones;
	FVector IndexTip = FVector::ZeroVector, MiddleJoint = FVector::ZeroVector, Knuckle = Wrist;
	for (int32 F = 0; F < 4; ++F)
	{
		FVector Joint(9, Side[F], 0);
		Bones.Emplace(Wrist, Joint);
		if (F > 0) { Bones.Emplace(Knuckle, Joint); }
		Knuckle = Joint;
		double Bend = 0;
		for (int32 J = 0; J < 3; ++J)
		{
			Bend += FMath::DegreesToRadians(!bPinch ? 60.0 : F == 0 ? 25.0 : 35.0);
			const FVector Next = Joint + FVector(FMath::Cos(Bend), 0, -FMath::Sin(Bend)) * Length[J];
			Bones.Emplace(Joint, Next);
			Joint = Next;
			if (F == 1 && J == 0) { MiddleJoint = Joint; }
		}
		if (F == 0) { IndexTip = Joint; }
	}
	const FVector ThumbTip = bPinch ? IndexTip - FVector(0.5, 0, 1.2) : FVector(8, -2.5, -5);
	const FVector ThumbJoint(5, -4.5, -2.5);
	Bones.Emplace(Wrist, ThumbJoint);
	Bones.Emplace(ThumbJoint, ThumbTip);
	const FVector Pivot = bPinch ? (IndexTip + ThumbTip) * 0.5 : (FVector(5, 0, 0) + MiddleJoint) * 0.5;
	for (const TPair<FVector, FVector>& Bone : Bones)
	{
		const FVector Mirror(1, bLeft ? -1 : 1, 1);
		Line(Pose.TransformPositionNoScale((Bone.Key - Pivot) * Mirror), Pose.TransformPositionNoScale((Bone.Value - Pivot) * Mirror), Color, 0.25f);
	}
}

UXRGuideComponent::UXRGuideComponent()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetUsingAbsoluteScale(true); // Lines are cm
	SetCastShadow(false);
	SetHiddenInGame(true);
	bIsEditorOnly = true;
}

void UXRGuideComponent::SetLines(TArray<FXRGuideLine>&& InLines)
{
	Lines = MoveTemp(InLines);
	UpdateBounds();
	MarkRenderStateDirty();
}

FPrimitiveSceneProxy* UXRGuideComponent::CreateSceneProxy()
{
#if WITH_EDITOR
	if (!Lines.IsEmpty()) { return new FXRGuideProxy(*this); }
#endif
	return nullptr;
}

FBoxSphereBounds UXRGuideComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	FBox Extent(ForceInit);
	for (const FXRGuideLine& L : Lines) { Extent += L.A; Extent += L.B; }
	return Extent.IsValid ? FBoxSphereBounds(Extent).TransformBy(LocalToWorld) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::OneVector, 1);
}

FPrimitiveSceneProxy* UXRGhostComponent::CreateSceneProxy()
{
#if WITH_EDITOR
	const UStaticMesh* Asset = GetStaticMesh();
	if (Asset && !Asset->IsCompiling() && Asset->GetRenderData() && Asset->GetRenderData()->IsInitialized() && !Asset->GetRenderData()->LODResources.IsEmpty()) { return new FXRGhostProxy(this); }
#endif
	return nullptr;
}
