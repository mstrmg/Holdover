#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HoldoverDesertGround.generated.h"

/**
 * Editor tool: bakes the desert range's ground into Nanite static meshes (/Game/Range/Desert/Ground) straight from
 * AHoldoverDesertRange's own height and surface functions, so everything the game places stands on it: fine tiles
 * (0.5 m cells) over the range itself and one coarse mesh (8 m cells) out to the mountains, tucked under the tiles.
 * Vertex colours carry the surface paint (R sand, G red soil, B gravel, A bedrock) for MI_DesertGround.
 * Run headless: tools/unreal/build_desert_ground.py. Re-run whenever AHoldoverDesertRange::GroundVersion changes.
 */
UCLASS()
class HOLDOVER_API UHoldoverDesertGround : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Writes every ground tile and the far ground. Returns how many meshes were saved (0 outside the editor). */
	UFUNCTION(BlueprintCallable, Category = "Holdover|Desert")
	static int32 BakeDesertGround();
};
