#pragma once

#include "CoreMinimal.h"
#include "XRGrabPart.h"
#include "XRWheelPart.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRWheelAngle, float, Angle);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRWheelLimit, int32, Direction);

// Turned by one or two held points, over several turns
struct XRVEHICLE_API FXRWheelMotion
{
	double Max = 450; // Each way
	double Angle = 0; // deg, clockwise seen from +Z
	double MinRadiusCm = 6;

	void Move(int32 Grip, const FVector& Point, bool bNewReference); // Per holding hand
	int32 Advance(); // Once per frame after Move. Returns -1 or +1 when an end is reached
	void HandsChanged() { HandAngle = Angle; } // Travel past an end belonged to the hands before
private:
	FXRTurnTracker Trackers[2];
	double HandAngle = 0; // Past an end the wheel waits until the hands are back
	double Sum = 0;
	int32 Count = 0;
	uint32 Moving = 0, MovedBefore = 0; // Hands, as bits
	int32 AtEnd = 0;
};

// Steering wheel, one or two hands on the rim. Stays where it is left.
// Axis in the middle: yellow arrow toward the driver, cyan arrow up. Positive angle = to the right
UCLASS(Blueprintable)
class XRVEHICLE_API AXRWheelPart : public AXRGrabPart
{
	GENERATED_BODY()
public:
	AXRWheelPart();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="deg", ClampMin="1", ToolTip="Each way from straight ahead")) float MaxAngle = 450;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="cm", ClampMin="0.5", ToolTip="Thickness of the rim. Its outside is the edge of GrabBox")) float RimWidthCm = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="When an end is reached")) TObjectPtr<USoundBase> LimitSound;

	UPROPERTY(BlueprintAssignable, Category="Part") FXRWheelAngle OnAngleChanged;
	UPROPERTY(BlueprintAssignable, Category="Part") FXRWheelLimit OnLimitReached;
	UFUNCTION(BlueprintPure, Category="Part") float GetAngle() const { return static_cast<float>(Motion.Angle); }
#if WITH_EDITORONLY_DATA
	// Turn the wheel here without Play
	UPROPERTY(EditAnywhere, Transient, Category="Setup", meta=(DisplayPriority="2", Units="deg", EditCondition="bPreview")) float PreviewAngle = 0;
#endif
protected:
	virtual void Configure() override;
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
	virtual double ReachDistance(const FXRHandSample& Hand, EXRGrab Kind) const override;
	virtual void ConfigureSurface(FXRPushMotion& InOut) const override { InOut.RingWidthCm = RimWidthCm; }
#if WITH_EDITOR
	virtual void ApplyPreview() override { Motion.Angle = PreviewAngle; }
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
#endif
	virtual void HoldMoved(int32 Grip, const FVector& Point, const FQuat& Palm, bool bNewReference) override { Motion.Move(Grip, Point, bNewReference); }
	virtual void HoldEnded() override { Motion.HandsChanged(); }
	virtual void TickPart(float DeltaSeconds) override;
	virtual FQuat GetMoverRotation() const override { return FQuat(FVector::UpVector, FMath::DegreesToRadians(Motion.Angle)); }
	virtual FVector SnapPoint(const FVector& Point) const override;
private:
	void ReportEnd(int32 End);
	FXRPartEvents Ends; // For viewers: their eased angle may turn back before it gets there
	double OuterRadius() const;
	double RimRadius() const { return FMath::Max(OuterRadius() - RimWidthCm * 0.5, 1.0); } // Middle of the rim
	FXRWheelMotion Motion;
};
