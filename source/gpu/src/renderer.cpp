#include "rf/gpu/renderer.hpp"

#include <chrono>

namespace rf::gpu {

namespace {

WGPUStringView view(const char* s) { return WGPUStringView{s, WGPU_STRLEN}; }

}  // namespace

Renderer::Renderer(GpuContext& ctx) : ctx_(ctx) {
    WGPUBufferDescriptor bufDesc = WGPU_BUFFER_DESCRIPTOR_INIT;
    bufDesc.label = view("rf uniforms");
    bufDesc.size = sizeof(RenderUniforms);
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx_.device, &bufDesc);

    WGPUBindGroupLayoutEntry entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    entry.binding = 0;
    entry.visibility = WGPUShaderStage_Fragment;
    entry.buffer.type = WGPUBufferBindingType_Uniform;
    entry.buffer.minBindingSize = sizeof(RenderUniforms);
    WGPUBindGroupLayoutDescriptor bglDesc = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    bglDesc.entryCount = 1;
    bglDesc.entries = &entry;
    bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(ctx_.device, &bglDesc);

    WGPUPipelineLayoutDescriptor plDesc = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &bindGroupLayout_;
    pipelineLayout_ = wgpuDeviceCreatePipelineLayout(ctx_.device, &plDesc);

    WGPUBindGroupEntry bgEntry = WGPU_BIND_GROUP_ENTRY_INIT;
    bgEntry.binding = 0;
    bgEntry.buffer = uniformBuffer_;
    bgEntry.size = sizeof(RenderUniforms);
    WGPUBindGroupDescriptor bgDesc = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bgDesc.layout = bindGroupLayout_;
    bgDesc.entryCount = 1;
    bgDesc.entries = &bgEntry;
    bindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device, &bgDesc);
}

Renderer::~Renderer() {
    if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
    if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
    if (pipelineLayout_) wgpuPipelineLayoutRelease(pipelineLayout_);
    if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
    if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
}

std::string Renderer::setShader(const std::string& wgsl) {
    // Ошибки компиляции ловим областью ошибок: сгенерированный код должен быть
    // корректным всегда, так что ошибка здесь — ошибка генератора, и программа
    // не должна падать из-за неё.
    wgpuDevicePushErrorScope(ctx_.device, WGPUErrorFilter_Validation);

    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = WGPUStringView{wgsl.data(), wgsl.size()};
    WGPUShaderModuleDescriptor smDesc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    smDesc.nextInChain = &source.chain;
    smDesc.label = view("rf raymarch");
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(ctx_.device, &smDesc);

    WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
    target.format = ctx_.format;
    WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
    fragment.module = module;
    fragment.entryPoint = view("fs_main");
    fragment.targetCount = 1;
    fragment.targets = &target;

    WGPURenderPipelineDescriptor desc = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    desc.label = view("rf raymarch");
    desc.layout = pipelineLayout_;
    desc.vertex.module = module;
    desc.vertex.entryPoint = view("vs_main");
    desc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    desc.fragment = &fragment;
    WGPURenderPipeline pipeline = wgpuDeviceCreateRenderPipeline(ctx_.device, &desc);

    struct ScopeResult { bool done = false; WGPUErrorType type = WGPUErrorType_NoError; std::string message; } sr;
    WGPUPopErrorScopeCallbackInfo cb = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowProcessEvents;
    cb.userdata1 = &sr;
    cb.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type, WGPUStringView msg, void* ud, void*) {
        auto* r = static_cast<ScopeResult*>(ud);
        r->type = status == WGPUPopErrorScopeStatus_Success ? type : WGPUErrorType_Unknown;
        r->message = toString(msg);
        r->done = true;
    };
    wgpuDevicePopErrorScope(ctx_.device, cb);
    ctx_.waitUntil([&] { return sr.done; });

    if (module) wgpuShaderModuleRelease(module);
    if (sr.type != WGPUErrorType_NoError || !pipeline) {
        if (pipeline) wgpuRenderPipelineRelease(pipeline);
        return sr.message.empty() ? "не удалось создать пайплайн" : sr.message;
    }
    if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
    pipeline_ = pipeline;
    return {};
}

