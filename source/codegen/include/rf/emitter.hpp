#pragma once
// Интерфейс генератора кода: IR -> текст на целевом шейдерном языке.
//
// Генератор выдаёт "модуль ω": вспомогательные функции + функцию
//     <entry>(p) -> скаляр
// Шаблоны рендера (трассировка лучей и т. п.) живут рядом с генератором,
// потому что они на том же языке: модуль WGSL вклеивается в шаблон WGSL.
//
// Какие генераторы есть в сборке, решает CMake (опции RF_EMITTER_*).
// Добавить язык = написать класс-наследник и зарегистрировать его в registry.cpp.

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "rf/ir.hpp"

namespace rf {

struct EmitOptions {
    std::string entryName = "rf_omega";
};

class Emitter {
public:
    virtual ~Emitter() = default;

    virtual std::string_view id() const = 0;        // "wgsl"
    virtual std::string_view language() const = 0;  // человекочитаемое имя

    // Генерирует модуль ω. IR уже проверен ядром, поэтому ошибки здесь —
    // это ошибки генератора, а не пользователя.
    virtual std::string emitModule(const ir::Function& fn, const EmitOptions& options) const = 0;

    // Полный шейдер 3D-рендера (трассировка лучей) с вклеенным модулем ω.
    // Пустая строка, если у генератора нет шаблона рендера.
    virtual std::string assembleRenderShader(const std::string& omegaModule) const = 0;

    // Полный шейдер 2D-рендера: значения ω на плоскости сечения (цветовая карта,
    // граница ω = 0, сетка). Пустая строка, если у генератора нет такого шаблона.
    virtual std::string assemblePlaneShader(const std::string& omegaModule) const = 0;
};

std::unique_ptr<Emitter> createEmitter(std::string_view id);
std::vector<std::string_view> availableEmitters();

}  // namespace rf
