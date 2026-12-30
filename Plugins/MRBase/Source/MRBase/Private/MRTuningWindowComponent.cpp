// Copyright GMTCK CX.

#include "MRTuningWindowComponent.h"
#include "MRPanelUI.h"
#include "SMRControlPanel.h"
#include "SMRAdvancedPanel.h"
#include "MRControlPanelWidget.h"
#include "MRPlacementComponent.h"
#include "MRMarkerDoor.h"
#include "MRMarkerProfile.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "MRMarkerDebugComponent.h"
#include "MRSubsystem.h"
#include "MRTuningSubsystem.h"
#include "MRVarjoInputComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "IXRTrackingSystem.h"
#include "TimerManager.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "MRTuning"

DEFINE_LOG_CATEGORY_STATIC(LogMRTuningWindow, Log, All);

static FAutoConsoleCommandWithWorld GMRTuningWindow(
	TEXT("MR.Tuning"),
	TEXT("Open or close the tuning window."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			if (UMRTuningWindowComponent* Tuning = Pawn->FindComponentByClass<UMRTuningWindowComponent>())
			{
				Tuning->ToggleWindow();
			}
		}
	}));

namespace
{
	float AsValue(bool bOn) { return bOn ? 1.0f : 0.0f; }

	/** 노출 조정에 사용할 Unbound 볼륨 찾음. */
	APostProcessVolume* FindUnboundVolume(UWorld* World)
	{
		if (World)
		{
			for (TActorIterator<APostProcessVolume> It(World); It; ++It)
			{
				if (It->bUnbound)
				{
					return *It;
				}
			}
		}
		return nullptr;
	}
}

UMRTuningWindowComponent::UMRTuningWindowComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	WindowTitle = LOCTEXT("WindowTitle", "MR Control");
	CalibrationMessage = LOCTEXT("CalibrationReady", "Sit in the driver seat and face straight ahead. Align once, fine-adjust, confirm and save. Later sessions restore from markers.");
}

UMRTuningSubsystem* UMRTuningWindowComponent::GetTuning() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UMRTuningSubsystem>() : nullptr;
}

void UMRTuningWindowComponent::BeginPlay()
{
	Super::BeginPlay();
	CaptureExposureBaseline();
	if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (UMRSubsystem* MR = GI->GetSubsystem<UMRSubsystem>()) { MR->OnPlaceRequested.AddDynamic(this, &UMRTuningWindowComponent::HandleManualPlacementRequest); MR->OnMixedRealityChanged.AddDynamic(this, &UMRTuningWindowComponent::HandleDisplayModeChanged); bExposureModeMR = MR->IsMixedRealityOn(); }
	}

	if (UMRTuningSubsystem* Tuning = GetTuning())
	{
		// 기능 등록이 바뀌면 열린 창도 갱신함.
		TunablesChangedHandle = Tuning->OnTunablesChanged.AddUObject(this, &UMRTuningWindowComponent::RebuildContent);
	}
	RegisterCoreTunables();
	if (UGameInstance* GI = GetWorld()->GetGameInstance()) { if (UMRSubsystem* MR = GI->GetSubsystem<UMRSubsystem>()) { MR->StartHeadsetSessionWait(); } }
	RebuildContent(); // 창이 먼저 열렸어도 등록한 설정 반영함.

	if (bOpenOnBeginPlay)
	{
		OpenWindow();
	}
}

void UMRTuningWindowComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	// PIE 종료 시 Slate 창도 닫음.
	CancelInitialAlignment();
	CloseWindow();
	if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (UMRSubsystem* MR = GI->GetSubsystem<UMRSubsystem>()) { MR->OnPlaceRequested.RemoveDynamic(this, &UMRTuningWindowComponent::HandleManualPlacementRequest); MR->OnMixedRealityChanged.RemoveDynamic(this, &UMRTuningWindowComponent::HandleDisplayModeChanged); }
	}

	if (UMRTuningSubsystem* Tuning = GetTuning())
	{
		Tuning->OnTunablesChanged.Remove(TunablesChangedHandle);
		Tuning->UnregisterOwner(this);
	}
	Super::EndPlay(Reason);
}

