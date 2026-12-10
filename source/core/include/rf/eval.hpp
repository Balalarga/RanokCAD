#pragma once
// Эталонный CPU-интерпретатор IR. Считает во float, как GPU.
// Используется в тестах (сверка семантики генераторов) и пригодится
// для задач на CPU: выбор точки мышью, экспорт сетки, отладка формул.

#include "rf/ir.hpp"

namespace rf {

float evaluate(const ir::Function& fn, float x, float y, float z);

}  // namespace rf
