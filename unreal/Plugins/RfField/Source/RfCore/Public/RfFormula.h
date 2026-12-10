#pragma once

#include "CoreMinimal.h"

/**
 * Формула rfrender, скомпилированная ядром: текст -> проверенный IR.
 *
 * Тонкая оболочка над rf::compile и rf::evaluate: наружу видны только типы Unreal,
 * заголовки ядра и стандартная библиотека остаются внутри модуля RfCore.
 * Соглашения ядра: ω > 0 внутри тела, ω < 0 снаружи; ось z — вверх.
 */
class RFCORE_API FRfFormula
{
public:
	FRfFormula();
	~FRfFormula();

	FRfFormula(FRfFormula&& Other) noexcept;
	FRfFormula& operator=(FRfFormula&& Other) noexcept;
	FRfFormula(const FRfFormula&) = delete;
	FRfFormula& operator=(const FRfFormula&) = delete;

	/**
	 * Компилирует текст формулы. При ошибке возвращает false, а в OutErrors кладёт
	 * диагностику ядра (строка, столбец, пояснение); прежняя формула при этом теряется.
	 */
	bool Compile(const FString& Source, FString& OutErrors);

	bool IsValid() const { return Impl != nullptr; }

	/** Значение ω в точке. Считает во float, как шейдер. Можно звать из нескольких потоков. */
	float Evaluate(float X, float Y, float Z) const;

	/** Размер IR — мера стоимости одного вычисления. */
	int32 NumInstructions() const;

private:
	struct FImpl;
	FImpl* Impl = nullptr;
};
