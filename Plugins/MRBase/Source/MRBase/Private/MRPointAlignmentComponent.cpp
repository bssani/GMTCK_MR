// Copyright GMTCK CX.
#include "MRPointAlignmentComponent.h"
#include "MRAlignPointComponent.h"
#include "MRLevelFit.h"
#include "MRMarkerProfile.h"
#include "MRPlacementComponent.h"
#include "MRSubsystem.h"
#include "MRTuningSubsystem.h"
#include "MRVehicleLoaderComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CoreDelegates.h"
#include "TimerManager.h"
#include "XRTrackingSystemBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRPoints, Log, All);

namespace
{
	/** 표본이 평균에서 이만큼 벗어나면 마커를 옮기는 중으로 봄(cm). */
	constexpr double MRPointRestartDistance = 1.0;
	/** 점이 이보다 모여 있으면 방향을 믿을 수 없음. 점들 중심에서 수평 거리(cm). */
	constexpr double MRPointMinSpread = 15.0;

	FVector MRPointMean(const TArray<FVector>& First, const TArray<FVector>& Second)
	{
		FVector Sum = FVector::ZeroVector;
		for (const FVector& P : First) { Sum += P; }
		for (const FVector& P : Second) { Sum += P; }
		return Sum / FMath::Max(1, First.Num() + Second.Num());
	}
}

UMRPointAlignmentComponent::UMRPointAlignmentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UMRPointAlignmentComponent::BeginPlay()
{
	Super::BeginPlay();
	RecenterHandle = FCoreDelegates::VRHeadsetRecenter.AddUObject(this, &UMRPointAlignmentComponent::HandleRecenter);
	// 앱에서 ResetOrientationAndPosition을 부르면 위 알림 없이 이것만 옴.
	OriginHandle = FXRTrackingSystemDelegates::OnXRTrackingOriginChanged.AddUObject(this, &UMRPointAlignmentComponent::HandleTrackingOriginChanged);
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (!GI) { return; }
	Subsystem = GI->GetSubsystem<UMRSubsystem>();
	if (Subsystem)
	{
		Subsystem->OnMarkerDetected.AddDynamic(this, &UMRPointAlignmentComponent::HandleMarkerPose);
		Subsystem->OnMarkerMoved.AddDynamic(this, &UMRPointAlignmentComponent::HandleMarkerPose);
	}
	if (UMRTuningSubsystem* Tuning = GI->GetSubsystem<UMRTuningSubsystem>())
	{
		FMRTunable T;
		T.Id = "Points.MarkerId";
		T.Kind = EMRTunableKind::Float;
		T.Owner = this;
		T.Min = 0.f; T.Max = 9999.f; T.Delta = 1.f; T.bPersist = true;
		T.Default = static_cast<float>(MeasuringMarkerId);
		T.Get = [this] { return static_cast<float>(MeasuringMarkerId); };
		T.Set = [this](float V)
		{
			const int32 Id = FMath::RoundToInt(V);
			if (Id != MeasuringMarkerId) { CancelMeasure(); }
			MeasuringMarkerId = Id;
		};
		Tuning->Register(MoveTemp(T));
	}
}

void UMRPointAlignmentComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopMeasure();
	FCoreDelegates::VRHeadsetRecenter.Remove(RecenterHandle);
	FXRTrackingSystemDelegates::OnXRTrackingOriginChanged.Remove(OriginHandle);
	if (Subsystem)
	{
		Subsystem->OnMarkerDetected.RemoveDynamic(this, &UMRPointAlignmentComponent::HandleMarkerPose);
		Subsystem->OnMarkerMoved.RemoveDynamic(this, &UMRPointAlignmentComponent::HandleMarkerPose);
	}
	const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (UMRTuningSubsystem* Tuning = GI ? GI->GetSubsystem<UMRTuningSubsystem>() : nullptr) { Tuning->UnregisterOwner(this); }
	Super::EndPlay(Reason);
}

UMRPlacementComponent* UMRPointAlignmentComponent::FindPlacement() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UMRPlacementComponent>() : nullptr;
}

TArray<UMRAlignPointComponent*> UMRPointAlignmentComponent::GetPoints() const
{
	TArray<UMRAlignPointComponent*> Points;
	const UMRVehicleLoaderComponent* Loader = GetOwner() ? GetOwner()->FindComponentByClass<UMRVehicleLoaderComponent>() : nullptr;
	const AActor* Vehicle = Loader ? Loader->GetSpawnedVehicle() : nullptr;
	if (IsValid(Vehicle)) { Vehicle->GetComponents(Points, /*bIncludeFromChildActors*/ true); }
	Points.StableSort([](const UMRAlignPointComponent& A, const UMRAlignPointComponent& B) { return A.Order < B.Order; });
	return Points;
}

