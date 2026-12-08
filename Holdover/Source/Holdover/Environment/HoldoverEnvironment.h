#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HoldoverEnvironment.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class APostProcessVolume;
class ASkyAtmosphere;
class ASkyLight;
class AHoldoverGun;
class UHoldoverAmbience;
class UHoldoverWeatherFX;
class UMaterialParameterCollection;
class UMaterialInterface;

/** The kinds of weather you can pick. */
UENUM(BlueprintType)
enum class EHoldoverWeatherKind : uint8
{
	Clear,
	PartlyCloudy,
	Overcast,
	Fog,
	Rain,
	Storm,
	Count UMETA(Hidden)
};

/**
 * How one kind of weather looks, sounds and blows. Blended smoothly when the weather changes.
 * All multipliers are relative to the range's own tuned look (the woods range on a clear morning).
 */
USTRUCT(BlueprintType)
struct FHoldoverWeatherLook
{
	GENERATED_BODY()

	/** Sky covered by cloud, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float CloudCover = 0.1f;
	/** How dark the cloud bases are, 0 = bright fair-weather cumulus, 1 = storm cloud. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float CloudDarkness = 0.f;
	/** Direct sunlight that gets through (multiplies the sun), 0..1. Moving cloud shadows come on top when the cover is broken. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float SunThrough = 1.f;
	/** Sky light (the soft light from the whole sky) multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float SkyLight = 1.f;
	/** Haze and ground fog multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float Fog = 1.f;
	/** Fog height falloff multiplier: above 1 keeps the fog low in the hollows (morning mist). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float FogLow = 1.f;
	/** Exposure offset (stops) on top of the eye's adaptation: grey days read a little darker. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float Exposure = 0.f;
	/** Colour saturation multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float Saturation = 1.f;
	/** Rain, 0..1 (1 = downpour). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rain") float Rain = 0.f;
	/** Lightning strikes per minute (somewhere within about 10 km). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rain") float LightningPerMinute = 0.f;
	/** Mean wind at 2 m in the open, m/s, around midday. Calmer at dawn and night. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind") float WindSpeed = 1.8f;
	/** 0 = steady, 1 = squally. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind") float Gustiness = 0.35f;
	/** Compass direction the wind comes from, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind") float WindFromDeg = 250.f;
	/** Degrees C added to the time-of-day temperature. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air") float TemperatureOffsetC = 0.f;
	/** Relative humidity in the afternoon, percent (higher at night). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air") float HumidityPct = 62.f;
	/** Sea-level pressure, hPa. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air") float PressureHPa = 1017.f;
	/** How busy the birds are (multiplies their singing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life") float Birds = 1.f;
	/** How loud the insects are (cicadas, crickets). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life") float Insects = 1.f;

	static FHoldoverWeatherLook Lerp(const FHoldoverWeatherLook& A, const FHoldoverWeatherLook& B, float T);
};

/** Everything the weather and sound parts need to know about this moment. Filled by the environment each frame. */
struct FHoldoverEnvState
{
	float Time = 0.f;             // world seconds (pauses with the game)
	float DeltaSeconds = 0.f;
	float Hours = 9.f;            // local clock, 0..24
	float SunElevation = 30.f;    // degrees above the horizon
	float MoonElevation = -10.f;
	float Daylight = 1.f;         // 0 at night, 1 in full day (sun > ~10 degrees)
	float Twilight = 0.f;         // 1 around sunrise and sunset (sun between -8 and +6 degrees)
	float Night = 0.f;            // 1 once the sky is dark (sun below -10 degrees)
	FHoldoverWeatherLook Look;    // blended weather
	float Rain = 0.f;             // rain falling now (lags the look a little: showers build and ease)
	float Wetness = 0.f;          // how wet the ground and leaves are (builds in rain, dries slowly)
	float Lightning = 0.f;        // flash brightness this frame, 0..1
	FVector Ears = FVector::ZeroVector;      // camera position
	FRotator View = FRotator::ZeroRotator;
	FVector WindDir = FVector(1.f, 0.f, 0.f);// where the wind blows to (unit, horizontal)
	float WindMean = 0.f;         // m/s at 2 m in the open
	float CanopyWind = 0.f;       // m/s blowing through the crowns above the player, gusts included
	float GustHere = 0.5f;        // 0 lull .. 0.5 mean .. 1 strong gust, at the player
	bool bUnderRoof = false;      // standing under the firing-line shelter
	FBox Roof = FBox(ForceInit);  // world box of the shelter roof (invalid when the range has none)
	float Disturbance = 0.f;      // 1 right after gunfire, falls back to 0 over a minute or two
	int32 ShotsRecent = 0;
};

/**
 * Time of day, weather and the sounds of the place (2026-12-02, Miles: "wind in the trees, birds,
 * distant ambience, and a day/night or weather option", detailed and realistic).
 *
 * Spawned by the game mode in every range. It takes over the sun, sky, sky light, fog and eye
 * adaptation the range spawned and moves them with the clock and the weather, starting from the
 * range's own tuned look: at the start time on a clear day nothing changes from how the range was
 * tuned. The sun follows the real sun of a mid-July day in New Jersey (40.3 N); a full moon lights
 * the night; temperature, humidity and wind follow the day (calm at dawn, breezier in the afternoon).
 *
 * The wind is the shared one from the ballistics thread (UHoldoverAtmosphereSubsystem) when it is
 * in the build, so the trees, the grass, the leaves, the wind you hear and the wind that pushes the
 * bullet are one and the same. Without it, a simple built-in wind stands in.
 *
 * Keys: F7 steps the time of day (dawn, morning, midday, afternoon, evening, dusk, night),
 * F8 steps the weather (clear, partly cloudy, overcast, fog, rain, storm), Shift+F7 lets time run.
 * Console: holdover.Time <hours>, holdover.Weather <0-5>, holdover.TimeSpeed <x real time>.
 * Look and sound settings: [/Script/Holdover.HoldoverEnvironment] in Config/DefaultGame.ini.
 * Docs: docs/ENVIRONMENT.md.
 */
UCLASS(Config = Game)
class HOLDOVER_API AHoldoverEnvironment : public AActor
{
	GENERATED_BODY()

public:
	AHoldoverEnvironment();

