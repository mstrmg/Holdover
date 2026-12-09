#pragma once

#include "CoreMinimal.h"
#include "HoldoverAttachmentCatalog.generated.h"

class UStaticMesh;

/**
 * Every optic, mount and suppressor in the game, and which gun takes which. Numbers come from the Blender build
 * (tools/blender/build_attachments.py, which prints them as it builds) and from real parts of the same kind;
 * docs/weapons/ATTACHMENTS.md lists them with where they come from.
 *
 * All lengths here are in centimetres in the gun model's own space: X forward along the bore, Z up, bore at Z = 0.
 */

UENUM(BlueprintType)
enum class EHoldoverOpticKind : uint8
{
	RedDot,  // 1x, a collimated dot: the dot sits on the target whatever the eye does, as long as the eye sees the dot
	Prism    // fixed magnification, etched reticle, short eye relief and a small eyebox
};

/** One optic. Its mesh's origin is the middle of the clamp's bottom face, X forward. */
struct FHoldoverOpticDef
{
	FName Id;
	FText Name;
	FText Description;
	/** /Game/Attachments/<Mesh>. */
	FString Mesh;
	EHoldoverOpticKind Kind = EHoldoverOpticKind::RedDot;
	bool bForPistols = false;

	/** Optic axis height above the mount surface. */
	float AxisHeight = 0.f;
	/** Rear and front end of the optic along X, from its origin. */
	float EyeEnd = 0.f;
	float FrontEnd = 0.f;
	/** Clamp (recoil lug) length and where its middle is from the origin. */
	float ClampLength = 0.f;
	float ClampCenter = 0.f;

	/** Distance from the rear lens the eye must be at to see the whole picture (0 = any distance). */
	float EyeRelief = 0.f;
	float Magnification = 1.f;
	/** Field of view through the optic, degrees of the world. */
	float TrueFovDeg = 0.f;
	/** Exit pupil diameter, cm: how far the eye may move off the axis before the picture goes dark. */
	float ExitPupil = 0.f;
	/** Red dot size, MOA. */
	float DotMOA = 0.f;
	/** Rear (ocular) and front (objective) lens: X from the origin and radius. */
	float OcularX = 0.f;
	float OcularRadius = 0.f;
	float ObjectiveX = 0.f;
	float ObjectiveRadius = 0.f;

	/** Distance the optic is zeroed at, metres. */
	float ZeroMeters = 50.f;
	float WeightGrams = 0.f;
};

/** How a gun takes an optic: a rail (rifles) or a plate on the slide (pistols). */
struct FHoldoverMountDef
{
	FName GunId;
	/** Mount part mesh, modeled in the gun's own space (empty: the gun has its own rail). */
	FString Mesh;
	/** Bone the mount and optic ride on (Root, or Slide on pistols). */
	FName Bone = TEXT("Root");
	/** Rail: usable length along X and the top of the rail. Plate: where the optic's origin sits. */
	bool bPlate = false;
	float RailX0 = 0.f;
	float RailX1 = 0.f;
	float Top = 0.f;
	float PlateX = 0.f;
	/** Where the shooter's eye is along X in the aimed hold (for placing an optic with a fixed eye relief). */
	float EyeX = 0.f;
	/** A flip-up iron sight that folds down when an optic is fitted (AR carbine). */
	FName FoldBone;
	FVector FoldAxis = FVector(0.f, 1.f, 0.f);
	float FoldDegrees = 0.f;
	float WeightGrams = 0.f;
};

/** One suppressor and what it does to the gun. Its mesh's origin is the muzzle, X forward. */
struct FHoldoverSuppressorDef
{
	FName Id;
	FText Name;
	FText Description;
	FString Mesh;
	/** Cartridge it is made for ("9x19", ".45ACP", "5.56x45", "7.62x39", "7.62x51"). */
	FName Caliber;
	/** How far it reaches past the muzzle, and its radius. */
	float Length = 0.f;
	float Radius = 0.f;
	float WeightGrams = 0.f;
	/** Pistol cans have a booster (a spring piston that lets the tilting barrel still unlock). */
	bool bBooster = false;

