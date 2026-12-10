#include "RfBallSim.h"

#include "RfBakedField.h"

namespace
{
	constexpr int32 NewtonIterations = 6;
	constexpr int32 ClosestPointRefinements = 2;

	// Спускает точку Q на поверхность ω = 0 шагами Ньютона вдоль градиента.
	// На выходе Value и Gradient — поле в новой точке. false — вышли из куба поля
	// или попали туда, где градиента нет.
	bool DescendToSurface(const FRfBakedField& Field, float MaxStep, float Tolerance, FVector3f& Q, float& Value, FVector3f& Gradient)
	{
		for (int32 Iteration = 0; Iteration < NewtonIterations; ++Iteration)
		{
			const float GradientSquared = Gradient.SizeSquared();
			if (GradientSquared < 1e-12f)
			{
				return false;
			}
			if (FMath::Abs(Value) <= Tolerance * FMath::Sqrt(GradientSquared))
			{
				break;
			}
			FVector3f Step = Gradient * (-Value / GradientSquared);
			const float Length = Step.Size();
			if (Length > MaxStep)
			{
				Step *= MaxStep / Length;
			}
			Q += Step;
			if (!Field.Sample(Q, Value, Gradient))
			{
				return false;
			}
		}
		return Gradient.SizeSquared() >= 1e-12f;
	}
}

bool RfProjectToSurface(const FRfBakedField& Field, const FVector3f& Point, float MaxStep, FRfSurfaceHit& OutHit)
{
	float StartValue = 0.0f;
	FVector3f Gradient;
	if (!Field.Sample(Point, StartValue, Gradient))
	{
		return false;
	}

	const float Cell = Field.CellSize();
	const float Tolerance = Cell * 1e-3f;

	FVector3f Q = Point;
	float Value = StartValue;
	if (!DescendToSurface(Field, MaxStep, Tolerance, Q, Value, Gradient))
	{
		return false;
	}

	// Спуск вдоль градиента приводит на поверхность, но не обязательно в ближайшую
	// точку. Поправка: сдвигаем Q в основание перпендикуляра из Point на касательную
	// плоскость и снова спускаем на поверхность.
	for (int32 Refinement = 0; Refinement < ClosestPointRefinements; ++Refinement)
	{
		const FVector3f Normal = -Gradient.GetUnsafeNormal();
		const FVector3f Foot = Point - Normal * FVector3f::DotProduct(Point - Q, Normal);
		if (FVector3f::DistSquared(Foot, Q) < Tolerance * Tolerance)
		{
			break;
		}
		FVector3f Candidate = Foot;
		float CandidateValue = 0.0f;
		FVector3f CandidateGradient;
		if (!Field.Sample(Candidate, CandidateValue, CandidateGradient) ||
			!DescendToSurface(Field, MaxStep, Tolerance, Candidate, CandidateValue, CandidateGradient))
		{
			break;  // остаёмся с тем, что уже нашли
		}
		Q = Candidate;
		Value = CandidateValue;
		Gradient = CandidateGradient;
	}

	// До поверхности так и не дошли: она дальше, чем позволяют шаги.
	const float GradientLength = Gradient.Size();
	if (FMath::Abs(Value) > 0.25f * Cell * GradientLength)
	{
		return false;
	}

	OutHit.Point = Q;
	OutHit.Normal = -Gradient / GradientLength;
	const float Distance = FVector3f::Dist(Point, Q);
	OutHit.SignedDistance = StartValue > 0.0f ? -Distance : Distance;
	return true;
}

void RfStepBall(const FRfBakedField& Field, const FRfBallParams& Params, const FVector3f& Acceleration, float DeltaSeconds, FRfBallState& State)
{
	const FVector3f TotalAcceleration = Params.Gravity + Acceleration;
	State.Velocity += TotalAcceleration * DeltaSeconds;
	State.Position += State.Velocity * DeltaSeconds;
	State.bTouching = false;

	// Скорость, которую шар набирает за шаг под действием сил: удар слабее считается
	// опорой, а не отскоком, иначе лежащий шар дрожит.
	const float RestingSpeed = 2.0f * TotalAcceleration.Size() * DeltaSeconds;

	// Два прохода: в углу или ложбине шар касается поверхности в двух местах, и
	// выталкивание из одного может вдавить его в другое.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		FRfSurfaceHit Hit;
		if (!RfProjectToSurface(Field, State.Position, 2.0f * Params.Radius, Hit))
		{
			break;
		}
		if (Hit.SignedDistance >= Params.Radius)
		{
			break;
		}

		// Ставим центр на расстояние радиуса от поверхности вдоль её нормали.
		State.Position = Hit.Point + Hit.Normal * Params.Radius;
		State.bTouching = true;
		State.ContactNormal = Hit.Normal;

		const float NormalSpeed = FVector3f::DotProduct(State.Velocity, Hit.Normal);
		if (NormalSpeed < 0.0f)
		{
			const float Bounce = -NormalSpeed > RestingSpeed ? Params.Restitution : 0.0f;
			State.Velocity -= Hit.Normal * ((1.0f + Bounce) * NormalSpeed);
		}

		const FVector3f Tangential = State.Velocity - Hit.Normal * FVector3f::DotProduct(State.Velocity, Hit.Normal);
		State.Velocity -= Tangential * FMath::Clamp(Params.Friction * DeltaSeconds, 0.0f, 1.0f);
	}
}
