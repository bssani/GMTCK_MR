// Copyright GMTCK CX.
#include "MRMarkerFollower.h"
#include "MRSubsystem.h"
#include "MRMarkerProfile.h"
#include "MRVehicleRoot.h"
#include "MRPlacementComponent.h"
#include "MRHandTracking.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRMarkerFollower, Log, All);

AMRMarkerFollower::AMRMarkerFollower()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("MarkerLabel"));
	Label->SetupAttachment(GetRootComponent());
	// 박스 회전·크기에 영향받지 않고 읽히도록 절대 좌표를 씀.
	Label->SetAbsolute(true, true, true);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextBottom);
	Label->SetWorldSize(5.f);
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->SetCastShadow(false);
}

void AMRMarkerFollower::BeginPlay()
{
	Super::BeginPlay();
	if (MarkerId == 0)
	{
		UE_LOG(LogMRMarkerFollower, Warning, TEXT("Marker Id is 0. Set the printed marker number to follow it."));
		Label->SetVisibility(false);
		SetActorTickEnabled(false);
		return;
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		Subsystem = GI->GetSubsystem<UMRSubsystem>();
	}
	if (Subsystem)
	{
		Subsystem->OnMarkerDetected.AddDynamic(this, &AMRMarkerFollower::HandleMarkerPose);
		Subsystem->OnMarkerMoved.AddDynamic(this, &AMRMarkerFollower::HandleMarkerPose);
		Subsystem->OnMarkerLost.AddDynamic(this, &AMRMarkerFollower::HandleMarkerLost);
		Subsystem->OnMarkerTrackingChanged.AddDynamic(this, &AMRMarkerFollower::HandleTrackingChanged);
		// 세션 준비 전 자동 추적 시작을 기다리므로 초기 꺼짐은 경고하지 않음.
		bTrackingEnabled = Subsystem->IsMarkerTrackingOn();
		// 캐시 조회는 런타임을 부르지 않으며 감지된 ID만 성공함.
		TryApplyTrackingMode();
	}
	FMRMarkerEntry Entry;
	if (FindCalibrationEntry(Entry))
	{
		UE_LOG(LogMRMarkerFollower, Warning, TEXT("Marker %d is a calibration marker. Car calibration is less accurate while it is Dynamic."), MarkerId);
	}
	for (TActorIterator<AMRMarkerFollower> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->HasActorBegunPlay() && It->MarkerId == MarkerId)
		{
			UE_LOG(LogMRMarkerFollower, Warning, TEXT("Multiple actors follow Marker %d. The last tracking mode request wins."), MarkerId);
			break;
		}
	}
	UpdateLabel();
}

void AMRMarkerFollower::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Subsystem)
	{
		Subsystem->OnMarkerDetected.RemoveDynamic(this, &AMRMarkerFollower::HandleMarkerPose);
		Subsystem->OnMarkerMoved.RemoveDynamic(this, &AMRMarkerFollower::HandleMarkerPose);
		Subsystem->OnMarkerLost.RemoveDynamic(this, &AMRMarkerFollower::HandleMarkerLost);
		Subsystem->OnMarkerTrackingChanged.RemoveDynamic(this, &AMRMarkerFollower::HandleTrackingChanged);
		// 차량 교체는 새 차량을 먼저 만듦. 같은 마커를 이어받은 액터의 모드를 되돌리지 않음.
		bool bTakenOver = false;
		for (TActorIterator<AMRMarkerFollower> It(GetWorld()); It; ++It)
		{
			bTakenOver |= *It != this && It->HasActorBegunPlay() && !It->IsActorBeingDestroyed() && It->MarkerId == MarkerId;
		}
		EMRMarkerTrackingMode CurrentMode;
		if (bModeApplied && !bTakenOver && Subsystem->GetMarkerTrackingMode(MarkerId, CurrentMode))
		{
			FMRMarkerEntry Entry;
			const EMRMarkerTrackingMode RestoreMode = FindCalibrationEntry(Entry)
				? Entry.TrackingMode : EMRMarkerTrackingMode::Stationary;
			// 종료 중 세션이 없어도 서브시스템의 running 검사로 보호됨.
			Subsystem->SetMarkerTrackingMode(MarkerId, RestoreMode);
		}
	}
	Super::EndPlay(Reason);
}

bool AMRMarkerFollower::FindCalibrationEntry(FMRMarkerEntry& OutEntry) const
{
	for (TActorIterator<AMRVehicleRoot> It(GetWorld()); It; ++It)
	{
		const UMRMarkerProfile* Profile = It->Placement ? It->Placement->MarkerProfile.Get() : nullptr;
		if (Profile && Profile->FindEntry(MarkerId, OutEntry) && OutEntry.Role == EMRMarkerRole::Calibration)
		{
			return true;
		}
	}
	return false;
}

