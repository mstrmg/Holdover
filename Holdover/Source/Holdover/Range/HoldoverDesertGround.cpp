#include "Range/HoldoverDesertGround.h"

#include "Range/HoldoverDesertRange.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DesertGround
{
	/** Builds one mesh from the grid cells for which Keep(cell centre) is true, and saves it. Sink(x, y) lowers a
	 *  vertex (m), used to tuck the far ground under the fine tiles. */
	bool BakeMesh(const AHoldoverDesertRange& Range, const FString& Name, float X0, float Y0, float Cell, int32 NX, int32 NY,
		TFunctionRef<bool(float, float)> Keep, TFunctionRef<float(float, float)> Sink, UMaterialInterface* Mat)
	{
		FMeshDescription MD;
		FStaticMeshAttributes Attr(MD);
		Attr.Register();
		TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colors = Attr.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> SlotNames = Attr.GetPolygonGroupMaterialSlotNames();
		UVs.SetNumChannels(1);
		const FPolygonGroupID Group = MD.CreatePolygonGroup();
		SlotNames[Group] = TEXT("Ground");

		TArray<FVertexInstanceID> Grid;
		Grid.Init(FVertexInstanceID(INDEX_NONE), (NX + 1) * (NY + 1));
		const float E = FMath::Max(0.25f, Cell * 0.5f);
		auto Corner = [&](int32 i, int32 j) -> FVertexInstanceID
		{
			FVertexInstanceID& Slot = Grid[i * (NY + 1) + j];
			if (Slot != INDEX_NONE)
			{
				return Slot;
			}
			const float X = X0 + i * Cell, Y = Y0 + j * Cell;
			const float H = Range.GroundHeightM(X, Y) - Sink(X, Y);
			const float Hx = Range.GroundHeightM(X + E, Y) - Range.GroundHeightM(X - E, Y);
			const float Hy = Range.GroundHeightM(X, Y + E) - Range.GroundHeightM(X, Y - E);
			const FVertexID V = MD.CreateVertex();
			Positions[V] = FVector3f(X * 100.f, Y * 100.f, H * 100.f);
			Slot = MD.CreateVertexInstance(V);
			Normals[Slot] = FVector3f(-Hx, -Hy, 2.f * E).GetSafeNormal();
			UVs.Set(Slot, 0, FVector2f(X / 2.f, Y / 2.f)); // one UV unit = 2 m; the material scales per layer
			const FLinearColor W = Range.SurfaceWeights(X, Y);
			Colors[Slot] = FVector4f(W.R, W.G, W.B, W.A);
			return Slot;
		};
		int32 Tris = 0;
		for (int32 i = 0; i < NX; ++i)
		{
			for (int32 j = 0; j < NY; ++j)
			{
				if (!Keep(X0 + (i + 0.5f) * Cell, Y0 + (j + 0.5f) * Cell))
				{
					continue;
				}
				const FVertexInstanceID A = Corner(i, j), B = Corner(i + 1, j), Cc = Corner(i + 1, j + 1), D = Corner(i, j + 1);
				MD.CreateTriangle(Group, { A, Cc, B }); // clockwise seen from above = facing up
				MD.CreateTriangle(Group, { A, D, Cc });
				Tris += 2;
			}
		}
		if (Tris == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[desert_ground] %s has no cells"), *Name);
			return false;
		}

		const FString PackageName = AHoldoverDesertRange::GroundFolder() / Name;
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		UStaticMesh* SM = FindObject<UStaticMesh>(Pkg, *Name);
		if (!SM)
		{
			SM = NewObject<UStaticMesh>(Pkg, FName(*Name), RF_Public | RF_Standalone);
		}
		SM->PreEditChange(nullptr);
		SM->SetNumSourceModels(1);
		FStaticMeshSourceModel& Src = SM->GetSourceModel(0);
		Src.BuildSettings.bRecomputeNormals = false;
		Src.BuildSettings.bRecomputeTangents = true;
		Src.BuildSettings.bGenerateLightmapUVs = false;
		Src.BuildSettings.bUseMikkTSpace = true;
		Src.BuildSettings.DistanceFieldResolutionScale = Cell > 1.f ? 0.5f : 2.f;
		SM->GetStaticMaterials().Reset();
		SM->GetStaticMaterials().Add(FStaticMaterial(Mat, TEXT("Ground"), TEXT("Ground")));
		SM->CreateMeshDescription(0, MoveTemp(MD));
		SM->CommitMeshDescription(0);
		FMeshNaniteSettings Nanite = SM->GetNaniteSettings();
		Nanite.bEnabled = true;
		SM->SetNaniteSettings(Nanite);
		SM->CreateBodySetup();
		SM->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
		SM->Build(false);
		SM->PostEditChange();
		SM->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(SM);

		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bOk = UPackage::SavePackage(Pkg, SM, *File, Args);
		UE_LOG(LogTemp, Log, TEXT("[desert_ground] %s: %d triangles, saved %s"), *Name, Tris, bOk ? TEXT("ok") : TEXT("FAILED"));
		return bOk;
	}
}
#endif

int32 UHoldoverDesertGround::BakeDesertGround()
{
	int32 Saved = 0;
#if WITH_EDITOR
	using R = AHoldoverDesertRange;
	const R* Range = GetDefault<R>();
	UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, *R::GroundMaterialPath()));
	const int32 PerTile = FMath::RoundToInt(R::TileSize / R::GroundCell);
	for (int32 I = 0; I < R::TilesX; ++I)
	{
		for (int32 J = 0; J < R::TilesY; ++J)
		{
			const float X0 = R::GroundX0 + I * R::TileSize;
			const float Y0 = R::GroundY0 + J * R::TileSize;
			Saved += DesertGround::BakeMesh(*Range, R::GroundTileName(I, J), X0, Y0, R::GroundCell, PerTile, PerTile,
				[](float, float) { return true; }, [](float, float) { return 0.f; }, Mat) ? 1 : 0;
		}
	}
	// The far ground: coarse cells everywhere outside the tiles, plus one ring of cells reaching under their edge;
	// vertices inside the tiles' area drop a metre so the coarse surface never pokes through the fine one.
	const float C = R::FarCell;
	const int32 N = FMath::RoundToInt(2.f * R::FarReach / C);
	const float X1 = R::GroundX0 + R::TilesX * R::TileSize, Y1 = R::GroundY0 + R::TilesY * R::TileSize;
	Saved += DesertGround::BakeMesh(*Range, R::GroundFarName(), -R::FarReach, -R::FarReach, C, N, N,
		[=](float X, float Y) { return X < R::GroundX0 + C || X > X1 - C || Y < R::GroundY0 + C || Y > Y1 - C; },
		[=](float X, float Y) { return (X > R::GroundX0 + 0.1f && X < X1 - 0.1f && Y > R::GroundY0 + 0.1f && Y < Y1 - 0.1f) ? 1.f : 0.f; }, Mat) ? 1 : 0;
	UE_LOG(LogTemp, Log, TEXT("[desert_ground] done: %d meshes saved (ground v%d)"), Saved, R::GroundVersion);
#endif
	return Saved;
}