void UMRTuningWindowComponent::RegisterCoreTunables()
{
	UMRTuningSubsystem* Tuning = GetTuning();
	UWorld* World = GetWorld();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UMRSubsystem* Subsystem = GI ? GI->GetSubsystem<UMRSubsystem>() : nullptr;
	if (!Tuning || !Subsystem)
	{
		return;
	}

	const TWeakObjectPtr<UMRSubsystem> Weak(Subsystem);
	auto Make = [this](FName Id, const FText& Category, const FText& Label, EMRTunableKind Kind)
	{
		FMRTunable Tunable;
		Tunable.Id = Id;
		Tunable.Category = Category;
		Tunable.Label = Label;
		Tunable.Kind = Kind;
		Tunable.Owner = this;
		return Tunable;
	};

	{
		FMRTunable T = Make("MR.StartInMR", FText::GetEmpty(), FText::GetEmpty(), EMRTunableKind::Bool);
		T.Default = 1.f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->bStartInMR) : 1.f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->bStartInMR = V > 0.5f; } };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Diagnostics.DynamicMarkers", FText::GetEmpty(), FText::GetEmpty(), EMRTunableKind::Bool);
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->IsDynamicMarkersOn()) : 0.f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetDynamicMarkers(V > 0.5f); } };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Vehicle.ResetGroupAlignment", FText::GetEmpty(), FText::GetEmpty(), EMRTunableKind::Action);
		T.Invoke = [this] { ResetSharedAlignment(); };
		T.IsEnabled = [this] { const UMRPlacementComponent* P = FindPlacement(); return P && !P->GetAlignmentGroup().IsNone(); };
		Tuning->Register(MoveTemp(T));
	}

	// 실물 화면
	const FText MR = LOCTEXT("CatMR", "Mixed reality");
	{
		FMRTunable T = Make("MR.MixedReality", MR, LOCTEXT("MixedReality", "Mixed reality (passthrough)"), EMRTunableKind::Bool);
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->IsMixedRealityOn()) : 0.0f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetMixedReality(V > 0.5f); } };
		T.IsEnabled = [Weak] { return Weak.IsValid() && Weak->IsMixedRealitySupported(); };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("MR.VRBackground", MR, FText::GetEmpty(), EMRTunableKind::Bool);
		T.Default = 1.f;
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->bRequestedVRBackground) : 0.0f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetRequestedVRBackground(V > 0.5f); } };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("MR.Masking", MR, FText::GetEmpty(), EMRTunableKind::Bool);
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->IsMaskingOn()) : 0.0f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetMasking(V > 0.5f); } };

		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("MR.ViewOffset", MR, FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 0.0f; T.Max = 1.0f; T.Delta = 0.05f; T.Default = 1.0f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? Weak->RequestedViewOffset : 0.0f; };
		T.Set = [Weak](float V)
		{
			if (Weak.IsValid())
			{
				Weak->RequestedViewOffset=V;
				if (Weak->IsMixedRealityOn()) { Weak->TransitionViewOffset(V,Weak->ViewOffsetTransitionSeconds); }
			}
		};

		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("MR.ViewOffsetGlide", MR, FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 0.0f; T.Max = 2.0f; T.Delta = 0.05f; T.Default = 0.5f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? Weak->ViewOffsetTransitionSeconds : 0.0f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->ViewOffsetTransitionSeconds = V; } };

		Tuning->Register(MoveTemp(T));
	}

	// 깊이
	const FText Depth = LOCTEXT("CatDepth", "Depth");
	{
		FMRTunable T = Make("Depth.Test", Depth, FText::GetEmpty(), EMRTunableKind::Bool);
		T.Default = 0.f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->bRequestedDepthTest) : 0.0f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetDepthTest(V > 0.5f); } };

		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Depth.Range", Depth, LOCTEXT("DepthRange", "Limit depth test to range"), EMRTunableKind::Bool);
		T.Default = 1.0f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->IsDepthTestRangeOn()) : 0.0f; };
		T.Set = [Weak](float V)
		{
			if (Weak.IsValid()) { Weak->SetDepthTestRange(V > 0.5f, Weak->GetDepthTestRangeNearZ(), Weak->GetDepthTestRangeFarZ()); }
		};

		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Depth.NearZ", Depth, FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 0.0f; T.Max = 2.0f; T.Delta = 0.01f; T.Default = 0.0f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? Weak->GetDepthTestRangeNearZ() : 0.0f; };
		T.Set = [Weak](float V)
		{
			if (Weak.IsValid()) { Weak->SetDepthTestRange(true, V, Weak->GetDepthTestRangeFarZ()); }
		};

		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Depth.FarZ", Depth, FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 0.05f; T.Max = 10.0f; T.Delta = 0.05f; T.Default = 0.75f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? Weak->GetDepthTestRangeFarZ() : 0.0f; };
		T.Set = [Weak](float V)
		{
			if (Weak.IsValid()) { Weak->SetDepthTestRange(true, Weak->GetDepthTestRangeNearZ(), V); }
		};

		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Depth.EnvEstimation", Depth, FText::GetEmpty(), EMRTunableKind::Bool);
		T.Default = 1.f; T.bPersist = true;
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->bRequestedEnvironmentDepth) : 0.0f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetEnvironmentDepthEstimation(V > 0.5f); } };

		Tuning->Register(MoveTemp(T));
	}

	// 모드별 가상 노출을 저장함. 렌더러 구성은 유지함.
	for (bool bMR : { true, false })
	{
		FMRTunable T = Make(bMR ? FName("Display.MRExposure") : FName("Display.VRExposure"), LOCTEXT("CatDisplay", "Visual quality"), FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = -6.f; T.Max = 6.f; T.Delta = 0.1f; T.bPersist = true;
		T.Get = [this, bMR] { return GetExposurePreset(bMR); };
		T.Set = [this, bMR](float V) { SetExposurePreset(bMR, V); };
		T.IsEnabled = [this] { return FindUnboundVolume(GetWorld()) != nullptr; };
		Tuning->Register(MoveTemp(T));
	}
	HandleDisplayModeChanged(bExposureModeMR);

	// 배치 메뉴와 콘솔에서 같은 기능 사용함.
	{
		FMRTunable T = Make("Vehicle.PlaceInFront", FText::GetEmpty(), FText::GetEmpty(), EMRTunableKind::Action);
		T.Invoke = [Weak] { if (Weak.IsValid()) { Weak->RequestPlaceInFront(); } };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Doors.SetClosed", FText::GetEmpty(), FText::GetEmpty(), EMRTunableKind::Action);
		T.Invoke = [this] { DoorsMessage = AMRMarkerDoor::SetAllClosed(GetWorld()); };
		T.Text = [this] { return DoorsMessage; };
		T.IsEnabled = [this] { return GetWorld() && TActorIterator<AMRMarkerDoor>(GetWorld()); };
		Tuning->Register(MoveTemp(T));
	}
	const FText Diagnostics = LOCTEXT("CatDiagnostics", "Tracking diagnostics");
	{
		FMRTunable T = Make("Diagnostics.MarkerTracking", Diagnostics, FText::GetEmpty(), EMRTunableKind::Bool);
		T.Default = 1.f;
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->bRequestedMarkerTracking) : 0.f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetMarkerTracking(V > 0.5f); } };

		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Diagnostics.HandSkeleton", Diagnostics, FText::GetEmpty(), EMRTunableKind::Bool);
		T.Get = [Weak] { return Weak.IsValid() ? AsValue(Weak->IsHandVisualizationOn()) : 0.f; };
		T.Set = [Weak](float V) { if (Weak.IsValid()) { Weak->SetHandVisualization(V > 0.5f); } };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Diagnostics.MarkerLabels", Diagnostics, FText::GetEmpty(), EMRTunableKind::Bool);
		T.Get = [] { return AsValue(UMRMarkerDebugComponent::IsMarkerDrawingOn()); };
		T.Set = [](float V) { UMRMarkerDebugComponent::SetMarkerDrawing(V > 0.5f); };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Diagnostics.MRState", Diagnostics, FText::GetEmpty(), EMRTunableKind::Action);
		T.Invoke = [Weak] { if (Weak.IsValid()) { Weak->DumpMRState(); } };
		Tuning->Register(MoveTemp(T));
	}

	// 입력
	if (UMRVarjoInputComponent* Input = GetOwner() ? GetOwner()->FindComponentByClass<UMRVarjoInputComponent>() : nullptr)
	{
		const TWeakObjectPtr<UMRVarjoInputComponent> WeakInput(Input);
		FMRTunable T = Make("Input.OffsetAdjustSpeed", FText::GetEmpty(), FText::GetEmpty(), EMRTunableKind::Float);
		T.Min = 0.5f; T.Max = 200.0f; T.Delta = 1.0f; T.Default = 10.0f; T.bPersist = true;
		T.Get = [WeakInput] { return WeakInput.IsValid() ? WeakInput->OffsetAdjustSpeed : 0.0f; };
		T.Set = [WeakInput](float V) { if (WeakInput.IsValid()) { WeakInput->OffsetAdjustSpeed = V; } };
		Tuning->Register(MoveTemp(T));
	}
}

