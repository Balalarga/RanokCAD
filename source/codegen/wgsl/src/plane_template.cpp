// Шаблон 2D-рендера на WGSL: значения ω на плоскости сечения.
// Подключается после kCommonPrelude и модуля ω (см. raymarch_template.cpp, там же
// смысл полей Uniforms в режиме 2D).
//
// Плоскость задают центр (u.eye) и орты осей экрана (u.right, u.up). Для формулы
// без z плоскость z = c даёт обычный чертёж ω(x, y) при любом c.

#include "rf/wgsl/wgsl_emitter.hpp"

namespace rf::wgsl {

const char* const kPlaneBody = R"WGSL(
// ---- 2D: сечение плоскостью ----

// Цветовая карта ω: внутри цвет color0, снаружи color1; у нуля цвет высветлен
// (доля белого u.light.z), с ростом |ω| (в единицах масштаба u.march.x) насыщается.
fn rf_plane_color(v: f32) -> vec3<f32> {
    let k = 1.0 - exp(-abs(v) / u.march.x);
    var deep = u.color1.rgb;
    if (rf_inside(v)) {
        deep = u.color0.rgb;
    }
    let pale = mix(deep, vec3<f32>(1.0), u.light.z);
    return mix(pale, deep, k);
}

// Непрозрачность линии толщиной widthPx пикселей на расстоянии distPx от центра пикселя
// (сглаживание по одному пикселю).
fn rf_line_alpha(distPx: f32, widthPx: f32) -> f32 {
    return clamp(0.5 * widthPx + 0.5 - distPx, 0.0, 1.0);
}

// Расстояние в пикселях от coord до ближайшей линии сетки с шагом step.
fn rf_grid_dist(coord: f32, step: f32, worldPerPixel: f32) -> f32 {
    return abs(fract(coord / step + 0.5) - 0.5) * step / worldPerPixel;
}

@fragment
fn fs_main(frag: VsOut) -> @location(0) vec4<f32> {
    let wpp = u.view.z;
    let flags = u32(u.march.w);

    // Центр пикселя относительно центра кадра; ось экрана y направлена вверх.
    let su = (frag.position.x - 0.5 * u.view.x) * wpp;
    let sv = (0.5 * u.view.y - frag.position.y) * wpp;
    let p = u.eye.xyz + su * u.right.xyz + sv * u.up.xyz;
    let v = rf_omega(p);

    var color = rf_plane_color(v);

    // Координатная сетка и оси: координаты точки вдоль осей экрана.
    if ((flags & 1u) != 0u) {
        let cu = dot(p, u.right.xyz);
        let cv = dot(p, u.up.xyz);
        let step = u.march.y;
        let grid = max(rf_line_alpha(rf_grid_dist(cu, step, wpp), 1.0),
                       rf_line_alpha(rf_grid_dist(cv, step, wpp), 1.0));
        color = mix(color, u.color3.rgb, u.light.x * grid);
        let axes = max(rf_line_alpha(abs(cu) / wpp, 1.5), rf_line_alpha(abs(cv) / wpp, 1.5));
        color = mix(color, u.color3.rgb, u.light.y * axes);
    }

    // Граница ω = 0: расстояние до нуля в пикселях ≈ |ω| / |∇ω| / (мир на пиксель).
    // Градиент — центральными разностями вдоль осей экрана с шагом в пиксель.
    if ((flags & 2u) != 0u) {
        let du = u.right.xyz * wpp;
        let dv = u.up.xyz * wpp;
        let gu = rf_omega(p + du) - rf_omega(p - du);
        let gv = rf_omega(p + dv) - rf_omega(p - dv);
        let perPixel = 0.5 * length(vec2<f32>(gu, gv));  // изменение ω на пиксель
        let distPx = abs(v) / max(perPixel, 1e-30);
        color = mix(color, u.color2.rgb, rf_line_alpha(distPx, u.march.z));
    }

    return vec4<f32>(color, 1.0);
}
)WGSL";

}  // namespace rf::wgsl
