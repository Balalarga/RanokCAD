#include "rf/gpu/offscreen.hpp"

#include "rf/compiler.hpp"
#include "rf/emitter.hpp"

namespace rf::gpu {

OffscreenRenderer::OffscreenRenderer() = default;
OffscreenRenderer::~OffscreenRenderer() = default;

std::string OffscreenRenderer::init() {
    emitter_ = rf::createEmitter("wgsl");
    if (!emitter_) return "в сборке нет генератора WGSL";
    if (std::string err = gpu_.initHeadless(); !err.empty()) return "WebGPU: " + err;
    renderer_ = std::make_unique<Renderer>(gpu_);
    return {};
}

std::string OffscreenRenderer::setFormula(const std::string& text, ViewMode mode) {
    if (!renderer_) return "GPU не инициализирован";
    warnings_.clear();
    rf::CompileResult result = rf::compile(text);
    std::string errors;
    for (const auto& d : result.diagnostics.all()) {
        std::string& dst = d.severity == rf::Severity::Error ? errors : warnings_;
        dst += rf::formatDiagnostic(d, text);
        dst += "\n";
    }
    if (!result.ok()) return errors.empty() ? "формула не скомпилирована" : errors;

    used_ = rf::ir::usedCoordinates(*result.function);
    mode_ = resolveViewMode(mode, used_);
    std::string module = emitter_->emitModule(*result.function, {});
    shader_ = mode_ == ViewMode::Plane ? emitter_->assemblePlaneShader(module)
                                       : emitter_->assembleRenderShader(module);
    if (std::string err = renderer_->setShader(shader_); !err.empty())
        return "шейдер не собран (это ошибка генератора, сообщите о ней):\n" + err;
    return {};
}

RenderUniforms OffscreenRenderer::uniforms(const Scene& scene, uint32_t width, uint32_t height) const {
    return mode_ == ViewMode::Plane ? makePlaneUniforms(scene.plane, width, height)
                                    : makeUniforms(scene.space, width, height);
}

std::string OffscreenRenderer::render(const Scene& scene, uint32_t width, uint32_t height, Image& out) {
    if (!renderer_) return "GPU не инициализирован";
    return renderer_->renderToImage(uniforms(scene, width, height), out);
}

std::string OffscreenRenderer::benchmark(const Scene& scene, uint32_t width, uint32_t height, int frames,
                                         double& msPerFrame) {
    if (!renderer_) return "GPU не инициализирован";
    return renderer_->benchmark(uniforms(scene, width, height), frames, msPerFrame);
}

}  // namespace rf::gpu
