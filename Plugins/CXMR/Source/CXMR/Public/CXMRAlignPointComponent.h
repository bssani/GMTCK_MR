// Copyright GMTCK CX.
// 실물에서도 찾을 수 있는 지점을 차량 Blueprint에 표시함.
// 위치는 메시가 아니라 차량 좌표 기준이라, 이전 모델 실차의 지점도 새 디자인 차량에 놓을 수 있음.
#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CXMRAlignPointComponent.generated.h"

UCLASS(ClassGroup=(CXMR), meta=(BlueprintSpawnableComponent), DisplayName="CXMR Align Point")
class CXMR_API UCXMRAlignPointComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	UCXMRAlignPointComponent();
	/** 컨트롤 창에 보이는 순서. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CXMR|Align Point", meta=(ToolTip="Order in the control window.", ClampMin="1")) int32 Order = 1;
	/** 비우면 컴포넌트 이름 사용함. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CXMR|Align Point", meta=(ToolTip="Name shown to the operator, such as Front left wheel centre. Empty uses the component name.")) FText Label;
	/** 시트·핸들처럼 움직이는 부분은 정렬에 쓰지 않고 오차만 봄. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CXMR|Align Point", meta=(ToolTip="Report the error at this point but do not use it to place the car. Use it for adjustable parts such as the seat or steering wheel.")) bool bCheckOnly = false;

	FString GetDisplayLabel() const;
};
