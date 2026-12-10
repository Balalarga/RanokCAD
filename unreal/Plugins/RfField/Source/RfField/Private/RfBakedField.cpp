#include "RfBakedField.h"

#include "Async/ParallelFor.h"
#include "HAL/PlatformTime.h"
#include "RfFormula.h"

namespace
{
	// Значение для узлов, где ω не определена: отрицательное, то есть «снаружи».
	// Так же ведёт себя шейдер rfrender: NaN не проходит сравнение ω > 0.
	constexpr float UndefinedValue = -1.0f;

	constexpr int32 MaxResolution = 256;  // 256³ узлов по 16 байт = 268 МБ
}

void FRfBakedField::Reset()
{
	Resolution = 0;
	HalfExtent = 0.0f;
	Nodes.Reset();
	BakeSeconds = 0.0;
}

void FRfBakedField::Bake(const FRfFormula& Formula, int32 InResolution, float InHalfExtent)
{
	const double Start = FPlatformTime::Seconds();

	Resolution = FMath::Clamp(InResolution, 2, MaxResolution);
	HalfExtent = FMath::Max(InHalfExtent, 1e-3f);
	Nodes.SetNumUninitialized(Resolution * Resolution * Resolution);

	// Шаг разностей: мельче ячейки, но достаточно крупный для float32.
	const float Step = HalfExtent * 1e-3f;
	const float InvTwoStep = 1.0f / (2.0f * Step);
	const float Cell = CellSize();
	const int32 Count = Resolution;
	const float Half = HalfExtent;
	FVector4f* Out = Nodes.GetData();

	ParallelFor(Count, [&Formula, Out, Count, Cell, Half, Step, InvTwoStep](int32 Z)
	{
		const float Pz = -Half + Cell * Z;
		for (int32 Y = 0; Y < Count; ++Y)
		{
			const float Py = -Half + Cell * Y;
			for (int32 X = 0; X < Count; ++X)
			{
				const float Px = -Half + Cell * X;

				float Value = Formula.Evaluate(Px, Py, Pz);
				FVector3f Gradient(
					(Formula.Evaluate(Px + Step, Py, Pz) - Formula.Evaluate(Px - Step, Py, Pz)) * InvTwoStep,
					(Formula.Evaluate(Px, Py + Step, Pz) - Formula.Evaluate(Px, Py - Step, Pz)) * InvTwoStep,
					(Formula.Evaluate(Px, Py, Pz + Step) - Formula.Evaluate(Px, Py, Pz - Step)) * InvTwoStep);

				if (!FMath::IsFinite(Value))
				{
					Value = UndefinedValue;
					Gradient = FVector3f::ZeroVector;
				}
				else if (!FMath::IsFinite(Gradient.X) || !FMath::IsFinite(Gradient.Y) || !FMath::IsFinite(Gradient.Z))
				{
					Gradient = FVector3f::ZeroVector;
				}

				Out[X + Count * (Y + Count * Z)] = FVector4f(Gradient.X, Gradient.Y, Gradient.Z, Value);
			}
		}
	});

	BakeSeconds = FPlatformTime::Seconds() - Start;
}

bool FRfBakedField::Sample(const FVector3f& Point, float& OutValue, FVector3f& OutGradient) const
{
	if (!IsValid())
	{
		return false;
	}

	const float InvCell = 1.0f / CellSize();
	const float Gx = (Point.X + HalfExtent) * InvCell;
	const float Gy = (Point.Y + HalfExtent) * InvCell;
	const float Gz = (Point.Z + HalfExtent) * InvCell;
	const float Last = static_cast<float>(Resolution - 1);

	// Условие записано так, чтобы NaN в координатах тоже давал отказ.
	if (!(Gx >= 0.0f && Gx <= Last && Gy >= 0.0f && Gy <= Last && Gz >= 0.0f && Gz <= Last))
	{
		return false;
	}

	const int32 X0 = FMath::Min(FMath::FloorToInt32(Gx), Resolution - 2);
	const int32 Y0 = FMath::Min(FMath::FloorToInt32(Gy), Resolution - 2);
	const int32 Z0 = FMath::Min(FMath::FloorToInt32(Gz), Resolution - 2);
	const float Tx = Gx - static_cast<float>(X0);
	const float Ty = Gy - static_cast<float>(Y0);
	const float Tz = Gz - static_cast<float>(Z0);

	const auto Mix = [](const FVector4f& A, const FVector4f& B, float T)
	{
		return A + (B - A) * T;
	};

	const FVector4f C00 = Mix(Node(X0, Y0, Z0), Node(X0 + 1, Y0, Z0), Tx);
	const FVector4f C10 = Mix(Node(X0, Y0 + 1, Z0), Node(X0 + 1, Y0 + 1, Z0), Tx);
	const FVector4f C01 = Mix(Node(X0, Y0, Z0 + 1), Node(X0 + 1, Y0, Z0 + 1), Tx);
	const FVector4f C11 = Mix(Node(X0, Y0 + 1, Z0 + 1), Node(X0 + 1, Y0 + 1, Z0 + 1), Tx);
	const FVector4f Result = Mix(Mix(C00, C10, Ty), Mix(C01, C11, Ty), Tz);

	OutValue = Result.W;
	OutGradient = FVector3f(Result.X, Result.Y, Result.Z);
	return true;
}
