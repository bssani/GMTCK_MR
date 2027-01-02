// Copyright GMTCK CX.
#include "XRStudyMarksComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXRStudyMarksReadTest, "VRProjectKit.Record.StudyMarksFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FXRStudyMarksReadTest::RunTest(const FString& Parameters)
{
	TArray<FXRStudyMark> Marks;
	FString Problem;
	const auto Read = [&](std::initializer_list<FString> Lines) { return UXRStudyMarksComponent::Read(TArray<FString>(Lines), Marks, Problem); };

	// 엑셀은 빈 칸과 빈 줄을 붙여 저장함.
	TestTrue(TEXT("Header, blank lines, spaces and capitals"), Read({TEXT("mark,x,y,z,yaw,pitch,digit_cm"), TEXT(",,,,,,"), TEXT(""), TEXT(" Target5 , 1 ,-2.5,+3,180,0,,"), TEXT("\"card8\",0,0,0,-90,45, \"6\" ")}));
	if (TestEqual(TEXT("Two marks"), Marks.Num(), 2))
	{
		TestTrue(TEXT("Target"), Marks[0].Name == TEXT("target5") && Marks[0].Picture == 4 && Marks[0].Location.Equals(FVector(1, -2.5, 3)) && Marks[0].Size.Equals(FVector2D(9, 9)));
		TestTrue(TEXT("Card"), Marks[1].Picture == 12 && Marks[1].Facing.Equals(FRotator(45, -90, 0)) && Marks[1].Size.Equals(FVector2D(12.6, 9)));
	}

	const TPair<const TCHAR*, const TCHAR*> Wrong[] = {
		{TEXT("target6,0,0,0,0,0"), TEXT("unknown mark")}, {TEXT("card9,0,0,0,0,0,5"), TEXT("unknown mark")}, {TEXT("card0,0,0,0,0,0,5"), TEXT("unknown mark")},
		{TEXT("card12,0,0,0,0,0,5"), TEXT("unknown mark")}, {TEXT("5,0,0,0,0,0"), TEXT("unknown mark")}, {TEXT(",0,0,0,0,0"), TEXT("unknown mark")},
		{TEXT("target2,0,0,0,0"), TEXT("needs numbers")}, {TEXT("target2,0,,0,0,0"), TEXT("needs numbers")}, {TEXT("target2,0,-,0,0,0"), TEXT("needs numbers")},
		{TEXT("target2,0,1e3,0,0,0"), TEXT("needs numbers")}, {TEXT("card1,0,0,0,0,0"), TEXT("needs digit_cm")}, {TEXT("card1,0,0,0,0,0,0"), TEXT("needs digit_cm")},
		{TEXT("card1,0,0,0,0,0,55"), TEXT("needs digit_cm")}, {TEXT("TARGET1,0,0,0,0,0"), TEXT("twice")},
		{TEXT("mark,0,0,0,0,0,5"), TEXT("unknown mark")}, {TEXT("card1,0,0,0,180,0,4,5"), TEXT("too many")}, {TEXT("target2,1,5,0,80,180,0"), TEXT("too many")},
		{TEXT("target2,10001,0,0,0,0"), TEXT("needs numbers")}, {TEXT("card1,0,0,0,0,0,0.9"), TEXT("needs digit_cm")}};
	for (const auto& [Line, Why] : Wrong)
	{
		TestFalse(FString(TEXT("Refused: ")) + Line, Read({TEXT("target1,0,0,0,0,0"), Line}));
		TestTrue(FString(TEXT("Nothing left, line and reason named: ")) + Problem, Marks.IsEmpty() && Problem.StartsWith(TEXT("line 2,")) && Problem.Contains(Why));
	}
	TestFalse(TEXT("A wrong name right below the header"), Read({TEXT("mark,x,y,z,yaw,pitch,digit_cm"), TEXT("mark,0,0,0,180,0,5"), TEXT("target1,0,0,0,0,0")}));
	TestFalse(TEXT("No marks"), Read({TEXT("mark,x,y,z,yaw,pitch,digit_cm")}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXRStudyMarksShowTest, "VRProjectKit.Record.StudyMarksShown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FXRStudyMarksShowTest::RunTest(const FString& Parameters)
{
	AddExpectedError(TEXT("No study marks"), EAutomationExpectedErrorFlags::Contains, 1);
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();

	const FString File = FString::Printf(TEXT("Saved/Automation/%s.csv"), *FGuid::NewGuid().ToString());
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), File);
	FFileHelper::SaveStringToFile(FString(TEXT("mark,x,y,z,yaw,pitch,digit_cm\r\ntarget1,10,0,80,180,0,\r\ntarget3,0,0,50,180,90,\r\ncard2,0,-40,60,90,0,10\r\n")), *Path, FFileHelper::EEncodingOptions::ForceUTF8);

	// 차가 옮겨지고 돌아가 있어도 차 안의 자리여야 함.
	const FTransform CarPose(FRotator(0, 90, 0), FVector(100, 200, 0));
	const auto AddCar = [&](const FString& From)
	{
		AActor* Car = World->SpawnActor<AActor>();
		UXRStudyMarksComponent* Marks = NewObject<UXRStudyMarksComponent>(Car);
		Marks->File = From;
		Car->SetRootComponent(Marks);
		Marks->SetWorldTransform(CarPose);
		Marks->RegisterComponent();
		return Car;
	};
	AActor* Car = AddCar(File);
	TArray<UStaticMeshComponent*> Meshes;
	Car->GetComponents(Meshes);
	const auto Find = [&](const TCHAR* Name) { UStaticMeshComponent** Mesh = Meshes.FindByPredicate([&](const UStaticMeshComponent* M) { return M->ComponentHasTag(Name); }); return Mesh ? *Mesh : nullptr; };
	const UStaticMeshComponent* Dash = Find(TEXT("target1"));
	const UStaticMeshComponent* Console = Find(TEXT("target3"));
	const UStaticMeshComponent* Card = Find(TEXT("card2"));
	TestEqual(TEXT("Three marks"), Meshes.Num(), 3);
	if (TestNotNull(TEXT("Target on the dashboard"), Dash) && TestNotNull(TEXT("Target on the console"), Console) && TestNotNull(TEXT("Card on the door"), Card))
	{
		const auto Check = [&](const TCHAR* What, const UStaticMeshComponent* Mesh, const FVector& Middle, const FVector& Front, const FVector& Right, const FVector& Down, const FVector2D& Size, float Column, float Row)
		{
			const FTransform Pose = Mesh->GetComponentTransform().GetRelativeTransform(CarPose);
			TestTrue(FString(What) + TEXT(": middle, 2 mm in front"), Pose.GetLocation().Equals(Middle + Front * 0.2, 0.01));
			TestTrue(FString(What) + TEXT(": faces the person, upright, not mirrored"), Pose.GetUnitAxis(EAxis::Z).Equals(Front, 0.001) && Pose.GetUnitAxis(EAxis::X).Equals(Right, 0.001) && Pose.GetUnitAxis(EAxis::Y).Equals(Down, 0.001));
			TestTrue(FString(What) + TEXT(": real size"), FVector2D(Mesh->GetStaticMesh()->GetBoundingBox().GetSize() * Pose.GetScale3D()).Equals(Size, 0.01));
			TestTrue(FString(What) + TEXT(": nothing bumps into it"), Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Mesh->CastShadow);
			float C = -1, R = -1;
			const UMaterialInterface* Look = Mesh->GetMaterial(0);
			TestTrue(FString(What) + TEXT(": its own picture"), Look && Look->GetScalarParameterValue(TEXT("Column"), C) && Look->GetScalarParameterValue(TEXT("Row"), R) && C == Column && R == Row);
		};
		// 앞을 보고 앉은 사람의 오른쪽은 +Y임.
		Check(TEXT("Dashboard"), Dash, FVector(10, 0, 80), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, 0, -1), FVector2D(9, 9), 0, 0);
		Check(TEXT("Console"), Console, FVector(0, 0, 50), FVector(0, 0, 1), FVector(0, 1, 0), FVector(-1, 0, 0), FVector2D(9, 9), 2, 0);
		Check(TEXT("Left door"), Card, FVector(0, -40, 60), FVector(0, 1, 0), FVector(1, 0, 0), FVector(0, 0, -1), FVector2D(21, 15), 2, 1);
	}

	Meshes.Reset();
	AddCar(TEXT("Saved/Automation/not-there.csv"))->GetComponents(Meshes);
	TestEqual(TEXT("No file: an error, no marks"), Meshes.Num(), 0);

	IFileManager::Get().Delete(*Path);
	World->EndPlay(EEndPlayReason::Quit);
	World->DestroyWorld(false);
	GI->Shutdown();
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
