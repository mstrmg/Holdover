#include "Environment/HoldoverEnvironment.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Environment/HoldoverAmbience.h"
#include "Environment/HoldoverWeatherFX.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Range/HoldoverRangeBuilder.h"
#include "Scoring/HoldoverScoreMonitor.h"
#include "UnrealClient.h"
#include "Weapons/HoldoverGun.h"

// The shared wind and air from the ballistics work. When it is in the build, everything here reads and sets it.
#if __has_include("Ballistics/HoldoverAtmosphere.h")
#include "Ballistics/HoldoverAtmosphere.h"
#define HOLDOVER_HAS_ATMOSPHERE 1
#else
#define HOLDOVER_HAS_ATMOSPHERE 0
#endif

DEFINE_LOG_CATEGORY_STATIC(LogHoldoverEnv, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarEnvShots(
		TEXT("holdover.EnvShots"), 0,
		TEXT("1 = pictures of every time of day and weather from set spots, then quit. 2 = also record the sound of each."),
		ECVF_Default);

	const TCHAR* ParamsPath = TEXT("/Game/Environment/MPC_HoldoverEnv.MPC_HoldoverEnv");
	const TCHAR* CloudShadowPath = TEXT("/Game/Environment/M_CloudShadow.M_CloudShadow");

	// 0 at A, 1 at B, smooth between; works for falling ranges too (A > B), which FMath::SmoothStep does not.
	float EnvSmooth(float A, float B, float X) { return A <= B ? FMath::SmoothStep(A, B, X) : 1.f - FMath::SmoothStep(B, A, X); }

	AHoldoverEnvironment* FindEnv(UWorld* World)
	{
		if (World)
		{
			for (TActorIterator<AHoldoverEnvironment> It(World); It; ++It)
			{
				return *It;
			}
		}
		return nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdTime(
		TEXT("holdover.Time"),
		TEXT("Sets the time of day in hours, e.g. holdover.Time 20.5 (dusk). A second number blends over that many seconds."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AHoldoverEnvironment* Env = FindEnv(World); Env && Args.Num() > 0)
			{
				Env->SetTimeOfDay(FCString::Atof(*Args[0]), Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdWeather(
		TEXT("holdover.Weather"),
		TEXT("Sets the weather: 0 clear, 1 partly cloudy, 2 overcast, 3 fog, 4 rain, 5 storm. A second number blends over that many seconds."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AHoldoverEnvironment* Env = FindEnv(World); Env && Args.Num() > 0)
			{
				const int32 K = FMath::Clamp(FCString::Atoi(*Args[0]), 0, static_cast<int32>(EHoldoverWeatherKind::Count) - 1);
				Env->SetWeather(static_cast<EHoldoverWeatherKind>(K), Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdTimeSpeed(
		TEXT("holdover.TimeSpeed"),
		TEXT("Lets time run at this many times real time (0 = the clock stands still, 60 = a day in 24 minutes)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AHoldoverEnvironment* Env = FindEnv(World); Env && Args.Num() > 0)
			{
				Env->SetTimeSpeed(FCString::Atof(*Args[0]));
			}
		}));

	FHoldoverWeatherLook MakeLook(float Cloud, float Dark, float Sun, float Sky, float Fog, float FogLow, float Exp, float Sat,
		float Rain, float Lightning, float Wind, float Gust, float From, float TempOff, float Humid, float Press, float Birds, float Insects)
	{
		FHoldoverWeatherLook L;
		L.CloudCover = Cloud; L.CloudDarkness = Dark; L.SunThrough = Sun; L.SkyLight = Sky; L.Fog = Fog; L.FogLow = FogLow;
		L.Exposure = Exp; L.Saturation = Sat; L.Rain = Rain; L.LightningPerMinute = Lightning; L.WindSpeed = Wind;
		L.Gustiness = Gust; L.WindFromDeg = From; L.TemperatureOffsetC = TempOff; L.HumidityPct = Humid; L.PressureHPa = Press;
		L.Birds = Birds; L.Insects = Insects;
		return L;
	}

	/** Blends two compass directions the short way round. */
	float LerpAngle(float A, float B, float T)
	{
		const float D = FMath::UnwindDegrees(B - A);
		return A + D * T;
	}
}

FHoldoverWeatherLook FHoldoverWeatherLook::Lerp(const FHoldoverWeatherLook& A, const FHoldoverWeatherLook& B, float T)
{
	FHoldoverWeatherLook L;
	auto M = [T](float X, float Y) { return FMath::Lerp(X, Y, T); };
	L.CloudCover = M(A.CloudCover, B.CloudCover);
	L.CloudDarkness = M(A.CloudDarkness, B.CloudDarkness);
	L.SunThrough = M(A.SunThrough, B.SunThrough);
	L.SkyLight = M(A.SkyLight, B.SkyLight);
	L.Fog = M(A.Fog, B.Fog);
	L.FogLow = M(A.FogLow, B.FogLow);
	L.Exposure = M(A.Exposure, B.Exposure);
	L.Saturation = M(A.Saturation, B.Saturation);
	L.Rain = M(A.Rain, B.Rain);
	L.LightningPerMinute = M(A.LightningPerMinute, B.LightningPerMinute);
	L.WindSpeed = M(A.WindSpeed, B.WindSpeed);
	L.Gustiness = M(A.Gustiness, B.Gustiness);
	L.WindFromDeg = LerpAngle(A.WindFromDeg, B.WindFromDeg, T);
	L.TemperatureOffsetC = M(A.TemperatureOffsetC, B.TemperatureOffsetC);
	L.HumidityPct = M(A.HumidityPct, B.HumidityPct);
	L.PressureHPa = M(A.PressureHPa, B.PressureHPa);
	L.Birds = M(A.Birds, B.Birds);
	L.Insects = M(A.Insects, B.Insects);
	return L;
}

// ===========================================================================

AHoldoverEnvironment::AHoldoverEnvironment()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // after the player has moved, so sounds and rain sit on the camera
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Ambience = CreateDefaultSubobject<UHoldoverAmbience>(TEXT("Ambience"));
	WeatherFX = CreateDefaultSubobject<UHoldoverWeatherFX>(TEXT("WeatherFX"));

	// The designed weathers (in EHoldoverWeatherKind order). Numbers are relative to the woods' tuned clear morning.
	//                 cloud dark  sun   sky   fog  fogLow exp   sat   rain light wind gust from  temp  RH   hPa   birds insects
	Looks.Add(MakeLook(0.08f, 0.0f, 1.00f, 1.00f, 1.0f, 1.0f, 0.0f, 1.00f, 0.0f, 0.0f, 1.8f, 0.35f, 250.f, 0.f, 60.f, 1018.f, 1.0f, 1.0f)); // clear
	Looks.Add(MakeLook(0.45f, 0.1f, 1.00f, 1.05f, 1.0f, 1.0f, 0.0f, 0.98f, 0.0f, 0.0f, 3.2f, 0.45f, 260.f, -1.f, 60.f, 1014.f, 1.0f, 0.9f)); // partly cloudy
	Looks.Add(MakeLook(1.00f, 0.4f, 0.10f, 0.85f, 1.5f, 1.0f, -0.2f, 0.85f, 0.0f, 0.0f, 2.6f, 0.30f, 200.f, -4.f, 75.f, 1009.f, 0.7f, 0.5f)); // overcast
	Looks.Add(MakeLook(0.70f, 0.2f, 0.35f, 0.90f, 7.0f, 2.6f, 0.0f, 0.80f, 0.0f, 0.0f, 0.4f, 0.15f, 220.f, -6.f, 98.f, 1016.f, 0.8f, 0.4f)); // fog (morning mist)
	Looks.Add(MakeLook(1.00f, 0.6f, 0.04f, 0.70f, 2.2f, 1.0f, -0.3f, 0.78f, 0.55f, 0.0f, 3.0f, 0.40f, 170.f, -7.f, 95.f, 1006.f, 0.25f, 0.1f)); // rain
	Looks.Add(MakeLook(1.00f, 0.95f, 0.01f, 0.45f, 2.6f, 1.0f, -0.4f, 0.70f, 1.00f, 2.5f, 7.0f, 0.85f, 290.f, -9.f, 96.f, 1001.f, 0.0f, 0.0f)); // storm

	TimePresets = { 5.5f, -1.f, 13.f, 16.5f, 19.25f, 20.75f, 23.5f }; // -1 = the range's own (start) time
}

AHoldoverEnvironment* AHoldoverEnvironment::Get(const UObject* WorldContext)
{
	return FindEnv(WorldContext ? WorldContext->GetWorld() : nullptr);
}

FString AHoldoverEnvironment::WeatherName(EHoldoverWeatherKind Kind)
{
	switch (Kind)
	{
	case EHoldoverWeatherKind::Clear: return TEXT("Clear");
	case EHoldoverWeatherKind::PartlyCloudy: return TEXT("Partly cloudy");
	case EHoldoverWeatherKind::Overcast: return TEXT("Overcast");
	case EHoldoverWeatherKind::Fog: return TEXT("Fog");
	case EHoldoverWeatherKind::Rain: return TEXT("Rain");
	case EHoldoverWeatherKind::Storm: return TEXT("Thunderstorm");
	default: return TEXT("?");
	}
}

FString AHoldoverEnvironment::TimeName(float H)
{
	H = FMath::Fmod(H + 24.f, 24.f);
	const int32 Hr = FMath::FloorToInt(H);
	const int32 Mn = FMath::FloorToInt((H - Hr) * 60.f);
	const TCHAR* Part = H < 4.5f ? TEXT("night") : H < 6.5f ? TEXT("dawn") : H < 11.5f ? TEXT("morning") : H < 14.f ? TEXT("midday")
		: H < 18.f ? TEXT("afternoon") : H < 20.25f ? TEXT("evening") : H < 21.5f ? TEXT("dusk") : TEXT("night");
	return FString::Printf(TEXT("%d:%02d %s"), Hr, Mn, Part);
}

// ===========================================================================
// Setup

void AHoldoverEnvironment::BeginPlay()
{
	Super::BeginPlay();
	Params = Cast<UMaterialParameterCollection>(StaticLoadObject(UMaterialParameterCollection::StaticClass(), nullptr, ParamsPath, nullptr, LOAD_NoWarn | LOAD_Quiet));
	CloudShadowMaterial = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, CloudShadowPath, nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (!Params)
	{
		UE_LOG(LogHoldoverEnv, Warning, TEXT("[Holdover] No %s: run tools/unreal/make_environment_assets.py. Wind in the plants, wet ground, clouds and rain are off; light and sound still work."), ParamsPath);
	}
	Weather = StartWeather;
	if (Weather >= EHoldoverWeatherKind::Count)
	{
		Weather = EHoldoverWeatherKind::Clear;
	}
	LookFrom = Looks.IsValidIndex(static_cast<int32>(Weather)) ? Looks[static_cast<int32>(Weather)] : FHoldoverWeatherLook();
	State.Look = LookFrom;
	State.Rain = LookFrom.Rain;
	State.Wetness = LookFrom.Rain > 0.f ? 0.6f : 0.f;
	TimeSpeed = StartTimeSpeed;
	NextStrike = 5.f;
}

void AHoldoverEnvironment::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Moon) { Moon->Destroy(); }
	if (Flash) { Flash->Destroy(); }
	if (ShotCamera) { ShotCamera->Destroy(); }
	Super::EndPlay(Reason);
}

bool AHoldoverEnvironment::FindLights()
{
	UWorld* World = GetWorld();
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (*It != Moon && *It != Flash)
		{
			Sun = *It;
			break;
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It) { SkyLight = *It; break; }
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It) { Sky = *It; break; }
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It) { Fog = *It; break; }
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (It->bUnbound) { Post = *It; break; }
	}
	return Sun != nullptr;
}

