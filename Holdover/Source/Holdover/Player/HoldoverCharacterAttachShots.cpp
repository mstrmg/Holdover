// holdover.AttachShots: a picture test of every optic and suppressor on every gun.

#include "Player/HoldoverCharacter.h"
#include "Core/HoldoverDebug.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Holdover.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Weapons/HoldoverAttachmentCatalog.h"
#include "Weapons/HoldoverGun.h"
#include "Weapons/HoldoverGunData.h"

namespace
{
	TAutoConsoleVariable<int32> CVarAttachShots(
		TEXT("holdover.AttachShots"), 0,
		TEXT("1 = fit every optic and suppressor to every gun in turn and take pictures (aimed from the eye, side, close"
			" beside, a suppressed shot, a hot can) into Saved/Screenshots/attach, then put the saved loadouts back and quit."
			" 2 = the same without quitting."),
		ECVF_Default);

	void Snap(const FString& Name)
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/attach") / (Name + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		UE_LOG(LogHoldover, Display, TEXT("[AttachShots] %s"), *Name);
	}
}

void AHoldoverCharacter::UpdateAttachShots(float DeltaSeconds)
{
	const int32 Mode = CVarAttachShots.GetValueOnGameThread();
	if (Mode <= 0)
	{
		return;
	}

	// Build the plan once: every optic alone, then the suppressor with iron sights, for every gun.
	if (AttachIndex < 0)
	{
		AttachPlan.Reset();
		AttachSaved.Reset();
		for (int32 Slot = 0; Slot < GetNumGunSlots(); ++Slot)
		{
			UHoldoverGunData* D = GetGunDataForSlot(Slot);
			if (!D)
			{
				continue;
			}
			AttachSaved.Emplace(D->GunId, HoldoverAttachmentCatalog::LoadSaved(D->GunId));
			const FString Gun = D->GunId.ToString();
			AttachPlan.Add({ Slot, NAME_None, NAME_None, Gun + TEXT("_iron") });
			for (const FName O : HoldoverAttachmentCatalog::OpticsFor(D->GunId, D->bIsPistol))
			{
				AttachPlan.Add({ Slot, O, NAME_None, Gun + TEXT("_") + O.ToString() });
			}
			const TArray<FName> Sups = HoldoverAttachmentCatalog::SuppressorsFor(D->GunId, D->Bullet.Caliber);
			if (Sups.Num() > 0)
			{
				AttachPlan.Add({ Slot, NAME_None, Sups[0], Gun + TEXT("_") + Sups[0].ToString() });
			}
		}
		UE_LOG(LogHoldover, Display, TEXT("[AttachShots] %d set-ups to photograph"), AttachPlan.Num());
		AttachIndex = 0;
		AttachPhase = 0;
		AttachTime = 0.f;
	}

	AttachTime += DeltaSeconds;
	if (!AttachPlan.IsValidIndex(AttachIndex))
	{
		// Done: put the player's own choices back.
		for (const TPair<FName, FHoldoverGunLoadout>& S : AttachSaved)
		{
			HoldoverAttachmentCatalog::Save(S.Key, S.Value);
		}
		HoldoverDebug::CVarForceAim->Set(0, ECVF_SetByConsole);
		HoldoverDebug::CVarDebugView->Set(0, ECVF_SetByConsole);
		HoldoverDebug::CVarFlashFreeze->Set(0, ECVF_SetByConsole);
		HoldoverDebug::CVarFlashVariant->Set(-1, ECVF_SetByConsole);
		CVarAttachShots->Set(0, ECVF_SetByConsole);
		UE_LOG(LogHoldover, Display, TEXT("[AttachShots] done"));
		AttachIndex = -1;
		if (Mode == 1)
		{
			if (APlayerController* PC = Cast<APlayerController>(Controller))
			{
				PC->ConsoleCommand(TEXT("quit"));
			}
		}
		return;
	}

	const FAttachShot& S = AttachPlan[AttachIndex];
	const bool bSup = !S.Muzzle.IsNone();
	auto Next = [this](float Wait) { ++AttachPhase; AttachTime = -Wait; };
	if (AttachTime < 0.f)
	{
		return;
	}

	switch (AttachPhase)
	{
	case 0:
	{
		if (CurrentSlot != S.Slot)
		{
			SelectGun(S.Slot);
			if (CurrentSlot != S.Slot)
			{
				AttachTime = -0.5f; // busy with an action: try again shortly
				return;
			}
		}
		FHoldoverGunLoadout L;
		L.Optic = S.Optic;
		L.Muzzle = S.Muzzle;
		if (const UHoldoverGunData* D = GetGunDataForSlot(S.Slot))
		{
			for (const TPair<FName, FHoldoverGunLoadout>& P : AttachSaved)
			{
				if (P.Key == D->GunId)
				{
					L.Ammo = P.Value.Ammo; // keep the ammo, so the magazines are not refilled mid-test
				}
			}
		}
		SetGunLoadout(S.Slot, L);
		if (Controller)
		{
			Controller->SetControlRotation(FRotator::ZeroRotator); // the test range runs down +X
		}
		HoldoverDebug::CVarDebugView->Set(0, ECVF_SetByConsole);
		HoldoverDebug::CVarForceAim->Set(1, ECVF_SetByConsole);
		AttachShotsFired = 0;
		Next(2.5f);
		break;
	}
	case 1: Snap(S.Name + TEXT("_aim")); Next(0.2f); break;
	case 2: HoldoverDebug::CVarDebugView->Set(1, ECVF_SetByConsole); Next(0.4f); break;
	case 3: Snap(S.Name + TEXT("_side")); Next(0.1f); break;
	case 4: HoldoverDebug::CVarDebugView->Set(4, ECVF_SetByConsole); Next(0.3f); break;
	case 5: Snap(S.Name + TEXT("_closeR")); Next(0.1f); break;
	case 6:
		HoldoverDebug::CVarDebugView->Set(0, ECVF_SetByConsole);
		if (!bSup)
		{
			++AttachIndex;
			AttachPhase = 0;
			AttachTime = 0.f;
			break;
		}
		// Suppressed: chamber a round, off safe, then fire with the flash held still for the picture.
		if (Gun)
		{
			for (int32 i = 0; i < 3 && Gun->GetFireMode() != EHoldoverFireMode::Semi; ++i)
			{
				Gun->CycleSelector();
			}
		}
		HoldoverDebug::CVarForceAim->Set(0, ECVF_SetByConsole);
		OnRackPressed();
		Next(0.7f);
		break;
	case 7: OnRackReleased(); Next(1.5f); break;
	case 8:
		HoldoverDebug::CVarForceAim->Set(1, ECVF_SetByConsole);
		Next(2.0f);
		break;
	case 9:
		if (Controller)
		{
			Controller->SetControlRotation(FRotator::ZeroRotator);
		}
		HoldoverDebug::CVarFlashVariant->Set(1, ECVF_SetByConsole);
		HoldoverDebug::CVarFlashFreeze->Set(1, ECVF_SetByConsole);
		OnTriggerPressed();
		Next(0.0f);
		break;
	case 10: Snap(S.Name + TEXT("_fire")); Next(0.05f); break;
	case 11:
		OnTriggerReleased();
		HoldoverDebug::CVarFlashFreeze->Set(0, ECVF_SetByConsole);
		HoldoverDebug::CVarFlashVariant->Set(-1, ECVF_SetByConsole);
		Next(0.6f);
		break;
	case 12: Snap(S.Name + TEXT("_smoke")); Next(0.5f); break;
	case 13:
		// Heat the can: a steady string of shots until 20 or the magazine runs dry.
		if (Gun && Gun->GetChamber() != EHoldoverChamber::Empty && AttachShotsFired < 20)
		{
			if (Controller)
			{
				Controller->SetControlRotation(FRotator::ZeroRotator);
			}
			OnTriggerPressed();
			OnTriggerReleased();
			++AttachShotsFired;
			AttachTime = -0.35f;
			return;
		}
		UE_LOG(LogHoldover, Display, TEXT("[AttachShots] %s: %d more shots to heat the can"), *S.Name, AttachShotsFired);
		Next(1.0f);
		break;
	case 14: Snap(S.Name + TEXT("_hot_aim")); Next(0.1f); break;
	case 15: HoldoverDebug::CVarDebugView->Set(1, ECVF_SetByConsole); Next(0.4f); break;
	case 16: Snap(S.Name + TEXT("_hot_side")); Next(0.1f); break;
	default:
		HoldoverDebug::CVarDebugView->Set(0, ECVF_SetByConsole);
		++AttachIndex;
		AttachPhase = 0;
		AttachTime = 0.f;
		break;
	}
}
