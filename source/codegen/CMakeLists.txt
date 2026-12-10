# Генераторы кода: IR → текст на шейдерном языке.
#
#   rf_codegen_api  интерфейс rf::Emitter (только заголовок)
#   rf_codegen      реестр генераторов: какие есть в сборке, решают опции RF_EMITTER_*
#
# Каждый генератор — своя библиотека в подкаталоге. Реестр перечисляет их явно
# (саморегистрация через статические объекты ломается при статической линковке).

add_library(rf_codegen_api INTERFACE)
target_include_directories(rf_codegen_api INTERFACE include)
target_link_libraries(rf_codegen_api INTERFACE rf_core)

add_library(rf_codegen src/registry.cpp)
target_link_libraries(rf_codegen PUBLIC rf_codegen_api PRIVATE rf_warnings)

if(RF_EMITTER_WGSL)
    add_subdirectory(wgsl)
    target_link_libraries(rf_codegen PRIVATE rf_emit_wgsl)
    target_compile_definitions(rf_codegen PRIVATE RF_HAS_WGSL_EMITTER=1)
endif()
