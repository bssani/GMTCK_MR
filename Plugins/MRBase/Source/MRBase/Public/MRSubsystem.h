// Copyright GMTCK CX.
//
// UMRSubsystem — the single control surface for Varjo MR features.
//   * Every Varjo plugin call funnels through here (single façade).
//   * Feature state is OWNED here (not read back from the plugin each time).
//   * Every change broadcasts a delegate so UI / gameplay react.
//   * Marker events are re-exposed here — subscribe to the SUBSYSTEM, never the plugin.
//
// This is the ONLY MRBase class that includes VarjoOpenXR headers (kept in the .cpp).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MRTypes.h"
#include "Containers/Ticker.h"
#include "MRSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMROnBoolChanged, bool, bNewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMROnFloatChanged, float, NewValue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FMROnMarkerPose, int32, MarkerId, FVector, Position, FRotator, Rotation, FVector2D, Size);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMROnMarkerId, int32, MarkerId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMROnRequest);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMROnViewerAction, EMRViewerAction, Action);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMROnIntChanged, int32, Value);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMROnOffsetAdjust, FVector, DeltaLocation, FRotator, DeltaRotation);

UCLASS(DisplayName = "MR Subsystem")
class MRBASE_API UMRSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem

	// 세션 준비 전에는 원하는 값만 보관함. 명세 control-window A/D.
	void StartHeadsetSessionWait();
	bool HasRunningSession() const;
	/** 세션이 시작된 횟수. 다시 시작하면 추적 원점이 달라질 수 있어 이전 월드 좌표를 가려내는 데 씀. */
	int32 GetSessionCount() const { return SessionCount; }
	bool IsHeadsetStarting() const { return !HasRunningSession() && SessionWaitSeconds < 20.f; }
	bool IsMRRequested() const { return bMRRequested; }
	bool bStartInMR = true;
	bool bRequestedDepthTest = false;
	bool bRequestedEnvironmentDepth = true;
	bool bRequestedVRBackground = true;
	bool bRequestedMarkerTracking = true;
	float RequestedViewOffset = 1.f;
	void SetRequestedVRBackground(bool bVisible);
	void SetDynamicMarkers(bool bEnable);
	bool IsDynamicMarkersOn() const { return bDynamicMarkers; }
#if WITH_DEV_AUTOMATION_TESTS
	TOptional<bool> SessionRunningForTest;
	TFunction<void(FName)> RuntimeCallForTest;
	void AdvanceSessionForTest(float Seconds) { TickHeadsetSession(Seconds); }