void AHoldoverEnvironment::CaptureBaseline()
{
	if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
	{
		L->SetMobility(EComponentMobility::Movable);
		BaseSunLux = L->Intensity;
		BaseSunKelvin = L->bUseTemperature ? L->Temperature : 6500.f;
		BaseShafts = L->VolumetricScatteringIntensity;
	}
	Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	// The light travels away from the sun: its pitch is minus the sun's height, its yaw 180 degrees from the sun's bearing.
	const FRotator R = Sun->GetActorRotation();
	BaseSunElevation = FMath::Clamp(-R.Pitch, 2.f, 85.f);
	BaseSunYaw = FMath::UnwindDegrees(R.Yaw + 180.f);

	if (SkyLight && SkyLight->GetLightComponent())
	{
		BaseSkyLight = SkyLight->GetLightComponent()->Intensity;
		BaseSkyScatter = SkyLight->GetLightComponent()->VolumetricScatteringIntensity;
	}
	if (Fog && Fog->GetComponent())
	{
		const UExponentialHeightFogComponent* F = Fog->GetComponent();
		BaseFogDensity = F->FogDensity;
		BaseFogFalloff = F->FogHeightFalloff;
		BaseFogColor = F->FogInscatteringLuminance;
		BaseFogDirColor = F->DirectionalInscatteringLuminance;
		BaseVolFogExtinction = F->VolumetricFogExtinctionScale;
		BaseVolFogAlbedo = F->VolumetricFogAlbedo;
		bBaseVolFog = F->bEnableVolumetricFog;
	}
	if (Post)
	{
		const FPostProcessSettings& S = Post->Settings;
		BaseExposureBias = S.bOverride_AutoExposureBias ? S.AutoExposureBias : 0.f;
		BaseEyeMin = S.bOverride_AutoExposureMinBrightness ? S.AutoExposureMinBrightness : 6.f;
		BaseEyeMax = S.bOverride_AutoExposureMaxBrightness ? S.AutoExposureMaxBrightness : 12.5f;
		BaseWhiteTemp = S.bOverride_WhiteTemp ? S.WhiteTemp : 6500.f;
		BaseSaturation = S.bOverride_ColorSaturation ? S.ColorSaturation.W : 1.f;
	}
	else if (UWorld* World = GetWorld())
	{
		// The gray range has no grading volume: make a plain one so night and grey days can still adapt.
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Post = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FTransform::Identity, P);
		if (Post)
		{
			Post->bUnbound = true;
			Post->Settings.bOverride_AutoExposureMethod = true;
			Post->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
			BaseEyeMin = 8.f;
			BaseEyeMax = 14.f;
		}
	}

	// Which way downrange faces, so the start time's sun stands where the range's sun stood.
	const float StartElev = BaseSunElevation;
	float StartH = StartHours >= 0.f ? StartHours : SolveStartHours(StartElev);
	if (DownrangeHeading >= 0.f)
	{
		Heading = DownrangeHeading;
	}
	else
	{
		float E, A;
		SunAt(SolveStartHours(StartElev), E, A);
		Heading = FMath::Fmod(A - BaseSunYaw + 720.f, 360.f);
	}
	for (float& P : TimePresets)
	{
		if (P < 0.f)
		{
			// The range's own look as "morning", unless its sun stands higher than this day's sun ever gets
			// (the woods' tuned sun is almost overhead): then that time is midday, and morning is a real morning.
			const float Own = SolveStartHours(StartElev);
			P = Own < 11.5f + ClockAheadOfSun ? Own : 9.5f;
		}
	}
	Hours = HoursFrom = HoursTo = StartH;
	UE_LOG(LogHoldoverEnv, Log, TEXT("[Holdover] Environment: range sun %.1f deg high at yaw %.1f -> %s, downrange faces %.0f deg (compass). Weather %s."),
		BaseSunElevation, BaseSunYaw, *TimeName(StartH), Heading, *WeatherName(Weather));

#if HOLDOVER_HAS_ATMOSPHERE
	if (UHoldoverAtmosphereSubsystem* Air = GetWorld()->GetSubsystem<UHoldoverAtmosphereSubsystem>())
	{
		FHoldoverSite Site = Air->GetSite();
		Site.WorldXHeadingDeg = Heading;
		Site.LatitudeDeg = Latitude;
		Air->SetSite(Site);
	}
#endif
}

