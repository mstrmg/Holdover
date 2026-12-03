#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/HoldoverTypes.h"
#include "Core/HoldoverBulletReceiver.h"
#include "HoldoverBallisticsSubsystem.generated.h"

class UHoldoverAtmosphereSubsystem;

/** Fired for every contact of a bullet with anything: entry, exit, each ricochet. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FHoldoverOnBulletImpact, const FHoldoverBulletImpact& /*Impact*/, EHoldoverImpactResult /*Result*/);

/** How the barrel launches this particular shot (from the gun, not the ammo). */
struct FHoldoverLaunch
{
	float TwistInches = 10.f;       // one turn per this many inches; 0 = smoothbore (no spin effects)
	bool bRightHandTwist = true;
};

/** How a surface treats bullets. One per physical surface type (DefaultEngine.ini). */
USTRUCT(BlueprintType)
struct FHoldoverSurfaceBallistics
{
	GENERATED_BODY()

	/** Below this angle to the surface (degrees) a bullet may glance off. Hard, smooth surfaces glance more. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface")
	float RicochetAngleDeg = 6.f;

	/** Fraction of speed kept after a glance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface")
	float RicochetSpeedKeep = 0.5f;

	/** The bullet leaves at this multiple of its incoming angle (soft ground throws it up steeper). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface")
	float RicochetAngleScale = 1.2f;

	/** Can bullets go through it (wood: yes; dirt and rock: no, they stop in it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface")
	bool bPenetrable = false;

	/** Material resistance for penetration, Pa (wood about 28e6). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface")
	float StrengthPa = 28e6f;

	/** Material density, kg/m^3 (pine about 500). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface")
	float DensityKgM3 = 500.f;

	/** Thickest piece the game looks for an exit through, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface")
	float MaxThicknessCm = 60.f;
};

/**
 * Flies every bullet in the world. No hitscan: each frame is split into short steps and each
 * step is traced against the "Bullet" channel, so travel time, drop and drift are real.
 *
 * Physics per step (Ballistics/HoldoverBallisticsMath.h): standard G1/G7 drag against Mach
 * number scaled by the load's ballistic coefficient and today's air density, drag on the speed
 * through the moving air (wind), gravity, Coriolis, spin drift; gyroscopic stability decides
 * whether the bullet flies point first or tumbles. At surfaces: glancing hits ricochet, wood is
 * penetrated with real speed loss, paper and other receivers decide for themselves.
 */
UCLASS()
class HOLDOVER_API UHoldoverBallisticsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Every contact of every bullet. Bind visuals and sounds here (impacts, decals, ricochet whine). */
	FHoldoverOnBulletImpact OnBulletImpact;

	/**
	 * Launch a bullet. Velocity in cm/s (the muzzle velocity for this shot, already including
	 * barrel length, powder temperature and shot-to-shot spread; see RollMuzzleVelocity).
	 * Actors in IgnoreActors are never hit.
	 */
	void FireBullet(const FHoldoverBulletSpec& Spec, const FHoldoverLaunch& Launch, const FVector& Origin, const FVector& Velocity,
		AActor* Shooter, const TArray<AActor*>& IgnoreActors);

	/** Muzzle velocity (m/s) for one shot: barrel length, today's powder temperature and a random shot-to-shot spread. */
	float RollMuzzleVelocity(const FHoldoverBulletSpec& Spec, float BarrelInches) const;

	/**
	 * Angle in radians the bore must point above the sight line so the bullet crosses the sight line
	 * again at the zero distance. Solved by flying the real trajectory under standard conditions
	 * (15 C, sea level, no wind), the way a gun is zeroed and the sights stay put afterwards.
	 * @param SightHeightCm  Height of the sight line above the bore.
	 */
	static float ComputeZeroAngle(const FHoldoverBulletSpec& Spec, float BarrelInches, float SightHeightCm, float GravityZ);

	/** Gyroscopic stability factor for this load from this barrel in today's air (>1.4 stable, <1 tumbles). */
	float ComputeStability(const FHoldoverBulletSpec& Spec, const FHoldoverLaunch& Launch, float MuzzleVelocityMps) const;

	/** How a physical surface type treats bullets. */
	const FHoldoverSurfaceBallistics& GetSurface(EPhysicalSurface Surface) const;

	int32 GetBulletsInFlight() const { return Bullets.Num(); }

	// UTickableWorldSubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FBullet
	{
		FVector Position;            // cm
		FVector Velocity;            // cm/s
		uint8 DragModel = 0;         // EHoldoverDragModel
		float BcKgM2 = 0.f;
		float DragScale = 1.f;       // > 1 while wobbling or tumbling
		float MassKg = 0.f;
		float DiameterCm = 0.f;
		float Stability = 0.f;       // Miller Sg at launch
		float SpinSign = 1.f;        // +1 right-hand twist (drifts right), -1 left-hand
		float SpinDriftDone = 0.f;   // cm of spin drift already applied
		float Age = 0.f;
		float MaxAge = 6.f;
		float DistanceM = 0.f;
		int32 PassThroughs = 0;
		int32 Ricochets = 0;
		bool bTumbling = false;
		EHoldoverBulletType BulletType = EHoldoverBulletType::FMJ;
		FName LoadId;
		FName Caliber;
		TWeakObjectPtr<AActor> Shooter;
		TArray<TWeakObjectPtr<AActor>> Ignore;
	};

	/** Moves one bullet through one step. Returns false when the bullet is finished. */
	bool StepBullet(FBullet& B, float Dt, float GravityZ);

	/**
	 * Handles one surface contact. Returns true if the bullet keeps flying. InOutStart becomes where it carries on from;
	 * bOutNewPath is set when it leaves on a new path (ricochet, exit) rather than straight on through something thin.
	 */
	bool HandleContact(FBullet& B, const FHitResult& Hit, const FVector& Dir, FVector& InOutStart, FCollisionQueryParams& Params, bool& bOutNewPath);

	FHoldoverBulletImpact MakeImpact(const FBullet& B, const FHitResult& Hit) const;
	void Broadcast(FHoldoverBulletImpact& Impact, EHoldoverImpactResult Result, const FVector& OutDir, float OutSpeedMps);

	/** Finds where a straight path entering Hit's component leaves it again. */
	bool FindExit(const FHitResult& Entry, const FVector& Dir, float MaxDepthCm, FHitResult& OutExit) const;

	TArray<FBullet> Bullets;

	UPROPERTY()
	TObjectPtr<UHoldoverAtmosphereSubsystem> Atmosphere;

	/** Indexed by EPhysicalSurface. */
	TArray<FHoldoverSurfaceBallistics> Surfaces;

	static constexpr int32 MaxBullets = 512;
	static constexpr float MaxStep = 1.f / 240.f;
	static constexpr int32 MaxPassThroughs = 6;
	static constexpr int32 MaxRicochets = 2;
};
