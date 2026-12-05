#pragma once

#include "CoreMinimal.h"
#include "Range/HoldoverRangeBuilder.h"
#include "HoldoverDesertRange.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UPhysicalMaterial;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * The desert range (2026-12-02): a long-distance range in dry, rocky semi-desert (the Namaqualand / Karoo look of Poly
 * Haven's free scanned collection): an open lane of sand and gravel out to 300 m, low grey-green shrubs, succulents and
 * quartz stones underfoot, sculptural quiver trees, rounded granite boulder hills (koppies) on both sides and behind
 * the backstop, a dry sandy wash crossing the range, a farm two-track along the left, wire fences, a power line, and
 * far mountains in the haze. Late-afternoon sun, a deep clear sky with a few clouds.
 * Layout and art: docs/maps/DESERT_RANGE.md.
 *
 * Built at runtime in the empty map like the woods range: the ground is baked into Nanite tiles in the editor from
 * this class's own height and surface functions (tools/unreal/build_desert_ground.py), plus one coarse far mesh
 * for the hills and mountains on the horizon; without the tiles a generated ground stands in. Every look and density
 * value is a config setting ([/Script/Holdover.HoldoverDesertRange] in Config/DefaultGame.ini).
 *
 * The shooter stands at the origin facing +X. The same seed always lays out the same desert.
 */
UCLASS(Config = Game)
class HOLDOVER_API AHoldoverDesertRange : public AHoldoverRangeBuilder
{
	GENERATED_BODY()

public:
	AHoldoverDesertRange();

	/** Bump when the ground shape or paint changes: the baked tiles carry it in their names. */
	static constexpr int32 GroundVersion = 1;

	/** Detailed ground tiles: TilesX x TilesY squares of TileSize metres from (GroundX0, GroundY0), cells of GroundCell. */
	static constexpr float GroundX0 = -120.f;
	static constexpr float GroundY0 = -240.f;
	static constexpr float TileSize = 48.f;
	static constexpr int32 TilesX = 11;
	static constexpr int32 TilesY = 10;
	static constexpr float GroundCell = 0.5f;

	/** The far ground: one coarse mesh from -FarReach to +FarReach (m), cells of FarCell, under and around the tiles. */
	static constexpr float FarReach = 3000.f;
	static constexpr float FarCell = 8.f;

	static FString GroundFolder() { return TEXT("/Game/Range/Desert/Ground"); }
	static FString GroundTileName(int32 I, int32 J) { return FString::Printf(TEXT("SM_DesertGround_v%d_%d_%d"), GroundVersion, I, J); }
	static FString GroundFarName() { return FString::Printf(TEXT("SM_DesertGround_v%d_Far"), GroundVersion); }
	static FString GroundMaterialPath() { return TEXT("/Game/Range/Desert/Materials/MI_DesertGround.MI_DesertGround"); }
	static FString MaterialFolder() { return TEXT("/Game/Range/Desert/Materials"); }

	/** Ground height in metres at a point in metres (actor space). Defined everywhere, out to the far mountains. */
	float GroundHeightM(float X, float Y) const;

	/** Ground height in cm at a point in cm (actor space). */
	float GroundHeight(float X, float Y) const { return GroundHeightM(X / 100.f, Y / 100.f) * 100.f; }

	/** Ground paint (metres): R loose pale sand, G worn red soil (tracks, berm), B gravel, A bare bedrock; the rest is
	 *  the stony desert ground. */
	FLinearColor SurfaceWeights(float X, float Y) const;

	/** True inside the detailed tiles' area. */
	static bool InDetail(float X, float Y)
	{
		return X >= GroundX0 && X <= GroundX0 + TilesX * TileSize && Y >= GroundY0 && Y <= GroundY0 + TilesY * TileSize;
	}

	// ---------- Layout (metres) ----------

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	int32 Seed = 4417;

	/** Half width of the cleared lane before its edges wander. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float LaneHalfWidth = 22.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float LaneWander = 5.f;

	/** Where the earth backstop rises. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float BackstopToe = 322.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float BackstopHeight = 6.5f;

	/** Metres the ground climbs from the firing line to the backstop, so the far targets stand clear of the scrub. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float FarRise = 3.f;

	/** Rolling ground outside the lane (m up and down). */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float RollHeight = 1.8f;

	/** Scales every boulder hill's height. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float KoppieHeight = 1.f;

	/** Height of the mountains on the horizon (m). */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float MountainHeight = 260.f;

	/** Depth of the dry wash that crosses the range (m). */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Layout")
	float WashDepth = 1.1f;

	// ---------- Plants and rocks (multipliers, 1 = the designed look) ----------

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float Density = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float ShrubDensity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float SucculentDensity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float GrassDensity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float FlowerDensity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float QuiverTreeDensity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float RockDensity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float StoneDensity = 1.f;

	/** Small plants and stones are only placed this far from the lane's centre line (m); beyond, only shrubs and rocks. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float DetailReach = 110.f;

	/** Small things disappear beyond this distance from the eye (m). */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	float SmallCull = 80.f;

	/** Dry grass colour (the grass meshes are green: they are greyed, then tinted with this). */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Plants")
	FLinearColor DryGrassTint = FLinearColor(0.78f, 0.66f, 0.45f);

	// ---------- Light ----------

	/** Sun height, degrees (late afternoon: long shadows across the sand). */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float SunPitch = 24.f;

