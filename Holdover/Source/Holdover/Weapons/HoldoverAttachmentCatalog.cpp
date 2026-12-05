#include "Weapons/HoldoverAttachmentCatalog.h"

#include "Engine/StaticMesh.h"
#include "Misc/ConfigCacheIni.h"

#define LOCTEXT_NAMESPACE "HoldoverAttachments"

namespace
{
	// Blender millimetres to Unreal centimetres.
	constexpr float MM = 0.1f;

	TArray<FHoldoverOpticDef> BuildOptics()
	{
		TArray<FHoldoverOpticDef> L;
		{
			FHoldoverOpticDef O;
			O.Id = TEXT("Opt_MiniDot");
			O.Name = LOCTEXT("MiniDot", "Pistol red dot");
			O.Description = LOCTEXT("MiniDotBody",
				"A small open-window red dot on a steel plate screwed to the slide. The plate wraps around the rear sight, so the iron "
				"sights still show low in the window as a backup.\n\nThe 3 MOA dot (about 2 cm across at 25 m) is focused at infinity: "
				"it stays on the target even when your eye is a little off centre. Look at the target, put the dot on it, press.\n\n"
				"It rides on the slide, so it flies back with every shot and the dot streaks up and comes back down. Zeroed at 25 m. 45 g.");
			O.Mesh = TEXT("SM_Opt_MiniDot");
			O.Kind = EHoldoverOpticKind::RedDot;
			O.bForPistols = true;
			O.AxisHeight = 16.6f * MM;
			O.EyeEnd = -22.7f * MM;
			O.FrontEnd = 22.7f * MM;
			O.ClampLength = 45.4f * MM;
			O.DotMOA = 3.f;
			O.OcularX = 2.0f * MM;
			O.OcularRadius = 8.0f * MM;
			O.ObjectiveX = 2.0f * MM;
			O.ObjectiveRadius = 8.0f * MM;
			O.ZeroMeters = 25.f;
			O.WeightGrams = 45.f;
			L.Add(O);
		}
		{
			FHoldoverOpticDef O;
			O.Id = TEXT("Opt_TubeDot");
			O.Name = LOCTEXT("TubeDot", "Tube red dot");
			O.Description = LOCTEXT("TubeDotBody",
				"A 30 mm tube red dot on a one-piece mount, with flip-up lens caps (open) and an adjustment turret on top and on the side.\n\n"
				"1x, no eye relief: shoot with both eyes open and the dot floats on the target. 2 MOA dot (about 3 cm at 50 m), "
				"fine enough for small steel, quick up close. Zeroed at 50 m.\n\n"
				"It sits higher than the iron sights, so the bullet starts further below your line of sight: aim a little high on very "
				"close targets. 215 g with the mount.");
			O.Mesh = TEXT("SM_Opt_TubeDot");
			O.Kind = EHoldoverOpticKind::RedDot;
			O.AxisHeight = 39.f * MM;
			O.EyeEnd = -66.f * MM;
			O.FrontEnd = 66.f * MM;
			O.ClampLength = 38.f * MM;
			O.DotMOA = 2.f;
			O.OcularX = -58.f * MM;
			O.OcularRadius = 12.2f * MM;
			O.ObjectiveX = 58.f * MM;
			O.ObjectiveRadius = 12.2f * MM;
			O.ZeroMeters = 50.f;
			O.WeightGrams = 215.f;
			L.Add(O);
		}
		{
			FHoldoverOpticDef O;
			O.Id = TEXT("Opt_Prism4x");
			O.Name = LOCTEXT("Prism4x", "4x prism sight");
			O.Description = LOCTEXT("Prism4xBody",
				"A compact fixed 4x prism sight. Everything through it is four times bigger, a 7 degree slice of the world.\n\n"
				"The reticle is etched in the glass, so it is there even in the dark: a lit red centre dot inside a horseshoe ring for "
				"quick shots, and hash marks below for longer distances. Zeroed at 100 m.\n\n"
				"It wants your eye 6.5 cm behind the rear lens and close to its axis: the gun sits a little nearer your face, and if "
				"your eye drifts off centre a black shadow creeps in from the edge until the picture is gone. 400 g.");
			O.Mesh = TEXT("SM_Opt_Prism4x");
			O.Kind = EHoldoverOpticKind::Prism;
			O.AxisHeight = 33.f * MM;
			O.EyeEnd = -74.5f * MM;
			O.FrontEnd = 74.f * MM;
			O.ClampLength = 52.f * MM;
			O.ClampCenter = -7.f * MM;
			O.EyeRelief = 65.f * MM;
			O.Magnification = 4.f;
			O.TrueFovDeg = 7.f;
			O.ExitPupil = 8.f * MM;
			O.OcularX = -69.7f * MM;
			O.OcularRadius = 13.3f * MM;
			O.ObjectiveX = 66.3f * MM;
			O.ObjectiveRadius = 17.7f * MM;
			O.ZeroMeters = 100.f;
			O.WeightGrams = 400.f;
			L.Add(O);
		}
		return L;
	}