void UMRPointAlignmentComponent::Report(const FString& Text)
{
	Message = FText::FromString(Text);
	UE_LOG(LogMRPoints, Log, TEXT("%s"), *Text);
}

bool UMRPointAlignmentComponent::StartMeasure(UMRAlignPointComponent* Point)
{
	StopMeasure();
	if (!IsValid(Point) || !GetPoints().Contains(Point)) { Report(TEXT("Not measured. Load a vehicle with reference points.")); return false; }
	if (MeasuringMarkerId <= 0) { Report(TEXT("Not measured. Set the measuring marker number in Advanced settings, Calibration.")); return false; }
	const UMRPlacementComponent* Placement = FindPlacement();
	FMRMarkerEntry Entry;
	// 고정 마커를 들고 다니면 저장·복원 기준이 깨짐.
	if (Placement && ((Placement->MarkerProfile && Placement->MarkerProfile->FindEntry(MeasuringMarkerId, Entry)) || Placement->IsFollowerMarker(MeasuringMarkerId)))
	{
		Report(FString::Printf(TEXT("Not measured. Marker %d already has another use. Pick a number no other marker uses."), MeasuringMarkerId));
		return false;
	}
	if (Subsystem && !Subsystem->IsMarkerTrackingOn()) { Report(TEXT("Not measured. Marker tracking is off.")); return false; }
	const bool bDropped = DropReadingsIfOriginMoved();
	if (Readings.IsEmpty()) { ReadingOrigin = CurrentOrigin(); }
	ActivePoint = Point;
	bMeasuring = true;
	Report(FString::Printf(TEXT("%sHold the centre of marker %d on %s."), bDropped ? TEXT("The tracking origin changed, so earlier measurements were cleared. ") : TEXT(""), MeasuringMarkerId, *Point->GetDisplayLabel()));
	if (GetWorld()) { GetWorld()->GetTimerManager().SetTimer(TimeoutTimer, this, &UMRPointAlignmentComponent::TimeoutMeasure, FMath::Max(1.f, MeasureTimeout), false); }
	return true;
}

void UMRPointAlignmentComponent::StopMeasure()
{
	bMeasuring = false;
	ActivePoint.Reset();
	FirstSamples.Reset();
	SecondSamples.Reset();
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(TimeoutTimer); }
}

void UMRPointAlignmentComponent::CancelMeasure()
{
	if (!bMeasuring) { return; }
	StopMeasure();
	Report(TEXT("Measurement cancelled."));
}

void UMRPointAlignmentComponent::TimeoutMeasure()
{
	if (!bMeasuring) { return; }
	const bool bSeen = !FirstSamples.IsEmpty();
	const bool bNeedsSecond = FirstSamples.Num() >= FMath::Max(1, SamplesPerView);
	StopMeasure();
	Report(!bSeen ? FString::Printf(TEXT("Not measured. Marker %d was not seen."), MeasuringMarkerId)
		: bNeedsSecond ? FString(TEXT("Not measured. Move your head sideways until the marker is seen from a second direction."))
		: FString(TEXT("Not measured. Hold the marker still, or look at it from closer.")));
}

void UMRPointAlignmentComponent::HandleMarkerPose(int32 MarkerId, FVector Position, FRotator Rotation, FVector2D Size)
{
	if (!bMeasuring || MarkerId != MeasuringMarkerId) { return; }
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0)) { AddSample(Position, Camera->GetCameraLocation()); }
}

void UMRPointAlignmentComponent::AddSample(const FVector& MarkerWorld, const FVector& ViewerWorld)
{
	if (!bMeasuring) { return; }
	if (!ActivePoint.IsValid()) { StopMeasure(); Report(TEXT("Not measured. The vehicle changed.")); return; }
	const FVector View = (ViewerWorld - MarkerWorld).GetSafeNormal();
	if (MarkerWorld.ContainsNaN() || View.ContainsNaN() || View.IsNearlyZero()) { return; }
	// 원점이 바뀌기 전후의 표본을 섞지 않음.
	DropReadingsIfOriginMoved();
	// 옮기는 중의 표본과 추적 필터가 따라오는 동안의 표본을 버림.
	if (!FirstSamples.IsEmpty() && FVector::Distance(MarkerWorld, MRPointMean(FirstSamples, SecondSamples)) > MRPointRestartDistance)
	{
		FirstSamples.Reset();
		SecondSamples.Reset();
	}
	if (FirstSamples.IsEmpty()) { FirstView = View; }
	const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(View, FirstView), -1.0, 1.0)));
	const int32 Needed = FMath::Max(1, SamplesPerView);
	const bool bTwoViews = MinViewAngle > 0.f;
	// 한 방향의 표본이 평균을 차지하지 않게 방향마다 같은 수만 받음.
	TArray<FVector>& Samples = bTwoViews && Angle >= MinViewAngle ? SecondSamples : FirstSamples;
	if (Samples.Num() < Needed) { Samples.Add(MarkerWorld); }
	if (FirstSamples.Num() >= Needed && (!bTwoViews || SecondSamples.Num() >= Needed)) { FinishMeasure(); }
}

