# rfc — консольный компилятор формул: модуль ω, полный шейдер (3D или 2D), IR,
# значение в точке по эталонному интерпретатору. GPU не нужен.

add_executable(rfc main.cpp)
target_link_libraries(rfc PRIVATE rf_codegen rf_warnings)
