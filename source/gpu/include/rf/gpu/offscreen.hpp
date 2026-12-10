#pragma once
// Рендер формулы в картинку без окна: для режима rfrender --png и GPU-тестов.
// Тот же генератор, те же шаблоны шейдера и та же камера, что и в окне.

#include <array>
#include <memory>
#include <string>

#include "rf/gpu/camera.hpp"
#include "rf/gpu/gpu_context.hpp"
#include "rf/gpu/renderer.hpp"

namespace rf {
class Emitter;
}

namespace rf::gpu {

// Параметры обоих видов; какой из них используется, решает режим формулы.
struct Scene {
    ViewSettings space;
    PlaneSettings plane;
};

class OffscreenRenderer {
public:
    OffscreenRenderer();
    ~OffscreenRenderer();
    OffscreenRenderer(const OffscreenRenderer&) = delete;
    OffscreenRenderer& operator=(const OffscreenRenderer&) = delete;

    // GPU без окна. Пустая строка при успехе, иначе описание ошибки.
    std::string init();

    // Компилирует формулу и собирает пайплайн для вида mode (Auto: 2D, если формула
    // не зависит от z). Пустая строка при успехе; иначе диагностики компилятора формул
    // или ошибка сборки шейдера. Предупреждения компилятора формул — в warnings().
    std::string setFormula(const std::string& text, ViewMode mode = ViewMode::Auto);

    std::string render(const Scene& scene, uint32_t width, uint32_t height, Image& out);
    std::string benchmark(const Scene& scene, uint32_t width, uint32_t height, int frames, double& msPerFrame);

    ViewMode mode() const { return mode_; }  // Space или Plane после setFormula
    const std::array<bool, 3>& usedCoordinates() const { return used_; }
    const std::string& adapterDescription() const { return gpu_.adapterDescription; }
    const std::string& shader() const { return shader_; }  // последний собранный WGSL
    const std::string& warnings() const { return warnings_; }

private:
    RenderUniforms uniforms(const Scene& scene, uint32_t width, uint32_t height) const;

    GpuContext gpu_;  // объявлен первым: разрушается последним
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<Emitter> emitter_;
    ViewMode mode_ = ViewMode::Space;
    std::array<bool, 3> used_{};
    std::string shader_;
    std::string warnings_;
};

// Auto → Plane, если формула не зависит от z; иначе Space. Явный режим не меняется.
inline ViewMode resolveViewMode(ViewMode requested, const std::array<bool, 3>& used) {
    if (requested != ViewMode::Auto) return requested;
    return used[2] ? ViewMode::Space : ViewMode::Plane;
}

}  // namespace rf::gpu