#endif

	// ---------- Diagnostics ----------
	//
	// Console: MR.DumpMRState
	//
	// Exists because "the screen is black" is not a diagnosis. Passthrough needs alpha 0, and the
	// things that can force alpha to 1 live in four different places — the blend mode, the alpha
	// propagation setting, the scene colour format, and the post-process chain. Reading them one CVar
	// at a time in a headset is slow and misses the one comparison the console cannot show at all:
	// what the Varjo plugin thinks MR is doing versus what MRBase has cached.
	UFUNCTION(BlueprintCallable, Category = "MR|Diagnostics") void DumpMRState() const;

	// ---------- Support queries (pass-through; valid once the XR session is up) ----------
	UFUNCTION(BlueprintPure, Category = "MR|MR")        bool IsMixedRealitySupported() const;
	UFUNCTION(BlueprintPure, Category = "MR|Markers")   bool IsMarkerTrackingSupported() const;
	UFUNCTION(BlueprintPure, Category = "MR|Depth")     bool IsEnvironmentDepthEstimationSupported() const;
	UFUNCTION(BlueprintPure, Category = "MR|Foveation") bool IsFoveatedRenderingSupported() const;

	// ---------- Mixed Reality (VR <-> MR) ----------
	// Toggles the alpha-blend environment blend mode via xr.OpenXREnvironmentBlendMode (3=MR, 1=VR).
	UFUNCTION(BlueprintCallable, Category = "MR|MR") void SetMixedReality(bool bEnable);
	UFUNCTION(BlueprintCallable, Category = "MR|MR") void ToggleMixedReality();
	UFUNCTION(BlueprintPure,     Category = "MR|MR") bool IsMixedRealityOn() const { return bMixedRealityOn; }
	UPROPERTY(BlueprintAssignable, Category = "MR|MR") FMROnBoolChanged OnMixedRealityChanged;

	// ---------- VR background (the virtual room: sky, walls, floor) ----------
	// Bound to IA_Varjo_MRBackgroundToggle. Defaults to VISIBLE so the editor / PIE looks like plain VR;
	// turning MR on is what calls for hiding it, and that stays an explicit act.
	// Objects hide THEMSELVES via UMRSceneObjectComponent (Role = VROnly) listening to the delegate —
	// there is deliberately no central list of actors here.
	UFUNCTION(BlueprintCallable, Category = "MR|MR") void SetVRBackgroundVisible(bool bVisible);
	UFUNCTION(BlueprintCallable, Category = "MR|MR") void ToggleVRBackground();
	UFUNCTION(BlueprintPure,     Category = "MR|MR") bool IsVRBackgroundVisible() const { return bVRBackgroundVisible; }
	UPROPERTY(BlueprintAssignable, Category = "MR|MR") FMROnBoolChanged OnVRBackgroundChanged;

	/** MR on hides the virtual room, MR off restores it; B still overrides afterwards. Off = the two
	 *  toggles are fully independent, which lets a tester reach "VR with the room hidden" — a state
	 *  that renders black and means nothing, because VR ignores alpha entirely. */
	UPROPERTY(BlueprintReadWrite, Category = "MR|MR") bool bCoupleVRBackgroundToMR = true;

	// ---------- Camera render position / View offset (0 = eye, 1 = passthrough camera) ----------
	/** Instant: the tuning slider and Blueprints. Stops a glide under way. Asked before the headset session runs, the
	 *  value is held and sent once it does; GetViewOffset keeps reporting what the headset has until then. */
	UFUNCTION(BlueprintCallable, Category = "MR|MR") void  SetViewOffset(float Offset);
	UFUNCTION(BlueprintCallable, Category = "MR|MR") void  ToggleViewOffset(); // glides between 0 (eye) and 1 (camera)
	UFUNCTION(BlueprintPure,     Category = "MR|MR") float GetViewOffset() const { return ViewOffset; }
	UPROPERTY(BlueprintAssignable, Category = "MR|MR") FMROnFloatChanged OnViewOffsetChanged;

	/**
	 * Moves the render position to Target over Seconds, easing in and out. Jumping between the eye and the camera
	 * position moves the whole picture at once; the Varjo example glides instead, and so do K and the control panel.
	 * GetViewOffset follows the glide with the values the runtime accepted; a refusal stops it where it is.
	 */
	UFUNCTION(BlueprintCallable, Category = "MR|MR") void TransitionViewOffset(float Target, float Seconds = 0.5f);
	UFUNCTION(BlueprintPure,     Category = "MR|MR") bool IsViewOffsetTransitioning() const { return ViewOffsetTicker.IsValid(); }

	/** Seconds K and the control panel take to glide. 0 = jump. */
	UPROPERTY(BlueprintReadWrite, Category = "MR|MR") float ViewOffsetTransitionSeconds = 0.5f;

	// ---------- Depth occlusion ----------
	UFUNCTION(BlueprintCallable, Category = "MR|Depth") void SetDepthTest(bool bEnable);
	UFUNCTION(BlueprintCallable, Category = "MR|Depth") void ToggleDepthTest();
	UFUNCTION(BlueprintPure,     Category = "MR|Depth") bool IsDepthTestOn() const { return bDepthTestOn; }
	UPROPERTY(BlueprintAssignable, Category = "MR|Depth") FMROnBoolChanged OnDepthTestChanged;

	// ---------- Depth test RANGE ----------
	//
	// This is not a refinement of the depth test — it is the difference between a usable depth test and
	// an unusable one. With the range DISABLED the plugin submits farZ = HUGE_VALF
	// (DepthPlugin.cpp:58-59), so the compositor depth-tests the ENTIRE room at unlimited distance
	// against an estimated video depth that Varjo's own guidance calls unreliable on reflective, dark
	// and distant surfaces. That is what makes virtual geometry flicker. A bounded range is the fix.
	//
	// The plugin's struct carries FarZ = 0.75f, but it never reaches the compositor while the range is
	// disabled — so "the default is 0..0.75m" was never true in practice. MRBase now enables the range
	// itself and keeps it applied, which is what finally makes that statement correct.
	//
	// NOTE: BEYOND [NearZ, FarZ] the compositor ignores depth completely and VR content overwrites the
	// video stream — the real world disappears out there. Narrowing the range is not the safe direction.
	UFUNCTION(BlueprintCallable, Category = "MR|Depth") void SetDepthTestRange(bool bEnable, float NearZ = 0.0f, float FarZ = 0.75f);
	UFUNCTION(BlueprintCallable, Category = "MR|Depth") void ToggleDepthTestRange();

	/** Nudges the bounds (metres) and re-applies. Near is kept below Far; both stay >= 0. */
	UFUNCTION(BlueprintCallable, Category = "MR|Depth") void AdjustDepthTestRange(float NearDelta, float FarDelta);

	UFUNCTION(BlueprintPure, Category = "MR|Depth") bool  IsDepthTestRangeOn() const   { return bDepthRangeOn; }
	UFUNCTION(BlueprintPure, Category = "MR|Depth") float GetDepthTestRangeNearZ() const { return DepthRangeNearZ; }
	UFUNCTION(BlueprintPure, Category = "MR|Depth") float GetDepthTestRangeFarZ() const  { return DepthRangeFarZ; }

	/** Fires on enable/disable AND on every bound change — the panel readout needs both. */
	UPROPERTY(BlueprintAssignable, Category = "MR|Depth") FMROnBoolChanged OnDepthTestRangeChanged;

	UFUNCTION(BlueprintCallable, Category = "MR|Depth") void SetEnvironmentDepthEstimation(bool bEnable);
	UFUNCTION(BlueprintCallable, Category = "MR|Depth") void ToggleEnvironmentDepthEstimation();
	UFUNCTION(BlueprintPure,     Category = "MR|Depth") bool IsEnvironmentDepthEstimationOn() const { return bEnvDepthOn; }
	UPROPERTY(BlueprintAssignable, Category = "MR|Depth") FMROnBoolChanged OnEnvironmentDepthEstimationChanged;

	// ---------- Masking (Custom-Depth mask) ----------
	// Subsystem owns the on/off state + broadcasts. The PP_MR material-parameter-collection scalar
	// is applied by a listener that holds the MPC asset ref (kept out of here to preserve portability).
	UFUNCTION(BlueprintCallable, Category = "MR|Masking") void SetMasking(bool bEnable);
	UFUNCTION(BlueprintCallable, Category = "MR|Masking") void ToggleMasking();
	UFUNCTION(BlueprintPure,     Category = "MR|Masking") bool IsMaskingOn() const { return bMaskingOn; }
	UPROPERTY(BlueprintAssignable, Category = "MR|Masking") FMROnBoolChanged OnMaskingChanged;

	// ---------- Hand visualization (verification instrument) ----------
	// Purely ours — no plugin call. UMRHandDebugComponent draws the engine's hand-tracking joints
	// while this is on. Bound to IA_Varjo_HandVisualizationToggle, which shipped in the Varjo example
	// but had never been wired to anything.
	UFUNCTION(BlueprintCallable, Category = "MR|Hands") void SetHandVisualization(bool bEnable);
	UFUNCTION(BlueprintCallable, Category = "MR|Hands") void ToggleHandVisualization();
	UFUNCTION(BlueprintPure,     Category = "MR|Hands") bool IsHandVisualizationOn() const { return bHandVisualizationOn; }
	UPROPERTY(BlueprintAssignable, Category = "MR|Hands") FMROnBoolChanged OnHandVisualizationChanged;

	/** True while the runtime renders a foveated focus view (supported + Quad View + the FoveatedRendering setting). */
	UFUNCTION(BlueprintPure, Category = "MR|Foveation") bool IsFoveatedRenderingEnabled() const;

	// ---------- Varjo Markers ----------
	UFUNCTION(BlueprintCallable, Category = "MR|Markers") bool SetMarkerTracking(bool bEnable);
	UFUNCTION(BlueprintCallable, Category = "MR|Markers") void ToggleMarkerTracking();
	UFUNCTION(BlueprintPure,     Category = "MR|Markers") bool IsMarkerTrackingOn() const { return bMarkerTrackingOn; }
	UPROPERTY(BlueprintAssignable, Category = "MR|Markers") FMROnBoolChanged OnMarkerTrackingChanged;

	// Re-exposed marker events — subscribe to the SUBSYSTEM, never the plugin directly.
	// Position/Rotation are already world-space (WorldToMeters + TrackingToWorld applied by the plugin).
	UPROPERTY(BlueprintAssignable, Category = "MR|Markers") FMROnMarkerPose OnMarkerDetected; // fires once per ID per session
	UPROPERTY(BlueprintAssignable, Category = "MR|Markers") FMROnMarkerPose OnMarkerMoved;    // re-acquire after loss fires THIS, not Detected
	UPROPERTY(BlueprintAssignable, Category = "MR|Markers") FMROnMarkerId   OnMarkerLost;

	// Per-marker config. CAVEAT (plugin): only succeeds AFTER the marker has been detected (call in OnMarkerDetected).
	UFUNCTION(BlueprintCallable, Category = "MR|Markers") bool SetMarkerTimeout(int32 MarkerId, float Seconds);
	UFUNCTION(BlueprintCallable, Category = "MR|Markers") bool SetMarkerTrackingMode(int32 MarkerId, EMRMarkerTrackingMode Mode);

	/** The mode the plugin holds for a marker right now. False for a marker the plugin has not reported. */
	UFUNCTION(BlueprintCallable, Category = "MR|Markers") bool GetMarkerTrackingMode(int32 MarkerId, EMRMarkerTrackingMode& OutMode) const;

	// ---------- Placement request relay (input/UI -> placement component, decoupled) ----------
	UFUNCTION(BlueprintCallable, Category = "MR|Placement") void RequestRecalibrate();
	UFUNCTION(BlueprintCallable, Category = "MR|Placement") void RequestPlaceInFront();
	UPROPERTY(BlueprintAssignable, Category = "MR|Placement") FMROnRequest OnRecalibrateRequested;
	UPROPERTY(BlueprintAssignable, Category = "MR|Placement") FMROnRequest OnPlaceRequested;

	// Marker offset relay. The placement component does not live on the pawn, so input and UI cannot
	// reach it directly — they go through here like every other placement request.
	UFUNCTION(BlueprintCallable, Category = "MR|Placement") void RequestAdjustMarkerOffset(FVector DeltaLocation, FRotator DeltaRotation);
	UFUNCTION(BlueprintCallable, Category = "MR|Placement") void RequestSaveMarkerOffset();
	UFUNCTION(BlueprintCallable, Category = "MR|Placement") void RequestResetMarkerOffset();
	UPROPERTY(BlueprintAssignable, Category = "MR|Placement") FMROnOffsetAdjust OnAdjustMarkerOffsetRequested;
	UPROPERTY(BlueprintAssignable, Category = "MR|Placement") FMROnRequest OnSaveMarkerOffsetRequested;
	UPROPERTY(BlueprintAssignable, Category = "MR|Placement") FMROnRequest OnResetMarkerOffsetRequested;

	/** Readout of the live offset, published by the placement component so the panel can show it. */
	UFUNCTION(BlueprintCallable, Category = "MR|Placement") void PublishMarkerOffset(FVector Location, FRotator Rotation);
	UFUNCTION(BlueprintPure, Category = "MR|Placement") FVector  GetMarkerLocationOffset() const { return MarkerLocationOffset; }
	UFUNCTION(BlueprintPure, Category = "MR|Placement") FRotator GetMarkerRotationOffset() const { return MarkerRotationOffset; }

	// ---------- Viewer relay (input/UI -> vehicle actor: vehicle cycling) ----------
	// Same rendezvous as placement: the pawn holds the input, the vehicle holds the loader.
	UFUNCTION(BlueprintCallable, Category = "MR|Viewer") void RequestViewerAction(EMRViewerAction Action);
	UPROPERTY(BlueprintAssignable, Category = "MR|Viewer") FMROnViewerAction OnViewerAction;

	// ---------- Viewer status mirror (vehicle actor -> UI, decoupled) ----------
	// The loader lives on the vehicle actor; the panel only ever knows the subsystem. The loader
	// reports its current selection here on every vehicle load, and the panel reads it
	// back — so the display stays live without the widget ever holding a loader reference.
	UFUNCTION(BlueprintCallable, Category = "MR|Viewer")
	void ReportVehicleStatus(FText VehicleName, int32 VehicleIndex, int32 VehicleCount);

	UFUNCTION(BlueprintPure, Category = "MR|Viewer") FText GetVehicleName() const  { return VehicleName; }
	UFUNCTION(BlueprintPure, Category = "MR|Viewer") int32 GetVehicleIndex() const { return VehicleIndex; }
	UFUNCTION(BlueprintPure, Category = "MR|Viewer") int32 GetVehicleCount() const { return VehicleCount; }

	/** Fires on every vehicle status change — the panel refreshes off this like any other. */
	UPROPERTY(BlueprintAssignable, Category = "MR|Viewer") FMROnRequest OnVehicleStatusChanged;

	// ---------- Ergonomics relay (input/UI -> ergonomics component: percentile eye/hip snap) ----------
	// Same rendezvous again: input on the pawn, the ergonomics component on the vehicle actor.
	// Step +1 / -1 cycles the manikin; the component decides VR viewpoint vs MR vehicle move.
	UFUNCTION(BlueprintCallable, Category = "MR|Ergonomics") void RequestErgonomicsStep(int32 Step);
	UPROPERTY(BlueprintAssignable, Category = "MR|Ergonomics") FMROnIntChanged OnErgonomicsStepRequested;

	// Status mirror (ergonomics component -> UI), same shape as the vehicle mirror.
	UFUNCTION(BlueprintCallable, Category = "MR|Ergonomics")
	void ReportManikin(FText Name, int32 Index, int32 Count);
	UFUNCTION(BlueprintPure, Category = "MR|Ergonomics") FText GetManikinName() const  { return ManikinName; }
	UFUNCTION(BlueprintPure, Category = "MR|Ergonomics") int32 GetManikinIndex() const { return ManikinIndex; }
	UFUNCTION(BlueprintPure, Category = "MR|Ergonomics") int32 GetManikinCount() const { return ManikinCount; }
	UPROPERTY(BlueprintAssignable, Category = "MR|Ergonomics") FMROnRequest OnManikinChanged;

