// Copyright GMTCK CX.

#include "MRHandDebugComponent.h"
#include "MRHandTracking.h"
#include "MRSubsystem.h"
#include "MRTuningSubsystem.h"

#include "DrawDebugHelpers.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Features/IModularFeatures.h"
#include "HeadMountedDisplayTypes.h"
#include "IHandTracker.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRHands, Log, All);

namespace
{
	// Named for what it indexes: a bare "IndexTip" collides with locals in other files of the same unity blob.
	const int32 IndexTipKeypoint = static_cast<int32>(EHandKeypoint::IndexTip);

	const FName HandOffsetIds[3] = { "Hands.OffsetForward", "Hands.OffsetRight", "Hands.OffsetUp" };

	/** A vector already expressed in the head frame. */
	FString HeadFrameText(const FVector& V)
	{
		return FString::Printf(TEXT("fwd %+.1f  right %+.1f  up %+.1f"), V.X, V.Y, V.Z);
	}
}

UMRHandDebugComponent::UMRHandDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // switched on with the visualization
}

UMRSubsystem* UMRHandDebugComponent::GetMR() const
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

UMRTuningSubsystem* UMRHandDebugComponent::GetTuning() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UMRTuningSubsystem>() : nullptr;
}

IHandTracker* UMRHandDebugComponent::GetHandTracker() const
{
	IModularFeatures& Features = IModularFeatures::Get();
	const FName Feature = IHandTracker::GetModularFeatureName();
	if (Features.GetModularFeatureImplementationCount(Feature) == 0)
	{
		return nullptr;
	}
	return &Features.GetModularFeature<IHandTracker>(Feature);
}

bool UMRHandDebugComponent::IsHandTrackingAvailable() const
{
	const IHandTracker* Tracker = GetHandTracker();
	return Tracker && Tracker->IsHandTrackingStateValid();
}

void UMRHandDebugComponent::BeginPlay()
{
	Super::BeginPlay();

	Subsystem = GetMR();
	if (Subsystem)
	{
		Subsystem->OnHandVisualizationChanged.AddDynamic(this, &UMRHandDebugComponent::HandleVisualizationChanged);
		Subsystem->OnMarkerDetected.AddDynamic(this, &UMRHandDebugComponent::HandleMarkerPose);
		Subsystem->OnMarkerMoved.AddDynamic(this, &UMRHandDebugComponent::HandleMarkerPose);
		Subsystem->OnMarkerLost.AddDynamic(this, &UMRHandDebugComponent::HandleMarkerLost);
		SetComponentTickEnabled(Subsystem->IsHandVisualizationOn());
	}

	// Say up front whether the feature is even present — a headset session is a bad time to wonder
	// whether "no hands" means "not tracked" or "no tracker plugin at all".
	UE_LOG(LogMRHands, Log, TEXT("Hand tracker present: %s"),
		GetHandTracker() ? TEXT("yes") : TEXT("NO (OpenXRHandTracking plugin missing or inactive)"));

	RegisterTunables();
}

void UMRHandDebugComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Subsystem)
	{
		Subsystem->OnHandVisualizationChanged.RemoveDynamic(this, &UMRHandDebugComponent::HandleVisualizationChanged);
		Subsystem->OnMarkerDetected.RemoveDynamic(this, &UMRHandDebugComponent::HandleMarkerPose);
		Subsystem->OnMarkerMoved.RemoveDynamic(this, &UMRHandDebugComponent::HandleMarkerPose);
		Subsystem->OnMarkerLost.RemoveDynamic(this, &UMRHandDebugComponent::HandleMarkerLost);
	}
	if (UMRTuningSubsystem* Tuning = GetTuning())
	{
		Tuning->UnregisterOwner(this);
	}

	// The correction lives for the process, but a session's value belongs to that session: the next one gets its
	// own back from Tuning.json when the rows register again.
	MRHands::SetOffset(FVector::ZeroVector);

	Super::EndPlay(Reason);
}

