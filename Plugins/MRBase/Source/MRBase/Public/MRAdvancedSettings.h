// Copyright GMTCK CX.
#pragma once
#include "CoreMinimal.h"
struct FMRTunable;
class UMRTuningSubsystem;

struct FMRAdvancedRow
{
	FName Id;
	const TCHAR* Tab;
	const TCHAR* Group;
	const TCHAR* Label;
	const TCHAR* Help;
	const TCHAR* Unit;
	const TCHAR* Type;
	FName Requires;
};
namespace MRAdvancedSettings
{
	MRBASE_API TConstArrayView<FMRAdvancedRow> Rows();
	MRBASE_API void Describe(FMRTunable& Row);
	MRBASE_API int32 ChangedCount(const UMRTuningSubsystem* Tuning, const FString& Tab = FString());
	MRBASE_API void ResetTab(UMRTuningSubsystem* Tuning, const FString& Tab);
}
