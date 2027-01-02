#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "XRHandSource.generated.h"

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class UXRHandSource : public UInterface
{
	GENERATED_BODY()
};

// The component on the Pawn that reads the hands of one headset and drives hand targets. One per headset plugin
class XRHANDS_API IXRHandSource
{
	GENERATED_BODY()
public:
	virtual void SetAway(bool bAway) = 0; // While the Pawn is moved: hands let go and touch nothing
};
