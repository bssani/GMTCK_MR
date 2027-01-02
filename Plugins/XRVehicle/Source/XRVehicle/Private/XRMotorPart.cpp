#include "XRMotorPart.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "XRPartGuide.h"
#include "XRPushButton.h"
#include "XRVehiclePower.h"

namespace
{
	constexpr double CaughtDepthCm = 1.5; // Above tracking noise, a hand sliding along the part does not count
}

UXRObstacleBoxComponent::UXRObstacleBoxComponent()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision); // Only its shape is used
	SetGenerateOverlapEvents(false);
	BoxExtent = FVector(10, 1, 10);
	ShapeColor = FColor::Orange;
}

AXRMotorPart::AXRMotorPart()
{
	MaxValue = 85;
}

void AXRMotorPart::BeginPlay()
{
	Super::BeginPlay();
	bLatched = true; // Hands never move it
	if (PowerUse != EXRPowerUse::None)
	{
		if (!Power) { Power = AXRVehiclePower::FindOnly(GetWorld()); }
		if (Power) { Power->OnPowerChanged.AddUniqueDynamic(this, &AXRMotorPart::PowerChanged); }
		if (Power && PowerUse == EXRPowerUse::Follow)
		{
			Motion.Value = Power->IsOn() ? Motion.Max : Motion.Min;
			Motion.Reset();
			ApplyPose();
		}
	}
	State = Motion.Value <= Motion.Min ? EXRMotorState::Shut : Motion.Value >= Motion.Max ? EXRMotorState::Open : EXRMotorState::Stopped;
	for (const FXRMotorButton& Item : Buttons)
	{
		if (!Item.Button) { continue; }
		FXRButtonEvent& Pressed = Item.Button->OnButtonPressed;
		if (Item.Command == EXRMotorCommand::Open) { Pressed.AddUniqueDynamic(this, &AXRMotorPart::Open); }
		else if (Item.Command == EXRMotorCommand::Close) { Pressed.AddUniqueDynamic(this, &AXRMotorPart::Close); }
		else { Pressed.AddUniqueDynamic(this, &AXRMotorPart::Toggle); }
	}
}

void AXRMotorPart::EndPlay(const EEndPlayReason::Type Reason)
{
	MotorLoop.Stop();
	Super::EndPlay(Reason);
}

// ── Commands ──

bool AXRMotorPart::Accepts() const { return !bLocked && !IsViewer() && (PowerUse != EXRPowerUse::Needed || (Power && Power->IsOn())); }
void AXRMotorPart::Open() { if (Accepts()) { Go(true, IsMoving() ? 0 : DelaySeconds); } }
void AXRMotorPart::Close() { if (Accepts()) { Go(false, IsMoving() ? 0 : DelaySeconds); } }
void AXRMotorPart::Stop() { if (IsMoving() && !IsViewer()) { Rest(); } }
void AXRMotorPart::PowerChanged(bool bOn) { if (PowerUse == EXRPowerUse::Follow) { if (bOn) { Open(); } else { Close(); } } }

void AXRMotorPart::Toggle()
{
	if (!Accepts() || AXRVehiclePower::IsRepeat(*this, LastToggle)) { return; }
	if (IsMoving()) { Stop(); }
	else if (State == EXRMotorState::Shut || (State == EXRMotorState::Stopped && !bLastOpening)) { Open(); }
	else { Close(); }
}

void AXRMotorPart::Go(bool bOpen, double Delay)
{
	const EXRMotorState To = bOpen ? EXRMotorState::Opening : EXRMotorState::Closing;
	if (State == To || State == (bOpen ? EXRMotorState::Open : EXRMotorState::Shut)) { return; }
	if (!IsMoving()) { NextBeep = 0; }
	Wait = Delay;
	bStarted = false;
	bLastOpening = bOpen;
	SetState(To);
}

void AXRMotorPart::Rest()
{
	SetState(Motion.Value <= Motion.Min ? EXRMotorState::Shut : Motion.Value >= Motion.Max ? EXRMotorState::Open : EXRMotorState::Stopped);
}

void AXRMotorPart::SetState(EXRMotorState NewState)
{
	State = NewState;
	if (!IsMoving()) { bStarted = false; UpdateMotorSound(); }
	OnStateChanged.Broadcast(State);
}

void AXRMotorPart::Obstruct(AActor* Obstacle)
{
	++ObstructedCount;
	LastObstacle = Obstacle;
	if (State == EXRMotorState::Closing) { Go(true, 0); bStarted = IsMoving(); }
	else { Stop(); }
	PlaySound(ObstructedSound, *ContactBox);
	OnObstructed.Broadcast(Obstacle);
}

