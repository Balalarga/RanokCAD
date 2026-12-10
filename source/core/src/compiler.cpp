#include "rf/compiler.hpp"

#include <string>

#include "rf/lexer.hpp"
#include "rf/parser.hpp"
#include "rf/sema.hpp"

namespace rf {

CompileResult compile(std::string_view source, const Limits& limits) {
    CompileResult result;
    Diagnostics& diags = result.diagnostics;

    if (source.size() > limits.maxSourceBytes) {
        diags.error({}, "формула слишком длинная: " + std::to_string(source.size()) + " байт, максимум " +
                            std::to_string(limits.maxSourceBytes));
        return result;
    }

    auto tokens = tokenize(source, diags);
    if (diags.hasErrors()) return result;  // после лексических ошибок разбор только запутает

    auto program = parse(tokens, limits, diags);
    if (!program) return result;

    if (!analyze(*program, limits, diags)) return result;

    result.function = ir::lower(*program, limits, diags);
    return result;
}

}  // namespace rf
