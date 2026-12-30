// Copyright GMTCK CX. CXMR — Customer Experience Mixed Reality template.

using UnrealBuildTool;

public class CXMR : ModuleRules
{
	public CXMR(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		foreach (string Font in new string[] { "PretendardStd-Regular.ttf", "PretendardStd-Medium.ttf", "PretendardStd-SemiBold.ttf", "OFL-LICENSE.txt" })
		{
			RuntimeDependencies.Add("$(PluginDir)/Resources/Fonts/" + Font, StagedFileType.NonUFS);
		}

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"HeadMountedDisplay",
			// 데스크톱 패널 위젯에서 UMG 사용함.
			"UMG",
			// Varjo plugin — CXMR is the single façade over its API (markers, depth, MR, view offset).
			"VarjoOpenXR",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			// Marker calibration is written to Saved/CXMR as JSON: a cooked build cannot write back to
			// its own data assets, and text is what makes a remote session diagnosable over the phone.
			"Json",
			// IOpenXRHMD::IsRunning. The Varjo plugin hands its cached session handle to the runtime without checking that a
			// session exists, so CXMR only calls through while one is running (CXMRSubsystem.cpp IsXRSessionRunning).
			"OpenXRHMD",
			// 추적 원점 변경 알림(FXRTrackingSystemDelegates).
			"XRBase",
			"Projects",
		});
	}
}