	TArray<FHoldoverMountDef> BuildMounts()
	{
		TArray<FHoldoverMountDef> L;
		auto Plate = [&L](const TCHAR* Gun, const TCHAR* Mesh, float Top, float X)
		{
			FHoldoverMountDef M;
			M.GunId = Gun;
			M.Mesh = Mesh;
			M.Bone = TEXT("Slide");
			M.bPlate = true;
			M.Top = Top * MM;
			M.PlateX = X * MM;
			M.WeightGrams = 30.f;
			L.Add(M);
		};
		auto Rail = [&L](const TCHAR* Gun, const TCHAR* Mesh, float X0, float X1, float Top, float EyeX, float Grams)
		{
			FHoldoverMountDef M;
			M.GunId = Gun;
			M.Mesh = Mesh;
			M.Bone = TEXT("Root");
			M.RailX0 = X0 * MM;
			M.RailX1 = X1 * MM;
			M.Top = Top * MM;
			M.EyeX = EyeX * MM;
			M.WeightGrams = Grams;
			L.Add(M);
		};
		Plate(TEXT("Pistol_M9"), TEXT("SM_Mount_M9"), 14.0f, 32.f);
		Plate(TEXT("Pistol_1911"), TEXT("SM_Mount_1911"), 16.4f, 29.f);
		// Eye positions: where the eye is in each gun's aimed hold pose (measured from the hold poses, mm).
		Rail(TEXT("Rifle_M16"), TEXT("SM_Mount_M16"), -150.f, 6.f, 74.0f, -299.7f, 140.f);   // rail on the carry handle
		Rail(TEXT("Rifle_AK"), TEXT("SM_Mount_AK"), -150.f, -36.f, 56.4f, -297.9f, 260.f);  // side rail mount
		Rail(TEXT("Rifle_FAL"), TEXT("SM_Mount_FAL"), -228.f, -34.f, 38.4f, -379.8f, 180.f); // top cover rail
		// The carbine is a flat-top: its own rail, behind the folding rear sight's clamp (-152..-128) to the front of the upper.
		Rail(TEXT("Carbine_AR"), TEXT(""), -126.f, 18.f, 25.0f, -242.f, 0.f);
		FHoldoverMountDef& AR = L.Last();
		AR.FoldBone = TEXT("RearSight");
		AR.FoldAxis = FVector(0.f, 1.f, 0.f);
		AR.FoldDegrees = 88.f;
		return L;
	}

