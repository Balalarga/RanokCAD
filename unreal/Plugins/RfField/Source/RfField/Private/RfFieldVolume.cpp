#include "RfFieldVolume.h"

#include "Engine/VolumeTexture.h"
#include "HAL/FileManager.h"
#include "Math/Float16Color.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "RfFieldLog.h"
#include "RfFormula.h"
#include "RfSurfaceNets.h"
#include "TextureResource.h"

DEFINE_LOG_CATEGORY(LogRfField);

namespace
{
	// Файл формулы проверяется так же часто, как в rfrender.
	constexpr float FilePollSeconds = 0.25f;

	// Оси формулы -> локальные оси актёра: правая система в левую, сменой знака y.
	FVector FormulaToLocal(const FVector3f& P, float UnitScale)
	{
		return FVector(P.X, -P.Y, P.Z) * UnitScale;
	}

	FVector3f LocalToFormula(const FVector& P, float UnitScale)
	{
		return FVector3f(static_cast<float>(P.X), static_cast<float>(-P.Y), static_cast<float>(P.Z)) / UnitScale;
	}
}

ARfFieldVolume::ARfFieldVolume()
{
	PrimaryActorTick.bCanEverTick = true;

	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = Mesh;

	// Тот же пример, что examples/cube_and_sphere.rf.
	Formula = TEXT(
		"let cube   = (1 - x^2) & (1 - y^2) & (1 - z^2);\n"
		"let sphere = 0.8 - (x - 1.2)^2 - y^2 - z^2;\n"
		"cube | sphere\n");
}

void ARfFieldVolume::BeginPlay()
{
	Super::BeginPlay();
	EnsureBuilt();
}

void ARfFieldVolume::EnsureBuilt()
{
	if (!bBuildAttempted)
	{
		Rebuild();
	}
}

void ARfFieldVolume::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (FormulaFile.IsEmpty())
	{
		return;
	}
	FilePollTimer += DeltaSeconds;
	if (FilePollTimer < FilePollSeconds)
	{
		return;
	}
	FilePollTimer = 0.0f;

	const FString File = ResolveFormulaFile();
	if (File != LoadedFile || IFileManager::Get().GetTimeStamp(*File) != LoadedFileTime)
	{
		Rebuild();
	}
}

FString ARfFieldVolume::ResolveFormulaFile() const
{
	if (FormulaFile.IsEmpty())
	{
		return FString();
	}
	return FPaths::IsRelative(FormulaFile)
		? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), FormulaFile)
		: FormulaFile;
}

bool ARfFieldVolume::LoadSource(FString& OutSource)
{
	const FString File = ResolveFormulaFile();
	if (File.IsEmpty())
	{
		LoadedFile.Reset();
		OutSource = Formula;
		return true;
	}

	// Время запоминается и при неудаче: иначе нечитаемый файл перечитывался бы каждые 0,25 с.
	LoadedFile = File;
	LoadedFileTime = IFileManager::Get().GetTimeStamp(*File);
	if (!FFileHelper::LoadFileToString(OutSource, *File))
	{
		LastError = FString::Printf(TEXT("Не удалось прочитать файл формулы: %s"), *File);
		return false;
	}
	return true;
}

void ARfFieldVolume::Rebuild()
{
	bBuildAttempted = true;

	FString Source;
	if (!LoadSource(Source))
	{
		UE_LOG(LogRfField, Warning, TEXT("%s"), *LastError);
		return;
	}

	FRfFormula Compiled;
	FString Errors;
	if (!Compiled.Compile(Source, Errors))
	{
		LastError = Errors;
		UE_LOG(LogRfField, Warning, TEXT("Формула не принята, поле осталось прежним:\n%s"), *Errors);
		return;
	}
	LastError.Reset();

	Field.Bake(Compiled, Resolution, HalfExtent);
	LastBakeMs = static_cast<float>(Field.BakeSeconds * 1000.0);
	++Revision;

	if (bBuildMesh)
	{
		BuildMesh();
	}
	else
	{
		Mesh->ClearAllMeshSections();
	}

	if (bBuildTexture)
	{
		BuildTexture();
	}
	else
	{
		FieldTexture = nullptr;
	}

	UE_LOG(LogRfField, Log, TEXT("Поле запечено: %d^3 узлов, %d инструкций IR, %.1f мс%s%s"),
		Field.Resolution, Compiled.NumInstructions(), LastBakeMs,
		LoadedFile.IsEmpty() ? TEXT("") : TEXT(", файл "), *LoadedFile);
}