bool Renderer::draw(const RenderUniforms& uniforms, const Overlay& overlay) {
    if (!pipeline_ || ctx_.width == 0 || ctx_.height == 0) return false;

    WGPUSurfaceTexture surfaceTexture = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(ctx_.surface, &surfaceTexture);
    switch (surfaceTexture.status) {
        case WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal:
        case WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal:
            break;
        case WGPUSurfaceGetCurrentTextureStatus_Outdated:
        case WGPUSurfaceGetCurrentTextureStatus_Lost:
            if (surfaceTexture.texture) wgpuTextureRelease(surfaceTexture.texture);
            ctx_.resize(ctx_.width, ctx_.height);
            return false;
        default:
            if (surfaceTexture.texture) wgpuTextureRelease(surfaceTexture.texture);
            return false;
    }

    WGPUTextureView target = wgpuTextureCreateView(surfaceTexture.texture, nullptr);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device, nullptr);
    encodePass(target, uniforms, encoder);
    if (overlay) overlay(encoder, surfaceTexture.texture);

    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuQueueSubmit(ctx_.queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);

    wgpuSurfacePresent(ctx_.surface);
    wgpuTextureViewRelease(target);
    wgpuTextureRelease(surfaceTexture.texture);
    return true;
}

void Renderer::encodePass(WGPUTextureView target, const RenderUniforms& uniforms, WGPUCommandEncoder encoder) {
    wgpuQueueWriteBuffer(ctx_.queue, uniformBuffer_, 0, &uniforms, sizeof uniforms);

    WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view = target;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    color.clearValue = WGPUColor{0.0, 0.0, 0.0, 1.0};
    WGPURenderPassDescriptor passDesc = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &color;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);  // один полноэкранный треугольник
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
}

std::string Renderer::renderToImage(const RenderUniforms& uniforms, Image& out) {
    if (!pipeline_) return "шейдер не задан";
    const uint32_t w = static_cast<uint32_t>(uniforms.view[0]);
    const uint32_t h = static_cast<uint32_t>(uniforms.view[1]);
    if (w == 0 || h == 0 || w > 8192 || h > 8192) return "размер кадра должен быть от 1 до 8192 пикселей";

    const bool bgra = ctx_.format == WGPUTextureFormat_BGRA8Unorm || ctx_.format == WGPUTextureFormat_BGRA8UnormSrgb;
    if (!bgra && ctx_.format != WGPUTextureFormat_RGBA8Unorm && ctx_.format != WGPUTextureFormat_RGBA8UnormSrgb)
        return "формат кадра не 8-битный RGBA/BGRA, чтение не поддержано";

    WGPUTextureDescriptor texDesc = WGPU_TEXTURE_DESCRIPTOR_INIT;
    texDesc.label = view("rf offscreen");
    texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    texDesc.size = WGPUExtent3D{w, h, 1};
    texDesc.format = ctx_.format;
    WGPUTexture texture = wgpuDeviceCreateTexture(ctx_.device, &texDesc);

    // Строка в буфере копирования выравнивается на 256 байт (требование WebGPU).
    const uint32_t tightRow = w * 4;
    const uint32_t paddedRow = (tightRow + 255u) & ~255u;
    const uint64_t bufSize = uint64_t(paddedRow) * h;
    WGPUBufferDescriptor bufDesc = WGPU_BUFFER_DESCRIPTOR_INIT;
    bufDesc.label = view("rf readback");
    bufDesc.size = bufSize;
    bufDesc.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    WGPUBuffer readback = wgpuDeviceCreateBuffer(ctx_.device, &bufDesc);

    WGPUTextureView target = wgpuTextureCreateView(texture, nullptr);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device, nullptr);
    encodePass(target, uniforms, encoder);

    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = texture;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = readback;
    dst.layout.bytesPerRow = paddedRow;
    dst.layout.rowsPerImage = h;
    WGPUExtent3D copySize{w, h, 1};
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &src, &dst, &copySize);

    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuQueueSubmit(ctx_.queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);

    struct MapResult { bool done = false; WGPUMapAsyncStatus status = WGPUMapAsyncStatus_Error; std::string message; } mr;
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowProcessEvents;
    cb.userdata1 = &mr;
    cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView msg, void* ud, void*) {
        auto* r = static_cast<MapResult*>(ud);
        r->status = status;
        r->message = toString(msg);
        r->done = true;
    };
    wgpuBufferMapAsync(readback, WGPUMapMode_Read, 0, static_cast<size_t>(bufSize), cb);
    ctx_.waitUntil([&] { return mr.done; });

    std::string error;
    if (mr.status == WGPUMapAsyncStatus_Success) {
        const auto* data = static_cast<const uint8_t*>(
            wgpuBufferGetConstMappedRange(readback, 0, static_cast<size_t>(bufSize)));
        out.width = w;
        out.height = h;
        out.rgba.resize(size_t(tightRow) * h);
        for (uint32_t y = 0; y < h; ++y) {
            const uint8_t* s = data + size_t(paddedRow) * y;
            uint8_t* d = out.rgba.data() + size_t(tightRow) * y;
            for (uint32_t x = 0; x < w; ++x, s += 4, d += 4) {
                d[0] = bgra ? s[2] : s[0];
                d[1] = s[1];
                d[2] = bgra ? s[0] : s[2];
                d[3] = s[3];
            }
        }
        wgpuBufferUnmap(readback);
    } else {
        error = "не удалось прочитать кадр с GPU: " + mr.message;
    }

    wgpuTextureViewRelease(target);
    wgpuBufferRelease(readback);
    wgpuTextureDestroy(texture);
    wgpuTextureRelease(texture);
    return error;
}

