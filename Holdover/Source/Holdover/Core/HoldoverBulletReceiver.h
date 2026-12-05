#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Engine/HitResult.h"
#include "HoldoverBulletReceiver.generated.h"

/** What happened to the bullet at one contact with a surface. */
UENUM(BlueprintType)
enum class EHoldoverImpactResult : uint8
{
	Stopped,       // the bullet ends here
	PassedThrough, // entry into something thin it goes through (paper, a board); an Exited contact follows for solid objects
	Exited,        // the exit point on the far side of something it went through
	Ricocheted     // glanced off and keeps flying in OutDirection
};

/**
 * Result of a bullet striking something. Sent to IHoldoverBulletReceiver::ReceiveBulletHit
 * and, for every contact with anything, to UHoldoverBallisticsSubsystem::OnBulletImpact.
 */
struct FHoldoverBulletImpact
{
	FHitResult Hit;                                   // PhysMaterial is filled in
	FVector Velocity = FVector::ZeroVector;           // cm/s at this contact (before any loss)
	float MassKg = 0.f;
	float DiameterCm = 0.f;
	TWeakObjectPtr<AActor> Shooter;

	// Added by the ballistics rework.
	float SpeedMps = 0.f;          // |Velocity| in m/s
	float EnergyJ = 0.f;           // kinetic energy, joules
	float MomentumNs = 0.f;        // mass * speed, newton-seconds
	float IncidenceDeg = 90.f;     // angle between the path and the surface: 90 = square on, 0 = grazing
	float TimeOfFlight = 0.f;      // seconds since the shot
	float DistanceM = 0.f;         // path length flown so far, metres
	FName LoadId;                  // ammo library id, e.g. "556x45_55_FMJBT"
	FName Caliber;                 // e.g. "5.56x45"
	bool bExit = false;            // true at the far side of something penetrated (exit hole, splinters)
	bool bAfterRicochet = false;   // the bullet already glanced off something (deformed, tumbling, maybe a fragment)
	bool bTumbling = false;        // flying sideways (unstable or after a ricochet/penetration): oval holes, less reach
	bool bSupersonic = false;      // faster than sound at this point
	FVector OutDirection = FVector::ZeroVector;       // unit direction it leaves in (pass-through, exit, ricochet), zero if stopped
	float OutSpeedMps = 0.f;                          // speed it leaves with
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UHoldoverBulletReceiver : public UInterface
{
	GENERATED_BODY()
};

/** Implemented by actors that react to bullets (paper targets, steel, poppers). */
class HOLDOVER_API IHoldoverBulletReceiver
{
	GENERATED_BODY()

public:
	/**
	 * Called when a simulated bullet hits this actor.
	 * @param OutExitVelocityScale  Set to the fraction of speed the bullet keeps if it passes through (paper about 0.98).
	 * @return true if the bullet passes through and keeps flying, false if it stops here.
	 */
	virtual bool ReceiveBulletHit(const FHoldoverBulletImpact& Impact, float& OutExitVelocityScale) = 0;
};