	// ---- Sound (used when the suppressed recordings are missing: the plain shot is turned down instead) ----
	/** Loudness of the shot blast compared with no suppressor (0.2 is about 30 dB quieter at the ear, sounds like a nail gun). */
	float ShotVolume = 0.22f;
	float TailVolume = 0.3f;
	/** The action is now one of the loudest parts; gas guns run harder suppressed and clatter more. */
	float MechVolume = 1.f;

	// ---- Flash and smoke ----
	float FlashScale = 0.06f;
	/** First round pop: the first shot through a can full of air burns that air: a bigger flash and a louder shot. */
	float PopFlashScale = 0.45f;
	float PopVolume = 1.7f;
	float SmokeScale = 0.6f;
	/** Gas blown back through the action (rifles spit it into the shooter's face). */
	float PortSmokeScale = 1.5f;

	// ---- Action ----
	/** Back pressure runs the action faster and throws the cases harder ("overgassed"). Below 1 = faster. */
	float CycleScale = 1.f;
	float EjectScale = 1.f;

	// ---- Recoil and the bullet ----
	/** The can works like a brake and adds weight at the muzzle. */
	float RecoilScale = 0.85f;
	float VelocityScale = 1.01f;
	/** Point of impact moves when a can is fitted (up and right, MOA); every gun and can is a little different. */
	float ShiftUpMOA = 0.f;
	float ShiftRightMOA = 0.f;
	float ExtraDispersionMOA = 0.f;

	// ---- Heat ----
	/** How much hotter the can gets with every shot, degrees C, and how fast it cools (seconds for the heat to fall to a third). */
	float HeatPerShot = 6.f;
	float CoolSeconds = 300.f;
};

/** What the player fitted to one gun. Saved between sessions (Saved/Config/.../GameUserSettings.ini, [Holdover.Gunsmith]). */
USTRUCT(BlueprintType)
struct FHoldoverGunLoadout
{
	GENERATED_BODY()

	/** Optic id, or None for the iron sights. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loadout")
	FName Optic;

	/** Suppressor id, or None for the gun's own muzzle device. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loadout")
	FName Muzzle;

	/** Ammo load id from the ammo library, or None for the gun's default load. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loadout")
	FName Ammo;

	bool operator==(const FHoldoverGunLoadout& O) const { return Optic == O.Optic && Muzzle == O.Muzzle && Ammo == O.Ammo; }
	bool operator!=(const FHoldoverGunLoadout& O) const { return !(*this == O); }
};

namespace HoldoverAttachmentCatalog
{
	HOLDOVER_API const TArray<FHoldoverOpticDef>& Optics();
	HOLDOVER_API const TArray<FHoldoverSuppressorDef>& Suppressors();
	HOLDOVER_API const FHoldoverOpticDef* FindOptic(FName Id);
	HOLDOVER_API const FHoldoverSuppressorDef* FindSuppressor(FName Id);
	HOLDOVER_API const FHoldoverMountDef* FindMount(FName GunId);

	/** Optics and suppressors that fit a gun (an empty list: none fit). */
	HOLDOVER_API TArray<FName> OpticsFor(FName GunId, bool bIsPistol);
	HOLDOVER_API TArray<FName> SuppressorsFor(FName GunId, FName Caliber);

	/** The saved loadout of a gun (empty if never set), and saving one. */
	HOLDOVER_API FHoldoverGunLoadout LoadSaved(FName GunId);
	HOLDOVER_API void Save(FName GunId, const FHoldoverGunLoadout& Loadout);

	/** Loads /Game/Attachments/<Name>.<Name> (null if not imported yet). */
	HOLDOVER_API UStaticMesh* LoadMesh(const FString& Name);
}
