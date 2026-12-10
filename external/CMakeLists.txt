# Сторонние зависимости приложения. Все закреплены на точных версиях; не обновлять на
# только что вышедший релиз, а при обновлении wgpu-native сверять webgpu.h — его API
# меняется между версиями.
#
# Цели: webgpu (wgpu-native, импортированная), glfw, glfw3webgpu, rf_imgui.
# Строгие предупреждения rf_warnings на них не распространяются.

include(FetchContent)

# ---- wgpu-native: готовые бинарные сборки с GitHub --------------------------------
set(RF_WGPU_NATIVE_VERSION "v27.0.4.1" CACHE STRING "Версия wgpu-native")
set(RF_WGPU_NATIVE_DIR "" CACHE PATH "Каталог с распакованным wgpu-native (вместо скачивания)")

if(RF_WGPU_NATIVE_DIR)
    set(wgpu_native_SOURCE_DIR "${RF_WGPU_NATIVE_DIR}")
else()
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
        set(_rf_arch "aarch64")
    else()
        set(_rf_arch "x86_64")
    endif()
    if(WIN32)
        set(_rf_asset "wgpu-windows-${_rf_arch}-msvc-release.zip")
    elseif(APPLE)
        set(_rf_asset "wgpu-macos-${_rf_arch}-release.zip")
    else()
        set(_rf_asset "wgpu-linux-${_rf_arch}-release.zip")
    endif()
    FetchContent_Declare(wgpu_native
        URL "https://github.com/gfx-rs/wgpu-native/releases/download/${RF_WGPU_NATIVE_VERSION}/${_rf_asset}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(wgpu_native)
endif()

# Целевой объект называется 'webgpu': так его ожидает glfw3webgpu.
add_library(webgpu SHARED IMPORTED GLOBAL)
target_include_directories(webgpu INTERFACE "${wgpu_native_SOURCE_DIR}/include")
if(WIN32)
    set_target_properties(webgpu PROPERTIES
        IMPORTED_LOCATION "${wgpu_native_SOURCE_DIR}/lib/wgpu_native.dll"
        IMPORTED_IMPLIB "${wgpu_native_SOURCE_DIR}/lib/wgpu_native.dll.lib")
elseif(APPLE)
    set_target_properties(webgpu PROPERTIES
        IMPORTED_LOCATION "${wgpu_native_SOURCE_DIR}/lib/libwgpu_native.dylib")
else()
    # У библиотеки нет SONAME: линкуем по имени и ищем рядом с исполняемым файлом.
    set_target_properties(webgpu PROPERTIES
        IMPORTED_LOCATION "${wgpu_native_SOURCE_DIR}/lib/libwgpu_native.so"
        IMPORTED_NO_SONAME TRUE)
endif()

# ---- GLFW ------------------------------------------------------------------------
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(glfw)

# ---- glfw3webgpu: поверхность WebGPU из окна GLFW на любой платформе ---------------
# v1.3.0-alpha — единственная версия, совместимая с webgpu.h от wgpu-native v27
# (имена WGPUSurfaceSource*).
FetchContent_Declare(glfw3webgpu
    GIT_REPOSITORY https://github.com/eliemichel/glfw3webgpu.git
    GIT_TAG v1.3.0-alpha
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(glfw3webgpu)
# Не подключать заголовки OpenGL: графикой управляет WebGPU.
target_compile_definitions(glfw3webgpu PRIVATE GLFW_INCLUDE_NONE)

# ---- Dear ImGui -------------------------------------------------------------------
# v1.92.8. Ветка бэкенда IMGUI_IMPL_WEBGPU_BACKEND_WGPU в ImGui рассчитана на старый
# wgpu-native (WGPUProgrammableStageDescriptor и т. п.), а wgpu-native v27 следует
# стандартному webgpu-headers — как Dawn. Поэтому ветка DAWN: она использует только
# стандартный API, который wgpu-native v27 и реализует.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.8
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui)

add_library(rf_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp)
target_include_directories(rf_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_compile_definitions(rf_imgui PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_DAWN IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(rf_imgui PUBLIC glfw webgpu)
# Каталог шрифтов из поставки ImGui — для встраивания шрифта в source/ui/.
set_target_properties(rf_imgui PROPERTIES RF_FONTS_DIR "${imgui_SOURCE_DIR}/misc/fonts")
