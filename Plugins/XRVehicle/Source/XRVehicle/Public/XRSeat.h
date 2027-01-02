#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XRSeat.generated.h"

class AXRPushButton;

// A place to look from. Put it where the eyes of a seated person are, arrow (+X) = straight ahead.
// Needs XR Seats on the Pawn. Place it in the level, or under the car in the Outliner
UCLASS(Blueprintable)
class XRVEHICLE_API AXRSeat : public AActor
{
	GENERATED_BODY()
public:
	AXRSeat();
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ToolTip="Each seat its own. The lowest one is where the person sits at the start")) int32 Number = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ToolTip="Pressing one of these moves the person here")) TArray<TObjectPtr<AXRPushButton>> Buttons;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat", meta=(ToolTip="For people who watch, see VR Spectator. Empty = the name in the Outliner")) FText ShownName;

	UFUNCTION(BlueprintPure, Category="Seat") FText GetShownName() const;
	// Eyes, always upright: a tilted seat must not tilt the room
	FTransform GetEyes() const;
	static AXRSeat* Find(const UWorld* World, int32 Number);
	static AXRSeat* FindStart(const UWorld* World);
#if WITH_EDITOR
	virtual void CheckForErrors() override;
	virtual void PreSave(FObjectPreSaveContext Context) override;
	void FindProblems(TArray<FString>& Out) const;
#endif
private:
	UFUNCTION() void ButtonPressed();
	UPROPERTY() FString SavedLabel; // A packaged program has no Outliner names
};
