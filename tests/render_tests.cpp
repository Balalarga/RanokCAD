// GPU-тесты: формула → шейдер → кадр во внеэкранной текстуре → проверка пикселей.
// Нужна видеокарта (или программный адаптер Vulkan/D3D12). Без GPU тесты
// пропускаются с кодом 77 (CTest видит его как SKIP).
//
// Проверяются свойства картинки, которые можно посчитать заранее (размер силуэта,
// направление осей, детерминизм), а не совпадение с эталонными PNG: эталоны
// разошлись бы между видеокартами и драйверами.
//
// Классификация пикселей опирается на цвета шаблонов шейдера: в 3D фон серо-синий
// (синий канал больше красного), лицевая сторона тела — тёплая (красный больше синего);
// в 2D цветовая карта ω тёплая внутри (ω > 0) и холодная снаружи.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "rf/gpu/offscreen.hpp"
#include "rf/image/png_writer.hpp"
#include "test_framework.hpp"

namespace {

namespace fs = std::filesystem;
using rf::Image;
using rf::gpu::PlaneSettings;
using rf::gpu::Scene;
using rf::gpu::ViewMode;
using rf::gpu::ViewSettings;

rf::gpu::OffscreenRenderer* g_gpu = nullptr;

bool isSurface(const uint8_t* p) { return p[0] > p[2] + 8; }
bool isBackground(const uint8_t* p) { return p[2] > p[0]; }

Image render(const std::string& formula, ViewMode mode, const Scene& scene, uint32_t w, uint32_t h) {
    Image img;
    std::string err = g_gpu->setFormula(formula, mode);
    if (!err.empty()) {
        std::cerr << "  формула «" << formula << "»: " << err << "\n";
        return img;
    }
    err = g_gpu->render(scene, w, h, img);
    if (!err.empty()) std::cerr << "  рендер: " << err << "\n";
    return img;
}

// 3D-кадр (вид задан явно: формулы вроде «-1» без z иначе открылись бы в 2D).
Image shot(const std::string& formula, const ViewSettings& view = {}, uint32_t w = 256, uint32_t h = 256) {
    return render(formula, ViewMode::Space, Scene{view, {}}, w, h);
}

// 2D-кадр: сечение плоскостью.
Image shotPlane(const std::string& formula, const PlaneSettings& plane = {}, uint32_t w = 256, uint32_t h = 256) {
    return render(formula, ViewMode::Plane, Scene{{}, plane}, w, h);
}

size_t countSurface(const Image& img) {
    size_t n = 0;
    for (uint32_t y = 0; y < img.height; ++y)
        for (uint32_t x = 0; x < img.width; ++x) n += isSurface(img.pixel(x, y)) ? 1 : 0;
    return n;
}

// Ширина непрерывного участка тела на строке y (или столбце x), в пикселях.
int extentOnRow(const Image& img, uint32_t y) {
    int first = -1, last = -1;
    for (uint32_t x = 0; x < img.width; ++x)
        if (isSurface(img.pixel(x, y))) {
            if (first < 0) first = int(x);
            last = int(x);
        }
    return first < 0 ? 0 : last - first + 1;
}
int extentOnColumn(const Image& img, uint32_t x) {
    int first = -1, last = -1;
    for (uint32_t y = 0; y < img.height; ++y)
        if (isSurface(img.pixel(x, y))) {
            if (first < 0) first = int(y);
            last = int(y);
        }
    return first < 0 ? 0 : last - first + 1;
}

// Сохраняет кадр рядом с тестами, если задана переменная RF_TEST_IMAGES (каталог):
// удобно посмотреть глазами, что увидел тест.
void maybeSave(const Image& img, const std::string& name) {
    const char* dir = std::getenv("RF_TEST_IMAGES");
    if (!dir || !*dir || img.rgba.empty()) return;
    std::error_code ec;
    fs::create_directories(dir, ec);
    rf::writePng(fs::path(dir) / (name + ".png"), img);
}

// ---- Тесты ---------------------------------------------------------------------

TEST(sphere_silhouette_matches_projection) {
    // Шар радиуса 1, камера на расстоянии d смотрит в центр: угловой радиус asin(1/d),
    // радиус силуэта в пикселях = tan(asin(1/d)) / tan(fov/2) * (высота/2).
    ViewSettings v;
    Image img = shot("1 - x^2 - y^2 - z^2", v);
    CHECK(img.width == 256 && img.height == 256);
    if (img.rgba.empty()) return;
    maybeSave(img, "sphere");

    double ang = std::asin(1.0 / v.camera.distance);
    double expected = 2.0 * std::tan(ang) / std::tan(v.camera.fovY * 0.5) * (img.height / 2.0);
    int row = extentOnRow(img, img.height / 2);
    int col = extentOnColumn(img, img.width / 2);
    CHECK(std::fabs(row - expected) <= 2.0);
    CHECK(std::fabs(col - expected) <= 2.0);
    CHECK(isSurface(img.pixel(img.width / 2, img.height / 2)));
    CHECK(isBackground(img.pixel(0, 0)));
    CHECK(isBackground(img.pixel(img.width - 1, img.height - 1)));
}

TEST(aspect_ratio_keeps_sphere_round) {
    Image img = shot("1 - x^2 - y^2 - z^2", {}, 400, 200);
    if (img.rgba.empty()) { CHECK(false); return; }
    int row = extentOnRow(img, img.height / 2);
    int col = extentOnColumn(img, img.width / 2);
    CHECK(std::abs(row - col) <= 2);
}

TEST(empty_body_gives_only_background) {
    Image img = shot("-1");
    if (img.rgba.empty()) { CHECK(false); return; }
    CHECK(countSurface(img) == 0);
}

TEST(z_axis_points_up) {
    // Шар над началом координат должен оказаться в верхней половине кадра.
    Image img = shot("0.25 - x^2 - y^2 - (z - 1)^2");
    if (img.rgba.empty()) { CHECK(false); return; }
    maybeSave(img, "z_up");
    double sumY = 0;
    size_t n = 0;
    for (uint32_t y = 0; y < img.height; ++y)
        for (uint32_t x = 0; x < img.width; ++x)
            if (isSurface(img.pixel(x, y))) {
                sumY += y;
                ++n;
            }
    CHECK(n > 0);
    if (n) CHECK(sumY / double(n) < img.height * 0.4);
}

TEST(body_without_boundary_shows_no_surface) {
    // Всё пространство внутри тела: луч входит в область поиска уже внутри,
    // смены знака нет, рисовать нечего.
    Image img = shot("1");
    if (img.rgba.empty()) { CHECK(false); return; }
    CHECK(countSurface(img) == 0);
}

TEST(bounds_clip_the_search_region) {
    // Шар с центром (2.5, 0, 0) радиуса 0.8 лежит при |p| от 1.7 до 3.3.
    // При области поиска радиуса 3 он виден, при радиусе 1.5 — нет.
    const char* f = "0.64 - (x - 2.5)^2 - y^2 - z^2";
    ViewSettings v;
    v.bounds = 3.0f;
    Image inside = shot(f, v);
    v.bounds = 1.5f;
    Image outside = shot(f, v);
    if (inside.rgba.empty() || outside.rgba.empty()) { CHECK(false); return; }
    CHECK(countSurface(inside) > 100);
    CHECK(countSurface(outside) == 0);
}

TEST(rendering_is_deterministic) {
    Image a = shot("(1 - x^2 - y^2 - z^2) & (z + 0.3)");
    Image b = shot("(1 - x^2 - y^2 - z^2) & (z + 0.3)");
    CHECK(!a.rgba.empty());
    CHECK(a.rgba == b.rgba);
}

// Доля пикселей, у которых хотя бы один канал отличается больше чем на threshold.
// Если задан RF_TEST_IMAGES, сохраняет карту различий (белое — отличается).
double fractionDifferent(const Image& a, const Image& b, int threshold, const std::string& diffName = {}) {
    if (a.width != b.width || a.height != b.height || a.rgba.empty()) return 1.0;
    Image diff = a;
    size_t n = 0;
    for (size_t i = 0; i < a.rgba.size(); i += 4) {
        int d = 0;
        for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(a.rgba[i + c]) - int(b.rgba[i + c])));
        bool differs = d > threshold;
        n += differs ? 1 : 0;
        for (int c = 0; c < 3; ++c) diff.rgba[i + c] = differs ? 255 : 0;
    }
    if (!diffName.empty()) maybeSave(diff, diffName);
    return double(n) / double(size_t(a.width) * a.height);
}