std::string Renderer::benchmark(const RenderUniforms& uniforms, int frames, double& msPerFrame) {
    if (!pipeline_) return "шейдер не задан";
    if (frames < 1) return "число кадров должно быть положительным";
    const uint32_t w = static_cast<uint32_t>(uniforms.view[0]);
    const uint32_t h = static_cast<uint32_t>(uniforms.view[1]);
    if (w == 0 || h == 0 || w > 8192 || h > 8192) return "размер кадра должен быть от 1 до 8192 пикселей";

    WGPUTextureDescriptor texDesc = WGPU_TEXTURE_DESCRIPTOR_INIT;
    texDesc.label = view("rf benchmark");
    texDesc.usage = WGPUTextureUsage_RenderAttachment;
    texDesc.size = WGPUExtent3D{w, h, 1};
    texDesc.format = ctx_.format;
    WGPUTexture texture = wgpuDeviceCreateTexture(ctx_.device, &texDesc);
    WGPUTextureView target = wgpuTextureCreateView(texture, nullptr);

    struct Done { bool done = false; WGPUQueueWorkDoneStatus status = WGPUQueueWorkDoneStatus_Error; } dn;
    auto waitIdle = [&] {
        dn = Done{};
        WGPUQueueWorkDoneCallbackInfo cb = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
        cb.mode = WGPUCallbackMode_AllowProcessEvents;
        cb.userdata1 = &dn;
        cb.callback = [](WGPUQueueWorkDoneStatus status, WGPUStringView, void* ud, void*) {
            auto* d = static_cast<Done*>(ud);
            d->status = status;
            d->done = true;
        };
        wgpuQueueOnSubmittedWorkDone(ctx_.queue, cb);
        ctx_.waitUntil([&] { return dn.done; });
    };

    waitIdle();  // очередь пуста — замер не захватит чужую работу
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i) {
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device, nullptr);
        encodePass(target, uniforms, encoder);
        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuQueueSubmit(ctx_.queue, 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(encoder);
    }
    waitIdle();
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    wgpuTextureViewRelease(target);
    wgpuTextureDestroy(texture);
    wgpuTextureRelease(texture);
    if (dn.status != WGPUQueueWorkDoneStatus_Success) return "очередь GPU завершилась с ошибкой";
    msPerFrame = ms / frames;
    return {};
}

}  // namespace rf::gpu
