// holdover.TestShots 9: a full play test of every gun, done through the same input functions the keys call.
//
// For each gun (M9, AK, 1911, FAL, AR) it plays a session a careful shooter would: dry trigger on an empty chamber,
// safety on and off, rack, press check, mag check, aimed shots, full auto where the gun has it, a tactical reload,
// racking out a live round, shooting to empty, an empty reload with the slide or bolt release, picking the dropped
// mag up again, locking the slide open by hand and slingshotting it, unloading, walking, jogging, looking around,
// switching guns and back, the three malfunctions and their clearing drills, and the reset key.
//
// After every step the test compares the whole gun against what a real gun would now hold: rounds fired, dry clicks,
// fired cases and live rounds thrown out, rounds in the magazine, every magazine in the pouch, magazines on the
// ground, the chamber, the slide lock, the selector and any malfunction. Anything that differs is a FAIL line.
// It also notes how close the arms came to the eyes and how far a hand drifted off its place on the gun.
//
// Log lines start with [PlayTest]; pictures go to Saved/Screenshots/playtest/<gun>_<nn>_<step>.png and the whole
// report to Saved/PlayTest/report.txt. holdover.PlayTestGun <slot> tests a single gun.

#include "Player/HoldoverCharacter.h"

#include "Animation/HoldoverGunAnimator.h"
#include "Camera/CameraComponent.h"
#include "Core/HoldoverDebug.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Holdover.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Player/HoldoverBodyRig.h"
#include "UnrealClient.h"
#include "Weapons/HoldoverGun.h"
#include "Weapons/HoldoverGunData.h"
#include "Weapons/HoldoverLoosePiece.h"

namespace
{
	TAutoConsoleVariable<int32> CVarPlayTestGun(
		TEXT("holdover.PlayTestGun"), -1,
		TEXT("With holdover.TestShots 9: test only this gun slot (0 = M9, 1 = AK, 2 = 1911, 3 = FAL, 4 = AR). -1 = all five."),
		ECVF_Default);

	const TCHAR* ChamberName(EHoldoverChamber C)
	{
		switch (C)
		{
		case EHoldoverChamber::Live: return TEXT("round");
		case EHoldoverChamber::Spent: return TEXT("fired case");
		case EHoldoverChamber::Dud: return TEXT("dud");
		default: return TEXT("empty");
		}
	}
	const TCHAR* ModeName(EHoldoverFireMode M)
	{
		switch (M)
		{
		case EHoldoverFireMode::Safe: return TEXT("safe");
		case EHoldoverFireMode::Auto: return TEXT("auto");
		default: return TEXT("semi");
		}
	}
	const TCHAR* JamName(EHoldoverMalfunction M)
	{
		switch (M)
		{
		case EHoldoverMalfunction::Stovepipe: return TEXT("stovepipe");
		case EHoldoverMalfunction::DoubleFeed: return TEXT("double feed");
		case EHoldoverMalfunction::Dud: return TEXT("dud");
		default: return TEXT("none");
		}
	}
}

/** What the gun and the shooter's gear should hold now, worked out the way a real gun would behave. */
struct FHoldoverPlayExpect
{
	int32 Fired = 0;          // since the gun's test began
	int32 Dry = 0;
	int32 Cases = 0;
	int32 LiveOut = 0;
	int32 Mag = -1;           // rounds in the magazine in the gun, -1 = no magazine
	TArray<int32> Pouch;      // rounds in each pouch magazine, in the order they come out
	int32 Loose = 0;          // magazines lying on the ground
	EHoldoverChamber Chamber = EHoldoverChamber::Empty;
	bool bLocked = false;
	EHoldoverFireMode Mode = EHoldoverFireMode::Semi;
	EHoldoverMalfunction Jam = EHoldoverMalfunction::None;
	int32 Slot = 0;
};

struct FHoldoverPlayStep
{
	FString Name;
	TFunction<void()> Do;
	/** Extra checks beyond the full comparison; returns "" when fine. May adjust the expectation (e.g. a burst's count). */
	TFunction<FString()> Check;
	float Wait = 0.f;
	bool bWaitIdle = true;
	bool bShot = false;
	bool bCompare = true;
};

struct FHoldoverPlayTest
{
	TArray<int32> Slots;
	int32 SlotIndex = -1;
	TArray<FHoldoverPlayStep> Steps;
	int32 Step = 0;
	int32 Phase = 0;
	float Timer = 0.f;
	float Start = 0.f;

	FHoldoverPlayExpect Exp;
	int32 BaseFired = 0, BaseDry = 0, BaseCases = 0, BaseLive = 0;
	int32 LooseBase = 0;

	float Closest = 1.e6f;
	FName ClosestBone;
	float WorstClosest = 1.e6f;
	FString WorstClosestWhere;

	// Ticked helpers
	FVector2D Walk = FVector2D::ZeroVector;
	bool bRapid = false;      // fire until the gun stops shooting
	int32 RapidShots = 0;
	float RapidTimer = 0.f;
	bool bRapidDown = false;
	bool bRapidExtra = false;

	FVector StandAt = FVector::ZeroVector;
	FRotator LookAt = FRotator::ZeroRotator;
	FVector WalkFrom = FVector::ZeroVector;

	int32 Pass = 0, Fail = 0, Warn = 0;
	TArray<FString> Report;
	TArray<FString> Failures;
	FString Gun;
};

static int32 CountLooseMags(UWorld* World)
{
	int32 N = 0;
	for (TActorIterator<AHoldoverLoosePiece> It(World); It; ++It)
	{
		if (It->Kind == EHoldoverPieceKind::Magazine && !It->IsActorBeingDestroyed())
		{
			++N;
		}
	}
	return N;
}

