#pragma once
// Точка входа ядра: текст формулы -> проверенный IR + диагностика.
// Ядро не зависит от GPU, окон и платформы: его же можно собрать в WebAssembly.

#include <optional>
#include <string_view>

#include "rf/diagnostics.hpp"
#include "rf/ir.hpp"
#include "rf/limits.hpp"

namespace rf {

struct CompileResult {
    std::optional<ir::Function> function;  // есть, только если ошибок нет
    Diagnostics diagnostics;

    bool ok() const { return function.has_value(); }
};

CompileResult compile(std::string_view source, const Limits& limits = {});

}  // namespace rf
