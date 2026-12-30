#pragma once

#include "CoreMinimal.h"
#include "XRGrabHold.h"
#include "XRPushPart.h"
#include "XRLeverPart.generated.h"


USTRUCT(BlueprintType)
struct FXRLeverPosition
{
	GENERATED_BODY()
	// deg, or cm for Slide
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lever") float Value = 0;
	// Does not stay: let go here and the lever goes back toward Start (lane change)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lever") bool bSpringBack = false;
};

// Which click position the lever is in
struct XRVEHICLE_API FXRLeverClicks
{
	int32 Index = INDEX_NONE;

	void Setup(const TArray<FXRLeverPosition>& Positions, double Min, double Max, double Start); // Fewer than 2 = no clicks
	bool IsUsed() const { return Values.Num() >= 2; }
	bool Follow(double Value); // Lever is being moved. True = other position
	bool LetGo(double Value); // Nobody moves it. True = other position
	double RestValue() const { return Values[Staying(Index)]; }
private:
	TArray<double> Values;
	TArray<bool> Springs;
	int32 Home = 0;
	int32 SpringsOff = 0; // Side (-1, +1) the lever came back from: its spring position is not reported again on the way
	int32 Staying(int32 From) const;
	int32 Next(int32 Direction) const;
	void ArmSprings(double Value);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRLeverPositionChanged, int32, Position);

// Turn signal, gear lever and similar: pinch it or push it, it clicks into Positions.
// Rotate: Axis on the pivot, yellow arrow toward the driver. Seen from there, a larger angle is clockwise.
// Fit ContactBox to the part of the lever the hand uses; it is also the grab zone
UCLASS(Blueprintable, HideCategories=("Part|Sound|Ends"))
class XRVEHICLE_API AXRLeverPart : public AXRPushPart
{
	GENERATED_BODY()
public:
	AXRLeverPart();
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) override;
	virtual void UpdateGrab(FXRHandFrame& Frame, float DeltaSeconds) override;
	virtual double GetGrabDistance(const FXRHandSample& Hand, EXRGrab Kind) const override;

	// Lowest first, between Min and Max. Empty = no clicks, the lever stays where it is left
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Lever", meta=(TitleProperty="Value")) TArray<FXRLeverPosition> Positions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Lever", meta=(ClampMin="1", ToolTip="How fast it clicks into a position. deg/s or cm/s")) float ClickSpeed = 150;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Lever") FXRGrabRule Grab;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Look", meta=(ToolTip="Shown on Mesh while a hand can grab it")) TObjectPtr<UMaterialInterface> HoverOverlay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Look", meta=(ToolTip="Shown on Mesh while held")) TObjectPtr<UMaterialInterface> HoldOverlay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound") TObjectPtr<USoundBase> ClickSound;

	UPROPERTY(BlueprintAssignable, Category="Part") FXRLeverPositionChanged OnPositionChanged;
	UFUNCTION(BlueprintPure, Category="Part", meta=(ToolTip="Index in Positions, -1 = no clicks")) int32 GetPosition() const { return Clicks.Index; }
	UFUNCTION(BlueprintPure, Category="Part") bool IsHeld() const { return Hold.Hand != INDEX_NONE; }
#if WITH_EDITOR
	UFUNCTION(CallInEditor, Category="Setup", meta=(DisplayName="Add preview to Positions", DisplayPriority="6")) void AddPreviewToPositions();
#endif
protected:
	virtual void Configure() override;
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
	virtual bool IsBusy(const FXRHandSample& Hand) const override { return Grab.bPinch && Motion.IsStraddled(Hand); }
#if WITH_EDITOR
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
#endif
private:
	void ReportPosition(bool bSound);
	void ShowLook(bool bHover);
	FXRLeverClicks Clicks;
	FXRPartEvents Changes;
	FXRGrabHold Hold;
	FXRHeldPoint Held; // Turns with the lever
	FXRTurnTracker Tracker;
	EXRHoldPhase Phase = EXRHoldPhase::Idle;
	double HandValue = 0; // Past the ends the lever waits until the hand is back
	double LastZ = 0;
};
