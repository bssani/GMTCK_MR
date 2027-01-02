// Copyright GMTCK CX.

#include "MRVarjoInputComponent.h"
#include "MRSubsystem.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRInput, Log, All);

UMRVarjoInputComponent::UMRVarjoInputComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// These are defaulted in C++, the rest are assigned in the BP per the convention above. What they
	// have in common: every one is plugin content that shipped inside /MRBase/, is already mapped in
	// IMC_Varjo, and that no Blueprint has ever pointed at — so defaulting here is what makes the key
	// work on a fresh clone with no BP wiring. A project can still override any of them on its own BP.
	static ConstructorHelpers::FObjectFinder<UInputAction>
		HandVisFinder(TEXT("/MRBase/Core/Input/Actions/IA_Varjo_HandVisualizationToggle"));
	if (HandVisFinder.Succeeded())
	{
		HandVisualizationToggleAction = HandVisFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputAction>
		RangeToggleFinder(TEXT("/MRBase/Core/Input/Actions/IA_Varjo_DepthTestRangeToggle"));
	if (RangeToggleFinder.Succeeded())
	{
		DepthRangeToggleAction = RangeToggleFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputAction>
		RangeNearFinder(TEXT("/MRBase/Core/Input/Actions/IA_Varjo_DepthTestRangeNearZ"));
	if (RangeNearFinder.Succeeded())
	{
		DepthRangeNearZAction = RangeNearFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputAction>
		RangeFarFinder(TEXT("/MRBase/Core/Input/Actions/IA_Varjo_DepthTestRangeFarZ"));
	if (RangeFarFinder.Succeeded())
	{
		DepthRangeFarZAction = RangeFarFinder.Object;
	}
}

float UMRVarjoInputComponent::DeltaSeconds() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetDeltaSeconds() : 0.0f;
}

UMRSubsystem* UMRVarjoInputComponent::GetMR() const
{
	if (const UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UMRSubsystem>();
		}
	}
	return nullptr;
}

void UMRVarjoInputComponent::SetupInput(UEnhancedInputComponent* EIC)
{
	if (!EIC)
	{
		UE_LOG(LogMRInput, Warning, TEXT("SetupInput called with null EnhancedInputComponent."));
		return;
	}

	// Add the mapping context via the owning pawn's local player.
	if (MappingContext)
	{
		if (const APawn* Pawn = Cast<APawn>(GetOwner()))
		{
			if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
			{
				if (ULocalPlayer* LP = PC->GetLocalPlayer())
				{
					if (UEnhancedInputLocalPlayerSubsystem* InputSys = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
					{
						InputSys->AddMappingContext(MappingContext, MappingPriority);
						AddedToInputSystem = InputSys;   // remembered so EndPlay can undo it
					}
				}
			}
		}
	}

	// Bind toggles. ETriggerEvent::Started = fire once on press.
	if (MRToggleAction)            { EIC->BindAction(MRToggleAction,            ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnMRToggle); }
	if (VRBackgroundToggleAction)  { EIC->BindAction(VRBackgroundToggleAction,  ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnVRBackgroundToggle); }
	if (ViewOffsetToggleAction)    { EIC->BindAction(ViewOffsetToggleAction,    ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnViewOffsetToggle); }
	if (DepthTestToggleAction)  { EIC->BindAction(DepthTestToggleAction,  ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnDepthTestToggle); }
	if (EnvDepthToggleAction)   { EIC->BindAction(EnvDepthToggleAction,   ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnEnvDepthToggle); }
	if (MaskToggleAction)       { EIC->BindAction(MaskToggleAction,       ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnMaskToggle); }
	if (MarkerToggleAction)     { EIC->BindAction(MarkerToggleAction,     ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnMarkerToggle); }
	if (HandVisualizationToggleAction) { EIC->BindAction(HandVisualizationToggleAction, ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnHandVisualizationToggle); }
	if (RecalibrateAction)      { EIC->BindAction(RecalibrateAction,      ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnRecalibrate); }
	if (PlaceVehicleAction)     { EIC->BindAction(PlaceVehicleAction,     ETriggerEvent::Started, this, &UMRVarjoInputComponent::OnPlaceVehicle); }

	// Depth range: Triggered on the bounds so holding the key sweeps them, while the key is held.
	if (DepthRangeToggleAction) { EIC->BindAction(DepthRangeToggleAction, ETriggerEvent::Started,   this, &UMRVarjoInputComponent::OnDepthRangeToggle); }
	if (DepthRangeNearZAction)  { EIC->BindAction(DepthRangeNearZAction,  ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnDepthRangeNearZ); }
	if (DepthRangeFarZAction)   { EIC->BindAction(DepthRangeFarZAction,   ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnDepthRangeFarZ); }

	if (CycleVehicleAction)
	{
		EIC->BindAction(CycleVehicleAction, ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnCycleVehicle);
		EIC->BindAction(CycleVehicleAction, ETriggerEvent::Completed, this, &UMRVarjoInputComponent::OnCycleVehicleReleased);
	}
	if (CycleManikinAction)
	{
		EIC->BindAction(CycleManikinAction, ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnCycleManikin);
		EIC->BindAction(CycleManikinAction, ETriggerEvent::Completed, this, &UMRVarjoInputComponent::OnCycleManikinReleased);
	}

	// Marker offset adjustment (fine-tuning calibration).
	if (OffsetAdjustXAction)   { EIC->BindAction(OffsetAdjustXAction,   ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnOffsetAdjustX); }
	if (OffsetAdjustYAction)   { EIC->BindAction(OffsetAdjustYAction,   ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnOffsetAdjustY); }
	if (OffsetAdjustZAction)   { EIC->BindAction(OffsetAdjustZAction,   ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnOffsetAdjustZ); }
	if (OffsetAdjustYawAction) { EIC->BindAction(OffsetAdjustYawAction, ETriggerEvent::Triggered, this, &UMRVarjoInputComponent::OnOffsetAdjustYaw); }
	if (OffsetSaveAction)      { EIC->BindAction(OffsetSaveAction,      ETriggerEvent::Started,   this, &UMRVarjoInputComponent::OnOffsetSave); }
	if (OffsetResetAction)     { EIC->BindAction(OffsetResetAction,     ETriggerEvent::Started,   this, &UMRVarjoInputComponent::OnOffsetReset); }
}

void UMRVarjoInputComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AddedToInputSystem && MappingContext)
	{
		AddedToInputSystem->RemoveMappingContext(MappingContext);
	}
	AddedToInputSystem = nullptr;

	Super::EndPlay(Reason);
}