void UMRHandDebugComponent::HandleVisualizationChanged(bool bOn)
{
	SetComponentTickEnabled(bOn);

	if (bOn)
	{
		VisualizationOnSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		bWarnedNoHandData = false;

		// "Extension active" only says the runtime offers hand tracking. Whether it has sent a hand is the part that
		// decides if anything can be drawn — the old "state valid" read as the second and meant only the first.
		UE_LOG(LogMRHands, Log, TEXT("Hand visualization ON — tracker %s, hand tracking extension %s, hand data received: left %s, right %s"),
			GetHandTracker() ? TEXT("present") : TEXT("MISSING"),
			IsHandTrackingAvailable() ? TEXT("active") : TEXT("not active"),
			MRHands::HasReceivedHandData(EControllerHand::Left) ? TEXT("yes") : TEXT("no"),
			MRHands::HasReceivedHandData(EControllerHand::Right) ? TEXT("yes") : TEXT("no"));
	}
}

void UMRHandDebugComponent::HandleMarkerPose(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size)
{
	MarkerPositions.Add(MarkerId, Position);
}

void UMRHandDebugComponent::HandleMarkerLost(int32 MarkerId)
{
	MarkerPositions.Remove(MarkerId);
}

void UMRHandDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const bool bLeft  = DrawHand(EControllerHand::Left,  LeftColor);
	const bool bRight = DrawHand(EControllerHand::Right, RightColor);

	if (bLogTrackingChanges)
	{
		if (bLeft != bLeftWasTracked)
		{
			UE_LOG(LogMRHands, Warning, TEXT("LEFT hand %s"), bLeft ? TEXT("acquired") : TEXT("lost"));
		}
		if (bRight != bRightWasTracked)
		{
			UE_LOG(LogMRHands, Warning, TEXT("RIGHT hand %s"), bRight ? TEXT("acquired") : TEXT("lost"));
		}
	}
	bLeftWasTracked  = bLeft;
	bRightWasTracked = bRight;

	// 2026-09-15 on the XR-4: the extension was active, yet the runtime never once reported a hand active, so nothing drew
	// and nothing in the log said why. Say it once, a few seconds after H, when neither hand has ever arrived.
	static constexpr double NoHandDataSeconds = 5.0;
	const UWorld* World = GetWorld();
	if (!bLeft && !bRight && !bWarnedNoHandData && World && GetHandTracker()
		&& World->GetTimeSeconds() - VisualizationOnSeconds > NoHandDataSeconds
		&& !MRHands::HasReceivedHandData(EControllerHand::Left) && !MRHands::HasReceivedHandData(EControllerHand::Right))
	{
		bWarnedNoHandData = true;
		UE_LOG(LogMRHands, Warning,
			TEXT("No hand data from the OpenXR runtime %.0f s after switching hands on: the runtime has never reported a hand as active. "
			     "MRBase is ready and has nothing to draw. On Varjo check Varjo Base > Settings > System > Experimental > Hand tracking "
			     "(Varjo or Ultraleap; Ultraleap also needs its tracking service), keep both hands in front of the headset, then restart play."),
			NoHandDataSeconds);
	}
}

bool UMRHandDebugComponent::DrawHand(EControllerHand Hand, const FLinearColor& Color)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	TArray<FVector> Positions;
	TArray<FQuat>   Rotations;
	TArray<float>   Radii;

	// Through MRHands, so the skeleton shows exactly what every other hand consumer gets: tracked hands only,
	// alignment correction applied.
	if (!MRHands::GetJoints(World, Hand, Positions, Rotations, Radii))
	{
		return false;
	}

	const FColor DrawColor = Color.ToFColor(true);

	// Positions are already world-space (the tracker applies TrackingToWorld) and radii are already
	// in cm (scaled by WorldToMeters), so nothing here converts units.
	for (int32 i = 0; i < EHandKeypointCount; ++i)
	{
		const float Radius = MRHands::GetJointRadius(Radii, i, RadiusScale);
		DrawDebugSphere(World, Positions[i], Radius, 8, DrawColor, false, -1.0f, 0, 0.0f);
	}

	if (bDrawBones)
	{
		for (const MRHands::FBone& Bone : MRHands::GetBones())
		{
			DrawDebugLine(World, Positions[Bone.Start], Positions[Bone.End], DrawColor, false, -1.0f, 0, 0.2f);
			// 손가락 접촉 범위도 표시해서 보이는 손과 판정을 맞춤.
			const FVector Delta = Positions[Bone.End] - Positions[Bone.Start];
			const float Radius = FMath::Max(MRHands::GetJointRadius(Radii, Bone.Start, RadiusScale), MRHands::GetJointRadius(Radii, Bone.End, RadiusScale));
			const FQuat Turn = Delta.IsNearlyZero() ? FQuat::Identity : FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal());
			DrawDebugCapsule(World, (Positions[Bone.Start] + Positions[Bone.End]) * 0.5f, Delta.Size() * 0.5f + Radius, Radius, Turn, DrawColor, false, -1.f);
		}
	}

	return true;
}

