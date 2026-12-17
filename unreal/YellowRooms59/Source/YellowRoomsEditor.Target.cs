using UnrealBuildTool;

public class YellowRoomsEditorTarget : TargetRules
{
	public YellowRoomsEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		// track the installed engine's defaults (5.9) rather than pinning an older include order
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "YellowRooms", "YRMeshing", "YRSpatial" });
	}
}
