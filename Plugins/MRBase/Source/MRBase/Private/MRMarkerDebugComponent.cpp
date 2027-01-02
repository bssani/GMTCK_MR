// Copyright GMTCK CX.

#include "MRMarkerDebugComponent.h"
#include "MRSubsystem.h"
#include "MRVehicleRoot.h"
#include "MRHandTracking.h"

#include "Components/TextRenderComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRDebug, Log, All);

static TAutoConsoleVariable<int32> CVarDebugMarkers(
	TEXT("MR.DebugMarkers"),
	0,
	TEXT("Draw Varjo marker poses exactly as the plugin reports them (no transform applied).\n")
	TEXT("  0: off\n")
	TEXT("  1: on"),
	ECVF_Cheat);

static FAutoConsoleCommandWithWorld GMRDumpMarkers(
	TEXT("MR.DumpMarkers"), TEXT("Log every observed marker world pose in cm and degrees."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		for (TObjectIterator<UMRMarkerDebugComponent> It; It; ++It)
		{
			if (World && It->GetWorld() == World && It->IsRegistered()) { It->DumpMarkers(); }
		}
	}));

UMRMarkerDebugComponent::UMRMarkerDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

UMRSubsystem* UMRMarkerDebugComponent::GetMR() const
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

float UMRMarkerDebugComponent::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0f;
}

void UMRMarkerDebugComponent::BeginPlay()
{
	Super::BeginPlay();

	Subsystem = GetMR();
	if (Subsystem)
	{
		Subsystem->OnMarkerDetected.AddDynamic(this, &UMRMarkerDebugComponent::HandleMarkerDetected);
		Subsystem->OnMarkerMoved.AddDynamic(this, &UMRMarkerDebugComponent::HandleMarkerMoved);
		Subsystem->OnMarkerLost.AddDynamic(this, &UMRMarkerDebugComponent::HandleMarkerLost);
	}
}

void UMRMarkerDebugComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Subsystem)
	{
		Subsystem->OnMarkerDetected.RemoveDynamic(this, &UMRMarkerDebugComponent::HandleMarkerDetected);
		Subsystem->OnMarkerMoved.RemoveDynamic(this, &UMRMarkerDebugComponent::HandleMarkerMoved);
		Subsystem->OnMarkerLost.RemoveDynamic(this, &UMRMarkerDebugComponent::HandleMarkerLost);
	}
	Super::EndPlay(Reason);
}

// Detected is the event that matters most: the plugin fires it once per ID per session, so a second
// one only appears if Recalibrate really did reset marker tracking.
void UMRMarkerDebugComponent::HandleMarkerDetected(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size)
{
	FMRDebugMarker& Entry = Markers.FindOrAdd(MarkerId);
	Entry.Position       = Position;
	Entry.Rotation       = Rotation;
	Entry.Size           = Size;
	Entry.LastUpdateTime = Now();
	Entry.bLost          = false;

	UE_LOG(LogMRDebug, Warning,
		TEXT("[%7.2fs] DETECTED  id=%d  pos=(%.1f, %.1f, %.1f)  rot=(P%.1f Y%.1f R%.1f)  size=(%.3f x %.3f)"),
		Entry.LastUpdateTime, MarkerId, Position.X, Position.Y, Position.Z,
		Rotation.Pitch, Rotation.Yaw, Rotation.Roll, Size.X, Size.Y);
}

void UMRMarkerDebugComponent::HandleMarkerMoved(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size)
{
	FMRDebugMarker& Entry = Markers.FindOrAdd(MarkerId);

	// Re-acquisition after a loss arrives as Moved, never as Detected — worth seeing explicitly.
	if (Entry.bLost)
	{
		UE_LOG(LogMRDebug, Warning, TEXT("[%7.2fs] RE-ACQUIRED id=%d (as Moved, not Detected)"), Now(), MarkerId);
	}

	Entry.Position       = Position;
	Entry.Rotation       = Rotation;
	Entry.Size           = Size;
	Entry.LastUpdateTime = Now();
	Entry.bLost          = false;
	++Entry.MoveCount;
}

void UMRMarkerDebugComponent::HandleMarkerLost(int32 MarkerId)
{
	if (FMRDebugMarker* Entry = Markers.Find(MarkerId))
	{
		Entry->bLost = true;
	}
	UE_LOG(LogMRDebug, Warning, TEXT("[%7.2fs] LOST      id=%d"), Now(), MarkerId);
}

void UMRMarkerDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const bool bDraw = CVarDebugMarkers.GetValueOnGameThread() != 0;
	if (bDraw)
	{
		Draw();
	}
	if (bDraw || bLabelsShown)
	{
		UpdateLabels(bDraw);
	}
}

