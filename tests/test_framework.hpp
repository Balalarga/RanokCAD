#pragma once
// Мини-фреймворк тестов: макросы TEST / CHECK и запуск всех зарегистрированных тестов.
// Без внешних зависимостей. Общий для тестов ядра (rf_tests) и GPU (rf_render_tests).

#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace rf::test {

inline int g_failed = 0;
inline int g_checks = 0;

struct Test {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Test>& registry() {
    static std::vector<Test> tests;
    return tests;
}

struct Register {
    Register(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

// Запускает тесты, имя которых содержит filter (пустой — все). Код возврата для main.
inline int runAll(const std::string& filter = {}) {
    int run = 0;
    for (const auto& t : registry()) {
        if (!filter.empty() && std::string(t.name).find(filter) == std::string::npos) continue;
        ++run;
        int before = g_failed;
        t.fn();
        std::cout << (g_failed == before ? "  ok    " : "  FAIL  ") << t.name << "\n";
    }
    std::cout << "\nтестов: " << run << ", проверок: " << g_checks << ", провалено: " << g_failed << "\n";
    return g_failed == 0 && run > 0 ? 0 : 1;
}

}  // namespace rf::test

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        ++::rf::test::g_checks;                                                           \
        if (!(cond)) {                                                                    \
            ++::rf::test::g_failed;                                                       \
            std::cerr << "  ПРОВАЛ " << __FILE__ << ":" << __LINE__ << ": " #cond "\n"; \
        }                                                                                 \
    } while (0)

#define TEST(name)                                         \
    static void name();                                    \
    static ::rf::test::Register reg_##name(#name, name);   \
    static void name()
