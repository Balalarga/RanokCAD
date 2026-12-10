// Тесты ядра и генераторов. Без внешних фреймворков, чтобы не тянуть зависимости.

#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "rf/builtins.hpp"
#include "rf/compiler.hpp"
#include "rf/emitter.hpp"
#include "rf/eval.hpp"
#include "test_framework.hpp"

namespace {

float eval(const std::string& src, float x, float y = 0, float z = 0) {
    auto r = rf::compile(src);
    if (!r.ok()) {
        for (const auto& d : r.diagnostics.all()) std::cerr << "  " << rf::formatDiagnostic(d, src) << "\n";
        return NAN;
    }
    return rf::evaluate(*r.function, x, y, z);
}

bool hasError(const std::string& src, const std::string& fragment) {
    auto r = rf::compile(src);
    for (const auto& d : r.diagnostics.all())
        if (d.severity == rf::Severity::Error && d.message.find(fragment) != std::string::npos) return true;
    return false;
}

bool hasWarning(const std::string& src, const std::string& fragment) {
    auto r = rf::compile(src);
    for (const auto& d : r.diagnostics.all())
        if (d.severity == rf::Severity::Warning && d.message.find(fragment) != std::string::npos) return true;
    return false;
}

bool near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }

// ---- Таблица встроенных функций ------------------------------------------------

TEST(builtin_table_matches_enum) {
    auto bs = rf::builtins();
    for (size_t i = 0; i < bs.size(); ++i) CHECK(static_cast<size_t>(bs[i].id) == i);
}

// ---- Лексер ------------------------------------------------------------------------

TEST(number_formats) {
    CHECK(near(eval("1.", 0), 1.0f));
    CHECK(near(eval(".5", 0), 0.5f));
    CHECK(near(eval("1e3", 0), 1000.0f));
    CHECK(near(eval("2.5E-1", 0), 0.25f));
    CHECK(hasError("1.2.3", "некорректная запись числа"));
    CHECK(hasError("2x", "Умножение пишется явно"));
    CHECK(hasError("1e", "показатель"));
}

TEST(rejects_non_ascii) {
    CHECK(hasError("x × y", "вне ASCII"));
    CHECK(hasError("x $ y", "недопустимый символ '$'"));
}

TEST(comments_and_whitespace) {
    CHECK(near(eval("# комментарий\n  x + 1 # ещё\n", 2), 3.0f));
}

// ---- Синтаксис и приоритеты --------------------------------------------------------

TEST(precedence) {
    CHECK(near(eval("1 + 2 * 3", 0), 7.0f));
    CHECK(near(eval("-x^2", 3), -9.0f));          // -(x^2), а не (-x)^2
    CHECK(near(eval("2^3^2", 0), 512.0f));        // правоассоциативно
    CHECK(near(eval("2^-1", 0), 0.5f));
    CHECK(near(eval("(1 + 2) * 3", 0), 9.0f));
}

TEST(syntax_errors) {
    CHECK(hasError("", "пустая формула"));
    CHECK(hasError("(x + 1", "не закрыта скобка"));
    CHECK(hasError("x +", "оборвано"));
    CHECK(hasError("x y", "лишний текст"));
    CHECK(hasError("let a = 1; a;", "лишняя ';'"));
    CHECK(hasError("let a = 1", "';'"));
}

TEST(nesting_limit_does_not_crash) {
    std::string deep(5000, '(');
    deep += "x" + std::string(5000, ')');
    CHECK(hasError(deep, "вложенность"));

    std::string longSum = "x";
    for (int i = 0; i < 3000; ++i) longSum += "+x";
    CHECK(hasError(longSum, "слишком длинное"));

    CHECK(hasError(std::string(70000, ' ') + "x", "слишком длинная"));
}

// ---- Имена и вызовы ------------------------------------------------------------------

