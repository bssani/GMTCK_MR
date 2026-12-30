// Copyright GMTCK CX.

#include "MRHandInteractionComponent.h"
#include "MRHandTracking.h"

#include "Engine/World.h"
#include "HeadMountedDisplayTypes.h"

// 점 순서가 엔진과 다르면 엉뚱한 손가락으로 판정하므로 빌드에서 막음.
static_assert(XRHandPointCount == EHandKeypointCount);
static_assert(XRHandPalm == static_cast<int32>(EHandKeypoint::Palm) && XRHandWrist == static_cast<int32>(EHandKeypoint::Wrist));
static_assert(XRHandThumbTip == static_cast<int32>(EHandKeypoint::ThumbTip) && XRHandIndexTip == static_cast<int32>(EHandKeypoint::IndexTip));
static_assert(XRHandIndexProximal == static_cast<int32>(EHandKeypoint::IndexProximal) && XRHandLittleProximal == static_cast<int32>(EHandKeypoint::LittleProximal));
static_assert(XRHandMiddleIntermediate == static_cast<int32>(EHandKeypoint::MiddleIntermediate));

UMRHandInteractionComponent::UMRHandInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UMRHandInteractionComponent::ReadHand(int32 Hand, FXRHandSample& Out) const
{
	Out = FXRHandSample();
	TArray<FVector> Positions;
	TArray<FQuat> Rotations;
	TArray<float> Radii;
	// 손 표시(H)와 같은 보정값을 쓰려고 MRHands를 거침.
	if (!MRHands::GetJoints(GetWorld(), Hand == 0 ? EControllerHand::Left : EControllerHand::Right, Positions, Rotations, Radii)) { return; }
	for (int32 Index = 0; Index < XRHandPointCount; ++Index)
	{
		if (Positions[Index].ContainsNaN()) { return; }
		Out.Points[Index] = Positions[Index];
		// 재지 않은 관절은 반지름이 0으로 올 수 있음.
		const float Radius = Radii.IsValidIndex(Index) ? Radii[Index] : 0.f;
		Out.Radii[Index] = Radius > 0.1f ? FMath::Min(Radius, 2.f) : 0.8f;
	}
	Out.bTracked = true;
}

void UMRHandInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	Frame.Owner = GetOwner();
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		ReadHand(Hand, Frame.Hands[Hand]);
		Frame.Grabs[Hand].Update(Frame.Hands[Hand], Grab, DeltaTime);
	}
	// Stops는 그린 손을 표면에 세우는 값임. 실제 손은 세울 수 없어 쓰지 않음.
	FXRHandStop Stops[2];
	if (UXRHandTargetSubsystem* Targets = GetWorld()->GetSubsystem<UXRHandTargetSubsystem>())
	{
		Targets->Update(Frame, DeltaTime, Stops);
	}
}
