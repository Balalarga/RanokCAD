# rfrender — настольное приложение: окно GLFW, слежение за файлом формулы,
# 3D и 2D вид (rf_gpu), панель (rf_ui); режим --png рисует кадр без окна.

add_executable(rfrender
    src/main.cpp
    src/formula_source.cpp)
target_link_libraries(rfrender PRIVATE rf_ui rf_gpu glfw glfw3webgpu rf_warnings)
target_compile_definitions(rfrender PRIVATE GLFW_INCLUDE_NONE)
rf_copy_wgpu_runtime(rfrender)

# Примеры формул — рядом с исполняемым файлом.
add_custom_command(TARGET rfrender POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/examples $<TARGET_FILE_DIR:rfrender>/examples)
