#include "XRSeat.h"

#include "Camera/CameraComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#include "UObject/ObjectSaveContext.h"
#include "XRPushButton.h"
#include "XRSeatsComponent.h"
#include "XRShownName.h"

DEFINE_LOG_CATEGORY_STATIC(LogXRSeat, Log, All);

AXRSeat::AXRSeat()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Eyes")));
#if WITH_EDITORONLY_DATA
	if (auto* Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"))) { Arrow->SetupAttachment(RootComponent); Arrow->ArrowSize = 0.4f; }
	if (auto* Head = CreateEditorOnlyDefaultSubobject<USphereComponent>(TEXT("Head")))
	{
		Head->SetupAttachment(RootComponent);
		Head->SetRelativeLocation(FVector(-8, 0, 0)); // Eyes are at the front of it
		Head->InitSphereRadius(10);
		Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Head->SetGenerateOverlapEvents(false);
	}
	// Selected seat shows what is seen from there. Without the camera model, which would fill the car
	if (auto* Preview = CreateEditorOnlyDefaultSubobject<UCameraComponent>(TEXT("Preview")))
	{
		Preview->SetupAttachment(RootComponent);
		Preview->SetCameraMesh(nullptr);
		Preview->bDrawFrustumAllowed = false;
	}
#endif
}

void AXRSeat::BeginPlay()
{
	Super::BeginPlay();
	for (AXRPushButton* Button : Buttons) { if (Button) { Button->OnButtonPressed.AddUniqueDynamic(this, &AXRSeat::ButtonPressed); } }
}

void AXRSeat::ButtonPressed()
{
	if (auto* Seats = UXRSeatsComponent::FindLocal(this)) { Seats->MoveTo(this); }
	else { UE_LOG(LogXRSeat, Warning, TEXT("%s: add XR Seats to the Pawn"), *GetName()); }
}

FText AXRSeat::GetShownName() const { return XRShownName::Get(*this, ShownName, SavedLabel); }

FTransform AXRSeat::GetEyes() const { return FTransform(FRotator(0, GetActorForwardVector().Rotation().Yaw, 0), GetActorLocation()); }

AXRSeat* AXRSeat::Find(const UWorld* World, int32 Number)
{
	if (World) { for (TActorIterator<AXRSeat> It(World); It; ++It) { if (It->Number == Number) { return *It; } } }
	return nullptr;
}

AXRSeat* AXRSeat::FindStart(const UWorld* World)
{
	AXRSeat* First = nullptr;
	if (World) { for (TActorIterator<AXRSeat> It(World); It; ++It) { if (!First || It->Number < First->Number) { First = *It; } } }
	return First;
}

#if WITH_EDITOR
void AXRSeat::FindProblems(TArray<FString>& Out) const
{
	for (TActorIterator<AXRSeat> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->Number == Number) { Out.Add(FString::Printf(TEXT("Number %d is also used by %s"), Number, *It->GetActorLabel())); }
	}
	for (const AXRPushButton* Button : Buttons) { if (!Button) { Out.Add(TEXT("Buttons has an empty entry")); break; } }
	if (FMath::Abs(GetActorForwardVector().Z) > 0.9) { Out.Add(TEXT("The arrow must point ahead, not up or down")); }
}

void AXRSeat::PreSave(FObjectPreSaveContext Context)
{
	XRShownName::Save(*this, SavedLabel);
	Super::PreSave(Context);
}

void AXRSeat::CheckForErrors()
{
	Super::CheckForErrors();
	TArray<FString> Found;
	FindProblems(Found);
	for (const FString& Problem : Found)
	{
		FMessageLog("MapCheck").Warning()->AddToken(FUObjectToken::Create(this))->AddToken(FTextToken::Create(FText::FromString(Problem)));
	}
}
#endif