void UMRVarjoInputComponent::OnMRToggle(const FInputActionValue&)         { if (UMRSubsystem* S = GetMR()) { S->ToggleMixedReality(); } }
void UMRVarjoInputComponent::OnVRBackgroundToggle(const FInputActionValue&) { if (UMRSubsystem* S = GetMR()) { S->ToggleVRBackground(); } }
void UMRVarjoInputComponent::OnViewOffsetToggle(const FInputActionValue&) { if (UMRSubsystem* S = GetMR()) { S->ToggleViewOffset(); } }
void UMRVarjoInputComponent::OnDepthTestToggle(const FInputActionValue&)  { if (UMRSubsystem* S = GetMR()) { S->ToggleDepthTest(); } }
void UMRVarjoInputComponent::OnEnvDepthToggle(const FInputActionValue&)   { if (UMRSubsystem* S = GetMR()) { S->ToggleEnvironmentDepthEstimation(); } }
void UMRVarjoInputComponent::OnMaskToggle(const FInputActionValue&)       { if (UMRSubsystem* S = GetMR()) { S->ToggleMasking(); } }
void UMRVarjoInputComponent::OnMarkerToggle(const FInputActionValue&)     { if (UMRSubsystem* S = GetMR()) { S->ToggleMarkerTracking(); } }
void UMRVarjoInputComponent::OnHandVisualizationToggle(const FInputActionValue&) { if (UMRSubsystem* S = GetMR()) { S->ToggleHandVisualization(); } }
void UMRVarjoInputComponent::OnRecalibrate(const FInputActionValue&)      { if (UMRSubsystem* S = GetMR()) { S->RequestRecalibrate(); } }
void UMRVarjoInputComponent::OnPlaceVehicle(const FInputActionValue&)     { if (UMRSubsystem* S = GetMR()) { S->RequestPlaceInFront(); } }

// ---------- Depth test range ----------

void UMRVarjoInputComponent::OnDepthRangeToggle(const FInputActionValue&)
{
	if (UMRSubsystem* S = GetMR()) { S->ToggleDepthTestRange(); }
}

void UMRVarjoInputComponent::OnDepthRangeNearZ(const FInputActionValue& Value)
{
	if (UMRSubsystem* S = GetMR())
	{
		S->AdjustDepthTestRange(Value.Get<float>() * DepthRangeAdjustSpeed * DeltaSeconds(), 0.0f);
	}
}