	/** The environment of a world (spawned by the game mode), or null. */
	static AHoldoverEnvironment* Get(const UObject* WorldContext);

	// ---------- Control (also for the settings menu) ----------

	/** Sets the clock (hours 0..24). BlendSeconds > 0 lets the light slide there. */
	UFUNCTION(BlueprintCallable, Category = "Holdover|Environment")
	void SetTimeOfDay(float Hours, float BlendSeconds = 2.f);

	UFUNCTION(BlueprintPure, Category = "Holdover|Environment")
	float GetTimeOfDay() const { return Hours; }

	/** Changes the weather; it moves in over BlendSeconds (clouds first, then the rain). */
	UFUNCTION(BlueprintCallable, Category = "Holdover|Environment")
	void SetWeather(EHoldoverWeatherKind Kind, float BlendSeconds = 8.f);

	UFUNCTION(BlueprintPure, Category = "Holdover|Environment")
	EHoldoverWeatherKind GetWeather() const { return Weather; }

	/** Time runs at this many times real time (0 = the clock stands still). 60 = a day in 24 minutes. */
	UFUNCTION(BlueprintCallable, Category = "Holdover|Environment")
	void SetTimeSpeed(float Speed) { TimeSpeed = FMath::Max(0.f, Speed); }

	UFUNCTION(BlueprintPure, Category = "Holdover|Environment")
	float GetTimeSpeed() const { return TimeSpeed; }

	/** Steps to the next preset time / weather (the F7 / F8 keys). */
	void NextTimePreset();
	void NextWeather();

	static FString WeatherName(EHoldoverWeatherKind Kind);
	static FString TimeName(float Hours);

	const FHoldoverEnvState& GetState() const { return State; }

	/** A shot was fired here (the guns call this through their OnFired signal; tests call it directly). */
	void NotifyGunshot(const FVector& Where);

	/** Wind at a world point, cm/s (the shared atmosphere wind when it is in the build). */
	FVector WindAt(const FVector& WorldPos) const;
	/** Gust strength at a point: 0 lull, 0.5 mean, 1 strongest gust. */
	float GustAt(const FVector& WorldPos) const;

	// ---------- Settings ----------

