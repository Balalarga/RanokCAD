#include "rf/wgsl/wgsl_emitter.hpp"

#include <charconv>
#include <set>
#include <stdexcept>
#include <string>

namespace rf::wgsl {

namespace {

// Литерал f32 в кратчайшей точной записи. WGSL требует точку или показатель
// в литерале с плавающей точкой, иначе "1" станет целым.
std::string floatLiteral(double value) {
    char buf[64];
    auto f = static_cast<float>(value);
    auto [end, ec] = std::to_chars(buf, buf + sizeof buf, f);
    if (ec != std::errc()) throw std::runtime_error("wgsl: не удалось записать число");
    std::string s(buf, end);
    if (s.find_first_of(".eE") == std::string::npos) s += ".0";
    return s;
}

std::string ref(uint32_t i) { return "t" + std::to_string(i); }

// Вспомогательные функции фиксируют семантику там, где встроенные функции WGSL
// ведут себя иначе, чем наш язык (см. source/core/src/builtins.cpp).
struct Helper {
    const char* name;
    const char* code;
};

constexpr Helper kAnd{"rf_and", "fn rf_and(a: f32, b: f32) -> f32 { return a + b - sqrt(a * a + b * b); }\n"};
constexpr Helper kOr{"rf_or", "fn rf_or(a: f32, b: f32) -> f32 { return a + b + sqrt(a * a + b * b); }\n"};
// В WGSL нет mod с округлением вниз, а '%' для float усекает к нулю: -1 % 3 = -1.
constexpr Helper kMod{"rf_mod", "fn rf_mod(a: f32, b: f32) -> f32 { return a - b * floor(a / b); }\n"};
// Встроенный clamp в WGSL при lo > hi вправе вернуть медиану трёх чисел;
// фиксируем порядок min(max(...)) явно.
constexpr Helper kClamp{"rf_clamp",
                        "fn rf_clamp(a: f32, lo: f32, hi: f32) -> f32 { return min(max(a, lo), hi); }\n"};

const char* wgslName(Builtin fn, const Helper** helper) {
    *helper = nullptr;
    switch (fn) {
        case Builtin::Sin: return "sin";
        case Builtin::Cos: return "cos";
        case Builtin::Tan: return "tan";
        case Builtin::Asin: return "asin";
        case Builtin::Acos: return "acos";
        case Builtin::Atan: return "atan";
        case Builtin::Atan2: return "atan2";  // atan2(y, x) — тот же порядок, что у нас
        case Builtin::Sinh: return "sinh";
        case Builtin::Cosh: return "cosh";
        case Builtin::Tanh: return "tanh";
        case Builtin::Exp: return "exp";
        case Builtin::Log: return "log";
        case Builtin::Sqrt: return "sqrt";
        case Builtin::Abs: return "abs";
        case Builtin::Sign: return "sign";
        case Builtin::Floor: return "floor";
        case Builtin::Ceil: return "ceil";
        case Builtin::Min: return "min";
        case Builtin::Max: return "max";
        case Builtin::Pow: return "pow";
        case Builtin::Clamp: *helper = &kClamp; return kClamp.name;
        case Builtin::Mod: *helper = &kMod; return kMod.name;
    }
    throw std::runtime_error("wgsl: неизвестная встроенная функция");
}

}  // namespace

std::string WgslEmitter::emitModule(const ir::Function& fn, const EmitOptions& options) const {
    std::string body;
    std::set<const Helper*> helpers;

    for (uint32_t i = 0; i < fn.code.size(); ++i) {
        const ir::Instr& in = fn.code[i];
        std::string a = in.argc > 0 ? ref(in.args[0]) : std::string();
        std::string b = in.argc > 1 ? ref(in.args[1]) : std::string();
        std::string rhs;
        switch (in.op) {
            case ir::Op::Const: rhs = floatLiteral(in.value); break;
            case ir::Op::CoordX: rhs = "p.x"; break;
            case ir::Op::CoordY: rhs = "p.y"; break;
            case ir::Op::CoordZ: rhs = "p.z"; break;
            case ir::Op::Neg: rhs = "-" + a; break;
            case ir::Op::Add: rhs = a + " + " + b; break;
            case ir::Op::Sub: rhs = a + " - " + b; break;
            case ir::Op::Mul: rhs = a + " * " + b; break;
            case ir::Op::Div: rhs = a + " / " + b; break;
            case ir::Op::Pow: rhs = "pow(" + a + ", " + b + ")"; break;
            case ir::Op::RAnd:
                helpers.insert(&kAnd);
                rhs = "rf_and(" + a + ", " + b + ")";
                break;
            case ir::Op::ROr:
                helpers.insert(&kOr);
                rhs = "rf_or(" + a + ", " + b + ")";
                break;
            case ir::Op::Call: {
                const Helper* helper;
                rhs = wgslName(in.fn, &helper);
                if (helper) helpers.insert(helper);
                rhs += "(";
                for (uint8_t k = 0; k < in.argc; ++k) {
                    if (k) rhs += ", ";
                    rhs += ref(in.args[k]);
                }
                rhs += ")";
                break;
            }
        }
        body += "    let " + ref(i) + ": f32 = " + rhs + ";\n";
    }

    std::string out = "// ---- модуль ω (сгенерирован rfrender, не редактировать) ----\n";
    // Порядок вывода помощников фиксирован, чтобы результат был детерминированным.
    for (const Helper* h : {&kAnd, &kOr, &kMod, &kClamp})
        if (helpers.count(h)) out += h->code;
    out += "fn " + options.entryName + "(p: vec3<f32>) -> f32 {\n";
    out += body;
    out += "    return " + ref(fn.result) + ";\n}\n";
    out += "// ---- конец модуля ω ----\n";
    return out;
}

// Объявления верхнего уровня в WGSL видны независимо от порядка, но модуль ω ставим
// перед телом режима: так шейдер читается сверху вниз.
std::string WgslEmitter::assembleRenderShader(const std::string& omegaModule) const {
    return std::string(kCommonPrelude) + "\n" + omegaModule + "\n" + kRaymarchBody;
}

std::string WgslEmitter::assemblePlaneShader(const std::string& omegaModule) const {
    return std::string(kCommonPrelude) + "\n" + omegaModule + "\n" + kPlaneBody;
}

}  // namespace rf::wgsl
