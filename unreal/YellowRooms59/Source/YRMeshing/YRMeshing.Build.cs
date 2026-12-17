using UnrealBuildTool;

// Engine-independent mesh and collision construction (plain C++17, namespace yr::mesh). Turns the
// spatial core's logical regions into render buffers and collision boxes. No Unreal types: the same
// sources build standalone in Tests/Core.
public class YRMeshing : ModuleRules
{
	public YRMeshing(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp17;
		bUseUnity = false;
		bEnableExceptions = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "YRSpatial" });
	}
}
