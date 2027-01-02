#pragma once

#include "CoreMinimal.h"
#include "XRPushPart.h"
#include "XRPushButton.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FXRButtonEvent);

// Pressed with an index fingertip. Axis +Z = press direction; MaxValue = travel (cm)
UCLASS(Blueprintable, HideCategories=("Part|Sound|Ends"))
class XRVEHICLE_API AXRPushButton : public AXRPushPart
{
	GENERATED_BODY()
public:
	AXRPushButton();
	// Fraction of travel. Release below press, so a trembling finger counts once
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Button", meta=(ClampMin="0.05", ClampMax="1")) float PressAt = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Button", meta=(ClampMin="0", ClampMax="0.95")) float ReleaseAt = 0.4f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="Pressed")) TObjectPtr<USoundBase> PressSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="Let go")) TObjectPtr<USoundBase> ReleaseSound;
	UPROPERTY(BlueprintAssignable, Category="Button") FXRButtonEvent OnButtonPressed;
	UPROPERTY(BlueprintAssignable, Category="Button") FXRButtonEvent OnButtonReleased;
	UFUNCTION(BlueprintPure, Category="Button") bool IsPressed() const { return bPressed; }
	int32 GetPressCount() const { return PressCount; }
protected:
	virtual void ValueChanged() override;
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
private:
	void ShowPressed(bool bNow, bool bSound);
	bool bPressed = false;
	int32 PressCount = 0;
};
