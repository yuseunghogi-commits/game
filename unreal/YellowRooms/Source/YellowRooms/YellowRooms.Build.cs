using UnrealBuildTool;

public class YellowRooms : ModuleRules
{
	public YellowRooms(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp17;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "YRSpatial" });
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "AudioMixer" });
	}
}
