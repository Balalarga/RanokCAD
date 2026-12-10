#include "rf/sema.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <vector>

#include "rf/builtins.hpp"

namespace rf {

namespace {

size_t editDistance(std::string_view a, std::string_view b) {
    std::vector<size_t> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) prev[j] = j;
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = i;
        for (size_t j = 1; j <= b.size(); ++j) {
            size_t sub = prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, sub});
        }
        std::swap(prev, cur);
    }
    return prev[b.size()];
}

std::string suggestion(std::string_view name, const std::vector<std::string_view>& candidates) {
    std::string_view best;
    size_t bestDist = 3;  // предлагаем, только если отличие не больше двух символов
    for (auto c : candidates) {
        size_t d = editDistance(name, c);
        if (d < bestDist) {
            bestDist = d;
            best = c;
        }
    }
    return best.empty() ? std::string() : " Возможно, имелось в виду '" + std::string(best) + "'?";
}

int constantIndex(std::string_view name) {
    auto cs = constants();
    for (size_t i = 0; i < cs.size(); ++i)
        if (cs[i].name == name) return static_cast<int>(i);
    return -1;
}

class Analyzer {
public:
    // Глубина рекурсии в visit() уже ограничена парсером (Limits::maxNestingDepth).
    Analyzer(Program& prog, Diagnostics& diags) : prog_(prog), diags_(diags) {}

    void run() {
        for (size_t i = 0; i < prog_.lets.size(); ++i) {
            LetStmt& let = prog_.lets[i];
            visit(*let.value);  // let видит только объявленные раньше переменные
            checkLetName(let, i);
            visible_ = i + 1;
        }
        visit(*prog_.result);
        for (const auto& let : prog_.lets)
            if (!let.used) diags_.warning(let.nameLoc, "переменная '" + let.name + "' объявлена, но не используется");
    }

private:
    Program& prog_;
    Diagnostics& diags_;
    size_t visible_ = 0;  // сколько let-переменных уже объявлено

    int findLet(std::string_view name, size_t upTo) const {
        for (size_t i = upTo; i-- > 0;)
            if (prog_.lets[i].name == name) return static_cast<int>(i);
        return -1;
    }

    void checkLetName(const LetStmt& let, size_t index) {
        const std::string& n = let.name;
        if (coordIndex(n) >= 0)
            diags_.error(let.nameLoc, "'" + n + "' — координата, её нельзя переопределить");
        else if (constantIndex(n) >= 0)
            diags_.error(let.nameLoc, "'" + n + "' — встроенная константа, выберите другое имя");
        else if (findBuiltin(n))
            diags_.error(let.nameLoc, "'" + n + "' — встроенная функция, выберите другое имя");
        else if (findLet(n, index) >= 0)
            diags_.error(let.nameLoc, "переменная '" + n + "' уже объявлена выше");
    }

    std::vector<std::string_view> visibleNames() const {
        std::vector<std::string_view> names = {"x", "y", "z"};
        for (const auto& c : constants()) names.push_back(c.name);
        for (size_t i = 0; i < visible_; ++i) names.push_back(prog_.lets[i].name);
        return names;
    }

    void visit(Expr& e) {
        for (auto& a : e.args) visit(*a);
        switch (e.kind) {
            case Expr::Kind::Number: checkNumber(e); break;
            case Expr::Kind::Name: resolveName(e); break;
            case Expr::Kind::Call: resolveCall(e); break;
            case Expr::Kind::Unary:
            case Expr::Kind::Binary: break;
        }
    }

    void checkNumber(const Expr& e) {
        double v = std::fabs(e.number);
        if (!std::isfinite(e.number) || v > FLT_MAX)
            diags_.error(e.loc, "число вне диапазона 32-битного float (максимум около 3.4e38)");
        else if (v != 0.0 && v < FLT_MIN)
            diags_.warning(e.loc, "число меньше 1.2e-38: на GPU оно может превратиться в 0");
    }

    void resolveName(Expr& e) {
        e.loc.length = static_cast<uint32_t>(e.name.size());
        if (int c = coordIndex(e.name); c >= 0) {
            e.ref = NameRef::Coord;
            e.refIndex = c;
            return;
        }
        if (int c = constantIndex(e.name); c >= 0) {
            e.ref = NameRef::Constant;
            e.refIndex = c;
            return;
        }
        if (int l = findLet(e.name, visible_); l >= 0) {
            e.ref = NameRef::Let;
            e.refIndex = l;
            prog_.lets[l].used = true;
            return;
        }
        if (findBuiltin(e.name)) {
            diags_.error(e.loc, "'" + e.name + "' — функция, ей нужны аргументы в скобках: " + e.name + "(...)");
            return;
        }
        if (findLet(e.name, prog_.lets.size()) >= 0) {
            diags_.error(e.loc, "переменная '" + e.name + "' используется до своего объявления");
            return;
        }
        diags_.error(e.loc, "неизвестное имя '" + e.name + "'." + suggestion(e.name, visibleNames()));
    }

    void resolveCall(Expr& e) {
        SourceLoc nameLoc = e.loc;
        nameLoc.length = static_cast<uint32_t>(e.name.size());
        const BuiltinInfo* b = findBuiltin(e.name);
        if (!b) {
            bool isValue = coordIndex(e.name) >= 0 || constantIndex(e.name) >= 0 ||
                           findLet(e.name, visible_) >= 0;
            if (isValue) {
                diags_.error(nameLoc, "'" + e.name + "' — не функция. Умножение пишется явно: " + e.name + "*(...)");
            } else {
                std::vector<std::string_view> names;
                for (const auto& bi : builtins()) names.push_back(bi.name);
                diags_.error(nameLoc, "неизвестная функция '" + e.name + "'." + suggestion(e.name, names));
            }
            return;
        }
        if (static_cast<int>(e.args.size()) != b->arity) {
            diags_.error(nameLoc, "функция '" + e.name + "' принимает аргументов: " + std::to_string(b->arity) +
                                      ", передано: " + std::to_string(e.args.size()) + " (" +
                                      std::string(b->semantics) + ")");
            return;
        }
        e.refIndex = static_cast<int>(b->id);
    }
};

}  // namespace

bool analyze(Program& program, const Limits& /*limits*/, Diagnostics& diags) {
    size_t before = diags.errorCount();
    Analyzer(program, diags).run();
    return diags.errorCount() == before;
}

}  // namespace rf
