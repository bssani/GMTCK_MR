// Copyright GMTCK CX. MRBase — reusable mixed reality plugin.

using UnrealBuildTool;

public class MRBase : ModuleRules
{
	public MRBase(ReadOnlyTargetRules Target) : base(Target)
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
			// Varjo plugin — MRBase is the single façade over its API (markers, depth, MR, view offset).
			"VarjoOpenXR",
			// VR 프로젝트와 같이 쓰는 손 판정. 부품(XRVehicle)에는 의존하지 않음.
			"XRHands",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			// Marker calibration is written to Saved/MRBase as JSON: a cooked build cannot write back to
			// its own data assets, and text is what makes a remote session diagnosable over the phone.
			"Json",
			// IOpenXRHMD::IsRunning. The Varjo plugin hands its cached session handle to the runtime without checking that a
			// session exists, so MRBase only calls through while one is running (MRSubsystem.cpp IsXRSessionRunning).
			"OpenXRHMD",
			// 추적 원점 변경 알림(FXRTrackingSystemDelegates).
			"XRBase",
			"Projects",
		});
	}
}
