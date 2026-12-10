# rf_emit_wgsl — генератор WGSL и шаблоны шейдеров рендера (3D — трассировка лучей,
# 2D — сечение плоскостью). Один и тот же WGSL для нативного приложения и браузера.

add_library(rf_emit_wgsl
    src/wgsl_emitter.cpp
    src/raymarch_template.cpp
    src/plane_template.cpp)
target_include_directories(rf_emit_wgsl PUBLIC include)
target_link_libraries(rf_emit_wgsl PUBLIC rf_codegen_api PRIVATE rf_warnings)
