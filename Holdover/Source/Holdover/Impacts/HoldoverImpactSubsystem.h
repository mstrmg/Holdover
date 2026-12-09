#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/HitResult.h"
#include "Core/HoldoverBulletReceiver.h"
#include "HoldoverImpactSubsystem.generated.h"

class AActor;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** What a bullet struck, as far as the look and sound of the impact go (finer than the physical surfaces). */
UENUM(BlueprintType)
enum class EHoldoverImpactSurface : uint8
{
	Default,    // anything unknown: a neutral grey chip and puff
	Paper,      // the printed face of a paper target
	Cardboard,  // the backer outside the paper, cardboard silhouettes
	Steel,      // plates, poppers, gongs (painted)
	Wood,       // sawn timber: posts, beams, benches
	Bark,       // standing trees, logs and stumps
	Dirt,       // bare earth: backstop, paths
	Litter,     // forest floor of dead leaves
	Grass,
	Moss,
	Gravel,
	Rock,
	Concrete
};

/**
 * Everything a bullet leaves behind where it lands, for every surface: holes and marks (decals that stay until the
 * range is reset), debris thrown out of the strike (soil clods, leaf pieces, splinters, bark, stone chips, lead
 * fragments, paper confetti), dust and powder, sparks off steel and rock, and the sound of the strike carried at the
 * speed of sound.
 *
 * It listens to every bullet contact the ballistics reports (entry, exit, ricochet) and works out the surface from
 * the physical material and what was hit (the woods range also says whether the ground there is leaf litter, grass,
 * moss, soil or gravel). Nothing has to be placed in a level.
 *
 * Textures and materials come from tools/fx/gen_impact_textures.py and tools/unreal/import_impacts.py (/Game/FX/Impacts),
 * sounds from tools/audio/make_impact_audio.py (/Game/Audio/Impacts). Without them nothing shows and nothing is heard;
 * the game still plays. Every amount is a config value ([/Script/Holdover.HoldoverImpactSubsystem] in DefaultGame.ini).
 */