void UMRMarkerDebugComponent::Draw() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (const TPair<int32, FMRDebugMarker>& Pair : Markers)
	{
		const FMRDebugMarker& M = Pair.Value;

		// Drawn from the RAW reported pose. If these axes do not land on the physical marker, the
		// world-space assumption is wrong and no amount of calibration maths will fix it.
		DrawDebugCoordinateSystem(World, M.Position, M.Rotation, AxisLength, false, -1.0f, 0, 0.5f);

		const FColor Colour = M.bLost ? FColor::Red : FColor::Green;
		// ID and tracking mode are on the marker's label (UpdateLabels): geometry in the world, so the headset shows it
		// at the marker, not only the monitor.

		// The physical marker's footprint, so a wrong size shows up as an obviously wrong square.
		if (M.Size.X > 0.0f)
		{
			const FVector HalfSize(M.Size.X * 0.5f, M.Size.Y * 0.5f, 0.1f); // 이미 cm로 들어옴. 여기서는 절반만 계산함.
			DrawDebugBox(World, M.Position, HalfSize, M.Rotation.Quaternion(), Colour, false, -1.0f, 0, 0.3f);
			// Filled and see-through, so the footprint still reads from across the room.
			DrawDebugSolidBox(World, M.Position, FVector(HalfSize.X, HalfSize.Y, 0.05f), M.Rotation.Quaternion(), FColor(Colour.R, Colour.G, Colour.B, 60));
		}
	}

	if (bDrawVehicleAnchor)
	{
		for (TActorIterator<AMRVehicleRoot> It(World); It; ++It)
		{
			// Marker (above) vs calibrated result (here) drawn together — the gap between them is
			// the calibration error, separated from whatever the marker itself is doing.
			DrawDebugCoordinateSystem(World, It->GetActorLocation(), It->GetActorRotation(), AxisLength * 3.0f, false, -1.0f, 0, 1.0f);
			DrawDebugString(World, It->GetActorLocation() + FVector(0, 0, AxisLength * 3.0f),
				TEXT("VehicleAnchor"), nullptr, FColor::Cyan, 0.0f, true);
		}
	}
#endif
}

TArray<int32> UMRMarkerDebugComponent::GetVisibleMarkerIds() const
{
	TArray<int32> Ids;
	for (const auto& Pair : Markers) { if (!Pair.Value.bLost) { Ids.Add(Pair.Key); } }
	Ids.Sort(); return Ids;
}

void UMRMarkerDebugComponent::DumpMarkers() const
{
	UE_LOG(LogMRDebug, Warning, TEXT("===== MRBase marker dump (%d seen this session) ====="), Markers.Num());
	for (const TPair<int32, FMRDebugMarker>& Pair : Markers)
	{
		const FMRDebugMarker& M = Pair.Value;
		UE_LOG(LogMRDebug, Warning,
			TEXT("  id=%-4d %s  pos=(%.2f, %.2f, %.2f) cm  rot=(P%.2f Y%.2f R%.2f) deg  moves=%d  last=%.2fs"),
			Pair.Key, M.bLost ? TEXT("LOST   ") : TEXT("tracked"),
			M.Position.X, M.Position.Y, M.Position.Z,
			M.Rotation.Pitch, M.Rotation.Yaw, M.Rotation.Roll, M.MoveCount, M.LastUpdateTime);
	}
}

void UMRMarkerDebugComponent::UpdateLabels(bool bVisible)
{
	bLabelsShown = bVisible;

	FTransform Head;
	const bool bHaveHead = bVisible && MRHands::GetHeadTransform(GetWorld(), Head);

	for (TPair<int32, FMRDebugMarker>& Pair : Markers)
	{
		FMRDebugMarker& M = Pair.Value;
		UTextRenderComponent* Label = M.Label.Get();

		if (!bVisible)
		{
			if (Label)
			{
				Label->SetVisibility(false);
			}
			continue;
		}

		if (!Label)
		{
			Label = CreateLabel();
			M.Label = Label;
			if (!Label)
			{
				continue;
			}
		}

		// The mode the plugin holds right now: the only way to see whether the profile's tracking mode reached the plugin.
		EMRMarkerTrackingMode Mode = EMRMarkerTrackingMode::Stationary;
		const bool bKnownMode = Subsystem && Subsystem->GetMarkerTrackingMode(Pair.Key, Mode);
		const TCHAR* ModeText = !bKnownMode ? TEXT("mode ?")
			: (Mode == EMRMarkerTrackingMode::Dynamic ? TEXT("Dynamic") : TEXT("Stationary"));

		Label->SetText(FText::FromString(FString::Printf(TEXT("ID %d  %s%s"), Pair.Key, ModeText, M.bLost ? TEXT("  LOST") : TEXT(""))));
		Label->SetTextRenderColor(M.bLost ? FColor::Red : FColor::Green);

		const FVector Location = M.Position + FVector(0.0, 0.0, AxisLength + LabelSize);
		Label->SetWorldLocation(Location);
		if (bHaveHead)
		{
			// A text render component reads correctly from the side its X axis points to.
			Label->SetWorldRotation((Head.GetLocation() - Location).Rotation());
		}
		Label->SetVisibility(true);
	}
}

UTextRenderComponent* UMRMarkerDebugComponent::CreateLabel()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return nullptr;
	}

	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(Owner);
	if (USceneComponent* Root = Owner->GetRootComponent())
	{
		Label->SetupAttachment(Root);
	}
	// Placed where the plugin reports the marker, not relative to the pawn.
	Label->SetUsingAbsoluteLocation(true);
	Label->SetUsingAbsoluteRotation(true);
	Label->SetUsingAbsoluteScale(true);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextBottom);
	Label->SetWorldSize(LabelSize);
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->SetCastShadow(false);
	Label->RegisterComponent();
	return Label;
}

void UMRMarkerDebugComponent::SetMarkerDrawing(bool bOn)
{
	// Set with console priority: a value typed at the console would otherwise outrank this and the checkbox would stick.
	CVarDebugMarkers.AsVariable()->Set(bOn ? 1 : 0, ECVF_SetByConsole);
}

bool UMRMarkerDebugComponent::IsMarkerDrawingOn()
{
	return CVarDebugMarkers.GetValueOnGameThread() != 0;
}
