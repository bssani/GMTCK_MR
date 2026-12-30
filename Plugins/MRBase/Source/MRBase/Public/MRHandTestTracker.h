// Copyright GMTCK CX.
// 시험 전용. 헤드셋 대신 손 관절을 넣음. 프로젝트 모듈 시험에서도 써서 Public에 둠.
#pragma once
#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Features/IModularFeatures.h"
#include "HeadMountedDisplayTypes.h"
#include "IHandTracker.h"
#include "InputCoreTypes.h"

class FMRHandTestTracker : public IHandTracker
{
public:
	struct FHand { bool bTracked = false; TArray<FVector> Points; TArray<float> Radii; };
	FHand Hands[2]; // 왼손, 오른손

	FMRHandTestTracker()
	{
		// MRHands는 첫 번째 추적기를 읽으므로 실제 추적기를 잠시 뺌.
		IModularFeatures& Features = IModularFeatures::Get();
		{
			IModularFeatures::FScopedLockModularFeatureList Lock;
			Others = Features.GetModularFeatureImplementations<IHandTracker>(GetModularFeatureName());
		}
		for (IHandTracker* Other : Others) { Features.UnregisterModularFeature(GetModularFeatureName(), Other); }
		Features.RegisterModularFeature(GetModularFeatureName(), this);
	}
	virtual ~FMRHandTestTracker()
	{
		IModularFeatures& Features = IModularFeatures::Get();
		Features.UnregisterModularFeature(GetModularFeatureName(), this);
		for (IHandTracker* Other : Others) { Features.RegisterModularFeature(GetModularFeatureName(), Other); }
	}
	UE_NONCOPYABLE(FMRHandTestTracker);

	/** 편 손. 손목이 원점, 손가락은 +X, 손바닥 면은 XY. */
	void Show(int32 Hand, const FTransform& Place)
	{
		FHand& Out = Hands[Hand];
		Out.bTracked = true;
		Out.Radii.Init(0.7f, EHandKeypointCount);
		Out.Points.Init(FVector::ZeroVector, EHandKeypointCount);
		Out.Points[0] = FVector(6, 0, 0);
		for (int32 Index = 0; Index < 4; ++Index) { Out.Points[2 + Index] = FVector(2 + 2 * Index, -4 - Index, 0); }
		for (int32 Finger = 0; Finger < 4; ++Finger)
		{
			const double Along[] = {3, 9, 13, 15.5, 17.5};
			for (int32 Joint = 0; Joint < 5; ++Joint) { Out.Points[6 + Finger * 5 + Joint] = FVector(Along[Joint], -3 + 2 * Finger, 0); }
		}
		for (FVector& Point : Out.Points) { Point = Place.TransformPosition(Point); }
	}

	virtual FName GetHandTrackerDeviceTypeName() const override { return "MRHandTest"; }
	virtual bool IsHandTrackingStateValid() const override { return true; }
	virtual bool GetKeypointState(EControllerHand, EHandKeypoint, FTransform&, float&) const override { return false; }
	virtual bool GetAllKeypointStates(EControllerHand Hand, TArray<FVector>& OutPositions, TArray<FQuat>& OutRotations, TArray<float>& OutRadii, bool& OutIsTracked) const override
	{
		// 실제 추적기처럼 놓친 뒤에도 마지막 자세를 그대로 줌.
		const FHand& In = Hands[Hand == EControllerHand::Left ? 0 : 1];
		OutPositions = In.Points;
		OutRotations.Init(FQuat::Identity, In.Points.Num());
		OutRadii = In.Radii;
		OutIsTracked = In.bTracked;
		return !In.Points.IsEmpty();
	}

private:
	TArray<IHandTracker*> Others;
};
#endif
