// Шаблоны рендера на WGSL. Общие для нативного приложения и будущей веб-версии.
// Полный шейдер = kCommonPrelude + модуль ω + тело режима (kRaymarchBody или kPlaneBody).
// Раскладка Uniforms задана здесь один раз для обоих режимов и должна совпадать
// с rf::gpu::RenderUniforms (source/gpu/include/rf/gpu/renderer.hpp) и с аналогом
// в веб-клиенте: двенадцать vec4<f32>, 192 байта. Смысл полей зависит от режима —
// см. комментарии.

#include "rf/wgsl/wgsl_emitter.hpp"

namespace rf::wgsl {

const char* const kCommonPrelude = R"WGSL(
// rfrender: неявная поверхность ω(p) = 0 по R-функциям.
// Соглашение Рвачёва: ω > 0 внутри тела, ω < 0 снаружи. Ось z — вверх.

// Поля и их смысл:              3D (трассировка лучей)          2D (сечение плоскостью)
// Цвета линейные (кадр в sRGB-текстуре, преобразование делает GPU).
struct Uniforms {
    eye: vec4<f32>,      // xyz: позиция камеры              точка мира в центре экрана
    forward: vec4<f32>,  // xyz: направление взгляда         нормаль плоскости
    right: vec4<f32>,    // xyz: вправо (орт)                орт оси экрана «вправо» в мире
    up: vec4<f32>,       // xyz: вверх (орт)                 орт оси экрана «вверх» в мире
    view: vec4<f32>,     // x, y: размер кадра в пикселях (оба режима)
                         // z: tan(fov/2)                     мир на пиксель
                         // w: радиус области поиска          —
    march: vec4<f32>,    // x: шагов по лучу                  масштаб цветовой карты ω
                         // y: итераций бисекции              шаг координатной сетки
                         // z: шаг для градиента              толщина линии границы, пикс.
                         // w: флаги: 1 — почти промахи       флаги: 1 — сетка, 2 — граница
    light: vec4<f32>,    // xyz: направление на свет (орт)    x: непрозрачность сетки
                         // w: —                              y: непрозрачность осей
                         //                                   z: светлота цвета у ω = 0 (0…1)
    shade: vec4<f32>,    // x: фоновое освещение              —
                         // y: рассеянное (по закону Ламберта)
                         // z: подсветка по направлению взгляда
    color0: vec4<f32>,   // rgb: лицевая сторона тела         цвет внутри (ω > 0)
    color1: vec4<f32>,   // rgb: изнанка (камера внутри)      цвет снаружи (ω < 0)
    color2: vec4<f32>,   // rgb: фон внизу                    линия границы ω = 0
    color3: vec4<f32>,   // rgb: фон вверху                   сетка и оси
};

@group(0) @binding(0) var<uniform> u: Uniforms;

struct VsOut {
    @builtin(position) position: vec4<f32>,
    @location(0) ndc: vec2<f32>,
};

@vertex
fn vs_main(@builtin(vertex_index) vi: u32) -> VsOut {
    // Один треугольник, накрывающий весь экран: (-1,-1), (3,-1), (-1,3).
    let x = f32((vi << 1u) & 2u) * 2.0 - 1.0;
    let y = f32(vi & 2u) * 2.0 - 1.0;
    var o: VsOut;
    o.position = vec4<f32>(x, y, 0.0, 1.0);
    o.ndc = vec2<f32>(x, y);
    return o;
}

// NaN при сравнении даёт false, поэтому точки, где ω не определена
// (sqrt от отрицательного и т. п.), считаются внешними.
fn rf_inside(v: f32) -> bool {
    return v > 0.0;
}
)WGSL";

const char* const kRaymarchBody = R"WGSL(
// ---- 3D: трассировка лучей ----

// Значение ω со знаком «в сторону смены»: растёт, когда луч приближается к границе.
// Для луча, начавшегося снаружи, это ω; начавшегося внутри — −ω.
fn rf_toward(v: f32, startInside: bool) -> f32 {
    return select(v, -v, startInside);
}

// Итераций поиска максимума золотым сечением: отрезок 2·dt сжимается в 0.618^12 ≈ 1/320 раза.
const RF_PEAK_ITERATIONS: u32 = 12u;

// Поиск «почти промаха»: на отрезке [a, b] луч, возможно, задел тело на участке
// короче шага. Ищем максимум rf_toward(ω) золотым сечением и останавливаемся, как только
// знак сменился. Возвращает t точки по другую сторону границы или −1, если смены нет.
fn rf_find_peak_crossing(ro: vec3<f32>, dir: vec3<f32>, a: f32, b: f32, startInside: bool) -> f32 {
    let g = 0.381966;  // 1 − 1/φ
    var lo = a;
    var hi = b;
    var x1 = lo + g * (hi - lo);
    var x2 = hi - g * (hi - lo);
    let v1 = rf_omega(ro + dir * x1);
    if (rf_inside(v1) != startInside) { return x1; }
    let v2 = rf_omega(ro + dir * x2);
    if (rf_inside(v2) != startInside) { return x2; }
    var f1 = rf_toward(v1, startInside);
    var f2 = rf_toward(v2, startInside);
    for (var k: u32 = 0u; k < RF_PEAK_ITERATIONS; k = k + 1u) {
        if (f1 > f2) {
            hi = x2;
            x2 = x1;
            f2 = f1;
            x1 = lo + g * (hi - lo);
            let v = rf_omega(ro + dir * x1);
            if (rf_inside(v) != startInside) { return x1; }
            f1 = rf_toward(v, startInside);
        } else {
            lo = x1;
            x1 = x2;
            f1 = f2;
            x2 = hi - g * (hi - lo);
            let v = rf_omega(ro + dir * x2);
            if (rf_inside(v) != startInside) { return x2; }
            f2 = rf_toward(v, startInside);
        }
    }
    return -1.0;
}

