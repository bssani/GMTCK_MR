#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XRHandTarget.h"
#include "XRPart.generated.h"

class UArrowComponent;
class UBoxComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMeshComponent;
class UXRGhostComponent;
class UXRGuideComponent;
struct FXRGuideLines;

// What viewers get from the host. Each class decides what its fields mean
USTRUCT()
struct FXRPartState
{
	GENERATED_BODY()
	UPROPERTY() bool bSet = false; // Fields that are still 0 are not sent, so this tells that a state has arrived
	UPROPERTY() float Value = 0;
	UPROPERTY() float Value2 = 0;
	UPROPERTY() int32 Mode = 0;
	UPROPERTY() int32 Count = 0; // Events that can come and go between two updates
	UPROPERTY() uint32 Recent = 0; // The last 4 of them, newest in the low byte
	UPROPERTY() uint8 Touched = 0; // Bit per hand
	UPROPERTY() uint8 Held = 0;
	UPROPERTY() uint8 Ends = 0; // Times Min or Max was hit, starts over after 255
};

// Events a viewer must not miss although the part is already back where it was, e.g. a lane change. Kept in order
struct FXRPartEvents
{
	void Add(int32 Event) { ++Count; Recent = Recent << 8 | static_cast<uint8>(Event); } // -128..127
	void Write(FXRPartState& Out) const { Out.Count = Count; Out.Recent = Recent; }
	// Reports what is new, oldest first. Just joined: old events are over
	void Show(const FXRPartState& In, bool bFirst, TFunctionRef<void(int32)> Report)
	{
		const int32 New = bFirst ? 0 : FMath::Clamp(In.Count - Count, 0, 4);
		Count = In.Count;
		for (int32 I = New - 1; I >= 0; --I) { Report(static_cast<int8>(In.Recent >> I * 8 & 0xFF)); }
	}
private:
	int32 Count = 0;
	uint32 Recent = 0;
};

// Common to every hand-operated part. Meshes under Mover keep their own pivots; Axis decides where the part turns.
// Selected in the editor, it shows how it moves and where the hand goes.
// Over the network the host's part decides. Viewers show its state and get the same events; commands do nothing there
UCLASS(Abstract)
class XRVEHICLE_API AXRPart : public AActor, public IXRHandTarget
{
	GENERATED_BODY()
public:
	AXRPart();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) override {}

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Part") TObjectPtr<USceneComponent> Axis;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Part") TObjectPtr<USceneComponent> Mover;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Part") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Part") bool bLocked = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Part", meta=(ToolTip="For people who watch, see VR Spectator. Empty = the name in the Outliner")) FText ShownName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(DisplayName="Volume", ClampMin="0", ToolTip="For all sounds of this part")) float SoundVolume = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Part|Sound", meta=(DisplayName="Attenuation", ToolTip="Heard from the part, softer with distance. Empty = as set in the sound itself")) TObjectPtr<USoundAttenuation> SoundAttenuation;

	UFUNCTION(BlueprintPure, Category="Part") FText GetShownName() const;
	// Touched, held, or moving by itself. The same on a viewer
	UFUNCTION(BlueprintPure, Category="Part") virtual bool IsInUse() const;

#if WITH_EDITORONLY_DATA
	// Move the part here without Play. Not saved, not used in game
	UPROPERTY(EditAnywhere, Transient, Category="Setup", meta=(DisplayPriority="1")) bool bPreview = false;
	// Also in Map Check
	UPROPERTY(VisibleAnywhere, Transient, Category="Setup", meta=(DisplayPriority="9")) TArray<FString> Problems;
#endif
#if WITH_EDITOR
	virtual void PostRegisterAllComponents() override;
	virtual void CheckForErrors() override;
	virtual void PreSave(FObjectPreSaveContext Context) override;
	const UXRGuideComponent* GetGuide() const { return Guide; }
	int32 GetGhostCount() const { return Ghosts.Num(); }
#endif

protected:
	virtual void Configure() {} // Properties to motion, at the start pose
	virtual void ApplyPose() {} // Motion to Mover
	FTransform GetAxisSpace() const;
	void PlaySound(USoundBase* Sound, const USceneComponent& At) const;
	bool IsViewer() const { return GetNetMode() == NM_Client; }
	const FXRPartState& GetNetState() const { return NetState; } // Viewer: as the host is now
	virtual void WriteState(FXRPartState& Out) const {} // Host
	virtual void ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst) {} // Viewer, every frame. First = just joined: no sounds, no easing
#if WITH_EDITOR
	virtual void ApplyPreview() {} // Preview properties to motion. Outside the limits is allowed, to find them
	virtual void FindProblems(TArray<FString>& Out) const;
	virtual void DescribeGuide(FXRGuideLines& Out) const {}
	virtual void GetGhostPoses(TArray<FTransform>& Out) const {} // Mover relative to Axis: first, last
	virtual void GetGuideBoxes(TArray<UBoxComponent*>& Out) const {} // Redraw when these are dragged
	// Fingers: where they point, axis space. Zero = into the front of the box
	void DescribeGrab(FXRGuideLines& Out, const UBoxComponent& Box, const struct FXRGrabRule& Rule, FVector Fingers = FVector::ZeroVector) const;
	FTransform BoxInAxisSpace(const UBoxComponent& Box) const;
#endif
#if WITH_EDITORONLY_DATA
	UPROPERTY() TObjectPtr<UArrowComponent> AxisArrow;
	UPROPERTY() TObjectPtr<UXRGuideComponent> Guide;
	UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<UXRGhostComponent>> Ghosts;
#endif
private:
	UPROPERTY(Replicated, Transient) FXRPartState NetState;
	UPROPERTY() FString SavedLabel; // A packaged program has no Outliner names
	bool bStateShown = false;
#if WITH_EDITOR
	bool IsEditorView() const;
	void ShowEditorPose();
	void RefreshGuide();
	void RebuildGuide();
	void BoxMoved(USceneComponent* Component, EUpdateTransformFlags Flags, ETeleportType Teleport);
	void MakeGhosts();
	void ClearGhosts();
	bool bRefreshing = false;
#endif
};