// ---- Alignment: readouts, correction, snap to marker ----

void UMRHandDebugComponent::RegisterTunables()
{
	UMRTuningSubsystem* Tuning = GetTuning();
	if (!Tuning)
	{
		return;
	}

	const FText Category = NSLOCTEXT("MRHands", "CatHands", "Hands");
	auto Make = [this, &Category](FName Id, const FText& Label, EMRTunableKind Kind)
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
		FMRTunable T = Make("Hands.RightTip", FText::GetEmpty(), EMRTunableKind::Readout);
		T.Text = [this] { return DescribeTip(EControllerHand::Right); };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Hands.LeftTip", FText::GetEmpty(), EMRTunableKind::Readout);
		T.Text = [this] { return DescribeTip(EControllerHand::Left); };
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Hands.TipToMarker", FText::GetEmpty(), EMRTunableKind::Readout);
		T.Text = [this] { return DescribeTipToMarker(); };
		Tuning->Register(MoveTemp(T));
	}

	const FText Labels[3] = {
		NSLOCTEXT("MRHands", "OffsetForward", "Hand offset forward"),
		NSLOCTEXT("MRHands", "OffsetRight", "Hand offset right"),
		NSLOCTEXT("MRHands", "OffsetUp", "Hand offset up") };
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		FMRTunable T = Make(HandOffsetIds[Axis], Labels[Axis], EMRTunableKind::Float);
		T.Unit = NSLOCTEXT("MRHands", "cm", "cm");

		T.Min = -30.0f; T.Max = 30.0f; T.Delta = 0.5f; T.Default = 0.0f; T.bPersist = true;
		T.Get = [Axis] { return static_cast<float>(MRHands::GetOffset()[Axis]); };
		T.Set = [Axis](float Value)
		{
			FVector Offset = MRHands::GetOffset();
			Offset[Axis] = Value;
			MRHands::SetOffset(Offset);
		};
		Tuning->Register(MoveTemp(T));
	}
	{
		FMRTunable T = Make("Hands.SnapToMarker", FText::GetEmpty(), EMRTunableKind::Action);
		T.Invoke = [this] { LastSnapResult = CalibrateToNearestMarker() ? FText::FromString(TEXT("Hand offset updated")) : FText::GetEmpty(); };
		T.Text = [this] { return LastSnapResult; };
		Tuning->Register(MoveTemp(T));
	}
}

FText UMRHandDebugComponent::DescribeTip(EControllerHand Hand) const
{
	TArray<FVector> Positions;
	TArray<FQuat>   Rotations;
	TArray<float>   Radii;
	if (!MRHands::GetJoints(GetWorld(), Hand, Positions, Rotations, Radii))
	{
		if (!MRHands::IsTrackerPresent())
		{
			return NSLOCTEXT("MRHands", "NoTracker", "no hand tracker");
		}
		// Lost after arriving, versus never arrived at all: the second is a runtime setting, not a hand out of view.
		return MRHands::HasReceivedHandData(Hand)
			? NSLOCTEXT("MRHands", "NotTracked", "not tracked (lost)")
			: NSLOCTEXT("MRHands", "NoHandData", "no hand data from the runtime");
	}

	FTransform Head;
	if (!MRHands::GetHeadTransform(GetWorld(), Head))
	{
		return NSLOCTEXT("MRHands", "NoView", "no view");
	}
	return FText::FromString(HeadFrameText(Head.InverseTransformPositionNoScale(Positions[IndexTipKeypoint])));
}

