#pragma once
// Синтаксическое дерево программы:
//   let r = sqrt(x^2 + y^2);
//   (2 - r) & !(1 - r)
// Последнее выражение — значение ω(x, y, z). Соглашение Рвачёва: ω > 0 внутри тела.

#include <memory>
#include <string>
#include <vector>

#include "rf/diagnostics.hpp"

namespace rf {

enum class UnaryOp { Neg, RNot };
enum class BinaryOp { Add, Sub, Mul, Div, Pow, RAnd, ROr };

// К чему относится имя после семантического анализа.
enum class NameRef { Unresolved, Coord, Constant, Let };

struct Expr {
    enum class Kind { Number, Name, Call, Unary, Binary };

    Kind kind;
    SourceLoc loc;

    double number = 0.0;                     // Number
    std::string name;                        // Name, Call
    UnaryOp unaryOp = UnaryOp::Neg;          // Unary
    BinaryOp binaryOp = BinaryOp::Add;       // Binary
    std::vector<std::unique_ptr<Expr>> args; // Unary: 1, Binary: 2, Call: n

    // Заполняется семантическим анализом.
    NameRef ref = NameRef::Unresolved;
    int refIndex = -1;  // номер координаты / константы / let; для Call — номер встроенной функции
};

using ExprPtr = std::unique_ptr<Expr>;

struct LetStmt {
    std::string name;
    SourceLoc nameLoc;
    ExprPtr value;
    bool used = false;
};

struct Program {
    std::vector<LetStmt> lets;
    ExprPtr result;
};

}  // namespace rf
