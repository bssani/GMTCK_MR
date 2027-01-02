// Copyright GMTCK CX.

#include "Modules/ModuleManager.h"
#include "MRDesktopPanelComponent.h"
#include "MRTuningWindowComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "ToolMenus.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "MRBaseEditor"

namespace
{
	template<typename T> T* FindPlayComponent()
	{
		if (GEditor && GEditor->PlayWorld)
		{
			for (TActorIterator<AActor> It(GEditor->PlayWorld); It; ++It)
			{
				if (T* Component = It->FindComponentByClass<T>())
				{
					return Component;
				}
			}
		}
		return nullptr;
	}
}

class FMRBaseEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FMRBaseEditorModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}

private:
	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
		FToolMenuSection& Section = Toolbar->FindOrAddSection("MRPanels");
		Section.AddEntry(FToolMenuEntry::InitToolBarButton("MRUserPanel",
			FToolUIAction(FToolMenuExecuteAction::CreateLambda([](const FToolMenuContext&)
			{
				if (UMRDesktopPanelComponent* Panel = FindPlayComponent<UMRDesktopPanelComponent>()) { Panel->OpenWindow(); }
			}), FToolMenuCanExecuteAction::CreateLambda([](const FToolMenuContext&) { return FindPlayComponent<UMRDesktopPanelComponent>() != nullptr; }), FToolMenuGetActionCheckState()),
			LOCTEXT("UserPanel", "MR Control"),
			LOCTEXT("UserPanelTip", "Open or focus the unified MRBase control window. Start Play first."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Visible")));
		Section.AddEntry(FToolMenuEntry::InitToolBarButton("MRDeveloperPanel",
			FToolUIAction(FToolMenuExecuteAction::CreateLambda([](const FToolMenuContext&)
			{
				if (UMRTuningWindowComponent* Panel = FindPlayComponent<UMRTuningWindowComponent>())
				{
					Panel->OpenAdvancedWindow();
					Panel->OpenWindow();
				}
			}), FToolMenuCanExecuteAction::CreateLambda([](const FToolMenuContext&) { return FindPlayComponent<UMRTuningWindowComponent>() != nullptr; }), FToolMenuGetActionCheckState()),
			LOCTEXT("DeveloperPanel", "MR Settings"),
			LOCTEXT("DeveloperPanelTip", "Open settings in the same MRBase control window. Start Play first."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Settings")));
	}
};

IMPLEMENT_MODULE(FMRBaseEditorModule, MRBaseEditor)

#undef LOCTEXT_NAMESPACE
