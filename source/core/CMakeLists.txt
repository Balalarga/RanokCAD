# rf_core — язык формул: лексер → парсер → семантика → IR (SSA), эталонный
# CPU-интерпретатор. Только стандартная библиотека C++20: ни GPU, ни окон, ни ОС —
# ядро должно собираться и в WebAssembly.

add_library(rf_core
    src/diagnostics.cpp
    src/lexer.cpp
    src/parser.cpp
    src/builtins.cpp
    src/sema.cpp
    src/ir.cpp
    src/eval.cpp
    src/compiler.cpp)
target_include_directories(rf_core PUBLIC include)
target_link_libraries(rf_core PRIVATE rf_warnings)
