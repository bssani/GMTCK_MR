#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Subsystems/WorldSubsystem.h"
#include "XRHandTarget.generated.h"

// Same order as EHandKeypoint (Palm, Wrist, Thumb x4, Index x5, Middle x5, Ring x5, Little x5)
constexpr int32 XRHandPointCount = 26;
constexpr int32 XRHandPalm = 0;
constexpr int32 XRHandWrist = 1;
constexpr int32 XRHandThumbTip = 5;
constexpr int32 XRHandIndexProximal = 7;
constexpr int32 XRHandIndexTip = 10;
constexpr int32 XRHandMiddleIntermediate = 13;
constexpr int32 XRHandLittleProximal = 22;

// Tracked hand in world space, never corrected for display (cm)
struct FXRHandSample
{
	bool bTracked = false;
	FVector Points[XRHandPointCount] = {};
	float Radii[XRHandPointCount] = {};
	// Wrist and knuckles only, so opening the fingers does not move it
	XRHANDS_API bool GetPalmFrame(FTransform& Out) const;
};

enum class EXRGrab : uint8 { Pinch, Palm };

USTRUCT(BlueprintType)
struct FXRHandGrabSettings
{
	GENERATED_BODY()
	// Thumb tip to index tip
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab", meta=(Units="cm", ClampMin="0.5")) float PinchCloseCm = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab", meta=(Units="cm", ClampMin="1")) float PinchOpenCm = 3.5f;
	// Mean bend of index, middle and ring finger, all joints added: flat 0, fist about 230
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab", meta=(Units="deg", ClampMin="30")) float PalmCloseDeg = 130;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grab", meta=(Units="deg", ClampMin="10")) float PalmOpenDeg = 90;
};

// Is the hand closed. One entry per EXRGrab
struct XRHANDS_API FXRHandGrab
{
	bool bClosed[2] = {false, false};
	bool bFirm[2] = {false, false}; // False while opening: parts stop moving before they are let go
	double ClosedSeconds[2] = {0, 0};

	void Update(const FXRHandSample& Hand, const FXRHandGrabSettings& Settings, double DeltaSeconds);
	bool JustClosed(EXRGrab Kind) const { const int32 K = static_cast<int32>(Kind); return bClosed[K] && ClosedSeconds[K] <= 0.2; }
	void Use() { ClosedSeconds[0] = ClosedSeconds[1] = 1000; } // One closing grabs once
	static FVector Point(const FXRHandSample& Hand, EXRGrab Kind);
private:
	double UnseenSeconds = 1000;
};

struct FXRHandFrame
{
	FXRHandSample Hands[2]; // Left, Right
	TWeakObjectPtr<AActor> Owner; // Whose hands
	FXRHandGrab Grabs[2];
	TWeakObjectPtr<UObject> Hover[2]; // Nearest target this hand could grab
	TWeakObjectPtr<UObject> Holder[2]; // Set and cleared by the target that holds the hand. A busy hand pushes nothing
	bool bAway = false; // The person is being moved elsewhere: let go of everything, touch nothing
};

// Display correction requested by a target (world, cm)
struct FXRHandStop
{
	bool bContact = false;
	FVector Offset = FVector::ZeroVector;
	// Hand stays on the part it holds; surfaces no longer count
	void Hold(const FVector& InOffset) { bContact = bHeld = true; Offset = InOffset; }
	void Add(const FVector& InOffset)
	{
		if (bHeld) { return; }
		bContact = true;
		const double Depth = InOffset.Size();
		if (Depth < UE_KINDA_SMALL_NUMBER) { return; }
		Faces.Add(FVector4(InOffset / Depth, Depth));
		// Smallest push that clears every face; repeated because slanted faces affect each other
		Offset = FVector::ZeroVector;
		for (int32 Pass = 0; Pass < 16; ++Pass)
		{
			for (const FVector4& Face : Faces)
			{
				const FVector Normal(Face);
				Offset += Normal * FMath::Max(0.0, Face.W - FVector::DotProduct(Offset, Normal));
			}
		}
	}
private:
	bool bHeld = false;
	TArray<FVector4, TInlineAllocator<4>> Faces;
};

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class UXRHandTarget : public UInterface
{
	GENERATED_BODY()
};

class XRHANDS_API IXRHandTarget
{
	GENERATED_BODY()
public:
	// Called once per frame, before the hand meshes are placed
	virtual void UpdateHands(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]) = 0;
	// Called for every target before any UpdateHands: take or let go of hands here, so a hand that just grabbed pushes nothing
	virtual void UpdateGrab(FXRHandFrame& Frame, float DeltaSeconds) {}
	// Distance (cm) from the hand to the grab zone, 0 inside. MAX_dbl = cannot be grabbed this way now
	virtual double GetGrabDistance(const FXRHandSample& Hand, EXRGrab Kind) const { return MAX_dbl; }
};

UCLASS()
class XRHANDS_API UXRHandTargetSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	void Register(UObject* Target);
	void Unregister(UObject* Target);
	void Update(FXRHandFrame& Frame, float DeltaSeconds, FXRHandStop (&Stops)[2]);
private:
	TArray<TWeakObjectPtr<UObject>> Targets;
};