void UMRTuningWindowComponent::CaptureExposureBaseline()
{
	APostProcessVolume* Volume = FindUnboundVolume(GetWorld());
	if (Volume && Volume != ExposureVolume.Get())
	{
		// 레벨 기준값은 프리셋 적용 전에 보관함.
		ExposureVolume = Volume;
		BaselineExposure = Volume->Settings.AutoExposureBias;
		bBaselineExposureOverride = Volume->Settings.bOverride_AutoExposureBias;
	}
}

float UMRTuningWindowComponent::GetExposurePreset(bool bMR) const
{
	return (bMR ? bHasMRExposure : bHasVRExposure) ? (bMR ? MRExposure : VRExposure) : BaselineExposure;
}

void UMRTuningWindowComponent::SetExposurePreset(bool bMR, float Value)
{
	(bMR ? MRExposure : VRExposure) = Value;
	(bMR ? bHasMRExposure : bHasVRExposure) = true;
	if (bMR == bExposureModeMR) { HandleDisplayModeChanged(bExposureModeMR); }
}

void UMRTuningWindowComponent::HandleDisplayModeChanged(bool bMixedReality)
{
	bExposureModeMR = bMixedReality;
	CaptureExposureBaseline();
	if (APostProcessVolume* Volume = ExposureVolume.Get())
	{
		const bool bHasPreset = bMixedReality ? bHasMRExposure : bHasVRExposure;
		Volume->Settings.bOverride_AutoExposureBias = bHasPreset || bBaselineExposureOverride;
		Volume->Settings.AutoExposureBias = GetExposurePreset(bMixedReality);
	}
}

