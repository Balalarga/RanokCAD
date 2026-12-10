#include "rf/ui/ui.hpp"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_wgpu.h>
#include <webgpu/wgpu.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "rf/builtins.hpp"

namespace rf::ui {

using namespace rf::gpu;  // панель редактирует настройки вида из rf_gpu

extern const unsigned char kUiFontData[];
extern const unsigned int kUiFontSize;

namespace {

// ---- Цвета: в настройках линейные (как в шейдере), в панели — sRGB (как на экране) ----

float toSrgb(float l) {
    l = std::clamp(l, 0.0f, 1.0f);
    return l <= 0.0031308f ? 12.92f * l : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
}
float toLinear(float s) {
    s = std::clamp(s, 0.0f, 1.0f);
    return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
}

bool colorEdit(const char* label, Rgb& c) {
    float v[3] = {toSrgb(c.r), toSrgb(c.g), toSrgb(c.b)};
    if (!ImGui::ColorEdit3(label, v, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_PickerHueWheel)) return false;
    c = {toLinear(v[0]), toLinear(v[1]), toLinear(v[2])};
    return true;
}

// ---- Раскрытие разделов для снимков панели без мыши -----------------------------------
// RF_UI_EXPAND — список меток через запятую (formula, 3d, 2d, save, help, system):
// эти разделы (и все подразделы в них) открыты при запуске, остальные закрыты.
// Нужен для отладки и документации: снять панель целиком без управления мышью.

std::string g_expand;  // пусто — обычное поведение

std::string envString(const char* name) {
#if defined(_MSC_VER)
    char* v = nullptr;
    size_t n = 0;
    std::string s;
    if (_dupenv_s(&v, &n, name) == 0 && v) s = v;
    std::free(v);
    return s;
#else
    const char* v = std::getenv(name);
    return v ? v : "";
#endif
}

bool expandRequested(const char* token) {
    if (g_expand.empty()) return false;
    std::string list = "," + g_expand + ",";
    return list.find("," + std::string(token) + ",") != std::string::npos;
}

bool header(const char* label, const char* token, bool defaultOpen = false) {
    if (!g_expand.empty()) ImGui::SetNextItemOpen(expandRequested(token), ImGuiCond_Once);
    return ImGui::CollapsingHeader(label, defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
}

bool node(const char* label) {
    if (!g_expand.empty()) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    return ImGui::TreeNode(label);
}

// Подсказка «(?)» рядом с элементом.
void hint(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void bullet(const char* text) {
    ImGui::Bullet();
    ImGui::TextWrapped("%s", text);
}

// Строка «клавиша — действие» для таблиц управления.
void keyRow(const char* key, const char* action) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.45f, 1.0f), "%s", key);
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", action);
}

bool beginKeyTable(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("Клавиша", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9.0f);
    ImGui::TableSetupColumn("Действие", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

const char* compilerName() {
#if defined(__clang__)
    return "Clang " __clang_version__;
#elif defined(_MSC_VER)
    static char buf[32];
    std::snprintf(buf, sizeof buf, "MSVC %d", _MSC_VER);
    return buf;
#elif defined(__GNUC__)
    return "GCC " __VERSION__;
#else
    return "?";
#endif
}

const char* formatName(WGPUTextureFormat f) {
    switch (f) {
        case WGPUTextureFormat_BGRA8Unorm: return "BGRA8Unorm";
        case WGPUTextureFormat_BGRA8UnormSrgb: return "BGRA8UnormSrgb";
        case WGPUTextureFormat_RGBA8Unorm: return "RGBA8Unorm";
        case WGPUTextureFormat_RGBA8UnormSrgb: return "RGBA8UnormSrgb";
        default: return "другой";
    }
}

// ---- Справка ------------------------------------------------------------------------

void helpSection() {
    if (node("Как пользоваться")) {
        bullet("Формула ω(x, y, z) пишется в текстовом файле .rf. Откройте его в любом редакторе и "
               "сохраните — картинка обновится сама (файл проверяется 4 раза в секунду). F5 — перечитать "
               "файл принудительно.");
        bullet("Соглашение Рвачёва: ω > 0 внутри тела, ω < 0 снаружи, поверхность — ω = 0. Ось z — вверх.");
        bullet("Ошибки в формуле показываются в разделе «Формула» и в консоли, с местом ошибки; на экране "
               "остаётся последняя правильная формула.");
        bullet("Два вида: 3D — трассировка лучей; 2D — значения ω на плоскости сечения. Формула без z "
               "сразу открывается в 2D. Переключение — Tab или кнопки вверху панели.");
        bullet("Примеры формул лежат в каталоге examples рядом с программой.");
        ImGui::TreePop();
    }
    if (node("Язык формул")) {
        if (ImGui::BeginTable("lang", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Запись", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9.0f);
            ImGui::TableSetupColumn("Смысл", ImGuiTableColumnFlags_WidthStretch);
            keyRow("a & b", "R-конъюнкция (пересечение): a + b − √(a² + b²)");
            keyRow("a | b", "R-дизъюнкция (объединение): a + b + √(a² + b²)");
            keyRow("!a", "R-отрицание (дополнение): −a");
            keyRow("+ - * /", "арифметика; умножение пишется явно: 2*x");
            keyRow("a ^ b", "степень, правоассоциативна; −x^2 = −(x^2). x^n с целым |n| ≤ 32 "
                            "раскрывается в умножения и верно для отрицательных x");
            keyRow("let a = …;", "именованное подвыражение; видно только ниже объявления");
            keyRow("# …", "комментарий до конца строки");
            ImGui::EndTable();
        }
        ImGui::TextWrapped("Приоритет от низшего: |, &, + −, * /, унарные − !, ^. Последнее выражение файла — ω.");
        ImGui::TextWrapped("Где функция не определена (sqrt от отрицательного и т. п.), точка считается внешней.");
        ImGui::TreePop();
    }
    if (node("Встроенные функции и константы")) {
        if (ImGui::BeginTable("fns", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Функция", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9.0f);
            ImGui::TableSetupColumn("Смысл", ImGuiTableColumnFlags_WidthStretch);
            static const char* const kArgs[] = {"()", "(a)", "(a, b)", "(a, lo, hi)"};
            for (const auto& b : rf::builtins()) {
                std::string sig = std::string(b.name) + (b.arity >= 0 && b.arity <= 3 ? kArgs[b.arity] : "(…)");
                if (b.name == "atan2") sig = "atan2(y, x)";
                keyRow(sig.c_str(), std::string(b.semantics).c_str());
            }
            for (const auto& c : rf::constants()) {
                char v[64];
                std::snprintf(v, sizeof v, "константа = %.15g", c.value);
                keyRow(std::string(c.name).c_str(), v);
            }
            keyRow("x  y  z", "координаты точки");
            ImGui::EndTable();
        }
        ImGui::TreePop();
    }
    if (node("Управление")) {
        ImGui::SeparatorText("Оба вида");
        if (beginKeyTable("keys_common")) {
            keyRow("F1", "показать или скрыть эту панель");
            keyRow("Tab", "переключить 2D / 3D");
            keyRow("F5", "перечитать файл формулы");
            keyRow("R", "сбросить вид (камеру или плоскость)");
            keyRow("Esc", "выход");
            ImGui::EndTable();
        }
        ImGui::SeparatorText("3D");
        if (beginKeyTable("keys_3d")) {
            keyRow("левая кнопка", "вращение камеры вокруг начала координат");
            keyRow("колесо", "приближение и отдаление");
            keyRow("[  ]", "вдвое меньше / больше шагов по лучу (качество и скорость)");
            keyRow("−  =", "уменьшить / увеличить радиус области поиска");
            ImGui::EndTable();
        }
        ImGui::SeparatorText("2D");
        if (beginKeyTable("keys_2d")) {
            keyRow("левая кнопка", "сдвиг плоскости на экране");
            keyRow("колесо", "масштаб относительно точки под курсором");
            keyRow("X  Y  Z", "ось, перпендикулярно которой режет плоскость");
            keyRow("PgUp  PgDn", "сдвинуть плоскость сечения");
            keyRow("Home", "плоскость через начало координат");
            keyRow("−  =", "масштаб цветовой карты ω");
            keyRow("G", "координатная сетка");
            ImGui::EndTable();
        }
        ImGui::TextDisabled("Пока курсор над панелью, мышь и клавиатура управляют панелью.");
        ImGui::TreePop();
    }
    if (node("Командная строка")) {
        if (beginKeyTable("cli")) {
            keyRow("ФАЙЛ.rf", "следить за файлом формулы");
            keyRow("-e \"ФОРМУЛА\"", "формула прямо в командной строке");
            keyRow("--2d | --3d", "вид при запуске (по умолчанию — по наличию z)");
            keyRow("--bounds R", "3D: радиус области поиска");
            keyRow("--steps N", "3D: шагов по лучу");
            keyRow("--yaw --pitch", "3D: углы камеры, радианы");
            keyRow("--distance D", "3D: расстояние камеры");
            keyRow("--slice z=C", "2D: плоскость сечения");
            keyRow("--center U,V", "2D: точка в центре экрана");
            keyRow("--extent H", "2D: половина видимой высоты");
            keyRow("--color-scale S", "2D: масштаб цветовой карты");
            keyRow("--no-grid", "2D: без сетки");
            keyRow("--png ФАЙЛ", "кадр в PNG без окна (с --size ШxВ, --bench N)");
            keyRow("--dump", "печатать шейдер WGSL");
            ImGui::EndTable();
        }
        ImGui::TreePop();
    }
}

}  // namespace

// ---- Жизненный цикл -----------------------------------------------------------------

Ui::~Ui() {
    if (!initialized_) return;
    ImGui_ImplWGPU_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

bool Ui::init(GLFWwindow* window, GpuContext& gpu) {
    gpu_ = &gpu;
    g_expand = envString("RF_UI_EXPAND");
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // положение панели не сохраняем в файл рядом с программой
    // Навигация по панели с клавиатуры выключена намеренно: с ней панель забирает клавиатуру
    // всякий раз, когда она в фокусе, и горячие клавиши окна (Tab, R, X…) перестают работать.
    // Без неё клавиатура уходит в панель только при вводе текста (Ctrl+щелчок по полю).

    float xs = 1.0f, ys = 1.0f;
    glfwGetWindowContentScale(window, &xs, &ys);
    float scale = std::max(1.0f, ys);

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.Colors[ImGuiCol_WindowBg].w = 0.92f;
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;

    // Шрифт с кириллицей; данные принадлежат программе, атлас их не освобождает.
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kUiFontData), static_cast<int>(kUiFontSize), 16.0f,
                                   &cfg);

    if (!ImGui_ImplGlfw_InitForOther(window, true)) return false;
    ImGui_ImplWGPU_InitInfo info;
    info.Device = gpu.device;
    info.NumFramesInFlight = 3;
    info.RenderTargetFormat = gpu.uiFormat;
    info.DepthStencilFormat = WGPUTextureFormat_Undefined;
    if (!ImGui_ImplWGPU_Init(&info)) return false;
    initialized_ = true;
    return true;
}

bool Ui::wantsMouse() { return ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse; }
bool Ui::wantsKeyboard() { return ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureKeyboard; }

void Ui::frame(AppState& state) {
    ImGui_ImplWGPU_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    if (state.uiVisible) {
        buildPanel(state);
    } else {
        // Подсказка в углу, чтобы панель можно было найти.
        ImGui::SetNextWindowPos(ImVec2(8, 8));
        ImGui::SetNextWindowBgAlpha(0.45f);
        ImGui::Begin("##hint", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoNav);
        ImGui::TextUnformatted("F1 — панель");
        ImGui::End();
    }
    ImGui::Render();
}

void Ui::render(WGPUCommandEncoder encoder, WGPUTexture target) {
    ImDrawData* data = ImGui::GetDrawData();
    if (!data || data->CmdListsCount == 0) return;

    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    vd.format = gpu_->uiFormat;
    vd.dimension = WGPUTextureViewDimension_2D;
    vd.mipLevelCount = 1;
    vd.arrayLayerCount = 1;
    WGPUTextureView view = wgpuTextureCreateView(target, &vd);

    WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view = view;
    color.loadOp = WGPULoadOp_Load;  // поверх уже нарисованного кадра
    color.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor pd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    pd.colorAttachmentCount = 1;
    pd.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &pd);
    ImGui_ImplWGPU_RenderDrawData(data, pass);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuTextureViewRelease(view);
}

// ---- Панель ---------------------------------------------------------------------------

void Ui::buildPanel(AppState& s) {
    ImGuiIO& io = ImGui::GetIO();
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(em * 30.0f, io.DisplaySize.y - 20.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("rfrender  (F1 — скрыть)", &s.uiVisible)) {
        ImGui::End();
        return;
    }

    // ---- Шапка: состояние, вид, частота кадров ----
    ImVec4 statusColor = s.formulaOk ? ImVec4(0.55f, 0.85f, 0.55f, 1.0f) : ImVec4(0.95f, 0.55f, 0.45f, 1.0f);
    // Поля ввода — по ширине окна за вычетом места под подписи справа.
    ImGui::PushItemWidth(-em * 11.0f);

    ImGui::TextColored(statusColor, "%s", s.status.c_str());
    ImGui::TextDisabled("%s", s.sourceName.c_str());

    int mode = s.shown == ViewMode::Plane ? 1 : 0;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Вид:");
    ImGui::SameLine();
    bool modeClicked = ImGui::RadioButton("3D — трассировка лучей", &mode, 0);
    ImGui::SameLine();
    modeClicked |= ImGui::RadioButton("2D — сечение", &mode, 1);
    if (modeClicked) {
        ViewMode want = mode == 1 ? ViewMode::Plane : ViewMode::Space;
        if (want != s.shown) {
            s.requested = want;
            s.modeChangeRequested = true;
        }
    }
    hint("Tab — то же самое. Формула без z открывается в 2D сама.");
    ImGui::Text("%.0f кадр/с  (%.2f мс)   %u × %u", io.Framerate, 1000.0f / std::max(io.Framerate, 1e-3f),
                gpu_ ? gpu_->width : 0u, gpu_ ? gpu_->height : 0u);
    ImGui::Separator();

    // ---- Формула ----
    if (header("Формула", "formula", true)) {
        if (ImGui::Button("Перечитать (F5)")) s.reloadRequested = true;
        ImGui::SameLine();
        if (ImGui::Button("Скопировать шейдер WGSL")) ImGui::SetClipboardText(s.shader.c_str());
        hint("Текст текущего шейдера попадёт в буфер обмена — удобно для отладки генератора.");
        ImGui::Text("Инструкций IR: %zu", s.opCount);
        ImGui::Text("Зависит от: %s%s%s%s", s.used[0] ? "x " : "", s.used[1] ? "y " : "", s.used[2] ? "z " : "",
                    (s.used[0] || s.used[1] || s.used[2]) ? "" : "ни от чего (постоянная)");
        if (!s.diagnostics.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, s.formulaOk ? ImVec4(0.95f, 0.85f, 0.45f, 1.0f)
                                                             : ImVec4(1.0f, 0.55f, 0.45f, 1.0f));
            ImGui::TextWrapped("%s", s.diagnostics.c_str());
            ImGui::PopStyleColor();
        }
        if (node("Текст формулы")) {
            ImGui::BeginChild("formula", ImVec2(0, em * 8.0f), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_HorizontalScrollbar);
            ImGui::TextUnformatted(s.formulaText.c_str());
            ImGui::EndChild();
            ImGui::TreePop();
        }
    }

    // ---- Параметры 3D ----
    if (s.shown == ViewMode::Space && header("Параметры 3D", "3d", true)) {
        ViewSettings& v = s.view;
        ImGui::SeparatorText("Камера");
        ImGui::SliderAngle("Азимут", &v.camera.yaw, -180.0f, 180.0f, "%.0f°");
        ImGui::SliderAngle("Высота", &v.camera.pitch, -88.8f, 88.8f, "%.0f°");
        ImGui::SliderFloat("Расстояние", &v.camera.distance, 0.2f, 200.0f, "%.3g", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderAngle("Угол обзора", &v.camera.fovY, 10.0f, 120.0f, "%.0f°");
        if (ImGui::Button("Сбросить камеру (R)")) v.camera = s.initialView.camera;

        ImGui::SeparatorText("Поиск поверхности");
        ImGui::SliderFloat("Радиус области", &v.bounds, 0.25f, 1000.0f, "%.3g", ImGuiSliderFlags_Logarithmic);
        hint("Поверхность ищется только внутри шара этого радиуса с центром в начале координат.");
        ImGui::SliderInt("Шагов по лучу", &v.steps, 16, 4096, "%d", ImGuiSliderFlags_Logarithmic);
        hint("Больше шагов — точнее на тонких деталях, но медленнее. Клавиши [ и ].");
        ImGui::SliderInt("Итераций уточнения", &v.bisection, 4, 40);
        hint("Бисекция точки пересечения после найденной смены знака.");
        ImGui::Checkbox("Поиск «почти промахов»", &v.nearMissSearch);
        hint("Ловит стенки тоньше шага и лучи у силуэта: между шагами ищется максимум ω. "
             "Выключите, чтобы увидеть зубцы на тонких стенках (например, на гироиде).");

        ImGui::SeparatorText("Освещение");
        Look3D& l = v.look;
        ImGui::SliderFloat("Свет: азимут", &l.lightAzimuthDeg, -180.0f, 180.0f, "%.0f°");
        ImGui::SliderFloat("Свет: высота", &l.lightElevationDeg, -90.0f, 90.0f, "%.0f°");
        ImGui::SliderFloat("Фоновое", &l.ambient, 0.0f, 1.5f);
        ImGui::SliderFloat("Рассеянное", &l.diffuse, 0.0f, 1.5f);
        ImGui::SliderFloat("Подсветка взглядом", &l.facing, 0.0f, 1.5f);
        hint("Добавка, растущая там, где поверхность смотрит на камеру.");

        ImGui::SeparatorText("Цвета");
        colorEdit("Лицевая сторона", l.front);
        colorEdit("Изнанка", l.back);
        hint("Видна, когда камера внутри тела.");
        colorEdit("Фон внизу", l.skyLow);
        colorEdit("Фон вверху", l.skyHigh);
        if (ImGui::Button("Сбросить свет и цвета")) l = Look3D{};
        ImGui::SameLine();
        if (ImGui::Button("Сбросить всё 3D")) v = s.initialView;
    }

    // ---- Параметры 2D ----
    if (s.shown == ViewMode::Plane && header("Параметры 2D", "2d", true)) {
        PlaneSettings& p = s.plane;
        ImGui::SeparatorText("Плоскость сечения");
        static const char* const kAxes[] = {"x = c  (на экране y, z)", "y = c  (на экране x, z)",
                                            "z = c  (на экране x, y)"};
        if (ImGui::Combo("Сечение", &p.axis, kAxes, 3)) p.centerU = p.centerV = 0.0f;
        hint("Клавиши X, Y, Z. Ось z на экране всегда направлена вверх.");
        ImGui::DragFloat("c", &p.slice, p.halfHeight / 200.0f, 0.0f, 0.0f, "%.4g");
        hint("PageUp / PageDown — сдвиг плоскости, Home — через 0.");
        if (!s.used[p.axis])
            ImGui::TextDisabled("Формула не зависит от %s: положение плоскости ни на что не влияет.",
                                axisName(p.axis));
        if (ImGui::Button("Через начало координат (Home)")) p.slice = 0.0f;

        ImGui::SeparatorText("Область на экране");
        float c[2] = {p.centerU, p.centerV};
        if (ImGui::DragFloat2("Центр", c, p.halfHeight / 200.0f, 0.0f, 0.0f, "%.4g")) {
            p.centerU = c[0];
            p.centerV = c[1];
        }
        hint("Перетаскивание левой кнопкой мыши.");
        ImGui::SliderFloat("Полувысота", &p.halfHeight, 1e-3f, 1e3f, "%.4g", ImGuiSliderFlags_Logarithmic);
        hint("Половина видимой высоты в единицах мира; колесо мыши меняет её у курсора.");
        if (gpu_ && gpu_->height) {
            float wpp = worldPerPixel(p, gpu_->height);
            ImGui::TextDisabled("%.3g единиц на пиксель, шаг сетки %.3g", wpp, gridStep(wpp, p.gridMinPixels));
        }
        if (ImGui::Button("Сбросить вид (R)")) {
            p.centerU = s.initialPlane.centerU;
            p.centerV = s.initialPlane.centerV;
            p.halfHeight = s.initialPlane.halfHeight;
        }

        ImGui::SeparatorText("Цветовая карта ω");
        ImGui::SliderFloat("Масштаб", &p.colorScale, 1e-4f, 1e4f, "%.3g", ImGuiSliderFlags_Logarithmic);
        hint("При |ω| = масштаб цвет насыщен на ~63%. Клавиши − и =.");
        ImGui::SliderFloat("Светлота у границы", &p.paleness, 0.0f, 1.0f);
        hint("Доля белого в цвете при ω ≈ 0: подчёркивает, где проходит граница.");
        colorEdit("Внутри (ω > 0)", p.inside);
        colorEdit("Снаружи (ω < 0)", p.outside);

        ImGui::SeparatorText("Граница ω = 0");
        ImGui::Checkbox("Рисовать линию", &p.boundary);
        ImGui::SliderFloat("Толщина, пикс.", &p.lineWidth, 0.5f, 8.0f, "%.1f");
        colorEdit("Цвет линии", p.line);

        ImGui::SeparatorText("Сетка и оси");
        ImGui::Checkbox("Сетка и оси (G)", &p.grid);
        ImGui::SliderFloat("Мин. шаг, пикс.", &p.gridMinPixels, 20.0f, 300.0f, "%.0f");
        hint("Шаг сетки выбирается из ряда 1, 2, 5 × 10ⁿ так, чтобы линии были не чаще этого.");
        ImGui::SliderFloat("Сетка: непрозрачность", &p.gridOpacity, 0.0f, 1.0f);
        ImGui::SliderFloat("Оси: непрозрачность", &p.axesOpacity, 0.0f, 1.0f);
        colorEdit("Цвет сетки", p.gridColor);

        if (ImGui::Button("Сбросить цвета")) {
            PlaneSettings d;
            p.colorScale = d.colorScale;
            p.paleness = d.paleness;
            p.inside = d.inside;
            p.outside = d.outside;
            p.line = d.line;
            p.lineWidth = d.lineWidth;
            p.gridColor = d.gridColor;
            p.gridOpacity = d.gridOpacity;
            p.axesOpacity = d.axesOpacity;
            p.gridMinPixels = d.gridMinPixels;
        }
        ImGui::SameLine();
        if (ImGui::Button("Сбросить всё 2D")) p = s.initialPlane;
    }

    // ---- Кадр ----
    if (header("Сохранение кадра", "save")) {
        if (ImGui::Button("Сохранить PNG")) s.saveRequested = true;
        hint("Кадр без панели, в размере окна, в текущий каталог: rfrender_ГГГГММДД_ЧЧММСС.png");
        if (!s.lastSaved.empty()) ImGui::TextWrapped("%s", s.lastSaved.c_str());
        ImGui::TextDisabled("Без окна: rfrender ФАЙЛ.rf --png out.png --size 1920x1080");
    }

    // ---- Справка ----
    if (header("Справка", "help")) helpSection();

    // ---- Система ----
    if (header("Система", "system")) {
        if (gpu_) {
            ImGui::TextWrapped("GPU: %s", gpu_->adapterDescription.c_str());
            ImGui::Text("Формат кадра: %s, интерфейс: %s", formatName(gpu_->format), formatName(gpu_->uiFormat));
        }
        uint32_t v = wgpuGetVersion();
        ImGui::Text("wgpu-native %u.%u.%u.%u", (v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
        ImGui::Text("Dear ImGui %s", IMGUI_VERSION);
        ImGui::Text("Компилятор: %s", compilerName());
        ImGui::Text("Шейдер: %zu байт WGSL, uniform-буфер %zu байт", s.shader.size(), sizeof(RenderUniforms));
    }

    ImGui::PopItemWidth();
    ImGui::End();
}

}  // namespace rf::ui
