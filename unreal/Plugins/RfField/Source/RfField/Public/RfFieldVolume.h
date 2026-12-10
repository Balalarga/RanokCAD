#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RfBakedField.h"

#include "RfFieldVolume.generated.h"

class UProceduralMeshComponent;
class UVolumeTexture;

/**
 * Тело, заданное формулой rfrender, в мире Unreal.
 *
 * Компилирует формулу ядром, запекает значение и градиент ω в сетку (FRfBakedField) и
 * отвечает на запросы по точке мира. Для показа строит сетку поверхности, для
 * потребителей на GPU — объёмную текстуру. Столкновений Unreal у актёра нет: с полем
 * сталкиваются через SampleWorld и RfProjectToSurface.
 *
 * Формула считается в своих единицах и осях (правая система, z вверх). Переход в
 * локальные координаты актёра: умножение на UnitScale и смена знака y — Unreal
 * левосторонний, и без этого тело вышло бы зеркальным относительно кадра rfrender.
 */
UCLASS()
class RFFIELD_API ARfFieldVolume : public AActor
{
	GENERATED_BODY()

public:
	ARfFieldVolume();

	/** Текст формулы. Используется, если не задан файл. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf", meta = (MultiLine = true))
	FString Formula;

	/**
	 * Файл .rf (полный путь или путь от каталога проекта). Перечитывается при изменении:
	 * сохранили файл — поле запеклось заново, как картинка в rfrender.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	FString FormulaFile;

	/** Поле запекается в кубе [-HalfExtent, +HalfExtent]³ в единицах формулы. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf", meta = (ClampMin = "0.01"))
	float HalfExtent = 2.0f;

	/** Узлов сетки по каждой оси. Память: Resolution³ × 16 байт. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf", meta = (ClampMin = "2", ClampMax = "256"))
	int32 Resolution = 64;

	/** Сантиметров в единице формулы. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf", meta = (ClampMin = "0.01"))
	float UnitScale = 100.0f;

	/** Строить сетку поверхности, чтобы тело было видно. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	bool bBuildMesh = true;

	/** Строить объёмную текстуру поля для материалов и частиц. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	bool bBuildTexture = true;

	/**
	 * Поле в виде объёмной текстуры RGBA16F: RGB = ∇ω, A = ω, в осях формулы.
	 * Тексель (i, j, k) — узел сетки (i, j, k): точке формулы P соответствует
	 * UVW = (узел + 0.5) / Resolution, где узел = (P + HalfExtent) / размер ячейки.
	 */
	UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category = "Rf")
	TObjectPtr<UVolumeTexture> FieldTexture;

	/** Ошибки последней компиляции; пусто, если формула принята. */
	UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category = "Rf")
	FString LastError;

	/** Время последнего запекания, мс. */
	UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category = "Rf")
	float LastBakeMs = 0.0f;

	/**
	 * Компилирует формулу и запекает поле заново. Если формула не компилируется или
	 * файл не читается, остаётся прежнее поле, а причина пишется в LastError и в журнал.
	 */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Rf")
	void Rebuild();

	/**
	 * Значение и градиент поля в точке мира. Градиент — в осях мира, на сантиметр.
	 * Возвращает false, если точка вне куба поля.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rf")
	bool SampleWorld(const FVector& WorldPosition, float& OutValue, FVector& OutGradient) const;

	/** Запекает поле, если этого ещё не было: BeginPlay другого актёра может прийти раньше. */
	void EnsureBuilt();

	const FRfBakedField& GetField() const { return Field; }

	/** Растёт при каждом успешном запекании: по нему видно, что поле сменилось. */
	int32 GetRevision() const { return Revision; }

	FVector3f WorldToFormula(const FVector& WorldPosition) const;
	FVector FormulaToWorld(const FVector3f& Point) const;

	/** То же для направлений и скоростей: без переноса. */
	FVector3f WorldVectorToFormula(const FVector& WorldVector) const;
	FVector FormulaVectorToWorld(const FVector3f& Vector) const;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Rf")
	TObjectPtr<UProceduralMeshComponent> Mesh;

	FRfBakedField Field;
	FString LoadedFile;
	FDateTime LoadedFileTime;
	float FilePollTimer = 0.0f;
	int32 Revision = 0;
	bool bBuildAttempted = false;

	FString ResolveFormulaFile() const;
	bool LoadSource(FString& OutSource);
	void BuildMesh();
	void BuildTexture();
};
