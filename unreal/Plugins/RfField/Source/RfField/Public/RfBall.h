#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RfBallSim.h"

#include "RfBall.generated.h"

class ARfFieldVolume;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;

/**
 * Шар, которым управляет игрок. Физика Unreal не участвует: шар движется сам и
 * сталкивается с телом формулы через запросы значения и градиента поля (RfStepBall).
 *
 * Управление: W A S D — катить, пробел — прыжок, Q и E — повернуть камеру,
 * R — вернуться на старт. Клавиши опрашиваются напрямую, без ассетов ввода.
 */
UCLASS()
class RFFIELD_API ARfBall : public APawn
{
	GENERATED_BODY()

public:
	ARfBall();

	/** Поле, с которым сталкивается шар. Не задано — берётся первое поле в мире. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	TObjectPtr<ARfFieldVolume> Field;

	/** Радиус шара, см. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf", meta = (ClampMin = "1.0"))
	float Radius = 25.0f;

	/** Ускорение от клавиш, см/с². */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	float MoveAcceleration = 1200.0f;

	/** Скорость прыжка вдоль нормали поверхности, см/с. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	float JumpSpeed = 450.0f;

	/** Ускорение свободного падения, см/с² (вниз — отрицательное). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	float GravityZ = -980.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Restitution = 0.3f;

	/** Затухание скорости вдоль поверхности при касании, 1/с. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf", meta = (ClampMin = "0.0"))
	float Friction = 1.5f;

	/** Где шар появляется, в единицах и осях формулы. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rf")
	FVector StartPoint = FVector(0.3, 0.2, 1.7);

	/** Ставит шар в StartPoint с нулевой скоростью. */
	UFUNCTION(BlueprintCallable, Category = "Rf")
	void Respawn();

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Rf")
	TObjectPtr<UStaticMeshComponent> BallMesh;

	UPROPERTY(VisibleAnywhere, Category = "Rf")
	TObjectPtr<USpringArmComponent> CameraArm;

	UPROPERTY(VisibleAnywhere, Category = "Rf")
	TObjectPtr<UCameraComponent> Camera;

	FRfBallState State;
	float CameraYaw = 35.0f;
	bool bPlaced = false;
	bool bJumpHeld = false;
};
