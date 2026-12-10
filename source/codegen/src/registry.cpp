// Реестр генераторов. Набор задаётся на этапе сборки макросами RF_HAS_*_EMITTER,
// которые выставляет CMake. Явный список вместо саморегистрации через статические
// объекты: при сборке статических библиотек линкер выбрасывает "неиспользуемые"
// объекты, и такая регистрация тихо ломается.

#include "rf/emitter.hpp"

#ifdef RF_HAS_WGSL_EMITTER
#include "rf/wgsl/wgsl_emitter.hpp"
#endif

namespace rf {

std::unique_ptr<Emitter> createEmitter(std::string_view id) {
#ifdef RF_HAS_WGSL_EMITTER
    if (id == "wgsl") return std::make_unique<wgsl::WgslEmitter>();
#endif
    (void)id;
    return nullptr;
}

std::vector<std::string_view> availableEmitters() {
    std::vector<std::string_view> ids;
#ifdef RF_HAS_WGSL_EMITTER
    ids.push_back("wgsl");
#endif
    return ids;
}

}  // namespace rf
