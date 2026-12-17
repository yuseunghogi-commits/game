using UnrealBuildTool;

// Engine-independent spatial core (plain C++17, namespace yr). The same sources build standalone
// in Tests/Core for the logic tests.
public class YRSpatial : ModuleRules
{
	public YRSpatial(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp17;
		bUseUnity = false; // the core's file-local helpers share names across files
		bEnableExceptions = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
