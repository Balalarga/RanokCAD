using UnrealBuildTool;

// Модуль игры: только режим игры, который собирает сцену опыта.
// Вся работа с формулами — в плагине RfField.
public class RfLab : ModuleRules
{
	public RfLab(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "RfField" });
	}
}
