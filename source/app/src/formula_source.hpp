#pragma once
// Источник формулы: файл, за которым приложение следит, или строка из командной строки.
// Сохранили файл в любом редакторе — картинка обновилась, перекомпиляции программы нет.

#include <filesystem>
#include <optional>
#include <string>

namespace rf::app {

class FormulaSource {
public:
    static FormulaSource fromFile(std::filesystem::path path);
    static FormulaSource fromText(std::string text);

    // Новый текст, если он изменился с прошлого вызова (первый вызов всегда даёт текст).
    std::optional<std::string> poll();
    void forceReload() { forced_ = true; }

    std::string displayName() const;
    const std::string& lastError() const { return error_; }

private:
    std::filesystem::path path_;
    std::string text_;
    bool isFile_ = false;
    bool delivered_ = false;
    bool forced_ = false;
    std::filesystem::file_time_type mtime_{};
    std::string error_;
};

}  // namespace rf::app
