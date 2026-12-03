#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HoldoverAtmosphere.generated.h"

/**
 * The weather the air does: temperature, pressure, humidity and wind.
 * Set by the weather/time-of-day system; read by bullets, trees, grass, flags and sound.
 */
USTRUCT(BlueprintType)
struct FHoldoverWeather
{
	GENERATED_BODY()

	/** Air temperature in degrees C (also the powder temperature of the ammo). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air", meta = (ClampMin = "-40", ClampMax = "50"))
	float TemperatureC = 24.f;

	/** Relative humidity, percent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air", meta = (ClampMin = "0", ClampMax = "100"))
	float HumidityPct = 65.f;

	/** Sea-level pressure in hPa (weather highs and lows: about 990 to 1035). Station pressure comes from the site altitude. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air", meta = (ClampMin = "900", ClampMax = "1080"))
	float SeaLevelPressureHPa = 1016.f;

	/**
	 * Mean wind speed in m/s at 2 m above open ground (what a weather report would give, scaled to head height).
	 * The range's tree shelter calms it further in the lane. Calm 0-0.5, light air 1, light breeze 2-3,
	 * gentle breeze 4-5, moderate 6-8, fresh 9-11.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind", meta = (ClampMin = "0", ClampMax = "25"))
	float WindSpeed = 3.0f;

	/** Compass direction the wind comes FROM, degrees (0 = from north, 90 = from east). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind")
	float WindFromDeg = 250.f;

	/** How gusty: 0 = steady, 0.3 = normal breeze, 0.6 = gusty, 1 = squally. Gusts reach about (1 + 1.5 x this) x the mean. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind", meta = (ClampMin = "0", ClampMax = "1"))
	float Gustiness = 0.35f;

	/** How far the wind direction wanders either side of the mean, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind", meta = (ClampMin = "0", ClampMax = "90"))
	float DirectionWanderDeg = 18.f;
};

/** Where on Earth the range is. Set once by the map. */
USTRUCT(BlueprintType)
struct FHoldoverSite
{
	GENERATED_BODY()

	/** Height above sea level, metres (thinner air higher up: bullets drop less). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	float AltitudeM = 250.f;

	/** Latitude in degrees (+ north). Only the Coriolis effect uses it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site", meta = (ClampMin = "-90", ClampMax = "90"))
	float LatitudeDeg = 38.f;

	/** Compass heading of the world +X axis (the direction you shoot on the woods range), degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	float WorldXHeadingDeg = 0.f;

	/** World Z (cm) of the ground when no ground-height function is set. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	float GroundZ = 0.f;

	/**
	 * How much the surrounding trees calm the wind in the lane, 0..1. The woods lane is a cut
	 * through tall trees: at head height the wind is a fraction of what blows over the canopy.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site", meta = (ClampMin = "0", ClampMax = "1"))
	float CanopyShelter = 0.f;

	/** Height of the surrounding canopy, metres. Above it the wind blows free. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site", meta = (ClampMin = "0"))
	float CanopyHeightM = 22.f;
};

/**
 * The one source of truth for the air in a world: everything that moves with the wind
 * (bullets, trees, grass, flags, sound) reads it from here, so what you see is what pushes the bullet.
 *
 * The wind field:
 *  - a mean wind (speed, direction) blended smoothly when the weather changes;
 *  - gusts and lulls as a frozen turbulence pattern that travels downwind at the mean speed,
 *    so a gust front visibly moves through the far trees before it reaches you;
 *  - slow wandering of the direction;
 *  - calmer near the ground and under the canopy, stronger above it (log wind profile);
 *  - different along the lane: gusts are tens of metres across, so the 100 m plate can sit
 *    in a gust while you are in a lull.
 */
UCLASS()
class HOLDOVER_API UHoldoverAtmosphereSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// ---------- Setting ----------

	/** Change the weather, blending over BlendSeconds (0 = at once). Safe to call at any time. */
	UFUNCTION(BlueprintCallable, Category = "Holdover|Atmosphere")
	void SetWeather(const FHoldoverWeather& NewWeather, float BlendSeconds = 0.f);

