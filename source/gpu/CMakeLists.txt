# rf_gpu — WebGPU (wgpu-native): контекст (с окном или без), полноэкранный проход
# шейдера, камера и заполнение uniform-буфера, рендер формулы в картинку без окна.
# Не зависит от GLFW и ImGui: на ней работают режим rfrender --png и GPU-тесты.

add_library(rf_gpu
    src/gpu_context.cpp
    src/renderer.cpp
    src/offscreen.cpp)
target_include_directories(rf_gpu PUBLIC include)
target_link_libraries(rf_gpu PUBLIC rf_codegen rf_image webgpu PRIVATE rf_warnings)

string(TOUPPER "${RF_GPU_BACKEND}" _rf_backend)
target_compile_definitions(rf_gpu PRIVATE RF_GPU_BACKEND_${_rf_backend}=1)
