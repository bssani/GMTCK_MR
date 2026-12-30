// Copyright GMTCK CX.
#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "MRAdvancedSettings.h"
class UMRTuningWindowComponent;
class UMRTuningSubsystem;
struct FMRTunable;
class SMRAdvancedPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMRAdvancedPanel) {}
		SLATE_ARGUMENT(UMRTuningWindowComponent*, Control)
		SLATE_ARGUMENT(UMRTuningSubsystem*, Tuning)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
private:
	TSharedRef<SWidget> Page(int32 Index);
	TSharedRef<SWidget> Row(const FMRAdvancedRow& Spec,const FMRTunable& Tunable);
	TWeakObjectPtr<UMRTuningWindowComponent> Control;
	TWeakObjectPtr<UMRTuningSubsystem> Tuning;
	TMap<FName,FString> Done;
};
