#pragma once
// Семантический анализ: разрешение имён, проверка вызовов и числовых литералов.
// После успешного анализа у каждого узла Name/Call заполнены ref/refIndex.

#include "rf/ast.hpp"
#include "rf/limits.hpp"

namespace rf {

// Возвращает true, если ошибок не найдено (предупреждения допустимы).
bool analyze(Program& program, const Limits& limits, Diagnostics& diags);

}  // namespace rf