void AHoldoverCharacter::BuildPlayTest(int32 Slot)
{
	FHoldoverPlayTest& T = *PlayTest;
	T.Steps.Reset();
	T.Step = 0;
	T.Phase = 0;
	// Raw pointers into the test: the steps live inside it, so they never outlive it.
	FHoldoverPlayTest* const TP = PlayTest.Get();
	FHoldoverPlayExpect* const EP = &PlayTest->Exp;

	const UHoldoverGunData* D = LoadGunData(Slot);
	const int32 Cap = D->MagazineCapacity;
	const bool bPistol = D->bIsPistol;
	const bool bHoldOpen = D->bHasSlideStop && D->bLastRoundHoldOpen;
	const bool bStartsSafe = D->bHasSafety && D->bSafetyBlocksAction;

	auto Add = [&T](const FString& Name, TFunction<void()> Do, float Wait = 0.f, bool bIdle = true, bool bShot = false, TFunction<FString()> Check = nullptr)
	{
		FHoldoverPlayStep S;
		S.Name = Name;
		S.Do = MoveTemp(Do);
		S.Wait = Wait;
		S.bWaitIdle = bIdle;
		S.bShot = bShot;
		S.bCompare = bIdle; // mid-move (a key still held, a shot still cycling) the gun is between states
		S.Check = MoveTemp(Check);
		T.Steps.Add(MoveTemp(S));
	};
	auto SetPitch = [this](float Pitch, float YawAdd = 0.f)
	{
		if (Controller && PlayTest)
		{
			Controller->SetControlRotation(FRotator(Pitch, PlayTest->LookAt.Yaw + YawAdd, 0.f));
		}
	};
	auto Aim = [](bool bOn) { HoldoverDebug::CVarForceAim->Set(bOn ? 1 : 0, ECVF_SetByConsole); };
	auto Feed = [EP]()
	{
		// Slide or bolt goes home over a magazine: the top round goes into an empty chamber.
		if (EP->Mag > 0 && EP->Chamber == EHoldoverChamber::Empty)
		{
			--EP->Mag;
			EP->Chamber = EHoldoverChamber::Live;
		}
	};
	// A full rack by hand: whatever is in the chamber comes out, then a round feeds (unless the slide locks open).
	auto Rack = [EP, Feed, bHoldOpen]()
	{
		if (EP->Chamber == EHoldoverChamber::Live || EP->Chamber == EHoldoverChamber::Dud)
		{
			++EP->LiveOut;
		}
		else if (EP->Chamber == EHoldoverChamber::Spent)
		{
			++EP->Cases;
		}
		EP->Chamber = EHoldoverChamber::Empty;
		EP->bLocked = false;
		if (bHoldOpen && EP->Mag == 0)
		{
			EP->bLocked = true; // empty magazine: the follower pushes the stop up
			return;
		}
		Feed();
	};
	auto Shoot = [EP, Feed, bHoldOpen]()
	{
		++EP->Fired;
		++EP->Cases;
		EP->Chamber = EHoldoverChamber::Empty;
		if (bHoldOpen && EP->Mag == 0)
		{
			EP->bLocked = true;
			return;
		}
		Feed();
	};

	// ---------- Start ----------
	Add(TEXT("select the gun"), [this, Slot, SetPitch, Aim]()
	{
		Aim(false);
		HoldoverDebug::CVarDebugView->Set(0, ECVF_SetByConsole);
		Animator->Stop();
		SetActorLocation(PlayTest->StandAt);
		SetPitch(0.f);
		ResetLoadout();
		SelectGun(Slot);
	}, 2.0f, true, true, [this, TP, D, Cap, bStartsSafe, Slot]()
	{
		if (!Gun || CurrentSlot != Slot)
		{
			return FString::Printf(TEXT("could not select slot %d"), Slot);
		}
		FHoldoverPlayExpect& X = TP->Exp;
		X = FHoldoverPlayExpect();
		X.Slot = Slot;
		X.Mag = Cap;
		for (int32 i = 0; i < D->StartingMagazines; ++i)
		{
			X.Pouch.Add(Cap);
		}
		X.Mode = bStartsSafe ? EHoldoverFireMode::Safe : EHoldoverFireMode::Semi;
		TP->BaseFired = Gun->StatFired;
		TP->BaseDry = Gun->StatDryFires;
		TP->BaseCases = Gun->StatCases;
		TP->BaseLive = Gun->StatLiveRounds;
		TP->LooseBase = CountLooseMags(GetWorld());
		return FString();
	});

	// ---------- Empty chamber, safety ----------
	Add(TEXT("aim"), [Aim]() { Aim(true); }, 1.6f, true, true, [this]()
	{
		return AimAlpha > 0.95f ? FString() : FString::Printf(TEXT("the gun did not come up to the eye (aim %.2f)"), AimAlpha);
	});
	Add(TEXT("trigger on an empty chamber"), [this, EP, D]()
	{
		// A double-action pistol clicks; a single-action gun with the hammer down has a dead trigger.
		if (D->bDoubleAction && EP->Mode != EHoldoverFireMode::Safe)
		{
			++EP->Dry;
		}
		OnTriggerPressed();
	}, 0.3f, false);
	Add(TEXT("let go of the trigger"), [this]() { OnTriggerReleased(); }, 0.4f);
	Add(TEXT("lower the gun"), [Aim]() { Aim(false); }, 1.0f);
	if (bStartsSafe)
	{
		// Picture at the moment the handle knocks against the lever.
		Add(TEXT("rack on safe (lever blocks the handle)"), [this]() { OnRackPressed(); }, 0.37f, false, true, [this]()
		{
			return Gun->GetSlidePosition() < 0.05f ? FString() : FString::Printf(TEXT("the bolt moved on safe (%.2f)"), Gun->GetSlidePosition());
		});
		Add(TEXT("let go of the handle"), [this]() { OnRackReleased(); }, 0.3f, true);
		Add(TEXT("selector to auto"), [this, EP]() { EP->Mode = EHoldoverFireMode::Auto; OnSafety(); }, 0.3f, true, true);
		Add(TEXT("selector to semi"), [this, EP]() { EP->Mode = EHoldoverFireMode::Semi; OnSafety(); }, 0.3f);
	}
	else if (D->bHasSafety)
	{
		Add(TEXT("safety on"), [this, EP]() { EP->Mode = EHoldoverFireMode::Safe; OnSafety(); }, 0.3f, true, true);
		Add(TEXT("trigger on safe"), [this]() { OnTriggerPressed(); }, 0.3f, false);
		Add(TEXT("let go of the trigger"), [this]() { OnTriggerReleased(); }, 0.3f);
		Add(TEXT("safety off"), [this, EP]() { EP->Mode = EHoldoverFireMode::Semi; OnSafety(); }, 0.3f);
	}

	// ---------- Load ----------
	Add(TEXT("rack: hold it back"), [this]() { OnRackPressed(); }, 0.8f, false, true, [this, D]()
	{
		if (!Gun->IsRackHeld())
		{
			return FString(TEXT("the slide or bolt is not held back while R is held"));
		}
		if (Gun->GetSlidePosition() < D->EjectFraction)
		{
			return FString::Printf(TEXT("held only %.2f of the way back"), Gun->GetSlidePosition());
		}
		return ActionViewDownDegrees <= (D->bIsPistol ? RackKeepInViewDegrees : RackKeepInViewDegreesRifle) + 4.f ? FString()
			: FString::Printf(TEXT("the slide or bolt is %.0f degrees below the middle of the view, out of sight"), ActionViewDownDegrees);
	});
	Add(TEXT("rack: let it go"), [this, Rack]() { Rack(); OnRackReleased(); }, 0.4f, true, true, [this]()
	{
		return Gun->IsHammerCocked() ? FString() : FString(TEXT("hammer not cocked after a rack"));
	});
	Add(TEXT("press check: hold"), [this]() { OnPressCheckPressed(); }, 1.2f, false, true);
	Add(TEXT("press check: let go"), [this]() { OnPressCheckReleased(); }, 0.4f, true, false, [this]()
	{
		return Gun->IsInBattery() ? FString() : FString::Printf(TEXT("slide not back in battery after the press check (%.2f)"), Gun->GetSlidePosition());
	});
	Add(TEXT("mag check: hold"), [this]() { OnMagCheckPressed(); }, 1.4f, false, true);
	Add(TEXT("mag check: let go"), [this]() { OnMagCheckReleased(); }, 0.4f, true, false, [this]()
	{
		return Animator->bHandHasMag ? FString(TEXT("the magazine is still in the hand")) : FString();
	});

	// ---------- Shooting ----------
	Add(TEXT("aim"), [Aim]() { Aim(true); }, 1.3f);
	for (int32 i = 0; i < 3; ++i)
	{
		Add(FString::Printf(TEXT("shot %d"), i + 1), [this, Shoot, i]()
		{
			Shoot();
			if (i == 0)
			{
				// The flash lasts 16-50 ms: the gun takes this picture in the very frame the shot goes off (a double-action
				// pull fires well after the press, so a picture at the press missed it). A full flash, not a faint one.
				HoldoverDebug::CVarFlashVariant->Set(1, ECVF_SetByConsole);
				HoldoverDebug::PendingFirePicture() = FPaths::ProjectSavedDir() / TEXT("Screenshots/playtest") /
					FString::Printf(TEXT("%s_%02d_shot_1_flash_frame.png"), *PlayTest->Gun, PlayTest->Step);
			}
			OnTriggerPressed();
		}, 0.05f, false, i == 0);
		Add(FString::Printf(TEXT("shot %d: trigger reset"), i + 1), [this]()
		{
			HoldoverDebug::CVarFlashVariant->Set(-1, ECVF_SetByConsole);
			HoldoverDebug::PendingFirePicture().Reset();
			OnTriggerReleased();
		}, 0.5f, true, i == 0);
	}
	if (D->bHasFullAuto)
	{
		Add(TEXT("selector to safe"), [this, EP]() { EP->Mode = EHoldoverFireMode::Safe; OnSafety(); }, 0.3f);
		Add(TEXT("selector to auto"), [this, EP]() { EP->Mode = EHoldoverFireMode::Auto; OnSafety(); }, 0.3f);
		Add(TEXT("full-auto burst (trigger held 0.5 s)"), [this]() { OnTriggerPressed(); }, 0.5f, false, true, nullptr);
		T.Steps.Last().bCompare = false;
		Add(TEXT("burst: let go"), [this]() { OnTriggerReleased(); }, 0.6f, true, true, [this, TP, D]()
		{
			// Work out how many the burst fired and carry the expectation forward.
			FHoldoverPlayExpect& X = TP->Exp;
			const int32 N = (Gun->StatFired - TP->BaseFired) - X.Fired;
			const float Rpm = D->GetAutoInterval() > 0.f ? 60.f / D->GetAutoInterval() : 0.f;
			const int32 Want = FMath::RoundToInt(0.5f * Rpm / 60.f);
			for (int32 i = 0; i < N; ++i)
			{
				++X.Fired; ++X.Cases; X.Chamber = EHoldoverChamber::Empty;
				if (X.Mag > 0) { --X.Mag; X.Chamber = EHoldoverChamber::Live; }
			}
			if (N < FMath::Max(Want - 2, 2) || N > Want + 2)
			{
				return FString::Printf(TEXT("burst fired %d rounds in 0.5 s, expected about %d (%.0f rpm)"), N, Want, Rpm);
			}
			return FString();
		});
		Add(TEXT("selector to semi"), [this, EP]() { EP->Mode = EHoldoverFireMode::Semi; OnSafety(); }, 0.3f);
	}
	Add(TEXT("lower the gun"), [Aim]() { Aim(false); }, 0.8f);

	// ---------- Tactical reload ----------
	Add(TEXT("tactical reload: mag to pouch (G)"), [this, EP]() { EP->Pouch.Add(EP->Mag); EP->Mag = -1; OnMagStow(); }, 0.3f, true, true);
	Add(TEXT("tactical reload: fresh mag in (E)"), [this, EP]() { if (EP->Pouch.Num()) { EP->Mag = EP->Pouch[0]; EP->Pouch.RemoveAt(0); } OnMagInsert(); }, 0.6f, true, true);
	Add(TEXT("rack out the chambered round"), [this, Rack]() { Rack(); OnRackPressed(); }, 0.15f, false);
	Add(TEXT("rack: let go"), [this]() { OnRackReleased(); }, 0.6f, true, true);

	// ---------- Shoot it empty ----------
	Add(TEXT("aim"), [Aim]() { Aim(true); }, 1.2f);
	Add(TEXT("shoot until it stops"), [this]()
	{
		PlayTest->bRapid = true;
		PlayTest->RapidShots = 0;
		PlayTest->RapidTimer = 0.f;
		PlayTest->bRapidDown = false;
		PlayTest->bRapidExtra = false;
	}, 0.5f, true, true, [this, TP, Shoot, bHoldOpen]()
	{
		FHoldoverPlayExpect& X = TP->Exp;
		const int32 Rounds = X.Mag + (X.Chamber == EHoldoverChamber::Live ? 1 : 0);
		for (int32 i = 0; i < Rounds; ++i)
		{
			Shoot();
		}
		// One more pull after the last round. Locked open: nothing happens. A bolt that closed on an empty chamber
		// left the hammer cocked: it clicks.
		if (!bHoldOpen && X.Mode != EHoldoverFireMode::Safe)
		{
			++X.Dry;
		}
		return TP->RapidShots == Rounds + 1 ? FString()
			: FString::Printf(TEXT("%d trigger pulls for %d rounds (one extra expected)"), TP->RapidShots, Rounds);
	});
	Add(TEXT("lower the gun"), [Aim]() { Aim(false); }, 0.8f);

	// ---------- Empty reload ----------
	Add(TEXT("drop the empty mag (Q)"), [this, EP]() { EP->Mag = -1; ++EP->Loose; OnMagDrop(); }, 0.8f, true, true);
	Add(TEXT("look down at it"), [this, SetPitch]()
	{
		// Look at the mag where it landed, as a player would (it bounces a little differently every time).
		SetPitch(-78.f);
		AHoldoverLoosePiece* Mag = nullptr;
		float Near = TNumericLimits<float>::Max();
		for (TActorIterator<AHoldoverLoosePiece> It(GetWorld()); It; ++It)
		{
			const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->Kind == EHoldoverPieceKind::Magazine && !It->IsActorBeingDestroyed() && D < Near)
			{
				Near = D;
				Mag = *It;
			}
		}
		if (Mag && Controller)
		{
			const FVector At = Mag->GetMesh() ? Mag->GetMesh()->Bounds.Origin : Mag->GetActorLocation();
			// A mag between the feet is under the eyes' lowest look and behind the legs: step back from it, as a player would.
			const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
			const float Ahead = FVector::DotProduct(FVector(At - GetActorLocation()), Fwd);
			if (Ahead < 45.f)
			{
				SetActorLocation(GetActorLocation() - Fwd * (45.f - Ahead));
			}
			Controller->SetControlRotation((At - Camera->GetComponentLocation()).Rotation());
		}
	}, 0.8f, true, true);
	Add(TEXT("look right at it"), [this]()
	{
		// The eyes move with the head as it tips down, so the first aim lands a few degrees off: aim again from there.
		AHoldoverLoosePiece* Mag = nullptr;
		float Near = TNumericLimits<float>::Max();
		for (TActorIterator<AHoldoverLoosePiece> It(GetWorld()); It; ++It)
		{
			const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->Kind == EHoldoverPieceKind::Magazine && !It->IsActorBeingDestroyed() && D < Near)
			{
				Near = D;
				Mag = *It;
			}
		}
		if (Mag && Controller)
		{
			const FVector At = Mag->GetMesh() ? Mag->GetMesh()->Bounds.Origin : Mag->GetActorLocation();
			Controller->SetControlRotation((At - Camera->GetComponentLocation()).Rotation());
		}
	}, 0.5f, true, false, [this]()
	{
		if (FindPickup())
		{
			return FString();
		}
		// Say where the nearest mag is and what hides it, so a failure can be read from the report alone.
		AHoldoverLoosePiece* Mag = nullptr;
		float Near = TNumericLimits<float>::Max();
		for (TActorIterator<AHoldoverLoosePiece> It(GetWorld()); It; ++It)
		{
			const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->Kind == EHoldoverPieceKind::Magazine && !It->IsActorBeingDestroyed() && D < Near)
			{
				Near = D;
				Mag = *It;
			}
		}
		if (!Mag)
		{
			return FString(TEXT("no mag on the ground"));
		}
		const FVector Eye = Camera->GetComponentLocation();
		const FVector At = Mag->GetMesh() ? Mag->GetMesh()->Bounds.Origin : Mag->GetActorLocation();
		FString Hidden = TEXT("nothing");
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(HoldoverPlayTestReach), false, this);
		if (Gun)
		{
			Params.AddIgnoredActor(Gun);
		}
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, At, ECC_Visibility, Params) && Hit.GetActor() != Mag)
		{
			Hidden = FString::Printf(TEXT("%s (%s) %.0f cm before it"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), FVector::Dist(Hit.ImpactPoint, At));
		}
		const FVector Local = GetActorTransform().InverseTransformPosition(At);
		return FString::Printf(TEXT("no mag within reach of the eyes' line (nearest mag %.0f cm from the eyes at body %s, %.1f deg off the look line, in the way: %s)"),
			FVector::Dist(Eye, At), *Local.ToCompactString(),
			FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct((At - Eye).GetSafeNormal(), Camera->GetForwardVector()))), *Hidden);
	});
	Add(TEXT("pick it up (F)"), [this, EP]() { --EP->Loose; EP->Pouch.Add(0); OnInteract(); }, 0.3f);
	Add(TEXT("look up"), [SetPitch]() { SetPitch(0.f); }, 0.4f);
	Add(TEXT("fresh mag in (E)"), [this, EP]() { if (EP->Pouch.Num()) { EP->Mag = EP->Pouch[0]; EP->Pouch.RemoveAt(0); } OnMagInsert(); }, 0.6f, true, true);
	if (bHoldOpen)
	{
		Add(TEXT("slide or bolt release (T)"), [this, EP, Feed]() { EP->bLocked = false; Feed(); OnSlideStop(); }, 0.5f, true, true);
	}
	else
	{
		Add(TEXT("rack to load"), [this, Rack]() { Rack(); OnRackPressed(); }, 0.15f, false);
		Add(TEXT("rack: let go"), [this]() { OnRackReleased(); }, 0.6f, true, true);
	}

	// ---------- Lock it open by hand, then slingshot / charge it closed ----------
	if (D->bHasSlideStop)
	{
		Add(TEXT("lock open: hold R back"), [this]() { OnRackPressed(); }, 0.8f, false);
		Add(TEXT("lock open: push the stop up (T)"), [this]() { OnSlideStop(); }, 0.2f, false);
		Add(TEXT("lock open: let go of R"), [this, EP]()
		{
			if (EP->Chamber == EHoldoverChamber::Live) { ++EP->LiveOut; }
			EP->Chamber = EHoldoverChamber::Empty;
			EP->bLocked = true;
			OnRackReleased();
		}, 0.6f, true, true);
		Add(bPistol ? TEXT("slingshot it home (R)") : TEXT("charge it from the lock (R)"), [this, EP, Feed]()
		{
			EP->bLocked = false;
			Feed();
			OnRackPressed();
		}, 0.15f, false);
		Add(TEXT("let go of R"), [this]() { OnRackReleased(); }, 0.6f, true, true);
	}

	// ---------- Unload and show clear ----------
	Add(TEXT("unload: drop the mag (Q)"), [this, EP]() { EP->Mag = -1; ++EP->Loose; OnMagDrop(); }, 0.6f);
	Add(TEXT("unload: rack out the round"), [this, Rack]() { Rack(); OnRackPressed(); }, 0.6f, false, true);
	Add(TEXT("unload: let go"), [this]() { OnRackReleased(); }, 0.6f, true, false, [this]()
	{
		return Gun->IsSlideLocked() ? FString(TEXT("locked open with no magazine in the gun")) : FString();
	});
	Add(TEXT("dry trigger on the cleared gun"), [this, EP]()
	{
		if (EP->Mode != EHoldoverFireMode::Safe) { ++EP->Dry; }
		OnTriggerPressed();
	}, 0.3f, false);
	Add(TEXT("let go of the trigger"), [this]() { OnTriggerReleased(); }, 0.4f);
	Add(TEXT("load again (E)"), [this, EP]() { if (EP->Pouch.Num()) { EP->Mag = EP->Pouch[0]; EP->Pouch.RemoveAt(0); } OnMagInsert(); }, 0.6f);
	Add(TEXT("rack to load"), [this, Rack]() { Rack(); OnRackPressed(); }, 0.15f, false);
	Add(TEXT("rack: let go"), [this]() { OnRackReleased(); }, 0.6f);

	// ---------- Moving ----------
	Add(TEXT("walk forward"), [this]() { PlayTest->WalkFrom = GetActorLocation(); PlayTest->Walk = FVector2D(0.f, 1.f); }, 1.4f, false, true);
	Add(TEXT("walk forward, 2 s"), [this]() {}, 0.8f, false, false, [this]()
	{
		const float Moved = FVector::Dist2D(GetActorLocation(), PlayTest->WalkFrom);
		return Moved > 150.f ? FString() : FString::Printf(TEXT("walked only %.0f cm in 2.2 s"), Moved);
	});
	Add(TEXT("jog (Shift)"), [this]() { bJog = true; }, 1.2f, false, true);
	Add(TEXT("walk aimed"), [this, Aim]() { bJog = false; Aim(true); }, 1.5f, false, true);
	Add(TEXT("strafe left aimed"), [this]() { PlayTest->Walk = FVector2D(-1.f, 0.f); }, 1.0f, false, true);
	Add(TEXT("stop"), [this, Aim]() { PlayTest->Walk = FVector2D::ZeroVector; Aim(false); }, 1.0f);
	Add(TEXT("look down at the feet"), [SetPitch]() { SetPitch(-60.f); }, 0.8f, true, true);
	Add(TEXT("look up"), [SetPitch]() { SetPitch(35.f); }, 0.8f, true, true);
	Add(TEXT("quick turn to the right"), [SetPitch]() { SetPitch(0.f, 70.f); }, 0.12f, false, true);
	Add(TEXT("face the targets again"), [this, SetPitch]() { SetPitch(0.f); SetActorLocation(PlayTest->StandAt); }, 1.0f);

	// ---------- Switch guns and back ----------
	Add(TEXT("switch to another gun"), [this, Slot]() { SelectGun(Slot == 0 ? 2 : 0); }, 1.0f, true, false, nullptr);
	T.Steps.Last().bCompare = false;
	Add(TEXT("switch back"), [this, Slot]() { SelectGun(Slot); }, 1.0f, true, true, [this, Slot]()
	{
		return CurrentSlot == Slot ? FString() : FString(TEXT("did not switch back"));
	});

	// ---------- Malfunctions (switched off in play; forced here one at a time) ----------
	UHoldoverGunData* DM = const_cast<UHoldoverGunData*>(D);
	Add(TEXT("aim"), [Aim]() { Aim(true); }, 1.2f);
	Add(TEXT("dud: the round does not fire"), [this, EP, DM]()
	{
		DM->DudChance = 1.f;
		++EP->Dry;
		EP->Chamber = EHoldoverChamber::Dud;
		EP->Jam = EHoldoverMalfunction::Dud;
		OnTriggerPressed();
	}, 0.3f, false, true);
	Add(TEXT("dud: let go"), [this, DM]() { DM->DudChance = 0.f; OnTriggerReleased(); }, 0.4f);
	Add(TEXT("dud: rack it out"), [this, EP, Rack]() { EP->Jam = EHoldoverMalfunction::None; Rack(); OnRackPressed(); }, 0.15f, false);
	Add(TEXT("dud: let go"), [this]() { OnRackReleased(); }, 0.6f, true, true);
	Add(TEXT("aim"), [Aim]() { Aim(true); }, 1.2f);
	Add(TEXT("stovepipe: shot"), [this, EP, DM]()
	{
		DM->StovepipeChance = 1.f;
		++EP->Fired;
		EP->Chamber = EHoldoverChamber::Empty;   // the case is caught in the port, nothing fed
		EP->Jam = EHoldoverMalfunction::Stovepipe;
		OnTriggerPressed();
	}, 0.05f, false);
	Add(TEXT("stovepipe: let go"), [this, DM]() { DM->StovepipeChance = 0.f; OnTriggerReleased(); }, 0.6f, true, true, [this]()
	{
		return Gun->IsInBattery() ? FString(TEXT("slide closed although a case is caught in the port")) : FString();
	});
	Add(TEXT("stovepipe: trigger does nothing"), [this]() { OnTriggerPressed(); }, 0.2f, false);
	Add(TEXT("let go"), [this]() { OnTriggerReleased(); }, 0.3f);
	Add(TEXT("stovepipe: rack to clear"), [this, EP, Feed]()
	{
		++EP->Cases;
		EP->Jam = EHoldoverMalfunction::None;
		Feed();
		OnRackPressed();
	}, 0.15f, false);
	Add(TEXT("stovepipe: let go"), [this]() { OnRackReleased(); }, 0.6f, true, true);
	Add(TEXT("aim"), [Aim]() { Aim(true); }, 1.2f);
	Add(TEXT("double feed: shot"), [this, EP, DM]()
	{
		DM->DoubleFeedChance = 1.f;
		++EP->Fired;
		EP->Chamber = EHoldoverChamber::Spent;   // case left in the chamber...
		if (EP->Mag > 0) { --EP->Mag; }            // ...and the next round jammed behind it
		EP->Jam = EHoldoverMalfunction::DoubleFeed;
		OnTriggerPressed();
	}, 0.05f, false);
	Add(TEXT("double feed: let go"), [this, DM]() { DM->DoubleFeedChance = 0.f; OnTriggerReleased(); }, 0.6f, true, true);
	Add(TEXT("double feed: racking alone does not clear it"), [this]() { OnRackPressed(); }, 0.15f, false);
	Add(TEXT("let go"), [this]() { OnRackReleased(); }, 0.6f);
	Add(TEXT("double feed: strip the mag (Q)"), [this, EP]() { EP->Mag = -1; ++EP->Loose; ++EP->LiveOut; OnMagDrop(); }, 0.6f, true, true);
	Add(TEXT("double feed: rack the case out"), [this, EP]()
	{
		++EP->Cases;
		EP->Chamber = EHoldoverChamber::Empty;
		EP->Jam = EHoldoverMalfunction::None;
		OnRackPressed();
	}, 0.15f, false);
	Add(TEXT("let go"), [this]() { OnRackReleased(); }, 0.6f);
	Add(TEXT("double feed: mag in (E)"), [this, EP]() { if (EP->Pouch.Num()) { EP->Mag = EP->Pouch[0]; EP->Pouch.RemoveAt(0); } OnMagInsert(); }, 0.6f);
	Add(TEXT("double feed: rack to load"), [this, Rack]() { Rack(); OnRackPressed(); }, 0.15f, false);
	Add(TEXT("let go"), [this]() { OnRackReleased(); }, 0.6f, true, true);
	Add(TEXT("aim"), [Aim]() { Aim(true); }, 1.0f);
	Add(TEXT("shot after the drills"), [this, Shoot]() { Shoot(); OnTriggerPressed(); }, 0.05f, false);
	Add(TEXT("let go"), [this]() { OnTriggerReleased(); }, 0.5f);
	Add(TEXT("lower the gun"), [Aim]() { Aim(false); }, 0.8f);

	// ---------- Safe it and reset ----------
	if (D->bHasSafety)
	{
		Add(TEXT("safety on to finish"), [this, EP, D]()
		{
			// AK: the lever goes up through its positions; from semi, one press reaches safe on every gun here.
			EP->Mode = EHoldoverFireMode::Safe;
			OnSafety();
		}, 0.3f, true, true, [this, D]()
		{
			if (D->bSafetyDecocks && Gun->IsHammerCocked())
			{
				return FString(TEXT("decocker did not drop the hammer"));
			}
			return FString();
		});
	}
	Add(TEXT("reset (Backspace)"), [this, EP, Cap, D]()
	{
		EP->Mag = Cap;
		EP->Pouch.Reset();
		for (int32 i = 0; i < D->StartingMagazines; ++i) { EP->Pouch.Add(Cap); }
		EP->Chamber = EHoldoverChamber::Empty;
		EP->bLocked = false;
		EP->Loose = -PlayTest->LooseBase; // every loose magazine is cleared
		EP->Jam = EHoldoverMalfunction::None;
		EP->Mode = (D->bHasSafety && D->bSafetyBlocksAction) ? EHoldoverFireMode::Safe : EHoldoverFireMode::Semi;
		OnResetRange();
	}, 0.8f, true, true);
}

