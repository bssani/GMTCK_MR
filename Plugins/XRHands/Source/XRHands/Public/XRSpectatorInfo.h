#pragma once

#include "CoreMinimal.h"
#include "XRSpectatorInfo.generated.h"

class UWorld;

USTRUCT(BlueprintType)
struct XRHANDS_API FXRSpectatorLine
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Spectator") FText Label;
	UPROPERTY(BlueprintReadOnly, Category="Spectator") FText Value;
};

// What people who watch are told. Filled by whoever knows, shown by whoever has a screen
USTRUCT(BlueprintType)
struct XRHANDS_API FXRSpectatorInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Spectator") TArray<FText> InUse; // Parts being used, latest first
	UPROPERTY(BlueprintReadOnly, Category="Spectator") TArray<FXRSpectatorLine> Lines; // Power, seat, viewers...
	void Add(const FText& Label, const FText& Value) { Lines.Add({Label, Value}); }

	// Plugins add what they know. Bind in StartupModule
	using FGather = TMulticastDelegate<void(const UWorld&, FXRSpectatorInfo&)>;
	static FGather& OnGather();
};
