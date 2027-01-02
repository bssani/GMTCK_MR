// Copyright GMTCK CX. MRBase runtime module entry.

#include "MRSavedFolder.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRSavedFolder, Log, All);

bool MRSavedFolder::CopyOnce(const FString& OldDir, const FString& NewDir)
{
	IFileManager& Files = IFileManager::Get();
	// 새 폴더가 있으면 건드리지 않음. 사용자가 지운 저장값이 되살아나면 안 됨.
	if (Files.DirectoryExists(*NewDir) || !Files.DirectoryExists(*OldDir))
	{
		return false;
	}
	// 임시 폴더에 다 복사한 뒤 이름을 바꿈. 중간에 끊겨도 다음 실행에서 다시 시도함.
	const FString Pending = NewDir + TEXT("_copying");
	Files.DeleteDirectory(*Pending, false, true);
	if (!FPlatformFileManager::Get().GetPlatformFile().CopyDirectoryTree(*Pending, *OldDir, true)
		|| !Files.Move(*NewDir, *Pending))
	{
		Files.DeleteDirectory(*Pending, false, true);
		UE_LOG(LogMRSavedFolder, Warning, TEXT("Could not copy saved settings from %s to %s."), *OldDir, *NewDir);
		return false;
	}
	UE_LOG(LogMRSavedFolder, Log, TEXT("Copied saved settings from %s to %s."), *OldDir, *NewDir);
	return true;
}

class FMRBaseModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// 2026-12-30 이름 변경 전의 저장 폴더를 이어받음.
		MRSavedFolder::CopyOnce(FPaths::ProjectSavedDir() / TEXT("CXMR"), FPaths::ProjectSavedDir() / TEXT("MRBase"));
	}
};

IMPLEMENT_MODULE(FMRBaseModule, MRBase);
