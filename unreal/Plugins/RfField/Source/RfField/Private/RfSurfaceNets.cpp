#include "RfSurfaceNets.h"

#include "RfBakedField.h"

namespace
{
	// Углы ячейки и её рёбра (пары углов).
	const int32 Corners[8][3] = {
		{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0},
		{0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1}};
	const int32 Edges[12][2] = {
		{0, 1}, {2, 3}, {4, 5}, {6, 7},   // вдоль x
		{0, 2}, {1, 3}, {4, 6}, {5, 7},   // вдоль y
		{0, 4}, {1, 5}, {2, 6}, {3, 7}};  // вдоль z

	// Положение угла в долях ячейки.
	FVector3f CornerOffset(int32 Corner)
	{
		return FVector3f(
			static_cast<float>(Corners[Corner][0]),
			static_cast<float>(Corners[Corner][1]),
			static_cast<float>(Corners[Corner][2]));
	}

	// Точка считается внутренней при ω > 0; NaN сюда не попадает (см. FRfBakedField::Bake).
	bool IsInside(float Value)
	{
		return Value > 0.0f;
	}

	// Добавляет треугольник, развернув его так, чтобы (V1 − V0) × (V2 − V0) смотрело наружу.
	void AddTriangle(FRfMeshData& Out, int32 A, int32 B, int32 C, const FVector3f& Outward)
	{
		const FVector3f Cross = FVector3f::CrossProduct(Out.Vertices[B] - Out.Vertices[A], Out.Vertices[C] - Out.Vertices[A]);
		const FVector3f Reference = Out.Normals[A] + Out.Normals[B] + Out.Normals[C] + Outward * 0.5f;
		if (FVector3f::DotProduct(Cross, Reference) < 0.0f)
		{
			Swap(B, C);
		}
		Out.Triangles.Add(A);
		Out.Triangles.Add(B);
		Out.Triangles.Add(C);
	}
}

void RfBuildSurfaceNets(const FRfBakedField& Field, FRfMeshData& Out)
{
	Out.Reset();
	if (!Field.IsValid())
	{
		return;
	}

	const int32 NodeCount = Field.Resolution;
	const int32 CellCount = NodeCount - 1;
	const float Cell = Field.CellSize();

	TArray<int32> CellVertex;
	CellVertex.Init(INDEX_NONE, CellCount * CellCount * CellCount);
	const auto CellIndex = [CellCount](int32 X, int32 Y, int32 Z)
	{
		return X + CellCount * (Y + CellCount * Z);
	};

	// 1. По вершине на каждую ячейку, которую пересекает поверхность.
	for (int32 Z = 0; Z < CellCount; ++Z)
	{
		for (int32 Y = 0; Y < CellCount; ++Y)
		{
			for (int32 X = 0; X < CellCount; ++X)
			{
				float Values[8];
				int32 InsideCount = 0;
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					Values[Corner] = Field.Node(X + Corners[Corner][0], Y + Corners[Corner][1], Z + Corners[Corner][2]).W;
					InsideCount += IsInside(Values[Corner]) ? 1 : 0;
				}
				if (InsideCount == 0 || InsideCount == 8)
				{
					continue;
				}

				FVector3f Sum = FVector3f::ZeroVector;
				int32 Crossings = 0;
				for (const int32* Edge : Edges)
				{
					const float A = Values[Edge[0]];
					const float B = Values[Edge[1]];
					if (IsInside(A) == IsInside(B))
					{
						continue;
					}
					const float T = A / (A - B);  // знаки разные, знаменатель не ноль
					const FVector3f Pa = CornerOffset(Edge[0]);
					const FVector3f Pb = CornerOffset(Edge[1]);
					Sum += Pa + (Pb - Pa) * T;
					++Crossings;
				}

				const FVector3f Position = Field.NodePosition(X, Y, Z) + Sum * (Cell / static_cast<float>(Crossings));

				FVector3f Normal = FVector3f::UpVector;
				float Value = 0.0f;
				FVector3f Gradient;
				if (Field.Sample(Position, Value, Gradient) && Gradient.SizeSquared() > 1e-12f)
				{
					Normal = -Gradient.GetUnsafeNormal();
				}

				CellVertex[CellIndex(X, Y, Z)] = Out.Vertices.Add(Position);
				Out.Normals.Add(Normal);
			}
		}
	}

	// 2. Четырёхугольник на каждое ребро сетки со сменой знака. Ребро идёт вдоль оси
	// Axis из узла Node; вокруг него четыре ячейки, сдвинутые на 0 или −1 по двум
	// другим осям. У рёбер на границе куба четырёх ячеек нет — они пропускаются.
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const int32 AxisB = (Axis + 1) % 3;
		const int32 AxisC = (Axis + 2) % 3;

		int32 Node[3];
		for (Node[2] = 0; Node[2] < NodeCount; ++Node[2])
		{
			for (Node[1] = 0; Node[1] < NodeCount; ++Node[1])
			{
				for (Node[0] = 0; Node[0] < NodeCount; ++Node[0])
				{
					if (Node[Axis] >= CellCount || Node[AxisB] < 1 || Node[AxisB] >= CellCount || Node[AxisC] < 1 || Node[AxisC] >= CellCount)
					{
						continue;
					}

					int32 Next[3] = {Node[0], Node[1], Node[2]};
					++Next[Axis];
					const float A = Field.Node(Node[0], Node[1], Node[2]).W;
					const float B = Field.Node(Next[0], Next[1], Next[2]).W;
					if (IsInside(A) == IsInside(B))
					{
						continue;
					}

					int32 Quad[4];
					bool bComplete = true;
					for (int32 Index = 0; Index < 4; ++Index)
					{
						// Обход ячеек вокруг ребра: (0,0), (−1,0), (−1,−1), (0,−1).
						int32 CellPos[3] = {Node[0], Node[1], Node[2]};
						CellPos[AxisB] -= (Index == 1 || Index == 2) ? 1 : 0;
						CellPos[AxisC] -= (Index == 2 || Index == 3) ? 1 : 0;
						Quad[Index] = CellVertex[CellIndex(CellPos[0], CellPos[1], CellPos[2])];
						bComplete &= Quad[Index] != INDEX_NONE;
					}
					if (!bComplete)
					{
						continue;
					}

					// Тело со стороны начала ребра — значит, наружу смотрит +Axis.
					FVector3f Outward = FVector3f::ZeroVector;
					Outward[Axis] = IsInside(A) ? 1.0f : -1.0f;

					AddTriangle(Out, Quad[0], Quad[1], Quad[2], Outward);
					AddTriangle(Out, Quad[0], Quad[2], Quad[3], Outward);
				}
			}
		}
	}
}