TEST(name_resolution) {
    CHECK(hasError("sinn(x)", "Возможно, имелось в виду 'sin'"));
    CHECK(hasError("xx + 1", "Возможно, имелось в виду 'x'"));
    CHECK(hasError("x(y + 1)", "не функция"));
    CHECK(hasError("sin + 1", "нужны аргументы"));
    CHECK(hasError("atan2(x)", "принимает аргументов: 2"));
    CHECK(hasError("let x = 1; x", "координата"));
    CHECK(hasError("let sin = 1; sin", "встроенная функция"));
    CHECK(hasError("let a = 1; let a = 2; a", "уже объявлена"));
    CHECK(hasError("let a = a + 1; a", "до своего объявления"));
    CHECK(hasWarning("let r = 1; x", "не используется"));
}

TEST(number_range) {
    CHECK(hasError("1e39", "вне диапазона"));
    CHECK(hasError("1e400", "вне диапазона"));
    CHECK(hasWarning("1e-40", "превратиться в 0"));
    CHECK(hasWarning("1e-400", "нулём"));
}

TEST(lets) {
    CHECK(near(eval("let r = sqrt(x^2 + y^2); 2 - r", 3, 4), -3.0f));
    CHECK(near(eval("let a = x; let b = a * 2; b + a", 1), 3.0f));
}

// ---- Семантика ----------------------------------------------------------------------

TEST(r_functions_follow_sign_logic) {
    // Знак R-конъюнкции и R-дизъюнкции совпадает с логикой "И"/"ИЛИ" над знаками.
    const float vals[] = {-2.0f, -0.5f, 0.5f, 2.0f};
    for (float a : vals)
        for (float b : vals) {
            CHECK((eval("x & y", a, b) > 0) == (a > 0 && b > 0));
            CHECK((eval("x | y", a, b) > 0) == (a > 0 || b > 0));
        }
    CHECK(near(eval("!x", 2), -2.0f));
}

TEST(ring_example) {
    const char* ring = "(4 - x^2 - y^2) & !(1 - x^2 - y^2)";  // кольцо 1 < r < 2
    CHECK(eval(ring, 1.5f, 0) > 0);
    CHECK(eval(ring, 0.5f, 0) < 0);
    CHECK(eval(ring, 3.0f, 0) < 0);
}

TEST(mod_is_floored) {
    CHECK(near(eval("mod(x, 3)", -1), 2.0f));
    CHECK(near(eval("mod(x, -3)", 1), -2.0f));
}

TEST(clamp_with_inverted_bounds) {
    CHECK(near(eval("clamp(x, 2, 1)", 0), 1.0f));  // по определению = hi
}

TEST(integer_power_of_negative_base) {
    CHECK(near(eval("x^2", -2), 4.0f));
    CHECK(near(eval("pow(x, 3)", -2), -8.0f));
    CHECK(near(eval("x^-2", -2), 0.25f));
    CHECK(near(eval("x^0", -5), 1.0f));
    auto r = rf::compile("x^2 + y^7");
    CHECK(r.ok());
    for (const auto& in : r.function->code) CHECK(in.op != rf::ir::Op::Pow);
}

TEST(common_subexpressions_are_shared) {
    auto r = rf::compile("sin(x) * sin(x) + y*x + x*y");
    CHECK(r.ok());
    int sins = 0, muls = 0;
    for (const auto& in : r.function->code) {
        if (in.op == rf::ir::Op::Call && in.fn == rf::Builtin::Sin) ++sins;
        if (in.op == rf::ir::Op::Mul) ++muls;
    }
    CHECK(sins == 1);
    CHECK(muls == 2);  // sin*sin и x*y (y*x совпало с x*y)
}

TEST(unused_lets_produce_no_code) {
    auto r = rf::compile("let unused = sin(z); x");
    CHECK(r.ok());
    CHECK(r.function->code.size() == 1);
}

// ---- Генераторы ---------------------------------------------------------------------

