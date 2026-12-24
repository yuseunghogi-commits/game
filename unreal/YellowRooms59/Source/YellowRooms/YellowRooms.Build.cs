using System.IO;
using UnrealBuildTool;

// One module holds the whole game:
//   Spatial/  the spatial core (plain C++, namespace yr), the 5.4 project's YRSpatial with the
//              changes listed in Tools/check_core_sync.sh
//   Meshing/  geometry and collision from the core (plain C++, namespace yr::mesh)
//   Art/      what draws the textures and sounds (plain C++, namespace yrart): Tools/AssetGen is the same
//              code as a program of its own; in here the editor uses it to draw the full surfaces
//   Public/, Private/  the Unreal game layer
// The three plain C++ parts are compiled into this module rather than as modules of their own: they
// have no export macros (and the core stays as close to the 5.4 one as it can), so as separate DLLs in the
// modular editor build their functions could not be linked. All also build standalone in Tests/Core.
public class YellowRooms : ModuleRules
{
	public YellowRooms(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// the core's file-local helpers share names across files: no unity merging
		bUseUnity = false;
		PublicIncludePaths.AddRange(new string[] {
			Path.Combine(ModuleDirectory, "Spatial", "Public"),
			Path.Combine(ModuleDirectory, "Meshing", "Public"),
			Path.Combine(ModuleDirectory, "Art") });
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore",
			"ProceduralMeshComponent", "DeveloperSettings" });
		PrivateDependencyModuleNames.Add("RHI"); // whether the graphics card can trace rays (YRRealLight.cpp)
	}
}