fn rf_background(dir: vec3<f32>) -> vec3<f32> {
    let k = 0.5 * (dir.z + 1.0);  // ось z — вверх
    return mix(u.color2.rgb, u.color3.rgb, k);
}

fn rf_gradient(p: vec3<f32>, h: f32) -> vec3<f32> {
    let dx = vec3<f32>(h, 0.0, 0.0);
    let dy = vec3<f32>(0.0, h, 0.0);
    let dz = vec3<f32>(0.0, 0.0, h);
    return vec3<f32>(
        rf_omega(p + dx) - rf_omega(p - dx),
        rf_omega(p + dy) - rf_omega(p - dy),
        rf_omega(p + dz) - rf_omega(p - dz)) / (2.0 * h);
}

@fragment
fn fs_main(frag: VsOut) -> @location(0) vec4<f32> {
    let aspect = u.view.x / u.view.y;
    let dir = normalize(u.forward.xyz
        + (frag.ndc.x * aspect * u.view.z) * u.right.xyz
        + (frag.ndc.y * u.view.z) * u.up.xyz);
    let ro = u.eye.xyz;
    let radius = u.view.w;

    // Поверхность ищем только внутри ограничивающей сферы.
    let b = dot(ro, dir);
    let c = dot(ro, ro) - radius * radius;
    let disc = b * b - c;
    if (disc < 0.0) {
        return vec4<f32>(rf_background(dir), 1.0);
    }
    let sq = sqrt(disc);
    let tNear = max(-b - sq, 0.0);
    let tFar = -b + sq;
    if (tFar <= 0.0) {
        return vec4<f32>(rf_background(dir), 1.0);
    }

    // Марш с постоянным шагом в поисках смены знака ω. Нужен только знак,
    // поэтому метод работает для любой формулы, не только для функций расстояния.
    //
    // Участок луча внутри тела короче шага (тонкая стенка, луч у самого силуэта)
    // не даёт смены знака в узлах, но оставляет локальный максимум rf_toward(ω) между
    // ними. Если по трём последним узлам такой максимум может дотянуться до нуля,
    // уточняем его поиском (rf_find_peak_crossing). Оценка вершины сверху:
    // f(i−1) + max(подъём, спуск). Вершина лежит не дальше шага от узла i − 1, а наклон
    // со стороны, где она лежит, измерен двумя узлами. Для «домика» с изломом это точная
    // граница, для гладкого выпуклого вверх максимума — завышенная (лишняя проверка,
    // не пропуск).
    let steps = max(u32(u.march.x), 1u);
    let nearMiss = (u32(u.march.w) & 1u) != 0u;  // поиск почти промахов включён
    let dt = (tFar - tNear) / f32(steps);
    let v0 = rf_omega(ro + dir * tNear);
    let startInside = rf_inside(v0);
    var fPrev2 = 0.0;                              // rf_toward в узле i − 2
    var fPrev1 = rf_toward(v0, startInside);       // rf_toward в узле i − 1
    var lo = tNear;  // отрезок [lo, hi] со сменой знака: lo — по эту сторону, hi — по другую
    var hi = tNear;
    var found = false;
    for (var i: u32 = 1u; i <= steps; i = i + 1u) {
        let t = tNear + dt * f32(i);
        let v = rf_omega(ro + dir * t);
        if (rf_inside(v) != startInside) {
            lo = t - dt;
            hi = t;
            found = true;
            break;
        }
        let f = rf_toward(v, startInside);
        if (nearMiss && i >= 2u && fPrev1 > fPrev2 && fPrev1 >= f) {
            let rise = fPrev1 - fPrev2;  // наклоны по обе стороны узла i − 1, на шаг dt
            let fall = fPrev1 - f;
            let peak = fPrev1 + max(rise, fall);
            if (peak > 0.0) {
                let a = t - 2.0 * dt;
                let x = rf_find_peak_crossing(ro, dir, a, t, startInside);
                if (x >= 0.0) {
                    lo = a;
                    hi = x;
                    found = true;
                    break;
                }
            }
        }
        fPrev2 = fPrev1;
        fPrev1 = f;
    }
    if (!found) {
        return vec4<f32>(rf_background(dir), 1.0);
    }

    // Уточнение точки пересечения бисекцией на отрезке [lo, hi].
    let iterations = u32(u.march.y);
    for (var k: u32 = 0u; k < iterations; k = k + 1u) {
        let mid = 0.5 * (lo + hi);
        if (rf_inside(rf_omega(ro + dir * mid)) == startInside) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    let hit = ro + dir * (0.5 * (lo + hi));

    // ω растёт внутрь тела, значит внешняя нормаль направлена против градиента.
    let g = rf_gradient(hit, u.march.z);
    let glen = length(g);
    var n = -dir;
    if (glen > 1e-20) {
        n = -g / glen;
    }
    var base = u.color0.rgb;  // лицевая сторона
    if (dot(n, dir) > 0.0) {
        n = -n;
        base = u.color1.rgb;  // изнанка: камера внутри тела
    }
    let diffuse = max(dot(n, u.light.xyz), 0.0);
    let facing = max(dot(n, -dir), 0.0);
    let color = base * (u.shade.x + u.shade.y * diffuse + u.shade.z * facing);
    return vec4<f32>(color, 1.0);
}
)WGSL";

}  // namespace rf::wgsl