FText UMRHandDebugComponent::DescribeTipToMarker() const
{
	FVector Tip;
	FVector Marker;
	int32 MarkerId = INDEX_NONE;
	if (!FindTipAndMarker(Tip, MarkerId, Marker))
	{
		return MarkerPositions.Num() == 0
			? NSLOCTEXT("MRHands", "NoMarker", "no marker in view")
			: NSLOCTEXT("MRHands", "NoHand", "no hand tracked");
	}

	FTransform Head;
	if (!MRHands::GetHeadTransform(GetWorld(), Head))
	{
		return NSLOCTEXT("MRHands", "NoView", "no view");
	}
	const FVector Error = Head.GetRotation().UnrotateVector(Tip - Marker);
	return FText::FromString(FString::Printf(TEXT("#%d  %s  = %.1f"), MarkerId, *HeadFrameText(Error), Error.Size()));
}

bool UMRHandDebugComponent::FindTipAndMarker(FVector& OutTip, int32& OutMarkerId, FVector& OutMarker) const
{
	if (MarkerPositions.Num() == 0)
	{
		return false;
	}

	TArray<FVector> Positions;
	TArray<FQuat>   Rotations;
	TArray<float>   Radii;
	const bool bHand = MRHands::GetJoints(GetWorld(), EControllerHand::Right, Positions, Rotations, Radii)
		|| MRHands::GetJoints(GetWorld(), EControllerHand::Left, Positions, Rotations, Radii);
	if (!bHand)
	{
		return false;
	}

	OutTip = Positions[IndexTipKeypoint];
	double Best = TNumericLimits<double>::Max();
	for (const TPair<int32, FVector>& Pair : MarkerPositions)
	{
		const double Distance = FVector::DistSquared(OutTip, Pair.Value);
		if (Distance < Best)
		{
			Best = Distance;
			OutMarkerId = Pair.Key;
			OutMarker = Pair.Value;
		}
	}
	return true;
}

bool UMRHandDebugComponent::CalibrateToNearestMarker()
{
	FVector Tip;
	FVector Marker;
	int32 MarkerId = INDEX_NONE;
	if (!FindTipAndMarker(Tip, MarkerId, Marker))
	{
		UE_LOG(LogMRHands, Warning, TEXT("Hand not snapped: needs a tracked hand and a marker in view (%d marker(s) known)."),
			MarkerPositions.Num());
		return false;
	}
	UE_LOG(LogMRHands, Log, TEXT("Snapping hand to marker %d"), MarkerId);
	return CalibrateHandOffset(Tip, Marker);
}

bool UMRHandDebugComponent::CalibrateHandOffset(FVector TipWorld, FVector TargetWorld)
{
	FTransform Head;
	if (!MRHands::GetHeadTransform(GetWorld(), Head))
	{
		return false;
	}

	// The tip already carries the current correction, so the remaining error comes off on top of it.
	const FVector ErrorInHead = Head.GetRotation().UnrotateVector(TipWorld - TargetWorld);
	const FVector Wanted = MRHands::GetOffset() - ErrorInHead;

	// Through the registry so the result is clamped and saved exactly like an edit in the window.
	UMRTuningSubsystem* Tuning = GetTuning();
	const bool bThroughTuning = Tuning
		&& Tuning->SetTunableValue(HandOffsetIds[0], static_cast<float>(Wanted.X))
		&& Tuning->SetTunableValue(HandOffsetIds[1], static_cast<float>(Wanted.Y))
		&& Tuning->SetTunableValue(HandOffsetIds[2], static_cast<float>(Wanted.Z));
	if (!bThroughTuning)
	{
		MRHands::SetOffset(Wanted);
	}

	const FVector Applied = MRHands::GetOffset();
	UE_LOG(LogMRHands, Log, TEXT("Hand offset: error %s cm -> correction %s cm%s"),
		*HeadFrameText(ErrorInHead), *HeadFrameText(Applied),
		Applied.Equals(Wanted, 0.01) ? TEXT("") : TEXT(" (CLAMPED to 30 cm - was it the right marker and hand?)"));
	return true;
}
