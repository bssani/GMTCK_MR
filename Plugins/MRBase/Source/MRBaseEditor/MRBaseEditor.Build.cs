using UnrealBuildTool;

public class MRBaseEditor : ModuleRules
{
	public MRBaseEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "MRBase", "UnrealEd", "ToolMenus", "Slate", "SlateCore"
		});
	}
}
