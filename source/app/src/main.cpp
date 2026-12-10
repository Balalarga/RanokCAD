// rfrender — просмотр неявных поверхностей ω(x, y, z) = 0, заданных R-функциями.
//
//   rfrender [ФАЙЛ.rf]           следить за файлом и перерисовывать при сохранении
//   rfrender -e "ФОРМУЛА"        формула из командной строки
//   --2d | --3d                  вид (по умолчанию: 2D, если формула не зависит от z)
//   --dump                       печатать сгенерированный шейдер
//
// 3D (трассировка лучей):
//   --bounds R                   радиус области поиска поверхности (по умолчанию 3)
//   --steps N                    шагов по лучу (по умолчанию 256)
//   --yaw A --pitch B            начальные углы камеры, радианы (0.7 и 0.45)
//   --distance D                 расстояние камеры от начала координат (6)
//
// 2D (сечение плоскостью; для формулы без z — обычный чертёж ω(x, y)):
//   --slice ОСЬ=C                плоскость сечения, например z=0.5 (по умолчанию z=0)
//   --center U,V                 точка плоскости в центре экрана (0,0)
//   --extent H                   половина видимой высоты (2)
//   --color-scale S              масштаб цветовой карты ω (1)
//   --no-grid                    без координатной сетки и осей
//
// Без окна (для тестов и отладки):
//   --png ФАЙЛ.png               нарисовать один кадр в файл и выйти; окно не создаётся
//   --size ШxВ                   размер кадра для --png (по умолчанию 1280x800)
//   --bench N                    после кадра нарисовать ещё N и напечатать среднее время
//
// Оба вида: F1 — панель параметров и справки, Tab — переключить 2D/3D, F5 — перечитать файл,
// R — сброс вида, Esc — выход.
// 3D: левая кнопка — вращение, колесо — приближение, [ ] — шагов по лучу, - = — радиус области.
// 2D: левая кнопка — сдвиг, колесо — масштаб у курсора, X Y Z — ось сечения,
//     PageUp PageDown — сдвинуть плоскость, Home — плоскость через 0, - = — масштаб цвета,
//     G — сетка.

#include <GLFW/glfw3.h>
#include <glfw3webgpu.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

#include <ctime>

#include "rf/ui/app_state.hpp"
#include "rf/gpu/camera.hpp"
#include "formula_source.hpp"
#include "rf/gpu/gpu_context.hpp"
#include "rf/gpu/offscreen.hpp"
#include "rf/image/png_writer.hpp"
#include "rf/gpu/renderer.hpp"
#include "rf/compiler.hpp"
#include "rf/emitter.hpp"
#include "rf/ui/ui.hpp"