	TArray<FHoldoverSuppressorDef> BuildSuppressors()
	{
		TArray<FHoldoverSuppressorDef> L;
		{
			FHoldoverSuppressorDef S;
			S.Id = TEXT("Sup_9mm");
			S.Name = LOCTEXT("Sup9", "9 mm pistol suppressor");
			S.Description = LOCTEXT("Sup9Body",
				"A 35 mm wide, 19 cm long can that screws onto a threaded barrel, with a booster (a spring piston) so the pistol still "
				"cycles with the extra weight on the barrel.\n\n"
				"About 30 dB quieter at your ear: still a sharp clap, but no hearing damage from one shot. The slide and the case "
				"hitting the ground are now loud by comparison. With fast (supersonic) ammo the bullet's crack stays: choose the 147 gr "
				"subsonic load for the quietest shot.\n\n"
				"Almost no flash, a puff of gas from the port, a little less muzzle flip from the weight. The first shot after a break "
				"is louder (first round pop). The can is tall: it hides the iron sights, so a red dot helps. 400 g.");
			S.Mesh = TEXT("SM_Sup_9mm");
			S.Caliber = TEXT("9x19");
			S.Length = 192.f * MM;
			S.Radius = 17.5f * MM;
			S.WeightGrams = 400.f;
			S.bBooster = true;
			S.ShotVolume = 0.2f; S.TailVolume = 0.3f; S.MechVolume = 1.f;
			S.FlashScale = 0.05f; S.PopFlashScale = 0.4f; S.PopVolume = 1.6f;
			S.SmokeScale = 0.5f; S.PortSmokeScale = 1.6f;
			S.CycleScale = 0.97f; S.EjectScale = 1.05f;
			S.RecoilScale = 0.88f; S.VelocityScale = 1.005f;
			S.ShiftUpMOA = -1.5f; S.ShiftRightMOA = 0.f; S.ExtraDispersionMOA = 0.5f;
			S.HeatPerShot = 3.5f; S.CoolSeconds = 180.f;
			L.Add(S);
		}
		{
			FHoldoverSuppressorDef S;
			S.Id = TEXT("Sup_45");
			S.Name = LOCTEXT("Sup45", ".45 pistol suppressor");
			S.Description = LOCTEXT("Sup45Body",
				"A 38 mm wide, 20 cm long can with a booster, for the .45. Standard .45 ball is already slower than sound, so there is "
				"no bullet crack at all: with this can the .45 is the quietest gun in the game, a dull thump and the slide's clatter.\n\n"
				"Almost no flash, gas puffs out of the port, a little less muzzle flip. The first shot after a break is louder. It hides "
				"the iron sights, so a red dot helps. 450 g.");
			S.Mesh = TEXT("SM_Sup_45");
			S.Caliber = TEXT(".45ACP");
			S.Length = 203.f * MM;
			S.Radius = 19.f * MM;
			S.WeightGrams = 450.f;
			S.bBooster = true;
			S.ShotVolume = 0.17f; S.TailVolume = 0.25f; S.MechVolume = 1.f;
			S.FlashScale = 0.05f; S.PopFlashScale = 0.4f; S.PopVolume = 1.6f;
			S.SmokeScale = 0.5f; S.PortSmokeScale = 1.6f;
			S.CycleScale = 0.97f; S.EjectScale = 1.05f;
			S.RecoilScale = 0.88f; S.VelocityScale = 1.005f;
			S.ShiftUpMOA = -2.f; S.ShiftRightMOA = 0.5f; S.ExtraDispersionMOA = 0.5f;
			S.HeatPerShot = 4.f; S.CoolSeconds = 180.f;
			L.Add(S);
		}
		{
			FHoldoverSuppressorDef S;
			S.Id = TEXT("Sup_556");
			S.Name = LOCTEXT("Sup556", "5.56 rifle suppressor");
			S.Description = LOCTEXT("Sup556Body",
				"A 38 mm wide quick-detach can in tan Cerakote that locks over the flash hider (it reaches 5 cm back over it and adds 15 cm).\n\n"
				"The blast drops by about 30 dB, but the bullet is three times faster than sound: its sharp crack is now most of what you "
				"hear. More gas comes back through the action: the bolt runs faster and harder, the cases fly further, and puffs of gas "
				"come out of the ejection port near your face.\n\n"
				"No flash, a slow puff of smoke from the end, recoil about 20% softer. The point of impact moves about 1 MOA up and "
				"half right. It heats up quickly: a few magazines in a row and it shimmers and steams, a long string makes it glow. 500 g.");
			S.Mesh = TEXT("SM_Sup_556");
			S.Caliber = TEXT("5.56x45");
			S.Length = 150.f * MM;
			S.Radius = 19.f * MM;
			S.WeightGrams = 500.f;
			S.ShotVolume = 0.25f; S.TailVolume = 0.35f; S.MechVolume = 1.2f;
			S.FlashScale = 0.06f; S.PopFlashScale = 0.5f; S.PopVolume = 1.7f;
			S.SmokeScale = 0.6f; S.PortSmokeScale = 2.5f;
			S.CycleScale = 0.85f; S.EjectScale = 1.3f;
			S.RecoilScale = 0.8f; S.VelocityScale = 1.01f;
			S.ShiftUpMOA = 1.f; S.ShiftRightMOA = 0.5f;
			S.HeatPerShot = 7.f; S.CoolSeconds = 300.f;
			L.Add(S);
		}
		{
			FHoldoverSuppressorDef S;
			S.Id = TEXT("Sup_AK");
			S.Name = LOCTEXT("SupAK", "7.62x39 rifle suppressor");
			S.Description = LOCTEXT("SupAKBody",
				"A 44 mm wide, tan can that locks over the slant brake (it reaches 3 cm back over it and adds 17.5 cm).\n\n"
				"About 28 dB quieter; the bullet still cracks. The rifle runs harder: faster cycling, cases thrown further, gas puffing "
				"out around the dust cover. The brake's sideways push is gone, but the can is a better brake: recoil about 15% softer.\n\n"
				"No flash, lazy smoke from the end. The point of impact moves about 1.5 MOA up and 1 MOA left. Heats up fast and glows "
				"after long strings. 600 g.");
			S.Mesh = TEXT("SM_Sup_AK");
			S.Caliber = TEXT("7.62x39");
			S.Length = 175.f * MM;
			S.Radius = 22.f * MM;
			S.WeightGrams = 600.f;
			S.ShotVolume = 0.27f; S.TailVolume = 0.35f; S.MechVolume = 1.15f;
			S.FlashScale = 0.06f; S.PopFlashScale = 0.5f; S.PopVolume = 1.7f;
			S.SmokeScale = 0.7f; S.PortSmokeScale = 3.f;
			S.CycleScale = 0.88f; S.EjectScale = 1.2f;
			S.RecoilScale = 0.85f; S.VelocityScale = 1.01f;
			S.ShiftUpMOA = 1.5f; S.ShiftRightMOA = -1.f;
			S.HeatPerShot = 8.f; S.CoolSeconds = 300.f;
			L.Add(S);
		}
		{
			FHoldoverSuppressorDef S;
			S.Id = TEXT("Sup_FAL");
			S.Name = LOCTEXT("SupFAL", "7.62x51 rifle suppressor");
			S.Description = LOCTEXT("SupFALBody",
				"A 44 mm wide, black can that slides over the long flash hider (8.4 cm back over it, adds 16.5 cm).\n\n"
				"About 27 dB quieter; the big bullet's crack is loud. The FAL's gas system runs harder: the bolt slams back faster, "
				"cases fly further and gas puffs out of the action. Recoil about 20% softer.\n\n"
				"No flash, a puff of smoke. The point of impact moves a little up and right. It takes a lot of heat per shot. 650 g.");
			S.Mesh = TEXT("SM_Sup_FAL");
			S.Caliber = TEXT("7.62x51");
			S.Length = 165.f * MM;
			S.Radius = 22.f * MM;
			S.WeightGrams = 650.f;
			S.ShotVolume = 0.28f; S.TailVolume = 0.38f; S.MechVolume = 1.15f;
			S.FlashScale = 0.06f; S.PopFlashScale = 0.5f; S.PopVolume = 1.7f;
			S.SmokeScale = 0.7f; S.PortSmokeScale = 2.f;
			S.CycleScale = 0.85f; S.EjectScale = 1.25f;
			S.RecoilScale = 0.8f; S.VelocityScale = 1.01f;
			S.ShiftUpMOA = 0.8f; S.ShiftRightMOA = 0.4f;
			S.HeatPerShot = 11.f; S.CoolSeconds = 320.f;
			L.Add(S);
		}
		return L;
	}

