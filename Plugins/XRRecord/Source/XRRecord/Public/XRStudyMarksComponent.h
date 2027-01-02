// Copyright GMTCK CX.
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "XRStudyMarksComponent.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** 위치 파일의 한 줄. 표적 1~5 또는 숫자 카드 1~8. */
struct FXRStudyMark
{
	FName Name;
	/** T_StudyMarks에서 몇 번째 그림인지. 표적이 먼저. */
	int32 Picture = 0;
	/** 가운데 위치(cm), 앞면이 보는 방향, 크기(cm). 차량 CAD 원점 기준. */
	FVector Location = FVector::ZeroVector;
	FRotator Facing = FRotator::ZeroRotator;
	FVector2D Size = FVector2D::ZeroVector;
};

/**
 * 평가용 표적 스티커와 숫자 카드. 차량 Blueprint의 CAD 원점에 붙임.
 * 실물에 붙일 것을 인쇄하는 Scripts/StudyMarks.py와 같은 파일을 읽어 위치와 크기가 어긋나지 않게 함.
 */
UCLASS(ClassGroup=(XR), meta=(BlueprintSpawnableComponent, DisplayName="XR Study Marks"))
class XRRECORD_API UXRStudyMarksComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	UXRStudyMarksComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Study", meta=(ToolTip="CSV file with the places of the marks, from the project folder. Use the same file in VR and mixed reality. With an error in it, no mark is shown"))
	FString File = TEXT("Saved/StudyMarks.csv");

	/** 한 줄이라도 잘못되면 false. 일부만 보이면 빠진 것을 모르고 평가할 수 있음. */
	static bool Read(const TArray<FString>& Lines, TArray<FXRStudyMark>& Out, FString& Problem);

protected:
	virtual void BeginPlay() override;

private:
	// 쿠킹에 들어가게 직접 참조함.
	UPROPERTY() TObjectPtr<UStaticMesh> Plane;
	UPROPERTY() TObjectPtr<UMaterialInterface> Material;
};
