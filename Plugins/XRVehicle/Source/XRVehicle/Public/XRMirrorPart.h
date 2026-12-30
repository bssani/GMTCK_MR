#pragma once

#include "CoreMinimal.h"
#include "XRGrabPart.h"
#include "XRMirrorPart.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FXRMirrorTurned, float, Yaw, float, Pitch);

// Two-axis joint turned by a held point. Axis space: +X = front, +Z = up. Signs as FRotator
struct XRVEHICLE_API FXRTiltMotion
{
	double Yaw = 0, Pitch = 0;
	double MaxYaw = 30, MaxPitch = 20;
	double ArmCm = 8;

	void SetReference(const FVector& Point); // Now holding here
	void Move(const FVector& Point);
	FQuat GetRotation() const { return FRotator(Pitch, Yaw, 0).Quaternion(); }
private:
	FVector Lever = FVector::ForwardVector; // Mover space
	FVector Bias = FVector::ZeroVector;
};

// Room mirror and similar: grab and aim. Put Axis on the ball joint, cyan arrow toward the viewer
UCLASS(Blueprintable)
class XRVEHICLE_API AXRMirrorPart : public AXRGrabPart
{
	GENERATED_BODY()
public:
	AXRMirrorPart();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="deg", ClampMin="0", ClampMax="80", ToolTip="Left and right from the placed pose")) float MaxYaw = 30;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="deg", ClampMin="0", ClampMax="80", ToolTip="Up and down from the placed pose")) float MaxPitch = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part", meta=(Units="cm", ClampMin="2", ToolTip="Larger = turns slower and steadier")) float ArmCm = 8;
	UPROPERTY(BlueprintAssignable, Category="Part") FXRMirrorTurned OnTurned;
	UFUNCTION(BlueprintPure, Category="Part") float GetYaw() const { return static_cast<float>(Motion.Yaw); }
	UFUNCTION(BlueprintPure, Category="Part") float GetPitch() const { return static_cast<float>(Motion.Pitch); }
#if WITH_EDITORONLY_DATA
	// Turn the mirror here without Play
	UPROPERTY(EditAnywhere, Transient, Category="Setup", meta=(DisplayPriority="2", Units="deg", EditCondition="bPreview")) float PreviewYaw = 0;
	UPROPERTY(EditAnywhere, Transient, Category="Setup", meta=(DisplayPriority="3", Units="deg", EditCondition="bPreview")) float PreviewPitch = 0;
#endif
protected:
	virtual void Configure() override;
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
#if WITH_EDITOR
	virtual void ApplyPreview() override { Motion.Yaw = PreviewYaw; Motion.Pitch = PreviewPitch; }
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
	virtual void GetGhostPoses(TArray<FTransform>& Out) const override;
#endif
	virtual void HoldMoved(int32 Grip, const FVector& Point, const FQuat& Palm, bool bNewReference) override;
	virtual FQuat GetMoverRotation() const override { return Motion.GetRotation(); }
private:
	FXRTiltMotion Motion;
};