void AHoldoverEnvironment::SpawnMoonAndLightning()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	Moon = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.f, 0.f, 1000.f), FRotator(-30.f, 0.f, 0.f), P);
	if (Moon)
	{
		Moon->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Moon->GetLightComponent()))
		{
			L->SetIntensity(0.f);
			L->bUseTemperature = true;
			L->SetTemperature(MoonKelvin);
			L->SetAtmosphereSunLight(true);
			L->SetAtmosphereSunLightIndex(1);
			L->SetLightSourceAngle(0.52f);
			L->SetVolumetricScatteringIntensity(0.25f);
			L->SetVisibility(false);
		}
	}

	// Lightning: a brief, very bright light from the strike's direction (no shadows: they would cost a whole shadow pass).
	Flash = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.f, 0.f, 1000.f), FRotator(-45.f, 0.f, 0.f), P);
	if (Flash)
	{
		Flash->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Flash->GetLightComponent()))
		{
			L->SetIntensity(0.f);
			L->bUseTemperature = true;
			L->SetTemperature(8500.f);
			L->SetCastShadows(false);
			L->SetAtmosphereSunLight(false);
			L->SetVolumetricScatteringIntensity(2.f);
			L->SetVisibility(false);
		}
	}
}

// ===========================================================================
// Sun and moon

void AHoldoverEnvironment::SunAt(float ClockHours, float& OutElevation, float& OutAzimuth) const
{
	const float Lat = FMath::DegreesToRadians(Latitude);
	const float Decl = FMath::DegreesToRadians(23.44f) * FMath::Sin(UE_TWO_PI * (284.f + DayOfYear) / 365.f);
	const float SolarHours = ClockHours - ClockAheadOfSun;
	const float Hour = FMath::DegreesToRadians(15.f * (SolarHours - 12.f));
	const float SinE = FMath::Sin(Lat) * FMath::Sin(Decl) + FMath::Cos(Lat) * FMath::Cos(Decl) * FMath::Cos(Hour);
	OutElevation = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SinE, -1.f, 1.f)));
	const float Az = FMath::Atan2(-FMath::Sin(Hour) * FMath::Cos(Decl), FMath::Cos(Lat) * FMath::Sin(Decl) - FMath::Sin(Lat) * FMath::Cos(Decl) * FMath::Cos(Hour));
	OutAzimuth = FMath::Fmod(FMath::RadiansToDegrees(Az) + 360.f, 360.f);
}

float AHoldoverEnvironment::SolveStartHours(float Elevation) const
{
	// The morning time when the sun stands at this height (bisection between sunrise and noon).
	float Lo = 3.f + ClockAheadOfSun, Hi = 12.f + ClockAheadOfSun;
	for (int32 i = 0; i < 40; ++i)
	{
		const float Mid = 0.5f * (Lo + Hi);
		float E, A;
		SunAt(Mid, E, A);
		(E < Elevation ? Lo : Hi) = Mid;
	}
	return 0.5f * (Lo + Hi);
}

FRotator AHoldoverEnvironment::LightRotation(float Elevation, float Azimuth) const
{
	// World yaw of a compass bearing: downrange (+X) faces Heading. The light travels away from the body in the sky.
	const float Yaw = Azimuth - Heading;
	return FRotator(-Elevation, Yaw + 180.f, 0.f);
}

// ===========================================================================
// Control

void AHoldoverEnvironment::SetTimeOfDay(float NewHours, float BlendSeconds)
{
	NewHours = FMath::Fmod(NewHours + 24.f, 24.f);
	if (BlendSeconds <= 0.f)
	{
		Hours = HoursFrom = HoursTo = NewHours;
		HoursBlend = 1.f;
	}
	else
	{
		HoursFrom = Hours;
		// Go forward in time (night to dawn goes through 0:00, not backwards through the day).
		HoursTo = NewHours < Hours ? NewHours + 24.f : NewHours;
		HoursBlend = 0.f;
		HoursBlendTime = BlendSeconds;
	}
	AirClock = 1000.f;
	Remember();
}

void AHoldoverEnvironment::SetWeather(EHoldoverWeatherKind Kind, float BlendSeconds)
{
	if (Kind >= EHoldoverWeatherKind::Count)
	{
		return;
	}
	LookFrom = State.Look;
	Weather = Kind;
	WeatherBlend = BlendSeconds <= 0.f ? 1.f : 0.f;
	WeatherBlendTime = FMath::Max(BlendSeconds, 0.01f);
	if (BlendSeconds <= 0.f)
	{
		State.Look = Looks[static_cast<int32>(Kind)];
		State.Rain = State.Look.Rain;
		State.Wetness = State.Look.Rain > 0.f ? FMath::Max(State.Wetness, 0.85f) : State.Wetness;
	}
	AirClock = 1000.f;
	Remember();
}

void AHoldoverEnvironment::NextTimePreset()
{
	if (TimePresets.Num() == 0)
	{
		return;
	}
	// The first preset after the current time.
	const float Now = FMath::Fmod(Hours, 24.f);
	int32 Best = 0;
	float BestGap = 100.f;
	for (int32 i = 0; i < TimePresets.Num(); ++i)
	{
		float Gap = TimePresets[i] - Now;
		if (Gap <= 0.05f) { Gap += 24.f; }
		if (Gap < BestGap) { BestGap = Gap; Best = i; }
	}
	SetTimeOfDay(TimePresets[Best], 3.f);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 2.5f, FColor(230, 230, 220), FString::Printf(TEXT("Time: %s"), *TimeName(TimePresets[Best])));
	}
}

void AHoldoverEnvironment::NextWeather()
{
	const int32 K = (static_cast<int32>(Weather) + 1) % static_cast<int32>(EHoldoverWeatherKind::Count);
	SetWeather(static_cast<EHoldoverWeatherKind>(K), 6.f);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 2.5f, FColor(230, 230, 220), FString::Printf(TEXT("Weather: %s"), *WeatherName(Weather)));
	}
}

void AHoldoverEnvironment::Remember()
{
	if (!bRememberChoice || ShotStep >= 0)
	{
		return;
	}
	StartWeather = Weather;
	StartHours = FMath::Fmod(HoursTo, 24.f);
	SaveConfig();
}

// ===========================================================================
// Wind

FVector AHoldoverEnvironment::FallbackWind(const FVector& WorldPos, float* OutGust) const
{
	const float Speed = State.Look.WindSpeed * 100.f;
	const FVector Dir = State.WindDir;
	// Gusts: a frozen noise pattern carried downwind.
	const FVector Carried = (WorldPos - Dir * Speed * State.Time) / 4000.f;
	const float N = FMath::PerlinNoise3D(FVector(Carried.X, Carried.Y, State.Time * 0.03f));
	const float Gust = FMath::Clamp(0.5f + N * 0.9f, 0.f, 1.f);
	if (OutGust) { *OutGust = Gust; }
	const float Height = FMath::Clamp((WorldPos.Z - State.Ears.Z + 170.f) / 2000.f, 0.25f, 2.2f);
	return Dir * Speed * (1.f + State.Look.Gustiness * 1.5f * (Gust - 0.5f) * 2.f) * Height;
}

FVector AHoldoverEnvironment::WindAt(const FVector& WorldPos) const
{
#if HOLDOVER_HAS_ATMOSPHERE
	if (const UWorld* World = GetWorld())
	{
		if (const UHoldoverAtmosphereSubsystem* Air = World->GetSubsystem<UHoldoverAtmosphereSubsystem>())
		{
			return Air->GetWindAt(WorldPos);
		}
	}
#endif
	return FallbackWind(WorldPos, nullptr);
}

float AHoldoverEnvironment::GustAt(const FVector& WorldPos) const
{
#if HOLDOVER_HAS_ATMOSPHERE
	if (const UWorld* World = GetWorld())
	{
		if (const UHoldoverAtmosphereSubsystem* Air = World->GetSubsystem<UHoldoverAtmosphereSubsystem>())
		{
			return Air->GetGustStrengthAt(WorldPos);
		}
	}
#endif
	float G = 0.5f;
	FallbackWind(WorldPos, &G);
	return G;
}

// ===========================================================================
// Tick

void AHoldoverEnvironment::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bHaveLights)
	{
		if (!FindLights())
		{
			return; // the range hasn't made its sun yet
		}
		CaptureBaseline();
		SpawnMoonAndLightning();
		bHaveLights = true;
		if (Ambience) { Ambience->Start(this); }
		if (WeatherFX) { WeatherFX->Start(this); }
		UpdateAir(true);
	}

	State.DeltaSeconds = DeltaSeconds;
	State.Time += DeltaSeconds;
	UpdateKeys();
	UpdateEnvShots(DeltaSeconds);
	UpdateClock(DeltaSeconds);
	UpdateWeather(DeltaSeconds);
	UpdateListener();
	UpdateGunshots();
	UpdateLightning(DeltaSeconds);
	UpdateLighting();
	UpdateAir(false);
	UpdateMaterials(DeltaSeconds);
	UpdateTreeWind(DeltaSeconds);
}

