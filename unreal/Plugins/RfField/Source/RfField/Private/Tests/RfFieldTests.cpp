// Проверки опыта без мира и без GPU: ядро, запекание, проекция на поверхность,
// шар, сетка. Запуск:
//   UnrealEditor-Cmd RfLab.uproject -ExecCmds="Automation RunTests RfLab; Quit" -nullrhi -unattended

#include "Misc/AutomationTest.h"
#include "RfBakedField.h"
#include "RfBallSim.h"
#include "RfFormula.h"
#include "RfSurfaceNets.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags RfTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	const TCHAR* const SphereFormula = TEXT("1 - x^2 - y^2 - z^2");
	const TCHAR* const CubeFormula = TEXT("(1 - x^2) & (1 - y^2) & (1 - z^2)");

	bool BakeFormula(FAutomationTestBase& Test, const TCHAR* Source, int32 Resolution, FRfBakedField& OutField)
	{
		FRfFormula Formula;
		FString Errors;
		if (!Formula.Compile(Source, Errors))
		{
			Test.AddError(FString::Printf(TEXT("Формула не скомпилировалась: %s"), *Errors));
			return false;
		}
		OutField.Bake(Formula, Resolution, 2.0f);
		return Test.TestTrue(TEXT("поле запечено"), OutField.IsValid());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRfCompileTest, "RfLab.Core.Compile", RfTestFlags)
