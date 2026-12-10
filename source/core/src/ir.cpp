#include "rf/ir.hpp"

#include <bit>
#include <cmath>
#include <map>
#include <string>
#include <tuple>

namespace rf::ir {

namespace {

struct TooLarge {};

bool isCommutative(Op op, Builtin fn) {
    switch (op) {
        case Op::Add: case Op::Mul: case Op::RAnd: case Op::ROr: return true;
        case Op::Call: return fn == Builtin::Min || fn == Builtin::Max;
        default: return false;
    }
}

class Builder {
public:
    Builder(const Program& prog, const Limits& limits) : prog_(prog), limits_(limits), lets_(prog.lets.size()) {}

    Function build() {
        Function fn;
        fn.result = expr(*prog_.result);
        fn.code = std::move(code_);
        return fn;
    }

private:
    const Program& prog_;
    const Limits& limits_;
    std::vector<Instr> code_;
    std::vector<std::optional<uint32_t>> lets_;  // let строится при первом обращении
    using Key = std::tuple<Op, Builtin, uint8_t, std::array<uint32_t, 3>, uint64_t>;
    std::map<Key, uint32_t> cse_;

    uint32_t emit(Instr in) {
        if (isCommutative(in.op, in.fn) && in.argc == 2 && in.args[0] > in.args[1])
            std::swap(in.args[0], in.args[1]);
        Key key{in.op, in.op == Op::Call ? in.fn : Builtin::Sin, in.argc, in.args,
                std::bit_cast<uint64_t>(in.value)};
        if (auto it = cse_.find(key); it != cse_.end()) return it->second;
        if (code_.size() >= limits_.maxInstructions) throw TooLarge{};
        code_.push_back(in);
        auto idx = static_cast<uint32_t>(code_.size() - 1);
        cse_.emplace(key, idx);
        return idx;
    }

    uint32_t constant(double v) { return emit({Op::Const, {}, 0, {}, v}); }
    uint32_t unary(Op op, uint32_t a) { return emit({op, {}, 1, {a, 0, 0}, 0.0}); }
    uint32_t binary(Op op, uint32_t a, uint32_t b) { return emit({op, {}, 2, {a, b, 0}, 0.0}); }

    // Целый показатель степени, записанный литералом: 3, -2.
    std::optional<int> integerExponent(const Expr& e) const {
        double v;
        if (e.kind == Expr::Kind::Number) v = e.number;
        else if (e.kind == Expr::Kind::Unary && e.unaryOp == UnaryOp::Neg &&
                 e.args[0]->kind == Expr::Kind::Number) v = -e.args[0]->number;
        else return std::nullopt;
        if (v != std::floor(v) || std::fabs(v) > limits_.maxIntegerPower) return std::nullopt;
        return static_cast<int>(v);
    }

    // Возведение в целую степень двоичным методом: x^5 = (x^2)^2 * x.
    uint32_t integerPower(uint32_t base, int n) {
        if (n == 0) return constant(1.0);
        unsigned m = static_cast<unsigned>(n < 0 ? -n : n);
        std::optional<uint32_t> result;
        uint32_t square = base;
        while (m) {
            if (m & 1u) result = result ? binary(Op::Mul, *result, square) : square;
            m >>= 1;
            if (m) square = binary(Op::Mul, square, square);
        }
        return n < 0 ? binary(Op::Div, constant(1.0), *result) : *result;
    }

    uint32_t power(const Expr& base, const Expr& exponent) {
        uint32_t b = expr(base);
        if (auto n = integerExponent(exponent)) return integerPower(b, *n);
        return binary(Op::Pow, b, expr(exponent));
    }