void AHoldoverEnvironment::UpdateClock(float DeltaSeconds)
{
	if (HoursBlend < 1.f)
	{
		HoursBlend = FMath::Min(1.f, HoursBlend + DeltaSeconds / FMath::Max(HoursBlendTime, 0.01f));
		Hours = FMath::Lerp(HoursFrom, HoursTo, FMath::InterpEaseInOut(0.f, 1.f, HoursBlend, 2.f));
		if (HoursBlend >= 1.f)
		{
			Hours = HoursTo = HoursFrom = FMath::Fmod(HoursTo, 24.f);
		}
	}
	else if (TimeSpeed > 0.f)
	{
		Hours = FMath::Fmod(Hours + DeltaSeconds * TimeSpeed / 3600.f, 24.f);
		HoursTo = HoursFrom = Hours;
	}
	const float H = FMath::Fmod(Hours, 24.f);
	State.Hours = H;

	float SunE, SunA, MoonE, MoonA;
	SunAt(H, SunE, SunA);
	SunAt(H + 12.f, MoonE, MoonA); // a full moon stands opposite the sun
	State.SunElevation = SunE;
	State.MoonElevation = MoonE;
	State.Daylight = EnvSmooth(-4.f, 10.f, SunE);
	State.Twilight = EnvSmooth(-10.f, -3.f, SunE) * (1.f - EnvSmooth(4.f, 12.f, SunE));
	State.Night = 1.f - EnvSmooth(-12.f, -5.f, SunE);

	if (Sun)
	{
		// Below the horizon the sun keeps lighting the sky (twilight) but stops casting shadows.
		Sun->SetActorRotation(LightRotation(FMath::Max(SunE, -14.f), SunA));
	}
	if (Moon)
	{
		Moon->SetActorRotation(LightRotation(FMath::Max(MoonE, 2.f), MoonA));
	}
}

void AHoldoverEnvironment::UpdateWeather(float DeltaSeconds)
{
	const FHoldoverWeatherLook& Target = Looks.IsValidIndex(static_cast<int32>(Weather)) ? Looks[static_cast<int32>(Weather)] : LookFrom;
	if (WeatherBlend < 1.f)
	{
		WeatherBlend = FMath::Min(1.f, WeatherBlend + DeltaSeconds / WeatherBlendTime);
	}
	State.Look = FHoldoverWeatherLook::Lerp(LookFrom, Target, FMath::InterpEaseInOut(0.f, 1.f, WeatherBlend, 2.f));

	// Rain doesn't switch on: a shower builds over half a minute, and in rain the downpour comes and goes in waves.
	float WantRain = State.Look.Rain;
	if (WantRain > 0.01f)
	{
		const float Wave = FMath::PerlinNoise1D(State.Time * 0.013f + 7.3f);
		WantRain = FMath::Clamp(WantRain * (1.f + 0.45f * Wave), 0.f, 1.f);
	}
	State.Rain = FMath::FInterpConstantTo(State.Rain, WantRain, DeltaSeconds, 1.f / 25.f);

	// The ground soaks up rain and dries slowly afterwards (sun and wind dry it faster).
	if (State.Rain > 0.02f)
	{
		State.Wetness = FMath::Min(1.f, State.Wetness + DeltaSeconds * (0.3f + State.Rain) / FMath::Max(WetUpSeconds, 1.f));
	}
	else
	{
		const float Dry = (0.4f + State.Daylight * State.Look.SunThrough + 0.1f * State.Look.WindSpeed) / FMath::Max(DryOutSeconds, 1.f);
		State.Wetness = FMath::Max(0.f, State.Wetness - DeltaSeconds * Dry);
	}

	// Cloud shadows drift with the wind about a kilometre up (stronger there than in the lane).
	const FVector2D Aloft = FVector2D(State.WindDir.X, State.WindDir.Y) * (State.Look.WindSpeed * 2.5f + 2.f);
	CloudOffset += Aloft * DeltaSeconds;
}

void AHoldoverEnvironment::UpdateListener()
{
	UWorld* World = GetWorld();
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(World, 0))
	{
		State.Ears = Cam->GetCameraLocation();
		State.View = Cam->GetCameraRotation();
	}
	// Wind direction from the shared wind (or the look), horizontal unit vector.
#if HOLDOVER_HAS_ATMOSPHERE
	if (UHoldoverAtmosphereSubsystem* Air = World->GetSubsystem<UHoldoverAtmosphereSubsystem>())
	{
		State.WindDir = Air->GetWindDirection().GetSafeNormal2D();
		State.WindMean = Air->GetMeanWind().Size2D() / 100.f;
	}
	else
#endif
	{
		const float ToYaw = State.Look.WindFromDeg + 180.f - Heading;
		State.WindDir = FRotator(0.f, ToYaw, 0.f).Vector();
		State.WindMean = State.Look.WindSpeed;
	}
	if (State.WindDir.IsNearlyZero())
	{
		State.WindDir = FVector(1.f, 0.f, 0.f);
	}
	State.GustHere = GustAt(State.Ears);
	State.CanopyWind = WindAt(State.Ears + FVector(0.f, 0.f, 1800.f)).Size2D() / 100.f;

	State.bUnderRoof = false;
	State.Roof = FBox(ForceInit);
	for (TActorIterator<AHoldoverRangeBuilder> It(World); It; ++It)
	{
		FBox B;
		if (It->GetShelterRoof(B))
		{
			State.Roof = B;
			State.bUnderRoof = State.Ears.X > B.Min.X && State.Ears.X < B.Max.X && State.Ears.Y > B.Min.Y && State.Ears.Y < B.Max.Y && State.Ears.Z < B.Max.Z;
		}
		break;
	}
}

void AHoldoverEnvironment::UpdateGunshots()
{
	GunScanClock -= State.DeltaSeconds;
	if (GunScanClock <= 0.f)
	{
		GunScanClock = 1.f;
		for (TActorIterator<AHoldoverGun> It(GetWorld()); It; ++It)
		{
			if (!BoundGuns.Contains(*It))
			{
				It->OnFired.AddUObject(this, &AHoldoverEnvironment::OnGunFired);
				BoundGuns.Add(*It);
			}
		}
	}
	const float Since = State.Time - LastShotTime;
	// The forest goes quiet after gunfire, longer after a long string of shots.
	const float Settle = 25.f + 7.f * FMath::Min(State.ShotsRecent, 12);
	State.Disturbance = FMath::Exp(-FMath::Max(0.f, Since - 3.f) / Settle);
	// The tally of recent shots fades: one shot forgotten every 20 quiet seconds.
	if (Since > 20.f && State.ShotsRecent > 0)
	{
		ShotTallyClock += State.DeltaSeconds;
		if (ShotTallyClock > 20.f)
		{
			ShotTallyClock = 0.f;
			State.ShotsRecent = FMath::Max(0, State.ShotsRecent - 1);
		}
	}
	else
	{
		ShotTallyClock = 0.f;
	}
}

void AHoldoverEnvironment::OnGunFired(AHoldoverGun* Gun)
{
	if (Gun)
	{
		NotifyGunshot(Gun->GetActorLocation());
	}
}

void AHoldoverEnvironment::NotifyGunshot(const FVector& Where)
{
	LastShotTime = State.Time;
	State.ShotsRecent = FMath::Min(State.ShotsRecent + 1, 40);
	State.Disturbance = 1.f;
	if (Ambience)
	{
		Ambience->OnGunshot(Where);
	}
}

