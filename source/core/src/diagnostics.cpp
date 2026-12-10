#include "rf/diagnostics.hpp"

#include <algorithm>

namespace rf {

void Diagnostics::error(SourceLoc loc, std::string message) {
    items_.push_back({Severity::Error, loc, std::move(message)});
    ++errorCount_;
}

void Diagnostics::warning(SourceLoc loc, std::string message) {
    items_.push_back({Severity::Warning, loc, std::move(message)});
}

std::string formatDiagnostic(const Diagnostic& d, std::string_view source) {
    std::string out;
    out += std::to_string(d.loc.line) + ":" + std::to_string(d.loc.column) + ": ";
    out += d.severity == Severity::Error ? "ошибка: " : "предупреждение: ";
    out += d.message;

    // Находим строку исходника, в которой произошла ошибка.
    size_t offset = std::min<size_t>(d.loc.offset, source.size());
    size_t lineStart = source.rfind('\n', offset == 0 ? 0 : offset - 1);
    lineStart = (lineStart == std::string_view::npos || offset == 0) ? 0 : lineStart + 1;
    if (offset > 0 && source[offset - 1] == '\n') lineStart = offset;
    size_t lineEnd = source.find('\n', offset);
    if (lineEnd == std::string_view::npos) lineEnd = source.size();

    std::string_view line = source.substr(lineStart, lineEnd - lineStart);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);

    out += "\n  ";
    out += line;
    out += "\n  ";
    out.append(offset - lineStart, ' ');
    out += '^';
    if (d.loc.length > 1) out.append(d.loc.length - 1, '~');
    return out;
}

}  // namespace rf