bool UMRTuningWindowComponent::IsWindowOpen() const
{
	return Window.IsValid();
}

TSharedRef<SWidget> UMRTuningWindowComponent::BuildPanel()
{
	if (!ControlWidget && GetWorld() && GetWorld()->GetGameInstance())
	{
		ControlWidget = CreateWidget<UMRControlPanelWidget>(GetWorld(), UMRControlPanelWidget::StaticClass());
	}
	return SNew(SMRControlPanel).Control(this).Tuning(GetTuning()).Viewer(ControlWidget);
}

void UMRTuningWindowComponent::SelectPage(EMRControlPage Page)
{
	if (Page > EMRControlPage::Calibration) { return; }
	ResetDeadline = 0.0;
	ActivePage = Page;
}

UMRPlacementComponent* UMRTuningWindowComponent::FindPlacement() const
{
	if (CachedPlacement.IsValid() && CachedPlacement->GetWorld() == GetWorld()
		&& IsValid(CachedPlacement->GetOwner()) && !CachedPlacement->GetOwner()->IsActorBeingDestroyed()
		&& CachedPlacement->IsRegistered()) { return CachedPlacement.Get(); }
	CachedPlacement.Reset();
	if (GetWorld())
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->IsActorBeingDestroyed())
			{
				if (UMRPlacementComponent* Placement = It->FindComponentByClass<UMRPlacementComponent>(); Placement && Placement->IsRegistered()) { CachedPlacement = Placement; return Placement; }
			}
		}
	}
	return nullptr;
}

int32 UMRTuningWindowComponent::GetCalibrationPhase() const
{
	if (CalibrationPhase == 0) { return 0; }
	const UMRPlacementComponent* Placement = FindPlacement();
	const UMRVehicleLoaderComponent* Loader = Placement && Placement->GetOwner() ? Placement->GetOwner()->FindComponentByClass<UMRVehicleLoaderComponent>() : nullptr;
	const TWeakObjectPtr<UMRVehicleProfile> CurrentVehicleProfile(Loader ? Loader->Profile.Get() : nullptr);
	const TWeakObjectPtr<AActor> CurrentVehicle(Loader ? Loader->GetSpawnedVehicle() : nullptr);
	if (!Placement || Placement != CalibrationPlacement.Get() || Placement->MarkerProfile.Get() != CalibrationProfile.Get()
		|| !CurrentVehicleProfile.HasSameIndexAndSerialNumber(CalibrationVehicleProfile)
		|| !CurrentVehicle.HasSameIndexAndSerialNumber(CalibrationVehicle))
	{
		CalibrationPhase = 0;
		CalibrationMessage = LOCTEXT("SessionChanged", "Vehicle or profile changed. Start calibration again.");
		return 0;
	}
	if (CalibrationPhase == 2 && Placement->WasLastCalibrationSaveSuccessful()) { CalibrationPhase = 3; }
	if (CalibrationPhase >= 2)
	{
		const AActor* Root = Placement->VehicleRoot ? Placement->VehicleRoot.Get() : Placement->GetOwner();
		if ((!Placement->bCalibrated && !Placement->IsManualAlignment()) || !IsValid(Root)
			|| !Root->GetActorTransform().Equals(ConfirmedPose, 0.001f)
			|| (CalibrationPhase == 2 && (Placement->IsManualAlignment() || (!Placement->GetAlignmentGroup().IsNone() && !Placement->HasSavedAlignment()))
				&& !Placement->HasAlignmentCapture()))
		{
			CalibrationPhase = 1;
			CalibrationMessage = LOCTEXT("PoseChanged", "Placement changed. Confirm alignment again.");
		}
	}
	return CalibrationPhase;
}