void AHoldoverEnvironment::UpdateLightning(float DeltaSeconds)
{
	State.Lightning = 0.f;
	const float Rate = State.Look.LightningPerMinute;
	if (Rate > 0.01f)
	{
		NextStrike -= DeltaSeconds;
		if (NextStrike <= 0.f)
		{
			// Strikes come at random (a Poisson process), anywhere from half a kilometre to ten away,
			// most of them on the side the storm comes from.
			NextStrike = -FMath::Loge(FMath::Max(FMath::FRand(), 0.02f)) * 60.f / Rate;
			const float Km = ForcedStrikeKm > 0.f ? ForcedStrikeKm : FMath::Lerp(0.5f, 10.f, FMath::Pow(FMath::FRand(), 1.6f));
			ForcedStrikeKm = -1.f;
			UE_LOG(LogHoldoverEnv, Log, TEXT("[Holdover] Lightning %.1f km away, thunder in %.1f s"), Km, Km * 1000.f / 343.f);
			const FVector Upwind = -State.WindDir;
			const float Spread = FMath::FRandRange(-110.f, 110.f);
			FlashDir = Upwind.RotateAngleAxis(Spread * FMath::FRand(), FVector::UpVector);
			FlashStrength = FMath::Clamp(1.6f / Km, 0.06f, 1.f);
			FlashPulses = FMath::RandRange(1, 4);
			FlashClock = 0.f;
			if (Ambience)
			{
				float SoundSpeed = 343.f;
#if HOLDOVER_HAS_ATMOSPHERE
				if (UHoldoverAtmosphereSubsystem* Air = GetWorld()->GetSubsystem<UHoldoverAtmosphereSubsystem>())
				{
					SoundSpeed = Air->GetSpeedOfSound();
				}
#endif
				Ambience->QueueThunder(Km * 1000.f / SoundSpeed, Km, FlashDir);
			}
		}
	}
	if (FlashClock >= 0.f)
	{
		// A strike flickers: return strokes about 60 ms apart, each fading fast.
		FlashClock += DeltaSeconds;
		float B = 0.f;
		for (int32 i = 0; i < FlashPulses; ++i)
		{
			const float T = FlashClock - i * 0.065f - (i > 1 ? 0.08f : 0.f);
			if (T >= 0.f)
			{
				B = FMath::Max(B, FMath::Exp(-T / 0.045f) * (i == 0 ? 1.f : 0.75f));
			}
		}
		State.Lightning = B * FlashStrength;
		if (FlashClock > 0.6f)
		{
			FlashClock = -1.f;
		}
	}
	if (Flash)
	{
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Flash->GetLightComponent()))
		{
			const bool bOn = State.Lightning > 0.002f;
			L->SetVisibility(bOn);
			if (bOn)
			{
				// Light comes down from the strike's side, high in the clouds.
				const FVector Toward = (FlashDir + FVector(0.f, 0.f, 0.9f)).GetSafeNormal();
				Flash->SetActorRotation((-Toward).Rotation());
				L->SetIntensity(State.Lightning * 9000.f);
			}
		}
	}
}

void AHoldoverEnvironment::UpdateLighting()
{
	const FHoldoverWeatherLook& Lk = State.Look;
	const float SunE = State.SunElevation;

	if (UDirectionalLightComponent* L = Sun ? Cast<UDirectionalLightComponent>(Sun->GetLightComponent()) : nullptr)
	{
		// Under thick cloud the sun's disc is gone, not just dimmer: fade it out fully so rain and overcast
		// cast no sharp shadows (the eyes adapt to the dim day, so a few percent of sun would still show).
		// The same floor as the sky's make-up below, so the two always add back to the right amount of light.
		const float Through = FMath::Max(Lk.SunThrough * EnvSmooth(0.1f, 0.4f, Lk.SunThrough), 0.002f);
		L->SetIntensity(BaseSunLux * Through);
		L->SetCastShadows(SunE > -0.5f && Through > 0.04f);
		L->SetVolumetricScatteringIntensity(BaseShafts * FMath::Lerp(0.35f, 1.f, Lk.SunThrough));
		L->SetVisibility(SunE > -14.f);
		if (CloudShadowMaterial && L->LightFunctionMaterial != CloudShadowMaterial)
		{
			L->SetLightFunctionMaterial(CloudShadowMaterial);
			L->SetLightFunctionFadeDistance(1000000.f);
		}
	}
	if (UDirectionalLightComponent* L = Moon ? Cast<UDirectionalLightComponent>(Moon->GetLightComponent()) : nullptr)
	{
		const float MoonUp = EnvSmooth(-1.f, 6.f, State.MoonElevation) * EnvSmooth(-3.f, -8.f, SunE);
		const float Lux = MoonLux * MoonUp * FMath::Lerp(1.f, 0.08f, Lk.CloudCover * Lk.CloudCover);
		L->SetVisibility(Lux > 0.0005f);
		L->SetIntensity(Lux);
		L->SetCastShadows(Lk.CloudCover < 0.85f);
	}
	// The sky light sees only the sky atmosphere, and the atmosphere is lit by the sun light: dimming the sun for
	// cloud would turn the whole sky (and every shaded place) black. Under real cloud the light is not lost, it is
	// spread over the sky, so the atmosphere is brightened by as much as the sun was dimmed, and greyed by the cloud.
	if (USkyAtmosphereComponent* A = Sky ? Sky->GetComponent() : nullptr)
	{
		const float SunScale = FMath::Max(Lk.SunThrough * EnvSmooth(0.1f, 0.4f, Lk.SunThrough), 0.002f);
		// At night the visible sky is darkened (to the eye a moonlit sky is dark); the sky light makes up for it below.
		const float Comp = FMath::Clamp(1.f / SunScale, 1.f, 500.f) * FMath::Lerp(1.f, NightSkyDarken, State.Night);
		const FLinearColor Grey = FMath::Lerp(FLinearColor::White, FLinearColor(1.2f, 1.05f, 0.8f), Lk.CloudCover * Lk.CloudCover);
		A->SetSkyLuminanceFactor(Grey * Comp);
	}
	if (SkyLight && SkyLight->GetLightComponent())
	{
		// At night the light from the moonlit sky is lifted for dark-adapted eyes (the sky itself stays dark).
		const float NightFill = FMath::Lerp(1.f, NightSkyBoost / FMath::Max(NightSkyDarken, 0.05f), State.Night);
		USkyLightComponent* C = SkyLight->GetLightComponent();
		C->SetIntensity(BaseSkyLight * Lk.SkyLight * NightFill * (1.f + 2.f * State.Lightning));
		// The night fill is for the eyes on the ground, not for the air: keep the fog it lights at its normal glow,
		// or the whole night sky and the far trees go grey.
		C->SetVolumetricScatteringIntensity(BaseSkyScatter / NightFill);
	}
	if (Fog && Fog->GetComponent())
	{
		UExponentialHeightFogComponent* F = Fog->GetComponent();
		// The fog's own glow is not lit by anything, so it must follow the daylight by hand or it glows grey at night.
		const float Ambient = FMath::Max(0.0012f, FMath::Pow(EnvSmooth(-12.f, 8.f, SunE), 2.2f)) * Lk.SkyLight;
		const FLinearColor Grey(0.33f, 0.35f, 0.36f);
		const float Wet = FMath::Clamp(Lk.CloudCover * 0.8f + State.Rain * 0.2f, 0.f, 1.f);
		FLinearColor C = FLinearColor::LerpUsingHSV(BaseFogColor, Grey, Wet) * Ambient;
		C += FLinearColor(0.75f, 0.8f, 1.f) * State.Lightning * 0.6f;
		const float Dense = FMath::Lerp(1.f, Lk.Fog, 1.f) * (1.f + 0.6f * State.Rain);
		F->SetFogDensity(BaseFogDensity * Dense);
		F->SetFogHeightFalloff(BaseFogFalloff * Lk.FogLow);
		F->SetFogInscatteringColor(C);
		F->SetDirectionalInscatteringColor(BaseFogDirColor * Lk.SunThrough * EnvSmooth(-2.f, 10.f, SunE));
		F->SetVolumetricFogExtinctionScale(BaseVolFogExtinction);
		// At night the volumetric fog scatters the boosted sky fill into a grey veil over the sky and the far trees
		// (tested: with it off the night sky is properly dark). Dim it away as night falls, then switch it off.
		const float FogNight = EnvSmooth(0.3f, 0.9f, State.Night);
		const FLinearColor Alb = FLinearColor(BaseVolFogAlbedo) * (1.f - 0.97f * FogNight);
		F->SetVolumetricFogAlbedo(Alb.ToFColor(false));
		F->SetVolumetricFog(bBaseVolFog && State.Night < 0.95f);
	}
	if (Post)
	{
		FPostProcessSettings& S = Post->Settings;
		const float Day = EnvSmooth(-11.f, 6.f, SunE);
		// How far the eyes may open follows the light itself: with a low sun the woods are much darker than the
		// range's tuned midday look, and eyes adapt to that (dawn, evening, dusk) long before it is night.
		const float HighSun = EnvSmooth(-11.f, 22.f, SunE);
		const float Night = State.Night;
		S.bOverride_AutoExposureMinBrightness = true;
		S.AutoExposureMinBrightness = FMath::Lerp(NightEyeMinEV, BaseEyeMin - 1.5f * (1.f - Lk.SunThrough), HighSun);
		S.bOverride_AutoExposureMaxBrightness = true;
		S.AutoExposureMaxBrightness = FMath::Lerp(NightEyeMaxEV, BaseEyeMax, Day);
		S.bOverride_AutoExposureBias = true;
		S.AutoExposureBias = BaseExposureBias + Lk.Exposure + NightExposureBoost * Night;
		// At dawn and dusk the light is the blue-violet of the sky: eyes adjust to it (it does not look purple),
		// so the white balance warms to meet it and colour fades a little, before night's blue takes over.
		const float Twi = State.Twilight * (1.f - Night);
		// The violet correction follows the twilight itself (it lasts into early night); dusk's light is more violet.
		const float Violet = FMath::Clamp(State.Twilight, 0.f, 1.f);
		const FLinearColor& TwiTint = State.Hours > 12.f ? DuskTint : TwilightTint;
		S.bOverride_WhiteTemp = true;
		S.WhiteTemp = FMath::Lerp(BaseWhiteTemp + TwilightWhiteBalanceShift * Twi, NightWhiteBalance, Night);
		S.bOverride_ColorSaturation = true;
		S.ColorSaturation = FVector4(1.f, 1.f, 1.f, BaseSaturation * Lk.Saturation * FMath::Lerp(1.f, NightSaturation, Night) * FMath::Lerp(1.f, TwilightSaturation, Twi));
		// Twilight light is violet (red and blue, little green): the eye does not see it so. Give back the green.
		S.bOverride_SceneColorTint = true;
		// Dusk's light is more violet than dawn's: more correction in the evening.
		S.SceneColorTint = FMath::Lerp(FLinearColor::White, TwiTint, Violet);

		// The bench's scoring screen dims with the light, like an outdoor panel's light sensor.
		const float Dimmer = FMath::Clamp(FMath::Exp2((S.AutoExposureMinBrightness - BaseEyeMin) * 1.f), 0.0005f, 1.f);
		ScreenClock += State.DeltaSeconds;
		if (FMath::Abs(Dimmer - LastScreenDimmer) > 0.02f * LastScreenDimmer || ScreenClock > 2.f)
		{
			LastScreenDimmer = Dimmer;
			ScreenClock = 0.f;
			for (TActorIterator<AHoldoverScoreMonitor> It(GetWorld()); It; ++It) { It->SetAmbientScale(Dimmer, S.SceneColorTint); }
		}
	}
}

