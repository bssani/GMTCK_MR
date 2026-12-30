// Copyright GMTCK CX.
#include "CXMRAlignPointComponent.h"

UCXMRAlignPointComponent::UCXMRAlignPointComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// 메시가 없어도 Blueprint 뷰포트에서 위치가 보이게 함.
	bVisualizeComponent = true;
#endif
}

FString UCXMRAlignPointComponent::GetDisplayLabel() const
{
	return FString::Printf(TEXT("%d. %s"), Order, Label.IsEmpty() ? *GetName() : *Label.ToString());
}