FText UMRTuningWindowComponent::GetCalibrationMessage() const
{
	GetCalibrationPhase();
	if (IsInitialAlignmentPending())
	{
		const float Remaining = GetWorld()->GetTimerManager().GetTimerRemaining(InitialAlignmentTimer);
		return FText::FromString(FString::Printf(TEXT("Sit naturally and face straight ahead. Aligning in %d..."), FMath::Max(1, FMath::CeilToInt(Remaining))));
	}
	const UMRPlacementComponent* Placement = FindPlacement();
	if (Placement && (Placement->HasAlignmentCapture() || !Placement->GetAlignmentSaveMessage().IsEmpty())) { return Placement->GetAlignmentProgress(); }
	if (!CalibrationMessage.IsEmpty()) { return CalibrationMessage; }
	if (Placement && (Placement->WasLastCalibrationSaveSuccessful() || !Placement->bCalibrated)) { return Placement->GetAlignmentProgress(); }
	if (Placement && Placement->bCalibrated && !Placement->IsManualAlignment() && Placement->HasSavedAlignment() && CalibrationPhase == 0)
	{
		return Placement->GetAlignmentProgress();
	}
	if (Placement && CalibrationPhase == 2 && (Placement->IsManualAlignment() || Placement->HasAlignmentCapture()))
	{
		if (bAlignmentSaveFailed) { return CalibrationMessage; }
		return FText::FromString(FString::Printf(TEXT("Not saved yet. Observe each configured marker: %d / %d captured. Press Enter or select Save Alignment when ready."),
			Placement->GetCapturedAlignmentMarkerCount(), Placement->GetRequiredAlignmentMarkerCount()));
	}
	return CalibrationMessage;
}

FText UMRTuningWindowComponent::GetAlignmentState(const UMRVehicleLoaderComponent* Loader, EMRAlignmentTone& OutTone) const
{
	const UMRPlacementComponent* Placement = FindPlacement();
	const TCHAR* State = TEXT("Alignment pending");
	OutTone = EMRAlignmentTone::Pending;
	if (Loader && Loader->GetSpawnedVehicle())
	{
		OutTone = EMRAlignmentTone::Attention;
		if (IsInitialAlignmentPending()) { State = TEXT("Alignment in progress"); }
		else if (Placement && Placement->HasAlignmentCapture()) { State = TEXT("Saving alignment"); }
		else if (GetCalibrationPhase() == 2) { State = TEXT("Alignment confirmed; save pending"); }
		else if (Placement && Placement->IsManualAlignment()) { State = TEXT("Manual alignment; confirmation pending"); }
		else if (Placement && Placement->bCalibrated) { State = TEXT("Aligned"); OutTone = EMRAlignmentTone::Aligned; }
		else { OutTone = EMRAlignmentTone::Pending; }
	}
	if (HasCalibrationError()) { OutTone = EMRAlignmentTone::Error; }
	return FText::FromString(State);
}

FText UMRTuningWindowComponent::GetAlignmentStatus(const UMRVehicleLoaderComponent* Loader) const
{
	const FString Vehicle = Loader && Loader->Profile && Loader->GetSpawnedVehicle() ? Loader->Profile->DisplayName.ToString() : TEXT("No vehicle loaded");
	EMRAlignmentTone Tone;
	const FString State = GetAlignmentState(Loader, Tone).ToString();
	const FString Detail = HasCalibrationError() ? TEXT("   |   ") + GetCalibrationMessage().ToString() : FString();
	return FText::FromString(FString::Printf(TEXT("%s   |   %s%s"), *Vehicle, *State, *Detail));
}