	/** The clock when the game starts. Negative = the time that matches the range's own sun (the tuned look). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Start")
	float StartHours = -1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Environment|Start")
	EHoldoverWeatherKind StartWeather = EHoldoverWeatherKind::Clear;

	/** Time speed at the start (0 = still). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Start")
	float StartTimeSpeed = 0.f;

	/** Remember the last time and weather picked with F7/F8 for the next launch. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Start")
	bool bRememberChoice = true;

	/** Latitude of the range, degrees north (New Jersey). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Sun")
	float Latitude = 40.3f;

	/** Day of the year (196 = 15 July). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Sun")
	int32 DayOfYear = 196;

	/** Clock hours ahead of the sun's own time (summer time on the US east coast: about 1). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Sun")
	float ClockAheadOfSun = 1.f;

	/**
	 * Compass heading of downrange (world +X), degrees. Negative = worked out so that the start time's
	 * sun stands where the range's own sun stood (the woods: low on your left in the morning).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Sun")
	float DownrangeHeading = -1.f;

	/** Full moonlight, lux (a bright full moon is about 0.25). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float MoonLux = 0.32f;

	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float MoonKelvin = 4300.f;

	/** How far the eye adapts down at night (EV100). Lower = you see more in the dark. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float NightEyeMinEV = -5.f;

	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float NightEyeMaxEV = 3.f;

	/** Extra exposure at night (stops): a little brighter than a camera would see, like dark-adapted eyes. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float NightExposureBoost = 0.4f;

	/** Colour left at night (eyes lose colour in moonlight). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float NightSaturation = 0.35f;

	/** White balance at night (lower = bluer, the way moonlight looks to the eye). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float NightWhiteBalance = 4600.f;

	/** Extra sky light at night (the moonlit sky), for dark-adapted eyes. 1 = what a camera would see. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float NightSkyBoost = 24.f;

	/** How bright the visible night sky is kept, against what a camera would see (lower = darker sky). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float NightSkyDarken = 0.3f;

	/** White balance warmer by this many kelvin at dawn and dusk, so the violet twilight does not tint everything. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float TwilightWhiteBalanceShift = 700.f;

	/** Colour left at dawn and dusk. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	float TwilightSaturation = 0.65f;

	/** Colour multiplied in at dawn (green given back into the violet twilight, a little of its feel kept). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	FLinearColor TwilightTint = FLinearColor(0.87f, 1.12f, 0.87f);

	/** The same at dusk, whose light is more violet. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Night")
	FLinearColor DuskTint = FLinearColor(0.8f, 1.18f, 0.78f);

	/** Brightness of the cloud layer (multiplies its light). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Sky")
	float CloudBrightness = 1.f;

	/** Seconds for the ground to soak in heavy rain, and to dry again afterwards. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Rain")
	float WetUpSeconds = 90.f;

	UPROPERTY(Config, EditAnywhere, Category = "Environment|Rain")
	float DryOutSeconds = 600.f;

	/** Drive the Megaplants' Dynamic Wind (swaying trees) from the shared wind. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Wind")
	bool bDriveTreeWind = true;

	/** Tree sway strength (Dynamic Wind amplitude) multiplier. */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Wind")
	float TreeSway = 1.f;

	/** Small-plant sway multiplier (ferns, shrubs, grass in the woods materials). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Wind")
	float PlantSway = 1.f;

	/** The weather kinds, in the order of EHoldoverWeatherKind (filled with the designed looks in the constructor). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Weather")
	TArray<FHoldoverWeatherLook> Looks;

	/** Times the F7 key steps through (hours). */
	UPROPERTY(Config, EditAnywhere, Category = "Environment|Start")
	TArray<float> TimePresets;

	UPROPERTY(VisibleAnywhere, Category = "Environment")
	TObjectPtr<UHoldoverAmbience> Ambience;

	UPROPERTY(VisibleAnywhere, Category = "Environment")
	TObjectPtr<UHoldoverWeatherFX> WeatherFX;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// ---- Setup
	bool FindLights();
	void CaptureBaseline();
	void SpawnMoonAndLightning();

	// ---- Sun and moon
	void SunAt(float ClockHours, float& OutElevation, float& OutAzimuth) const; // degrees, compass
	float SolveStartHours(float Elevation) const;
	FRotator LightRotation(float Elevation, float Azimuth) const;

