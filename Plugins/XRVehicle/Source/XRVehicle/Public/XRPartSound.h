#pragma once

#include "CoreMinimal.h"
#include "XRPartSound.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;

// Every sound of a part goes through here
struct XRVEHICLE_API FXRPartSound
{
	// Empty sound = silent. Empty attenuation = as set in the sound itself
	static void Play(const AActor& Owner, USoundBase* Sound, const FVector& At, float Volume, USoundAttenuation* Attenuation);
	static USoundAttenuation* DefaultAttenuation(); // Only in constructors
#if WITH_DEV_AUTOMATION_TESTS
	// Tests run without a sound device. Sound: nullptr = loop stopped
	static TMulticastDelegate<void(const AActor&, const USoundBase*)>& OnAsked();
#endif
};

// Sound that lasts as long as a state. A recording that does not loop plays once
USTRUCT()
struct XRVEHICLE_API FXRLoopSound
{
	GENERATED_BODY()
	void Set(USoundBase* Sound, USceneComponent& On, float Volume, USoundAttenuation* Attenuation); // Every frame. nullptr = off
	void Skip(USoundBase* Sound) { Playing = Sound; } // As if it had been played already
	void Stop(); // At once
	const UAudioComponent* GetAudio() const { return Audio; }
private:
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Audio;
	UPROPERTY(Transient) TObjectPtr<USoundBase> Playing; // Not Audio: that is gone when a recording has ended
};