#ifdef RF_HAS_WGSL_EMITTER
TEST(wgsl_module_shape) {
    auto e = rf::createEmitter("wgsl");
    CHECK(e != nullptr);
    auto r = rf::compile("mod(x, 2) & y");
    CHECK(r.ok());
    std::string m = e->emitModule(*r.function, {});
    CHECK(m.find("fn rf_omega(p: vec3<f32>) -> f32 {") != std::string::npos);
    CHECK(m.find("fn rf_mod(") != std::string::npos);
    CHECK(m.find("fn rf_and(") != std::string::npos);
    CHECK(m.find("fn rf_or(") == std::string::npos);    // не используется — не выводится
    CHECK(m.find("2.0") != std::string::npos);          // литерал с точкой, а не целое "2"
    CHECK(m.find(" % ") == std::string::npos);          // '%' в WGSL усекает к нулю — нельзя
}

TEST(wgsl_user_names_never_reach_shader) {
    auto e = rf::createEmitter("wgsl");
    auto r = rf::compile("let fragment_main = x; let u = y; fragment_main + u");
    CHECK(r.ok());
    std::string m = e->emitModule(*r.function, {});
    CHECK(m.find("fragment_main") == std::string::npos);
}

TEST(wgsl_full_shader_assembled) {
    auto e = rf::createEmitter("wgsl");
    auto r = rf::compile("1 - x^2 - y^2 - z^2");
    std::string s = e->assembleRenderShader(e->emitModule(*r.function, {}));
    CHECK(s.find("RF_OMEGA_MODULE_PLACEHOLDER") == std::string::npos);
    CHECK(s.find("@fragment") != std::string::npos);
    CHECK(s.find("fn rf_omega(") < s.find("fn fs_main("));
}
#endif

TEST(used_coordinates_follow_the_result) {
    auto used = [](const char* src) {
        auto r = rf::compile(src);
        return r.ok() ? rf::ir::usedCoordinates(*r.function) : std::array<bool, 3>{true, true, true};
    };
    CHECK((used("1 - x^2 - y^2") == std::array<bool, 3>{true, true, false}));
    CHECK((used("let a = z; 1 - x^2") == std::array<bool, 3>{true, false, false}));  // a не используется
    CHECK((used("x + 0*z") == std::array<bool, 3>{true, false, true}));            // 0*z не упрощается
    CHECK((used("sin(z) & y") == std::array<bool, 3>{false, true, true}));
    CHECK((used("-1") == std::array<bool, 3>{false, false, false}));
}

#if RF_HAS_WGSL_EMITTER
TEST(wgsl_plane_shader_assembled) {
    auto e = rf::createEmitter("wgsl");
    auto r = rf::compile("1 - x^2 - y^2");
    std::string m = e->emitModule(*r.function, {});
    std::string plane = e->assemblePlaneShader(m);
    std::string space = e->assembleRenderShader(m);
    CHECK(plane.find("fn rf_omega(") < plane.find("fn fs_main("));
    CHECK(plane.find("rf_plane_color") != std::string::npos);
    CHECK(plane.find("rf_find_peak_crossing") == std::string::npos);  // 3D-тело не подмешано
    // Uniforms — одна и та же структура в обоих шейдерах (инвариант раскладки).
    auto uniforms = [](const std::string& s) {
        auto a = s.find("struct Uniforms");
        return a == std::string::npos ? std::string() : s.substr(a, s.find("};", a) - a);
    };
    CHECK(!uniforms(plane).empty());
    CHECK(uniforms(plane) == uniforms(space));
}
#endif

TEST(registry_reports_build_configuration) {
    auto ids = rf::availableEmitters();
    for (auto id : ids) CHECK(rf::createEmitter(id) != nullptr);
    CHECK(rf::createEmitter("no-such-language") == nullptr);
}

}  // namespace

int main(int argc, char** argv) { return rf::test::runAll(argc > 1 ? argv[1] : ""); }