bool UMRTuningWindowComponent::IsSharedAlignmentResetArmed() const
{
	const UMRPlacementComponent* Placement = FindPlacement();
	return GetWorld() && Placement && Placement == ResetPlacement.Get() && !ResetGroup.IsNone()
		&& Placement->GetAlignmentGroup() == ResetGroup && GetWorld()->GetRealTimeSeconds() < ResetDeadline;
}

FText UMRTuningWindowComponent::GetSharedAlignmentResetLabel() const
{
	return IsSharedAlignmentResetArmed()
		? FText::Format(LOCTEXT("ResetGroupConfirm", "Click again to delete shared alignment for group {0}"), FText::FromName(ResetGroup))
		: LOCTEXT("ResetGroupAlignment", "Reset Group Alignment");
}

void UMRTuningWindowComponent::ResetSharedAlignment()
{
	GetCalibrationPhase();
	UMRPlacementComponent* Placement = FindPlacement();
	if (!Placement || Placement->GetAlignmentGroup().IsNone()) { ResetDeadline = 0.0; return; }
	if (!IsSharedAlignmentResetArmed())
	{
		ResetPlacement = Placement;
		ResetGroup = Placement->GetAlignmentGroup();
		// 일시정지·시간 배율에 영향받지 않음.
		ResetDeadline = GetWorld()->GetRealTimeSeconds() + 5.0;
		return;
	}
	ResetDeadline = 0.0;
	if (!Placement->TryResetCalibrationToAuthored())
	{
		CalibrationMessage = Placement->GetAlignmentStorageMessage();
		return;
	}
	CancelInitialAlignment();
	CalibrationPhase = 0;
	bAlignmentSaveFailed = false;
	CalibrationMessage = LOCTEXT("GroupReset", "Shared alignment reset. Align, confirm and save this group again.");
}

void UMRTuningWindowComponent::StartCalibration()
{
	UMRPlacementComponent* Placement = FindPlacement();
	if (!Placement || !Placement->MarkerProfile)
	{
		CalibrationPhase = 0;
		CalibrationMessage = LOCTEXT("NoPlacement", "Load a vehicle and marker profile first.");
		return;
	}
	CancelInitialAlignment();
	CaptureSessionIdentity(Placement);
	CalibrationPhase = 1;
	CalibrationMessage = LOCTEXT("CalibrationStarted", "Keep the markers visible and check vehicle alignment.");
	Placement->Recalibrate();
}

void UMRTuningWindowComponent::HandleManualPlacementRequest()
{
	CancelInitialAlignment();
	CalibrationPhase = 0;
	CalibrationMessage = LOCTEXT("ManualPlacement", "Manual placement. Adjust the vehicle, then confirm alignment and capture the configured markers.");
}

void UMRTuningWindowComponent::CaptureSessionIdentity(UMRPlacementComponent* Placement)
{
	CalibrationPlacement = Placement;
	CalibrationProfile = Placement->MarkerProfile;
	const UMRVehicleLoaderComponent* Loader = Placement->GetOwner() ? Placement->GetOwner()->FindComponentByClass<UMRVehicleLoaderComponent>() : nullptr;
	CalibrationVehicleProfile = Loader ? Loader->Profile.Get() : nullptr;
	CalibrationVehicle = Loader ? Loader->GetSpawnedVehicle() : nullptr;
}

bool UMRTuningWindowComponent::CanStartInitialAlignment() const
{
	const UMRPlacementComponent* Placement = FindPlacement();
	FTransform Eye;
	return Placement && Placement->Mode == EMRPlacementMode::MarkerAnchor && Placement->GetDriverEyeWorld(Eye)
		&& Placement->MarkerProfile && Placement->GetRequiredAlignmentMarkerCount() > 0;
}

bool UMRTuningWindowComponent::IsInitialAlignmentPending() const
{
	return GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(InitialAlignmentTimer);
}

void UMRTuningWindowComponent::CancelInitialAlignment()
{
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(InitialAlignmentTimer); }
}

void UMRTuningWindowComponent::StartInitialAlignment()
{
	if (IsInitialAlignmentPending())
	{
		CancelInitialAlignment();
		CalibrationMessage = LOCTEXT("InitialCancelled", "Initial alignment cancelled. Vehicle position kept.");
		return;
	}
	if (!CanStartInitialAlignment() || !GetWorld())
	{
		CalibrationMessage = LOCTEXT("EyeMissing", "Load a vehicle, enable its Driver Eye Reference and configure calibration marker IDs.");
		return;
	}
	UMRPlacementComponent* Placement = FindPlacement();
	CaptureSessionIdentity(Placement);
	InitialEyeReference = CalibrationVehicleProfile->DriverEyeReference;
	InitialModelOffset = CalibrationVehicleProfile->VehicleRootOffset;
	InitialModelClass = CalibrationVehicleProfile->VehicleActor.ToSoftObjectPath();
	const AActor* Root = Placement->VehicleRoot ? Placement->VehicleRoot.Get() : Placement->GetOwner();
	InitialVehicleRelativePose = CalibrationVehicle->GetActorTransform().GetRelativeTransform(Root->GetActorTransform());
	CalibrationPhase = 1;
	GetWorld()->GetTimerManager().SetTimer(InitialAlignmentTimer, this, &UMRTuningWindowComponent::FinishInitialAlignment, 3.f, false);
}

