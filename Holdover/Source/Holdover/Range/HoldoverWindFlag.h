#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HoldoverWindFlag.generated.h"

class UStaticMeshComponent;

/**
 * A range wind flag: a pole with a cloth streamer that hangs and flutters with the wind at that spot.
 * It reads the same wind the bullets fly through (UHoldoverAtmosphereSubsystem), so it is how you
 * read the wind before a long shot. Shooters' rule of thumb: the flag's angle from the pole in
 * degrees divided by 4 is roughly the wind in mph.
 */
UCLASS()
class HOLDOVER_API AHoldoverWindFlag : public AActor
{
	GENERATED_BODY()

public:
	AHoldoverWindFlag();

	virtual void Tick(float DeltaSeconds) override;

	/** Pole height above the ground, cm. */
	UPROPERTY(EditAnywhere, Category = "Wind Flag")
	float PoleHeight = 320.f;

	/** Streamer length, cm (split into segments that bend). */
	UPROPERTY(EditAnywhere, Category = "Wind Flag")
	float FlagLength = 90.f;

	/** Streamer width (hanging height at the pole), cm. */
	UPROPERTY(EditAnywhere, Category = "Wind Flag")
	float FlagWidth = 26.f;

	UPROPERTY(EditAnywhere, Category = "Wind Flag")
	FLinearColor FlagColor = FLinearColor(0.85f, 0.18f, 0.04f);

	/** Wind (m/s) at which the flag stands straight out. About 15 mph. */
	UPROPERTY(EditAnywhere, Category = "Wind Flag")
	float FullOutWindMps = 6.7f;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Segments;

	/** Smoothed hang angle and heading, so the cloth swings with inertia. */
	float HangDeg = 0.f;
	float HangVel = 0.f;
	FVector2D FlowDir = FVector2D(1.f, 0.f);
	float FlutterPhase = 0.f;

	static constexpr int32 NumSegments = 7;
};
