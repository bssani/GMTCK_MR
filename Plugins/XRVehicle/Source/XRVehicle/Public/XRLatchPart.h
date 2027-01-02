#pragma once

#include "CoreMinimal.h"
#include "XRGrabHold.h"
#include "XRPushPart.h"
#include "XRLatchPart.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRLatchChanged, bool, bOpen);

// Lid with a handle: glove box, console, door. Grabbing the handle opens it, pushing the lid shuts it.
// Min = shut, Max = open. Fit HandleBox to the handle
UCLASS(Blueprintable)
class XRVEHICLE_API AXRLatchPart : public AXRPushPart
{
	GENERATED_BODY()
public:
	AXRLatchPart();
	virtual void BeginPlay() override;
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) override;
	virtual void UpdateGrab(FXRHandFrame& Frame, float DeltaSeconds) override;
	virtual double GetGrabDistance(const FXRHandSample& Hand, EXRGrab Kind) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Part") TObjectPtr<UStaticMeshComponent> Handle;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Part") TObjectPtr<UBoxComponent> HandleBox;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Latch") FXRGrabRule Grab;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Latch", meta=(ClampMin="1", ToolTip="deg/s or cm/s")) float OpenSpeed = 90;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Latch", meta=(ClampMin="0", ToolTip="Pushed this close to Min, it snaps shut. deg or cm")) float ShutWithin = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Look", meta=(ToolTip="Shown on Handle while a hand can grab it")) TObjectPtr<UMaterialInterface> HoverOverlay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="The handle lets it go")) TObjectPtr<USoundBase> OpenSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="Pushed shut")) TObjectPtr<USoundBase> ShutSound;
	UPROPERTY(BlueprintAssignable, Category="Part") FXRLatchChanged OnLatchChanged;

	UFUNCTION(BlueprintPure, Category="Part") bool IsShut() const { return bLatched; }
	UFUNCTION(BlueprintCallable, Category="Part") void Open();
protected:
	virtual bool SoundsAtMin() const override { return false; }
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
#if WITH_EDITOR
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
	virtual void GetGuideBoxes(TArray<UBoxComponent*>& Out) const override;
#endif
private:
	void ReportLatch(bool bSound);
	FXRGrabHold Hold;
	bool bOpening = false;
	double OpenedTo = 0;
};
