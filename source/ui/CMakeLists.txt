# rf_ui — панель Dear ImGui поверх кадра (справка, сведения, параметры изображения)
# и состояние окна, которое она редактирует. Зависит от rf_gpu и rf_imgui; ImGui
# наружу не торчит — заголовки rf/ui/*.hpp его не подключают.

# Шрифт с кириллицей (Roboto из поставки ImGui) — встроенным массивом байтов,
# чтобы программа не зависела от файла рядом с собой. Генерируется при настройке.
get_target_property(_rf_fonts_dir rf_imgui RF_FONTS_DIR)
set(_rf_font_src "${_rf_fonts_dir}/Roboto-Medium.ttf")
set(_rf_font_cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/ui_font_data.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_rf_font_src}")
if(NOT EXISTS "${_rf_font_cpp}" OR "${_rf_font_src}" IS_NEWER_THAN "${_rf_font_cpp}")
    file(READ "${_rf_font_src}" _rf_hex HEX)
    string(LENGTH "${_rf_hex}" _rf_hex_len)
    math(EXPR _rf_font_bytes "${_rf_hex_len} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _rf_arr "${_rf_hex}")
    string(REGEX REPLACE "((0x..,){32})" "\\1\n" _rf_arr "${_rf_arr}")
    file(WRITE "${_rf_font_cpp}"
        "// Сгенерировано CMake из ${_rf_font_src}. Не редактировать.\n"
        "namespace rf::ui {\n"
        "extern const unsigned char kUiFontData[] = {\n${_rf_arr}\n};\n"
        "extern const unsigned int kUiFontSize = ${_rf_font_bytes};\n"
        "}  // namespace rf::ui\n")
endif()

add_library(rf_ui
    src/ui.cpp
    ${_rf_font_cpp})
target_include_directories(rf_ui PUBLIC include)
target_link_libraries(rf_ui PUBLIC rf_gpu PRIVATE rf_imgui rf_warnings)
target_compile_definitions(rf_ui PRIVATE GLFW_INCLUDE_NONE)
