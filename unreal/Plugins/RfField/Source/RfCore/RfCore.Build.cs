using System.IO;
using UnrealBuildTool;

// Ядро rfrender (язык формул, IR, эталонный интерпретатор) внутри Unreal.
//
// Исходники ядра не копируются: они лежат в корне rfrender, в source/core, и остаются
// общими со сборкой CMake. UnrealBuildTool собирает только файлы из каталога модуля,
// поэтому на каждый .cpp ядра в Private/Core есть файл-обёртка из одной строки #include.
// Добавился файл в source/core/src — добавить обёртку.
public class RfCore : ModuleRules
{
	public RfCore(ReadOnlyTargetRules Target) : base(Target)
	{
		// RfCore -> Source -> RfField -> Plugins -> unreal -> корень rfrender
		string CoreDir = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", "..", "..", "..", "source", "core"));
		if (!File.Exists(Path.Combine(CoreDir, "include", "rf", "compiler.hpp")))
		{
			throw new BuildException("RfCore: не найдено ядро rfrender в {0}. Плагин рассчитан на каталог unreal/Plugins/RfField внутри rfrender.", CoreDir);
		}

		// Ядро — обычный C++20 на стандартной библиотеке, а не код Unreal:
		//  * без общих заголовков движка, чтобы его макросы не задевали ядро;
		//  * без склейки файлов: в .cpp ядра есть одноимённые локальные функции;
		//  * с исключениями: парсер и построитель IR бросают их внутри и ловят на своей границе.
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		bEnableExceptions = true;
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Off;

		PublicDependencyModuleNames.Add("Core");

		PrivateIncludePaths.Add(CoreDir);                         // "src/lexer.cpp" в обёртках
		PrivateIncludePaths.Add(Path.Combine(CoreDir, "include")); // "rf/..." в самом ядре
	}
}
