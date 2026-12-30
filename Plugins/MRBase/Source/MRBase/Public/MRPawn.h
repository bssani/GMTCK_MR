// Copyright GMTCK CX.
//
// AMRPawn — MRBase base VR/MR pawn. Camera (HMD) + L/R motion controllers + the Varjo input layer.
// Hooks input in C++ (SetupPlayerInputComponent -> VarjoInput->SetupInput), so no BP input wiring.
// Hand and marker diagnostics accompany the desktop review controls.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "MRPawn.generated.h"

class UCameraComponent;
class UMotionControllerComponent;
class UMRVarjoInputComponent;
class UMRMaskingComponent;
class UMRMarkerDebugComponent;
class UMRHandDebugComponent;
class UMRHandInteractionComponent;
class UMRSpectatorComponent;
class UMRDesktopPanelComponent;
class UMRTuningWindowComponent;

UCLASS()
class MRBASE_API AMRPawn : public APawn
{
	GENERATED_BODY()

public:
	AMRPawn();

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Pawn") TObjectPtr<USceneComponent> VROrigin;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Pawn") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Pawn") TObjectPtr<UMotionControllerComponent> LeftController;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Pawn") TObjectPtr<UMotionControllerComponent> RightController;

	/** Thin input layer — assign IMC_Varjo + IA_Varjo_* on this component in the BP subclass. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Pawn") TObjectPtr<UMRVarjoInputComponent> VarjoInput;

	/** Applies masking state to PP_MR — assign the PP_MRParameters collection in the BP subclass. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Pawn") TObjectPtr<UMRMaskingComponent> Masking;

	/** Headset verification instrument. Draws raw marker poses; see MR.DebugMarkers. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Debug") TObjectPtr<UMRMarkerDebugComponent> MarkerDebug;

	/** Headset verification instrument. Draws the tracked hand skeleton; toggled with H. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Debug") TObjectPtr<UMRHandDebugComponent> HandDebug;

	/** Lets the tracked real hands push and grab virtual parts such as doors. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|Pawn") TObjectPtr<UMRHandInteractionComponent> HandInteraction;

	/** What the monitor shows: the headset mirror, a smoothed view, or an orbit of the vehicle. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|UI") TObjectPtr<UMRSpectatorComponent> Spectator;

	/** Operator's control window on the desktop monitor, beside the headset view. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|UI") TObjectPtr<UMRDesktopPanelComponent> DesktopPanel;

	/** Operator's tuning window: depth range, view offset, exposure, vehicle nudges as live numbers. MR.Tuning. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MR|UI") TObjectPtr<UMRTuningWindowComponent> TuningWindow;

};
