#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "XRPartSound.h"
#include "XRPushPart.h"
#include "XRMotorPart.generated.h"

class AXRPushButton;
class AXRVehiclePower;

UENUM(BlueprintType)
enum class EXRMotorState : uint8 { Shut, Opening, Open, Closing, Stopped };

UENUM(BlueprintType)
enum class EXRMotorCommand : uint8 { Toggle UMETA(DisplayName="Open / stop / close"), Open, Close };

UENUM(BlueprintType)
enum class EXRPowerUse : uint8
{
	None UMETA(DisplayName="Works without power"),
	Needed UMETA(DisplayName="Works only with power on"),
	Follow UMETA(DisplayName="Opens at power on, shuts at power off")
};

USTRUCT(BlueprintType)
struct FXRMotorButton
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Part") TObjectPtr<AXRPushButton> Button;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Part") EXRMotorCommand Command = EXRMotorCommand::Toggle;
};

// Add under Mover of a motor part whose shape does not fit one box: obstacles are looked for with these instead of ContactBox
UCLASS(meta=(BlueprintSpawnableComponent, DisplayName="XR Obstacle Box"))
class XRVEHICLE_API UXRObstacleBoxComponent : public UBoxComponent
{
	GENERATED_BODY()
public:
	UXRObstacleBoxComponent();
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRMotorStateChanged, EXRMotorState, State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRMotorObstructed, AActor*, Obstacle);

// Part moved by a motor: liftgate, sliding door, folding side mirror. Min = shut, Max = open. Hands stop on it, they do not push it.
// Caught on a hand or an obstacle while closing, it opens again
UCLASS(Blueprintable, HideCategories=("Part|Push", "Part|Sound|Ends"))
class XRVEHICLE_API AXRMotorPart : public AXRPushPart
{
	GENERATED_BODY()
public:
	AXRMotorPart();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Motor", meta=(Units="s", ClampMin="0.1", ToolTip="From shut to open")) float OpenSeconds = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Motor", meta=(Units="s", ClampMin="0.1", ToolTip="From open to shut")) float CloseSeconds = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Motor", meta=(Units="s", ClampMin="0", ToolTip="Wait before it starts from rest. Beeps meanwhile")) float DelaySeconds = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Motor", meta=(ToolTip="Buttons that move it. A button placed under this part in the Outliner rides on it")) TArray<FXRMotorButton> Buttons;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Motor") EXRPowerUse PowerUse = EXRPowerUse::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Motor", meta=(EditCondition="PowerUse!=EXRPowerUse::None", ToolTip="Empty = the only XR Vehicle Power in the level")) TObjectPtr<AXRVehiclePower> Power;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Safety", meta=(ToolTip="A hand in the way: closing opens again, opening stops")) bool bStopAtHands = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Safety", meta=(ToolTip="Actors with this tag and with collision make it open again while closing. None = off")) FName ObstacleTag = TEXT("VRObstacle");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="Warning while it waits and moves")) TObjectPtr<USoundBase> BeepSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(Units="s", ClampMin="0.05")) float BeepEvery = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="Looping sound while it moves")) TObjectPtr<USoundBase> MotorSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="While it closes. Empty = Motor Sound both ways")) TObjectPtr<USoundBase> ClosingSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound") TObjectPtr<USoundBase> OpenedSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound") TObjectPtr<USoundBase> ShutSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(ToolTip="A hand or an obstacle was in the way")) TObjectPtr<USoundBase> ObstructedSound;

	UPROPERTY(BlueprintAssignable, Category="Part") FXRMotorStateChanged OnStateChanged;
	// Obstacle, or the Pawn whose hand it was
	UPROPERTY(BlueprintAssignable, Category="Part") FXRMotorObstructed OnObstructed;

	// Ignored while locked or without the power it needs. Opposite command while moving = turns around at once
	UFUNCTION(BlueprintCallable, Category="Part") void Open();
	UFUNCTION(BlueprintCallable, Category="Part") void Close();
	UFUNCTION(BlueprintCallable, Category="Part") void Stop();
	// Moving = stop. Stopped on the way = back the other way
	UFUNCTION(BlueprintCallable, Category="Part") void Toggle();
	UFUNCTION(BlueprintPure, Category="Part") EXRMotorState GetState() const { return State; }
	virtual bool IsInUse() const override { return IsMoving() || Super::IsInUse(); }
	UFUNCTION(BlueprintPure, Category="Part") bool IsMoving() const { return State == EXRMotorState::Opening || State == EXRMotorState::Closing; }
	int32 GetObstructedCount() const { return ObstructedCount; }

protected:
	virtual bool IsPushable() const override { return false; }
	virtual void WriteState(FXRPartState& Out) const override;
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) override;
#if WITH_EDITOR
	virtual void FindProblems(TArray<FString>& Out) const override;
	virtual void DescribeGuide(FXRGuideLines& Out) const override;
	virtual void GetGuideBoxes(TArray<UBoxComponent*>& Out) const override;
#endif
private:
	UFUNCTION() void PowerChanged(bool bOn);
	bool Accepts() const;
	void Go(bool bOpen, double Delay);
	void Rest(); // State from where it is now
	void SetState(EXRMotorState NewState);
	void Obstruct(AActor* Obstacle);
	bool HandInTheWay(int32 Hand) const;
	bool MustWait() const;
	void GetObstacleBoxes(TArray<UBoxComponent*>& Out) const;
	FTransform BoxAt(const UBoxComponent& Box, double Value) const; // Axis space
	AActor* FindObstacle(const TArray<UBoxComponent*>& Boxes, double From, double To) const;
	void UpdateMotorSound();

	EXRMotorState State = EXRMotorState::Shut;
	bool bStarted = false; // Delay is over
	bool bLastOpening = false;
	double Wait = 0, NextBeep = 0, LastToggle = -1;
	int32 ObstructedCount = 0;
	UPROPERTY(Replicated, Transient) TObjectPtr<AActor> LastObstacle; // For viewers
	UPROPERTY(Transient) FXRLoopSound MotorLoop;
};
