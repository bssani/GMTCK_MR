// Copyright GMTCK CX.
//
// 추적한 실제 손을 공용 손 판정(XRHands)에 넣음. 문·버튼 같은 부품은 이 컴포넌트를 모름.
// 손 모델은 그리지 않음. MR에서는 실제 손이 보임.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "XRHandSource.h"
#include "XRHandTarget.h"
#include "MRHandInteractionComponent.generated.h"

UCLASS(ClassGroup = (MR), meta = (BlueprintSpawnableComponent), DisplayName = "MR Hand Interaction")
class MRBASE_API UMRHandInteractionComponent : public UActorComponent, public IXRHandSource
{
	GENERATED_BODY()

public:
	UMRHandInteractionComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void SetAway(bool bAway) override { Frame.bAway = bAway; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MR|Hands", meta=(ToolTip="How far fingers must close to grab a part.")) FXRHandGrabSettings Grab;

	/** 0 왼손, 1 오른손. */
	const FXRHandSample& GetTrackedHand(int32 Hand) const { return Frame.Hands[Hand]; }

private:
	void ReadHand(int32 Hand, FXRHandSample& Out) const;

	FXRHandFrame Frame;
};
