// Copyright GMTCK CX.
#include "XRStudyMarksComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogXRStudyMarks, Log, All);

namespace
{
	// Scripts/StudyMarks.py와 같은 값. 한쪽만 바꾸면 실물과 가상의 크기가 달라짐.
	constexpr int32 XRStudyTargets = 5, XRStudyCards = 8;
	constexpr double XRStudyTargetCm = 9, XRStudyCardWidth = 2.1, XRStudyCardHeight = 1.5, XRStudyMinDigitCm = 1, XRStudyMaxDigitCm = 54, XRStudyMaxNumber = 10000;
	/** 붙은 면과 겹쳐 깜빡이지 않을 만큼만 띄움. */
	constexpr double XRStudyLiftCm = 0.2;

	bool XRStudyNumber(const TArray<FString>& Cells, int32 Index, double& Out)
	{
		// IsNumeric은 빈칸과 부호만 있는 것도 숫자로 봄.
		if (!Cells.IsValidIndex(Index) || !Cells[Index].IsNumeric() || Cells[Index].FindLastCharByPredicate([](TCHAR C) { return FChar::IsDigit(C); }) == INDEX_NONE) { return false; }
		Out = FCString::Atod(*Cells[Index]);
		return FMath::Abs(Out) <= XRStudyMaxNumber;
	}
}

UXRStudyMarksComponent::UXRStudyMarksComponent()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/XRRecord/M_StudyMark"));
	Plane = PlaneFinder.Object;
	Material = MaterialFinder.Object;
}

bool UXRStudyMarksComponent::Read(const TArray<FString>& Lines, TArray<FXRStudyMark>& Out, FString& Problem)
{
	Out.Reset();
	for (int32 Line = 0; Line < Lines.Num(); ++Line)
	{
		TArray<FString> Cells;
		Lines[Line].ParseIntoArray(Cells, TEXT(","), false);
		for (FString& Cell : Cells) { Cell = Cell.TrimStartAndEnd().TrimQuotes().TrimStartAndEnd(); }
		// 값이 든 mark 줄은 제목이 아니라 이름을 잘못 쓴 것임.
		if (!Cells.ContainsByPredicate([](const FString& Cell) { return !Cell.IsEmpty(); }) || (Cells.Num() > 1 && Cells[0].Equals(TEXT("mark"), ESearchCase::IgnoreCase) && Cells[1].Equals(TEXT("x"), ESearchCase::IgnoreCase))) { continue; }

		const auto Fail = [&](const TCHAR* Why) { Problem = FString::Printf(TEXT("line %d, '%s': %s"), Line + 1, *Cells[0], Why); Out.Reset(); return false; };
		const FString Name = Cells[0].ToLower();
		const bool bCard = Name.StartsWith(TEXT("card"));
		const int32 Number = Name.Len() > 0 ? Name[Name.Len() - 1] - TEXT('0') : 0;
		if (Name != FString::Printf(TEXT("%s%d"), bCard ? TEXT("card") : TEXT("target"), Number) || Number < 1 || Number > (bCard ? XRStudyCards : XRStudyTargets))
		{
			return Fail(TEXT("unknown mark. Use target1 to target5 and card1 to card8"));
		}
		FXRStudyMark Mark;
		Mark.Name = *Name;
		if (Out.ContainsByPredicate([&](const FXRStudyMark& Other) { return Other.Name == Mark.Name; })) { return Fail(TEXT("is there twice")); }
		if (!XRStudyNumber(Cells, 1, Mark.Location.X) || !XRStudyNumber(Cells, 2, Mark.Location.Y) || !XRStudyNumber(Cells, 3, Mark.Location.Z)
			|| !XRStudyNumber(Cells, 4, Mark.Facing.Yaw) || !XRStudyNumber(Cells, 5, Mark.Facing.Pitch))
		{
			return Fail(TEXT("needs numbers for x, y, z, yaw and pitch"));
		}
		// 소수점을 쉼표로 쓰면 칸이 밀려 다른 값으로 읽힘.
		for (int32 Index = bCard ? 7 : 6; Index < Cells.Num(); ++Index)
		{
			if (!Cells[Index].IsEmpty()) { return Fail(TEXT("has too many values. Only cards have digit_cm. Write decimals with a point")); }
		}
		Mark.Picture = (bCard ? XRStudyTargets : 0) + Number - 1;
		Mark.Size = FVector2D(XRStudyTargetCm);
		if (bCard)
		{
			double Digit = 0;
			if (!XRStudyNumber(Cells, 6, Digit) || Digit < XRStudyMinDigitCm || Digit > XRStudyMaxDigitCm) { return Fail(TEXT("needs digit_cm, the height of its digits, from 1 to 54")); }
			Mark.Size = FVector2D(XRStudyCardWidth, XRStudyCardHeight) * Digit;
		}
		Out.Add(Mark);
	}
	if (Out.IsEmpty()) { Problem = TEXT("no marks in the file"); }
	return !Out.IsEmpty();
}

void UXRStudyMarksComponent::BeginPlay()
{
	Super::BeginPlay();

	const FString Path = FPaths::Combine(FPaths::ProjectDir(), File);
	TArray<FString> Lines;
	TArray<FXRStudyMark> Marks;
	FString Problem = TEXT("cannot read the file");
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path) || !Read(Lines, Marks, Problem))
	{
		// 진행자가 로그를 보지 않아도 알게 화면에도 냄.
		const FString Text = FString::Printf(TEXT("No study marks. %s: %s"), *File, *Problem);
		UE_LOG(LogXRStudyMarks, Error, TEXT("%s"), *Text);
		if (GEngine) { GEngine->AddOnScreenDebugMessage(INDEX_NONE, 30.f, FColor::Red, Text); }
		return;
	}
	for (const FXRStudyMark& Mark : Marks)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(GetOwner(), MakeUniqueObjectName(GetOwner(), UStaticMeshComponent::StaticClass(), Mark.Name));
		Mesh->SetStaticMesh(Plane);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetReceivesDecals(false);
		Mesh->ComponentTags.Add(Mark.Name);
		// 판의 윗면(+Z)이 앞, +X가 그림의 오른쪽, +Y가 아래쪽임.
		const FRotationMatrix Facing(Mark.Facing);
		const FVector Front = Facing.GetUnitAxis(EAxis::X);
		Mesh->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZY(Front, -Facing.GetUnitAxis(EAxis::Z)).ToQuat(),
			Mark.Location + Front * XRStudyLiftCm, FVector(Mark.Size.X / 100, Mark.Size.Y / 100, 1)));
		Mesh->SetupAttachment(this);
		Mesh->RegisterComponent();
		if (UMaterialInstanceDynamic* Look = Mesh->CreateDynamicMaterialInstance(0, Material))
		{
			Look->SetScalarParameterValue(TEXT("Column"), Mark.Picture % 4);
			Look->SetScalarParameterValue(TEXT("Row"), Mark.Picture / 4);
		}
	}
	UE_LOG(LogXRStudyMarks, Log, TEXT("%d study marks from %s"), Marks.Num(), *Path);
}
