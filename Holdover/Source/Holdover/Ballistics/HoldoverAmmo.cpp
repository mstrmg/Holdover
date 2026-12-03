#include "Ballistics/HoldoverAmmo.h"

#include "Holdover.h"

namespace
{
	constexpr float GrainGrams = 0.06479891f; // grams
	constexpr float InchMm = 25.4f;        // millimetres

	FHoldoverBulletSpec MakeLoad(const TCHAR* Id, const TCHAR* Name, const TCHAR* Caliber, EHoldoverBulletType Type,
		float Grains, float DiameterIn, float LengthIn, EHoldoverDragModel Model, float BC,
		float MuzzleMps, float RefBarrelIn, float MpsPerInch, float SD, float TempSens, float PowderGr, float AccuracyMOA)
	{
		FHoldoverBulletSpec S;
		S.LoadId = Id;
		S.DisplayName = FText::FromString(Name);
		S.Caliber = Caliber;
		S.BulletType = Type;
		S.MassGrams = Grains * GrainGrams;
		S.DiameterMm = DiameterIn * InchMm;
		S.BulletLengthMm = LengthIn * InchMm;
		S.DragModel = Model;
		S.BallisticCoefficient = BC;
		S.MuzzleVelocity = MuzzleMps;
		S.ReferenceBarrelInches = RefBarrelIn;
		S.VelocityPerInch = MpsPerInch;
		S.MuzzleVelocitySD = SD;
		S.TempSensitivity = TempSens;
		S.ReferenceTempC = 21.f;
		S.PowderChargeGrains = PowderGr;
		S.AccuracyMOA = AccuracyMOA;
		S.MaxFlightTime = 6.f;
		return S;
	}

