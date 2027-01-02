#include "XRVehiclePower.h"

#include "Components/BillboardComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "XRPushButton.h"

AXRVehiclePower::AXRVehiclePower()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(60);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SoundAttenuation = FXRPartSound::DefaultAttenuation();
#if WITH_EDITORONLY_DATA
	if (auto* Icon = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Icon"))) { Icon->SetupAttachment(RootComponent); }
#endif
}

void AXRVehiclePower::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	bOn = bStartOn; // Before any BeginPlay: parts read it there
}

void AXRVehiclePower::BeginPlay()
{
	Super::BeginPlay();
	if (StartButton) { StartButton->OnButtonPressed.AddUniqueDynamic(this, &AXRVehiclePower::TogglePower); }
}

void AXRVehiclePower::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() == NM_Client)
	{
		if (NetOn < 0) { return; }
		Apply(NetOn != 0, bNetShown); // Just joined: no sound
		RunningWait = NetOn == 1 ? 1 : 0; // Begins when it does on the host, also for who joins meanwhile
		if (!bNetShown && NetOn == 2 && RunningSound && !RunningSound->IsLooping()) { Running.Skip(RunningSound); } // Began before, probably over
		bNetShown = true;
	}
	else { RunningWait -= DeltaSeconds; }
	Running.Set(bOn && RunningWait <= 0 ? RunningSound : nullptr, *RootComponent, SoundVolume, SoundAttenuation);
}

void AXRVehiclePower::EndPlay(const EEndPlayReason::Type Reason)
{
	Running.Stop();
	Super::EndPlay(Reason);
}

void AXRVehiclePower::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);
	NetOn = !bOn ? 0 : RunningWait > 0 ? 1 : 2;
}

void AXRVehiclePower::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXRVehiclePower, NetOn);
}

void AXRVehiclePower::SetPower(bool bNewOn) { if (GetNetMode() != NM_Client) { Apply(bNewOn, true); } }

void AXRVehiclePower::Apply(bool bNewOn, bool bSound)
{
	if (bOn == bNewOn) { return; }
	bOn = bNewOn;
	RunningWait = RunningDelay;
	const AActor* From = StartButton ? static_cast<const AActor*>(StartButton) : this;
	if (bSound) { FXRPartSound::Play(*this, bOn ? OnSound : OffSound, From->GetActorLocation(), SoundVolume, SoundAttenuation); }
	OnPowerChanged.Broadcast(bOn);
}

void AXRVehiclePower::TogglePower()
{
	if (IsRepeat(*this, LastToggle)) { return; }
	SetPower(!bOn);
}

bool AXRVehiclePower::IsRepeat(const AActor& Actor, double& LastSeconds)
{
	const double Now = Actor.GetWorld()->GetTimeSeconds();
	if (LastSeconds >= 0 && Now - LastSeconds < 0.3) { return true; }
	LastSeconds = Now;
	return false;
}

AXRVehiclePower* AXRVehiclePower::FindOnly(const UWorld* World, int32* OutCount)
{
	int32 Count = 0;
	AXRVehiclePower* Found = nullptr;
	if (World) { for (TActorIterator<AXRVehiclePower> It(World); It; ++It) { Found = *It; ++Count; } }
	if (OutCount) { *OutCount = Count; }
	return Count == 1 ? Found : nullptr;
}
