#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "XRPartGuide.generated.h"

struct FXRGuideLine { FVector A, B; FColor Color; float Thickness; };

// Lines that explain a part in the editor. Axis space, cm
struct XRVEHICLE_API FXRGuideLines
{
	TArray<FXRGuideLine> Lines;
	void Line(const FVector& A, const FVector& B, const FColor& Color, float Thickness = 0.12f) { Lines.Add({A, B, Color, Thickness}); }
	void Arrow(const FVector& From, const FVector& To, const FColor& Color);
	// Point carried around Axis (through the origin) from one angle to the other, arrow at the end
	void Arc(const FVector& Point, const FVector& Axis, double FromDeg, double ToDeg, const FColor& Color, bool bArrow = true);
	void Box(const FTransform& Pose, const FVector& Half, const FColor& Color);
	// Hand closed on Pose: +X = finger direction, +Z = back of the hand
	void Hand(const FTransform& Pose, bool bPinch, const FColor& Color, bool bLeft = false);
};

// Draws the lines while the owner is selected; always in the Blueprint viewport
UCLASS(NotBlueprintable, HideDropdown)
class XRVEHICLE_API UXRGuideComponent : public UPrimitiveComponent
{
	GENERATED_BODY()
public:
	UXRGuideComponent();
	void SetLines(TArray<FXRGuideLine>&& InLines);
	const TArray<FXRGuideLine>& GetLines() const { return Lines; }
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
private:
	TArray<FXRGuideLine> Lines;
};

// See-through copy of a mesh at another position of the part. Same visibility as the lines
UCLASS(NotBlueprintable, HideDropdown)
class XRVEHICLE_API UXRGhostComponent : public UStaticMeshComponent
{
	GENERATED_BODY()
public:
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
};