void AHoldoverEnvironment::UpdateAir(bool bForce)
{
	// Temperature and humidity follow the day: coolest just before sunrise, warmest mid-afternoon.
	AirClock += State.DeltaSeconds;
	const float H = State.Hours;
	const bool bTimeMoved = FMath::Abs(H - LastAirHours) > 0.25f && FMath::Abs(H - LastAirHours) < 23.75f;
	if (!bForce && AirClock < 20.f && !bTimeMoved && LastAirWeather == Weather)
	{
		return;
	}
	const float Blend = bForce ? 0.f : (LastAirWeather != Weather ? WeatherBlendTime : 20.f);
	AirClock = 0.f;
	LastAirHours = H;
	LastAirWeather = Weather;

	const FHoldoverWeatherLook& Lk = Looks.IsValidIndex(static_cast<int32>(Weather)) ? Looks[static_cast<int32>(Weather)] : State.Look;
	const float Warm = 0.5f - 0.5f * FMath::Cos(UE_TWO_PI * (H - 5.5f) / 20.f); // 0 at 5:30, 1 at 15:30
	const float DayPart = (H > 5.5f && H < 15.5f) ? Warm : FMath::Clamp(1.f - FMath::Fmod(H - 15.5f + 24.f, 24.f) / 14.f, 0.f, 1.f);
	const float TempC = 19.f + 11.f * DayPart + Lk.TemperatureOffsetC;
	const float Humid = FMath::Clamp(Lk.HumidityPct + 30.f * (1.f - DayPart), 20.f, 99.f);
	// Wind drops off at night and in the early morning, and picks up through the day.
	float SunE, A;
	SunAt(H, SunE, A);
	const float WindDay = FMath::Lerp(0.45f, 1.15f, EnvSmooth(-6.f, 35.f, SunE));
	const float Speed = Lk.WindSpeed * (Weather == EHoldoverWeatherKind::Storm ? 1.f : WindDay);

#if HOLDOVER_HAS_ATMOSPHERE
	if (UHoldoverAtmosphereSubsystem* Air = GetWorld()->GetSubsystem<UHoldoverAtmosphereSubsystem>())
	{
		FHoldoverWeather W = Air->GetWeather();
		W.TemperatureC = TempC;
		W.HumidityPct = Humid;
		W.SeaLevelPressureHPa = Lk.PressureHPa;
		W.WindSpeed = Speed;
		W.WindFromDeg = Lk.WindFromDeg;
		W.Gustiness = Lk.Gustiness;
		W.DirectionWanderDeg = FMath::Lerp(25.f, 12.f, FMath::Clamp(Speed / 6.f, 0.f, 1.f));
		Air->SetWeather(W, Blend);
	}
#else
	(void)TempC; (void)Humid; (void)Speed; (void)Blend;
#endif
}

void AHoldoverEnvironment::UpdateMaterials(float DeltaSeconds)
{
	UMaterialParameterCollectionInstance* P = Params ? GetWorld()->GetParameterCollectionInstance(Params) : nullptr;
	if (!P)
	{
		return;
	}
	const FHoldoverWeatherLook& Lk = State.Look;
	const float SunE = State.SunElevation;

	// Plants: the sway's phase runs faster in stronger wind; keeping it as a running sum means a change of speed never jerks them.
	const float PlantWind = State.WindMean * (0.5f + State.GustHere);
	PlantWindPhase += DeltaSeconds * (0.9f + 0.35f * PlantWind);
	P->SetScalarParameterValue(TEXT("WindSpeed"), PlantWind);
	P->SetScalarParameterValue(TEXT("WindGust"), State.GustHere);
	P->SetScalarParameterValue(TEXT("WindPhase"), PlantWindPhase);
	P->SetScalarParameterValue(TEXT("PlantSway"), PlantSway);
	P->SetVectorParameterValue(TEXT("WindDir"), FLinearColor(State.WindDir.X, State.WindDir.Y, 0.f, 0.f));

	// Rain and wet ground.
	P->SetScalarParameterValue(TEXT("Rain"), State.Rain);
	P->SetScalarParameterValue(TEXT("Wetness"), State.Wetness);
	P->SetScalarParameterValue(TEXT("Puddles"), EnvSmooth(0.45f, 1.f, State.Wetness));

	// Sky: clouds, cloud shadows, stars, lightning.
	P->SetScalarParameterValue(TEXT("CloudCover"), Lk.CloudCover);
	P->SetScalarParameterValue(TEXT("CloudDarkness"), Lk.CloudDarkness);
	P->SetVectorParameterValue(TEXT("CloudOffset"), FLinearColor(CloudOffset.X, CloudOffset.Y, 0.f, 0.f));
	P->SetScalarParameterValue(TEXT("Night"), State.Night);
	P->SetScalarParameterValue(TEXT("Lightning"), State.Lightning);

	// Cloud light (luminance, cd/m2): lit by the sun from above and the sky around; warm near sunrise and sunset.
	const float SunUp = FMath::Pow(EnvSmooth(-3.f, 20.f, SunE), 1.3f);
	const FLinearColor SunTint = FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.97f, 0.92f), FLinearColor(1.f, 0.55f, 0.32f), 1.f - EnvSmooth(2.f, 18.f, SunE));
	const float Lit = BaseSunLux * SunUp * 0.11f * CloudBrightness / UE_PI;
	const float Glow = 0.006f; // towns under the clouds at night (the orange-grey glow of New Jersey)
	FLinearColor CloudLit = SunTint * Lit * FMath::Lerp(1.f, 0.35f, Lk.CloudDarkness) + FLinearColor(1.f, 0.78f, 0.6f) * Glow * State.Night;
	const float MoonLit = MoonLux * EnvSmooth(-1.f, 6.f, State.MoonElevation) * 0.05f / UE_PI;
	CloudLit += FLinearColor(0.8f, 0.85f, 1.f) * MoonLit;
	CloudLit += FLinearColor(0.85f, 0.88f, 1.f) * State.Lightning * 3000.f;
	const FLinearColor CloudShade = CloudLit * FMath::Lerp(0.55f, 0.14f, Lk.CloudDarkness);
	P->SetVectorParameterValue(TEXT("CloudLit"), CloudLit);
	P->SetVectorParameterValue(TEXT("CloudShade"), CloudShade);
	P->SetVectorParameterValue(TEXT("SunDir"), FLinearColor(Sun ? -Sun->GetActorForwardVector() : FVector::UpVector));

	// Shelter roof (the rain stops under it).
	if (State.Roof.IsValid)
	{
		P->SetVectorParameterValue(TEXT("RoofMin"), FLinearColor(State.Roof.Min));
		P->SetVectorParameterValue(TEXT("RoofMax"), FLinearColor(State.Roof.Max));
	}
	else
	{
		P->SetVectorParameterValue(TEXT("RoofMin"), FLinearColor(0.f, 0.f, 0.f));
		P->SetVectorParameterValue(TEXT("RoofMax"), FLinearColor(0.f, 0.f, 0.f));
	}
}

