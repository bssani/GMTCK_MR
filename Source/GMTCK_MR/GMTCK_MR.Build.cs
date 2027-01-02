// Copyright GMTCK CX.

using UnrealBuildTool;

public class GMTCK_MR : ModuleRules
{
	public GMTCK_MR(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput"
		});

		// 부품(XRVehicle)·기록(XRRecord)과 MRBase는 서로 모르므로, 둘을 같이 쓰는 코드와 시험은 여기에 둠.
		PrivateDependencyModuleNames.AddRange(new string[] { "EyeTracker", "HeadMountedDisplay", "Json", "MRBase", "Networking", "Sockets", "WebSocketNetworking", "WebSockets", "XRBase", "XRHands", "XRRecord", "XRVehicle" });
	}
}