std::string readExample(const char* name) {
    std::ifstream f(fs::path(RF_EXAMPLES_DIR) / name, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Постоянный шаг проскакивает участки луча внутри тела короче шага: на тонких стенках
// появляются зубцы. Эталон — тот же кадр с 4096 шагами на той же видеокарте.
// Сравнение по цвету, а не по маске тело/фон: за проскоченной стенкой часто
// оказывается другая стенка, а не фон.
void checkMatchesFineMarch(const char* example, double maxFraction) {
    std::string text = readExample(example);
    ViewSettings coarse;
    ViewSettings fine;
    fine.steps = 4096;
    Image a = shot(text, coarse, 640, 400);
    Image b = shot(text, fine, 640, 400);
    std::string stem = fs::path(example).stem().string();
    maybeSave(a, "steps256_" + stem);
    maybeSave(b, "steps4096_" + stem);
    double frac = fractionDifferent(a, b, 24, "diff_" + stem);
    std::cout << "        " << stem << ": отличаются " << frac * 100.0 << "% пикселей\n";
    CHECK(frac <= maxFraction);
}

TEST(thin_walls_match_fine_march) {
    checkMatchesFineMarch("gyroid_ball.rf", 0.0001);
    checkMatchesFineMarch("cube_and_sphere.rf", 0.0001);
    checkMatchesFineMarch("torus.rf", 0.0001);
    checkMatchesFineMarch("sphere_with_hole.rf", 0.0001);
}

// ---- 2D: сечение плоскостью ------------------------------------------------------

// Только цветовая карта: без сетки и линии границы, чтобы считать пиксели по цвету.
PlaneSettings bare() {
    PlaneSettings p;
    p.grid = false;
    p.boundary = false;
    return p;
}

struct Blob {
    size_t count = 0;
    double cx = 0, cy = 0;  // центр масс в пикселях (x вправо, y вниз)
};

Blob warmBlob(const Image& img) {
    Blob b;
    for (uint32_t y = 0; y < img.height; ++y)
        for (uint32_t x = 0; x < img.width; ++x)
            if (isSurface(img.pixel(x, y))) {
                ++b.count;
                b.cx += x + 0.5;
                b.cy += y + 0.5;
            }
    if (b.count) {
        b.cx /= double(b.count);
        b.cy /= double(b.count);
    }
    return b;
}

TEST(plane_mode_is_chosen_when_formula_has_no_z) {
    CHECK(g_gpu->setFormula("1 - x^2 - y^2").empty());
    CHECK(g_gpu->mode() == ViewMode::Plane);
    CHECK(g_gpu->setFormula("1 - x^2 - y^2 - z^2").empty());
    CHECK(g_gpu->mode() == ViewMode::Space);
    CHECK(g_gpu->setFormula("1 - x^2 - y^2 - z^2", ViewMode::Plane).empty());
    CHECK(g_gpu->mode() == ViewMode::Plane);
    CHECK(g_gpu->setFormula("1 - x^2", ViewMode::Space).empty());
    CHECK(g_gpu->mode() == ViewMode::Space);
}

TEST(plane_disc_area_matches) {
    // Круг радиуса 1 при половине высоты 2 на кадре 256×256: 64 пикселя на единицу.
    Image img = shotPlane("1 - x^2 - y^2", bare());
    if (img.rgba.empty()) { CHECK(false); return; }
    maybeSave(img, "plane_disc");
    double expected = 3.14159265 * 64.0 * 64.0;
    Blob b = warmBlob(img);
    CHECK(std::fabs(double(b.count) - expected) <= expected * 0.01);
    CHECK(std::fabs(b.cx - 128.0) <= 0.5 && std::fabs(b.cy - 128.0) <= 0.5);
}

TEST(plane_axes_point_right_and_up) {
    // Круг с центром (1, 0.5): правее и выше центра кадра на 64 и 32 пикселя.
    Image img = shotPlane("0.09 - (x - 1)^2 - (y - 0.5)^2", bare());
    if (img.rgba.empty()) { CHECK(false); return; }
    Blob b = warmBlob(img);
    CHECK(b.count > 0);
    CHECK(std::fabs(b.cx - 192.0) <= 1.0);
    CHECK(std::fabs(b.cy - 96.0) <= 1.0);
}

TEST(plane_view_center_and_extent) {
    // Тот же круг, но центр вида в (1, 0.5) и половина высоты 1: круг в центре, вдвое крупнее.
    PlaneSettings p = bare();
    p.centerU = 1.0f;
    p.centerV = 0.5f;
    p.halfHeight = 1.0f;
    Image img = shotPlane("0.09 - (x - 1)^2 - (y - 0.5)^2", p);
    if (img.rgba.empty()) { CHECK(false); return; }
    Blob b = warmBlob(img);
    double expected = 3.14159265 * (0.3 * 128.0) * (0.3 * 128.0);
    CHECK(std::fabs(double(b.count) - expected) <= expected * 0.02);
    CHECK(std::fabs(b.cx - 128.0) <= 0.5 && std::fabs(b.cy - 128.0) <= 0.5);
}

TEST(slice_of_sphere_is_a_smaller_disc) {
    // Сечение шара радиуса 1 плоскостью z = 0.6 — круг радиуса 0.8.
    PlaneSettings p = bare();
    p.slice = 0.6f;
    Image img = shotPlane("1 - x^2 - y^2 - z^2", p);
    if (img.rgba.empty()) { CHECK(false); return; }
    maybeSave(img, "plane_slice");
    double expected = 3.14159265 * (0.8 * 64.0) * (0.8 * 64.0);
    CHECK(std::fabs(double(warmBlob(img).count) - expected) <= expected * 0.01);
}

TEST(vertical_slices_show_z_up) {
    // Плоскость y = 0: оси экрана (x, z). Шар с центром (1, 0, 0.5) — правее и выше центра.
    PlaneSettings py = bare();
    py.axis = 1;
    Image a = shotPlane("0.09 - (x - 1)^2 - y^2 - (z - 0.5)^2", py);
    // Плоскость x = 0: оси экрана (y, z). Шар с центром (0, 1, 0.5).
    PlaneSettings px = bare();
    px.axis = 0;
    Image b = shotPlane("0.09 - x^2 - (y - 1)^2 - (z - 0.5)^2", px);
    if (a.rgba.empty() || b.rgba.empty()) { CHECK(false); return; }
    for (const Image* img : {&a, &b}) {
        Blob bl = warmBlob(*img);
        CHECK(bl.count > 0);
        CHECK(std::fabs(bl.cx - 192.0) <= 1.0);
        CHECK(std::fabs(bl.cy - 96.0) <= 1.0);
    }
}

TEST(boundary_line_follows_zero_set) {
    PlaneSettings p = bare();
    p.boundary = true;
    Image img = shotPlane("1 - x^2 - y^2", p);
    if (img.rgba.empty()) { CHECK(false); return; }
    Image base = shotPlane("1 - x^2 - y^2", bare());
    if (base.rgba.empty()) { CHECK(false); return; }
    maybeSave(img, "plane_boundary");

    // Линия сглажена: покрытие пикселя α восстанавливаем из смешения в линейном цвете,
    // img = base·(1 − α) + line·α. Сумма α ≈ длина окружности × толщина (1.5 пикселя);
    // все заметно задетые пиксели лежат у окружности радиуса 64.
    auto lin = [](uint8_t c) {
        double s = c / 255.0;
        return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    const double line[3] = {0.08, 0.08, 0.10};
    double coverage = 0;
    size_t offCurve = 0;
    for (uint32_t y = 0; y < img.height; ++y)
        for (uint32_t x = 0; x < img.width; ++x) {
            const uint8_t* q = img.pixel(x, y);
            const uint8_t* b = base.pixel(x, y);
            double num = 0, den = 0;
            for (int c = 0; c < 3; ++c) {
                num += lin(b[c]) - lin(q[c]);
                den += lin(b[c]) - line[c];
            }
            double a = den > 1e-6 ? std::clamp(num / den, 0.0, 1.0) : 0.0;
            coverage += a;
            if (a > 0.1 && std::fabs(std::hypot(x + 0.5 - 128.0, y + 0.5 - 128.0) - 64.0) > 1.6) ++offCurve;
        }
    double expected = 2.0 * 3.14159265 * 64.0 * 1.5;
    std::cout << "        покрытие линии: " << coverage << " (ожидается ≈ " << expected << ")\n";
    CHECK(std::fabs(coverage - expected) <= expected * 0.15);
    CHECK(offCurve == 0);
}

TEST(grid_and_axes_are_drawn) {
    // ω = −1 всюду: ровный фон, видны только сетка и оси. Шаг сетки при 64 пикселях
    // на единицу — 1; ось x = 0 проходит между столбцами 127 и 128, линия x = 1 —
    // между 191 и 192, столбец 160 посередине между линиями.
    PlaneSettings on = bare();
    on.grid = true;
    Image img = shotPlane("-1", on);
    Image off = shotPlane("-1", bare());
    if (img.rgba.empty() || off.rgba.empty()) { CHECK(false); return; }
    maybeSave(img, "plane_grid");
    auto lum = [](const Image& im, uint32_t x, uint32_t y) {
        const uint8_t* q = im.pixel(x, y);
        return int(q[0]) + q[1] + q[2];
    };
    const uint32_t row = 40;  // далеко от горизонтальных линий сетки
    // Линия шириной в пиксель, лежащая между двумя столбцами, делит непрозрачность пополам.
    int axis = lum(img, 127, row), grid = lum(img, 191, row), between = lum(img, 160, row);
    CHECK(axis + 60 < between);  // ось заметно темнее фона
    CHECK(grid + 8 < between);   // бледная линия сетки всё же темнее фона
    CHECK(axis < grid);          // ось темнее линии сетки
    CHECK(lum(off, 127, row) == lum(off, 160, row));  // без сетки — ровный фон
}

TEST(all_examples_slice_through_origin) {
    for (const auto& entry : fs::directory_iterator(fs::path(RF_EXAMPLES_DIR))) {
        if (entry.path().extension() != ".rf") continue;
        std::ifstream f(entry.path(), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        PlaneSettings p;
        p.halfHeight = 3.0f;
        Image img = shotPlane(text, p, 320, 200);
        std::string name = entry.path().stem().string();
        maybeSave(img, "plane_" + name);
        size_t warm = warmBlob(img).count;
        // Сечение z = 0 каждого примера содержит и тело, и пустоту.
        CHECK(warm > img.width * img.height / 50);
        CHECK(warm < img.width * img.height * 49 / 50);
    }
}

TEST(invalid_formula_is_reported_not_rendered) {
    CHECK(!g_gpu->setFormula("2x").empty());
    CHECK(!g_gpu->setFormula("1 - q^2").empty());
}

TEST(all_examples_render) {
    fs::path dir = RF_EXAMPLES_DIR;
    int seen = 0;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() != ".rf") continue;
        ++seen;
        std::ifstream f(entry.path(), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Image img = shot(text, {}, 320, 200);
        std::string name = entry.path().stem().string();
        maybeSave(img, "example_" + name);
        size_t surface = countSurface(img);
        if (img.rgba.empty() || surface < img.width * img.height / 50)
            std::cerr << "  пример " << name << ": пикселей тела " << surface << "\n";
        CHECK(!img.rgba.empty());
        CHECK(surface >= img.width * img.height / 50);  // тело занимает заметную часть кадра
    }
    CHECK(seen > 0);
}

TEST(png_writer_produces_valid_header) {
    Image img;
    img.width = 3;
    img.height = 2;
    img.rgba.assign(3 * 2 * 4, 200);
    fs::path p = fs::temp_directory_path() / "rf_render_tests_header.png";
    CHECK(rf::writePng(p, img).empty());
    std::ifstream f(p, std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    fs::remove(p);
    const unsigned char sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    CHECK(bytes.size() > 33);
    if (bytes.size() <= 33) return;
    CHECK(std::equal(sig, sig + 8, bytes.begin()));
    CHECK(std::string(bytes.begin() + 12, bytes.begin() + 16) == "IHDR");
    CHECK(bytes[19] == 3 && bytes[23] == 2);  // ширина и высота (big-endian)
}

}  // namespace

int main(int argc, char** argv) {
    rf::gpu::OffscreenRenderer gpu;
    if (std::string err = gpu.init(); !err.empty()) {
        std::cout << "GPU недоступен, тесты пропущены: " << err << "\n";
        return 77;
    }
    std::cout << "GPU: " << gpu.adapterDescription() << "\n";
    g_gpu = &gpu;
    return rf::test::runAll(argc > 1 ? argv[1] : "");
}