private:
	// ============================================================================
	//  STATE — split into two buckets for future networking (single-player-first,
	//  network-aware). SHARED would replicate later; LOCAL never does.
	// ============================================================================

	// --- SHARED / SESSION (replicate later) ---
	UPROPERTY(Transient) bool bMixedRealityOn   = false;
	UPROPERTY(Transient) bool bDepthTestOn      = false;
	UPROPERTY(Transient) bool bEnvDepthOn       = false;
	UPROPERTY(Transient) bool bMaskingOn        = false;
	UPROPERTY(Transient) bool bMarkerTrackingOn = false;
	UPROPERTY(Transient) bool bVRBackgroundVisible = true;
	UPROPERTY(Transient) bool bHandVisualizationOn = false;

	// Depth test range. ON by default, and that default is the point: leaving it off hands the
	// compositor farZ = HUGE_VALF (see the header comment above) and the room flickers.
	UPROPERTY(Transient) bool  bDepthRangeOn    = true;
	UPROPERTY(Transient) float DepthRangeNearZ  = 0.0f;
	UPROPERTY(Transient) float DepthRangeFarZ   = 0.75f;   // metres — Varjo's "good for hand occlusion"

	UPROPERTY(Transient) FText VehicleName;
	UPROPERTY(Transient) int32 VehicleIndex = 0;
	UPROPERTY(Transient) int32 VehicleCount = 0;

	UPROPERTY(Transient) FText ManikinName;
	UPROPERTY(Transient) int32 ManikinIndex = 0;
	UPROPERTY(Transient) int32 ManikinCount = 0;

	// --- LOCAL / CLIENT (never replicate — per-headset preference) ---
	// Starts at the runtime's own default for VR (eyes). Until someone picks a value it follows the runtime's
	// default for the current mode; once picked it is re-applied on every MR switch. See SyncViewOffsetWithMode.
	UPROPERTY(Transient) float ViewOffset = 0.0f;
	UPROPERTY(Transient) bool bViewOffsetChosen = false;

	/** Keeps ViewOffset truthful across MR switches. Varjo renders from the cameras in MR and from the eyes in
	 *  VR unless the app sets a position, so an unchosen value mirrors that; a chosen one is pushed again so the
	 *  switch cannot quietly replace it. */
	void SyncViewOffsetWithMode();

	/** One step of TransitionViewOffset. On the core ticker, so a glide finishes even while the game is paused. */
	bool TickViewOffsetTransition(float DeltaTime);
	void StopViewOffsetTransition();

	FTSTicker::FDelegateHandle ViewOffsetTicker;
	float ViewOffsetFrom = 0.0f;
	float ViewOffsetTo = 0.0f;
	float ViewOffsetElapsed = 0.0f;
	float ViewOffsetDuration = 0.0f;

	/** A View offset asked for while no headset session was running (the tuning window restores its saved value at
	 *  BeginPlay, before the session begins). Sent to the runtime once a session runs. */
	void DeferViewOffset(float Offset);
	bool TickPendingViewOffset(float DeltaTime);
	void StopPendingViewOffset();

	FTSTicker::FDelegateHandle PendingViewOffsetTicker;
	float PendingViewOffset = 0.0f;
	FTSTicker::FDelegateHandle SessionTicker;
	float SessionWaitSeconds = 0.f;
	bool bMRRequested = false;
	bool bSessionWasRunning = false;
	int32 SessionCount = 0;
	bool bDynamicMarkers = false;
	bool TickHeadsetSession(float DeltaTime);
	void ApplyRequestedMode();
	void ApplyDynamicMarkerModes();
	void ApplyRuntimeCall(FName Call, TFunction<void()> Invoke);

	/** Pushes the cached range to the plugin. Called on change AND whenever the depth test is enabled,
	 *  because the plugin resets its whole state struct on session creation (DepthPlugin.cpp
	 *  PostCreateSession: State = {}) and would otherwise fall back to the unbounded default. */
	void ApplyDepthTestRange();

	// Bridge handlers bound to the plugin's static marker delegates (see .cpp).
	void HandleMarkerDetected(int32 MarkerId, const FVector& Position, const FRotator& Rotation, const FVector2D& Size);
	void HandleMarkerMoved(int32 MarkerId, const FVector& Position, const FRotator& Rotation, const FVector2D& Size);
	void HandleMarkerLost(int32 MarkerId);

	FDelegateHandle DetectedHandle;
	FDelegateHandle MovedHandle;
	FDelegateHandle LostHandle;

	/** Markers the plugin itself has reported. Its tracking-mode getter logs a warning for any other id, and the
	 *  marker labels ask every frame. */
	TSet<int32> PluginMarkerIds;

	// Mirror of the placement component's live marker offset, so the panel can read it without
	// having to find a component that does not live on the pawn.
	FVector  MarkerLocationOffset = FVector::ZeroVector;
	FRotator MarkerRotationOffset = FRotator::ZeroRotator;
};
