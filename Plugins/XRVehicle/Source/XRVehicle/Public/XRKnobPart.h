#pragma once

#include "CoreMinimal.h"
#include "XRGrabPart.h"
#include "XRKnobPart.generated.h"

UENUM(BlueprintType)
enum class EXRKnobInput : uint8
{
	Wrist UMETA(DisplayName="Turn wrist"),
	Sideways UMETA(DisplayName="Move sideways")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRKnobAngle, float, Angle);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRKnobStep, int32, Step);

// Turning with optional click positions
struct XRVEHICLE_API FXRKnobMotion
{
	double Min = 0, Max = 270;
	int32 Steps = 0; // Click positions including both ends. Below 2 = smooth
	double Raw = 0;
	int32 Step = 0;

	void SetAngle(double Angle);
	void Turn(double DeltaDeg);
	void Settle() { Raw = GetAngle(); } // Between clicks nothing is kept
	double GetAngle() const { return HasSteps() ? Min + Step * StepSize() : Raw; }
	static double TwistDeg(const FQuat& From, const FQuat& To); // About +Z
private:
	bool HasSteps() const { return Steps >= 2 && Max > Min; }
	double StepSize() const { return (Max - Min) / (Steps - 1); }
};

// Axis +Z points out of the panel, toward the user. Seen from there, a larger angle is clockwise.
// Cyan arrow (+X) = up on the panel
UCLASS(Blueprintable)
class XRVEHICLE_API AXRKnobPart : public AXRGrabPart
{
	GENERATED_BODY()
public:
	AXRKnobPart();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part") EXRKnobInput Input = EXRKnobInput::Wrist;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="deg")) float MinAngle = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="deg")) float MaxAngle = 270;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="deg")) float StartAngle = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(ClampMin="0", ToolTip="Click positions including both ends. 0 = smooth")) int32 Steps = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Part", meta=(ClampMin="0.1", EditCondition="Input==EXRKnobInput::Wrist", EditConditionHides, ToolTip="Knob turn per wrist turn")) float WristGain = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Part", meta=(ClampMin="1", EditCondition="Input==EXRKnobInput::Sideways", EditConditionHides, ToolTip="Knob turn per cm of hand travel to the right")) float DegreesPerCm = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound") TObjectPtr<USoundBase> StepSound;

	UPROPERTY(BlueprintAssignable, Category="Part") FXRKnobAngle OnAngleChanged;
	UPROPERTY(BlueprintAssignable, Category="Part") FXRKnobStep OnStepChanged;
	UFUNCTION(BlueprintPure, Category="Part") float GetAngle() const { return static_cast<float>(Motion.GetAngle()); }
	UFUNCTION(BlueprintPure, Category="Part") int32 GetStep() const { return Motion.Step; }
#if WITH_EDITORONLY_DATA
	// Move the part here without Play. May go past Min and Max, to find them. deg
	UPROPERTY(EditAnywhere, Transient, Category="Setup", meta=(DisplayPriority="2", EditCondition="bPreview")) float PreviewValue = 0;
#endif
#if WITH_EDITOR
	UFUNCTION(CallInEditor, Category="Setup", meta=(DisplayName="Preview is Min", DisplayPriority="3")) void UsePreviewAsMin();
	UFUNCTION(CallInEditor, Category="Setup", meta=(DisplayName="Preview is Max", DisplayPriority="4")) void UsePreviewAsMax();
	UFUNCTION(CallInEditor, Category="Setup", meta=(DisplayName="Preview is Start", DisplayPriority="5")) void UsePreviewAsStart();
#endif
protected:
	virtual void Configure() override;
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
#if WITH_EDITOR
	virtual void ApplyPreview() override { ShownAngle = PreviewValue; }
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
#endif
	virtual void HoldMoved(int32 Grip, const FVector& Point, const FQuat& Palm, bool bNewReference) override;
	virtual void HoldEnded() override { Motion.Settle(); }
	virtual void TickPart(float DeltaSeconds) override;
	virtual FQuat GetMoverRotation() const override { return FQuat(FVector::UpVector, FMath::DegreesToRadians(ShownAngle)); }
	virtual FVector SnapPoint(const FVector& Point) const override { return FVector(0, 0, Point.Z); }
	virtual bool HeldPointTurns() const override { return false; }
	virtual FVector RemoveInputTravel(const FVector& Slip) const override { return Input == EXRKnobInput::Sideways ? FVector(Slip.X, 0, Slip.Z) : Slip; }
private:
	void Report(double AngleBefore, int32 StepBefore, bool bSound);
	FXRKnobMotion Motion;
	double ShownAngle = 0; // Follows quickly, so a click looks like a click
	FVector LastPoint = FVector::ZeroVector;
	FQuat LastPalm = FQuat::Identity;
};