// ---------------------------------------------------------------------------
// Swaying trees: the engine's experimental Dynamic Wind drives the Megaplants. It is reached by name
// (reflection), so the game still builds and runs on an engine without it; the log says what was found.

namespace
{
	UClass* FindClassContaining(const TCHAR* A, const TCHAR* B, UClass* MustBeChildOf = nullptr)
	{
		for (TObjectIterator<UClass> It; It; ++It)
		{
			const FString N = It->GetName();
			if (N.Contains(A) && (!B || N.Contains(B)) && !It->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)
				&& (!MustBeChildOf || It->IsChildOf(MustBeChildOf)))
			{
				return *It;
			}
		}
		return nullptr;
	}

	void SetNumber(void* Container, FProperty* Prop, double Value)
	{
		if (FNumericProperty* N = CastField<FNumericProperty>(Prop))
		{
			if (N->IsFloatingPoint())
			{
				N->SetFloatingPointPropertyValue(N->ContainerPtrToValuePtr<void>(Container), Value);
			}
		}
	}
}

void AHoldoverEnvironment::UpdateTreeWind(float DeltaSeconds)
{
	if (!bDriveTreeWind)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!bTriedDynamicWind)
	{
		bTriedDynamicWind = true;
		// 1) The wind system itself.
		for (TObjectIterator<USubsystem> It; It; ++It)
		{
			if (It->GetClass()->GetName().Contains(TEXT("DynamicWind")) && !It->HasAnyFlags(RF_ClassDefaultObject))
			{
				UWorldSubsystem* WS = Cast<UWorldSubsystem>(*It);
				if (WS && WS->GetWorld() != World)
				{
					continue;
				}
				for (TFieldIterator<UFunction> F(It->GetClass()); F; ++F)
				{
					if (F->GetName().Contains(TEXT("UpdateWindParameters")))
					{
						DynamicWind = *It;
						DynamicWindUpdate = *F;
						break;
					}
				}
				if (DynamicWind.IsValid())
				{
					break;
				}
			}
		}
		UE_LOG(LogHoldoverEnv, Log, TEXT("[Holdover] Tree wind: %s"), DynamicWind.IsValid()
			? *FString::Printf(TEXT("driving %s.%s"), *DynamicWind->GetClass()->GetName(), *DynamicWindUpdate->GetName())
			: TEXT("no Dynamic Wind system found (the trees stand still; small plants still sway)"));

		// 2) The trees must be registered with it: each instanced skinned component needs a Dynamic Wind transform provider.
		UClass* ProviderBase = FindClassContaining(TEXT("TransformProvider"), nullptr);
		UClass* WindProvider = ProviderBase ? FindClassContaining(TEXT("DynamicWind"), nullptr, ProviderBase) : nullptr;
		UObject* Provider = nullptr;
		if (WindProvider)
		{
			IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
			TArray<FAssetData> Found;
			Reg.GetAssetsByClass(WindProvider->GetClassPathName(), Found, true);
			Provider = Found.Num() > 0 ? Found[0].GetAsset() : NewObject<UObject>(this, WindProvider);
		}
		int32 Set = 0, Already = 0, Total = 0;
		for (TObjectIterator<UInstancedSkinnedMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() != World)
			{
				continue;
			}
			++Total;
			FObjectPropertyBase* Prop = CastField<FObjectPropertyBase>(It->GetClass()->FindPropertyByName(TEXT("TransformProvider")));
			if (!Prop)
			{
				continue;
			}
			if (Prop->GetObjectPropertyValue_InContainer(*It))
			{
				++Already;
				continue;
			}
			if (Provider)
			{
				if (UFunction* Setter = It->FindFunction(TEXT("SetTransformProvider")))
				{
					struct { UObject* P; } Arg{ Provider };
					It->ProcessEvent(Setter, &Arg);
				}
				else
				{
					Prop->SetObjectPropertyValue_InContainer(*It, Provider);
					It->MarkRenderStateDirty();
				}
				++Set;
			}
		}
		UE_LOG(LogHoldoverEnv, Log, TEXT("[Holdover] Tree wind: %d tree components, %d already had a wind provider, %d given %s."),
			Total, Already, Set, Provider ? *Provider->GetName() : TEXT("none (no Dynamic Wind provider class)"));
	}
	if (!DynamicWind.IsValid() || !DynamicWindUpdate)
	{
		return;
	}
	TreeWindClock -= DeltaSeconds;
	if (TreeWindClock > 0.f)
	{
		return;
	}
	TreeWindClock = 0.1f;

	// Fill the function's parameters (one struct of wind settings) and call it.
	UFunction* F = DynamicWindUpdate;
	uint8* Buffer = static_cast<uint8*>(FMemory_Alloca(FMath::Max<int32>(F->ParmsSize, 1)));
	FMemory::Memzero(Buffer, F->ParmsSize);
	for (TFieldIterator<FProperty> It(F); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->InitializeValue_InContainer(Buffer);
	}
	// Crowns feel the wind above the canopy: stronger than in the lane, with the gust at the player.
	const float Speed = FMath::Max(0.3f, State.CanopyWind);
	const float Amp = TreeSway * FMath::Lerp(0.8f, 1.25f, State.GustHere);
	for (TFieldIterator<FProperty> It(F); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		FStructProperty* SP = CastField<FStructProperty>(*It);
		if (!SP || It->HasAnyPropertyFlags(CPF_ReturnParm))
		{
			continue;
		}
		void* Struct = SP->ContainerPtrToValuePtr<void>(Buffer);
		// Start from the defaults the struct was made with (wind texture, flutter ramps), then set ours.
		SP->Struct->InitializeStruct(Struct);
		for (TFieldIterator<FProperty> In(SP->Struct); In; ++In)
		{
			const FString N = In->GetName();
			if (N.Contains(TEXT("Speed")) && !N.Contains(TEXT("Override")))
			{
				SetNumber(Struct, *In, Speed);
			}
			else if (N.Contains(TEXT("Amplitude")) && !N.Contains(TEXT("Flutter")))
			{
				SetNumber(Struct, *In, Amp);
			}
			else if (N.Contains(TEXT("Direction")))
			{
				if (FStructProperty* V = CastField<FStructProperty>(*In); V && V->Struct == TBaseStructure<FVector>::Get())
				{
					*V->ContainerPtrToValuePtr<FVector>(Struct) = FVector(State.WindDir.X, State.WindDir.Y, 0.f);
				}
			}
		}
	}
	DynamicWind->ProcessEvent(F, Buffer);
	for (TFieldIterator<FProperty> It(F); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->DestroyValue_InContainer(Buffer);
	}
}

// ===========================================================================
// Keys and check pictures

void AHoldoverEnvironment::UpdateKeys()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || ShotStep >= 0)
	{
		return;
	}
	const bool bShift = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
	if (PC->WasInputKeyJustPressed(EKeys::F7))
	{
		if (bShift)
		{
			SetTimeSpeed(TimeSpeed > 0.f ? 0.f : 60.f);
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(INDEX_NONE, 2.5f, FColor(230, 230, 220), TimeSpeed > 0.f ? TEXT("Time runs (a day in 24 minutes)") : TEXT("Time stands still"));
			}
		}
		else
		{
			NextTimePreset();
		}
	}
	if (PC->WasInputKeyJustPressed(EKeys::F8))
	{
		NextWeather();
	}
}

