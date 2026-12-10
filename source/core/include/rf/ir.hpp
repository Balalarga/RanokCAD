#pragma once
// Промежуточное представление (IR): линейный список инструкций в SSA-форме.
// Каждая инструкция вычисляет одно значение и ссылается на предыдущие по индексу.
//
// Зачем IR между деревом и генераторами:
//  * генераторы становятся тривиальными: одна инструкция -> одна строка кода;
//  * общие подвыражения считаются один раз (sin(x)*sin(x) -> один sin);
//  * x^2 раскрывается в x*x здесь, один раз для всех целевых языков,
//    поэтому (-2)^2 = 4 везде (pow(-2, 2) в WGSL/GLSL/HLSL не определён);
//  * тот же IR исполняет CPU-интерпретатор — эталон семантики для тестов.

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "rf/ast.hpp"
#include "rf/builtins.hpp"
#include "rf/limits.hpp"

namespace rf::ir {

enum class Op : uint8_t {
    Const,                     // value
    CoordX, CoordY, CoordZ,
    Neg,                       // -a (и R-отрицание: ¬a = -a)
    Add, Sub, Mul, Div,
    Pow,                       // общий случай pow(a, b), только не-целые или большие показатели
    RAnd,                      // a + b - sqrt(a² + b²)
    ROr,                       // a + b + sqrt(a² + b²)
    Call,                      // встроенная функция fn с argc аргументами
};

struct Instr {
    Op op = Op::Const;
    Builtin fn = Builtin::Sin;
    uint8_t argc = 0;
    std::array<uint32_t, 3> args{};
    double value = 0.0;
};

struct Function {
    std::vector<Instr> code;
    uint32_t result = 0;  // индекс инструкции с итоговым значением ω
};

// Строит IR по проанализированной программе. Возвращает nullopt и пишет
// ошибку, если превышен лимит размера.
std::optional<Function> lower(const Program& program, const Limits& limits, Diagnostics& diags);

// Сколько раз каждая инструкция используется (для генераторов, которые хотят
// встраивать одноразовые значения в выражения).
std::vector<uint32_t> useCounts(const Function& fn);

// От каких координат реально зависит результат: {x, y, z}. Учитываются только
// инструкции, достижимые от fn.result. Формула без z — плоская: её 2D-вид не зависит
// от положения плоскости z = c.
std::array<bool, 3> usedCoordinates(const Function& fn);

const char* opName(Op op);

}  // namespace rf::ir
