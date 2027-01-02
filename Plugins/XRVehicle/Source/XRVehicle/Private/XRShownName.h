#pragma once

#include "GameFramework/Actor.h"

// The Outliner name of an Actor, also in a packaged program
namespace XRShownName
{
	inline FText Get(const AActor& Actor, const FText& Chosen, const FString& Saved)
	{
		if (!Chosen.IsEmpty()) { return Chosen; }
		FString Name = Saved;
#if WITH_EDITOR
		Name = Actor.GetActorLabel(); // Play in the editor does not save
#endif
		return FText::FromString(FName::NameToDisplayString(Name, false)); // MirrorLeft: Mirror Left
	}
#if WITH_EDITOR
	inline void Save(const AActor& Actor, FString& Saved) { if (!Actor.IsTemplate()) { Saved = Actor.GetActorLabel(); } }
#endif
}
