#pragma once

#include "CoreMinimal.h"
#include "XRGrabHold.h"
#include "XRPart.h"
#include "XRPushMotion.h"
#include "XRGrabPart.generated.h"

class UMaterialInterface;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FXRGrabChanged, int32, Hand, bool, bHeld);

// Part moved only while a hand holds it. Its faces stop the visible hand but never move the part
UCLASS(Abstract)
class XRVEHICLE_API AXRGrabPart : public AXRPart
{
	GENERATED_BODY()
public:
	AXRGrabPart();
	virtual void BeginPlay() override;
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) override;
	virtual void UpdateGrab(FXRHandFrame& Frame, float DeltaSeconds) override;
	virtual double GetGrabDistance(const FXRHandSample& Hand, EXRGrab Kind) const override;

	// Size of the part. Grab zone, and its +Y / -Y faces stop the visible hand
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Part") TObjectPtr<UBoxComponent> GrabBox;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part") FXRGrabRule Grab;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Grab", meta=(Units="cm", ClampMin="5", ToolTip="Tracked hand farther than this from the held point lets go")) float BreakDistanceCm = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Grab", meta=(DisplayName="Front stops hand")) bool bSolidFront = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Grab", meta=(DisplayName="Back stops hand")) bool bSolidBack = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Look", meta=(ToolTip="Shown on Mesh while a hand can grab it")) TObjectPtr<UMaterialInterface> HoverOverlay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Look", meta=(ToolTip="Shown on Mesh while held")) TObjectPtr<UMaterialInterface> HoldOverlay;

	UPROPERTY(BlueprintAssignable, Category="Part") FXRGrabChanged OnGrabChanged;
	UFUNCTION(BlueprintPure, Category="Part") bool IsHeld() const { return IsHeldBy(0) || IsHeldBy(1); }
	UFUNCTION(BlueprintPure, Category="Part") bool IsHeldBy(int32 Hand) const { return Hand != INDEX_NONE && (Grips[0].Hold.Hand == Hand || Grips[1].Hold.Hand == Hand); }

protected:
	int32 MaxHands = 1; // Child class constructor: 2 = both hands may hold it
	// cm, 0 inside the grab zone, MAX_dbl out of reach
	virtual double ReachDistance(const FXRHandSample& Hand, EXRGrab Kind) const { return Grab.Distance(*GrabBox, Hand, Kind); }
	virtual void ConfigureSurface(FXRPushMotion& InOut) const {} // Shape that stops free hands, if not the box
	// Everything below is in axis space, no scale (cm). Grip: 0 or 1, stays the same during one hold
	virtual void HoldMoved(int32 Grip, const FVector& Point, const FQuat& Palm, bool bNewReference) {}
	virtual void HoldEnded() {}
	virtual void TickPart(float DeltaSeconds) {}
	virtual FQuat GetMoverRotation() const { return FQuat::Identity; }
	// Where the visible hand sits, from the grab point pulled onto the box
	virtual FVector SnapPoint(const FVector& Point) const { return Point; }
	virtual bool HeldPointTurns() const { return true; }
	// Part of the distance that is input, not slip
	virtual FVector RemoveInputTravel(const FVector& Slip) const { return Slip; }
	virtual void ApplyPose() override;
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override; // Child class: first its own values, then this
#if WITH_EDITOR
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
	virtual void GetGuideBoxes(TArray<UBoxComponent*>& Out) const override;
#endif
private:
	void ShowLook(bool bHover);
	void SetHeld(int32 Hand, bool bHeld);
	struct FGrip
	{
		FXRGrabHold Hold;
		EXRHoldPhase Phase = EXRHoldPhase::Idle;
		int32 HandBefore = INDEX_NONE;
		FXRHeldPoint Held;
	};
	FGrip Grips[2];
	FXRPushMotion Surface; // Always locked
#if WITH_EDITORONLY_DATA
	UPROPERTY() TObjectPtr<UArrowComponent> FrontArrow;
#endif
};