void UMRPointAlignmentComponent::FinishMeasure()
{
	const FVector Mean = MRPointMean(FirstSamples, SecondSamples);
	double Squared = 0.0;
	for (const FVector& P : FirstSamples) { Squared += FVector::DistSquared(P, Mean); }
	for (const FVector& P : SecondSamples) { Squared += FVector::DistSquared(P, Mean); }
	const double Spread = FMath::Sqrt(Squared / (FirstSamples.Num() + SecondSamples.Num()));
	const TWeakObjectPtr<const UMRAlignPointComponent> Point = ActivePoint;
	StopMeasure();
	if (Spread > MaxSpread)
	{
		// 이전 측정은 남겨서 실패한 재측정이 결과를 지우지 않게 함.
		Report(FString::Printf(TEXT("Not measured. Readings of %s varied by %.1f cm. Hold the marker still and try again."), *Point->GetDisplayLabel(), Spread));
		return;
	}
	Readings.Add(Point, { Mean, static_cast<float>(Spread) });
	FVector Error;
	GetPointError(Point.Get(), Error);
	Report(FString::Printf(TEXT("Measured %s. Readings varied by %.2f cm."), *Point->GetDisplayLabel(), Spread));
	UE_LOG(LogMRPoints, Log, TEXT("%s world=(%.2f,%.2f,%.2f) cm error forward=%.2f right=%.2f up=%.2f cm"),
		*Point->GetDisplayLabel(), Mean.X, Mean.Y, Mean.Z, Error.X, Error.Y, Error.Z);
	OnPointMeasured.Broadcast(*Point);
}

float UMRPointAlignmentComponent::GetPointSpread(const UMRAlignPointComponent* Point) const
{
	const FReading* Reading = IsValid(Point) ? Readings.Find(Point) : nullptr;
	return Reading ? Reading->Spread : -1.f;
}

bool UMRPointAlignmentComponent::GetPointError(const UMRAlignPointComponent* Point, FVector& Error) const
{
	Error = FVector::ZeroVector;
	const FReading* Measured = IsValid(Point) ? Readings.Find(Point) : nullptr;
	if (!Measured) { return false; }
	const AActor* Vehicle = Point->GetOwner();
	// 자식 액터에 붙은 점도 차량 앞 방향으로 표시함.
	if (const UMRVehicleLoaderComponent* Loader = GetOwner() ? GetOwner()->FindComponentByClass<UMRVehicleLoaderComponent>() : nullptr)
	{
		if (IsValid(Loader->GetSpawnedVehicle())) { Vehicle = Loader->GetSpawnedVehicle(); }
	}
	Error = Vehicle->GetActorQuat().UnrotateVector(Measured->Position - Point->GetComponentLocation());
	return true;
}

bool UMRPointAlignmentComponent::CanAlign() const
{
	int32 Count = 0;
	for (const UMRAlignPointComponent* Point : GetPoints())
	{
		if (Point->bCheckOnly) { continue; }
		if (!Readings.Contains(Point)) { return false; }
		++Count;
	}
	return Count >= 2 && !bMeasuring;
}

