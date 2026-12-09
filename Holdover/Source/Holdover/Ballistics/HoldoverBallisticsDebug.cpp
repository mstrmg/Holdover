// Console commands for checking and tuning the ballistics (type them in the game console, ` key):
//   holdover.BallisticsTable          drop, wind drift, speed, energy and time of flight for every gun at 5-300 m, in today's air
//   holdover.Wind <m/s> [from deg] [gustiness 0-1]   set the wind (e.g. holdover.Wind 4 270 0.5)
//   holdover.Air <temp C> [humidity %] [sea-level hPa] set the air (e.g. holdover.Air 35 30 1005)
//   holdover.DebugWind 1              draw the wind along the lane (arrows: length = speed, red = gust, blue = lull)

#include "Ballistics/HoldoverAmmo.h"
#include "Ballistics/HoldoverAtmosphere.h"
#include "Ballistics/HoldoverBallisticsMath.h"
#include "Ballistics/HoldoverBallisticsSubsystem.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Holdover.h"
#include "Weapons/HoldoverGunData.h"

namespace HBM = HoldoverBallisticsMath;

namespace
{

	struct FGunRow
	{
		const TCHAR* Name;
		void (*Apply)(UHoldoverGunData*);
		float SightHeightCm; // sight line above the bore, from the models (docs/weapons)
	};

	void PrintLine(const FString& Line)
	{
		UE_LOG(LogHoldover, Display, TEXT("%s"), *Line);
	}

