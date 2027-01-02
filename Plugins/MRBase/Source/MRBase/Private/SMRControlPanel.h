// Copyright GMTCK CX.
#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "MRControlStatus.h"
class UMRTuningWindowComponent;
class UMRTuningSubsystem;
class UMRControlPanelWidget;
class SBox;
class SMRControlPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMRControlPanel) {}
		SLATE_ARGUMENT(UMRTuningWindowComponent*, Control)
		SLATE_ARGUMENT(UMRTuningSubsystem*, Tuning)
		SLATE_ARGUMENT(UMRControlPanelWidget*, Viewer)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	virtual FReply OnPreviewKeyDown(const FGeometry&, const FKeyEvent&) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual void Tick(const FGeometry&, double, float) override;
private:
	FMRControlStatus State() const;
	bool ModeSelected(bool bMR) const;
	TSharedRef<SWidget> Header();
	TSharedRef<SWidget> Status();
	TSharedRef<SWidget> Calibration();
	TSharedRef<SWidget> ReferencePoints(bool bLive);
	TSharedRef<SWidget> Vehicles();
	void Refresh();
	TWeakObjectPtr<UMRTuningWindowComponent> Control;
	TWeakObjectPtr<UMRTuningSubsystem> Tuning;
	TSharedPtr<SBox> Content;
	FString LastContentKey;
	// 정렬하면 화면을 다시 만들므로 펼친 상태를 따로 기억함.
	bool bReferencePointsOpen = false;
	TArray<TStrongObjectPtr<UObject>> VehicleAssets;
};