bool UMRPointAlignmentComponent::AlignVehicle()
{
	UMRPlacementComponent* Placement = FindPlacement();
	const AActor* Root = Placement ? (Placement->VehicleRoot ? Placement->VehicleRoot.Get() : Placement->GetOwner()) : nullptr;
	if (!IsValid(Root)) { return false; }
	if (Subsystem && !Subsystem->HasRunningSession()) { Report(TEXT("Not aligned. The headset session is not running.")); return false; }
	if (DropReadingsIfOriginMoved()) { Report(TEXT("Not aligned. The tracking origin changed after measuring. Measure the points again.")); return false; }
	if (!CanAlign()) { Report(TEXT("Not aligned. Measure every alignment point first; at least two are needed.")); return false; }

	TArray<const UMRAlignPointComponent*> Points;
	TArray<FVector> Local, Measured;
	for (const UMRAlignPointComponent* Point : GetPoints())
	{
		if (Point->bCheckOnly) { continue; }
		Points.Add(Point);
		Local.Add(Root->GetActorTransform().InverseTransformPosition(Point->GetComponentLocation()));
		Measured.Add(Readings.FindChecked(Point).Position);
	}
	FTransform Fit;
	float Rms = 0.f;
	if (!MRLevelFit::Solve(Local, Measured, Fit, Rms, MRPointMinSpread))
	{
		Report(TEXT("Not aligned. The points are too close together, or stacked vertically, to give a heading."));
		return false;
	}
	int32 Worst = 0;
	double WorstError = -1.0;
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		const double Distance = FVector::Distance(Fit.TransformPosition(Local[I]), Measured[I]);
		if (Distance > WorstError) { WorstError = Distance; Worst = I; }
	}
	const FString Largest = FString::Printf(TEXT("Average error %.1f cm, largest %.1f cm at %s."), Rms, WorstError, *Points[Worst]->GetDisplayLabel());
	if (Rms > FMath::Max(0.f, Placement->MaxCalibrationFitError))
	{
		Report(TEXT("Not aligned. The measured points do not match the car's dimensions. ") + Largest + TEXT(" Measure that point again first."));
		return false;
	}
	Placement->MoveVehicleTo(Fit);
	Report(TEXT("Car aligned. ") + Largest + TEXT(" Save alignment to keep it."));
	OnVehicleAligned.Broadcast();
	return true;
}

void UMRPointAlignmentComponent::ClearReadings()
{
	StopMeasure();
	Readings.Reset();
	Report(TEXT("Measurements cleared."));
}

UMRPointAlignmentComponent::FTrackingOrigin UMRPointAlignmentComponent::CurrentOrigin() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	return { Pawn ? Pawn->GetActorTransform() : FTransform::Identity, Subsystem ? Subsystem->GetSessionCount() : 0, RecenterCount };
}

bool UMRPointAlignmentComponent::AreReadingsCurrent() const
{
	const FTrackingOrigin Now = CurrentOrigin();
	// 1도만 돌아도 2m 앞에서 3.5cm 어긋남. FTransform::Equals는 위치와 회전에 같은 값을 써서 따로 비교함.
	return Now.Session == ReadingOrigin.Session && Now.Recenter == ReadingOrigin.Recenter
		&& FVector::Distance(Now.Pawn.GetLocation(), ReadingOrigin.Pawn.GetLocation()) < 0.01
		&& Now.Pawn.Rotator().Equals(ReadingOrigin.Pawn.Rotator(), 0.01);
}

bool UMRPointAlignmentComponent::DropReadingsIfOriginMoved()
{
	if (AreReadingsCurrent()) { return false; }
	const bool bHadData = !Readings.IsEmpty() || !FirstSamples.IsEmpty();
	Readings.Reset();
	FirstSamples.Reset();
	SecondSamples.Reset();
	ReadingOrigin = CurrentOrigin();
	return bHadData;
}

FText UMRPointAlignmentComponent::GetPointStatus(const UMRAlignPointComponent* Point) const
{
	if (bMeasuring && ActivePoint.Get() == Point)
	{
		const int32 Needed = FMath::Max(1, SamplesPerView);
		if (FirstSamples.IsEmpty()) { return FText::FromString(FString::Printf(TEXT("Looking for marker %d"), MeasuringMarkerId)); }
		return FText::FromString(FirstSamples.Num() < Needed
			? FString::Printf(TEXT("Hold still, %d of %d"), FirstSamples.Num(), Needed)
			: FString::Printf(TEXT("Now move your head sideways, %d of %d"), SecondSamples.Num(), Needed));
	}
	FVector E;
	if (!GetPointError(Point, E)) { return FText::FromString(TEXT("Not measured")); }
	return FText::FromString(FString::Printf(TEXT("%.1f cm off. Real point is %.1f %s · %.1f %s · %.1f %s"), E.Size(),
		FMath::Abs(E.X), E.X >= 0 ? TEXT("forward") : TEXT("back"), FMath::Abs(E.Y), E.Y >= 0 ? TEXT("right") : TEXT("left"), FMath::Abs(E.Z), E.Z >= 0 ? TEXT("up") : TEXT("down")));
}