	/** Where the sun stands, degrees around the shooter: 0 = straight downrange, 90 = right, -90 = left. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float SunBearing = -118.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float SunLux = 75000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float SunKelvin = 4900.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float SkyLightIntensity = 1.f;

	/** Dust in the sky (multiplies the engine's default aerosol): higher = paler horizon. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float SkyHaze = 2.2f;

	/** Clouds: a few high, scattered ones. */
	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	bool bClouds = true;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float FogDensity = 0.006f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float FogFalloff = 0.05f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	FLinearColor FogColor = FLinearColor(0.55f, 0.52f, 0.47f);

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float ExposureBias = -0.6f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float EyeMinEV = 10.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float EyeMaxEV = 15.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float WhiteBalance = 6300.f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float Saturation = 0.95f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float Contrast = 1.06f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float HighlightContrast = 0.6f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float ShadowContrast = 0.9f;

	UPROPERTY(Config, EditAnywhere, Category = "Desert|Light")
	float Bloom = 0.3f;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BuildGeometry() override;
	virtual void SpawnLightingIfMissing() override;
	virtual float TargetGroundZ(float X, float Y) const override { return GroundHeight(X, Y); }
	virtual float TargetSideM(int32 Index) const override;
	virtual void DefaultSteelLayout(TArray<FHoldoverSteelPlacement>& Out) const override;
	virtual FTransform MonitorTransform() const override;

private:
	// ---- Layout (metres)
	float Noise(float X, float Y, float Scale, float Off) const; // 0..1
	float LaneEdge(float X, float Y) const;
	float LaneOpen(float X, float Y) const;      // 1 in the cleared lane, 0 in the veld
	float Backstop(float Y) const;
	float BackstopHeightAt(float X, float Y) const;
	float KoppieAt(float X, float Y, float* OutRock = nullptr) const; // hill height; OutRock 0..1 how rocky
	float WashDistance(float X, float Y) const;  // sideways metres to the dry wash's centre
	float TrackDistance(float X, float Y, float* OutRut = nullptr) const; // to the two-track's centre; OutRut 0..1 in a wheel rut
	float FireDistance(float X, float Y) const;
	float TargetY(int32 Index) const;
	float SignY(float D) const;
	bool OnPad(float X, float Y, float Margin = 0.f) const;
	bool KeepClear(float X, float Y, float Margin) const; // nothing taller than ankle height
	bool KeepLow(float X, float Y) const;                  // only low plants (inside the lane)
	bool NearShotSpot(float X, float Y, float Radius, float Cone) const;
	FVector At(float X, float Y, float Sink = 0.f) const;
	FVector AtLow(float X, float Y, float R, float Sink = 0.f) const;

	// ---- Ground
	void BuildGround();
	void BuildGeneratedGround();

	// ---- Plants and rocks
	void FindAssets();
	void PileKoppies(FRandomStream& R);
	void ScatterOutcrops(FRandomStream& R);
	void ScatterStones(FRandomStream& R);
	void GrowQuiverTrees(FRandomStream& R);
	void GrowShrubs(FRandomStream& R);
	void GrowSucculents(FRandomStream& R);
	void GrowGrass(FRandomStream& R);
	void GrowFlowers(FRandomStream& R);
	void ScatterDeadWood(FRandomStream& R);

	// ---- Range furniture
	void PlaceRangeProps();
	void BuildShelter();
	void BuildFences();
	void BuildPowerLine();
	void PlaceSign(float X, float Y, const FString& Label);
	bool PlaceProp(const TArray<FString>& Names, const FVector& LocM, float YawDeg, bool bCollide = true, float Scale = 1.f, float Pitch = 0.f, float Roll = 0.f);
	UStaticMeshComponent* Beam(const FVector& A, const FVector& B, float W, float H, UMaterialInterface* Mat, float Roll = 0.f, bool bCollide = true);
	UStaticMeshComponent* Rod(const FVector& A, const FVector& B, float Diameter, UMaterialInterface* Mat, const FLinearColor& Color, bool bCollide);

	// ---- Instancing
	void AddStatic(UStaticMesh* Mesh, const FTransform& T, bool bCollide, float CullM, bool bShadow = true, UMaterialInterface* Override = nullptr);
	bool PlaceFrom(const TArray<UStaticMesh*>& L, FRandomStream& R, const FTransform& T, bool bCollide, float CullM, bool bShadow = true, UMaterialInterface* Override = nullptr);
	void Flush();
	UHierarchicalInstancedStaticMeshComponent* Batch(UStaticMesh* Mesh, bool bCollide, float CullM, bool bShadow, UMaterialInterface* Override);

	TMap<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Batches;
	TMap<UHierarchicalInstancedStaticMeshComponent*, TArray<FTransform>> Pending;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> GroundParts;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> DirtPhys;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> RockPhys;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> WoodPhys;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> MetalPhys;

	/** The dry, bleached material for each grass mesh (the meshes' own material is summer green); kept alive by KeepAlive. */
	TMap<UStaticMesh*, UMaterialInterface*> DryGrassMats;

	/** Plain-colour versions of the engine shape material, for instanced rods (wires); kept alive by KeepAlive. */
	TMap<uint32, UMaterialInterface*> ColorMats;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> KeepAlive;

	// Asset lists
	TArray<UStaticMesh*> Boulders, BoulderPiles, Cliffs, Rocks, Stones, Pebbles, QuiverTrees, DeadQuiver, BigShrubs, Shrubs,
		LowShrubs, Succulents, Flowers, Grass, DeadWood, Litter;

	// Helpers
	UStaticMesh* LoadMesh(const FString& Path) const;
	TArray<UStaticMesh*> MeshesUnder(const FString& Folder, const TCHAR* Skip = nullptr) const;
	UMaterialInterface* LoadMaterial(const FString& Path) const;

	// Check pictures (holdover.RangeShots)
	void UpdateRangeShots(float DeltaSeconds);
	float ShotClock = 0.f;
	uint64 ShotFrameStart = 0;
	int32 ShotStep = 0;

	UPROPERTY(Transient)
	TObjectPtr<AActor> ShotCamera;
};
