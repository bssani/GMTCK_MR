// Copyright GMTCK CX.
#include "SMRAdvancedPanel.h"
#include "MRShowroomUI.h"
#include "MRTuningWindowComponent.h"
#include "MRTuningSubsystem.h"
#include "MRSubsystem.h"
#include "MRPlacementComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
using namespace MRShowroomUI;
namespace
{
	const TArray<FString> MRAdvancedTabs={TEXT("MR"),TEXT("VR"),TEXT("Calibration"),TEXT("Diagnostics")};
	const TCHAR* MRAdvancedIntros[]={TEXT("Applied while MR is on. Depth settings take effect only in MR."),TEXT("Applied while VR is on."),TEXT("How markers are read, averaged and reused, and how the fine-adjust keys move the car."),TEXT("Overlays and readings for checking tracking. Leave the overlays off during a review.")};
	FString MRAdvancedDefault(const FMRTunable& T)
	{
		if(T.Kind==EMRTunableKind::Bool){return T.Default>0.5f ? TEXT("on") : TEXT("off");}
		if(!T.Options.IsEmpty() && T.Options.IsValidIndex(FMath::RoundToInt(T.Default))){return T.Options[FMath::RoundToInt(T.Default)].ToString();}
		return FString::Printf(TEXT("%g"),T.Default)+(T.Unit.IsEmpty()?TEXT(""):TEXT(" ")+T.Unit.ToString());
	}
}
void SMRAdvancedPanel::Construct(const FArguments& A)
{
	Control=A._Control;Tuning=A._Tuning;
	TSharedRef<SWidgetSwitcher> Pages=SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{return Control.IsValid()?Control->AdvancedTab:0;});
	for(int I=0;I<4;++I){Pages->AddSlot()[MRPanelUI::MakeScroll(Page(I))];}
	ChildSlot[MRPanelUI::MakeBackground(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Tabs(MRAdvancedTabs,[this]{return Control.IsValid()?Control->AdvancedTab:0;},[this](int32 I){if(Control.IsValid()){Control->AdvancedTab=I;}},[this](int32 I){return MRAdvancedSettings::ChangedCount(Tuning.Get(),MRAdvancedTabs[I])>0;})]
		+ SVerticalBox::Slot().FillHeight(1)[Pages])];
}
TSharedRef<SWidget> SMRAdvancedPanel::Page(int32 Index)
{
	TSharedRef<SVerticalBox> V=SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Caption(FText::FromString(MRAdvancedIntros[Index]))];
	if(Tuning.IsValid())
	{
		const auto Tunables=Tuning->GetTunables();FString LastGroup;TSharedPtr<SVerticalBox> Group;
		for(const FMRAdvancedRow& Spec:MRAdvancedSettings::Rows())
		{
			if(MRAdvancedTabs[Index]!=Spec.Tab){continue;}
			const FMRTunable* const* Found=Tunables.FindByPredicate([Spec](const FMRTunable* T){return T->Id==Spec.Id;});
			if(!Found){continue;}
			if(LastGroup!=Spec.Group)
			{
				LastGroup=Spec.Group;
				V->AddSlot().AutoHeight().Padding(0,24,0,12)[Text(FText::FromString(LastGroup.ToUpper()),12,500,MRPanelUI::ReadoutColor())];
				Group=SNew(SVerticalBox);
				V->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(Frame()).BorderBackgroundColor(MRPanelUI::SurfaceColor()).Padding(1)[Group.ToSharedRef()]];
			}
			else{Group->AddSlot().AutoHeight()[MRPanelUI::MakeDivider()];}
			Group->AddSlot().AutoHeight()[Row(Spec,**Found)];
		}
	}
	V->AddSlot().AutoHeight().Padding(0,24,0,0)[SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(12,12))
		+ SWrapBox::Slot()[Caption(FText::FromString(TEXT("Saved on this PC. Applies to every session until reset.")))]
		+ SWrapBox::Slot()[Action(FText::FromString(TEXT("Reset ")+MRAdvancedTabs[Index]+TEXT(" to defaults")),[this,Index]{MRAdvancedSettings::ResetTab(Tuning.Get(),MRAdvancedTabs[Index]);},TAttribute<bool>::CreateLambda([this,Index]{return MRAdvancedSettings::ChangedCount(Tuning.Get(),MRAdvancedTabs[Index])>0;}))]];
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(MRPanelUI::SurfaceColor()).Padding(16)[V];
}
TSharedRef<SWidget> SMRAdvancedPanel::Row(const FMRAdvancedRow& Spec,const FMRTunable& T)
{
	const auto Weak=Tuning;const FName Id=T.Id;
	auto Get=[Weak,Id]{return Weak.IsValid()?Weak->GetTunableValue(Id):0.f;};
	auto Apply=[Weak,Id](float Value,bool Save){if(Weak.IsValid()){Weak->ApplyValue(Id,Value,Save);}};
	const bool Setting=T.Kind!=EMRTunableKind::Readout && T.Kind!=EMRTunableKind::Action && FString(Spec.Type)!=TEXT("entry");
	auto Enabled=[Weak,Spec]{return Spec.Requires.IsNone() || (Weak.IsValid() && Weak->GetTunableValue(Spec.Requires)>0.5f);};
	TSharedRef<SVerticalBox> V=SNew(SVerticalBox);
	TSharedRef<SHorizontalBox> Top=SNew(SHorizontalBox);
	Top->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,16,0)
	[Text(TAttribute<FText>::CreateLambda([this,T,Id]{if(Id=="Vehicle.ResetGroupAlignment"){const auto* P=Control.IsValid()?Control->FindPlacement():nullptr;return FText::Format(T.Label,FText::FromName(P?P->GetAlignmentGroup():NAME_None));}return T.Label;}),15,500)];
	TSharedRef<SWidget> C=SNullWidget::NullWidget;
	if(T.Kind==EMRTunableKind::Readout)
	{C=Text(TAttribute<FText>::CreateLambda([Weak,Id]{return FText::FromString(Weak.IsValid()?Weak->GetTunableText(Id):FString());}),13,400,MRPanelUI::ReadoutColor());}
	else if(T.Kind==EMRTunableKind::Action)
	{
		C=SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)[Text(TAttribute<FText>::CreateLambda([this,Id]{return FText::FromString(Done.FindRef(Id));}),12,400,ShowroomColor(60,194,133))]
		+ SHorizontalBox::Slot().AutoWidth()[Action(TAttribute<FText>::CreateLambda([this,Id]{return FText::FromString(Id=="Vehicle.ResetGroupAlignment" ? (Control.IsValid() && Control->IsSharedAlignmentResetArmed()?TEXT("Click again to delete"):TEXT("Delete")):TEXT("Run"));}),[this,Weak,Id]
		{
			if(!Weak.IsValid()){return;}const auto* P=Control.IsValid()?Control->FindPlacement():nullptr;
			const auto* GI=Control.IsValid() && Control->GetWorld()?Control->GetWorld()->GetGameInstance():nullptr;const auto* X=GI?GI->GetSubsystem<UMRSubsystem>():nullptr;
			const bool Live=X && X->HasRunningSession();
			if(!Live && (Id=="Vehicle.PlaceInFront" || Id=="Hands.SnapToMarker" || Id=="Doors.SetClosed" || Id=="Diagnostics.DumpMarkers")){Done.Add(Id,TEXT("No headset session"));return;}
			const bool Armed=Control.IsValid() && Control->IsSharedAlignmentResetArmed();
			if(!Weak->InvokeTunable(Id)){return;}
			FString Message;
			if(Id=="Vehicle.RetakeHeading"){Message=P && P->HasNudgeHeading()?TEXT("Updated"):TEXT("");}
			else if(Id=="Vehicle.LearnMarkers"){if(P && P->WasLastCalibrationSaveSuccessful()){Message=FString::Printf(TEXT("Learned %d markers"),P->GetRequiredAlignmentMarkerCount());}}
			else if(Id=="Vehicle.PlaceInFront"){Message=Live?TEXT("Placed 2.5 m ahead"):TEXT("No headset session");}
			else if(Id=="Hands.SnapToMarker" || Id=="Doors.SetClosed"){Message=Live?Weak->GetTunableText(Id):TEXT("No headset session");}
			else if(Id=="Diagnostics.DumpMarkers"){Message=Live?Weak->GetTunableText(Id):TEXT("No headset session");}
			else if(Id=="Diagnostics.MRState"){Message=TEXT("Written to log");}
			else if(Id=="Vehicle.ResetGroupAlignment" && Armed && P && !P->HasSavedAlignment()){Message=TEXT("Deleted");}
			Done.Add(Id,Message);
		},TAttribute<bool>::CreateLambda([this,Weak,Id]{if(Id=="Vehicle.LearnMarkers"){const auto* P=Control.IsValid()?Control->FindPlacement():nullptr;return P && (P->GetRequiredAlignmentMarkerCount()>0 && P->GetMissingAlignmentMarkerIds().IsEmpty()) && P->GetControlStatus().Stage!=EMRControlStage::NoHeadset && P->GetControlStatus().Stage!=EMRControlStage::Starting;}return Weak.IsValid() && Weak->IsTunableEnabled(Id);}))];
	}
	else if(T.Kind==EMRTunableKind::Bool)
	{
		static const FSlateRoundedBoxBrush ThumbOn(ShowroomColor(11,15,23),8.f),ThumbOff(MRPanelUI::ReadoutColor(),8.f);
		C=SNew(SBox).WidthOverride(40).HeightOverride(22)[SNew(SButton).ButtonStyle(MRPanelUI::FlatButtonStyle()).ContentPadding(0).IsEnabled_Lambda(Enabled)
			.OnClicked_Lambda([Get,Apply]{Apply(Get()>0.5f?0.f:1.f,true);return FReply::Handled();})
			[SNew(SBorder).Padding(3).BorderImage(Frame()).BorderBackgroundColor(MRPanelUI::SurfaceColor()).BorderBackgroundColor_Lambda([Get]{return Get()>0.5f?MRPanelUI::SelectionColor():ShowroomColor(28,37,52);})
				.HAlign(HAlign_Left).Padding_Lambda([Get]{return Get()>0.5f ? FMargin(21,3,3,3) : FMargin(3,3,21,3);})
				[SNew(SBox).WidthOverride(16).HeightOverride(16)[SNew(SBorder).Padding(0).BorderImage_Lambda([Get]{return Get()>0.5f?&ThumbOn:&ThumbOff;})]]]];
	}
	else if(T.Kind==EMRTunableKind::Choice || Id=="MR.ViewOffset")
	{
		TSharedRef<SWrapBox> Options=SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8,8));
		for(int I=0;I<T.Options.Num();++I){Options->AddSlot()[SelectAction(T.Options[I],[Apply,I]{Apply(static_cast<float>(I),true);},TAttribute<bool>::CreateLambda([Get,I]{return FMath::RoundToInt(Get())==I;}),TAttribute<bool>::CreateLambda([Enabled,Weak,Id]{return Enabled() && Weak.IsValid() && Weak->IsTunableEnabled(Id);}))];}
		// 긴 선택지도 창의 폭 안에서 줄바꿈함.
		V->AddSlot().AutoHeight().Padding(0,0,0,8)[Top];Top=SNew(SHorizontalBox);C=Options;
	}
	else if(T.Kind==EMRTunableKind::Entry)
	{
		auto Usable=[Weak,Id]{return Weak.IsValid() && Weak->IsTunableEnabled(Id);};
		// 다음 과제의 의견까지 저장된 것으로 보이지 않게 잠깐만 표시함.
		const TSharedRef<double> SavedUntil=MakeShared<double>(0.0);
		auto Write=[SavedUntil,Weak,Id](const FText& Value){if(Weak.IsValid()){Weak->SetTunableText(Id,Value.ToString());}if(!Value.IsEmpty()){*SavedUntil=0.0;}};
		auto Save=[SavedUntil,Weak,Id]{if(Weak.IsValid() && !Weak->GetTunableText(Id).TrimStartAndEnd().IsEmpty() && Weak->InvokeTunable(Id) && Weak->GetTunableText(Id).IsEmpty()){*SavedUntil=FPlatformTime::Seconds()+3.0;}};
		V->AddSlot().AutoHeight().Padding(0,0,0,8)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[Top]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TAttribute<FText>::CreateLambda([SavedUntil]{return FText::FromString(FPlatformTime::Seconds()<*SavedUntil?TEXT("Saved"):TEXT(""));}),12,400,ShowroomColor(60,194,133))]];
		// 조합 중인 한글까지 받도록 포커스를 잃을 때도 다시 씀.
		Top=SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,8,0)[SNew(SEditableTextBox).Style(EntryStyle()).Font(MRPanelUI::CSSFont(15)).IsEnabled_Lambda(Usable)
			.Text_Lambda([Weak,Id]{return FText::FromString(Weak.IsValid()?Weak->GetTunableText(Id):FString());})
			.OnTextChanged_Lambda(Write).OnTextCommitted_Lambda([Write,Save](const FText& Value,ETextCommit::Type How){Write(Value);if(How==ETextCommit::OnEnter){Save();}})]
		+ SHorizontalBox::Slot().AutoWidth()[Action(FText::FromString(TEXT("Save")),Save,TAttribute<bool>::CreateLambda(Usable))];
	}
	else if(FString(Spec.Type)==TEXT("range"))
	{
		C=SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(120)[SNew(SSlider).Style(MRPanelUI::SliderStyle()).MinValue(T.Min).MaxValue(T.Max).StepSize(T.Delta).Value_Lambda(Get).OnValueChanged_Lambda([Apply](float Value){Apply(Value,false);}).OnMouseCaptureEnd_Lambda([Get,Apply]{Apply(Get(),true);})]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0)[Text(TAttribute<FText>::CreateLambda([Get,T]{return FText::FromString(FString::Printf(TEXT("%+.1f %s"),Get(),*T.Unit.ToString()));}),12,400,MRPanelUI::ReadoutColor())];
	}
	else
	{
		C=SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(76)[SNew(SSpinBox<float>).Style(MRPanelUI::SpinStyle()).Font(MRPanelUI::CSSFont(15)).MinFractionalDigits(0).MinValue(T.Min).MaxValue(T.Max).MinSliderValue(T.Min).MaxSliderValue(T.Max).Delta(T.Delta).Value_Lambda(Get).IsEnabled_Lambda(Enabled)
			.OnValueChanged_Lambda([Apply](float Value){Apply(Value,false);}).OnValueCommitted_Lambda([Apply](float Value,ETextCommit::Type){Apply(Value,true);}).OnEndSliderMovement_Lambda([Apply](float Value){Apply(Value,true);})]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0)[Text(T.Unit,12,400,MRPanelUI::ReadoutColor())];
	}
	if(T.Kind==EMRTunableKind::Choice || Id=="MR.ViewOffset"){Top->AddSlot().FillWidth(1)[C];}else if(T.Kind!=EMRTunableKind::Entry){Top->AddSlot().AutoWidth().VAlign(VAlign_Center)[C];}
	V->AddSlot().AutoHeight()[Top];
	if(Setting)
	{
		const TSharedRef<STextBlock> Changed=Text(FText::FromString(TEXT("Changed · default ")+MRAdvancedDefault(T)),12,500,ShowroomColor(242,181,68));
		Changed->SetVisibility(TAttribute<EVisibility>::CreateLambda([Get,T]{return FMath::IsNearlyEqual(Get(),T.Default)?EVisibility::Collapsed:EVisibility::Visible;}));
		V->AddSlot().AutoHeight().Padding(0,4)[Changed];
	}
	if(!T.Help.IsEmpty() || !Spec.Requires.IsNone())
	{V->AddSlot().AutoHeight().Padding(0,4,0,0)[Text(TAttribute<FText>::CreateLambda([T,Enabled]{return FText::FromString(T.Help.ToString()+(!Enabled()?TEXT(" Turn on “Real objects in front of the car” first."):TEXT("")));}),12,400,MRPanelUI::ReadoutColor())];}
	return SNew(SBorder).ColorAndOpacity_Lambda([Enabled]{return FLinearColor(1,1,1,Enabled()?1.f:0.5f);}).Padding(12).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(MRPanelUI::SurfaceColor())[V];
}