UCLASS(Config = Game)
class HOLDOVER_API UHoldoverImpactSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Removes every mark and all flying debris (range reset). Safe to call from anywhere. */
	static void ClearAll(const UObject* WorldContext);

	/** Removes the marks on one actor (fresh paper on a target, repainted steel). */
	static void ClearMarksOn(AActor* Actor);

	/** The impact of one bullet contact. Velocity in cm/s at contact. bExit: the bullet is coming out of this surface. */
	void SpawnImpact(const FHitResult& Hit, const FVector& Velocity, float MassKg, float DiameterCm, bool bExit, bool bRicochet, bool bPassedThrough, bool bTumbling = false);

	/** Decides what the hit surface looks and sounds like. */
	EHoldoverImpactSurface ClassifySurface(const FHitResult& Hit) const;

	static const TCHAR* SurfaceName(EHoldoverImpactSurface Surface);

	// ---------- Tuning (DefaultGame.ini, [/Script/Holdover.HoldoverImpactSubsystem]) ----------

	/** Most marks kept in the world before the oldest go (holes on paper count too). */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	int32 MaxMarks = 700;

	/** Marks fade out when they are this small on screen (fraction of the screen), so far ones cost nothing. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float MarkFadeScreenSize = 0.0015f;

	/** Multiplies how many pieces fly out of each strike. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float DebrisAmount = 1.f;

	/** Multiplies how much dust and powder each strike raises. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float DustAmount = 1.f;

	/** Multiplies the sparks off steel and rock. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float SparkAmount = 1.f;

	/** Seconds pieces lie on the ground before they shrink away. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float RestTime = 14.f;

	/** Gentle breeze that carries the dust, cm/s. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	FVector Wind = FVector(6.f, 20.f, 0.f);

	/** Overall loudness of impact sounds. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float Volume = 1.f;

	/** Speed of sound, m/s: a strike 100 m away is heard about 0.3 s after it is seen. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float SpeedOfSound = 343.f;

	/** Above this speed (m/s) a bullet counts as a jacketed rifle bullet (cleaner holes, sparks off steel). */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float RifleSpeed = 560.f;

	/** Rotates every directional mark (grain, smears) in its plane, degrees; set once so marks line up with the textures. */
	UPROPERTY(Config, EditAnywhere, Category = "Impacts")
	float MarkRollOffset = 0.f;

	// USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	// ---------------------------------------------------------------- particles
	enum class EKind : uint8 { Bit, Dust, Spark };

	struct FParticle
	{
		EKind Kind = EKind::Bit;
		bool bActive = false;
		bool bResting = false;
		bool bFlutter = false;     // leaves and paper: high drag, swaying fall
		bool bFacing = true;       // dust: faces the eye
		float Age = 0.f;
		float Life = 1.f;
		float Delay = 0.f;
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		float Drag = 0.f;          // 1/s
		float Gravity = 1.f;       // fraction of gravity (dust rises a little: negative)
		FVector SpinAxis = FVector::UpVector;
		float SpinRate = 0.f;      // deg/s
		FQuat Rot = FQuat::Identity;
		FVector2D Size0 = FVector2D(1.f, 1.f);
		FVector2D Size1 = FVector2D(1.f, 1.f);
		float Frame = 0.f;
		float Peak = 1.f;          // dust opacity, spark brightness, bit brightness
		FLinearColor Color = FLinearColor::White;
		float FloorZ = -1e9f;      // pieces stop on this height
		FVector FloorN = FVector::UpVector;
		FVector FloorP = FVector::ZeroVector;
		float Phase = 0.f;
		float RestAge = 0.f;
	};

	struct FBitSpec
	{
		int32 Count = 10;
		TArray<int32> Frames;
		FVector2D SizeCm = FVector2D(0.5f, 1.5f);
		FVector2D Speed = FVector2D(200.f, 600.f);   // cm/s
		float ConeDeg = 40.f;                         // spread round the throw direction
		float Brightness = 1.f;
		bool bFlutter = false;
		float Aspect = 1.f;                           // > 1: long pieces (splinters)
		float Life = 2.5f;
		float Drag = 0.6f;
	};

	void SpawnBits(const FBitSpec& Spec, const FVector& At, const FVector& Dir, const FParticle& Floor, float Scale);
	void SpawnDust(const FVector& At, const FVector& Vel, float Size0, float Size1, float Life, float Opacity, const FLinearColor& Color, int32 FrameLo, int32 FrameHi, float Rise, float Drag, float Delay = 0.f);
	void SpawnJet(const FVector& At, const FVector& Dir, float Width, float Length, float Life, float Opacity, const FLinearColor& Color);
	void SpawnSparks(const FVector& At, const FVector& Normal, const FVector& Along, int32 Count, float Speed, float Flat, const FLinearColor& Color, float Brightness);
	FParticle* Grab(EKind Kind);
	void UpdateParticles(float Dt);
	FParticle MakeFloor(const FHitResult& Hit, bool bGroundHit) const;

	// ---------------------------------------------------------------- marks
	enum class EAtlas : uint8 { Paper, Steel, Wood, Ground, Num };
	UDecalComponent* AddMark(EAtlas Atlas, int32 Frame, const FHitResult& Hit, const FVector& Point, const FVector& Normal,
		float WidthCm, float HeightCm, float DepthCm, float RollDeg, const FLinearColor& Tint);
	float GrainRoll(const FHitResult& Hit, const FVector& Normal) const;
	FLinearColor MarkTint(float Bright) const;
	float AlongRoll(const FVector& Normal, const FVector& Dir) const;

	// ---------------------------------------------------------------- per surface
	void ImpactPaper(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, bool bCardOnly, bool bRifle, bool bTumbling);
	void ImpactSteel(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy, bool bRifle);
	void ImpactWood(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy, bool bExit, bool bBark);
	void ImpactGround(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy, EHoldoverImpactSurface Surface, bool bRicochet);
	void ImpactHard(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy, EHoldoverImpactSurface Surface, bool bRicochet);

	// ---------------------------------------------------------------- sound
	struct FPendingSound
	{
		TWeakObjectPtr<USoundBase> Sound;
		FVector Location = FVector::ZeroVector;
		float Volume = 1.f;
		float Pitch = 1.f;
		float Delay = 0.f;
		bool bFar = false;
	};
	void QueueSound(const FString& Set, const FVector& Location, float Volume, float Pitch, bool bFar = false);
	USoundAttenuation* Attenuation(bool bFar);
	TArray<FPendingSound> PendingSounds;
	TMap<FString, int32> LastVariant;

	// ---------------------------------------------------------------- setup
	void EnsureReady();
	void OnBallisticsImpact(const FHoldoverBulletImpact& Impact, EHoldoverImpactResult Result);
	void ClearAllInternal();
	void UpdateTestShots(float DeltaTime);

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> BitsISM;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> DustISM;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> SparkISM;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> MarkMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDecalComponent>> Marks;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> NearAtt;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> FarAtt;

	UPROPERTY(Transient)
	TObjectPtr<USoundConcurrency> Concurrency;

	TArray<FParticle> Bits;
	TArray<FParticle> Dust;
	TArray<FParticle> Sparks;
	int32 NextBit = 0;
	int32 NextDust = 0;
	int32 NextSpark = 0;
	int32 MarkSort = 0;
	bool bReady = false;
	bool bWarned = false;
	FDelegateHandle BallisticsHandle;

	// Test pictures (holdover.ImpactShots)
	struct FTestShot
	{
		FName Load;
		FVector2D Offset = FVector2D::ZeroVector; // cm on the surface (right, up)
		bool bSlowMo = false;
		float FromAngleDeg = 0.f;                 // turns the line of fire sideways (glancing hits)
	};
	struct FTestStation
	{
		FString Name;
		EHoldoverImpactSurface Force = EHoldoverImpactSurface::Default; // ground stations: this surface, not a weighted pick
		bool bForce = false;
		FVector Target = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		FVector From = FVector::ZeroVector;      // where the bullets come from
		FVector SideCam = FVector::ZeroVector;   // slow-motion pictures
		FVector CloseCam = FVector::ZeroVector;  // the mark close up
		FVector BackCam = FVector::ZeroVector;   // behind (paper), zero = none
		TWeakObjectPtr<UPrimitiveComponent> TargetComp; // the piece being struck, if known (for the line-of-fire check)
		TArray<FTestShot> Shots;
	};
	void BuildTestStations();
	void PlaceTestCamera(const FVector& At, const FVector& LookAt);
	void HideOccluders(const FVector& From, const FVector& To);
	void TestScreenshot(const FString& Label);

	TArray<FTestStation> TestStations;
	int32 TestStep = -1;       // -1 off, 0 starting, 1 running
	int32 TestStation = 0;
	int32 TestShot = 0;
	int32 TestPhase = 0;
	int32 TestFrame = 0;
	float TestClock = 0.f;
	float TestImpactTime = -1.f;
	float TestFireTime = -1.f;
	bool bTestForce = false;
	EHoldoverImpactSurface TestForce = EHoldoverImpactSurface::Default;
	TArray<FString> TestLog;

	UPROPERTY(Transient)
	TObjectPtr<AActor> TestCamera;

	UPROPERTY(Transient)
	TObjectPtr<AActor> TestPlate;

	static constexpr int32 NumBits = 700;
	static constexpr int32 NumDust = 220;
	static constexpr int32 NumSparks = 240;
};
