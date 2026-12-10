#include "rf/parser.hpp"

#include <algorithm>
#include <string>
#include <unordered_map>

namespace rf {

namespace {

struct ParseError {};  // раскрутка стека до parse() после первой ошибки

class Parser {
public:
    Parser(std::span<const Token> tokens, const Limits& limits, Diagnostics& diags)
        : toks_(tokens), limits_(limits), diags_(diags) {}

    Program program() {
        Program prog;
        while (peek().kind == TokenKind::KwLet) {
            advance();
            const Token& name = expect(TokenKind::Ident, "после 'let' ожидается имя переменной");
            expect(TokenKind::Assign, "ожидается '=' после имени переменной");
            ExprPtr value = expr();
            expect(TokenKind::Semicolon, "объявление 'let' должно заканчиваться ';'");
            prog.lets.push_back({std::string(name.text), name.loc, std::move(value), false});
        }
        if (peek().kind == TokenKind::End) {
            fail(peek().loc, prog.lets.empty() ? "пустая формула: ожидается выражение ω(x, y, z)"
                                               : "после объявлений 'let' ожидается итоговое выражение");
        }
        prog.result = expr();
        if (peek().kind != TokenKind::End) {
            if (peek().kind == TokenKind::Semicolon)
                fail(peek().loc, "лишняя ';': итоговое выражение пишется без точки с запятой");
            fail(peek().loc, "лишний текст после выражения: " + std::string(tokenKindName(peek().kind)));
        }
        return prog;
    }

private:
    std::span<const Token> toks_;
    const Limits& limits_;
    Diagnostics& diags_;
    size_t pos_ = 0;
    int depth_ = 0;

    struct DepthGuard {
        Parser& p;
        explicit DepthGuard(Parser& parser, SourceLoc loc) : p(parser) {
            if (++p.depth_ > p.limits_.maxNestingDepth)
                p.fail(loc, "слишком глубокая вложенность выражения (больше " +
                                std::to_string(p.limits_.maxNestingDepth) + ")");
        }
        ~DepthGuard() { --p.depth_; }
    };

    const Token& peek() const { return toks_[pos_]; }
    const Token& advance() {
        const Token& t = toks_[pos_];
        if (t.kind != TokenKind::End) ++pos_;
        return t;
    }

    [[noreturn]] void fail(SourceLoc loc, std::string msg) {
        diags_.error(loc, std::move(msg));
        throw ParseError{};
    }

    const Token& expect(TokenKind kind, const char* message) {
        if (peek().kind != kind) {
            std::string msg = message;
            msg += ", а встретилось: ";
            msg += peek().kind == TokenKind::End ? std::string("конец текста") : "'" + std::string(peek().text) + "'";
            fail(peek().loc, msg);
        }
        return advance();
    }

    // Высота поддерева ограничена, чтобы последующие рекурсивные проходы
    // (семантика, построение IR, деструкторы) не переполнили стек даже на
    // длинных цепочках вида 1+1+1+...+1.
    int heightOf(const Expr& e) {
        int h = 0;
        for (const auto& a : e.args) h = std::max(h, heights_.at(a.get()));
        return h + 1;
    }
    std::unordered_map<const Expr*, int> heights_;

    ExprPtr finish(ExprPtr e) {
        int h = heightOf(*e);
        if (h > limits_.maxNestingDepth)
            fail(e->loc, "выражение слишком длинное или глубоко вложенное (глубина больше " +
                             std::to_string(limits_.maxNestingDepth) + ")");
        heights_[e.get()] = h;
        return e;
    }

    ExprPtr binary(BinaryOp op, SourceLoc loc, ExprPtr lhs, ExprPtr rhs) {
        auto e = std::make_unique<Expr>();
        e->kind = Expr::Kind::Binary;
        e->binaryOp = op;
        e->loc = loc;
        e->args.push_back(std::move(lhs));
        e->args.push_back(std::move(rhs));
        return finish(std::move(e));
    }