    uint32_t expr(const Expr& e) {
        switch (e.kind) {
            case Expr::Kind::Number:
                return constant(e.number);
            case Expr::Kind::Name:
                switch (e.ref) {
                    case NameRef::Coord:
                        return emit({static_cast<Op>(static_cast<int>(Op::CoordX) + e.refIndex), {}, 0, {}, 0.0});
                    case NameRef::Constant:
                        return constant(constants()[e.refIndex].value);
                    case NameRef::Let: {
                        auto& slot = lets_[e.refIndex];
                        if (!slot) slot = expr(*prog_.lets[e.refIndex].value);
                        return *slot;
                    }
                    case NameRef::Unresolved:
                        break;
                }
                return constant(0.0);  // недостижимо после успешного анализа
            case Expr::Kind::Unary:
                // R-отрицание совпадает с арифметическим: знак меняется на противоположный.
                return unary(Op::Neg, expr(*e.args[0]));
            case Expr::Kind::Binary: {
                if (e.binaryOp == BinaryOp::Pow) return power(*e.args[0], *e.args[1]);
                uint32_t a = expr(*e.args[0]);
                uint32_t b = expr(*e.args[1]);
                switch (e.binaryOp) {
                    case BinaryOp::Add: return binary(Op::Add, a, b);
                    case BinaryOp::Sub: return binary(Op::Sub, a, b);
                    case BinaryOp::Mul: return binary(Op::Mul, a, b);
                    case BinaryOp::Div: return binary(Op::Div, a, b);
                    case BinaryOp::RAnd: return binary(Op::RAnd, a, b);
                    case BinaryOp::ROr: return binary(Op::ROr, a, b);
                    case BinaryOp::Pow: break;
                }
                return a;
            }
            case Expr::Kind::Call: {
                auto fn = static_cast<Builtin>(e.refIndex);
                if (fn == Builtin::Pow) return power(*e.args[0], *e.args[1]);
                Instr in{Op::Call, fn, static_cast<uint8_t>(e.args.size()), {}, 0.0};
                for (size_t i = 0; i < e.args.size(); ++i) in.args[i] = expr(*e.args[i]);
                return emit(in);
            }
        }
        return constant(0.0);
    }
};

}  // namespace

std::optional<Function> lower(const Program& program, const Limits& limits, Diagnostics& diags) {
    try {
        return Builder(program, limits).build();
    } catch (const TooLarge&) {
        diags.error(program.result->loc, "формула слишком велика: больше " +
                                             std::to_string(limits.maxInstructions) + " операций после разворачивания");
        return std::nullopt;
    }
}

std::vector<uint32_t> useCounts(const Function& fn) {
    std::vector<uint32_t> counts(fn.code.size(), 0);
    for (const auto& in : fn.code)
        for (uint8_t i = 0; i < in.argc; ++i) ++counts[in.args[i]];
    ++counts[fn.result];
    return counts;
}

std::array<bool, 3> usedCoordinates(const Function& fn) {
    std::array<bool, 3> used{};
    if (fn.code.empty()) return used;
    // SSA: аргументы всегда раньше инструкции, поэтому достаточно одного прохода назад.
    std::vector<bool> live(fn.code.size(), false);
    live[fn.result] = true;
    for (size_t i = fn.code.size(); i-- > 0;) {
        if (!live[i]) continue;
        const Instr& in = fn.code[i];
        switch (in.op) {
            case Op::CoordX: used[0] = true; break;
            case Op::CoordY: used[1] = true; break;
            case Op::CoordZ: used[2] = true; break;
            default: break;
        }
        for (uint8_t a = 0; a < in.argc; ++a) live[in.args[a]] = true;
    }
    return used;
}

const char* opName(Op op) {
    switch (op) {
        case Op::Const: return "const";
        case Op::CoordX: return "x";
        case Op::CoordY: return "y";
        case Op::CoordZ: return "z";
        case Op::Neg: return "neg";
        case Op::Add: return "add";
        case Op::Sub: return "sub";
        case Op::Mul: return "mul";
        case Op::Div: return "div";
        case Op::Pow: return "pow";
        case Op::RAnd: return "rand";
        case Op::ROr: return "ror";
        case Op::Call: return "call";
    }
    return "?";
}

}  // namespace rf::ir
