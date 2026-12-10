#pragma once
// Панель Dear ImGui поверх кадра: справка по работе с программой, сведения о формуле
// и GPU, все параметры изображения для 3D и 2D. Рисуется отдельным проходом в
// представление кадра без sRGB (gpu::GpuContext::uiFormat), поверх уже готовой картинки.

#include <webgpu/webgpu.h>

#include "rf/ui/app_state.hpp"

struct GLFWwindow;

namespace rf::ui {

class Ui {
public:
    Ui() = default;
    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;
    ~Ui();

    // Вызывать после установки собственных колбэков GLFW: ImGui встраивается перед ними
    // и передаёт им события дальше.
    bool init(GLFWwindow* window, gpu::GpuContext& gpu);

    // Новый кадр интерфейса: строит панель, меняя параметры в state.
    void frame(AppState& state);

    // Проход интерфейса поверх кадра (Renderer::Overlay).
    void render(WGPUCommandEncoder encoder, WGPUTexture target);

    // Ввод сейчас принадлежит панели — окну его не отдавать.
    static bool wantsMouse();
    static bool wantsKeyboard();

private:
    void buildPanel(AppState& state);

    gpu::GpuContext* gpu_ = nullptr;
    bool initialized_ = false;
};

}  // namespace rf::ui
