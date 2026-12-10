# Тесты. Общий мини-фреймворк — test_framework.hpp (макросы TEST / CHECK).
#
#   rf_tests          ядро и генераторы, без GPU
#   rf_render_tests   рендер без окна и проверка пикселей (метка gpu)
#   rfrender_png_*    режим rfrender --png из командной строки (метка gpu)
#
# Без GPU: ctest -LE gpu. Без видеокарты rf_render_tests возвращает 77 (SKIP).

add_executable(rf_tests tests.cpp test_framework.hpp)
target_link_libraries(rf_tests PRIVATE rf_codegen rf_warnings)
if(RF_EMITTER_WGSL)
    target_link_libraries(rf_tests PRIVATE rf_emit_wgsl)
    target_compile_definitions(rf_tests PRIVATE RF_HAS_WGSL_EMITTER=1)
endif()
add_test(NAME rf_tests COMMAND rf_tests)

if(NOT RF_BUILD_APP)
    return()
endif()

# ---- GPU: рендер без окна и проверка пикселей ------------------------------------
add_executable(rf_render_tests render_tests.cpp test_framework.hpp)
target_link_libraries(rf_render_tests PRIVATE rf_gpu rf_image rf_warnings)
target_compile_definitions(rf_render_tests PRIVATE RF_EXAMPLES_DIR="${PROJECT_SOURCE_DIR}/examples")
if(WIN32)
    # getenv для необязательного каталога с картинками тестов — CRT считает его «небезопасным».
    target_compile_definitions(rf_render_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
rf_copy_wgpu_runtime(rf_render_tests)

add_test(NAME rf_render_tests COMMAND rf_render_tests)
# Код 77 — GPU недоступен: тест пропущен, а не провален.
set_tests_properties(rf_render_tests PROPERTIES SKIP_RETURN_CODE 77 LABELS gpu)

# ---- Режим командной строки: кадр в файл без окна ---------------------------------
add_test(NAME rfrender_png_cli
    COMMAND rfrender -e "1 - x^2 - y^2 - z^2" --size 64x48 --steps 64
            --png ${CMAKE_CURRENT_BINARY_DIR}/rfrender_png_cli.png)
# 2D: формула без z открывается сечением; явное сечение 3D-тела.
add_test(NAME rfrender_png_cli_2d
    COMMAND rfrender -e "(1 - x^2 - y^2) & !(0.25 - x^2 - y^2)" --size 64x48
            --png ${CMAKE_CURRENT_BINARY_DIR}/rfrender_png_cli_2d.png)
add_test(NAME rfrender_png_cli_slice
    COMMAND rfrender -e "1 - x^2 - y^2 - z^2" --2d --slice y=0.5 --extent 1.5 --size 64x48
            --png ${CMAKE_CURRENT_BINARY_DIR}/rfrender_png_cli_slice.png)
set_tests_properties(rfrender_png_cli rfrender_png_cli_2d rfrender_png_cli_slice PROPERTIES LABELS gpu)
