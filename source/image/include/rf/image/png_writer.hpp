#pragma once
// Запись картинки в PNG без внешних библиотек. Данные не сжимаются (блоки deflate
// типа «stored»): файл крупнее, зато код короткий и проверяемый, а для тестов
// и отладки размер не важен.

#include <filesystem>
#include <string>

#include "rf/image/image.hpp"

namespace rf {

// Пустая строка при успехе, иначе описание ошибки. Альфа-канал отбрасывается (RGB).
std::string writePng(const std::filesystem::path& path, const Image& image);

}  // namespace rf