    ExprPtr expr() {
        DepthGuard g(*this, peek().loc);
        ExprPtr lhs = andExpr();
        while (peek().kind == TokenKind::Pipe) {
            SourceLoc loc = advance().loc;
            lhs = binary(BinaryOp::ROr, loc, std::move(lhs), andExpr());
        }
        return lhs;
    }

    ExprPtr andExpr() {
        ExprPtr lhs = addExpr();
        while (peek().kind == TokenKind::Amp) {
            SourceLoc loc = advance().loc;
            lhs = binary(BinaryOp::RAnd, loc, std::move(lhs), addExpr());
        }
        return lhs;
    }

    ExprPtr addExpr() {
        ExprPtr lhs = mulExpr();
        for (;;) {
            TokenKind k = peek().kind;
            if (k != TokenKind::Plus && k != TokenKind::Minus) return lhs;
            SourceLoc loc = advance().loc;
            lhs = binary(k == TokenKind::Plus ? BinaryOp::Add : BinaryOp::Sub, loc, std::move(lhs), mulExpr());
        }
    }

    ExprPtr mulExpr() {
        ExprPtr lhs = unary();
        for (;;) {
            TokenKind k = peek().kind;
            if (k != TokenKind::Star && k != TokenKind::Slash) return lhs;
            SourceLoc loc = advance().loc;
            lhs = binary(k == TokenKind::Star ? BinaryOp::Mul : BinaryOp::Div, loc, std::move(lhs), unary());
        }
    }

    ExprPtr unary() {
        DepthGuard g(*this, peek().loc);
        TokenKind k = peek().kind;
        if (k == TokenKind::Plus) {
            advance();
            return unary();
        }
        if (k == TokenKind::Minus || k == TokenKind::Bang) {
            SourceLoc loc = advance().loc;
            auto e = std::make_unique<Expr>();
            e->kind = Expr::Kind::Unary;
            e->unaryOp = k == TokenKind::Minus ? UnaryOp::Neg : UnaryOp::RNot;
            e->loc = loc;
            e->args.push_back(unary());
            return finish(std::move(e));
        }
        return power();
    }

    ExprPtr power() {
        ExprPtr base = primary();
        if (peek().kind == TokenKind::Caret) {
            SourceLoc loc = advance().loc;
            return binary(BinaryOp::Pow, loc, std::move(base), unary());
        }
        return base;
    }

    ExprPtr primary() {
        const Token& t = peek();
        switch (t.kind) {
            case TokenKind::Number: {
                advance();
                auto e = std::make_unique<Expr>();
                e->kind = Expr::Kind::Number;
                e->loc = t.loc;
                e->number = t.number;
                return finish(std::move(e));
            }
            case TokenKind::Ident: {
                advance();
                auto e = std::make_unique<Expr>();
                e->loc = t.loc;
                e->name = std::string(t.text);
                if (peek().kind == TokenKind::LParen) {
                    advance();
                    e->kind = Expr::Kind::Call;
                    if (peek().kind != TokenKind::RParen) {
                        e->args.push_back(expr());
                        while (peek().kind == TokenKind::Comma) {
                            advance();
                            e->args.push_back(expr());
                        }
                    }
                    expect(TokenKind::RParen, "ожидается ')' или ',' в вызове функции");
                } else {
                    e->kind = Expr::Kind::Name;
                }
                return finish(std::move(e));
            }
            case TokenKind::LParen: {
                advance();
                ExprPtr inner = expr();
                expect(TokenKind::RParen, "не закрыта скобка: ожидается ')'");
                return inner;
            }
            case TokenKind::End:
                fail(t.loc, "выражение оборвано: ожидается число, имя или '('");
            default:
                fail(t.loc, "ожидается число, имя или '(', а встретилось '" + std::string(t.text) + "'");
        }
    }
};

}  // namespace

std::optional<Program> parse(std::span<const Token> tokens, const Limits& limits, Diagnostics& diags) {
    try {
        return Parser(tokens, limits, diags).program();
    } catch (const ParseError&) {
        return std::nullopt;
    }
}

}  // namespace rf