	/** Change only the wind, blending over BlendSeconds. */
	UFUNCTION(BlueprintCallable, Category = "Holdover|Atmosphere")
	void SetWind(float SpeedMps, float FromDeg, float Gustiness, float BlendSeconds = 0.f);

	/** Change only the air, blending over BlendSeconds. */
	UFUNCTION(BlueprintCallable, Category = "Holdover|Atmosphere")
	void SetAir(float TemperatureC, float HumidityPct, float SeaLevelPressureHPa, float BlendSeconds = 0.f);

	UFUNCTION(BlueprintCallable, Category = "Holdover|Atmosphere")
	void SetSite(const FHoldoverSite& NewSite);

	/**
	 * Test override (the holdover.Wind / holdover.Air console commands): hold this weather until cleared.
	 * While it is on, SetWeather / SetWind / SetAir from the weather system are remembered but not applied,
	 * so a fixed test wind is not overwritten every frame. ClearWeatherOverride blends back to the last
	 * weather the weather system asked for.
	 */
	void SetWeatherOverride(const FHoldoverWeather& NewWeather, float BlendSeconds = 0.f);
	void ClearWeatherOverride(float BlendSeconds = 3.f);
	bool IsWeatherOverridden() const { return bOverride; }

	/** Optional: the map's ground height (world Z in cm) at a world X, Y, for the wind's height profile. */
	void SetGroundHeightFunction(TFunction<float(float X, float Y)> InGroundHeight) { GroundHeight = MoveTemp(InGroundHeight); }

	// ---------- Reading ----------

	/** Weather right now (mid-blend values while blending). */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	FHoldoverWeather GetWeather() const { return Current; }

	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	FHoldoverSite GetSite() const { return Site; }

	/** Wind velocity at a world point right now, cm/s (world space, Z mostly ~0). Gusts and shelter included. Cheap. */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	FVector GetWindAt(const FVector& WorldPos) const;

	/** Gust strength at a world point right now: 0 = lull, about 0.5 = mean wind, 1 = strongest gust. */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	float GetGustStrengthAt(const FVector& WorldPos) const;

	/** Mean wind (no gusts, no shelter) as a world vector, cm/s: the way the wind blows TO. */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	FVector GetMeanWind() const;

	/** Unit world vector the mean wind blows towards. */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	FVector GetWindDirection() const;

	/** Air density at the site, kg/m^3 (about 1.15-1.20 on a warm day at 250 m). */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	float GetAirDensity() const { return AirDensity; }

	/** Speed of sound, m/s (about 346 at 24 C). */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	float GetSpeedOfSound() const { return SoundSpeed; }

	/** Station pressure at the site, Pa. */
	UFUNCTION(BlueprintPure, Category = "Holdover|Atmosphere")
	float GetStationPressurePa() const { return StationPressure; }

	/** Ground height (world Z, cm) under a point: the map's ground function if set, else the site's flat ground. */
	float GetGroundZAt(float X, float Y) const { return GroundHeight ? GroundHeight(X, Y) : Site.GroundZ; }

	/** Earth's rotation as a world-space vector, rad/s (for the Coriolis effect). */
	FVector GetEarthSpin() const;

	/** World time the wind field is evaluated at (pauses with the game). */
	float GetWindTime() const { return WindTime; }

	// UTickableWorldSubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void UpdateDerived();
	void ApplyWeather(const FHoldoverWeather& NewWeather, float BlendSeconds);
	float HeightFactor(const FVector& WorldPos) const;
	/** Gust noise in about -1..1 at a point and time, travelling downwind. */
	float GustNoise(const FVector& WorldPos) const;

	FHoldoverWeather Current;
	FHoldoverWeather Target;
	float BlendTime = 0.f;
	float BlendDuration = 0.f;

	/** Test override on: weather-system requests wait in Requested. */
	bool bOverride = false;
	FHoldoverWeather Requested;

	FHoldoverSite Site;
	TFunction<float(float, float)> GroundHeight;

	float WindTime = 0.f;
	/** How far the gust pattern has been carried downwind, cm (integrated so speed or direction changes never make it jump). */
	FVector GustOffset = FVector::ZeroVector;

	float AirDensity = 1.18f;
	float SoundSpeed = 346.f;
	float StationPressure = 98400.f;
};
