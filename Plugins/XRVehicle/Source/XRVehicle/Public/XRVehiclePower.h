#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XRPartSound.h"
#include "XRVehiclePower.generated.h"

class AXRPushButton;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRPowerChanged, bool, bOn);

// The car's power, on or off. Place one per car. Over the network the host decides. Motor parts find it by themselves; lights and screens use OnPowerChanged
UCLASS(Blueprintable)
class XRVEHICLE_API AXRVehiclePower : public AActor
{
	GENERATED_BODY()
public:
	AXRVehiclePower();
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power") bool bStartOn = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power", meta=(ToolTip="Each press turns the power on or off")) TObjectPtr<AXRPushButton> StartButton;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power|Sound") TObjectPtr<USoundBase> OnSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power|Sound") TObjectPtr<USoundBase> OffSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power|Sound", meta=(ToolTip="Looping sound while the power is on, such as an idling engine. Heard from this Actor")) TObjectPtr<USoundBase> RunningSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power|Sound", meta=(Units="s", ClampMin="0", ToolTip="Running Sound begins this long after On Sound")) float RunningDelay = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power|Sound", meta=(DisplayName="Volume", ClampMin="0")) float SoundVolume = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Power|Sound", meta=(DisplayName="Attenuation", ToolTip="Softer with distance. Empty = as set in the sound itself")) TObjectPtr<USoundAttenuation> SoundAttenuation;
	UPROPERTY(BlueprintAssignable, Category="Power") FXRPowerChanged OnPowerChanged;

	UFUNCTION(BlueprintPure, Category="Power") bool IsOn() const { return bOn; }
	UFUNCTION(BlueprintCallable, Category="Power") void SetPower(bool bNewOn);
	UFUNCTION(BlueprintCallable, Category="Power") void TogglePower();

	// The only one in the level, nullptr if there is none or more than one
	static AXRVehiclePower* FindOnly(const UWorld* World, int32* OutCount = nullptr);
	// Two toggles this close are one: a trembling finger, or a button and a key at the same time
	static bool IsRepeat(const AActor& Actor, double& LastSeconds);
private:
	void Apply(bool bNewOn, bool bSound);
	UPROPERTY(Replicated, Transient) int8 NetOn = -1; // From the host. 0 = off, 1 = on, Running Sound not yet, 2 = on. -1 = nothing arrived yet
	bool bNetShown = false;
	bool bOn = false;
	double LastToggle = -1;
	double RunningWait = 0;
	UPROPERTY(Transient) FXRLoopSound Running;
};
