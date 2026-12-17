using UnrealBuildTool;

// The Unreal game layer: actors, components, input, rendering, audio, save/load. All spatial logic
// lives in YRSpatial (logical world) and YRMeshing (geometry and collision), which know nothing of
// Unreal; this module only presents their results.
public class YellowRooms : ModuleRules
{
	public YellowRooms(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore",
			"ProceduralMeshComponent", "DeveloperSettings", "YRSpatial", "YRMeshing" });
	}
}
