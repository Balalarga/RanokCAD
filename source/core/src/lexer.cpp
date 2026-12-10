#include "rf/lexer.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

namespace rf {

namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isIdentStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isIdentChar(char c) { return isIdentStart(c) || isDigit(c); }

class Lexer {
public:
    Lexer(std::string_view src, Diagnostics& diags) : src_(src), diags_(diags) {}

    std::vector<Token> run() {
        std::vector<Token> tokens;
        for (;;) {
            skipSpaceAndComments();
            if (pos_ >= src_.size()) {
                tokens.push_back({TokenKind::End, here(0), {}, 0.0});
                return tokens;
            }
            if (auto tok = next()) tokens.push_back(*tok);
        }
    }

private:
    std::string_view src_;
    Diagnostics& diags_;
    size_t pos_ = 0;
    uint32_t line_ = 1;
    size_t lineStart_ = 0;

    SourceLoc here(size_t length) const {
        return {static_cast<uint32_t>(pos_), line_, static_cast<uint32_t>(pos_ - lineStart_ + 1),
                static_cast<uint32_t>(length)};
    }

    void skipSpaceAndComments() {
        while (pos_ < src_.size()) {
            char c = src_[pos_];
            if (c == '\n') {
                ++pos_;
                ++line_;
                lineStart_ = pos_;
            } else if (c == ' ' || c == '\t' || c == '\r') {
                ++pos_;
            } else if (c == '#') {
                while (pos_ < src_.size() && src_[pos_] != '\n') ++pos_;
            } else {
                break;
            }
        }
    }

    Token make(TokenKind kind, size_t length) {
        Token t{kind, here(length), src_.substr(pos_, length), 0.0};
        pos_ += length;
        return t;
    }

    std::optional<Token> next() {
        char c = src_[pos_];
        if (isDigit(c) || (c == '.' && pos_ + 1 < src_.size() && isDigit(src_[pos_ + 1])))
            return number();
        if (isIdentStart(c)) {
            size_t end = pos_;
            while (end < src_.size() && isIdentChar(src_[end])) ++end;
            auto tok = make(TokenKind::Ident, end - pos_);
            if (tok.text == "let") tok.kind = TokenKind::KwLet;
            return tok;
        }
        switch (c) {
            case '+': return make(TokenKind::Plus, 1);
            case '-': return make(TokenKind::Minus, 1);
            case '*': return make(TokenKind::Star, 1);
            case '/': return make(TokenKind::Slash, 1);
            case '^': return make(TokenKind::Caret, 1);
            case '&': return make(TokenKind::Amp, 1);
            case '|': return make(TokenKind::Pipe, 1);
            case '!': return make(TokenKind::Bang, 1);
            case '(': return make(TokenKind::LParen, 1);
            case ')': return make(TokenKind::RParen, 1);
            case ',': return make(TokenKind::Comma, 1);
            case '=': return make(TokenKind::Assign, 1);
            case ';': return make(TokenKind::Semicolon, 1);
            default: break;
        }

        // Недопустимый символ. Для UTF-8 пропускаем всю последовательность целиком,
        // чтобы выдать одну ошибку на символ, а не на каждый байт.
        size_t len = 1;
        auto uc = static_cast<unsigned char>(c);
        if (uc >= 0xC0) {
            while (pos_ + len < src_.size() && (static_cast<unsigned char>(src_[pos_ + len]) & 0xC0) == 0x80)
                ++len;
            diags_.error(here(1), "недопустимый символ (вне ASCII). Используйте латиницу, цифры и операторы + - * / ^ & | !");
        } else {
            char buf[64];
            std::snprintf(buf, sizeof buf, "недопустимый символ '%c'", (uc >= 32 && uc < 127) ? c : '?');
            diags_.error(here(1), buf);
        }
        pos_ += len;
        return std::nullopt;
    }

    std::optional<Token> number() {
        size_t start = pos_;
        size_t end = pos_;
        while (end < src_.size() && isDigit(src_[end])) ++end;
        if (end < src_.size() && src_[end] == '.') {
            ++end;
            while (end < src_.size() && isDigit(src_[end])) ++end;
        }
        if (end < src_.size() && (src_[end] == 'e' || src_[end] == 'E')) {
            size_t e = end + 1;
            if (e < src_.size() && (src_[e] == '+' || src_[e] == '-')) ++e;
            if (e < src_.size() && isDigit(src_[e])) {
                while (e < src_.size() && isDigit(src_[e])) ++e;
                end = e;
            } else {
                pos_ = start;
                auto loc = here(e - start);
                pos_ = e;
                diags_.error(loc, "после 'e' в числе ожидается показатель степени, например 1e-3");
                return std::nullopt;
            }
        }
        // "1.2.3", "2x", "3e5e" — склеенные куски почти всегда опечатка.
        size_t junk = end;
        while (junk < src_.size() && (isIdentChar(src_[junk]) || src_[junk] == '.')) ++junk;
        if (junk != end) {
            auto loc = here(junk - start);
            pos_ = junk;
            diags_.error(loc, "некорректная запись числа. Умножение пишется явно: 2*x, а не 2x");
            return std::nullopt;
        }

        // from_chars не зависит от локали (в отличие от strtod с запятой в ru_RU).
        double value = 0.0;
        std::string_view text = src_.substr(start, end - start);
        // from_chars не принимает "1." — добавим ноль во временный буфер.
        std::string tmp(text);
        if (!tmp.empty() && tmp.back() == '.') tmp += '0';
        auto [ptr, ec] = std::from_chars(tmp.data(), tmp.data() + tmp.size(), value);
        Token t{TokenKind::Number, here(end - start), text, value};
        pos_ = end;
        if (ec == std::errc::result_out_of_range) {
            // Знак '-' в записи числа возможен только в показателе степени,
            // значит это исчезающе малое число; иначе — переполнение.
            if (tmp.find('-') != std::string::npos) {
                t.number = 0.0;
                diags_.warning(t.loc, "число слишком мало и будет считаться нулём");
            } else {
                t.number = HUGE_VAL;  // диапазон проверит семантический анализ
            }
        } else if (ec != std::errc() || ptr != tmp.data() + tmp.size()) {
            diags_.error(t.loc, "не удалось разобрать число");
            return std::nullopt;
        }
        return t;
    }
};

}  // namespace

std::vector<Token> tokenize(std::string_view source, Diagnostics& diags) {
    return Lexer(source, diags).run();
}

std::string_view tokenKindName(TokenKind kind) {
    switch (kind) {
        case TokenKind::Number: return "число";
        case TokenKind::Ident: return "имя";
        case TokenKind::KwLet: return "'let'";
        case TokenKind::Plus: return "'+'";
        case TokenKind::Minus: return "'-'";
        case TokenKind::Star: return "'*'";
        case TokenKind::Slash: return "'/'";
        case TokenKind::Caret: return "'^'";
        case TokenKind::Amp: return "'&'";
        case TokenKind::Pipe: return "'|'";
        case TokenKind::Bang: return "'!'";
        case TokenKind::LParen: return "'('";
        case TokenKind::RParen: return "')'";
        case TokenKind::Comma: return "','";
        case TokenKind::Assign: return "'='";
        case TokenKind::Semicolon: return "';'";
        case TokenKind::End: return "конец текста";
    }
    return "?";
}

}  // namespace rf
