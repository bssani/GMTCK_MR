// Copyright GMTCK CX.
using UnrealBuildTool;

public class XRRecord : ModuleRules
{
	public XRRecord(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		// 엔진 공통 창구만 씀. 헤드셋 회사 플러그인에는 의존하지 않음.
		PrivateDependencyModuleNames.AddRange(new[] { "EyeTracker", "HeadMountedDisplay", "Json", "OpenXRHMD" });
	}
}
