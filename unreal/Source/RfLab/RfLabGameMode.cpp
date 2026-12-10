#include "RfLabGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RfBall.h"
#include "RfFieldVolume.h"
#include "UnrealClient.h"

ARfLabGameMode::ARfLabGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ARfBall::StaticClass();
}

void ARfLabGameMode::StartPlay()
{
	UWorld* World = GetWorld();

	// Поле создаётся до Super::StartPlay(): тогда его BeginPlay придёт вместе со всеми.
	// Если поле уже стоит на карте, второе не нужно.
	if (World && !TActorIterator<ARfFieldVolume>(World))
	{
		// Куб поля — 4 м; поднят над полом шаблонной карты.
		const FTransform Where(FRotator::ZeroRotator, FVector(0.0, 0.0, 350.0));
		ARfFieldVolume* Volume = World->SpawnActorDeferred<ARfFieldVolume>(ARfFieldVolume::StaticClass(), Where);
		if (Volume)
		{
			FString File;
			if (!FParse::Value(FCommandLine::Get(), TEXT("RfFormula="), File))
			{
				// Примеры формул лежат в корне rfrender, рядом с каталогом проекта.
				File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), TEXT("../examples/cube_and_sphere.rf"));
			}
			if (IFileManager::Get().FileExists(*File))
			{
				Volume->FormulaFile = File;
			}
			int32 Resolution = 0;
			if (FParse::Value(FCommandLine::Get(), TEXT("RfResolution="), Resolution))
			{
				Volume->Resolution = Resolution;
			}
			Volume->FinishSpawning(Where);
		}
	}

	FParse::Value(FCommandLine::Get(), TEXT("RfShot="), ShotPath);
	FParse::Value(FCommandLine::Get(), TEXT("RfShotDelay="), ShotDelay);

	Super::StartPlay();
}

void ARfLabGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (ShotPath.IsEmpty())
	{
		return;
	}
	Elapsed += DeltaSeconds;
	if (!bShotRequested && Elapsed >= ShotDelay)
	{
		bShotRequested = true;
		FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
	}
	// Кадр пишется на диск не сразу: выходим с запасом.
	if (bShotRequested && Elapsed >= ShotDelay + 2.0f)
	{
		FPlatformMisc::RequestExit(false);
	}
}
