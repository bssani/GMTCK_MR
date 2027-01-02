// Copyright GMTCK CX.
//
// AMRGameMode — minimal base game mode that spawns AMRPawn.
// (Later: pawn-swap for hand-interaction pawn, per the interaction milestone.)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MRGameMode.generated.h"

UCLASS()
class MRBASE_API AMRGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMRGameMode();
};
