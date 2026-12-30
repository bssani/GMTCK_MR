#include "XRMirrorPart.h"

#include "Components/BoxComponent.h"
#include "XRNetEase.h"
#include "XRPartGuide.h"

void FXRTiltMotion::SetReference(const FVector& Point)
{
	// Held as if by a bar in front of the joint: no grab point is too close to the axis
	Lever = GetRotation().UnrotateVector(Point) + FVector(ArmCm, 0, 0);
	Lever.X = FMath::Max(Lever.X, ArmCm);
	Bias = GetRotation().RotateVector(Lever) - Point;
}

void FXRTiltMotion::Move(const FVector& Point)
{
	const FVector Target = Point + Bias;
	bool bAtLimit = false;
	for (int32 Pass = 0; Pass < 24; ++Pass)
	{
		const bool bYaw = Pass % 2 == 0;
		const FQuat Rotation = GetRotation();
		const FVector Now = Rotation.RotateVector(Lever);
		const FVector Direction = FVector::CrossProduct(bYaw ? FVector::UpVector : -Rotation.GetAxisY(), Now); // cm/rad
		double& Angle = bYaw ? Yaw : Pitch;
		const double Limit = bYaw ? MaxYaw : MaxPitch;
		Angle += FMath::RadiansToDegrees(FVector::DotProduct(Direction, Target - Now) / (Direction.SizeSquared() + 1));
		if (FMath::Abs(Angle) > Limit) { Angle = FMath::Clamp(Angle, -Limit, Limit); bAtLimit = true; }
	}
	// Travel past a limit is dropped: turning back answers at once, and the other angle stays easy to turn
	if (bAtLimit) { Bias = GetRotation().RotateVector(Lever) - Point; }
}

AXRMirrorPart::AXRMirrorPart()
{
	GrabBox->SetBoxExtent(FVector(12, 1, 3.5));
	// Front face (+Y) looks along the axis front (+X)
	GrabBox->SetRelativeLocationAndRotation(FVector(3, 0, 0), FRotationMatrix::MakeFromYZ(FVector::XAxisVector, FVector::ZAxisVector).ToQuat());
}

void AXRMirrorPart::Configure()
{
	Motion = FXRTiltMotion();
	Motion.MaxYaw = MaxYaw;
	Motion.MaxPitch = MaxPitch;
	Motion.ArmCm = ArmCm;
}

void AXRMirrorPart::HoldMoved(int32 Grip, const FVector& Point, const FQuat& Palm, bool bNewReference)
{
	if (bNewReference) { Motion.SetReference(Point); return; }
	const double Yaw = Motion.Yaw, Pitch = Motion.Pitch;
	Motion.Move(Point);
	if (Yaw != Motion.Yaw || Pitch != Motion.Pitch) { OnTurned.Broadcast(GetYaw(), GetPitch()); }
}

void AXRMirrorPart::WriteState(FXRPartState& Out) const
{
	Super::WriteState(Out);
	Out.Value = GetYaw();
	Out.Value2 = GetPitch();
}

void AXRMirrorPart::ShowState(const FXRPartState& In, float DeltaSeconds, bool bFirst)
{
	const double Yaw = Motion.Yaw, Pitch = Motion.Pitch;
	Motion.Yaw = bFirst ? In.Value : FXRNetEase::Step(Yaw, In.Value, DeltaSeconds);
	Motion.Pitch = bFirst ? In.Value2 : FXRNetEase::Step(Pitch, In.Value2, DeltaSeconds);
	if (Yaw != Motion.Yaw || Pitch != Motion.Pitch) { OnTurned.Broadcast(GetYaw(), GetPitch()); }
	Super::ShowState(In, DeltaSeconds, bFirst);
}

#if WITH_EDITOR
void AXRMirrorPart::GetGhostPoses(TArray<FTransform>& Out) const { Out = {FTransform(FRotator(0, -MaxYaw, 0)), FTransform(FRotator(0, MaxYaw, 0))}; }

void AXRMirrorPart::FindProblems(TArray<FString>& Out) const
{
	Super::FindProblems(Out);
	if (MaxYaw <= 0 && MaxPitch <= 0) { Out.Add(TEXT("Max Yaw and Max Pitch are both 0, it cannot turn")); }
	if (BoxInAxisSpace(*GrabBox).GetRotation().GetAxisY().X < 0.5 && !bPreview) { Out.Add(TEXT("GrabBox front (+Y, green) must look along the cyan arrow")); }
}

void AXRMirrorPart::DescribeGuide(FXRGuideLines& Out) const
{
	Super::DescribeGuide(Out);
	// Where the front may look: yellow sideways, magenta up and down
	const FVector Front(FMath::Max(ArmCm, 4.f) + 4, 0, 0);
	for (const double Sign : {-1.0, 1.0})
	{
		Out.Arc(Front, FVector::UpVector, 0, Sign * MaxYaw, FColor::Yellow);
		Out.Arc(Front, -FVector::RightVector, 0, Sign * MaxPitch, FColor::Magenta);
	}
	Out.Line(FVector::ZeroVector, Front, FColor::White, 0.05f);
}
#endif
