// Copyright GMTCK CX.

#if WITH_DEV_AUTOMATION_TESTS

#include "../MRSavedFolder.h"

#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMRSavedFolderCopyTest, "MRBase.SavedFolder.CopyOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMRSavedFolderCopyTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectIntermediateDir() / TEXT("MRSavedFolder_") + FGuid::NewGuid().ToString();
	const FString Old = Root / TEXT("Old");
	const FString New = Root / TEXT("New");
	auto Read = [](const FString& Path) { FString Text; FFileHelper::LoadFileToString(Text, *Path); return Text; };

	TestFalse(TEXT("Nothing to copy on a new PC"), MRSavedFolder::CopyOnce(Old, New));
	TestFalse(TEXT("No empty folder is left behind"), IFileManager::Get().DirectoryExists(*New));

	FFileHelper::SaveStringToFile(TEXT("tuning"), *(Old / TEXT("Tuning.json")));
	FFileHelper::SaveStringToFile(TEXT("calib"), *(Old / TEXT("MarkerCalib_A.json")));
	// 지난번에 끊긴 복사의 찌꺼기가 섞이면 안 됨.
	FFileHelper::SaveStringToFile(TEXT("stale"), *(New + TEXT("_copying/Stale.json")));
	TestTrue(TEXT("Old settings are copied"), MRSavedFolder::CopyOnce(Old, New));
	TestEqual(TEXT("Tuning copied"), Read(New / TEXT("Tuning.json")), FString(TEXT("tuning")));
	TestEqual(TEXT("Calibration copied"), Read(New / TEXT("MarkerCalib_A.json")), FString(TEXT("calib")));
	TestFalse(TEXT("Interrupted copy is discarded"), IFileManager::Get().FileExists(*(New / TEXT("Stale.json"))));
	TestEqual(TEXT("Old file is kept"), Read(Old / TEXT("Tuning.json")), FString(TEXT("tuning")));

	FFileHelper::SaveStringToFile(TEXT("changed"), *(New / TEXT("Tuning.json")));
	IFileManager::Get().Delete(*(New / TEXT("MarkerCalib_A.json")));
	TestFalse(TEXT("Second run does nothing"), MRSavedFolder::CopyOnce(Old, New));
	TestEqual(TEXT("New value is not overwritten"), Read(New / TEXT("Tuning.json")), FString(TEXT("changed")));
	TestFalse(TEXT("A deleted save stays deleted"), IFileManager::Get().FileExists(*(New / TEXT("MarkerCalib_A.json"))));

	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

#endif
