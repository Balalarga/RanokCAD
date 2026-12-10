#pragma once
// Лексер языка формул. Принимает только ASCII; комментарии начинаются с '#'.

#include <string_view>
#include <vector>

#include "rf/diagnostics.hpp"

namespace rf {

enum class TokenKind {
    Number, Ident, KwLet,
    Plus, Minus, Star, Slash, Caret,
    Amp, Pipe, Bang,
    LParen, RParen, Comma, Assign, Semicolon,
    End,
};

struct Token {
    TokenKind kind;
    SourceLoc loc;
    std::string_view text;  // указывает в исходный текст
    double number = 0.0;    // для Number
};

// Возвращает поток токенов, всегда заканчивающийся End.
// Ошибки (недопустимые символы, кривые числа) пишутся в diags.
std::vector<Token> tokenize(std::string_view source, Diagnostics& diags);

std::string_view tokenKindName(TokenKind kind);

}  // namespace rf