namespace {

using rf::ui::AppState;
using rf::gpu::PlaneSettings;
using rf::ui::Ui;
using rf::gpu::ViewMode;
using rf::gpu::ViewSettings;

AppState* state(GLFWwindow* w) { return static_cast<AppState*>(glfwGetWindowUserPointer(w)); }

// Мир на пиксель окна (не кадрового буфера: координаты мыши — в пикселях окна).
float windowWorldPerPixel(GLFWwindow* w, const PlaneSettings& p) {
    int ww = 0, wh = 0;
    glfwGetWindowSize(w, &ww, &wh);
    return 2.0f * p.halfHeight / static_cast<float>(std::max(wh, 1));
}

void installCallbacks(GLFWwindow* window) {
    // Пока курсор над панелью или в ней фокус ввода, события принадлежат панели.
    glfwSetMouseButtonCallback(window, [](GLFWwindow* w, int button, int action, int) {
        if (button != GLFW_MOUSE_BUTTON_LEFT) return;
        AppState* s = state(w);
        if (action == GLFW_PRESS && Ui::wantsMouse()) return;
        s->dragging = action == GLFW_PRESS;
        glfwGetCursorPos(w, &s->lastX, &s->lastY);
    });
    glfwSetCursorPosCallback(window, [](GLFWwindow* w, double x, double y) {
        AppState* s = state(w);
        if (!s->dragging) return;
        float dx = static_cast<float>(x - s->lastX);
        float dy = static_cast<float>(y - s->lastY);
        if (s->shown == ViewMode::Plane) {  // сдвиг: точка под курсором едет вместе с ним
            float wpp = windowWorldPerPixel(w, s->plane);
            s->plane.centerU -= dx * wpp;
            s->plane.centerV += dy * wpp;
        } else {
            auto& cam = s->view.camera;
            cam.yaw -= dx * 0.008f;
            cam.pitch = std::clamp(cam.pitch + dy * 0.008f, -1.55f, 1.55f);
        }
        s->lastX = x;
        s->lastY = y;
    });
    glfwSetScrollCallback(window, [](GLFWwindow* w, double, double dy) {
        if (Ui::wantsMouse()) return;
        AppState* s = state(w);
        float f = std::pow(0.9f, static_cast<float>(dy));
        if (s->shown == ViewMode::Plane) {  // масштаб относительно точки под курсором
            PlaneSettings& p = s->plane;
            float newHalf = std::clamp(p.halfHeight * f, 1e-4f, 1e4f);
            f = newHalf / p.halfHeight;
            double cx = 0, cy = 0;
            int ww = 0, wh = 0;
            glfwGetCursorPos(w, &cx, &cy);
            glfwGetWindowSize(w, &ww, &wh);
            float wpp = windowWorldPerPixel(w, p);
            float ou = static_cast<float>(cx - 0.5 * ww) * wpp;
            float ov = static_cast<float>(0.5 * wh - cy) * wpp;
            p.centerU += ou * (1.0f - f);
            p.centerV += ov * (1.0f - f);
            p.halfHeight = newHalf;
        } else {
            auto& cam = s->view.camera;
            cam.distance = std::clamp(cam.distance * f, 0.2f, 200.0f);
        }
    });
    glfwSetKeyCallback(window, [](GLFWwindow* w, int key, int, int action, int) {
        if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
        AppState* s = state(w);
        if (key == GLFW_KEY_F1) {  // панель — всегда, даже если фокус в ней
            if (action == GLFW_PRESS) s->uiVisible = !s->uiVisible;
            return;
        }
        if (Ui::wantsKeyboard()) return;
        switch (key) {
            case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(w, GLFW_TRUE); return;
            case GLFW_KEY_F5: s->reloadRequested = true; return;
            case GLFW_KEY_TAB:
                if (action == GLFW_PRESS) {
                    s->requested = s->shown == ViewMode::Plane ? ViewMode::Space : ViewMode::Plane;
                    s->modeChangeRequested = true;
                }
                return;
            default: break;
        }
        if (s->shown == ViewMode::Plane) {
            PlaneSettings& p = s->plane;
            float sliceStep = p.halfHeight / 40.0f;
            switch (key) {
                case GLFW_KEY_R: p = s->initialPlane; break;
                case GLFW_KEY_X:
                case GLFW_KEY_Y:
                case GLFW_KEY_Z:
                    p.axis = key == GLFW_KEY_X ? 0 : key == GLFW_KEY_Y ? 1 : 2;
                    p.centerU = p.centerV = 0.0f;
                    break;
                case GLFW_KEY_PAGE_UP: p.slice += sliceStep; break;
                case GLFW_KEY_PAGE_DOWN: p.slice -= sliceStep; break;
                case GLFW_KEY_HOME: p.slice = 0.0f; break;
                case GLFW_KEY_G: p.grid = !p.grid; break;
                case GLFW_KEY_MINUS: p.colorScale = std::max(1e-4f, p.colorScale / 1.25f); break;
                case GLFW_KEY_EQUAL: p.colorScale = std::min(1e4f, p.colorScale * 1.25f); break;
                default: break;
            }
        } else {
            ViewSettings& v = s->view;
            switch (key) {
                case GLFW_KEY_R: v.camera = s->initialView.camera; break;
                case GLFW_KEY_LEFT_BRACKET: v.steps = std::max(32, v.steps / 2); break;
                case GLFW_KEY_RIGHT_BRACKET: v.steps = std::min(4096, v.steps * 2); break;
                case GLFW_KEY_MINUS: v.bounds = std::max(0.25f, v.bounds / 1.25f); break;
                case GLFW_KEY_EQUAL: v.bounds = std::min(1000.0f, v.bounds * 1.25f); break;
                default: break;
            }
        }
    });
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow* w, int width, int height) {
        state(w)->gpu->resize(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    });
}

// Числа из командной строки — через from_chars: не зависит от локали.
bool parseFloat(std::string_view s, float& out) {
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    return ec == std::errc{} && p == s.data() + s.size() && std::isfinite(out);
}

bool parseInt(std::string_view s, int& out) {
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    return ec == std::errc{} && p == s.data() + s.size();
}

bool parseSize(std::string_view s, uint32_t& w, uint32_t& h) {
    size_t x = s.find_first_of("xX");
    if (x == std::string_view::npos) return false;
    int iw = 0, ih = 0;
    if (!parseInt(s.substr(0, x), iw) || !parseInt(s.substr(x + 1), ih)) return false;
    if (iw < 1 || ih < 1 || iw > 8192 || ih > 8192) return false;
    w = static_cast<uint32_t>(iw);
    h = static_cast<uint32_t>(ih);
    return true;
}

