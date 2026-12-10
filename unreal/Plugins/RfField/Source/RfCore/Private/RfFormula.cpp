#include "RfFormula.h"

#include "Containers/StringConv.h"

#include <string>
#include <string_view>

#include "rf/compiler.hpp"
#include "rf/eval.hpp"

struct FRfFormula::FImpl
{
	rf::ir::Function Function;
};

FRfFormula::FRfFormula() = default;

FRfFormula::~FRfFormula()
{
	delete Impl;
}

FRfFormula::FRfFormula(FRfFormula&& Other) noexcept
	: Impl(Other.Impl)
{
	Other.Impl = nullptr;
}

FRfFormula& FRfFormula::operator=(FRfFormula&& Other) noexcept
{
	if (this != &Other)
	{
		delete Impl;
		Impl = Other.Impl;
		Other.Impl = nullptr;
	}
	return *this;
}

bool FRfFormula::Compile(const FString& Source, FString& OutErrors)
{
	delete Impl;
	Impl = nullptr;
	OutErrors.Reset();

	// Язык формул — только ASCII; всё остальное лексер ядра отвергнет с понятной ошибкой.
	const FTCHARToUTF8 Utf8(*Source);
	const std::string Text(Utf8.Get(), static_cast<size_t>(Utf8.Length()));

	rf::CompileResult Result = rf::compile(Text);
	if (!Result.ok())
	{
		for (const rf::Diagnostic& Item : Result.diagnostics.all())
		{
			const std::string Line = rf::formatDiagnostic(Item, Text);
			OutErrors += UTF8_TO_TCHAR(Line.c_str());
			if (!OutErrors.EndsWith(TEXT("\n")))
			{
				OutErrors += TEXT("\n");
			}
		}
		if (OutErrors.IsEmpty())
		{
			OutErrors = TEXT("Формула не скомпилирована, а ядро не сообщило причину.\n");
		}
		return false;
	}

	Impl = new FImpl{MoveTemp(*Result.function)};
	return true;
}

float FRfFormula::Evaluate(float X, float Y, float Z) const
{
	return Impl ? rf::evaluate(Impl->Function, X, Y, Z) : 0.0f;
}

int32 FRfFormula::NumInstructions() const
{
	return Impl ? static_cast<int32>(Impl->Function.code.size()) : 0;
}
