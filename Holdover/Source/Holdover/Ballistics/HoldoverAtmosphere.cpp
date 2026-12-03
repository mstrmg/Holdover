#include "Ballistics/HoldoverAtmosphere.h"

#include "Ballistics/HoldoverBallisticsMath.h"
#include "Engine/World.h"
#include "Math/UnrealMathUtility.h"

/** In HoldoverBallisticsDebug.cpp (holdover.DebugWind). */
void HoldoverDrawWindDebug(UWorld* World, const UHoldoverAtmosphereSubsystem& Atmos);

namespace
{
	// Gust pattern sizes. Real gusts near the ground are tens of metres long downwind and a bit
	// narrower across; they live for some seconds and are carried along by the mean wind.
	constexpr float GustLengthCm = 3500.f;    // along the wind
	constexpr float GustWidthCm = 2200.f;     // across the wind
	constexpr float GustLifeSec = 9.f;        // how fast the pattern changes as it travels
	constexpr float WanderPeriodSec = 40.f;   // direction swings

	float LerpF(float A, float B, float T) { return A + (B - A) * T; }

	/** Blend two compass directions the short way round. */
	float LerpAngle(float A, float B, float T)
	{
		const float Delta = FMath::FindDeltaAngleDegrees(A, B);
		return A + Delta * T;
	}

	/** Unit vector (world, Z up) the wind blows TOWARDS, from a compass "from" direction. */
	FVector BlowDirection(float FromDeg, float WorldXHeadingDeg)
	{
		// Seen from above, Unreal's +Y is 90 degrees clockwise of +X, the same way compass headings turn,
		// so world yaw = compass heading - heading of world +X.
		const float ToHeading = FromDeg + 180.f;
		const float Yaw = FMath::DegreesToRadians(ToHeading - WorldXHeadingDeg);
		return FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f);
	}
}

TStatId UHoldoverAtmosphereSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHoldoverAtmosphereSubsystem, STATGROUP_Tickables);
}

bool UHoldoverAtmosphereSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UHoldoverAtmosphereSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Target = Requested = Current;
	UpdateDerived();
}

void UHoldoverAtmosphereSubsystem::SetWeather(const FHoldoverWeather& NewWeather, float BlendSeconds)
{
	Requested = NewWeather;
	if (!bOverride)
	{
		ApplyWeather(NewWeather, BlendSeconds);
	}
}

void UHoldoverAtmosphereSubsystem::SetWeatherOverride(const FHoldoverWeather& NewWeather, float BlendSeconds)
{
	bOverride = true;
	ApplyWeather(NewWeather, BlendSeconds);
}

void UHoldoverAtmosphereSubsystem::ClearWeatherOverride(float BlendSeconds)
{
	if (bOverride)
	{
		bOverride = false;
		ApplyWeather(Requested, BlendSeconds);
	}
}

void UHoldoverAtmosphereSubsystem::ApplyWeather(const FHoldoverWeather& NewWeather, float BlendSeconds)
{
	Target = NewWeather;
	BlendDuration = FMath::Max(0.f, BlendSeconds);
	BlendTime = 0.f;
	if (BlendDuration <= 0.f)
	{
		Current = Target;
		UpdateDerived();
	}
}

void UHoldoverAtmosphereSubsystem::SetWind(float SpeedMps, float FromDeg, float Gustiness, float BlendSeconds)
{
	FHoldoverWeather W = Requested;
	W.WindSpeed = FMath::Max(0.f, SpeedMps);
	W.WindFromDeg = FromDeg;
	W.Gustiness = FMath::Clamp(Gustiness, 0.f, 1.f);
	SetWeather(W, BlendSeconds);
}

void UHoldoverAtmosphereSubsystem::SetAir(float TemperatureC, float HumidityPct, float SeaLevelPressureHPa, float BlendSeconds)
{
	FHoldoverWeather W = Requested;
	W.TemperatureC = TemperatureC;
	W.HumidityPct = FMath::Clamp(HumidityPct, 0.f, 100.f);
	W.SeaLevelPressureHPa = SeaLevelPressureHPa;
	SetWeather(W, BlendSeconds);
}