bool parsePair(std::string_view s, float& a, float& b) {
    size_t c = s.find(',');
    return c != std::string_view::npos && parseFloat(s.substr(0, c), a) && parseFloat(s.substr(c + 1), b);
}

// «z=0.5» → ось 2, значение 0.5.
bool parseSlice(std::string_view s, int& axis, float& value) {
    if (s.size() < 3 || s[1] != '=') return false;
    switch (s[0]) {
        case 'x': case 'X': axis = 0; break;
        case 'y': case 'Y': axis = 1; break;
        case 'z': case 'Z': axis = 2; break;
        default: return false;
    }
    return parseFloat(s.substr(2), value);
}

void printUsage() {
    std::cerr << "использование: rfrender [ФАЙЛ.rf | -e ФОРМУЛА] [--2d | --3d] [--dump]\n"
                 "  3D: [--bounds R] [--steps N] [--yaw A] [--pitch B] [--distance D]\n"
                 "  2D: [--slice ОСЬ=C] [--center U,V] [--extent H] [--color-scale S] [--no-grid]\n"
                 "  без окна: [--png ФАЙЛ.png [--size ШxВ] [--bench N]]\n";
}

std::string viewDescription(ViewMode mode, const AppState& app) {
    if (mode != ViewMode::Plane) return "3D, шагов: " + std::to_string(app.view.steps);
    const PlaneSettings& p = app.plane;
    std::string d = "2D";
    if (app.used[p.axis]) {
        char buf[64];
        std::snprintf(buf, sizeof buf, ", сечение %s = %.4g", rf::gpu::axisName(p.axis), p.slice);
        d += buf;
    }
    char buf[64];
    std::snprintf(buf, sizeof buf, ", масштаб цвета %.3g", p.colorScale);
    return d + buf;
}

