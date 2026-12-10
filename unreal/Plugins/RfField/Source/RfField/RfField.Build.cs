using UnrealBuildTool;

// Поле формулы в мире Unreal: запекание значения и градиента ω в сетку, запросы
// по точке, столкновение шара с полем, сетка поверхности для показа.
public class RfField : ModuleRules
{
	public RfField(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "RfCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "InputCore", "ProceduralMeshComponent" });
	}
}
