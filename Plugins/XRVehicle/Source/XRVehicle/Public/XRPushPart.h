#pragma once

#include "CoreMinimal.h"
#include "XRPart.h"
#include "XRPushMotion.h"
#include "XRPushPart.generated.h"

class UMaterialInterface;

UENUM(BlueprintType)
enum class EXRPushMovement : uint8
{
	Rotate UMETA(DisplayName="Rotate (deg)"),
	Slide UMETA(DisplayName="Slide (cm)")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRPushValue, float, Value);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FXRPushTouch, int32, Hand, bool, bTouching);

// Part moved by pushing: door, sun visor, lid. Put meshes under Mover; Axis +Z is the hinge (or slide direction)
UCLASS(Blueprintable)
class XRVEHICLE_API AXRPushPart : public AXRPart
{
	GENERATED_BODY()
public:
	AXRPushPart();
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) override;

	// Hands stop here. Box +Y = front face, -Y = back face
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Part") TObjectPtr<UBoxComponent> ContactBox;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part") EXRPushMovement Movement = EXRPushMovement::Rotate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(ToolTip="deg or cm")) float MinValue = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(ToolTip="deg or cm")) float MaxValue = 90;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(ToolTip="deg or cm. Also shown in the editor")) float StartValue = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Push") bool bPushFront = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Push") bool bPushBack = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Push") bool bIndexTipOnly = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Push", meta=(DisplayName="Return to start")) bool bReturnToStart = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Push", meta=(ClampMin="0", EditCondition="bReturnToStart", ToolTip="deg/s or cm/s")) float ReturnSpeed = 10;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Push", meta=(Units="cm", ClampMin="1", ToolTip="Hand deeper than this lets go")) float BreakDepthCm = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Look", meta=(ToolTip="Shown on Mesh while a hand touches it")) TObjectPtr<UMaterialInterface> TouchOverlay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound|Ends", meta=(ToolTip="Arrives at Min or Max")) TObjectPtr<USoundBase> EndSound;

	UPROPERTY(BlueprintAssignable, Category="Part") FXRPushValue OnValueChanged;
	UPROPERTY(BlueprintAssignable, Category="Part") FXRPushTouch OnTouchChanged;
	UFUNCTION(BlueprintPure, Category="Part") float GetValue() const { return static_cast<float>(Motion.Value); }
	UFUNCTION(BlueprintPure, Category="Part") bool IsTouched() const;

#if WITH_EDITORONLY_DATA
	// Move the part here without Play. May go past Min and Max, to find them. deg or cm
	UPROPERTY(EditAnywhere, Transient, Category="Setup", meta=(DisplayPriority="2", EditCondition="bPreview")) float PreviewValue = 0;
#endif
#if WITH_EDITOR
	UFUNCTION(CallInEditor, Category="Setup", meta=(DisplayName="Preview is Min", DisplayPriority="3")) void UsePreviewAsMin();
	UFUNCTION(CallInEditor, Category="Setup", meta=(DisplayName="Preview is Max", DisplayPriority="4")) void UsePreviewAsMax();
	UFUNCTION(CallInEditor, Category="Setup", meta=(DisplayName="Preview is Start", DisplayPriority="5")) void UsePreviewAsStart();
#endif

protected:
	virtual void ValueChanged() {}
	virtual bool SoundsAtMin() const { return true; } // Child class: false = it has another sound there
	void SetValue(double Value); // Moves the part and tells listeners, if it differs
	virtual bool IsPushable() const { return true; } // Child class: false = hands only stop on it, never move it
	virtual bool IsBusy(const FXRHandSample& Hand) const { return false; } // Child class: this hand must not push now. Axis space
	virtual void Configure() override;
	virtual void ApplyPose() override;
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
#if WITH_EDITOR
	virtual void ApplyPreview() override;
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
	virtual void GetGhostPoses(TArray<FTransform>& Out) const override;
	virtual void GetGuideBoxes(TArray<UBoxComponent*>& Out) const override;
#endif
	FTransform MoverPose(double Value) const;
	bool bLatched = false; // Child class: pushing does not move it now
#if WITH_EDITOR
	FVector TravelEdge() const; // Point that moves most, just outside the box, at value 0
#endif
	FXRPushMotion Motion;
private:
	void SetTouching(const bool (&bTouching)[2]);
	void UpdateEnd(bool bSound);
	bool bWasTouching[2] = {false, false};
	int32 LastEnd = 0; // -1 Min, +1 Max, kept until it has clearly left
	uint8 EndHits = 0;
};