void UHoldoverAtmosphereSubsystem::SetSite(const FHoldoverSite& NewSite)
{
	Site = NewSite;
	UpdateDerived();
}

void UHoldoverAtmosphereSubsystem::Tick(float DeltaTime)
{
	if (DeltaTime <= 0.f)
	{
		return;
	}
	WindTime += DeltaTime;

	if (BlendDuration > 0.f && BlendTime < BlendDuration)
	{
		// Ease towards the target a little each frame (most of the way by the end of the blend, then snap).
		// Done step by step rather than as one fixed curve, so a weather system that calls
		// SetWeather every frame with a fresh target still moves smoothly instead of restarting each time.
		BlendTime = FMath::Min(BlendTime + DeltaTime, BlendDuration);
		const float T = (BlendTime >= BlendDuration) ? 1.f : 1.f - FMath::Exp(-4.f * DeltaTime / BlendDuration);
		Current.TemperatureC = LerpF(Current.TemperatureC, Target.TemperatureC, T);
		Current.HumidityPct = LerpF(Current.HumidityPct, Target.HumidityPct, T);
		Current.SeaLevelPressureHPa = LerpF(Current.SeaLevelPressureHPa, Target.SeaLevelPressureHPa, T);
		Current.WindSpeed = LerpF(Current.WindSpeed, Target.WindSpeed, T);
		Current.WindFromDeg = LerpAngle(Current.WindFromDeg, Target.WindFromDeg, T);
		Current.Gustiness = LerpF(Current.Gustiness, Target.Gustiness, T);
		Current.DirectionWanderDeg = LerpF(Current.DirectionWanderDeg, Target.DirectionWanderDeg, T);
		UpdateDerived();
	}

	// Carry the gust pattern downwind with the mean wind.
	GustOffset += GetMeanWind() * DeltaTime;

	HoldoverDrawWindDebug(GetWorld(), *this);
}

void UHoldoverAtmosphereSubsystem::UpdateDerived()
{
	StationPressure = static_cast<float>(HoldoverBallisticsMath::PressureAtAltitude(Site.AltitudeM, Current.SeaLevelPressureHPa * 100.0));
	AirDensity = static_cast<float>(HoldoverBallisticsMath::AirDensity(Current.TemperatureC, StationPressure, Current.HumidityPct));
	SoundSpeed = static_cast<float>(HoldoverBallisticsMath::SpeedOfSound(Current.TemperatureC, Current.HumidityPct));
}

FVector UHoldoverAtmosphereSubsystem::GetWindDirection() const
{
	return BlowDirection(Current.WindFromDeg, Site.WorldXHeadingDeg);
}

FVector UHoldoverAtmosphereSubsystem::GetMeanWind() const
{
	return GetWindDirection() * (Current.WindSpeed * 100.f);
}

FVector UHoldoverAtmosphereSubsystem::GetEarthSpin() const
{
	// Earth's spin points north along the axis: horizontal part towards true north, vertical part up (northern hemisphere).
	const float Lat = FMath::DegreesToRadians(Site.LatitudeDeg);
	const float NorthYaw = FMath::DegreesToRadians(-Site.WorldXHeadingDeg); // world yaw of compass north
	const FVector North(FMath::Cos(NorthYaw), FMath::Sin(NorthYaw), 0.f);
	const float W = static_cast<float>(HoldoverBallisticsMath::EarthSpinRadPerSec);
	return North * (W * FMath::Cos(Lat)) + FVector::UpVector * (W * FMath::Sin(Lat));
}

