#pragma once
// Генератор WGSL. Один и тот же код используется в нативном приложении
// (wgpu-native/Dawn переводят его в Vulkan/D3D12/Metal) и в браузере.

#include "rf/emitter.hpp"

namespace rf::wgsl {

class WgslEmitter final : public Emitter {
public:
    std::string_view id() const override { return "wgsl"; }
    std::string_view language() const override { return "WGSL (WebGPU)"; }
    std::string emitModule(const ir::Function& fn, const EmitOptions& options) const override;
    std::string assembleRenderShader(const std::string& omegaModule) const override;
    std::string assemblePlaneShader(const std::string& omegaModule) const override;
};

// Части шаблонов: общая (Uniforms, вершинный шейдер) и тела режимов 3D и 2D.
extern const char* const kCommonPrelude;
extern const char* const kRaymarchBody;
extern const char* const kPlaneBody;

}  // namespace rf::wgsl