void UMRTuningWindowComponent::FinishInitialAlignment()
{
	const UMRPlacementComponent* Placement = FindPlacement();
	const AActor* Root = Placement ? (Placement->VehicleRoot ? Placement->VehicleRoot.Get() : Placement->GetOwner()) : nullptr;
	if (GetCalibrationPhase() != 1 || !CanStartInitialAlignment() || !IsValid(Root) || !CalibrationVehicleProfile.IsValid()
		|| !CalibrationVehicleProfile->DriverEyeReference.Equals(InitialEyeReference, 0.001f)
		|| !CalibrationVehicleProfile->VehicleRootOffset.Equals(InitialModelOffset, 0.001f)
		|| CalibrationVehicleProfile->VehicleActor.ToSoftObjectPath() != InitialModelClass
		|| !CalibrationVehicle.IsValid()
		|| !CalibrationVehicle->GetActorTransform().GetRelativeTransform(Root->GetActorTransform()).Equals(InitialVehicleRelativePose, 0.001f))
	{
		CalibrationMessage = LOCTEXT("InitialSessionChanged", "Vehicle or reference changed. Start initial alignment again.");
		return;
	}
	FQuat Rotation;
	FVector Position;
	if (!GEngine || !GEngine->XRSystem.IsValid() || !GEngine->XRSystem->HasValidTrackingPosition()
		|| !GEngine->XRSystem->IsTracking(IXRTrackingSystem::HMDDeviceId)
		|| !GEngine->XRSystem->GetCurrentPose(IXRTrackingSystem::HMDDeviceId, Rotation, Position))
	{
		CalibrationMessage = LOCTEXT("HeadNotTracked", "Headset position is not tracked. Vehicle position kept; retry when tracking is valid.");
		return;
	}
	const FTransform HeadWorld = FTransform(Rotation, Position) * GEngine->XRSystem->GetTrackingToWorldTransform();
	if (FindPlacement()->AlignToDriverEyePose(HeadWorld))
	{
		CalibrationMessage = LOCTEXT("EyeAligned", "Initial alignment complete. Adjust against the physical rig, then confirm alignment.");
	}
}

void UMRTuningWindowComponent::PlaceManually()
{
	if (UMRTuningSubsystem* Registry = GetTuning()) { Registry->InvokeTunable("Vehicle.PlaceInFront"); }
}

bool UMRTuningWindowComponent::CanConfirmCalibration() const
{
	const UMRPlacementComponent* Placement = FindPlacement();
	return Placement && !IsInitialAlignmentPending() && (GetCalibrationPhase() <= 1)
		&& (Placement->IsManualAlignment() || (CalibrationPhase == 1 && Placement->bCalibrated));
}

bool UMRTuningWindowComponent::ConfirmCalibration()
{
	if (!FindPlacement() || IsInitialAlignmentPending()) { return false; }
	RequestAlignmentSave();
	return FindPlacement()->HasAlignmentCapture() || FindPlacement()->WasLastCalibrationSaveSuccessful();
}

bool UMRTuningWindowComponent::CanSaveCalibration() const
{
	const UMRPlacementComponent* Placement = FindPlacement();
	const UMRVehicleLoaderComponent* Loader = Placement && Placement->GetOwner() ? Placement->GetOwner()->FindComponentByClass<UMRVehicleLoaderComponent>() : nullptr;
	return Loader && IsValid(Loader->GetSpawnedVehicle()) && Placement && !IsInitialAlignmentPending() && !Placement->HasAlignmentCapture()
		&& (Placement->IsManualAlignment() || Placement->bCalibrated);
}

