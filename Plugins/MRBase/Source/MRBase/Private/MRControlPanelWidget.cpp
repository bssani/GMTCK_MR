// Copyright GMTCK CX.

#include "MRControlPanelWidget.h"
#include "MRPanelUI.h"
#include "MRSubsystem.h"
#include "MRTuningSubsystem.h"
#include "MRVehicleLoaderComponent.h"
#include "MRVehicleProfile.h"
#include "EngineUtils.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "MRControlPanel"

namespace
{

	UMRVehicleLoaderComponent* FindReviewLoader(TWeakObjectPtr<UMRControlPanelWidget> Viewer)
	{
		return Viewer.IsValid() ? Viewer->FindLoader() : nullptr;
	}

	bool IsVehicleSelected(TWeakObjectPtr<UMRControlPanelWidget> Viewer, TWeakObjectPtr<UMRVehicleProfile> Profile)
	{
		const UMRVehicleLoaderComponent* Loader = FindReviewLoader(Viewer);
		return Loader && Loader->Profile == Profile.Get() && Loader->GetSpawnedVehicle();
	}

	FReply SelectVehicle(TWeakObjectPtr<UMRControlPanelWidget> Viewer, int32 Index, TWeakObjectPtr<UMRVehicleProfile> Profile)
	{
		UMRVehicleLoaderComponent* Loader = FindReviewLoader(Viewer);
		if (Loader && Loader->Catalog && Loader->Catalog->Vehicles.IsValidIndex(Index)
			&& Loader->Catalog->Vehicles[Index].Get() == Profile.Get()) { Loader->SelectVehicle(Index); }
		return FReply::Handled();
	}

	FText SelectionFailure(TWeakObjectPtr<UMRControlPanelWidget> Viewer)
	{
		const UMRVehicleLoaderComponent* Loader = FindReviewLoader(Viewer);
		return Loader ? FText::FromString(Loader->GetLastFailureReason()) : FText::GetEmpty();
	}

	using FRows = TArray<MRPanelUI::FRowSpec>;

	FMRTunable MakeRow(FName Id, const FText& Category, const FText& Label, EMRTunableKind Kind)
	{
		FMRTunable Row;
		Row.Id = Id;
		Row.Category = Category;
		Row.Label = Label;
		Row.Kind = Kind;
		return Row;
	}

	void AddRow(FRows& Rows, FMRTunable&& Row)
	{
		MRPanelUI::FRowBinding Binding = MRPanelUI::BindDirect(Row);
		Rows.Add({ MoveTemp(Row), MoveTemp(Binding) });
	}

	/** 차량 이름과 순번 표시함. 로드 전에는 '-'로 표시함. */
	FText NameAndPosition(const FText& Name, int32 Index, int32 Count)
	{
		if (Count <= 0)
		{
			return FText::FromString(TEXT("-"));
		}
		return FText::FromString(FString::Printf(TEXT("%s  %d / %d"),
			Name.IsEmpty() ? TEXT("-") : *Name.ToString(), Index + 1, Count));
	}
	FText ManikinText(const UMRSubsystem* MR)
	{
		return MR ? NameAndPosition(MR->GetManikinName(), MR->GetManikinIndex(), MR->GetManikinCount()) : FText::GetEmpty();
	}
}

UMRSubsystem* UMRControlPanelWidget::GetMR() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UMRSubsystem>() : nullptr;
}

UMRTuningSubsystem* UMRControlPanelWidget::GetTuning() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UMRTuningSubsystem>() : nullptr;
}

void UMRControlPanelWidget::SetActiveTab(int32 TabIndex)
{
	ActiveTab = FMath::Clamp(TabIndex, 0, 1);
}

TSharedRef<SWidget> UMRControlPanelWidget::RebuildWidget()
{
	// 기본 위젯 초기화만 사용함.

	Super::RebuildWidget();

	const TWeakObjectPtr<UMRControlPanelWidget> Weak(this);
	const TArray<FText> Tabs = {
		LOCTEXT("TabVehicle", "Review"),
		LOCTEXT("TabView", "Settings") };

	SAssignNew(Pages, SWidgetSwitcher)
		.WidgetIndex_Lambda([Weak] { return Weak.IsValid() ? Weak->ActiveTab : 0; })
		+ SWidgetSwitcher::Slot()[ MRPanelUI::MakeScroll(MRPanelUI::MakeSurface(BuildViewerPage())) ]
		+ SWidgetSwitcher::Slot()[ MRPanelUI::MakeScroll(MRPanelUI::MakeSurface(BuildDisplayPage())) ];

	return MRPanelUI::MakeBackground(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(16.0f, 16.0f, 16.0f, 12.0f)
		[
			MRPanelUI::MakeTabBar(Tabs,
				[Weak] { return Weak.IsValid() ? Weak->ActiveTab : 0; },
				[Weak](int32 Index) { if (Weak.IsValid()) { Weak->SetActiveTab(Index); } })
		]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(16.0f, 0.0f, 12.0f, 16.0f)
		[
			Pages.ToSharedRef()
		]);
}

void UMRControlPanelWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Pages.Reset();
}

// 보기 조작

TSharedRef<SWidget> UMRControlPanelWidget::BuildDisplayPage()
{
	const TWeakObjectPtr<UMRControlPanelWidget> Weak(this);
	auto MR = [Weak]() -> UMRSubsystem* { return Weak.IsValid() ? Weak->GetMR() : nullptr; };
	FRows Rows;

	const FText Human = LOCTEXT("CatHuman", "Optional eye references");
	{
		FMRTunable Row = MakeRow("Panel.Manikin", Human, LOCTEXT("Manikin", "Authored eye position"), EMRTunableKind::Stepper);
		Row.Text = [MR] { return ManikinText(MR()); };
		Row.IsEnabled = [MR] { const UMRSubsystem* S = MR(); return S && S->GetManikinCount() > 0; };
		Row.Step = [MR](float Direction) { if (UMRSubsystem* S = MR()) { S->RequestErgonomicsStep(Direction > 0.0f ? 1 : -1); } };
		AddRow(Rows, MoveTemp(Row));
	}

	return MRPanelUI::MakeRowList(Rows);
}
// 차량 선택

UMRVehicleLoaderComponent* UMRControlPanelWidget::FindLoader() const
{
	if (CachedLoader.IsValid() && CachedLoader->GetWorld() == GetWorld()
		&& IsValid(CachedLoader->GetOwner()) && !CachedLoader->GetOwner()->IsActorBeingDestroyed())
	{
		return CachedLoader.Get();
	}
	CachedLoader.Reset();
	if (GetWorld())
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->IsActorBeingDestroyed())
			{
				if (UMRVehicleLoaderComponent* Loader = It->FindComponentByClass<UMRVehicleLoaderComponent>()) { CachedLoader = Loader; return Loader; }
			}
		}
	}
	return nullptr;
}

TSharedRef<SWidget> UMRControlPanelWidget::BuildViewerPage()
{
	const TWeakObjectPtr<UMRControlPanelWidget> Weak(this);
	UMRVehicleLoaderComponent* Loader = FindLoader();
	ReviewAssets.Reset();
	TSharedRef<SVerticalBox> Review = SNew(SVerticalBox);

	// 실패 이유는 스크롤 없이 보이도록 맨 위에 둠.
	Review->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 20.f)
	[ MRPanelUI::MakeNotice(TAttribute<FText>::CreateLambda([Weak] { return SelectionFailure(Weak); }), MRPanelUI::ETone::Negative) ];

	Review->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ MRPanelUI::MakeHeader(LOCTEXT("Vehicles", "Vehicle")) ];
	if (Loader && Loader->Catalog && !Loader->Catalog->Vehicles.IsEmpty())
	{
		for (int32 Index = 0; Index < Loader->Catalog->Vehicles.Num(); ++Index)
		{
			UMRVehicleProfile* Profile = Loader->Catalog->Vehicles[Index].LoadSynchronous();
			if (!Profile) { continue; }
			ReviewAssets.Add(Profile);
			const TWeakObjectPtr<UMRVehicleProfile> Expected(Profile);
			Review->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				MRPanelUI::MakeChoice(Profile->DisplayName.IsEmpty() ? FText::FromString(Profile->GetName()) : Profile->DisplayName,
					TAttribute<bool>::CreateLambda([Weak, Expected] { return IsVehicleSelected(Weak, Expected); }),
					[Weak, Index, Expected] { return SelectVehicle(Weak, Index, Expected); })
			];
		}
	}
	else
	{
		Review->AddSlot().AutoHeight()[ MRPanelUI::MakeCaption(LOCTEXT("NoCatalog", "No vehicle catalog. Assign one to the Loader to choose vehicles here.")) ];
	}

	return Review;
}

#undef LOCTEXT_NAMESPACE
