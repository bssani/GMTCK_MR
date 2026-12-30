#include "XRPushButton.h"

#include "Components/BoxComponent.h"

AXRPushButton::AXRPushButton()
{
	Movement = EXRPushMovement::Slide;
	MinValue = StartValue = 0;
	MaxValue = 0.8f;
	bPushBack = false;
	bIndexTipOnly = true;
	bReturnToStart = true;
	ReturnSpeed = 8;
	ContactBox->SetBoxExtent(FVector(1.5, 0.5, 1.5));
	// Front face (+Y) looks against the press direction, toward the finger
	ContactBox->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::FindBetweenNormals(FVector::YAxisVector, -FVector::ZAxisVector));
}

void AXRPushButton::ValueChanged()
{
	const double Travel = Motion.Max - Motion.Min;
	if (Travel <= 0 || IsViewer()) { return; }
	const double Ratio = (Motion.Value - Motion.Min) / Travel;
	if (!bPressed && Ratio >= PressAt - UE_KINDA_SMALL_NUMBER) { ++PressCount; ShowPressed(true, true); }
	else if (bPressed && Ratio <= FMath::Min(ReleaseAt, PressAt - 0.05f)) { ShowPressed(false, true); }
}

void AXRPushButton::WriteState(FXRPartState& Out) const
{
	Super::WriteState(Out);
	Out.Mode = bPressed;
	Out.Count = PressCount;
}

void AXRPushButton::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	Super::ShowState(In, DeltaSeconds, bFirst);
	// Joined: presses from before are over, one that is still held is not. Later: every press counts, a light may toggle with it
	const int32 Before = bFirst ? In.Count - (In.Mode ? 1 : 0) : PressCount;
	PressCount = In.Count;
	for (int32 I = 0; I < FMath::Clamp(In.Count - Before, 0, 100); ++I)
	{
		ShowPressed(false, !bFirst);
		ShowPressed(true, !bFirst);
	}
	if (!In.Mode) { ShowPressed(false, !bFirst); }
}

void AXRPushButton::ShowPressed(bool bNow, bool bSound)
{
	if (bPressed == bNow) { return; }
	bPressed = bNow;
	if (bSound) { PlaySound(bPressed ? PressSound : ReleaseSound, *ContactBox); }
	if (bPressed) { OnButtonPressed.Broadcast(); } else { OnButtonReleased.Broadcast(); }
}
