#pragma once
// Орбитальная камера и заполнение uniform-буфера. Общие для окна и рендера в файл,
// чтобы картинка в тестах совпадала с тем, что видно на экране.

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "rf/gpu/renderer.hpp"

namespace rf::gpu {

struct Vec3 {
    float x, y, z;
};
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 normalize(Vec3 a) {
    float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    return {a.x / l, a.y / l, a.z / l};
}

// Орбитальная камера вокруг начала координат. Ось z направлена вверх,
// как принято в математике (и в формулах вида 1 - x^2 - y^2 - z^2).
struct OrbitCamera {
    float yaw = 0.7f;
    float pitch = 0.45f;
    float distance = 6.0f;
    float fovY = 0.8f;  // радианы

    void reset() { *this = OrbitCamera{}; }

    Vec3 eye() const {
        return {distance * std::cos(pitch) * std::cos(yaw), distance * std::cos(pitch) * std::sin(yaw),
                distance * std::sin(pitch)};
    }
};

// Цвет в линейном пространстве (так считает шейдер; в sRGB его переводит GPU при записи).
struct Rgb {
    float r, g, b;
};

inline void storeVec(float* dst, Vec3 v, float w = 0.0f) {
    dst[0] = v.x;
    dst[1] = v.y;
    dst[2] = v.z;
    dst[3] = w;
}
inline void storeRgb(float* dst, Rgb c) {
    dst[0] = c.r;
    dst[1] = c.g;
    dst[2] = c.b;
    dst[3] = 1.0f;
}

constexpr float kDegToRad = 3.14159265358979f / 180.0f;

// Освещение и цвета 3D-вида. Значения по умолчанию — прежние константы шейдера.
struct Look3D {
    Rgb front{0.86f, 0.62f, 0.38f};     // лицевая сторона тела
    Rgb back{0.35f, 0.55f, 0.85f};      // изнанка (камера внутри тела)
    Rgb skyLow{0.08f, 0.09f, 0.11f};    // фон внизу
    Rgb skyHigh{0.20f, 0.23f, 0.28f};   // фон вверху
    float lightAzimuthDeg = 56.31f;     // направление на свет: азимут от оси x к оси y
    float lightElevationDeg = 47.97f;   // и высота над плоскостью xy (≈ (0.4, 0.6, 0.8))
    float ambient = 0.15f;              // фоновое освещение
    float diffuse = 0.65f;              // рассеянное (Ламберт)
    float facing = 0.25f;               // подсветка по направлению взгляда

    Vec3 lightDir() const {
        float az = lightAzimuthDeg * kDegToRad, el = lightElevationDeg * kDegToRad;
        return {std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el)};
    }
};

// Параметры кадра, не зависящие от формулы.
struct ViewSettings {
    OrbitCamera camera;
    float bounds = 3.0f;         // радиус ограничивающей сферы
    int steps = 256;             // шагов по лучу
    int bisection = 24;          // итераций уточнения точки пересечения
    bool nearMissSearch = true;  // поиск «почти промахов» между шагами (тонкие стенки)
    Look3D look;
};

inline RenderUniforms makeUniforms(const ViewSettings& s, uint32_t width, uint32_t height) {
    Vec3 eye = s.camera.eye();
    Vec3 forward = normalize(-eye);
    Vec3 right = normalize(cross(forward, Vec3{0, 0, 1}));
    Vec3 up = cross(right, forward);

    RenderUniforms u{};
    storeVec(u.eye, eye);
    storeVec(u.forward, forward);
    storeVec(u.right, right);
    storeVec(u.up, up);
    u.view[0] = static_cast<float>(width);
    u.view[1] = static_cast<float>(height);
    u.view[2] = std::tan(s.camera.fovY * 0.5f);
    u.view[3] = s.bounds;
    u.march[0] = static_cast<float>(s.steps);
    u.march[1] = static_cast<float>(s.bisection);
    u.march[2] = std::max(1e-4f, s.bounds * 1e-4f);  // шаг для градиента
    u.march[3] = s.nearMissSearch ? 1.0f : 0.0f;
    storeVec(u.light, s.look.lightDir());
    u.shade[0] = s.look.ambient;
    u.shade[1] = s.look.diffuse;
    u.shade[2] = s.look.facing;
    storeRgb(u.color0, s.look.front);
    storeRgb(u.color1, s.look.back);
    storeRgb(u.color2, s.look.skyLow);
    storeRgb(u.color3, s.look.skyHigh);
    return u;
}

