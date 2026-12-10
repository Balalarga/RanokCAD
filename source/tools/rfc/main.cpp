// rfc — консольный компилятор формул.
//
//   rfc -e "(4 - x^2 - y^2 - z^2) & !(1 - x^2 - y^2)"   модуль ω на WGSL
//   rfc --full examples/ring.rf                         полный шейдер 3D-рендера
//   rfc --full --plane -e "1 - x^2 - y^2"               полный шейдер 2D-рендера (сечение)
//   rfc --ir -e "sin(x)*sin(x)"                         промежуточное представление
//   rfc --eval 1.5 0 0 -e "..."                         значение ω в точке (эталонный CPU)
//   rfc --list                                          генераторы в этой сборке

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "rf/compiler.hpp"
#include "rf/emitter.hpp"
#include "rf/eval.hpp"

namespace {

int usage() {
    std::cerr << "использование: rfc [--target ID] [--full [--plane] | --ir | --eval X Y Z] (-e ФОРМУЛА | ФАЙЛ)\n"
                 "               rfc --list\n";
    return 2;
}

void printIr(const rf::ir::Function& fn) {
    for (size_t i = 0; i < fn.code.size(); ++i) {
        const auto& in = fn.code[i];
        std::cout << "t" << i << " = ";
        if (in.op == rf::ir::Op::Const) std::cout << in.value;
        else if (in.op == rf::ir::Op::Call) std::cout << rf::builtinInfo(in.fn).name;
        else std::cout << rf::ir::opName(in.op);
        for (uint8_t k = 0; k < in.argc; ++k) std::cout << (k ? ", t" : " t") << in.args[k];
        std::cout << "\n";
    }
    std::cout << "result = t" << fn.result << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string target = "wgsl";
    std::string source;
    bool haveSource = false;
    enum class Mode { Module, Full, Ir, Eval } mode = Mode::Module;
    float px = 0, py = 0, pz = 0;
    bool plane = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--list") {
            for (auto id : rf::availableEmitters()) {
                auto e = rf::createEmitter(id);
                std::cout << id << "\t" << e->language() << "\n";
            }
            return 0;
        } else if (arg == "--target" && i + 1 < argc) {
            target = argv[++i];
        } else if (arg == "--full") {
            mode = Mode::Full;
        } else if (arg == "--plane") {
            plane = true;
        } else if (arg == "--ir") {
            mode = Mode::Ir;
        } else if (arg == "--eval" && i + 3 < argc) {
            mode = Mode::Eval;
            px = std::strtof(argv[++i], nullptr);
            py = std::strtof(argv[++i], nullptr);
            pz = std::strtof(argv[++i], nullptr);
        } else if (arg == "-e" && i + 1 < argc) {
            source = argv[++i];
            haveSource = true;
        } else if (!arg.empty() && arg[0] != '-' && !haveSource) {
            std::ifstream f(arg, std::ios::binary);
            if (!f) {
                std::cerr << "не удалось открыть файл: " << arg << "\n";
                return 1;
            }
            std::stringstream ss;
            ss << f.rdbuf();
            source = ss.str();
            haveSource = true;
        } else {
            return usage();
        }
    }
    if (!haveSource) return usage();

    rf::CompileResult result = rf::compile(source);
    for (const auto& d : result.diagnostics.all()) std::cerr << rf::formatDiagnostic(d, source) << "\n";
    if (!result.ok()) return 1;

    switch (mode) {
        case Mode::Ir:
            printIr(*result.function);
            return 0;
        case Mode::Eval:
            std::cout << rf::evaluate(*result.function, px, py, pz) << "\n";
            return 0;
        case Mode::Module:
        case Mode::Full: {
            auto emitter = rf::createEmitter(target);
            if (!emitter) {
                std::cerr << "генератор '" << target << "' не включён в эту сборку (см. rfc --list)\n";
                return 1;
            }
            std::string module = emitter->emitModule(*result.function, {});
            if (mode == Mode::Full)
                std::cout << (plane ? emitter->assemblePlaneShader(module) : emitter->assembleRenderShader(module));
            else
                std::cout << module;
            return 0;
        }
    }
    return 0;
}
