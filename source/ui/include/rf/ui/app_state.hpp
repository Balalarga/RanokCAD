#pragma once
// Состояние окна rfrender: параметры видов, запросы от клавиатуры и панели,
// сведения о текущей формуле для показа в интерфейсе.

#include <array>
#include <cstddef>
#include <string>

#include "rf/gpu/camera.hpp"
#include "rf/gpu/gpu_context.hpp"

namespace rf::ui {

struct AppState {
    gpu::ViewSettings view;
    gpu::ViewSettings initialView;  // для сброса (значения из командной строки)
    gpu::PlaneSettings plane;
    gpu::PlaneSettings initialPlane;
    gpu::ViewMode requested = gpu::ViewMode::Auto;  // из командной строки, по Tab или из панели
    gpu::ViewMode shown = gpu::ViewMode::Space;     // вид, для которого собран текущий шейдер
    std::array<bool, 3> used{true, true, true};
    gpu::GpuContext* gpu = nullptr;

    // Ввод мышью.
    bool dragging = false;
    double lastX = 0, lastY = 0;

    // Запросы, которые выполняет главный цикл.
    bool modeChangeRequested = false;
    bool reloadRequested = false;
    bool saveRequested = false;

    // Сведения о формуле (для панели).
    std::string sourceName;
    std::string status = "ожидание формулы";
    bool formulaOk = false;
    std::string diagnostics;  // ошибки и предупреждения последней компиляции
    std::string formulaText;  // текст последней прочитанной формулы
    std::string shader;       // текущий шейдер WGSL
    size_t opCount = 0;       // инструкций IR
    std::string lastSaved;    // путь последнего сохранённого кадра или ошибка

    bool uiVisible = true;
};

}  // namespace rf::ui