	TArray<FHoldoverBulletSpec> BuildLibrary()
	{
		using T = EHoldoverBulletType;
		using M = EHoldoverDragModel;
		TArray<FHoldoverBulletSpec> L;
		//          id                    name                              caliber     type             gr     dia    len    drag  BC      MV m/s  ref in  m/s/in  SD   temp  powder  ammo MOA

		// 9x19 mm: pistol bullets are blunt, flat-based: G1. Speed gain per inch is small in short barrels.
		L.Add(MakeLoad(TEXT("9x19_115_FMJ"),     TEXT("9 mm 115 gr FMJ"),          TEXT("9x19"),    T::FMJ,          115.f, 0.355f, 0.580f, M::G1, 0.125f, 350.f,  4.0f,  7.0f,  5.f, 0.25f,  5.8f, 2.5f));
		L.Add(MakeLoad(TEXT("9x19_124_FMJ"),     TEXT("9 mm 124 gr FMJ (NATO)"),   TEXT("9x19"),    T::FMJ,          124.f, 0.355f, 0.610f, M::G1, 0.150f, 360.f,  4.9f,  6.5f,  5.f, 0.25f,  5.5f, 2.5f));
		L.Add(MakeLoad(TEXT("9x19_147_JHP"),     TEXT("9 mm 147 gr hollow point (subsonic)"), TEXT("9x19"), T::HollowPoint, 147.f, 0.355f, 0.670f, M::G1, 0.165f, 300.f, 4.0f, 5.0f, 4.f, 0.20f, 3.6f, 2.0f));

		// .45 ACP: slow and heavy, subsonic.
		L.Add(MakeLoad(TEXT("45ACP_230_FMJ"),    TEXT(".45 230 gr FMJ (ball)"),    TEXT(".45ACP"),  T::FMJ,          230.f, 0.452f, 0.675f, M::G1, 0.170f, 255.f,  5.0f,  4.5f,  6.f, 0.20f,  5.0f, 2.5f));
		L.Add(MakeLoad(TEXT("45ACP_185_JHP"),    TEXT(".45 185 gr hollow point"),  TEXT(".45ACP"),  T::HollowPoint,  185.f, 0.452f, 0.540f, M::G1, 0.142f, 300.f,  5.0f,  5.5f,  6.f, 0.25f,  7.0f, 2.5f));

		// 5.56x45 mm: long boat-tail bullets, G7. About 8-9 m/s per inch of barrel.
		L.Add(MakeLoad(TEXT("556x45_55_FMJBT"),  TEXT("5.56 55 gr FMJ boat tail (M193 type)"), TEXT("5.56x45"), T::FMJ, 55.f, 0.224f, 0.750f, M::G7, 0.121f, 990.f, 20.f, 8.5f, 9.f, 0.60f, 26.0f, 2.0f));
		L.Add(MakeLoad(TEXT("556x45_62_M855"),   TEXT("5.56 62 gr steel core (M855 type)"),   TEXT("5.56x45"), T::SteelCore, 62.f, 0.224f, 0.906f, M::G7, 0.151f, 945.f, 20.f, 8.0f, 10.f, 0.60f, 26.0f, 2.5f));
		L.Add(MakeLoad(TEXT("556x45_77_OTM"),    TEXT("5.56 77 gr match"),                    TEXT("5.56x45"), T::OpenTipMatch, 77.f, 0.224f, 0.995f, M::G7, 0.186f, 838.f, 18.f, 7.0f, 5.f, 0.45f, 24.0f, 0.9f));

		// 7.62x39 mm: short, steel-cased surplus; wide velocity spread.
		L.Add(MakeLoad(TEXT("762x39_123_FMJ"),   TEXT("7.62x39 123 gr FMJ (M43 type)"), TEXT("7.62x39"), T::FMJ,     123.f, 0.311f, 1.045f, M::G7, 0.138f, 715.f, 16.3f, 4.5f, 12.f, 0.55f, 24.7f, 3.0f));
		L.Add(MakeLoad(TEXT("762x39_154_SP"),    TEXT("7.62x39 154 gr soft point"),     TEXT("7.62x39"), T::SoftPoint, 154.f, 0.311f, 1.020f, M::G1, 0.290f, 625.f, 16.3f, 4.0f, 9.f, 0.45f, 22.5f, 2.5f));

		// 7.62x51 mm.
		L.Add(MakeLoad(TEXT("762x51_147_FMJBT"), TEXT("7.62x51 147 gr FMJ boat tail (M80 type)"), TEXT("7.62x51"), T::FMJ, 147.f, 0.308f, 1.130f, M::G7, 0.200f, 838.f, 22.f, 6.4f, 10.f, 0.55f, 46.0f, 2.5f));
		L.Add(MakeLoad(TEXT("762x51_175_OTM"),   TEXT("7.62x51 175 gr match (M118LR type)"),      TEXT("7.62x51"), T::OpenTipMatch, 175.f, 0.308f, 1.240f, M::G7, 0.243f, 786.f, 22.f, 6.0f, 5.f, 0.40f, 42.0f, 0.9f));
		L.Add(MakeLoad(TEXT("762x51_168_OTM"),   TEXT("7.62x51 168 gr match"),                    TEXT("7.62x51"), T::OpenTipMatch, 168.f, 0.308f, 1.215f, M::G7, 0.218f, 808.f, 22.f, 6.0f, 5.f, 0.40f, 43.0f, 0.8f));
		return L;
	}
}

const TArray<FHoldoverBulletSpec>& HoldoverAmmo::AllLoads()
{
	static const TArray<FHoldoverBulletSpec> Library = BuildLibrary();
	return Library;
}

const FHoldoverBulletSpec* HoldoverAmmo::FindLoad(FName LoadId)
{
	for (const FHoldoverBulletSpec& S : AllLoads())
	{
		if (S.LoadId == LoadId)
		{
			return &S;
		}
	}
	return nullptr;
}

FHoldoverBulletSpec HoldoverAmmo::GetLoad(FName LoadId)
{
	if (const FHoldoverBulletSpec* S = FindLoad(LoadId))
	{
		return *S;
	}
	UE_LOG(LogHoldover, Warning, TEXT("Ammo library has no load '%s'"), *LoadId.ToString());
	return FHoldoverBulletSpec();
}

TArray<FName> HoldoverAmmo::LoadsForCaliber(FName Caliber)
{
	TArray<FName> Out;
	for (const FHoldoverBulletSpec& S : AllLoads())
	{
		if (S.Caliber == Caliber)
		{
			Out.Add(S.LoadId);
		}
	}
	return Out;
}
