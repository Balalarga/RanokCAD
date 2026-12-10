cmake_minimum_required(VERSION 3.21)
project(rfrender VERSION 0.1.0 LANGUAGES C CXX)

# Код библиотек и программ лежит в source/, у каждой цели свой каталог и CMakeLists.txt;
# тесты (tests/) и описание сторонних зависимостей (external/) — в корне:
#
#   source/core/          rf_core        язык формул: текст → IR, эталонный интерпретатор
#   source/codegen/       rf_codegen     интерфейс генераторов и реестр
#     wgsl/               rf_emit_wgsl   генератор WGSL и шаблоны шейдеров
#   source/image/         rf_image       картинка в памяти и запись PNG
#   external/             webgpu, glfw, glfw3webgpu, rf_imgui — сторонние зависимости
#   source/gpu/           rf_gpu         WebGPU: контекст, рендерер, камера, рендер без окна
#   source/ui/            rf_ui          панель Dear ImGui и состояние окна
#   source/app/           rfrender       приложение
#   source/tools/rfc/     rfc            консольный компилятор формул
#   tests/                               rf_tests, rf_render_tests и проверки командной строки
#
# Зависимости направлены сверху вниз: core ← codegen ← gpu ← ui ← app; image — сама по себе.

# ---- Что собирать -----------------------------------------------------------
option(RF_BUILD_APP   "Настольное приложение (GLFW + wgpu-native)" ON)
option(RF_BUILD_TOOLS "Утилита rfc: формула -> шейдер в консоли" ON)
option(RF_BUILD_TESTS "Тесты ядра, генераторов и рендера" ON)

# ---- Генераторы кода --------------------------------------------------------
# Каждый генератор — отдельная библиотека. Новый язык: добавить опцию,
# подкаталог в source/codegen/ и строку в source/codegen/src/registry.cpp.
option(RF_EMITTER_WGSL "Генератор WGSL (WebGPU: десктоп и браузер)" ON)

# ---- Графический бэкенд приложения -------------------------------------------
# wgpu-native сам переводит WGSL в язык выбранного API.
set(RF_GPU_BACKEND "Auto" CACHE STRING "Графический API: Auto, Vulkan, DX12, Metal, GL")
set_property(CACHE RF_GPU_BACKEND PROPERTY STRINGS Auto Vulkan DX12 Metal GL)

if(RF_BUILD_APP AND NOT RF_EMITTER_WGSL)
    message(FATAL_ERROR "Приложение на wgpu-native требует RF_EMITTER_WGSL=ON")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Все исполняемые файлы — в одном каталоге: рядом с ними одна копия wgpu-native
# и примеры формул (для генераторов с несколькими конфигурациями — bin/<Config>/).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
include(RfHelpers)

if(RF_BUILD_TESTS)
    enable_testing()
endif()

# ---- Библиотеки без зависимостей от GPU и окон -------------------------------
add_subdirectory(source/core)
add_subdirectory(source/codegen)
add_subdirectory(source/image)

# ---- Приложение и всё, что тянет GPU ------------------------------------------
if(RF_BUILD_APP)
    add_subdirectory(external)
    add_subdirectory(source/gpu)
    add_subdirectory(source/ui)
    add_subdirectory(source/app)
endif()

# ---- Утилиты и тесты ---------------------------------------------------------
if(RF_BUILD_TOOLS)
    add_subdirectory(source/tools/rfc)
endif()
if(RF_BUILD_TESTS)
    add_subdirectory(tests)
endif()
