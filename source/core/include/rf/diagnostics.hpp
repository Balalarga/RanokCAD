#pragma once
// Диагностика: ошибки и предупреждения с привязкой к позиции в исходном тексте.
// Сообщения адресованы пользователю, который пишет формулу, а не разработчику.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rf {

struct SourceLoc {
    uint32_t offset = 0;  // смещение в байтах от начала текста
    uint32_t line = 1;    // с единицы
    uint32_t column = 1;  // с единицы, в байтах (вне ASCII лексер выдаёт ошибку)
    uint32_t length = 0;  // длина фрагмента для подчёркивания
};

enum class Severity { Error, Warning };

struct Diagnostic {
    Severity severity;
    SourceLoc loc;
    std::string message;
};

class Diagnostics {
public:
    void error(SourceLoc loc, std::string message);
    void warning(SourceLoc loc, std::string message);

    bool hasErrors() const { return errorCount_ > 0; }
    size_t errorCount() const { return errorCount_; }
    const std::vector<Diagnostic>& all() const { return items_; }

private:
    std::vector<Diagnostic> items_;
    size_t errorCount_ = 0;
};

// "3:14: ошибка: ..." плюс строка исходника и подчёркивание ^~~~
std::string formatDiagnostic(const Diagnostic& d, std::string_view source);

}  // namespace rf