void AMRMarkerFollower::SetFollow(bool bEnable)
{
	bFollow = bEnable;
}

void AMRMarkerFollower::SetTrackingMode(EMRMarkerTrackingMode Mode)
{
	TrackingMode = Mode;
	bModePending = true;
	TryApplyTrackingMode();
}

void AMRMarkerFollower::TryApplyTrackingMode()
{
	if (!Subsystem || MarkerId == 0 || !bModePending) { return; }
	EMRMarkerTrackingMode CurrentMode;
	if (!bCanConfigure && !Subsystem->GetMarkerTrackingMode(MarkerId, CurrentMode)) { return; }
	if (Subsystem->SetMarkerTrackingMode(MarkerId, TrackingMode))
	{
		bModePending = false;
		bModeApplied = true;
	}
}

void AMRMarkerFollower::HandleMarkerPose(int32 Id, FVector Position, FRotator Rotation, FVector2D Size)
{
	if (MarkerId == 0 || Id != MarkerId) { return; }
	const bool bFound = !bTracked;
	bObserved = true;
	bCanConfigure = true;
	bTracked = true;
	TryApplyTrackingMode();
	SetActorHiddenInGame(false);
	ReceiveMarkerPose(FTransform(Rotation, Position));
	UpdateLabel();
	if (bFound) { OnMarkerFound(); }
}

void AMRMarkerFollower::ReceiveMarkerPose(const FTransform& Marker)
{
	if (!bFollow) { return; }
	FTransform FollowPose = MarkerToActor * Marker;
	// 레벨에서 맞춘 박스 크기는 마커 포즈로 덮어쓰지 않음.
	FollowPose.SetScale3D(GetActorScale3D());
	SetActorTransform(FollowPose);
}

void AMRMarkerFollower::HandleMarkerLost(int32 Id)
{
	if (MarkerId == 0 || Id != MarkerId || !bTracked) { return; }
	bTracked = false;
	if (WhenLost == EMRMarkerWhenLost::Hide) { SetActorHiddenInGame(true); }
	UpdateLabel();
	OnMarkerLost();
}

void AMRMarkerFollower::HandleTrackingChanged(bool bEnabled)
{
	if (!bEnabled)
	{
		if (bTrackingEnabled && !bWarnedTrackingOff)
		{
			UE_LOG(LogMRMarkerFollower, Warning, TEXT("Marker tracking is off. Press V or turn it on in the control window."));
			bWarnedTrackingOff = true;
		}
		HandleMarkerLost(MarkerId);
		// 추적을 다시 켜면 플러그인 설정도 지워지므로 재감지 뒤 재요청함.
		bCanConfigure = false;
		bModePending = true;
	}
	bTrackingEnabled = bEnabled;
}

void AMRMarkerFollower::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateLabel();
}

void AMRMarkerFollower::UpdateLabel()
{
	Label->SetVisibility(bShowLabel && MarkerId != 0);
	if (!bShowLabel || MarkerId == 0) { return; }
	EMRMarkerTrackingMode Mode = EMRMarkerTrackingMode::Stationary;
	const bool bKnownMode = bTracked && Subsystem && Subsystem->GetMarkerTrackingMode(MarkerId, Mode);
	const TCHAR* State = !bTracked ? (bObserved ? TEXT("lost") : TEXT("waiting"))
		: !bKnownMode ? TEXT("mode ?") : Mode == EMRMarkerTrackingMode::Dynamic ? TEXT("Dynamic") : TEXT("Stationary");
	Label->SetText(FText::FromString(FString::Printf(TEXT("Marker %d · %s%s"), MarkerId, State, *GetLabelNote())));
	Label->SetTextRenderColor(bTracked ? FColor::Green : FColor::Yellow);
	const FVector Location = GetActorLocation() + FVector(0, 0, 30);
	Label->SetWorldLocation(Location);
	FTransform Head;
	if (MRHands::GetHeadTransform(GetWorld(), Head))
	{
		Label->SetWorldRotation((Head.GetLocation() - Location).Rotation());
	}
}

#if WITH_EDITOR
void AMRMarkerFollower::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	const FName PropertyName = PropertyChangedEvent.GetPropertyName();
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (HasActorBegunPlay() && PropertyName == GET_MEMBER_NAME_CHECKED(AMRMarkerFollower, TrackingMode))
	{
		SetTrackingMode(TrackingMode);
	}
}
#endif
