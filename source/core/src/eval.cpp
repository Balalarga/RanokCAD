#include "rf/eval.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace rf {

namespace {

float callBuiltin(Builtin fn, const float* a) {
    switch (fn) {
        case Builtin::Sin: return std::sin(a[0]);
        case Builtin::Cos: return std::cos(a[0]);
        case Builtin::Tan: return std::tan(a[0]);
        case Builtin::Asin: return std::asin(a[0]);
        case Builtin::Acos: return std::acos(a[0]);
        case Builtin::Atan: return std::atan(a[0]);
        case Builtin::Atan2: return std::atan2(a[0], a[1]);
        case Builtin::Sinh: return std::sinh(a[0]);
        case Builtin::Cosh: return std::cosh(a[0]);
        case Builtin::Tanh: return std::tanh(a[0]);
        case Builtin::Exp: return std::exp(a[0]);
        case Builtin::Log: return std::log(a[0]);
        case Builtin::Sqrt: return std::sqrt(a[0]);
        case Builtin::Abs: return std::fabs(a[0]);
        case Builtin::Sign: return static_cast<float>((a[0] > 0.0f) - (a[0] < 0.0f));
        case Builtin::Floor: return std::floor(a[0]);
        case Builtin::Ceil: return std::ceil(a[0]);
        case Builtin::Min: return std::min(a[0], a[1]);
        case Builtin::Max: return std::max(a[0], a[1]);
        case Builtin::Clamp: return std::min(std::max(a[0], a[1]), a[2]);
        case Builtin::Mod: return a[0] - a[1] * std::floor(a[0] / a[1]);
        case Builtin::Pow: return std::pow(a[0], a[1]);
    }
    return 0.0f;
}

}  // namespace

float evaluate(const ir::Function& fn, float x, float y, float z) {
    std::vector<float> v(fn.code.size());
    for (size_t i = 0; i < fn.code.size(); ++i) {
        const ir::Instr& in = fn.code[i];
        float a = in.argc > 0 ? v[in.args[0]] : 0.0f;
        float b = in.argc > 1 ? v[in.args[1]] : 0.0f;
        switch (in.op) {
            case ir::Op::Const: v[i] = static_cast<float>(in.value); break;
            case ir::Op::CoordX: v[i] = x; break;
            case ir::Op::CoordY: v[i] = y; break;
            case ir::Op::CoordZ: v[i] = z; break;
            case ir::Op::Neg: v[i] = -a; break;
            case ir::Op::Add: v[i] = a + b; break;
            case ir::Op::Sub: v[i] = a - b; break;
            case ir::Op::Mul: v[i] = a * b; break;
            case ir::Op::Div: v[i] = a / b; break;
            case ir::Op::Pow: v[i] = std::pow(a, b); break;
            case ir::Op::RAnd: v[i] = a + b - std::sqrt(a * a + b * b); break;
            case ir::Op::ROr: v[i] = a + b + std::sqrt(a * a + b * b); break;
            case ir::Op::Call: {
                float args[3] = {a, b, in.argc > 2 ? v[in.args[2]] : 0.0f};
                v[i] = callBuiltin(in.fn, args);
                break;
            }
        }
    }
    return v[fn.result];
}

}  // namespace rf
