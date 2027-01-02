#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "XRSeatsComponent.generated.h"

class APlayerCameraManager;
class AXRSeat;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FXRSeatChanged, AXRSeat*, Seat);

// Add to the Pawn next to the hands (VR Hands, or any other hand source) and a Camera. Goes to black, moves the Pawn from seat to seat, comes back.
// The Pawn moves by the way from one seat to the other, so body height and posture stay, and a calibrated car still fits.
// Over the network the host decides and everybody moves along: people in one room stay where they really are to each other
UCLASS(ClassGroup=(XR), meta=(BlueprintSpawnableComponent, DisplayName="XR Seats"))
class XRVEHICLE_API UXRSeatsComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UXRSeatsComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seats", meta=(ToolTip="Once the headset is worn, puts the eyes on the first seat. Turn off when something else places the Pawn, such as a calibration")) bool bPlaceEyes = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seats", meta=(EditCondition="bPlaceEyes", Units="cm", ToolTip="A viewer is placed here, seen from the seat, to not be inside the operator")) FVector ViewerOffset = FVector(-60, -70, 10);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seats", meta=(Units="s", ClampMin="0", ToolTip="To black, and the same time back")) float FadeSeconds = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seats", meta=(Units="s", ClampMin="0")) float BlackSeconds = 0.1f;
	// While the picture is black, on every PC: show or hide things for this seat here
	UPROPERTY(BlueprintAssignable, Category="Seats") FXRSeatChanged OnSeatChanged;

	// False = not now: already moving, already there, no seat, or only watching
	UFUNCTION(BlueprintCallable, Category="Seats") bool MoveTo(AXRSeat* Seat);
	UFUNCTION(BlueprintCallable, Category="Seats") bool MoveToNumber(int32 Number);
	// Eyes on the current seat again. Only with Place Eyes
	UFUNCTION(BlueprintCallable, Category="Seats") void Recenter();
	// Call after a calibration has put the Pawn where the person really is, at the first seat. Goes on to the current seat by itself
	UFUNCTION(BlueprintCallable, Category="Seats") void PawnWasPlaced();
	UFUNCTION(BlueprintPure, Category="Seats") AXRSeat* GetSeat() const { return Seat; }
	UFUNCTION(BlueprintPure, Category="Seats") bool IsMoving() const { return bMoving; }
	// Of the person at this PC
	UFUNCTION(BlueprintPure, Category="Seats", meta=(WorldContext="WorldContext")) static UXRSeatsComponent* FindLocal(const UObject* WorldContext);

private:
	bool IsLocal() const;
	void Begin(AXRSeat* To);
	void Advance(float DeltaSeconds);
	void Cancel();
	void PlaceWhenWorn(float DeltaSeconds);
	void SetHandsAway(bool bAway) const;
	void FadeOut();
	void FadeIn();

	UPROPERTY(Replicated, Transient) TObjectPtr<AXRSeat> Wanted; // Host decides. nullptr = never moved
	UPROPERTY(Transient) TObjectPtr<AXRSeat> Seat; // Where the Pawn is now
	UPROPERTY(Transient) TObjectPtr<AXRSeat> Goal; // While moving
	TWeakObjectPtr<APlayerCameraManager> Dark; // Must come back, also when the view has changed meanwhile
	bool bMoving = false, bArrived = false, bPlaced = false;
	int32 BlackFrames = 0;
	double Elapsed = 0, WornSeconds = 0;
};
