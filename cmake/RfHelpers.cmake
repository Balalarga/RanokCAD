# Общее для всех библиотек проекта: строгие предупреждения и раскладка рантайма.

# Строгие предупреждения — только для нашего кода, не для зависимостей:
# цели проекта подключают rf_warnings как PRIVATE.
add_library(rf_warnings INTERFACE)
if(MSVC)  # MSVC и clang-cl: одинаковые ключи
    target_compile_options(rf_warnings INTERFACE /W4 /utf-8 /permissive-)
else()
    target_compile_options(rf_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

# Исполняемому файлу, который работает с GPU, нужна библиотека wgpu-native рядом
# с ним (цель webgpu из external/). На Linux и macOS она ищется по rpath.
function(rf_copy_wgpu_runtime target)
    if(NOT WIN32 AND NOT APPLE)
        set_target_properties(${target} PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")
    elseif(APPLE)
        set_target_properties(${target} PROPERTIES BUILD_RPATH "@executable_path" INSTALL_RPATH "@executable_path")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:webgpu> $<TARGET_FILE_DIR:${target}>)
endfunction()
