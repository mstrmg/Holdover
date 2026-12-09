#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "HoldoverTypes.generated.h"

/** Trace channel every simulated bullet uses ("Bullet" in DefaultEngine.ini). */
#define ECC_HoldoverBullet ECC_GameTraceChannel1

/** What sits in the chamber. */
UENUM(BlueprintType)
enum class EHoldoverChamber : uint8
{
	Empty,
	Live,   // unfired round
	Spent,  // fired case still in the chamber (only until the slide or bolt extracts it)
	Dud     // round that failed to fire: still a full round, but it will not fire again
};

/** How the slide or bolt is currently moving. */
UENUM(BlueprintType)
enum class EHoldoverSlideMotion : uint8
{
	Idle,         // at rest: in battery, or locked back on the slide stop
	Cycling,      // driven by the shot, travelling to the rear
	HandPulling,  // the player is pulling it back
	HandHeld,     // held at the rear by the player's hand
	Returning     // spring is driving it forward
};

UENUM(BlueprintType)
enum class EHoldoverFireMode : uint8
{
	Safe,
	Semi,
	Auto
};

UENUM(BlueprintType)
enum class EHoldoverMalfunction : uint8
{
	None,
	Stovepipe,   // spent case caught upright in the ejection port; slide slightly open
	DoubleFeed,  // fresh round pushed into the back of a case still in the chamber
	Dud          // the round in the chamber did not go off (fixed by tap-rack)
};

/** One physical magazine. Each keeps its own count, wherever it is. */
USTRUCT(BlueprintType)
struct FHoldoverMagazine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magazine")
	int32 Rounds = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magazine")
	int32 Capacity = 15;

	/** Stable id so a specific mag can be followed (pouch, gun, ground). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magazine")
	int32 Id = 0;

	/** The ammo it is loaded with (an ammo library load id; None = the gun's default load). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magazine")
	FName LoadId;

	FHoldoverMagazine() = default;
	FHoldoverMagazine(int32 InRounds, int32 InCapacity, int32 InId)
		: Rounds(InRounds), Capacity(InCapacity), Id(InId) {}

	bool IsEmpty() const { return Rounds <= 0; }
	bool IsFull() const { return Rounds >= Capacity; }
};

/** Standard drag curve the ballistic coefficient refers to. */
UENUM(BlueprintType)
enum class EHoldoverDragModel : uint8
{
	G1, // flat-base reference shape: pistol bullets, round and flat noses
	G7  // long boat-tail reference shape: modern rifle bullets
};

/** How the bullet is built; decides how it behaves in wood, dirt and steel. */
UENUM(BlueprintType)
enum class EHoldoverBulletType : uint8
{
	FMJ,          // full metal jacket, lead core
	HollowPoint,  // expands, penetrates less
	SoftPoint,    // exposed lead tip, expands
	OpenTipMatch, // match bullet, small hollow tip
	SteelCore     // steel penetrator inside the jacket (M855 style)
};

/**
 * One load of ammunition: the bullet and how fast a given barrel throws it.
 * Units: metres, seconds, grams, millimetres unless the name says otherwise.
 * Real loads live in the ammo library (Ballistics/HoldoverAmmo.h); guns copy one.
 */
USTRUCT(BlueprintType)
struct FHoldoverBulletSpec
{
	GENERATED_BODY()

