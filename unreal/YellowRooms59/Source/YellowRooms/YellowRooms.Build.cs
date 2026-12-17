using System.IO;
using UnrealBuildTool;

// One module holds the whole game:
//   Spatial/  the spatial core (plain C++, namespace yr), byte-identical to the 5.4 project's YRSpatial
//   Meshing/  geometry and collision from the core (plain C++, namespace yr::mesh)
//   Public/, Private/  the Unreal game layer
// The two plain C++ parts are compiled into this module rather than as modules of their own: they
// have no export macros (and the core must stay byte-identical), so as separate DLLs in the
// modular editor build their functions could not be linked. Both also build standalone in Tests/Core.
public class YellowRooms : ModuleRules
{
	public YellowRooms(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// the core's file-local helpers share names across files: no unity merging
		bUseUnity = false;
		PublicIncludePaths.AddRange(new string[] {
			Path.Combine(ModuleDirectory, "Spatial", "Public"),
			Path.Combine(ModuleDirectory, "Meshing", "Public") });
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore",
			"ProceduralMeshComponent", "DeveloperSettings" });
	}
}
