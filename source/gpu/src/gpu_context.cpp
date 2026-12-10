#include "rf/gpu/gpu_context.hpp"

#include <cstdio>

#include <webgpu/wgpu.h>

namespace rf::gpu {

std::string toString(WGPUStringView s) {
    if (!s.data) return {};
    if (s.length == WGPU_STRLEN) return std::string(s.data);
    return std::string(s.data, s.length);
}

namespace {

// Бэкенд выбирается при сборке опцией RF_GPU_BACKEND.
WGPUInstanceBackend selectedBackends() {
#if defined(RF_GPU_BACKEND_VULKAN)
    return WGPUInstanceBackend_Vulkan;
#elif defined(RF_GPU_BACKEND_DX12)
    return WGPUInstanceBackend_DX12;
#elif defined(RF_GPU_BACKEND_METAL)
    return WGPUInstanceBackend_Metal;
#elif defined(RF_GPU_BACKEND_GL)
    return WGPUInstanceBackend_GL;
#else
    return WGPUInstanceBackend_Primary;  // Auto: Vulkan / Metal / D3D12
#endif
}

const char* backendName(WGPUBackendType t) {
    switch (t) {
        case WGPUBackendType_Vulkan: return "Vulkan";
        case WGPUBackendType_D3D12: return "D3D12";
        case WGPUBackendType_D3D11: return "D3D11";
        case WGPUBackendType_Metal: return "Metal";
        case WGPUBackendType_OpenGL: return "OpenGL";
        case WGPUBackendType_OpenGLES: return "OpenGL ES";
        default: return "?";
    }
}

// sRGB-формат → тот же без sRGB (для представления кадра под интерфейс).
WGPUTextureFormat linearVariant(WGPUTextureFormat f) {
    switch (f) {
        case WGPUTextureFormat_BGRA8UnormSrgb: return WGPUTextureFormat_BGRA8Unorm;
        case WGPUTextureFormat_RGBA8UnormSrgb: return WGPUTextureFormat_RGBA8Unorm;
        default: return f;
    }
}

void onUncapturedError(WGPUDevice const*, WGPUErrorType type, WGPUStringView message, void*, void*) {
    std::fprintf(stderr, "[WebGPU] ошибка (%d): %s\n", static_cast<int>(type), toString(message).c_str());
}

void onDeviceLost(WGPUDevice const*, WGPUDeviceLostReason reason, WGPUStringView message, void*, void*) {
    if (reason == WGPUDeviceLostReason_Destroyed) return;  // штатное завершение
    std::fprintf(stderr, "[WebGPU] устройство потеряно (%d): %s\n", static_cast<int>(reason),
                 toString(message).c_str());
}

}  // namespace

std::string GpuContext::createInstance() {
    WGPUInstanceExtras extras = {};
    extras.chain.sType = static_cast<WGPUSType>(WGPUSType_InstanceExtras);
    extras.backends = selectedBackends();

    WGPUInstanceDescriptor instanceDesc = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instanceDesc.nextInChain = &extras.chain;
    instance = wgpuCreateInstance(&instanceDesc);
    if (!instance) return "не удалось создать экземпляр WebGPU";
    return {};
}

std::string GpuContext::initWithSurface(const SurfaceFactory& makeSurface, uint32_t w, uint32_t h) {
    if (std::string err = createInstance(); !err.empty()) return err;

    surface = makeSurface(instance);
    if (!surface) return "не удалось создать поверхность окна";

    if (std::string err = requestAdapterAndDevice(); !err.empty()) return err;

    // ---- Формат поверхности: предпочитаем sRGB, чтобы шейдер выдавал линейный цвет ----
    WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
    if (wgpuSurfaceGetCapabilities(surface, adapter, &caps) != WGPUStatus_Success || caps.formatCount == 0)
        return "поверхность окна не поддерживается адаптером";
    format = caps.formats[0];
    for (size_t i = 0; i < caps.formatCount; ++i) {
        if (caps.formats[i] == WGPUTextureFormat_BGRA8UnormSrgb || caps.formats[i] == WGPUTextureFormat_RGBA8UnormSrgb) {
            format = caps.formats[i];
            break;
        }
    }
    wgpuSurfaceCapabilitiesFreeMembers(caps);
    uiFormat = linearVariant(format);

    resize(w, h);
    return {};
}

std::string GpuContext::initHeadless() {
    if (std::string err = createInstance(); !err.empty()) return err;
    if (std::string err = requestAdapterAndDevice(); !err.empty()) return err;
    format = WGPUTextureFormat_RGBA8UnormSrgb;
    uiFormat = linearVariant(format);
    return {};
}

std::string GpuContext::requestAdapterAndDevice() {
    // ---- Адаптер ----
    struct AdapterResult { bool done = false; WGPUAdapter adapter = nullptr; std::string message; } ar;
    WGPURequestAdapterOptions adapterOpts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    adapterOpts.compatibleSurface = surface;  // nullptr без окна — допустимо
    adapterOpts.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo adapterCb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    adapterCb.mode = WGPUCallbackMode_AllowProcessEvents;
    adapterCb.userdata1 = &ar;
    adapterCb.callback = [](WGPURequestAdapterStatus status, WGPUAdapter a, WGPUStringView msg, void* ud, void*) {
        auto* r = static_cast<AdapterResult*>(ud);
        if (status == WGPURequestAdapterStatus_Success) r->adapter = a;
        else r->message = toString(msg);
        r->done = true;
    };
    wgpuInstanceRequestAdapter(instance, &adapterOpts, adapterCb);
    waitUntil([&] { return ar.done; });
    adapter = ar.adapter;
    if (!adapter) return "нет подходящего графического адаптера: " + ar.message;

    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(adapter, &info) == WGPUStatus_Success) {
        adapterDescription = toString(info.device) + " (" + backendName(info.backendType) + ")";
        wgpuAdapterInfoFreeMembers(info);
    }

