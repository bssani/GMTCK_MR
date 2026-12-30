using UnrealBuildTool;

public class XRVehicle : ModuleRules
{
    public XRVehicle(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "XRHands" });
        PrivateDependencyModuleNames.AddRange(new[] { "HeadMountedDisplay", "NetCore", "RenderCore", "RHI", "XRBase" }); // Render: editor guide
    }
}