void ARfFieldVolume::BuildMesh()
{
	FRfMeshData Data;
	RfBuildSurfaceNets(Field, Data);

	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	Vertices.Reserve(Data.Vertices.Num());
	Normals.Reserve(Data.Normals.Num());
	for (const FVector3f& Vertex : Data.Vertices)
	{
		Vertices.Add(FormulaToLocal(Vertex, UnitScale));
	}
	for (const FVector3f& Normal : Data.Normals)
	{
		Normals.Add(FormulaToLocal(Normal, 1.0f));
	}

	// Порядок вершин не меняется: в правой системе формулы треугольники обходятся против
	// часовой стрелки, а смена знака y превращает это в обход, который Unreal считает лицевым.
	Mesh->ClearAllMeshSections();
	if (Data.Triangles.Num() > 0)
	{
		Mesh->CreateMeshSection_LinearColor(0, Vertices, Data.Triangles, Normals,
			TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
	}
}

void ARfFieldVolume::BuildTexture()
{
	const int32 Size = Field.Resolution;
	if (!FieldTexture || FieldTexture->GetSizeX() != Size || FieldTexture->GetSizeY() != Size || FieldTexture->GetSizeZ() != Size)
	{
		FieldTexture = UVolumeTexture::CreateTransient(Size, Size, Size, PF_FloatRGBA);
		if (!FieldTexture)
		{
			return;
		}
		FieldTexture->SRGB = false;
		FieldTexture->Filter = TF_Bilinear;
	}

	FTexture2DMipMap& Mip = FieldTexture->GetPlatformData()->Mips[0];
	FFloat16Color* Texels = static_cast<FFloat16Color*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	if (Texels)
	{
		for (int32 Index = 0; Index < Field.Nodes.Num(); ++Index)
		{
			const FVector4f& Node = Field.Nodes[Index];
			Texels[Index] = FFloat16Color(FLinearColor(Node.X, Node.Y, Node.Z, Node.W));
		}
	}
	Mip.BulkData.Unlock();
	FieldTexture->UpdateResource();
}

FVector3f ARfFieldVolume::WorldToFormula(const FVector& WorldPosition) const
{
	return LocalToFormula(GetActorTransform().InverseTransformPosition(WorldPosition), UnitScale);
}

FVector ARfFieldVolume::FormulaToWorld(const FVector3f& Point) const
{
	return GetActorTransform().TransformPosition(FormulaToLocal(Point, UnitScale));
}

FVector3f ARfFieldVolume::WorldVectorToFormula(const FVector& WorldVector) const
{
	return LocalToFormula(GetActorTransform().InverseTransformVector(WorldVector), UnitScale);
}

FVector ARfFieldVolume::FormulaVectorToWorld(const FVector3f& Vector) const
{
	return GetActorTransform().TransformVector(FormulaToLocal(Vector, UnitScale));
}

bool ARfFieldVolume::SampleWorld(const FVector& WorldPosition, float& OutValue, FVector& OutGradient) const
{
	FVector3f Gradient;
	if (!Field.Sample(WorldToFormula(WorldPosition), OutValue, Gradient))
	{
		OutValue = 0.0f;
		OutGradient = FVector::ZeroVector;
		return false;
	}

	// Градиент — ковектор: при растяжении пространства в k раз он уменьшается в k раз.
	// Поэтому поворот актёра применяется как к вектору, а масштаб — обратный.
	const FTransform& Transform = GetActorTransform();
	const double Scale = static_cast<double>(UnitScale) * Transform.GetScale3D().GetAbsMax();
	OutGradient = Transform.GetRotation().RotateVector(FVector(Gradient.X, -Gradient.Y, Gradient.Z)) / FMath::Max(Scale, 1e-6);
	return true;
}