void UMRVarjoInputComponent::OnDepthRangeFarZ(const FInputActionValue& Value)
{
	if (UMRSubsystem* S = GetMR())
	{
		S->AdjustDepthTestRange(0.0f, Value.Get<float>() * DepthRangeAdjustSpeed * DeltaSeconds());
	}
}

// ---------- Viewer: vehicle cycling ----------

int32 UMRVarjoInputComponent::StepOnFlick(float AxisValue, bool& bLatched)
{
	const float Magnitude = FMath::Abs(AxisValue);

	if (!bLatched && Magnitude >= CycleThreshold)
	{
		bLatched = true;
		return AxisValue > 0.0f ? 1 : -1;
	}
	if (bLatched && Magnitude <= CycleReleaseThreshold)
	{
		bLatched = false;
	}
	return 0;
}

void UMRVarjoInputComponent::StepOnFlick(float AxisValue, bool& bLatched, EMRViewerAction Positive, EMRViewerAction Negative)
{
	const int32 Step = StepOnFlick(AxisValue, bLatched);
	if (Step != 0)
	{
		if (UMRSubsystem* S = GetMR())
		{
			S->RequestViewerAction(Step > 0 ? Positive : Negative);
		}
	}
}

void UMRVarjoInputComponent::OnCycleVehicle(const FInputActionValue& Value)
{
	StepOnFlick(Value.Get<float>(), bVehicleLatched, EMRViewerAction::NextVehicle, EMRViewerAction::PreviousVehicle);
}

// Ergonomics is a step relay rather than a EMRViewerAction, so it uses the bare latch.
void UMRVarjoInputComponent::OnCycleManikin(const FInputActionValue& Value)
{
	const int32 Step = StepOnFlick(Value.Get<float>(), bManikinLatched);
	if (Step != 0)
	{
		if (UMRSubsystem* S = GetMR()) { S->RequestErgonomicsStep(Step); }
	}
}

void UMRVarjoInputComponent::OnCycleVehicleReleased(const FInputActionValue&) { bVehicleLatched = false; }
void UMRVarjoInputComponent::OnCycleManikinReleased(const FInputActionValue&) { bManikinLatched = false; }

// ---------- Marker offset adjustment ----------

// The placement component lives on the vehicle rig, NOT on the pawn, so these used to find nothing:
// FindComponentByClass on the pawn always returned null and the keys silently did nothing. Every
// other placement action already goes through the subsystem — these now do too.

void UMRVarjoInputComponent::OnOffsetAdjustX(const FInputActionValue& Value)
{
	if (UMRSubsystem* S = GetMR())
	{
		const float Delta = Value.Get<float>() * OffsetAdjustSpeed * DeltaSeconds();
		S->RequestAdjustMarkerOffset(FVector(Delta, 0.0f, 0.0f), FRotator::ZeroRotator);
	}
}

void UMRVarjoInputComponent::OnOffsetAdjustY(const FInputActionValue& Value)
{
	if (UMRSubsystem* S = GetMR())
	{
		const float Delta = Value.Get<float>() * OffsetAdjustSpeed * DeltaSeconds();
		S->RequestAdjustMarkerOffset(FVector(0.0f, Delta, 0.0f), FRotator::ZeroRotator);
	}
}

void UMRVarjoInputComponent::OnOffsetAdjustZ(const FInputActionValue& Value)
{
	if (UMRSubsystem* S = GetMR())
	{
		const float Delta = Value.Get<float>() * OffsetAdjustSpeed * DeltaSeconds();
		S->RequestAdjustMarkerOffset(FVector(0.0f, 0.0f, Delta), FRotator::ZeroRotator);
	}
}

void UMRVarjoInputComponent::OnOffsetAdjustYaw(const FInputActionValue& Value)
{
	if (UMRSubsystem* S = GetMR())
	{
		const float Delta = Value.Get<float>() * OffsetAdjustSpeed * DeltaSeconds();
		S->RequestAdjustMarkerOffset(FVector::ZeroVector, FRotator(0.0f, Delta, 0.0f));
	}
}

void UMRVarjoInputComponent::OnOffsetSave(const FInputActionValue&)
{
	if (UMRSubsystem* S = GetMR()) { S->RequestSaveMarkerOffset(); }
}

void UMRVarjoInputComponent::OnOffsetReset(const FInputActionValue&)
{
	if (UMRSubsystem* S = GetMR()) { S->RequestResetMarkerOffset(); }
}