	// ---- Per frame
	void UpdateClock(float DeltaSeconds);
	void UpdateWeather(float DeltaSeconds);
	void UpdateLighting();
	void UpdateLightning(float DeltaSeconds);
	void UpdateAir(bool bForce);
	void UpdateMaterials(float DeltaSeconds);
	void UpdateTreeWind(float DeltaSeconds);
	void UpdateListener();
	void UpdateGunshots();
	void UpdateKeys();
	void UpdateEnvShots(float DeltaSeconds);
	void OnGunFired(AHoldoverGun* Gun);
	void Remember();

	// ---- State
	float Hours = 9.f;
	float TimeSpeed = 0.f;
	float HoursFrom = 9.f;      // for blended clock jumps
	float HoursTo = 9.f;
	float HoursBlend = 1.f;
	float HoursBlendTime = 0.f;
	EHoldoverWeatherKind Weather = EHoldoverWeatherKind::Clear;
	FHoldoverWeatherLook LookFrom;
	float WeatherBlend = 1.f;
	float WeatherBlendTime = 8.f;
	float AirClock = 1000.f;
	float LastAirHours = -100.f;
	EHoldoverWeatherKind LastAirWeather = EHoldoverWeatherKind::Count;
	FHoldoverEnvState State;

	// Lightning: next strike, flash pulses, the thunder that follows.
	float NextStrike = 0.f;
	float FlashClock = -1.f;
	float FlashStrength = 0.f;
	int32 FlashPulses = 0;
	FVector FlashDir = FVector::UpVector;

	// Cloud shadows drift with the wind aloft.
	FVector2D CloudOffset = FVector2D::ZeroVector;
	float PlantWindPhase = 0.f;

	// Gunfire (for the birds).
	TSet<TWeakObjectPtr<AHoldoverGun>> BoundGuns;
	float GunScanClock = 0.f;
	float LastShotTime = -1000.f;
	float ShotTallyClock = 0.f;

	// ---- Baseline: the range's tuned look
	bool bHaveLights = false;
	float BaseSunLux = 38000.f;
	float BaseSunKelvin = 6000.f;
	float BaseSunElevation = 38.f;
	float BaseSunYaw = -75.f;
	float BaseSkyLight = 1.f;
	float BaseSkyScatter = 1.f;
	float LastScreenDimmer = 1.f;
	float ScreenClock = 0.f;
	float ForcedStrikeKm = -1.f;
	float BaseFogDensity = 0.03f;
	float BaseFogFalloff = 0.12f;
	FLinearColor BaseFogColor = FLinearColor(0.3f, 0.36f, 0.36f);
	FLinearColor BaseFogDirColor = FLinearColor(0.35f, 0.33f, 0.26f);
	float BaseVolFogExtinction = 1.f;
	FColor BaseVolFogAlbedo = FColor::White;
	bool bBaseVolFog = false;
	float BaseShafts = 1.5f;
	float BaseExposureBias = 0.f;
	float BaseEyeMin = 6.f;
	float BaseEyeMax = 12.5f;
	float BaseWhiteTemp = 6500.f;
	float BaseSaturation = 1.f;
	float Heading = 168.f;

	UPROPERTY(Transient) TObjectPtr<ADirectionalLight> Sun;
	UPROPERTY(Transient) TObjectPtr<ADirectionalLight> Moon;
	UPROPERTY(Transient) TObjectPtr<ADirectionalLight> Flash;
	UPROPERTY(Transient) TObjectPtr<ASkyLight> SkyLight;
	UPROPERTY(Transient) TObjectPtr<ASkyAtmosphere> Sky;
	UPROPERTY(Transient) TObjectPtr<AExponentialHeightFog> Fog;
	UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Post;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Params;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> CloudShadowMaterial;

	// Tree wind (the engine's experimental Dynamic Wind, reached by name so the build doesn't depend on it).
	TWeakObjectPtr<UObject> DynamicWind;
	TObjectPtr<UFunction> DynamicWindUpdate = nullptr;
	bool bTriedDynamicWind = false;
	float TreeWindClock = 0.f;

	// Check pictures and sound recordings (holdover.EnvShots).
	int32 ShotStep = -1;
	float ShotClock = 0.f;
	UPROPERTY(Transient) TObjectPtr<AActor> ShotCamera;
	bool bRecording = false;

	// Built-in stand-in wind when the shared atmosphere is not in the build.
	FVector FallbackWind(const FVector& WorldPos, float* OutGust) const;
};
