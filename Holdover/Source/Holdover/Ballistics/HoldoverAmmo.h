#pragma once

#include "CoreMinimal.h"
#include "Core/HoldoverTypes.h"

/**
 * The ammo library: real, generic loads for every caliber in the game (no brand names).
 * Numbers come from published load data and bullet makers' ballistic coefficients;
 * docs/BALLISTICS.md lists them with their sources.
 *
 * Guns copy their default load from here (UHoldoverGunData presets). Anything that lets
 * the player choose ammo should pick from this list, never invent bullet numbers.
 */
namespace HoldoverAmmo
{
	/** Every load in the game. */
	HOLDOVER_API const TArray<FHoldoverBulletSpec>& AllLoads();

	/** The load with this id, or null. */
	HOLDOVER_API const FHoldoverBulletSpec* FindLoad(FName LoadId);

	/** A copy of the load with this id; logs a warning and returns the default spec if it doesn't exist. */
	HOLDOVER_API FHoldoverBulletSpec GetLoad(FName LoadId);

	/** Ids of every load that fits a cartridge, e.g. "9x19". */
	HOLDOVER_API TArray<FName> LoadsForCaliber(FName Caliber);
}
