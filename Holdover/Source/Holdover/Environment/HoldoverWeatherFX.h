#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HoldoverWeatherFX.generated.h"

class AHoldoverEnvironment;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
struct FHoldoverEnvState;

/**
 * What the weather and the time of day add to the picture, around the player:
 *  - the sky dome: clouds (the same clouds whose shadows drift over the woods), stars, lightning in the clouds;
 *  - rain: two shells of falling streaks around the eye, leaning with the wind, stopped by the shelter roof,
 *    and water running off the roof's edges in a curtain of drips (still dripping a while after the rain);
 *  - leaves torn off in gusts, fluttering down through the light and settling on the ground;
 *  - fireflies blinking low over the lane edges on warm, still summer evenings.
 * Materials and textures: tools/unreal/make_environment_assets.py (missing ones just leave that part out).
 */
UCLASS(Config = Game, ClassGroup = (Holdover))
class HOLDOVER_API UHoldoverWeatherFX : public UActorComponent
{
	GENERATED_BODY()

public:
	UHoldoverWeatherFX();

	void Start(AHoldoverEnvironment* InEnv);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Falling leaves at most (in strong gusts). */
	UPROPERTY(Config, EditAnywhere, Category = "Weather FX") int32 MaxLeaves = 140;

	/** Leaves let go per second around you in a calm (summer: very few) and per m/s of gusting wind. */
	UPROPERTY(Config, EditAnywhere, Category = "Weather FX") float LeavesCalm = 0.04f;
	UPROPERTY(Config, EditAnywhere, Category = "Weather FX") float LeavesPerGust = 0.35f;

	/** Seconds a fallen leaf stays on the ground before it fades. */
	UPROPERTY(Config, EditAnywhere, Category = "Weather FX") float LeafLife = 40.f;

	UPROPERTY(Config, EditAnywhere, Category = "Weather FX") int32 Fireflies = 70;

	/** Rain streak brightness. */
	UPROPERTY(Config, EditAnywhere, Category = "Weather FX") float RainOpacity = 1.f;

private:
	struct FLeaf
	{
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		FRotator Spin = FRotator::ZeroRotator;
		FRotator Rate = FRotator::ZeroRotator;
		float Phase = 0.f;
		float Swing = 0.f;
		float Size = 1.f;
		float GroundZ = 0.f;
		float Landed = -1.f; // seconds on the ground, -1 while falling
		int32 Kind = 0;      // which leaf in the atlas
		bool bActive = false;
	};

	struct FFly
	{
		FVector Home = FVector::ZeroVector;
		FVector Pos = FVector::ZeroVector;
		float Phase = 0.f;
		float Period = 6.f;
		float Speed = 20.f;
		float Heading = 0.f;
	};

	AHoldoverEnvironment* Env = nullptr;
	float Clock = 0.f;
	float LeafDebt = 0.f;
	float DripAmount = 0.f;
	TArray<FLeaf> Leaves;
	TArray<FFly> Flies;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SkyDome;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RainNear;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RainFar;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Drips;
	bool bDripsBuilt = false;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> LeafMesh;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> FlyMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> RainMats;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> DripMats;

	UStaticMeshComponent* MakeMesh(const TCHAR* Mesh, const TCHAR* Material, bool bDynamic, TArray<TObjectPtr<UMaterialInstanceDynamic>>* OutMids);
	void BuildDrips(const FHoldoverEnvState& S);
	void UpdateSky(const FHoldoverEnvState& S);
	void UpdateRain(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateLeaves(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateFireflies(const FHoldoverEnvState& S, float DeltaTime);
	float GroundZ(const FVector& At) const;
};
