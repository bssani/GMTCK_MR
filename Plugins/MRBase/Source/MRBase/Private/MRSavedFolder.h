// Copyright GMTCK CX.
#pragma once

#include "CoreMinimal.h"

namespace MRSavedFolder
{
	/** Copies OldDir to NewDir once. Does nothing when NewDir exists or OldDir does not. OldDir is never changed. */
	bool CopyOnce(const FString& OldDir, const FString& NewDir);
}
