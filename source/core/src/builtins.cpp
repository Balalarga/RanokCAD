#include "rf/builtins.hpp"

#include <array>

namespace rf {

namespace {

constexpr std::array kBuiltins = {
    BuiltinInfo{Builtin::Sin, "sin", 1, "синус, аргумент в радианах"},
    BuiltinInfo{Builtin::Cos, "cos", 1, "косинус, аргумент в радианах"},
    BuiltinInfo{Builtin::Tan, "tan", 1, "тангенс"},
    BuiltinInfo{Builtin::Asin, "asin", 1, "арксинус; вне [-1, 1] результат не определён"},
    BuiltinInfo{Builtin::Acos, "acos", 1, "арккосинус; вне [-1, 1] результат не определён"},
    BuiltinInfo{Builtin::Atan, "atan", 1, "арктангенс"},
    BuiltinInfo{Builtin::Atan2, "atan2", 2, "atan2(y, x): угол точки (x, y), порядок аргументов — сначала y"},
    BuiltinInfo{Builtin::Sinh, "sinh", 1, "гиперболический синус"},
    BuiltinInfo{Builtin::Cosh, "cosh", 1, "гиперболический косинус"},
    BuiltinInfo{Builtin::Tanh, "tanh", 1, "гиперболический тангенс"},
    BuiltinInfo{Builtin::Exp, "exp", 1, "экспонента"},
    BuiltinInfo{Builtin::Log, "log", 1, "натуральный логарифм; при a <= 0 результат не определён"},
    BuiltinInfo{Builtin::Sqrt, "sqrt", 1, "квадратный корень; при a < 0 результат не определён"},
    BuiltinInfo{Builtin::Abs, "abs", 1, "модуль"},
    BuiltinInfo{Builtin::Sign, "sign", 1, "знак: -1, 0 или 1; sign(0) = 0"},
    BuiltinInfo{Builtin::Floor, "floor", 1, "округление вниз"},
    BuiltinInfo{Builtin::Ceil, "ceil", 1, "округление вверх"},
    BuiltinInfo{Builtin::Min, "min", 2, "минимум"},
    BuiltinInfo{Builtin::Max, "max", 2, "максимум"},
    BuiltinInfo{Builtin::Clamp, "clamp", 3,
                "clamp(a, lo, hi) = min(max(a, lo), hi); при lo > hi результат равен hi"},
    BuiltinInfo{Builtin::Mod, "mod", 2,
                "mod(a, b) = a - b*floor(a/b): знак результата как у b, mod(-1, 3) = 2"},
    BuiltinInfo{Builtin::Pow, "pow", 2,
                "pow(a, n) с целым литералом |n| <= 32 считается умножением и верен при a < 0; "
                "иначе при a < 0 результат не определён"},
};

constexpr std::array kConstants = {
    ConstantInfo{"pi", 3.14159265358979323846},
    ConstantInfo{"e", 2.71828182845904523536},
};

}  // namespace

std::span<const BuiltinInfo> builtins() { return kBuiltins; }

const BuiltinInfo* findBuiltin(std::string_view name) {
    for (const auto& b : kBuiltins)
        if (b.name == name) return &b;
    return nullptr;
}

const BuiltinInfo& builtinInfo(Builtin id) { return kBuiltins[static_cast<size_t>(id)]; }

std::span<const ConstantInfo> constants() { return kConstants; }

int coordIndex(std::string_view name) {
    if (name == "x") return 0;
    if (name == "y") return 1;
    if (name == "z") return 2;
    return -1;
}

}  // namespace rf