// ── Motion ──

void AXRMotorPart::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsMoving()) { return; }
	if (bLocked && !IsViewer()) { Stop(); return; }
	NextBeep -= DeltaSeconds;
	if (BeepSound && NextBeep <= 0) { NextBeep = BeepEvery; PlaySound(BeepSound, *ContactBox); }
	if (IsViewer()) { return; }

	// ── 1) Wait: delay, then for hands ──
	const double Used = FMath::Min(static_cast<double>(DeltaSeconds), Wait);
	Wait -= Used;
	if (!bStarted && (Wait > 0 || MustWait())) { UpdateMotorSound(); return; }
	bStarted = true;
	UpdateMotorSound();

	// ── 2) Move. Closing goes in steps of 1 deg or cm, so a slow frame cannot jump over an obstacle ──
	const bool bOpening = State == EXRMotorState::Opening;
	const double Target = bOpening ? Motion.Max : Motion.Min;
	if (Motion.Value == Target)
	{
		// Arrived one frame ago, so hands were checked at the end position too
		PlaySound(bOpening ? OpenedSound : ShutSound, *ContactBox);
		Rest();
		return;
	}
	const double Speed = (Motion.Max - Motion.Min) / FMath::Max(bOpening ? OpenSeconds : CloseSeconds, 0.1f);
	const double From = Motion.Value, To = FMath::FInterpConstantTo(From, Target, DeltaSeconds - Used, Speed);
	TArray<UBoxComponent*> Boxes;
	if (!bOpening && !ObstacleTag.IsNone()) { GetObstacleBoxes(Boxes); }
	if (!Boxes.IsEmpty())
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(To - From)));
		double Clear = From;
		for (int32 I = 1; I <= Steps; ++I)
		{
			const double Next = FMath::Lerp(From, To, static_cast<double>(I) / Steps);
			if (AActor* Obstacle = FindObstacle(Boxes, Clear, Next)) { SetValue(Clear); Obstruct(Obstacle); return; }
			Clear = Next;
		}
	}
	SetValue(To);
}

bool AXRMotorPart::MustWait() const
{
	if (!bStopAtHands) { return false; }
	if (HandInTheWay(0) || HandInTheWay(1)) { return true; }
	// Finger still on a button that rides on this part
	for (const FXRMotorButton& Item : Buttons) { if (Item.Button && Item.Button->IsTouched() && Item.Button->IsAttachedTo(this)) { return true; } }
	return false;
}

bool AXRMotorPart::HandInTheWay(int32 Hand) const
{
	// The hand would push it one way, the motor moves it the other way
	return Motion.IsTouching(Hand) && Motion.GetPushDirection(Hand) == (State == EXRMotorState::Opening ? -1 : 1);
}

void AXRMotorPart::UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2])
{
	// While it moves, a hand it runs into never slips through: a slow frame can bring it deeper than Break Depth at once
	Motion.BreakDepthCm = bStopAtHands && IsMoving() && bStarted ? MAX_dbl : BreakDepthCm;
	Super::UpdateHands(Frame, DeltaSeconds, Stops);
	if (!bStopAtHands || !IsMoving() || !bStarted) { return; }
	for (int32 H = 0; H < 2; ++H)
	{
		if (Frame.Hands[H].bTracked && HandInTheWay(H) && Motion.GetStop(H).Size() > CaughtDepthCm) { Obstruct(Frame.Owner.Get()); return; }
	}
}

// ── Viewers ──

void AXRMotorPart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXRMotorPart, LastObstacle);
}

void AXRMotorPart::WriteState(FXRPartState& Out) const
{
	Super::WriteState(Out);
	Out.Mode = static_cast<int32>(State) * 2 + (bStarted ? 1 : 0);
	Out.Count = ObstructedCount;
}

void AXRMotorPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	Super::ShowState(In, DeltaSeconds, bFirst);
	const EXRMotorState Before = State, Now = static_cast<EXRMotorState>(In.Mode / 2);
	if (Now != Before)
	{
		if (!IsMoving()) { NextBeep = 0; }
		if (!bFirst && (Now == EXRMotorState::Open || Now == EXRMotorState::Shut)) { PlaySound(Now == EXRMotorState::Open ? OpenedSound : ShutSound, *ContactBox); }
		SetState(Now);
	}
	bStarted = (In.Mode & 1) != 0;
	UpdateMotorSound();
	if (In.Count == ObstructedCount) { return; }
	ObstructedCount = In.Count;
	if (!bFirst) { PlaySound(ObstructedSound, *ContactBox); OnObstructed.Broadcast(LastObstacle); }
}