void UMRTuningWindowComponent::RequestAlignmentSave()
{
	UMRPlacementComponent* Placement = FindPlacement();
	if (!Placement) { CalibrationMessage = LOCTEXT("SaveNoPlacement", "Not saved. Load a vehicle and marker profile first."); return; }
	CancelInitialAlignment();
	const bool bSaved = Placement->RequestAlignmentSave();
	CaptureSessionIdentity(Placement);
	const AActor* Root = Placement->VehicleRoot ? Placement->VehicleRoot.Get() : Placement->GetOwner();
	if (IsValid(Root)) { ConfirmedPose = Root->GetActorTransform(); }
	CalibrationPhase = bSaved ? 3 : Placement->HasAlignmentCapture() ? 2 : 1;
	bAlignmentSaveFailed = !bSaved && Placement->CanSaveAlignment();
	CalibrationMessage = Placement->GetAlignmentSaveMessage();
}

bool UMRTuningWindowComponent::SaveCalibration()
{
	if (!CanSaveCalibration()) { return false; }
	RequestAlignmentSave();
	return FindPlacement()->WasLastCalibrationSaveSuccessful();
}

void UMRTuningWindowComponent::RebuildContent()
{
	if (Window.IsValid()) { Window->SetContent(BuildPanel()); }
	if (AdvancedWindow.IsValid()) { AdvancedWindow->SetContent(SNew(SMRAdvancedPanel).Control(this).Tuning(GetTuning())); }
}

void UMRTuningWindowComponent::OpenWindow()
{
	if (Window.IsValid())
	{
		Window->BringToFront();
		return;
	}

	// Slate를 사용할 수 없으면 창을 열지 않음.
	if (!FApp::CanEverRender() || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogMRTuningWindow, Log, TEXT("Tuning window skipped: this build has no Slate application."));
		return;
	}

	Window = SNew(SWindow)
		.Title(WindowTitle)
		.ClientSize(WindowSize)
		.ScreenPosition(WindowPosition)
		.AutoCenter(EAutoCenter::None)
		.SupportsMaximize(true)
		.SupportsMinimize(true);

	Window->SetContent(BuildPanel());

	// X로 닫으면 창 참조도 비움.
	Window->SetOnWindowClosed(FOnWindowClosed::CreateWeakLambda(this, [this](const TSharedRef<SWindow>&) { Window.Reset(); CloseWindow(); }));

	FSlateApplication::Get().AddWindow(Window.ToSharedRef(), /*bShowImmediately*/ true);

	UE_LOG(LogMRTuningWindow, Log, TEXT("Tuning window opened (%d rows)."),
		GetTuning() ? GetTuning()->GetTunables().Num() : 0);
}

void UMRTuningWindowComponent::CloseWindow()
{
	ResetDeadline = 0.0;
	if (AdvancedWindow.IsValid())
	{
		AdvancedWindow->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
		AdvancedWindow->RequestDestroyWindow(); AdvancedWindow.Reset(); bAdvancedVisible = false;
	}
	if (Window.IsValid())
	{
		Window->SetOnWindowClosed(FOnWindowClosed());   // 종료 중 콜백 재진입 방지함.
		Window->RequestDestroyWindow();
		Window.Reset();
	}
	ControlWidget = nullptr;
}

void UMRTuningWindowComponent::OpenAdvancedWindow()
{
	if (!FApp::CanEverRender() || !FSlateApplication::IsInitialized()) { return; }
	if (!Window.IsValid()) { OpenWindow(); }
	if (!AdvancedWindow.IsValid())
	{
		AdvancedWindow = SNew(SWindow).Title(FText::FromString(TEXT("MR Advanced settings")))
			.ClientSize(FVector2D(560,760)).ScreenPosition(WindowPosition + FVector2D(504,0)).AutoCenter(EAutoCenter::None);
		AdvancedWindow->SetContent(SNew(SMRAdvancedPanel).Control(this).Tuning(GetTuning()));
		AdvancedWindow->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateWeakLambda(this, [this](const TSharedRef<SWindow>&) { HideAdvancedWindow(); }));
		FSlateApplication::Get().AddWindow(AdvancedWindow.ToSharedRef(), false);
	}
	bAdvancedVisible = true; AdvancedWindow->ShowWindow(); AdvancedWindow->BringToFront();
}
void UMRTuningWindowComponent::HideAdvancedWindow()
{
	bAdvancedVisible = false;
	if (AdvancedWindow.IsValid()) { AdvancedWindow->HideWindow(); }
}

void UMRTuningWindowComponent::ToggleWindow()
{
	if (Window.IsValid())
	{
		CloseWindow();
	}
	else
	{
		OpenWindow();
	}
}

#undef LOCTEXT_NAMESPACE