// ---- 2D: сечение плоскостью ---------------------------------------------------------

// Какой вид показывать. Auto: 2D, если формула не зависит от z, иначе 3D.
enum class ViewMode { Auto, Space, Plane };

// Плоскость сечения перпендикулярна оси axis (0 — x, 1 — y, 2 — z) и проходит через
// axis = slice. Оси экрана: для z = c — (x, y); для y = c — (x, z); для x = c — (y, z).
// Ось z, если она есть на экране, направлена вверх.
struct PlaneSettings {
    int axis = 2;
    float slice = 0.0f;
    float centerU = 0.0f;     // точка плоскости в центре экрана, в координатах осей экрана
    float centerV = 0.0f;
    float halfHeight = 2.0f;  // половина видимой высоты, единицы мира
    float colorScale = 1.0f;  // |ω| такой величины даёт ~63% насыщенности цвета
    bool grid = true;
    bool boundary = true;
    float lineWidth = 1.5f;       // толщина линии границы, пикселей
    float gridMinPixels = 60.0f;  // линии сетки не чаще, чем через столько пикселей
    float gridOpacity = 0.22f;
    float axesOpacity = 0.75f;
    float paleness = 0.85f;       // доля белого в цвете у ω = 0
    Rgb inside{0.80f, 0.40f, 0.12f};
    Rgb outside{0.16f, 0.30f, 0.58f};
    Rgb line{0.08f, 0.08f, 0.10f};
    Rgb gridColor{0.22f, 0.24f, 0.27f};
};

inline const char* axisName(int axis) { return axis == 0 ? "x" : axis == 1 ? "y" : "z"; }

// Оси экрана (вправо, вверх) и нормаль плоскости в мире.
inline void planeAxes(int axis, Vec3& right, Vec3& up, Vec3& normal) {
    switch (axis) {
        case 0: right = {0, 1, 0}; up = {0, 0, 1}; normal = {1, 0, 0}; break;
        case 1: right = {1, 0, 0}; up = {0, 0, 1}; normal = {0, 1, 0}; break;
        default: right = {1, 0, 0}; up = {0, 1, 0}; normal = {0, 0, 1}; break;
    }
}

// Шаг сетки из ряда 1, 2, 5 × 10^k: линии не чаще чем через ~minPixels пикселей.
inline float gridStep(float worldPerPixel, float minPixels = 60.0f) {
    double target = double(worldPerPixel) * minPixels;
    double p = std::pow(10.0, std::floor(std::log10(target)));
    for (double m : {1.0, 2.0, 5.0, 10.0})
        if (m * p >= target) return static_cast<float>(m * p);
    return static_cast<float>(10.0 * p);
}

inline float worldPerPixel(const PlaneSettings& s, uint32_t height) {
    return 2.0f * s.halfHeight / static_cast<float>(std::max<uint32_t>(height, 1));
}

inline RenderUniforms makePlaneUniforms(const PlaneSettings& s, uint32_t width, uint32_t height) {
    Vec3 right, up, normal;
    planeAxes(s.axis, right, up, normal);
    Vec3 center{normal.x * s.slice + right.x * s.centerU + up.x * s.centerV,
                normal.y * s.slice + right.y * s.centerU + up.y * s.centerV,
                normal.z * s.slice + right.z * s.centerU + up.z * s.centerV};
    float wpp = worldPerPixel(s, height);

    RenderUniforms u{};
    storeVec(u.eye, center);
    storeVec(u.forward, normal);
    storeVec(u.right, right);
    storeVec(u.up, up);
    u.view[0] = static_cast<float>(width);
    u.view[1] = static_cast<float>(height);
    u.view[2] = wpp;
    u.march[0] = std::max(s.colorScale, 1e-6f);
    u.march[1] = gridStep(wpp, std::max(s.gridMinPixels, 4.0f));
    u.march[2] = s.lineWidth;
    u.march[3] = static_cast<float>((s.grid ? 1 : 0) | (s.boundary ? 2 : 0));
    u.light[0] = s.gridOpacity;
    u.light[1] = s.axesOpacity;
    u.light[2] = std::clamp(s.paleness, 0.0f, 1.0f);
    storeRgb(u.color0, s.inside);
    storeRgb(u.color1, s.outside);
    storeRgb(u.color2, s.line);
    storeRgb(u.color3, s.gridColor);
    return u;
}

}  // namespace rf::gpu
