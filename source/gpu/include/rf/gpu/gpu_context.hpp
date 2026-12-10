#pragma once
// Инициализация WebGPU: экземпляр, адаптер, устройство и (для окна) поверхность.
// Не зависит от GLFW: поверхность окна создаёт вызывающий код через фабрику,
// а без окна (рендер в файл, GPU-тесты) поверхность не нужна вовсе.

#include <cstdint>
#include <functional>
#include <string>

#include <webgpu/webgpu.h>

namespace rf::gpu {

class GpuContext {
public:
    using SurfaceFactory = std::function<WGPUSurface(WGPUInstance)>;

    GpuContext() = default;
    GpuContext(const GpuContext&) = delete;
    GpuContext& operator=(const GpuContext&) = delete;
    ~GpuContext();

    // Возвращают пустую строку при успехе, иначе описание ошибки.
    // Для окна: поверхность из фабрики, формат — из возможностей поверхности (sRGB, если есть).
    std::string initWithSurface(const SurfaceFactory& makeSurface, uint32_t width, uint32_t height);
    // Без окна: формат RGBA8UnormSrgb, тот же цветовой конвейер, что у окна.
    std::string initHeadless();

    // Только для режима с окном: перенастраивает поверхность под новый размер.
    void resize(uint32_t width, uint32_t height);

    // Ждёт завершения асинхронной операции WebGPU, прокачивая события.
    template <typename Pred>
    void waitUntil(Pred done) const {
        while (!done()) wgpuInstanceProcessEvents(instance);
    }

    WGPUInstance instance = nullptr;
    WGPUSurface surface = nullptr;  // nullptr в режиме без окна
    WGPUAdapter adapter = nullptr;
    WGPUDevice device = nullptr;
    WGPUQueue queue = nullptr;
    WGPUTextureFormat format = WGPUTextureFormat_Undefined;
    // Формат представления кадра для интерфейса: тот же, но без sRGB-преобразования
    // (цвета ImGui заданы в гамме экрана). Совпадает с format, если тот не sRGB.
    WGPUTextureFormat uiFormat = WGPUTextureFormat_Undefined;
    uint32_t width = 0;
    uint32_t height = 0;
    std::string adapterDescription;

private:
    std::string createInstance();
    std::string requestAdapterAndDevice();
    void configure();
};

std::string toString(WGPUStringView s);

}  // namespace rf::gpu