// ── Obstacles ──

void AXRMotorPart::GetObstacleBoxes(TArray<UBoxComponent*>& Out) const
{
	TArray<UXRObstacleBoxComponent*> Own;
	GetComponents(Own);
	for (UXRObstacleBoxComponent* Box : Own) { if (Box->IsAttachedTo(Mover)) { Out.Add(Box); } }
	if (Out.IsEmpty()) { Out.Add(ContactBox); }
}

FTransform AXRMotorPart::BoxAt(const UBoxComponent& Box, double Value) const
{
	const FTransform MoverNow(Mover->GetComponentQuat(), Mover->GetComponentLocation());
	return FTransform(Box.GetComponentQuat(), Box.GetComponentLocation()).GetRelativeTransform(MoverNow) * Motion.ValueTransform(Value);
}

AActor* AXRMotorPart::FindObstacle(const TArray<UBoxComponent*>& Boxes, double From, double To) const
{
	const double Half = FMath::Abs(To - From) * 0.5;
	for (const UBoxComponent* Box : Boxes)
	{
		// Box halfway, grown by what it travels to either end
		const FTransform Pose = BoxAt(*Box, (From + To) * 0.5);
		const FVector Size = Box->GetScaledBoxExtent().GetAbs();
		const double Margin = Motion.bSlide ? Half : (Pose.GetLocation().Size2D() + Size.Size()) * FMath::DegreesToRadians(Half);
		const FTransform World = Pose * GetAxisSpace();
		TArray<FOverlapResult> Hits;
		GetWorld()->OverlapMultiByObjectType(Hits, World.GetLocation(), World.GetRotation(), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
			FCollisionShape::MakeBox(Size + FVector(Margin)), FCollisionQueryParams(SCENE_QUERY_STAT(XRMotorPart), false, this));
		for (const FOverlapResult& Hit : Hits)
		{
			AActor* Actor = Hit.GetActor();
			if (Actor && Actor->ActorHasTag(ObstacleTag) && !Actor->IsAttachedTo(this)) { return Actor; }
		}
	}
	return nullptr;
}

// ── Sound ──

void AXRMotorPart::UpdateMotorSound()
{
	USoundBase* Sound = State == EXRMotorState::Closing && ClosingSound ? ClosingSound : MotorSound;
	MotorLoop.Set(IsMoving() && bStarted ? Sound : nullptr, *ContactBox, SoundVolume, SoundAttenuation);
}

#if WITH_EDITOR
void AXRMotorPart::GetGuideBoxes(TArray<UBoxComponent*>& Out) const
{
	Super::GetGuideBoxes(Out);
	TArray<UBoxComponent*> Boxes;
	GetObstacleBoxes(Boxes);
	for (UBoxComponent* Box : Boxes) { Out.AddUnique(Box); }
}

void AXRMotorPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	for (const FXRMotorButton& Item : Buttons) { if (!Item.Button) { Out.Add(TEXT("Buttons: an entry has no button")); break; } }
	TArray<UXRObstacleBoxComponent*> Own;
	GetComponents(Own);
	for (const UXRObstacleBoxComponent* Box : Own) { if (!Box->IsAttachedTo(Mover)) { Out.Add(FString::Printf(TEXT("%s must be under Mover, it is not used"), *Box->GetName())); } }
	const bool bBlueprintEditor = !GetWorld() || GetWorld()->WorldType == EWorldType::EditorPreview; // No car there
	if (PowerUse != EXRPowerUse::None && !Power && !bBlueprintEditor)
	{
		int32 Count = 0;
		AXRVehiclePower::FindOnly(GetWorld(), &Count);
		if (Count == 0) { Out.Add(TEXT("Power: no XR Vehicle Power in the level")); }
		if (Count > 1) { Out.Add(TEXT("Power: several XR Vehicle Power in the level, choose one")); }
	}
}

void AXRMotorPart::DescribeGuide(FXRGuideLines& Out) const
{
	Super::DescribeGuide(Out);
	// Where it looks for obstacles last, when it is shut. Anything tagged that reaches in here keeps it from shutting
	TArray<UBoxComponent*> Boxes;
	GetObstacleBoxes(Boxes);
	for (const UBoxComponent* Box : Boxes) { Out.Box(BoxAt(*Box, Motion.Min), Box->GetScaledBoxExtent().GetAbs(), FColor::Orange); }
}
#endif
