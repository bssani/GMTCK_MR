#pragma once

// Test helper: sounds that were asked for, in order. Tests have no sound device
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundWave.h"
#include "XRPartSound.h"

struct FXRHeard
{
	TArray<FString> Names; // "-" = loop stopped
	const UWorld* World = nullptr; // Only from here. nullptr = everywhere
	FDelegateHandle Handle;
	explicit FXRHeard(const UWorld* InWorld = nullptr) : World(InWorld)
	{
		Handle = FXRPartSound::OnAsked().AddLambda([this](const AActor& Owner, const USoundBase* Sound)
		{
			if (!World || Owner.GetWorld() == World) { Names.Add(Sound ? Sound->GetName() : TEXT("-")); }
		});
	}
	~FXRHeard() { FXRPartSound::OnAsked().Remove(Handle); }
	UE_NONCOPYABLE(FXRHeard)
	// What was heard since the last call
	FString Take()
	{
		const FString All = FString::Join(Names, TEXT(" "));
		Names.Reset();
		return All;
	}
	static USoundBase* Sound(const TCHAR* Name)
	{
		USoundBase* Found = FindObject<USoundWave>(GetTransientPackage(), Name);
		return Found ? Found : NewObject<USoundWave>(GetTransientPackage(), Name);
	}
};
