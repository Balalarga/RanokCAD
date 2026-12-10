#pragma once
// Ограничения на пользовательский ввод. Защищают от переполнения стека в
// рекурсивном парсере, от гигантских шейдеров и от зависания компилятора драйвера.

#include <cstddef>

namespace rf {

struct Limits {
    size_t maxSourceBytes = 64 * 1024;
    int maxNestingDepth = 256;     // вложенность скобок и операторов
    size_t maxInstructions = 4096; // размер промежуточного представления
    int maxIntegerPower = 32;      // x^n с |n| до этого значения раскрывается в умножения
};

}  // namespace rf
