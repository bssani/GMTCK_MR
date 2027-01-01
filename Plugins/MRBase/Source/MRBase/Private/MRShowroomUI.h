// Copyright GMTCK CX.
#pragma once
#include "MRPanelUI.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"

namespace MRShowroomUI
{
	inline FLinearColor ShowroomColor(uint8 R, uint8 G, uint8 B) { return FLinearColor::FromSRGBColor(FColor(R,G,B)); }
	inline const FSlateBrush* Frame()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White,6.f,MRPanelUI::HairlineColor(),1.f);
		return &Brush;
	}
	inline const FButtonStyle* Button(bool bPrimary = false)
	{
		static const FButtonStyle Plain = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor::Transparent,6.f,ShowroomColor(102,116,138),1.f))
			.SetHovered(FSlateRoundedBoxBrush(ShowroomColor(28,37,52),6.f,ShowroomColor(102,116,138),1.f))
			.SetPressed(FSlateRoundedBoxBrush(ShowroomColor(28,37,52),6.f,ShowroomColor(91,140,255),1.f))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor::Transparent,6.f,ShowroomColor(46,58,78),1.f))
			.SetNormalForeground(MRPanelUI::InkColor()).SetHoveredForeground(MRPanelUI::InkColor()).SetPressedForeground(MRPanelUI::InkColor())
			.SetDisabledForeground(MRPanelUI::ReadoutColor()).SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		static const FButtonStyle Primary = FButtonStyle(Plain)
			.SetNormal(FSlateRoundedBoxBrush(ShowroomColor(91,140,255),6.f)).SetHovered(FSlateRoundedBoxBrush(ShowroomColor(122,162,255),6.f))
			.SetPressed(FSlateRoundedBoxBrush(ShowroomColor(91,140,255),6.f)).SetNormalForeground(ShowroomColor(11,15,23)).SetHoveredForeground(ShowroomColor(11,15,23)).SetPressedForeground(ShowroomColor(11,15,23));
		return bPrimary ? &Primary : &Plain;
	}
	inline const FEditableTextBoxStyle* EntryStyle()
	{
		static const FEditableTextBoxStyle Style = FEditableTextBoxStyle(FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox"))
			.SetBackgroundImageNormal(FSlateRoundedBoxBrush(ShowroomColor(28,37,52),5.f,ShowroomColor(102,116,138),1.f))
			.SetBackgroundImageHovered(FSlateRoundedBoxBrush(ShowroomColor(28,37,52),5.f,ShowroomColor(102,116,138),1.f))
			.SetBackgroundImageFocused(FSlateRoundedBoxBrush(ShowroomColor(28,37,52),5.f,ShowroomColor(91,140,255),1.f))
			.SetBackgroundImageReadOnly(FSlateRoundedBoxBrush(FLinearColor::Transparent,5.f,ShowroomColor(46,58,78),1.f))
			.SetBackgroundColor(FLinearColor::White)
			.SetForegroundColor(MRPanelUI::InkColor()).SetFocusedForegroundColor(MRPanelUI::InkColor()).SetReadOnlyForegroundColor(MRPanelUI::ReadoutColor())
			.SetPadding(FMargin(8.f,10.f));
		return &Style;
	}
	inline TSharedRef<STextBlock> Text(TAttribute<FText> Value, float Px = 15.f, int32 Weight = 400, FLinearColor Color = MRPanelUI::InkColor())
	{
		return SNew(STextBlock).Text(Value).Font(MRPanelUI::CSSFont(Px,Weight)).ColorAndOpacity(Color).AutoWrapText(true);
	}
	inline TSharedRef<SWidget> Dot(TAttribute<FLinearColor> Color,float Size=8.f)
	{
		static const FSlateRoundedBoxBrush Circle(FLinearColor::White,10.f);
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SBorder).Padding(0).BorderImage(&Circle).BorderBackgroundColor_Lambda([Color]{return FSlateColor(Color.Get());})];
	}

	inline TSharedRef<SWidget> Caption(TAttribute<FText> Value) { return Text(Value,13,400,MRPanelUI::ReadoutColor()); }
	inline TSharedRef<SWidget> MarkerRing(TAttribute<bool> InView)
	{
		static const FSlateRoundedBoxBrush On(ShowroomColor(60,194,133),6.f);
		static const FSlateRoundedBoxBrush Off(FLinearColor::Transparent,6.f,ShowroomColor(102,116,138),2.f);
		return SNew(SBox).WidthOverride(12).HeightOverride(12)
			[SNew(SImage).Image_Lambda([InView] { return InView.Get() ? &On : &Off; })];
	}

	inline TSharedRef<SWidget> StepAction(const FText& Value, TFunction<void()> Run, TAttribute<bool> Selected, bool Enabled, int32 Index)
	{
		static const FSlateRoundedBoxBrush Left(FLinearColor::White,FVector4(5,0,0,5));
		static const FSlateRoundedBoxBrush Middle(FLinearColor::White,0.f);
		static const FSlateRoundedBoxBrush Right(FLinearColor::White,FVector4(0,5,5,0));
		const FSlateBrush* Shape = Index == 0 ? &Left : Index == 2 ? &Right : &Middle;
		return SNew(SButton).ButtonStyle(MRPanelUI::FlatButtonStyle()).ContentPadding(0).IsEnabled(Enabled)
			.OnClicked_Lambda([Run] { Run(); return FReply::Handled(); })
			[SNew(SBorder).BorderImage(Shape).Padding(FMargin(10,4))
				.BorderBackgroundColor_Lambda([Selected] { return Selected.Get() ? ShowroomColor(28,37,52) : FLinearColor::Transparent; })
				[SNew(STextBlock).Text(Value).Font(MRPanelUI::CSSFont(13,500))
					.ColorAndOpacity_Lambda([Selected] { return Selected.Get() ? MRPanelUI::SelectionColor() : MRPanelUI::ReadoutColor(); })]];
	}
	inline TSharedRef<SWidget> QuietAction(TAttribute<FText> Value,TFunction<void()> Run)
	{
		return SNew(SButton).ButtonStyle(MRPanelUI::QuietButtonStyle()).ContentPadding(0)
			.OnClicked_Lambda([Run]{Run();return FReply::Handled();})
			[Text(Value,13,400,MRPanelUI::ReadoutColor())];
	}

	inline TSharedRef<SWidget> Action(TAttribute<FText> Value, TFunction<void()> Run, TAttribute<bool> Enabled = true, bool Primary = false)
	{
		return SNew(SBox).MinDesiredHeight(40)
		[ SNew(SButton).ButtonStyle(Button(Primary)).ContentPadding(FMargin(16,8)).HAlign(HAlign_Center).VAlign(VAlign_Center).IsEnabled(Enabled)
			.OnClicked_Lambda([Run] { if (Run) { Run(); } return FReply::Handled(); })
			[ Text(Value,13,500,Primary ? ShowroomColor(11,15,23) : MRPanelUI::InkColor()) ] ];
	}
	inline TSharedRef<SWidget> SelectAction(const FText& Value,TFunction<void()> Run,TAttribute<bool> Selected,TAttribute<bool> Enabled=true,bool Filled=true)
	{
		static const FSlateRoundedBoxBrush On(ShowroomColor(91,140,255),6.f),Outline(ShowroomColor(28,37,52),6.f,ShowroomColor(102,116,138),1.f),Off(ShowroomColor(28,37,52),6.f,ShowroomColor(102,116,138),1.f);
		return SNew(SButton).ButtonStyle(MRPanelUI::FlatButtonStyle()).ContentPadding(0).IsEnabled(Enabled)
			.OnClicked_Lambda([Run]{Run();return FReply::Handled();})
			[SNew(SBorder).Padding(FMargin(10,8)).BorderImage_Lambda([Selected,Filled]{return Selected.Get()?(Filled?&On:&Outline):&Off;})
				[SNew(STextBlock).Text(Value).Font(MRPanelUI::CSSFont(13,500))
					.ColorAndOpacity_Lambda([Selected,Filled]{return Selected.Get()?(Filled?ShowroomColor(11,15,23):MRPanelUI::SelectionColor()):MRPanelUI::ReadoutColor();})]];
	}

	inline TSharedRef<SWidget> VehicleChoice(const FText& Label,TAttribute<bool> Selected,TFunction<void()> Run)
	{
		static const FSlateRoundedBoxBrush On(ShowroomColor(28,37,52),6.f,ShowroomColor(91,140,255),1.f),Off(FLinearColor::Transparent,6.f,ShowroomColor(102,116,138),1.f);
		static const FSlateRoundedBoxBrush RadioOn(ShowroomColor(91,140,255),8.f,ShowroomColor(91,140,255),2.f),RadioOff(FLinearColor::Transparent,8.f,ShowroomColor(102,116,138),2.f);
		return SNew(SButton).ButtonStyle(MRPanelUI::FlatButtonStyle()).ContentPadding(0).OnClicked_Lambda([Run]{Run();return FReply::Handled();})
			[SNew(SBorder).Padding(FMargin(12,10)).BorderImage_Lambda([Selected]{return Selected.Get()?&On:&Off;})
				[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[SNew(SBox).WidthOverride(16).HeightOverride(16)[SNew(SBorder).Padding(0).BorderImage_Lambda([Selected]{return Selected.Get()?&RadioOn:&RadioOff;})]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Label,15)]]];
	}

	inline TSharedRef<SWidget> Tabs(const TArray<FString>& Names, TFunction<int32()> Active, TFunction<void(int32)> Select, TFunction<bool(int32)> Changed = nullptr)
	{
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		for (int32 I=0; I<Names.Num(); ++I)
		{
			Bar->AddSlot().AutoWidth().Padding(0,0,16,0)
			[ SNew(SButton).ButtonStyle(MRPanelUI::FlatButtonStyle()).ContentPadding(FMargin(0,12))
				.OnClicked_Lambda([Select,I] { Select(I); return FReply::Handled(); })
				[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(Names[I])).Font(MRPanelUI::CSSFont(13,500)).ColorAndOpacity_Lambda([Active,I]{return Active()==I?MRPanelUI::InkColor():MRPanelUI::ReadoutColor();})]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6,0,0,0)[SNew(SBox).Visibility_Lambda([Changed,I]{return Changed && Changed(I)?EVisibility::Visible:EVisibility::Collapsed;})[Dot(ShowroomColor(242,181,68),6.f)]] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)
				[ SNew(SBox).HeightOverride(2)[ SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor_Lambda([Active,I] { return Active()==I ? MRPanelUI::SelectionColor() : FLinearColor::Transparent; }) ] ] ] ];
		}
		return SNew(SBorder).Padding(FMargin(16,0)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(MRPanelUI::SurfaceColor())[ Bar ];
	}
}
