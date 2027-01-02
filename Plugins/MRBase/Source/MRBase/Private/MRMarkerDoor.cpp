// Copyright GMTCK CX.
#include "MRMarkerDoor.h"
#include "MRTuningSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRMarkerDoor, Log, All);

namespace
{
	/** 경첩에 이보다 가까운 마커는 몇 mm 흔들림에도 각도가 크게 튐(cm). */
	constexpr double MRDoorMinRadius = 10.0;
	constexpr int32 MRDoorSampleCount = 10;
	/** 표본이 평균에서 이만큼 벗어나면 문이 움직이는 중으로 봄(cm). */
	constexpr double MRDoorStillDistance = 1.0;
	/** 이보다 오래된 관측으로는 닫힌 기준을 잡지 않음(초). */
	constexpr double MRDoorSampleMaxAge = 0.5;
}

AMRMarkerDoor::AMRMarkerDoor()
{
	Mover = CreateDefaultSubobject<USceneComponent>(TEXT("Mover"));
	Mover->SetupAttachment(GetRootComponent());
}

void AMRMarkerDoor::BeginPlay()
{
	Super::BeginPlay();
	if (MinAngle > 0.f || MaxAngle < 0.f || MinAngle >= MaxAngle)
	{
		UE_LOG(LogMRMarkerDoor, Warning, TEXT("%s: Min Angle and Max Angle must contain 0, the closed position."), *GetName());
	}
}

bool AMRMarkerDoor::FindMarkerAngle(const FVector& MarkerWorld, float& OutAngle) const
{
	const FVector Local = GetActorTransform().InverseTransformPositionNoScale(MarkerWorld);
	if (Local.Size2D() < MRDoorMinRadius) { return false; }
	OutAngle = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)));
	return true;
}

void AMRMarkerDoor::ReceiveMarkerPose(const FTransform& Marker)
{
	const FVector Location = Marker.GetLocation();
	if (Location.ContainsNaN()) { return; }
	LoadClosed();
	const double Now = GetWorld()->GetRealTimeSeconds();
	// 위치 추적만 끊기면 Lost 없이 관측이 멈추므로(VarjoMarkersPlugin.cpp), 그 전 표본은 시간으로 버림.
	if (Now - LastSampleTime > MRDoorSampleMaxAge) { Samples.Reset(); }
	else if (Samples.Num() >= MRDoorSampleCount) { Samples.RemoveAt(0); }
	Samples.Add(Location);
	LastSampleTime = Now;
	if (bFollow) { UpdateDoor(Location); }
}

void AMRMarkerDoor::UpdateDoor(const FVector& MarkerWorld)
{
	float Angle;
	if (!bHasClosed || !FindMarkerAngle(MarkerWorld, Angle)) { return; }
	OpenAngle = FMath::Clamp(FMath::FindDeltaAngleDegrees(ClosedAngle, Angle), FMath::Min(MinAngle, MaxAngle), FMath::Max(MinAngle, MaxAngle));
	Mover->SetRelativeRotation(FRotator(0.f, OpenAngle, 0.f));
}

void AMRMarkerDoor::HandleMarkerLost(int32 Id)
{
	Super::HandleMarkerLost(Id);
	if (Id == MarkerId) { Samples.Reset(); }
}

bool AMRMarkerDoor::SetClosed(FString& OutProblem)
{
	const UWorld* World = GetWorld();
	if (!World || !IsMarkerTracked() || Samples.Num() < MRDoorSampleCount || World->GetRealTimeSeconds() - LastSampleTime > MRDoorSampleMaxAge)
	{
		OutProblem = TEXT("not in view");
		return false;
	}
	FVector Mean = FVector::ZeroVector;
	for (const FVector& Sample : Samples) { Mean += Sample / Samples.Num(); }
	for (const FVector& Sample : Samples)
	{
		if (FVector::Dist(Sample, Mean) > MRDoorStillDistance) { OutProblem = TEXT("moving"); return false; }
	}
	float Angle;
	if (!FindMarkerAngle(Mean, Angle)) { OutProblem = TEXT("too close to the hinge"); return false; }
	ClosedAngle = Angle;
	bHasClosed = bClosedLoaded = true;
	if (UMRTuningSubsystem* Tuning = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMRTuningSubsystem>() : nullptr)
	{
		Tuning->SaveValue(GetSaveKey(), ClosedAngle);
	}
	UpdateDoor(Mean);
	UE_LOG(LogMRMarkerDoor, Log, TEXT("%s: Marker %d closed at %.2f deg"), *GetName(), MarkerId, ClosedAngle);
	return true;
}

FText AMRMarkerDoor::SetAllClosed(UWorld* World)
{
	int32 Total = 0, Done = 0;
	FString FirstProblem;
	if (World)
	{
		for (TActorIterator<AMRMarkerDoor> It(World); It; ++It)
		{
			if (It->IsActorBeingDestroyed() || It->MarkerId == 0) { continue; }
			++Total;
			FString Problem;
			if (It->SetClosed(Problem)) { ++Done; }
			// 버튼 옆 한 줄에 들어가도록 첫 이유만 보임.
			else if (FirstProblem.IsEmpty()) { FirstProblem = FString::Printf(TEXT(" · Marker %d %s"), It->MarkerId, *Problem); }
		}
	}
	return FText::FromString(Total == 0 ? FString(TEXT("No doors")) : FString::Printf(TEXT("%d of %d set%s"), Done, Total, *FirstProblem));
}

FName AMRMarkerDoor::GetSaveKey() const
{
	// 차량마다 경첩 위치가 다르므로 붙은 차량까지 구분함. Root에 직접 붙인 문은 차량과 같이 바뀌지 않아 기준도 하나임.
	const AActor* Parent = GetAttachParentActor();
	return FName(*FString::Printf(TEXT("MarkerDoor.%s.%s.%d"), Parent ? *Parent->GetClass()->GetName() : TEXT("Level"), *GetClass()->GetName(), MarkerId));
}

void AMRMarkerDoor::LoadClosed()
{
	// 차량 로더는 BeginPlay 뒤에 붙이므로 첫 관측 때 읽음.
	if (bClosedLoaded) { return; }
	bClosedLoaded = true;
	const UMRTuningSubsystem* Tuning = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMRTuningSubsystem>() : nullptr;
	bHasClosed = Tuning && Tuning->GetSavedValue(GetSaveKey(), ClosedAngle);
}

FString AMRMarkerDoor::GetLabelNote() const
{
	return bHasClosed ? FString::Printf(TEXT(" · %.0f°"), OpenAngle)
		: IsMarkerTracked() ? FString(TEXT(" · closed position not set")) : FString();
}

#if WITH_EDITOR
bool AMRMarkerDoor::CanEditChange(const FProperty* Property) const
{
	// 문은 경첩에 고정되고 마커 자리는 Set doors closed로 재므로 쓰지 않는 값임.
	return Super::CanEditChange(Property) && Property->GetFName() != GET_MEMBER_NAME_CHECKED(AMRMarkerFollower, MarkerToActor);
}
#endif