    // ---- Устройство ----
    struct DeviceResult { bool done = false; WGPUDevice device = nullptr; std::string message; } dr;
    WGPUDeviceDescriptor deviceDesc = WGPU_DEVICE_DESCRIPTOR_INIT;
    deviceDesc.uncapturedErrorCallbackInfo.callback = onUncapturedError;
    deviceDesc.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowProcessEvents;
    deviceDesc.deviceLostCallbackInfo.callback = onDeviceLost;
    WGPURequestDeviceCallbackInfo deviceCb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    deviceCb.mode = WGPUCallbackMode_AllowProcessEvents;
    deviceCb.userdata1 = &dr;
    deviceCb.callback = [](WGPURequestDeviceStatus status, WGPUDevice d, WGPUStringView msg, void* ud, void*) {
        auto* r = static_cast<DeviceResult*>(ud);
        if (status == WGPURequestDeviceStatus_Success) r->device = d;
        else r->message = toString(msg);
        r->done = true;
    };
    wgpuAdapterRequestDevice(adapter, &deviceDesc, deviceCb);
    waitUntil([&] { return dr.done; });
    device = dr.device;
    if (!device) return "не удалось создать устройство: " + dr.message;
    queue = wgpuDeviceGetQueue(device);
    return {};
}

void GpuContext::configure() {
    WGPUSurfaceConfiguration config = WGPU_SURFACE_CONFIGURATION_INIT;
    config.device = device;
    config.format = format;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = width;
    config.height = height;
    config.presentMode = WGPUPresentMode_Fifo;  // вертикальная синхронизация, есть везде
    config.alphaMode = WGPUCompositeAlphaMode_Auto;
    if (uiFormat != format) {  // разрешаем смотреть на кадр и без sRGB — для интерфейса
        config.viewFormatCount = 1;
        config.viewFormats = &uiFormat;
    }
    wgpuSurfaceConfigure(surface, &config);
}

void GpuContext::resize(uint32_t w, uint32_t h) {
    width = w;
    height = h;
    if (surface && w > 0 && h > 0) configure();  // свёрнутое окно имеет размер 0
}

GpuContext::~GpuContext() {
    if (surface && device) wgpuSurfaceUnconfigure(surface);
    if (queue) wgpuQueueRelease(queue);
    if (device) wgpuDeviceRelease(device);
    if (adapter) wgpuAdapterRelease(adapter);
    if (surface) wgpuSurfaceRelease(surface);
    if (instance) wgpuInstanceRelease(instance);
}

}  // namespace rf::gpu
