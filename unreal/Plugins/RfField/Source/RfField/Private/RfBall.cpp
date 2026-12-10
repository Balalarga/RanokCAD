#include "RfBall.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "RfFieldVolume.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Шаг физики не длиннее этого: при редких кадрах шар не должен проскочить стенку.
	constexpr float MaxStepSeconds = 1.0f / 120.0f;
	constexpr int32 MaxSubsteps = 8;

	// Радиус шара из /Engine/BasicShapes/Sphere, см.
	constexpr float BasicSphereRadius = 50.0f;

	constexpr float CameraTurnDegreesPerSecond = 90.0f;
}

ARfBall::ARfBall()
{
	PrimaryActorTick.bCanEverTick = true;

	BallMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BallMesh"));
	BallMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = BallMesh;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		BallMesh->SetStaticMesh(SphereMesh.Object);
	}

	CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	CameraArm->SetupAttachment(RootComponent);
	CameraArm->TargetArmLength = 700.0f;
	CameraArm->bDoCollisionTest = false;
	CameraArm->SetUsingAbsoluteRotation(true);
	CameraArm->SetUsingAbsoluteScale(true);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraArm);
}

void ARfBall::Respawn()
{
	State = FRfBallState();
	State.Position = FVector3f(StartPoint);
	bPlaced = true;
}

void ARfBall::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!Field)
	{
		for (TActorIterator<ARfFieldVolume> It(GetWorld()); It; ++It)
		{
			Field = *It;
			break;
		}
	}
	if (!Field)
	{
		return;
	}
	Field->EnsureBuilt();
	const FRfBakedField& Baked = Field->GetField();
	if (!Baked.IsValid())
	{
		return;
	}
	if (!bPlaced)
	{
		Respawn();
	}

	BallMesh->SetWorldScale3D(FVector(Radius / BasicSphereRadius));

	// ---- Ввод -------------------------------------------------------------------
	FVector MoveWorld = FVector::ZeroVector;
	bool bJump = false;
	if (const APlayerController* Player = Cast<APlayerController>(GetController()))
	{
		const auto Axis = [Player](const FKey& Positive, const FKey& Negative)
		{
			return (Player->IsInputKeyDown(Positive) ? 1.0f : 0.0f) - (Player->IsInputKeyDown(Negative) ? 1.0f : 0.0f);
		};

		CameraYaw += Axis(EKeys::E, EKeys::Q) * CameraTurnDegreesPerSecond * DeltaSeconds;

		const FRotator Heading(0.0, CameraYaw, 0.0);
		const FVector Forward = Heading.Vector();
		const FVector Right = FRotationMatrix(Heading).GetScaledAxis(EAxis::Y);
		MoveWorld = (Forward * Axis(EKeys::W, EKeys::S) + Right * Axis(EKeys::D, EKeys::A)).GetSafeNormal() * MoveAcceleration;

		// Прыжок — по нажатию, а не пока клавиша держится.
		const bool bJumpDown = Player->IsInputKeyDown(EKeys::SpaceBar);
		bJump = bJumpDown && !bJumpHeld;
		bJumpHeld = bJumpDown;

		if (Player->IsInputKeyDown(EKeys::R))
		{
			Respawn();
		}
	}
	CameraArm->SetWorldRotation(FRotator(-30.0, CameraYaw, 0.0));

	// ---- Физика в единицах и осях формулы ------------------------------------------
	// Длина в единицах формулы = длина в мире / (UnitScale × масштаб актёра):
	// этот множитель уже учтён в WorldVectorToFormula.
	const float WorldPerUnit = FMath::Max(static_cast<float>(Field->FormulaVectorToWorld(FVector3f(0.0f, 0.0f, 1.0f)).Size()), 1e-3f);

	FRfBallParams Params;
	Params.Radius = Radius / WorldPerUnit;
	Params.Restitution = Restitution;
	Params.Friction = Friction;
	Params.Gravity = Field->WorldVectorToFormula(FVector(0.0, 0.0, GravityZ));
	const FVector3f Acceleration = Field->WorldVectorToFormula(MoveWorld);

	if (bJump && State.bTouching)
	{
		State.Velocity += State.ContactNormal * (JumpSpeed / WorldPerUnit);
	}

	const int32 Substeps = FMath::Clamp(FMath::CeilToInt32(DeltaSeconds / MaxStepSeconds), 1, MaxSubsteps);
	const float StepSeconds = FMath::Min(DeltaSeconds / static_cast<float>(Substeps), MaxStepSeconds);
	for (int32 Step = 0; Step < Substeps; ++Step)
	{
		RfStepBall(Baked, Params, Acceleration, StepSeconds, State);
	}

	// Улетел далеко за пределы поля — на старт.
	if (State.Position.GetAbsMax() > 4.0f * Baked.HalfExtent)
	{
		Respawn();
	}

	SetActorLocation(Field->FormulaToWorld(State.Position));

	// Строка состояния — латиницей: в отладочном шрифте движка может не быть кириллицы.
	if (GEngine)
	{
		float Value = 0.0f;
		FVector3f Gradient = FVector3f::ZeroVector;
		const bool bInField = Baked.Sample(State.Position, Value, Gradient);
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.0f, FColor::White,
			FString::Printf(TEXT("omega %s%.3f  |grad| %.3f  contact %s  bake %.1f ms (%d^3)  %s"),
				bInField ? TEXT("") : TEXT("(outside field) "), Value, Gradient.Size(),
				State.bTouching ? TEXT("yes") : TEXT("no"), Field->LastBakeMs, Baked.Resolution,
				Field->LastError.IsEmpty() ? TEXT("") : TEXT("FORMULA ERROR, see log")));
	}
}
