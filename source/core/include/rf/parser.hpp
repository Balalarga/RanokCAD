#pragma once
// Рекурсивный спуск. Грамматика (от низшего приоритета к высшему):
//
//   program := { 'let' IDENT '=' expr ';' } expr END
//   expr    := and { '|' and }                  R-дизъюнкция
//   and     := add { '&' add }                  R-конъюнкция
//   add     := mul { ('+' | '-') mul }
//   mul     := unary { ('*' | '/') unary }
//   unary   := ('-' | '+' | '!') unary | power  '!' — R-отрицание
//   power   := primary [ '^' unary ]            правоассоциативно: 2^3^2 = 2^9, -x^2 = -(x^2)
//   primary := NUMBER | IDENT | IDENT '(' [expr {',' expr}] ')' | '(' expr ')'

#include <optional>
#include <span>

#include "rf/ast.hpp"
#include "rf/lexer.hpp"
#include "rf/limits.hpp"

namespace rf {

// При синтаксической ошибке возвращает nullopt (первая ошибка останавливает разбор:
// восстановление после ошибок в формулах длиной в строку обычно только путает).
std::optional<Program> parse(std::span<const Token> tokens, const Limits& limits, Diagnostics& diags);

}  // namespace rf
