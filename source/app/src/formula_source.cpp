#include "formula_source.hpp"

#include <fstream>
#include <sstream>

namespace rf::app {

FormulaSource FormulaSource::fromFile(std::filesystem::path path) {
    FormulaSource s;
    s.path_ = std::move(path);
    s.isFile_ = true;
    return s;
}

FormulaSource FormulaSource::fromText(std::string text) {
    FormulaSource s;
    s.text_ = std::move(text);
    return s;
}

std::optional<std::string> FormulaSource::poll() {
    if (!isFile_) {
        if (delivered_ && !forced_) return std::nullopt;
        delivered_ = true;
        forced_ = false;
        return text_;
    }

    std::error_code ec;
    auto mtime = std::filesystem::last_write_time(path_, ec);
    if (ec) {
        error_ = "файл недоступен: " + path_.string();
        return std::nullopt;
    }
    if (delivered_ && !forced_ && mtime == mtime_) return std::nullopt;

    std::ifstream f(path_, std::ios::binary);
    if (!f) {
        // Редакторы иногда пишут файл через удаление и переименование:
        // попробуем ещё раз на следующем опросе.
        return std::nullopt;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    mtime_ = mtime;
    delivered_ = true;
    forced_ = false;
    error_.clear();
    return ss.str();
}

std::string FormulaSource::displayName() const {
    return isFile_ ? path_.filename().string() : std::string("формула из командной строки");
}

}  // namespace rf::app
