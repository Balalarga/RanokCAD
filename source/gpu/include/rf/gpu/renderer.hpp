#pragma once
// Полноэкранный проход трассировки лучей. Пайплайн пересоздаётся при смене
// формулы; если новый шейдер не собрался, продолжает работать прежний.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "rf/gpu/gpu_context.hpp"
#include "rf/image/image.hpp"

namespace rf::gpu {

// Раскладка совпадает со struct Uniforms в kCommonPrelude (source/codegen/wgsl/src/raymarch_template.cpp):
// двенадцать vec4<f32>. Смысл полей в 3D и 2D расписан там же. Цвета — линейные (не sRGB).
struct RenderUniforms {
    float eye[4];
    float forward[4];
    float right[4];
    float up[4];
    float view[4];
    float march[4];
    float light[4];
    float shade[4];
    float color0[4];
    float color1[4];
    float color2[4];
    float color3[4];
};
static_assert(sizeof(RenderUniforms) == 192, "раскладка должна совпадать с WGSL");

class Renderer {
public:
    explicit Renderer(GpuContext& ctx);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Пустая строка при успехе, иначе текст ошибки от компилятора шейдеров.
    std::string setShader(const std::string& wgsl);
    bool ready() const { return pipeline_ != nullptr; }

    // Дорисовка поверх кадра (интерфейс): получает кодировщик и текстуру кадра,
    // сам открывает свой проход. Вызывается до вывода кадра на экран.
    using Overlay = std::function<void(WGPUCommandEncoder encoder, WGPUTexture target)>;

    // Кадр в окно. false, если кадр пропущен (окно свёрнуто, поверхность пересоздаётся).
    bool draw(const RenderUniforms& uniforms, const Overlay& overlay = {});

    // Кадр во внеэкранную текстуру формата ctx.format с чтением пикселей обратно на CPU.
    // Размер берётся из uniforms.view. Пустая строка при успехе, иначе описание ошибки.
    std::string renderToImage(const RenderUniforms& uniforms, Image& out);

    // Замер: frames проходов подряд во внеэкранную текстуру, одно ожидание в конце.
    // Видеокарта занята без простоев, поэтому время отражает работу шейдера.
    // msPerFrame — среднее время на кадр (по часам CPU от отправки до завершения).
    std::string benchmark(const RenderUniforms& uniforms, int frames, double& msPerFrame);

private:
    void encodePass(WGPUTextureView target, const RenderUniforms& uniforms, WGPUCommandEncoder encoder);

    GpuContext& ctx_;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUPipelineLayout pipelineLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
};

}  // namespace rf::gpu