	/** Stable id of the load in the ammo library, e.g. "9x19_124_FMJ". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Load")
	FName LoadId = TEXT("9x19_124_FMJ");

	/** Name shown to the player, e.g. "9 mm 124 gr FMJ". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Load")
	FText DisplayName;

	/** Cartridge the load fits, e.g. "9x19", ".45ACP", "5.56x45", "7.62x39", "7.62x51". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Load")
	FName Caliber = TEXT("9x19");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Load")
	EHoldoverBulletType BulletType = EHoldoverBulletType::FMJ;

	/** Bullet mass in grams (9 mm 124 grain is 8.04 g; 1 grain = 0.0648 g). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bullet", meta = (ClampMin = "0.5"))
	float MassGrams = 8.04f;

	/** Bullet diameter in millimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bullet", meta = (ClampMin = "1"))
	float DiameterMm = 9.02f;

	/** Bullet length in millimetres (decides how much spin it needs to fly point first). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bullet", meta = (ClampMin = "1"))
	float BulletLengthMm = 15.5f;

	/** Which standard drag curve BallisticCoefficient refers to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bullet")
	EHoldoverDragModel DragModel = EHoldoverDragModel::G1;

	/** Ballistic coefficient in lb/in^2, as printed on ammo boxes and in bullet makers' tables. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bullet", meta = (ClampMin = "0.02", ClampMax = "1.5"))
	float BallisticCoefficient = 0.150f;

	/** Muzzle velocity in m/s from a barrel of ReferenceBarrelInches at ReferenceTempC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Velocity", meta = (ClampMin = "50"))
	float MuzzleVelocity = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Velocity", meta = (ClampMin = "1"))
	float ReferenceBarrelInches = 4.9f;

	/** m/s gained (or lost) per inch of barrel longer (or shorter) than the reference. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Velocity", meta = (ClampMin = "0"))
	float VelocityPerInch = 6.f;

	/** Shot-to-shot standard deviation of muzzle velocity, m/s (makes far groups taller than wide). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Velocity", meta = (ClampMin = "0"))
	float MuzzleVelocitySD = 5.f;

	/** m/s of muzzle velocity per degree C of powder temperature (hot ammo is faster). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Velocity", meta = (ClampMin = "0"))
	float TempSensitivity = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Velocity")
	float ReferenceTempC = 21.f;

	/** Powder charge in grains (for recoil and flash, used by the gun). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Load", meta = (ClampMin = "0"))
	float PowderChargeGrains = 5.5f;

	/** Mechanical accuracy of gun and ammo, in minutes of angle (cone diameter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ballistics", meta = (ClampMin = "0"))
	float AccuracyMOA = 3.0f;

	/** Distance in metres at which the sights are zeroed for this load. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ballistics", meta = (ClampMin = "5"))
	float ZeroDistanceMeters = 25.f;

	/** Seconds before an in-flight bullet is dropped from the simulation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ballistics", meta = (ClampMin = "0.5"))
	float MaxFlightTime = 6.f;

	float GetMassKg() const { return MassGrams * 0.001f; }
	float GetMassGrains() const { return MassGrams / 0.06479891f; }

	/** Muzzle velocity in m/s from a barrel of the given length with the powder at the given temperature. */
	float GetMuzzleVelocity(float BarrelInches, float PowderTempC) const
	{
		const float V = MuzzleVelocity + (BarrelInches - ReferenceBarrelInches) * VelocityPerInch
			+ (PowderTempC - ReferenceTempC) * TempSensitivity;
		return FMath::Max(V, 50.f);
	}

	/** True if the bullet leaves the muzzle faster than sound (cracks all the way downrange). */
	bool IsSupersonic(float BarrelInches, float PowderTempC, float SpeedOfSound) const
	{
		return GetMuzzleVelocity(BarrelInches, PowderTempC) > SpeedOfSound;
	}
};

/**
 * Changes to a shot from what is fitted to the gun (suppressor, muzzle device).
 * Set by the gun's attachments; applied by AHoldoverGun when the bullet leaves.
 */
USTRUCT(BlueprintType)
struct FHoldoverShotModifiers
{
	GENERATED_BODY()

	/** Multiplies muzzle velocity (a suppressor adds about 1-3%: 1.02). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (ClampMin = "0.5", ClampMax = "1.5"))
	float VelocityScale = 1.f;

	/** Point of impact shift in minutes of angle, positive = up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot")
	float ShiftUpMOA = 0.f;

	/** Point of impact shift in minutes of angle, positive = right. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot")
	float ShiftRightMOA = 0.f;

	/** Extra dispersion in MOA added to the gun's own (a loose muzzle device). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (ClampMin = "0"))
	float ExtraDispersionMOA = 0.f;
};
