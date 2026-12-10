#pragma once

#include "CoreMinimal.h"

struct FRfBakedField;

/** Ближайшая к точке точка поверхности ω = 0. Всё в единицах и осях формулы. */
struct FRfSurfaceHit
{
	/** Точка на поверхности. */
	FVector3f Point = FVector3f::ZeroVector;

	/** Внешняя нормаль в ней: против градиента, потому что ω растёт внутрь тела. */
	FVector3f Normal = FVector3f::UpVector;

	/** Расстояние от исходной точки до поверхности: > 0 снаружи тела, < 0 внутри. */
	float SignedDistance = 0.0f;
};

/**
 * Ищет ближайшую точку поверхности, пользуясь только значением и градиентом поля.
 *
 * Величина ω сама расстоянием не является (у R-функций оценка |ω| / |∇ω| вдали от
 * поверхности расходится с расстоянием в разы), поэтому точка спускается на поверхность
 * шагами Ньютона вдоль градиента, а затем поправляется так, чтобы отрезок до неё стал
 * перпендикулярен поверхности.
 *
 * MaxStep ограничивает один шаг: вдали от тела градиент бывает почти нулевым, и шаг
 * Ньютона улетает. Возвращает false, если поверхность не найдена: точка вне куба поля,
 * градиент нулевой или до поверхности дальше, чем позволяют шаги.
 */
RFFIELD_API bool RfProjectToSurface(const FRfBakedField& Field, const FVector3f& Point, float MaxStep, FRfSurfaceHit& OutHit);

/** Параметры шара. Длины — в единицах формулы, время — в секундах. */
struct FRfBallParams
{
	float Radius = 0.25f;

	/** Доля скорости по нормали, которая остаётся после удара. */
	float Restitution = 0.3f;

	/** Затухание скорости вдоль поверхности при касании, 1/с. */
	float Friction = 1.5f;

	FVector3f Gravity = FVector3f(0.0f, 0.0f, -9.8f);
};

struct FRfBallState
{
	FVector3f Position = FVector3f::ZeroVector;
	FVector3f Velocity = FVector3f::ZeroVector;

	/** Касался ли шар поверхности на последнем шаге, и нормаль в точке касания. */
	bool bTouching = false;
	FVector3f ContactNormal = FVector3f::UpVector;
};

/**
 * Один шаг движения шара: ускорение, перемещение, затем столкновение с полем.
 * Acceleration — управление игрока, добавляется к тяжести.
 */
RFFIELD_API void RfStepBall(const FRfBakedField& Field, const FRfBallParams& Params, const FVector3f& Acceleration, float DeltaSeconds, FRfBallState& State);