float UHoldoverAtmosphereSubsystem::HeightFactor(const FVector& WorldPos) const
{
	// Log wind profile: the reference speed is at 2 m. Near the ground the air drags on grass and
	// leaves and slows; higher up it speeds up. Roughness length 0.1 m (lane with grass and brush).
	const float GroundZ = GetGroundZAt(WorldPos.X, WorldPos.Y);
	const float H = FMath::Max((WorldPos.Z - GroundZ) / 100.f, 0.05f);
	constexpr float Z0 = 0.1f;
	float F = FMath::Loge((H + Z0) / Z0) / FMath::Loge((2.f + Z0) / Z0);

	// Under the canopy the wind is calmed; above the canopy top it blows free.
	if (Site.CanopyShelter > 0.f && Site.CanopyHeightM > 0.f)
	{
		const float Open = FMath::Clamp(H / Site.CanopyHeightM, 0.f, 1.f);
		const float Shelter = Site.CanopyShelter * (1.f - Open * Open);
		F *= (1.f - Shelter) + Open * Open * 0.6f; // the tree tops catch more wind than the open lane
	}
	return FMath::Clamp(F, 0.f, 3.f);
}

float UHoldoverAtmosphereSubsystem::GustNoise(const FVector& WorldPos) const
{
	// Sample a smooth 3D noise pattern that is carried downwind (GustOffset) and slowly changes (time axis).
	const FVector Dir = GetWindDirection();
	const FVector Across(-Dir.Y, Dir.X, 0.f);
	const FVector P = WorldPos - GustOffset;
	const float Along = FVector::DotProduct(P, Dir);
	const float Side = FVector::DotProduct(P, Across);

	// Two octaves: big gusts and smaller eddies inside them.
	const float N1 = FMath::PerlinNoise3D(FVector(Along / GustLengthCm, Side / GustWidthCm, WindTime / GustLifeSec));
	const float N2 = FMath::PerlinNoise3D(FVector(Along / (GustLengthCm * 0.35f) + 17.3f, Side / (GustWidthCm * 0.35f) - 5.1f, WindTime / (GustLifeSec * 0.4f) + 3.7f));
	// Perlin noise sits mostly within about +-0.7; scale to roughly -1..1.
	return FMath::Clamp((N1 * 0.75f + N2 * 0.35f) * 1.35f, -1.f, 1.f);
}

FVector UHoldoverAtmosphereSubsystem::GetWindAt(const FVector& WorldPos) const
{
	const float Mean = Current.WindSpeed * 100.f;
	if (Mean <= 1.f)
	{
		return FVector::ZeroVector;
	}

	// Gusts and lulls: speed swings around the mean. Gusts overshoot more than lulls undershoot.
	const float N = GustNoise(WorldPos);
	const float G = Current.Gustiness;
	const float SpeedScale = (N >= 0.f) ? 1.f + N * 1.5f * G : FMath::Max(0.05f, 1.f + N * 0.9f * G);

	// Direction wanders slowly over time, and a little across the range.
	const float Wander = FMath::PerlinNoise2D(FVector2D(WindTime / WanderPeriodSec, WorldPos.X / 20000.f + WorldPos.Y / 30000.f)) * 1.4f;
	const float FromDeg = Current.WindFromDeg + Wander * Current.DirectionWanderDeg + N * G * 8.f; // gusts veer a little too
	const FVector Dir = BlowDirection(FromDeg, Site.WorldXHeadingDeg);

	// Small up and down eddies, stronger in gusts.
	const float Vertical = FMath::PerlinNoise3D(FVector(WorldPos.X / 900.f, WorldPos.Y / 900.f, WindTime / 2.5f)) * 0.08f * (1.f + G);

	const float Speed = Mean * SpeedScale * HeightFactor(WorldPos);
	return Dir * Speed + FVector(0.f, 0.f, Vertical * Speed);
}

float UHoldoverAtmosphereSubsystem::GetGustStrengthAt(const FVector& WorldPos) const
{
	if (Current.WindSpeed <= 0.01f)
	{
		return 0.f;
	}
	return FMath::Clamp(0.5f + 0.5f * GustNoise(WorldPos), 0.f, 1.f);
}