	const TCHAR* ConfigSection = TEXT("Holdover.Gunsmith");
}

const TArray<FHoldoverOpticDef>& HoldoverAttachmentCatalog::Optics()
{
	static const TArray<FHoldoverOpticDef> L = BuildOptics();
	return L;
}

const TArray<FHoldoverSuppressorDef>& HoldoverAttachmentCatalog::Suppressors()
{
	static const TArray<FHoldoverSuppressorDef> L = BuildSuppressors();
	return L;
}

static const TArray<FHoldoverMountDef>& Mounts()
{
	static const TArray<FHoldoverMountDef> L = BuildMounts();
	return L;
}

const FHoldoverOpticDef* HoldoverAttachmentCatalog::FindOptic(FName Id)
{
	return Id.IsNone() ? nullptr : Optics().FindByPredicate([Id](const FHoldoverOpticDef& O) { return O.Id == Id; });
}

const FHoldoverSuppressorDef* HoldoverAttachmentCatalog::FindSuppressor(FName Id)
{
	return Id.IsNone() ? nullptr : Suppressors().FindByPredicate([Id](const FHoldoverSuppressorDef& S) { return S.Id == Id; });
}

const FHoldoverMountDef* HoldoverAttachmentCatalog::FindMount(FName GunId)
{
	return Mounts().FindByPredicate([GunId](const FHoldoverMountDef& M) { return M.GunId == GunId; });
}

