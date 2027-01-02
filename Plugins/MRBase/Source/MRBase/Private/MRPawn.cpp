// Copyright GMTCK CX.

#include "MRPawn.h"
#include "MRVarjoInputComponent.h"
#include "MRMaskingComponent.h"
#include "MRMarkerDebugComponent.h"
#include "MRHandDebugComponent.h"
#include "MRHandInteractionComponent.h"
#include "MRSpectatorComponent.h"
#include "MRDesktopPanelComponent.h"
#include "MRTuningWindowComponent.h"

#include "Camera/CameraComponent.h"
#include "MotionControllerComponent.h"
#include "EnhancedInputComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRPawn, Log, All);

AMRPawn::AMRPawn()
{
	PrimaryActorTick.bCanEverTick = false;

	VROrigin = CreateDefaultSubobject<USceneComponent>(TEXT("VROrigin"));
	SetRootComponent(VROrigin);

	// 카메라는 HMD 추적을 따름.
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(VROrigin);

	LeftController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("LeftController"));
	LeftController->SetupAttachment(VROrigin);
	LeftController->SetTrackingMotionSource(FName("Left"));

	RightController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("RightController"));
	RightController->SetupAttachment(VROrigin);
	RightController->SetTrackingMotionSource(FName("Right"));

	VarjoInput = CreateDefaultSubobject<UMRVarjoInputComponent>(TEXT("VarjoInput"));
	Masking    = CreateDefaultSubobject<UMRMaskingComponent>(TEXT("Masking"));

	// 운영자는 데스크톱 창에서 세션을 제어함.
	DesktopPanel = CreateDefaultSubobject<UMRDesktopPanelComponent>(TEXT("DesktopPanel"));

	// 깊이·노출·차량 미세 이동을 수치로 조정함.
	TuningWindow = CreateDefaultSubobject<UMRTuningWindowComponent>(TEXT("TuningWindow"));

	// MR.DebugMarkers가 켜진 동안만 표시함.
	MarkerDebug = CreateDefaultSubobject<UMRMarkerDebugComponent>(TEXT("MarkerDebug"));

	// 손 진단은 토글이 켜진 동안만 표시함.
	HandDebug = CreateDefaultSubobject<UMRHandDebugComponent>(TEXT("HandDebug"));

	// 실제 손으로 가상 부품을 밀고 잡음.
	HandInteraction = CreateDefaultSubobject<UMRHandInteractionComponent>(TEXT("HandInteraction"));

	// 관찰자 모드는 추가 카메라 비용이 있어 기본으로 끔.
	Spectator = CreateDefaultSubobject<UMRSpectatorComponent>(TEXT("Spectator"));

}

void AMRPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 입력 컴포넌트 생성 이후 바인딩함.
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		VarjoInput->SetupInput(EIC);

	}
}