// Режим без окна: один кадр в PNG. Код возврата: 0 — успех, 1 — ошибка GPU или записи,
// 3 — ошибка в формуле или в сгенерированном шейдере.
int renderToPng(rf::app::FormulaSource& source, AppState& app, uint32_t width, uint32_t height,
                const std::filesystem::path& out, bool dump, int bench) {
    auto text = source.poll();
    if (!text) {
        std::cerr << (source.lastError().empty() ? "не удалось прочитать формулу" : source.lastError()) << "\n";
        return 1;
    }

    rf::gpu::OffscreenRenderer r;
    if (std::string err = r.init(); !err.empty()) {
        std::cerr << err << "\n";
        return 1;
    }
    std::cout << "GPU: " << r.adapterDescription() << "\n";

    std::string err = r.setFormula(*text, app.requested);
    std::cerr << r.warnings();
    if (dump && !r.shader().empty()) std::cout << r.shader() << "\n";
    if (!err.empty()) {
        std::cerr << err << "\n";
        return 3;
    }
    app.used = r.usedCoordinates();
    std::cout << "вид: " << viewDescription(r.mode(), app) << "\n";

    rf::gpu::Scene scene{app.view, app.plane};
    rf::Image image;
    if (err = r.render(scene, width, height, image); !err.empty()) {
        std::cerr << err << "\n";
        return 1;
    }
    if (err = rf::writePng(out, image); !err.empty()) {
        std::cerr << err << "\n";
        return 1;
    }
    std::cout << "кадр " << width << "x" << height << " записан: " << out.string() << "\n";

    // Замер: ещё bench кадров подряд без чтения пикселей, одно ожидание в конце.
    // Прогревочный прогон отбрасывается: первые кадры идут на пониженной частоте GPU.
    if (bench > 0) {
        double ms = 0;
        if (err = r.benchmark(scene, width, height, std::max(1, bench / 4), ms); err.empty())
            err = r.benchmark(scene, width, height, bench, ms);
        if (!err.empty()) {
            std::cerr << err << "\n";
            return 1;
        }
        std::cout << "время кадра: " << ms << " мс (среднее по " << bench << ")\n";
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;

    std::optional<rf::app::FormulaSource> source;
    AppState app;
    bool dump = false;
    std::optional<fs::path> pngPath;
    uint32_t pngWidth = 1280, pngHeight = 800;
    int bench = 0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        bool ok = true;
        if (arg == "-e" && hasValue) {
            source = rf::app::FormulaSource::fromText(argv[++i]);
        } else if (arg == "--2d") {
            app.requested = ViewMode::Plane;
        } else if (arg == "--3d") {
            app.requested = ViewMode::Space;
        } else if (arg == "--bounds" && hasValue) {
            ok = parseFloat(argv[++i], app.view.bounds) && app.view.bounds >= 0.01f;
        } else if (arg == "--steps" && hasValue) {
            ok = parseInt(argv[++i], app.view.steps) && app.view.steps >= 1 && app.view.steps <= 65536;
        } else if (arg == "--yaw" && hasValue) {
            ok = parseFloat(argv[++i], app.view.camera.yaw);
        } else if (arg == "--pitch" && hasValue) {
            ok = parseFloat(argv[++i], app.view.camera.pitch) && std::fabs(app.view.camera.pitch) <= 1.55f;
        } else if (arg == "--distance" && hasValue) {
            ok = parseFloat(argv[++i], app.view.camera.distance) && app.view.camera.distance > 0.0f;
        } else if (arg == "--slice" && hasValue) {
            ok = parseSlice(argv[++i], app.plane.axis, app.plane.slice);
        } else if (arg == "--center" && hasValue) {
            ok = parsePair(argv[++i], app.plane.centerU, app.plane.centerV);
        } else if (arg == "--extent" && hasValue) {
            ok = parseFloat(argv[++i], app.plane.halfHeight) && app.plane.halfHeight >= 1e-4f &&
                 app.plane.halfHeight <= 1e4f;
        } else if (arg == "--color-scale" && hasValue) {
            ok = parseFloat(argv[++i], app.plane.colorScale) && app.plane.colorScale > 0.0f;
        } else if (arg == "--no-grid") {
            app.plane.grid = false;
        } else if (arg == "--png" && hasValue) {
            pngPath = fs::path(argv[++i]);
        } else if (arg == "--size" && hasValue) {
            ok = parseSize(argv[++i], pngWidth, pngHeight);
        } else if (arg == "--bench" && hasValue) {
            ok = parseInt(argv[++i], bench) && bench >= 1 && bench <= 10000;
        } else if (arg == "--dump") {
            dump = true;
        } else if (!arg.empty() && arg[0] != '-') {
            source = rf::app::FormulaSource::fromFile(arg);
        } else {
            printUsage();
            return 2;
        }
        if (!ok) {
            std::cerr << "недопустимое значение для " << arg << ": " << argv[i] << "\n";
            printUsage();
            return 2;
        }
    }
    if (!source) {
        fs::path exeDir = fs::absolute(fs::path(argv[0])).parent_path();
        source = rf::app::FormulaSource::fromFile(exeDir / "examples" / "sphere_with_hole.rf");
    }
    app.initialView = app.view;
    app.initialPlane = app.plane;

    if (bench > 0 && !pngPath) {
        std::cerr << "--bench работает только вместе с --png\n";
        return 2;
    }
    if (pngPath) return renderToPng(*source, app, pngWidth, pngHeight, *pngPath, dump, bench);

    auto emitter = rf::createEmitter("wgsl");
    if (!emitter) {
        std::cerr << "в сборке нет генератора WGSL\n";
        return 1;
    }

    if (!glfwInit()) {
        std::cerr << "не удалось инициализировать GLFW\n";
        return 1;
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);  // графикой управляет WebGPU, не OpenGL
    GLFWwindow* window = glfwCreateWindow(1280, 800, "rfrender", nullptr, nullptr);
    if (!window) {
        std::cerr << "не удалось создать окно\n";
        glfwTerminate();
        return 1;
    }

    int exitCode = 0;
    {
        rf::gpu::GpuContext gpu;
        int fbw = 0, fbh = 0;
        glfwGetFramebufferSize(window, &fbw, &fbh);
        std::string initErr = gpu.initWithSurface(
            [window](WGPUInstance instance) { return glfwCreateWindowWGPUSurface(instance, window); },
            static_cast<uint32_t>(fbw), static_cast<uint32_t>(fbh));
        if (!initErr.empty()) {
            std::cerr << "WebGPU: " << initErr << "\n";
            exitCode = 1;
        } else {
            std::cout << "GPU: " << gpu.adapterDescription << "\n";
            app.gpu = &gpu;
            app.sourceName = source->displayName();
            glfwSetWindowUserPointer(window, &app);
            installCallbacks(window);

            // Панель встраивается после наших колбэков и передаёт им события дальше.
            Ui ui;
            bool uiOk = ui.init(window, gpu);
            if (!uiOk) std::cerr << "панель ImGui не запустилась, работаем без неё\n";

            rf::gpu::Renderer renderer(gpu);
            std::string& status = app.status;
            std::string module;  // модуль ω последней корректной формулы
            auto lastPoll = std::chrono::steady_clock::now() - std::chrono::seconds(1);

            // Собирает шейдер вида mode для текущего модуля ω. false — шейдер не собрался,
            // остаётся прежний пайплайн и прежний вид.
            auto applyShader = [&](ViewMode mode) {
                std::string shader = mode == ViewMode::Plane ? emitter->assemblePlaneShader(module)
                                                             : emitter->assembleRenderShader(module);
                if (dump) std::cout << shader << "\n";
                std::string shaderErr = renderer.setShader(shader);
                if (!shaderErr.empty()) {
                    std::cerr << "шейдер не собран (это ошибка генератора, сообщите о ней):\n" << shaderErr << "\n";
                    app.diagnostics = "шейдер не собран (ошибка генератора):\n" + shaderErr;
                    return false;
                }
                app.shown = mode;
                app.shader = std::move(shader);
                return true;
            };

            auto currentUniforms = [&] {
                return app.shown == ViewMode::Plane ? rf::gpu::makePlaneUniforms(app.plane, gpu.width, gpu.height)
                                                    : rf::gpu::makeUniforms(app.view, gpu.width, gpu.height);
            };

            // Кадр без панели в PNG в текущем каталоге.
            auto saveFrame = [&] {
                std::time_t t = std::time(nullptr);
                std::tm local{};
#if defined(_WIN32)
                localtime_s(&local, &t);
#else
                localtime_r(&t, &local);
#endif
                char name[64];
                std::strftime(name, sizeof name, "rfrender_%Y%m%d_%H%M%S.png", &local);
                rf::Image image;
                std::string err = renderer.renderToImage(currentUniforms(), image);
                if (err.empty()) err = rf::writePng(name, image);
                app.lastSaved = err.empty() ? "сохранено: " + fs::absolute(name).string() : "не сохранено: " + err;
                std::cout << app.lastSaved << "\n";
            };

            while (!glfwWindowShouldClose(window)) {
                glfwPollEvents();
                if (gpu.width == 0 || gpu.height == 0) {  // окно свёрнуто: не крутим цикл впустую
                    glfwWaitEventsTimeout(0.1);
                    continue;
                }

                bool titleDirty = false;
                if (app.modeChangeRequested) {
                    app.modeChangeRequested = false;
                    if (!module.empty()) applyShader(app.requested);
                    titleDirty = true;
                }

                auto now = std::chrono::steady_clock::now();
                if (app.reloadRequested || now - lastPoll > std::chrono::milliseconds(250)) {
                    lastPoll = now;
                    if (app.reloadRequested) source->forceReload();
                    app.reloadRequested = false;
                    titleDirty = true;

                    if (auto text = source->poll()) {
                        rf::CompileResult result = rf::compile(*text);
                        app.formulaText = *text;
                        app.diagnostics.clear();
                        for (const auto& d : result.diagnostics.all()) {
                            std::string msg = rf::formatDiagnostic(d, *text);
                            std::cerr << msg << "\n";
                            app.diagnostics += msg + "\n";
                        }
                        if (result.ok()) {
                            std::string previous = module;
                            auto previousUsed = app.used;
                            module = emitter->emitModule(*result.function, {});
                            app.used = rf::ir::usedCoordinates(*result.function);
                            if (applyShader(rf::gpu::resolveViewMode(app.requested, app.used))) {
                                app.opCount = result.function->code.size();
                                app.formulaOk = true;
                                status = "ok, операций: " + std::to_string(app.opCount);
                                std::cout << "формула применена (" << status << ")\n";
                            } else {
                                module = previous;
                                app.used = previousUsed;
                                app.formulaOk = false;
                                status = "ошибка генератора, показана прежняя формула";
                            }
                        } else {
                            app.formulaOk = false;
                            status = "ошибка в формуле, показана прежняя";
                        }
                    } else if (!source->lastError().empty()) {
                        status = source->lastError();
                        app.formulaOk = false;
                    }
                }
                if (app.saveRequested) {
                    app.saveRequested = false;
                    saveFrame();
                }
                if (titleDirty) {
                    std::string title = "rfrender — " + source->displayName() + " — " + status + " — " +
                                        viewDescription(app.shown, app);
                    glfwSetWindowTitle(window, title.c_str());
                }

                if (uiOk) {
                    ui.frame(app);
                    renderer.draw(currentUniforms(), [&](WGPUCommandEncoder enc, WGPUTexture tex) { ui.render(enc, tex); });
                } else {
                    renderer.draw(currentUniforms());
                }
            }
        }
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
