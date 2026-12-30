// Copyright GMTCK CX.
//
// UMRMarkerDebugComponent — the instrument for headset verification.
//
// Calibration cannot be judged by eye. When the car sits slightly wrong, the cause is either the
// marker pose the plugin reports, the LocalOffset authored in the profile, or the fitting maths —
// and without seeing the raw marker pose those three are indistinguishable. This draws the pose
// EXACTLY as the plugin reports it, with no transform applied, so the first of the three can be
// confirmed or ruled out on its own.
//
// Verifies:
//   * marker world-space assumption  — the drawn axes must sit on the physical marker
//   * detection lifecycle            — Detected fires once per ID per session; re-acquire is Moved
//   * Recalibrate                    — cycling marker tracking must produce a fresh Detected
//   * tracking mode                  — each marker's label shows Stationary / Dynamic as the plugin holds it now
//
// Enable with the console command `MR.DebugMarkers 1` or the control panel (Display > Marker axes and
// labels) — no input action or IMC wiring needed,
// and it works the same in PIE and in a packaged build on the headset.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MRMarkerDebugComponent.generated.h"

class UMRSubsystem;
class UTextRenderComponent;

USTRUCT()
struct FMRDebugMarker
{
	GENERATED_BODY()

	FVector  Position = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	FVector2D Size    = FVector2D::ZeroVector;

	/** Seconds since level start, so the log can be read as a timeline. */
	float LastUpdateTime = 0.0f;
	int32 MoveCount      = 0;
	bool  bLost          = false;

	/** In-world ID label, made the first time the marker is drawn. Owned by the pawn. */
	TWeakObjectPtr<UTextRenderComponent> Label;
};

UCLASS(ClassGroup = (MR), meta = (BlueprintSpawnableComponent), DisplayName = "MR Marker Debug")
class MRBASE_API UMRMarkerDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMRMarkerDebugComponent();

	/** Axis length for the drawn marker pose (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Debug") float AxisLength = 10.0f;

	/** Also draw the calibrated vehicle anchor, so marker and result can be compared side by side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Debug") bool bDrawVehicleAnchor = true;

	/** Letter height of the marker labels (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Debug", meta = (ClampMin = "0.5", ClampMax = "20.0"))
	float LabelSize = 2.5f;

	/** Same switch as MR.DebugMarkers, for the control panel and Blueprints. */
	UFUNCTION(BlueprintCallable, Category = "MR|Debug") static void SetMarkerDrawing(bool bOn);
	UFUNCTION(BlueprintPure, Category = "MR|Debug") static bool IsMarkerDrawingOn();

	/** Dumps every marker seen this session to the log. Console: MR.DumpMarkers */
	UFUNCTION(BlueprintCallable, Category = "MR|Debug") void DumpMarkers() const;
	TArray<int32> GetVisibleMarkerIds() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UMRSubsystem* GetMR() const;
	float Now() const;

	UFUNCTION() void HandleMarkerDetected(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size);
	UFUNCTION() void HandleMarkerMoved(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size);
	UFUNCTION() void HandleMarkerLost(int32 MarkerId);

	void Draw() const;

	/** Places each marker's ID and tracking-mode label facing the viewer, or hides them all. */
	void UpdateLabels(bool bVisible);
	UTextRenderComponent* CreateLabel();

	/** Every marker ID seen this session, including lost ones — losing the history hides the bug. */
	TMap<int32, FMRDebugMarker> Markers;

	UPROPERTY(Transient) TObjectPtr<UMRSubsystem> Subsystem;

	/** Whether labels were shown last frame, so switching off hides them once instead of every frame. */
	bool bLabelsShown = false;
};
