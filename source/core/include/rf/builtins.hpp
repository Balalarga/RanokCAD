#pragma once
// Встроенные функции и константы языка.
//
// ЭТО ЕДИНСТВЕННОЕ МЕСТО, ГДЕ ОПРЕДЕЛЯЕТСЯ СЕМАНТИКА. Каждый генератор обязан
// воспроизвести поведение, описанное в поле `semantics`, даже если в целевом
// языке функция с тем же именем ведёт себя иначе (пример: mod в GLSL и fmod в HLSL).
// Эталонная реализация — CPU-интерпретатор в eval.cpp; тесты сверяют с ним.

#include <span>
#include <string_view>

namespace rf {

enum class Builtin : unsigned char {
    Sin, Cos, Tan, Asin, Acos, Atan, Atan2,
    Sinh, Cosh, Tanh,
    Exp, Log, Sqrt,
    Abs, Sign, Floor, Ceil,
    Min, Max, Clamp, Mod, Pow,
};

struct BuiltinInfo {
    Builtin id;
    std::string_view name;
    int arity;
    std::string_view semantics;
};

std::span<const BuiltinInfo> builtins();
const BuiltinInfo* findBuiltin(std::string_view name);
const BuiltinInfo& builtinInfo(Builtin id);

struct ConstantInfo {
    std::string_view name;
    double value;
};

std::span<const ConstantInfo> constants();

// Имена координат: x, y, z (индексы 0, 1, 2).
int coordIndex(std::string_view name);

}  // namespace rf