namespace
{
	struct FEnvShot
	{
		float Hours;      // < 0: the start time
		EHoldoverWeatherKind Weather;
		const TCHAR* Name;
		float Record;     // seconds of sound to record (mode 2)
	};

	const FEnvShot EnvShots[] = {
		{ -1.f, EHoldoverWeatherKind::Clear, TEXT("01_morning_clear"), 40.f },
		{ 5.5f, EHoldoverWeatherKind::Clear, TEXT("02_dawn"), 40.f },
		{ 13.f, EHoldoverWeatherKind::Clear, TEXT("03_midday"), 25.f },
		{ 19.25f, EHoldoverWeatherKind::Clear, TEXT("04_evening"), 0.f },
		{ 20.75f, EHoldoverWeatherKind::Clear, TEXT("05_dusk"), 30.f },
		{ 23.5f, EHoldoverWeatherKind::Clear, TEXT("06_night"), 30.f },
		{ -1.f, EHoldoverWeatherKind::PartlyCloudy, TEXT("07_partly_cloudy"), 0.f },
		{ -1.f, EHoldoverWeatherKind::Overcast, TEXT("08_overcast"), 0.f },
		{ 6.5f, EHoldoverWeatherKind::Fog, TEXT("09_fog"), 0.f },
		{ -1.f, EHoldoverWeatherKind::Rain, TEXT("10_rain"), 30.f },
		{ 16.5f, EHoldoverWeatherKind::Storm, TEXT("11_storm"), 45.f },
	};

	struct FEnvSpot
	{
		const TCHAR* Name;
		FVector Loc;   // cm from the range's origin (Z above the ground under it)
		float Yaw, Pitch;
	};

	const FEnvSpot EnvSpots[] = {
		{ TEXT("a_lane"), FVector(-150.f, 0.f, 165.f), 0.f, -1.f },
		{ TEXT("b_sky"), FVector(1500.f, 0.f, 165.f), 0.f, 52.f }, // out in the lane, up over it, clear of the shelter and the near trees
		{ TEXT("c_forest"), FVector(2500.f, -700.f, 165.f), -75.f, 2.f },
	};
}

void AHoldoverEnvironment::UpdateEnvShots(float DeltaSeconds)
{
	const int32 Mode = CVarEnvShots.GetValueOnGameThread();
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	if (Mode <= 0 || !PC)
	{
		return;
	}
	constexpr int32 Spots = UE_ARRAY_COUNT(EnvSpots);
	constexpr int32 Shots = UE_ARRAY_COUNT(EnvShots);
	if (ShotStep < 0)
	{
		ShotStep = 0;
		ShotClock = 0.f;
		if (APawn* Pawn = PC->GetPawn())
		{
			TArray<AActor*> Attached;
			Pawn->GetAttachedActors(Attached, true, true);
			Pawn->SetActorHiddenInGame(true);
			for (AActor* A : Attached) { A->SetActorHiddenInGame(true); }
		}
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ACameraActor* Cam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, P))
		{
			Cam->GetCameraComponent()->SetFieldOfView(90.f);
			Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
			PC->SetViewTarget(Cam);
			ShotCamera = Cam;
		}
	}
	// Each scene: set it up, then one picture per spot, then (mode 2) a recording from the firing line.
	const int32 PerScene = Spots + 1;
	const int32 Scene = ShotStep / PerScene;
	const int32 Sub = ShotStep % PerScene;
	auto Finish = [&]()
	{
		CVarEnvShots->Set(0, ECVF_SetByConsole);
		PC->ConsoleCommand(TEXT("quit"));
	};
	if (Scene >= Shots)
	{
		Finish();
		return;
	}
	const FEnvShot& S = EnvShots[Scene];
	const bool bNight = (S.Hours > 20.5f || (S.Hours >= 0.f && S.Hours < 5.f));
	// The very first picture waits longer: freshly built materials may still be compiling their shaders.
	const float Settle = Sub == 0 ? (ShotStep == 0 ? 30.f : (bNight ? 16.f : 9.f)) : 5.f;
	AHoldoverRangeBuilder* Range = nullptr;
	for (TActorIterator<AHoldoverRangeBuilder> It(World); It; ++It) { Range = *It; break; }

	auto Place = [&](int32 SpotIndex)
	{
		if (!ShotCamera || !Range) { return; }
		const FEnvSpot& Sp = EnvSpots[SpotIndex];
		const FVector Ground = Range->GetActorTransform().TransformPosition(FVector(Sp.Loc.X, Sp.Loc.Y, 0.f));
		FHitResult Hit;
		FCollisionQueryParams Q;
		Q.AddIgnoredActor(ShotCamera);
		float Z = Ground.Z;
		if (World->LineTraceSingleByChannel(Hit, Ground + FVector(0.f, 0.f, 3000.f), Ground - FVector(0.f, 0.f, 3000.f), ECC_Visibility, Q))
		{
			Z = Hit.ImpactPoint.Z;
			// Under the shelter roof the trace hits the roof: look again from below it.
			if (World->LineTraceSingleByChannel(Hit, FVector(Ground.X, Ground.Y, Z - 30.f), Ground - FVector(0.f, 0.f, 3000.f), ECC_Visibility, Q) && Sp.Loc.X < 0.f)
			{
				Z = Hit.ImpactPoint.Z;
			}
		}
		ShotCamera->SetActorLocationAndRotation(FVector(Ground.X, Ground.Y, Z + Sp.Loc.Z),
			(Range->GetActorRotation().Quaternion() * FRotator(Sp.Pitch, Sp.Yaw, 0.f).Quaternion()).Rotator());
	};

	if (ShotClock == 0.f)
	{
		if (Sub == 0)
		{
			SetTimeOfDay(S.Hours < 0.f ? TimePresets.IsValidIndex(1) ? TimePresets[1] : Hours : S.Hours, 0.f);
			SetWeather(S.Weather, 0.f);
			State.Wetness = State.Look.Rain > 0.f ? 0.9f : 0.f;
			if (S.Weather == EHoldoverWeatherKind::Storm) { NextStrike = 4.f; }
			ForcedStrikeKm = -1.f;
			Place(0);
		}
		else if (Sub < Spots)
		{
			Place(Sub);
		}
		else
		{
			Place(0);
			if (Mode >= 2 && S.Record > 0.f)
			{
				FApp::SetUnfocusedVolumeMultiplier(1.f); // the engine mutes a game window that is not in front
				if (State.Look.LightningPerMinute > 0.01f)
				{
					NextStrike = 3.f;       // one strike about a kilometre off early in the recording, to hear the thunder
					ForcedStrikeKm = 1.f;
				}
				UAudioMixerBlueprintLibrary::StartRecordingOutput(this, S.Record);
				bRecording = true;
				if (Scene == 0 && Ambience)
				{
					Ambience->ScheduleTestShots(12.f); // hear the forest fall quiet after a few shots
				}
			}
		}
	}
	ShotClock += DeltaSeconds;

	if (Sub < Spots)
	{
		if (ShotClock >= Settle)
		{
			const FString Name = FString::Printf(TEXT("%s_%s"), S.Name, EnvSpots[Sub].Name);
			const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/env") / (Name + TEXT(".png"));
			FScreenshotRequest::RequestScreenshot(File, false, false);
			UE_LOG(LogHoldoverEnv, Log, TEXT("[Holdover] Env shot %s (%s, %s), %.0f fps"), *File, *TimeName(Hours), *WeatherName(Weather), 1.f / FMath::Max(DeltaSeconds, 0.001f));
			ShotClock = 0.f;
			++ShotStep;
		}
	}
	else
	{
		const float Len = (Mode >= 2) ? S.Record : 0.f;
		if (ShotClock >= Len + 0.5f)
		{
			if (bRecording)
			{
				const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/env"));
				UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile, S.Name, Dir);
				bRecording = false;
				UE_LOG(LogHoldoverEnv, Log, TEXT("[Holdover] Env sound %s/%s.wav"), *Dir, S.Name);
			}
			ShotClock = 0.f;
			++ShotStep;
			if (ShotStep / PerScene >= Shots)
			{
				Finish();
			}
		}
	}
}
