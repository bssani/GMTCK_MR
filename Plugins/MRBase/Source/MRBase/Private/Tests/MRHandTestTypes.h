#pragma once
#include "UObject/Object.h"
#include "XRHandTarget.h"
#include "MRHandTestTypes.generated.h"
// 부품 플러그인 없이 손 전달만 확인하는 대상.
UCLASS(Transient)
class UMRHandTestTarget : public UObject, public IXRHandTarget
{
	GENERATED_BODY()
public:
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) override { Last = Frame; ++Calls; }
	FXRHandFrame Last;
	int32 Calls = 0;
};
