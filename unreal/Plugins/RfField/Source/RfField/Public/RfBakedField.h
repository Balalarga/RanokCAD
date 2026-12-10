#pragma once

#include "CoreMinimal.h"

class FRfFormula;

/**
 * Запечённое поле ω: в каждом узле кубической сетки лежат значение и градиент.
 *
 * Это содержимое М-образа (см. docs/m-obrazy.md в корне rfrender) в ненормированном
 * виде: локальная линейная функция в узле задана парой (ω, ∇ω). Запрос по точке —
 * трилинейная выборка, без обращения к формуле: цена не зависит от её сложности.
 *
 * Всё в единицах и осях формулы: ω > 0 внутри тела, ось z — вверх, система правая.
 */
struct RFFIELD_API FRfBakedField
{
	/** Узлов по каждой оси. */
	int32 Resolution = 0;

	/** Сетка покрывает куб [-HalfExtent, +HalfExtent]³. */
	float HalfExtent = 0.0f;

	/** XYZ = ∇ω, W = ω. Индекс узла: X + Resolution * (Y + Resolution * Z). */
	TArray<FVector4f> Nodes;

	/** Сколько заняло последнее запекание. */
	double BakeSeconds = 0.0;

	bool IsValid() const
	{
		return Resolution >= 2 && Nodes.Num() == Resolution * Resolution * Resolution;
	}

	/** Расстояние между соседними узлами. */
	float CellSize() const
	{
		return 2.0f * HalfExtent / static_cast<float>(Resolution - 1);
	}

	FVector3f NodePosition(int32 X, int32 Y, int32 Z) const
	{
		const float Cell = CellSize();
		return FVector3f(
			-HalfExtent + Cell * static_cast<float>(X),
			-HalfExtent + Cell * static_cast<float>(Y),
			-HalfExtent + Cell * static_cast<float>(Z));
	}

	const FVector4f& Node(int32 X, int32 Y, int32 Z) const
	{
		return Nodes[X + Resolution * (Y + Resolution * Z)];
	}

	/**
	 * Вычисляет формулу во всех узлах (слои по z — параллельно). Градиент — центральными
	 * разностями самой формулы, а не соседних узлов: он точен и у границы куба.
	 * Где ω не определена (NaN, бесконечность), узел считается внешним.
	 */
	void Bake(const FRfFormula& Formula, int32 InResolution, float InHalfExtent);

	/** Трилинейная выборка. Возвращает false, если точка вне куба или поле пусто. */
	bool Sample(const FVector3f& Point, float& OutValue, FVector3f& OutGradient) const;

	void Reset();
};
