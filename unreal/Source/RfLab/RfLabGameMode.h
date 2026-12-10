#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "RfLabGameMode.generated.h"

/**
 * Собирает сцену опыта без своих карт и ассетов: создаёт поле формулы над полом
 * шаблонной карты и выдаёт игроку шар ARfBall.
 *
 * Ключи командной строки:
 *   -RfFormula=ФАЙЛ.rf       формула вместо examples/cube_and_sphere.rf
 *   -RfResolution=N          узлов сетки по оси (по умолчанию 64)
 *   -RfShot=ФАЙЛ.png         снять кадр и выйти (для проверки без человека)
 *   -RfShotDelay=СЕКУНДЫ     когда снять кадр (по умолчанию 4)
 */
UCLASS()
class ARfLabGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARfLabGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	FString ShotPath;
	float ShotDelay = 4.0f;
	float Elapsed = 0.0f;
	bool bShotRequested = false;
};