void AHoldoverCharacter::UpdatePlayTest(float DeltaSeconds)
{
	if (TestTime < 4.f)
	{
		return;
	}
	if (!PlayTest)
	{
		PlayTest = MakeShared<FHoldoverPlayTest>();
		const int32 Only = CVarPlayTestGun.GetValueOnGameThread();
		for (int32 S : { 0, 1, 2, 3, 4 })
		{
			if (Only < 0 || Only == S)
			{
				PlayTest->Slots.Add(S);
			}
		}
		PlayTest->LookAt = GetControlRotation();
		PlayTest->LookAt.Pitch = 0.f;
		// Stand a little left of the firing position: the shooting bench is on the right, and dropped rifle mags
		// bounced under it, out of sight and reach (play test round 3).
		PlayTest->StandAt = GetActorLocation() - FRotator(0.f, PlayTest->LookAt.Yaw, 0.f).RotateVector(FVector(0.f, 70.f, 0.f));
		PlayTest->Start = TestTime;
		UE_LOG(LogHoldover, Log, TEXT("[PlayTest] start: %d guns"), PlayTest->Slots.Num());
	}
	FHoldoverPlayTest& T = *PlayTest;
	static const TCHAR* Names[] = { TEXT("m9"), TEXT("ak"), TEXT("1911"), TEXT("fal"), TEXT("ar"), TEXT("m16") };

	// Ticked helpers: walking and rapid fire.
	if (!T.Walk.IsZero())
	{
		const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), T.Walk.Y);
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), T.Walk.X);
	}
	if (T.bRapid && Gun)
	{
		// Shoots at about four rounds a second until the gun is empty, then pulls once more.
		T.RapidTimer -= DeltaSeconds;
		if (T.RapidTimer > 0.f)
		{
			return;
		}
		if (T.bRapidDown)
		{
			OnTriggerReleased();
			T.bRapidDown = false;
			T.RapidTimer = 0.22f;
			return;
		}
		const int32 Left = (Gun->HasMagazine() ? Gun->GetMagazine().Rounds : 0) + (Gun->GetChamber() == EHoldoverChamber::Live ? 1 : 0);
		const bool bMore = Left > 0 && T.RapidShots <= Gun->GetData()->MagazineCapacity + 2;
		if (!bMore && T.bRapidExtra)
		{
			T.bRapid = false;
			return;
		}
		if (!bMore)
		{
			T.bRapidExtra = true;
		}
		OnTriggerPressed();
		T.bRapidDown = true;
		T.RapidTimer = 0.08f;
		++T.RapidShots;
		return;
	}

	// Next gun?
	if (T.SlotIndex < 0 || T.Step >= T.Steps.Num())
	{
		if (T.SlotIndex >= 0)
		{
			UE_LOG(LogHoldover, Log, TEXT("[PlayTest] %s done"), *T.Gun);
		}
		++T.SlotIndex;
		if (T.SlotIndex >= T.Slots.Num())
		{
			const FString Summary = FString::Printf(TEXT("[PlayTest] finished: %d checks passed, %d failed, %d warnings, %.0f s. Closest the arms came to the eyes: %.1f cm (%s)."),
				T.Pass, T.Fail, T.Warn, TestTime - T.Start, T.WorstClosest, *T.WorstClosestWhere);
			UE_LOG(LogHoldover, Log, TEXT("%s"), *Summary);
			T.Report.Add(Summary);
			if (T.Failures.Num())
			{
				T.Report.Add(TEXT("Failures:"));
				T.Report.Append(T.Failures);
			}
			FFileHelper::SaveStringToFile(FString::Join(T.Report, TEXT("\n")), *(FPaths::ProjectSavedDir() / TEXT("PlayTest/report.txt")));
			HoldoverDebug::CVarForceAim->Set(0, ECVF_SetByConsole);
			HoldoverDebug::CVarTestShots->Set(0, ECVF_SetByConsole);
			if (APlayerController* PC = Cast<APlayerController>(Controller))
			{
				PC->ConsoleCommand(TEXT("quit"));
			}
			return;
		}
		const int32 Slot = T.Slots[T.SlotIndex];
		T.Gun = Names[Slot];
		BuildPlayTest(Slot);
		UE_LOG(LogHoldover, Log, TEXT("[PlayTest] %s: %d steps"), *T.Gun, T.Steps.Num());
	}

	FHoldoverPlayStep& S = T.Steps[T.Step];
	switch (T.Phase)
	{
	case 0:
		T.Closest = 1.e6f;
		BodyRig->ClosestToEye = 1.e6f;
		BodyRig->MaxHandMiss = 0.f;
		if (S.Do)
		{
			S.Do();
		}
		T.Timer = 0.f;
		T.Phase = 1;
		return;
	case 1:
	{
		T.Timer += DeltaSeconds;
		if (BodyRig->ClosestToEye < T.Closest)
		{
			T.Closest = BodyRig->ClosestToEye;
			T.ClosestBone = BodyRig->ClosestToEyeBone;
		}
		BodyRig->ClosestToEye = 1.e6f;
		const bool bIdle = Gun && !Animator->IsBusy() && !Gun->IsRackHeld()
			&& (Gun->GetSlideMotion() == EHoldoverSlideMotion::Idle);
		const bool bTimedOut = T.Timer > S.Wait + 10.f;
		if (T.Timer < S.Wait || (S.bWaitIdle && !bIdle && !bTimedOut) || T.bRapid)
		{
			return;
		}
		if (S.bShot)
		{
			const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/playtest") /
				FString::Printf(TEXT("%s_%02d_%s.png"), *T.Gun, T.Step, *S.Name.Replace(TEXT(" "), TEXT("_")).Replace(TEXT(":"), TEXT("")).Replace(TEXT("("), TEXT("")).Replace(TEXT(")"), TEXT("")).Replace(TEXT(","), TEXT("")).Replace(TEXT("/"), TEXT("-")));
			FScreenshotRequest::RequestScreenshot(File, false, false);
		}

		// ---- Check ----
		TArray<FString> Problems;
		if (bTimedOut)
		{
			Problems.Add(FString::Printf(TEXT("still busy after %.0f s (action %s, slide %.2f)"), T.Timer, *Animator->GetCurrentAction().ToString(), Gun ? Gun->GetSlidePosition() : -1.f));
		}
		if (S.Check)
		{
			const FString Extra = S.Check();
			if (!Extra.IsEmpty())
			{
				Problems.Add(Extra);
			}
		}
		const FHoldoverPlayExpect& X = T.Exp;
		if (Gun && S.bCompare && T.Step > 0)
		{
			auto Cmp = [&Problems](const TCHAR* What, int32 Got, int32 Want)
			{
				if (Got != Want)
				{
					Problems.Add(FString::Printf(TEXT("%s %d, expected %d"), What, Got, Want));
				}
			};
			Cmp(TEXT("shots fired"), Gun->StatFired - T.BaseFired, X.Fired);
			Cmp(TEXT("dry clicks"), Gun->StatDryFires - T.BaseDry, X.Dry);
			Cmp(TEXT("fired cases out"), Gun->StatCases - T.BaseCases, X.Cases);
			Cmp(TEXT("live rounds out"), Gun->StatLiveRounds - T.BaseLive, X.LiveOut);
			Cmp(TEXT("rounds in the gun's mag"), Gun->HasMagazine() ? Gun->GetMagazine().Rounds : -1, X.Mag);
			Cmp(TEXT("mags on the ground"), CountLooseMags(GetWorld()) - T.LooseBase, X.Loose);
			if (Gun->GetChamber() != X.Chamber)
			{
				Problems.Add(FString::Printf(TEXT("chamber %s, expected %s"), ChamberName(Gun->GetChamber()), ChamberName(X.Chamber)));
			}
			if (Gun->IsSlideLocked() != X.bLocked)
			{
				Problems.Add(FString::Printf(TEXT("slide/bolt %s, expected %s"), Gun->IsSlideLocked() ? TEXT("locked open") : TEXT("not locked"), X.bLocked ? TEXT("locked open") : TEXT("not locked")));
			}
			if (Gun->GetFireMode() != X.Mode)
			{
				Problems.Add(FString::Printf(TEXT("selector %s, expected %s"), ModeName(Gun->GetFireMode()), ModeName(X.Mode)));
			}
			if (Gun->GetMalfunction() != X.Jam)
			{
				Problems.Add(FString::Printf(TEXT("malfunction %s, expected %s"), JamName(Gun->GetMalfunction()), JamName(X.Jam)));
			}
			TArray<int32> Got;
			for (const FHoldoverMagazine& M : Pouch())
			{
				Got.Add(M.Rounds);
			}
			if (Got != X.Pouch)
			{
				auto Join = [](const TArray<int32>& A) { FString O; for (int32 V : A) { O += FString::Printf(TEXT("%d "), V); } return O.TrimEnd(); };
				Problems.Add(FString::Printf(TEXT("pouch [%s], expected [%s]"), *Join(Got), *Join(X.Pouch)));
			}
			if (Animator->bHandHasMag && !Animator->IsPlaying())
			{
				Problems.Add(TEXT("a magazine is left in the hand"));
			}
		}

		const bool bArmsClose = T.Closest < 6.f;
		const bool bHandOff = BodyRig->MaxHandMiss > 1.5f;
		if (T.Closest < T.WorstClosest)
		{
			T.WorstClosest = T.Closest;
			T.WorstClosestWhere = FString::Printf(TEXT("%s %s, %s"), *T.Gun, *S.Name, *T.ClosestBone.ToString());
		}
		FString Line = FString::Printf(TEXT("[PlayTest] %s %02d %-40s %s"), *T.Gun, T.Step, *S.Name,
			Problems.Num() ? TEXT("FAIL") : TEXT("ok"));
		if (Problems.Num())
		{
			Line += TEXT(": ") + FString::Join(Problems, TEXT("; "));
			++T.Fail;
			T.Failures.Add(FString::Printf(TEXT("%s step %d (%s): %s"), *T.Gun, T.Step, *S.Name, *FString::Join(Problems, TEXT("; "))));
			// Carry on from what the gun really holds, so one fault does not fail every later step.
			if (Gun)
			{
				FHoldoverPlayExpect& W = T.Exp;
				W.Fired = Gun->StatFired - T.BaseFired;
				W.Dry = Gun->StatDryFires - T.BaseDry;
				W.Cases = Gun->StatCases - T.BaseCases;
				W.LiveOut = Gun->StatLiveRounds - T.BaseLive;
				W.Mag = Gun->HasMagazine() ? Gun->GetMagazine().Rounds : -1;
				W.Loose = CountLooseMags(GetWorld()) - T.LooseBase;
				W.Chamber = Gun->GetChamber();
				W.bLocked = Gun->IsSlideLocked();
				W.Mode = Gun->GetFireMode();
				W.Jam = Gun->GetMalfunction();
				W.Pouch.Reset();
				for (const FHoldoverMagazine& M : Pouch()) { W.Pouch.Add(M.Rounds); }
			}
		}
		else
		{
			++T.Pass;
		}
		if (bArmsClose || bHandOff)
		{
			++T.Warn;
			Line += FString::Printf(TEXT(" | WARN%s%s"), bArmsClose ? *FString::Printf(TEXT(" arm %.1f cm from the eye (%s)"), T.Closest, *T.ClosestBone.ToString()) : TEXT(""),
				bHandOff ? *FString::Printf(TEXT(" hand %.1f cm off the gun"), BodyRig->MaxHandMiss) : TEXT(""));
		}
		Line += FString::Printf(TEXT(" | %s | aim %.2f arms %.0f cm"), Gun ? *Gun->DescribeState() : TEXT("no gun"), AimAlpha, FMath::Min(T.Closest, 999.f));
		UE_LOG(LogHoldover, Log, TEXT("%s"), *Line);
		T.Report.Add(Line);
		T.Timer = 0.f;
		T.Phase = 2;
		return;
	}
	default:
		// Give the screenshot a frame or two before anything changes.
		T.Timer += DeltaSeconds;
		if (T.Timer < (S.bShot ? 0.12f : 0.02f))
		{
			return;
		}
		++T.Step;
		T.Phase = 0;
		return;
	}
}