TArray<FName> HoldoverAttachmentCatalog::OpticsFor(FName GunId, bool bIsPistol)
{
	TArray<FName> Out;
	if (!FindMount(GunId))
	{
		return Out;
	}
	for (const FHoldoverOpticDef& O : Optics())
	{
		if (O.bForPistols == bIsPistol)
		{
			Out.Add(O.Id);
		}
	}
	return Out;
}

TArray<FName> HoldoverAttachmentCatalog::SuppressorsFor(FName GunId, FName Caliber)
{
	TArray<FName> Out;
	for (const FHoldoverSuppressorDef& S : Suppressors())
	{
		if (S.Caliber == Caliber)
		{
			Out.Add(S.Id);
		}
	}
	// One can per rifle: the 7.62x51 can fits the FAL's hider, the 5.56 can the AR's and M16's.
	return Out;
}

FHoldoverGunLoadout HoldoverAttachmentCatalog::LoadSaved(FName GunId)
{
	FHoldoverGunLoadout L;
	if (!GConfig || GunId.IsNone())
	{
		return L;
	}
	FString Value;
	if (GConfig->GetString(ConfigSection, *GunId.ToString(), Value, GGameUserSettingsIni))
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","), false);
		auto Part = [&Parts](int32 i) { return (Parts.IsValidIndex(i) && !Parts[i].IsEmpty() && Parts[i] != TEXT("None")) ? FName(*Parts[i]) : FName(); };
		L.Optic = Part(0);
		L.Muzzle = Part(1);
		L.Ammo = Part(2);
	}
	return L;
}

void HoldoverAttachmentCatalog::Save(FName GunId, const FHoldoverGunLoadout& L)
{
	if (!GConfig || GunId.IsNone())
	{
		return;
	}
	auto S = [](FName N) { return N.IsNone() ? FString() : N.ToString(); };
	GConfig->SetString(ConfigSection, *GunId.ToString(), *FString::Printf(TEXT("%s,%s,%s"), *S(L.Optic), *S(L.Muzzle), *S(L.Ammo)), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

UStaticMesh* HoldoverAttachmentCatalog::LoadMesh(const FString& Name)
{
	if (Name.IsEmpty())
	{
		return nullptr;
	}
	const FString Path = FString::Printf(TEXT("/Game/Attachments/%s.%s"), *Name, *Name);
	return Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
}

#undef LOCTEXT_NAMESPACE