	void BallisticsTable(UWorld* World)
	{
		UHoldoverAtmosphereSubsystem* Atmos = World ? World->GetSubsystem<UHoldoverAtmosphereSubsystem>() : nullptr;
		const FHoldoverWeather W = Atmos ? Atmos->GetWeather() : FHoldoverWeather();
		const double Rho = Atmos ? Atmos->GetAirDensity() : 1.18;
		const double Sound = Atmos ? Atmos->GetSpeedOfSound() : 346.0;
		const double Pressure = Atmos ? Atmos->GetStationPressurePa() : 98400.0;
		const double CrossWind = 2.0; // m/s full-value crosswind from the left, for the drift column

		PrintLine(FString::Printf(TEXT("Ballistics table: %.0f C, %.0f%% humidity, %.0f hPa station, air %.3f kg/m3, sound %.0f m/s. ")
			TEXT("Drop is below the line of sight; drift is for a steady 2 m/s wind from the left plus spin drift."),
			W.TemperatureC, W.HumidityPct, Pressure / 100.0, Rho, Sound));

		static const FGunRow Guns[] = {
			{ TEXT("M9"),   &UHoldoverGunData::ApplyPresetM9,   1.2f },
			{ TEXT("1911"), &UHoldoverGunData::ApplyPreset1911, 1.3f },
			{ TEXT("AK"),   &UHoldoverGunData::ApplyPresetAK,   5.5f },
			{ TEXT("FAL"),  &UHoldoverGunData::ApplyPresetFAL,  6.0f },
			{ TEXT("AR"),   &UHoldoverGunData::ApplyPresetAR,   6.6f },
			{ TEXT("M16"),  &UHoldoverGunData::ApplyPresetM16,  5.6f },
		};
		static const double Ranges[] = { 5, 10, 25, 50, 75, 100, 150, 200, 300 };

		UHoldoverGunData* D = NewObject<UHoldoverGunData>();
		for (const FGunRow& G : Guns)
		{
			G.Apply(D);
			const FHoldoverBulletSpec& S = D->Bullet;
			const double Mv = S.GetMuzzleVelocity(D->BarrelLengthInches, W.TemperatureC);
			const double Sg = HBM::MillerStability(S.GetMassGrains(), S.DiameterMm / 25.4, S.BulletLengthMm / 25.4, D->TwistInches,
				Mv * HBM::FpsPerMps, W.TemperatureC, Pressure);
			const double Elev = UHoldoverBallisticsSubsystem::ComputeZeroAngle(S, D->BarrelLengthInches, G.SightHeightCm, -980.f);

			HBM::FFlight F;
			F.Model = S.DragModel == EHoldoverDragModel::G7 ? HBM::EDragModel::G7 : HBM::EDragModel::G1;
			F.BcKgM2 = S.BallisticCoefficient * HBM::KgM2PerLbIn2;
			F.AirDensity = Rho;
			F.SoundSpeed = Sound;

			PrintLine(FString::Printf(TEXT("%s - %s, %.1f in barrel 1:%.1f %s, %.0f m/s (%.0f fps), %.0f J, Sg %.2f, zero %.0f m"),
				G.Name, *S.DisplayName.ToString(), D->BarrelLengthInches, D->TwistInches, D->bRightHandTwist ? TEXT("RH") : TEXT("LH"),
				Mv, Mv * HBM::FpsPerMps, 0.5 * S.GetMassKg() * Mv * Mv, Sg, S.ZeroDistanceMeters));
			PrintLine(TEXT("     m    drop cm    MOA    drift cm   m/s     J      s"));
			for (const double R : Ranges)
			{
				const HBM::FTrajectoryPoint P = HBM::FlyTo(F, Mv, Elev, R, HBM::Vec3(0.0, CrossWind, 0.0), D->bRightHandTwist ? Sg : -Sg, 1.0 / 2000.0);
				const double Drop = (P.Height - G.SightHeightCm / 100.0) * 100.0;
				const double Moa = Drop / 100.0 / R / (HBM::Pi / 10800.0);
				PrintLine(FString::Printf(TEXT("  %4.0f  %8.1f  %6.1f  %8.1f  %5.0f  %5.0f  %5.3f"),
					R, Drop, Moa, P.Drift * 100.0, P.Speed, 0.5 * S.GetMassKg() * P.Speed * P.Speed, P.Time));
			}
		}
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Green, TEXT("Ballistics table written to the log (Saved/Logs/Holdover.log)"));
		}
	}

	FAutoConsoleCommandWithWorld CmdTable(
		TEXT("holdover.BallisticsTable"),
		TEXT("Print drop, drift, speed, energy and time of flight for every gun in today's air."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&BallisticsTable));

	FAutoConsoleCommandWithWorldAndArgs CmdWind(
		TEXT("holdover.Wind"),
		TEXT("holdover.Wind <m/s> [from deg, 0 = north] [gustiness 0-1]: hold a test wind (the weather system stops changing it). holdover.Wind off: give the weather back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHoldoverAtmosphereSubsystem* Atmos = World ? World->GetSubsystem<UHoldoverAtmosphereSubsystem>() : nullptr;
			if (!Atmos || Args.Num() < 1)
			{
				return;
			}
			if (Args[0].Equals(TEXT("off"), ESearchCase::IgnoreCase))
			{
				Atmos->ClearWeatherOverride(3.f);
				return;
			}
			FHoldoverWeather W = Atmos->GetWeather();
			W.WindSpeed = FMath::Max(0.f, FCString::Atof(*Args[0]));
			if (Args.Num() > 1) { W.WindFromDeg = FCString::Atof(*Args[1]); }
			if (Args.Num() > 2) { W.Gustiness = FMath::Clamp(FCString::Atof(*Args[2]), 0.f, 1.f); }
			Atmos->SetWeatherOverride(W, 3.f);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdAir(
		TEXT("holdover.Air"),
		TEXT("holdover.Air <temp C> [humidity %] [sea-level hPa]: hold a test air (the weather system stops changing it). holdover.Air off: give the weather back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHoldoverAtmosphereSubsystem* Atmos = World ? World->GetSubsystem<UHoldoverAtmosphereSubsystem>() : nullptr;
			if (!Atmos || Args.Num() < 1)
			{
				return;
			}
			if (Args[0].Equals(TEXT("off"), ESearchCase::IgnoreCase))
			{
				Atmos->ClearWeatherOverride(0.f);
				return;
			}
			FHoldoverWeather W = Atmos->GetWeather();
			W.TemperatureC = FCString::Atof(*Args[0]);
			if (Args.Num() > 1) { W.HumidityPct = FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 100.f); }
			if (Args.Num() > 2) { W.SeaLevelPressureHPa = FCString::Atof(*Args[2]); }
			Atmos->SetWeatherOverride(W, 0.f);
		}));
}

namespace HoldoverDebug
{
	TAutoConsoleVariable<int32> CVarDebugWind(
		TEXT("holdover.DebugWind"), 0,
		TEXT("1: draw the wind along the lane (arrow length = speed, red = gust, blue = lull)."));
}

/** Called from the atmosphere's tick: draws a field of wind arrows in front of the player. */
void HoldoverDrawWindDebug(UWorld* World, const UHoldoverAtmosphereSubsystem& Atmos)
{
	if (!World || HoldoverDebug::CVarDebugWind.GetValueOnGameThread() == 0)
	{
		return;
	}
	for (int32 Xm = 5; Xm <= 150; Xm += 10)
	{
		for (int32 Ym = -10; Ym <= 10; Ym += 5)
		{
			const FVector Base(Xm * 100.f, Ym * 100.f, Atmos.GetGroundZAt(Xm * 100.f, Ym * 100.f) + 150.f);
			const FVector Wind = Atmos.GetWindAt(Base);
			const float Gust = Atmos.GetGustStrengthAt(Base);
			const FColor C = FLinearColor::LerpUsingHSV(FLinearColor(0.1f, 0.3f, 1.f), FLinearColor(1.f, 0.15f, 0.1f), Gust).ToFColor(true);
			DrawDebugDirectionalArrow(World, Base, Base + Wind * 0.5f, 25.f, C, false, -1.f, 0, 2.f);
		}
	}
}