bool FRfCompileTest::RunTest(const FString& Parameters)
{
	FRfFormula Formula;
	FString Errors;

	TestTrue(TEXT("шар компилируется"), Formula.Compile(SphereFormula, Errors));
	TestEqual(TEXT("ω в центре шара"), Formula.Evaluate(0.0f, 0.0f, 0.0f), 1.0f, 1e-6f);
	TestEqual(TEXT("ω на поверхности шара"), Formula.Evaluate(1.0f, 0.0f, 0.0f), 0.0f, 1e-6f);

	// Семантика ядра, а не C++: x^n раскрывается в умножения и верен для отрицательных x.
	TestTrue(TEXT("x^5 компилируется"), Formula.Compile(TEXT("x^5"), Errors));
	TestEqual(TEXT("(-2)^5"), Formula.Evaluate(-2.0f, 0.0f, 0.0f), -32.0f, 1e-4f);

	// R-конъюнкция: a + b - sqrt(a² + b²).
	TestTrue(TEXT("R-конъюнкция компилируется"), Formula.Compile(TEXT("x & y"), Errors));
	TestEqual(TEXT("3 & 4"), Formula.Evaluate(3.0f, 4.0f, 0.0f), 2.0f, 1e-5f);

	TestFalse(TEXT("«2x» — ошибка: умножение пишется явно"), Formula.Compile(TEXT("2x"), Errors));
	TestFalse(TEXT("после ошибки формулы нет"), Formula.IsValid());
	TestFalse(TEXT("есть текст ошибки"), Errors.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRfBakeTest, "RfLab.Field.Bake", RfTestFlags)
bool FRfBakeTest::RunTest(const FString& Parameters)
{
	FRfBakedField Field;
	if (!BakeFormula(*this, SphereFormula, 48, Field))
	{
		return false;
	}

	// Выборка между узлами против точных значений: ω = 1 − |p|², ∇ω = −2p.
	const FVector3f Points[] = {
		FVector3f(0.0f, 0.0f, 0.0f), FVector3f(0.5f, 0.1f, -0.3f),
		FVector3f(-1.21f, 0.77f, 0.42f), FVector3f(1.93f, -1.88f, 1.97f)};
	for (const FVector3f& P : Points)
	{
		float Value = 0.0f;
		FVector3f Gradient;
		TestTrue(TEXT("точка в кубе поля"), Field.Sample(P, Value, Gradient));
		TestEqual(TEXT("значение"), Value, 1.0f - P.SizeSquared(), 0.01f);
		TestTrue(TEXT("градиент"), Gradient.Equals(P * -2.0f, 0.02f));
	}

	float Value = 0.0f;
	FVector3f Gradient;
	TestFalse(TEXT("вне куба выборки нет"), Field.Sample(FVector3f(2.5f, 0.0f, 0.0f), Value, Gradient));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRfProjectTest, "RfLab.Field.ProjectToSurface", RfTestFlags)
bool FRfProjectTest::RunTest(const FString& Parameters)
{
	FRfBakedField Field;
	if (!BakeFormula(*this, SphereFormula, 64, Field))
	{
		return false;
	}

	// Снаружи и внутри единичного шара: расстояние до поверхности — |p| − 1.
	const FVector3f Points[] = {
		FVector3f(1.2f, 0.9f, 0.4f), FVector3f(0.0f, 0.0f, 1.3f),
		FVector3f(0.3f, 0.2f, 0.1f), FVector3f(-0.6f, 0.5f, -0.4f)};
	for (const FVector3f& P : Points)
	{
		FRfSurfaceHit Hit;
		if (!TestTrue(TEXT("поверхность найдена"), RfProjectToSurface(Field, P, 0.5f, Hit)))
		{
			continue;
		}
		TestEqual(TEXT("расстояние со знаком"), Hit.SignedDistance, P.Size() - 1.0f, 0.01f);
		TestEqual(TEXT("точка лежит на шаре"), Hit.Point.Size(), 1.0f, 0.01f);
		TestTrue(TEXT("нормаль смотрит от центра"), FVector3f::DotProduct(Hit.Normal, P.GetSafeNormal()) > 0.999f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRfBallTest, "RfLab.Field.BallRestsOnCube", RfTestFlags)
bool FRfBallTest::RunTest(const FString& Parameters)
{
	FRfBakedField Field;
	if (!BakeFormula(*this, CubeFormula, 64, Field))
	{
		return false;
	}

	// Шар падает на верхнюю грань куба |x|, |y|, |z| < 1 и должен лечь на неё:
	// центр на высоте 1 + радиус.
	FRfBallParams Params;
	Params.Radius = 0.25f;
	FRfBallState State;
	State.Position = FVector3f(0.2f, 0.1f, 1.7f);

	const float Dt = 1.0f / 120.0f;
	float LowestZ = State.Position.Z;
	for (int32 Step = 0; Step < 120 * 5; ++Step)
	{
		RfStepBall(Field, Params, FVector3f::ZeroVector, Dt, State);
		LowestZ = FMath::Min(LowestZ, State.Position.Z);
	}

	TestEqual(TEXT("высота центра"), State.Position.Z, 1.0f + Params.Radius, 0.01f);
	TestTrue(TEXT("шар не провалился в куб"), LowestZ > 1.0f + Params.Radius - 0.01f);
	TestTrue(TEXT("шар остановился"), State.Velocity.Size() < 0.02f);
	TestTrue(TEXT("шар касается поверхности"), State.bTouching);
	TestTrue(TEXT("нормаль касания — вверх"), State.ContactNormal.Z > 0.999f);
	TestEqual(TEXT("шар не съехал по x"), State.Position.X, 0.2f, 0.01f);
	TestEqual(TEXT("шар не съехал по y"), State.Position.Y, 0.1f, 0.01f);

	// Тот же шар, запущенный вбок из середины куба, наружу сквозь стенку не проходит...
	// точнее, выталкивается на поверхность: внутри тела он остаться не должен.
	State = FRfBallState();
	State.Position = FVector3f(0.0f, 0.0f, 0.0f);
	RfStepBall(Field, Params, FVector3f::ZeroVector, Dt, State);
	FRfSurfaceHit Hit;
	if (TestTrue(TEXT("поверхность рядом с вытолкнутым шаром"), RfProjectToSurface(Field, State.Position, 0.5f, Hit)))
	{
		TestEqual(TEXT("шар вытолкнут на расстояние радиуса"), Hit.SignedDistance, Params.Radius, 0.01f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRfSurfaceNetsTest, "RfLab.Field.SurfaceNets", RfTestFlags)
bool FRfSurfaceNetsTest::RunTest(const FString& Parameters)
{
	FRfBakedField Field;
	if (!BakeFormula(*this, SphereFormula, 48, Field))
	{
		return false;
	}

	FRfMeshData Mesh;
	RfBuildSurfaceNets(Field, Mesh);

	TestTrue(TEXT("есть вершины"), Mesh.Vertices.Num() > 100);
	TestEqual(TEXT("нормаль на каждую вершину"), Mesh.Normals.Num(), Mesh.Vertices.Num());
	TestTrue(TEXT("есть треугольники"), Mesh.Triangles.Num() > 0 && Mesh.Triangles.Num() % 3 == 0);

	int32 OffSurface = 0;
	int32 BadNormals = 0;
	for (int32 Index = 0; Index < Mesh.Vertices.Num(); ++Index)
	{
		const FVector3f& Vertex = Mesh.Vertices[Index];
		OffSurface += FMath::Abs(Vertex.Size() - 1.0f) > 0.03f ? 1 : 0;
		BadNormals += FVector3f::DotProduct(Mesh.Normals[Index], Vertex.GetSafeNormal()) < 0.95f ? 1 : 0;
	}
	TestEqual(TEXT("вершин не на шаре"), OffSurface, 0);
	TestEqual(TEXT("нормалей не наружу"), BadNormals, 0);

	// Обход вершин: (V1 − V0) × (V2 − V0) смотрит от центра шара.
	int32 Inverted = 0;
	bool bIndicesValid = true;
	for (int32 Index = 0; Index + 2 < Mesh.Triangles.Num(); Index += 3)
	{
		const int32 A = Mesh.Triangles[Index];
		const int32 B = Mesh.Triangles[Index + 1];
		const int32 C = Mesh.Triangles[Index + 2];
		if (!Mesh.Vertices.IsValidIndex(A) || !Mesh.Vertices.IsValidIndex(B) || !Mesh.Vertices.IsValidIndex(C))
		{
			bIndicesValid = false;
			break;
		}
		const FVector3f Cross = FVector3f::CrossProduct(Mesh.Vertices[B] - Mesh.Vertices[A], Mesh.Vertices[C] - Mesh.Vertices[A]);
		const FVector3f Center = (Mesh.Vertices[A] + Mesh.Vertices[B] + Mesh.Vertices[C]) / 3.0f;
		Inverted += FVector3f::DotProduct(Cross, Center) < -1e-9f ? 1 : 0;
	}
	TestTrue(TEXT("индексы в пределах массива вершин"), bIndicesValid);
	TestEqual(TEXT("вывернутых треугольников"), Inverted, 0);
	return true;
}

#endif  // WITH_DEV_AUTOMATION_TESTS
