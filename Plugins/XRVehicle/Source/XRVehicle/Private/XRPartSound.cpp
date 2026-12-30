#include "XRPartSound.h"

#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace { constexpr float FadeSeconds = 0.1f; } // A loop cut off in the middle clicks

#if WITH_DEV_AUTOMATION_TESTS
TMulticastDelegate<void(const AActor&, const USoundBase*)>& FXRPartSound::OnAsked()
{
	static TMulticastDelegate<void(const AActor&, const USoundBase*)> Asked;
	return Asked;
}
#endif

USoundAttenuation* FXRPartSound::DefaultAttenuation()
{
	static ConstructorHelpers::FObjectFinder<USoundAttenuation> Found(TEXT("/XRVehicle/Sounds/SA_Part"));
	return Found.Object;
}

void FXRPartSound::Play(const AActor& Owner, USoundBase* Sound, const FVector& At, float Volume, USoundAttenuation* Attenuation)
{
	if (!Sound) { return; }
#if WITH_DEV_AUTOMATION_TESTS
	OnAsked().Broadcast(Owner, Sound);
#endif
	UGameplayStatics::PlaySoundAtLocation(&Owner, Sound, At, FRotator::ZeroRotator, Volume, 1, 0, Attenuation);
}

void FXRLoopSound::Set(USoundBase* Sound, USceneComponent& On, float Volume, USoundAttenuation* Attenuation)
{
	if (Sound == Playing) { return; }
#if WITH_DEV_AUTOMATION_TESTS
	FXRPartSound::OnAsked().Broadcast(*On.GetOwner(), Sound);
#endif
	if (IsValid(Audio)) { Audio->FadeOut(FadeSeconds, 0); }
	Playing = Sound;
	Audio = !Sound ? nullptr : UGameplayStatics::SpawnSoundAttached(Sound, &On, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, Volume, 1, 0, Attenuation);
}

void FXRLoopSound::Stop()
{
	if (IsValid(Audio)) { Audio->Stop(); }
	Audio = nullptr;
	Playing = nullptr;
}
