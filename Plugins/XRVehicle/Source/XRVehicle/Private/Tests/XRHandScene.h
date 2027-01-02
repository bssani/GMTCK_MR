#pragma once

// Test helpers: a jointed hand moved through a world with parts in it
#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "XRHandTarget.h"

namespace XRHandScene
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Dt = 1.f / 72;
	constexpr double OpenGap = 6, ShutGap = 1, FistBend = 50;

	// Jointed hand, fingers along +X, index on the -Y side. Placed so that its grab point is at Place
	inline FXRHandSample MakeHand(const FTransform& Place, double Gap, double BendPerJoint = 10, EXRGrab Kind = EXRGrab::Pinch, double IndexBend = -1)
	{
		FXRHandSample Hand;
		Hand.bTracked = true;
		for (float& Radius : Hand.Radii) { Radius = 0.7f; }
		Hand.Points[XRHandPalm] = FVector(5, 0, 0);
		const double Side[] = {-2.5, -0.5, 1.5, 3.5}, Length[] = {4, 2.5, 2};
		for (int32 F = 0; F < 4; ++F)
		{
			const int32 First = 6 + F * 5;
			Hand.Points[First] = FVector(3, Side[F], 0);
			Hand.Points[First + 1] = FVector(9, Side[F], 0);
			double Bend = 0;
			for (int32 J = 0; J < 3; ++J)
			{
				Bend += FMath::DegreesToRadians(F == 0 && IndexBend >= 0 ? IndexBend : BendPerJoint);
				Hand.Points[First + 2 + J] = Hand.Points[First + 1 + J] + FVector(FMath::Cos(Bend), 0, -FMath::Sin(Bend)) * Length[J];
			}
		}
		for (int32 I = 2; I < 5; ++I) { Hand.Points[I] = FVector(I * 2, -4, -2); }
		Hand.Points[XRHandThumbTip] = Hand.Points[XRHandIndexTip] - FVector(0, 0, Gap);
		// Grab point as when shut, so opening moves the fingers and not the palm
		FXRHandSample Shut = Hand;
		Shut.Points[XRHandThumbTip] = Hand.Points[XRHandIndexTip] - FVector(0, 0, ShutGap);
		const double Fist = FMath::DegreesToRadians(FistBend);
		const FVector Pivot = Kind == EXRGrab::Pinch ? FXRHandGrab::Point(Shut, Kind)
			: (Hand.Points[XRHandPalm] + FVector(9, -0.5, 0) + FVector(FMath::Cos(Fist), 0, -FMath::Sin(Fist)) * 4) * 0.5;
		for (FVector& Point : Hand.Points) { Point = Place.TransformPosition(Point - Pivot); }
		return Hand;
	}

	struct FHandScene
	{
		UWorld* World;
		UXRHandTargetSubsystem* Targets;
		FXRHandFrame Frame;
		FXRHandStop Stops[2];
		FTransform Place = FTransform(FRotator(10, 130, 5), FVector(300, -50, 90)); // Every part is tested in a turned world
		bool bOwnsWorld = true;
		FHandScene()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay(); // No game mode in this world
			Targets = World->GetSubsystem<UXRHandTargetSubsystem>();
		}
		// In a world that already runs
		explicit FHandScene(UWorld* Existing) : World(Existing), Targets(Existing->GetSubsystem<UXRHandTargetSubsystem>()), bOwnsWorld(false) {}
		~FHandScene() { if (!bOwnsWorld) { return; } GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }

		template<class T> T* Spawn(const FTransform& Local, TFunctionRef<void(T&)> Setup)
		{
			const FTransform Pose = Local * Place;
			T* Actor = World->SpawnActorDeferred<T>(T::StaticClass(), Pose);
			Setup(*Actor);
			Actor->FinishSpawning(Pose);
			return Actor;
		}
		void Step(int32 Count = 1)
		{
			for (int32 I = 0; I < Count; ++I)
			{
				for (int32 H = 0; H < 2; ++H) { Frame.Grabs[H].Update(Frame.Hands[H], FXRHandGrabSettings(), Dt); Stops[H] = FXRHandStop(); }
				Targets->Update(Frame, Dt, Stops);
			}
		}
		void Hand(const FVector& Point, double Gap, const FRotator& Rotation = FRotator::ZeroRotator, int32 H = 0)
		{
			Frame.Hands[H] = MakeHand(FTransform(Rotation, Point) * Place, Gap);
			Step();
		}
		void Move(const FVector& From, const FVector& To, double Gap, const FRotator& Rotation = FRotator::ZeroRotator, int32 H = 0, double StepCm = 0.3)
		{
			const int32 Count = FMath::Max(1, FMath::CeilToInt32(FVector::Dist(From, To) / StepCm));
			for (int32 I = 0; I <= Count; ++I) { Hand(FMath::Lerp(From, To, double(I) / Count), Gap, Rotation, H); }
		}
		void Pinch(const FVector& Point, bool bShut, const FRotator& Rotation = FRotator::ZeroRotator, int32 H = 0)
		{
			for (int32 I = 0; I <= 10; ++I) { Hand(Point, FMath::Lerp(bShut ? OpenGap : ShutGap, bShut ? ShutGap : OpenGap, I / 10.0), Rotation, H); }
		}
		// Whole hand, thumb away. Bend: 10 open, FistBend shut
		void Fist(const FVector& Point, double Bend, const FRotator& Rotation, int32 H = 0, bool bStep = true)
		{
			Frame.Hands[H] = MakeHand(FTransform(Rotation, Point) * Place, OpenGap, Bend, EXRGrab::Palm);
			if (bStep) { Step(); }
		}
		void Close(const FVector& Point, bool bShut, const FRotator& Rotation, int32 H = 0)
		{
			for (int32 I = 0; I <= 10; ++I) { Fist(Point, FMath::Lerp(bShut ? 10 : FistBend, bShut ? FistBend : 10, I / 10.0), Rotation, H); }
		}
		FVector Offset(int32 H = 0) const { return Place.InverseTransformVectorNoScale(Stops[H].Offset); }
	};
}
