#include "Scoring/HoldoverTargetShots.h"

#include "Ballistics/HoldoverAmmo.h"
#include "Ballistics/HoldoverBallisticsSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Core/HoldoverGameMode.h"
#include "Core/HoldoverTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Range/HoldoverPaperTarget.h"
#include "Range/HoldoverSteelTarget.h"
#include "Scoring/HoldoverScoreMonitor.h"
#include "Scoring/HoldoverScoreSubsystem.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace HoldoverTargetShots
{
	static TAutoConsoleVariable<int32> CVar(
		TEXT("holdover.TargetShots"), 0,
		TEXT("1 = shoot every steel target and the 10 m paper with test bullets, photograph the steel moving and the scoring monitor, press reset, photograph again (Saved/Screenshots/targets), then quit. 2 = same, but stay."),
		ECVF_Default);

	static const TCHAR* KindName(EHoldoverSteelKind Kind)
	{
		switch (Kind)
		{
		case EHoldoverSteelKind::Popper: return TEXT("popper");
		case EHoldoverSteelKind::PlateRack: return TEXT("rack");
		default: return TEXT("plates");
		}
	}
}

bool UHoldoverTargetShots::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UHoldoverTargetShots::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHoldoverTargetShots, STATGROUP_Tickables);
}

void UHoldoverTargetShots::Tick(float DeltaTime)
{
	if (bDone || HoldoverTargetShots::CVar.GetValueOnGameThread() <= 0)
	{
		return;
	}
#if WITH_EDITOR
	if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
	{
		return;
	}
#endif
	UWorld* World = GetWorld();
	if (!World || !World->GetFirstPlayerController() || !World->GetFirstPlayerController()->GetPawn())
	{
		return;
	}
	if (!bLoggedSpawn)
	{
		bLoggedSpawn = true;
		APawn* Pawn = World->GetFirstPlayerController()->GetPawn();
		FString Starts;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetClass()->GetName() == TEXT("PlayerStart"))
			{
				Starts += It->GetActorLocation().ToString() + TEXT(" ");
			}
		}
		Note(FString::Printf(TEXT("First frame: pawn at %s, player starts: %s"), *Pawn->GetActorLocation().ToString(), *Starts));
	}
	if (!PendingPictures.IsEmpty() && !FScreenshotRequest::IsScreenshotRequested())
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/targets") / (PendingPictures[0] + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		PendingPictures.RemoveAt(0);
	}
	if (!bStarted)
	{
		// Give the range a moment to build and settle before starting.
		Clock += DeltaTime;
		if (Clock < 3.f)
		{
			return;
		}
		bStarted = true;
		Clock = 0.f;
		Start();
		return;
	}
	Clock += DeltaTime;
	while (Steps.IsValidIndex(Next) && Clock >= Steps[Next].Wait)
	{
		Clock -= Steps[Next].Wait;
		Steps[Next].Do();
		++Next;
	}
	if (!Steps.IsValidIndex(Next) && PendingPictures.IsEmpty() && !FScreenshotRequest::IsScreenshotRequested())
	{
		Finish();
	}
}

void UHoldoverTargetShots::Start()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	if (PC->PlayerCameraManager)
	{
		EyePos = PC->PlayerCameraManager->GetCameraLocation();
		EyeRot = PC->PlayerCameraManager->GetCameraRotation();
	}

	UHoldoverScoreSubsystem* Score = World->GetSubsystem<UHoldoverScoreSubsystem>();
	TArray<AHoldoverSteelTarget*> SteelList;
	AHoldoverPaperTarget* Paper = nullptr;
	if (Score)
	{
		for (const TWeakObjectPtr<AHoldoverSteelTarget>& S : Score->GetSteel())
		{
			if (S.IsValid())
			{
				SteelList.Add(S.Get());
			}
		}
		float Best = 1e9f;
		for (const TWeakObjectPtr<AHoldoverPaperTarget>& P : Score->GetPaper())
		{
			if (P.IsValid() && FMath::Abs(P->DistanceM - 10.f) < Best)
			{
				Best = FMath::Abs(P->DistanceM - 10.f);
				Paper = P.Get();
			}
		}
	}
	AHoldoverScoreMonitor* Monitor = nullptr;
	for (TActorIterator<AHoldoverScoreMonitor> It(World); It; ++It)
	{
		Monitor = *It;
		break;
	}
	Note(FString::Printf(TEXT("Start: %d steel targets, paper %s, monitor %s, eye at %s, pawn at %s, monitor at %s"), SteelList.Num(),
		Paper ? *Paper->Label : TEXT("none"), Monitor ? TEXT("yes") : TEXT("NO"), *EyePos.ToString(),
		*PC->GetPawn()->GetActorLocation().ToString(), Monitor ? *Monitor->GetActorLocation().ToString() : TEXT("-")));

	// Picture of the range from the eyes first, with the player still there.
	Then(1.f, [this]() { Picture(TEXT("00_eyes_downrange")); });

	// Then hide the player and use a free camera.
	Then(0.5f, [this, World]()
	{
		APlayerController* PC = World->GetFirstPlayerController();
		if (APawn* Pawn = PC->GetPawn())
		{
			TArray<AActor*> Attached;
			Pawn->GetAttachedActors(Attached, true, true);
			Pawn->SetActorHiddenInGame(true);
			for (AActor* A : Attached)
			{
				A->SetActorHiddenInGame(true);
			}
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform(EyeRot, EyePos), Params);
		if (Camera)
		{
			Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
			Camera->GetCameraComponent()->SetFieldOfView(90.f);
			PC->SetViewTarget(Camera);
		}
	});

	// The monitor before any shot.
	if (Monitor)
	{
		Then(0.5f, [this, Monitor]()
		{
			USceneComponent* S = Monitor->GetScreenComponent();
			if (S)
			{
				View(S->GetComponentLocation() + S->GetForwardVector() * 60.f, S->GetComponentLocation(), 50.f);
			}
		});
		Then(3.f, [this]() { Picture(TEXT("01_monitor_ready")); });
		Then(0.5f, [this, Monitor]()
		{
			USceneComponent* S = Monitor->GetScreenComponent();
			if (S)
			{
				// From behind: this side must be the back of the monitor (proves the screen faces the right way).
				View(S->GetComponentLocation() - S->GetForwardVector() * 60.f + FVector(0.f, 0.f, 15.f), S->GetComponentLocation(), 60.f);
			}
		});
		Then(2.f, [this]() { Picture(TEXT("02_monitor_back")); });
	}

	for (int32 i = 0; i < SteelList.Num(); ++i)
	{
		AddSteelSteps(i, SteelList[i]);
	}

	if (Paper)
	{
		const FVector C = Paper->GetFaceCentre();
		const FVector Fwd = Paper->GetActorForwardVector();
		const FVector Right = Paper->GetActorRightVector();
		Then(0.5f, [this, C, Fwd]() { View(C + Fwd * 70.f + FVector(0.f, 0.f, 3.f), C, 45.f); });
		const FVector2D Group[] = { { 0.f, 0.f }, { 3.f, 2.f }, { -4.f, 1.5f }, { 1.5f, -5.f }, { 6.f, 6.5f }, { -2.f, -1.f } };
		for (const FVector2D& G : Group)
		{
			const FVector Aim = C + Right * G.X + FVector(0.f, 0.f, G.Y);
			Then(0.45f, [this, Aim, Fwd]() { Fire(Aim, Aim + Fwd * 300.f); });
		}
		Then(1.5f, [this]() { Picture(TEXT("40_paper_group")); });
	}

	// One shot high over the berm: must count as a miss after 2.5 s.
	Then(0.3f, [this]()
	{
		const FVector Dir = (EyeRot.Vector() + FVector(0.f, 0.f, 0.6f)).GetSafeNormal();
		Fire(EyePos + Dir * 300.f + Dir * 100000.f, EyePos + Dir * 300.f);
	});
	Then(3.5f, [this]() { LogScore(TEXT("after all shots")); });

	if (Monitor)
	{
		Then(0.2f, [this, Monitor]()
		{
			USceneComponent* S = Monitor->GetScreenComponent();
			if (S)
			{
				View(S->GetComponentLocation() + S->GetForwardVector() * 60.f, S->GetComponentLocation(), 50.f);
			}
		});
		Then(2.f, [this]() { Picture(TEXT("41_monitor_scored")); });
		Then(0.2f, [this, Monitor]()
		{
			USceneComponent* S = Monitor->GetScreenComponent();
			if (S)
			{
				View(EyePos, S->GetComponentLocation(), 90.f);
			}
		});
		Then(2.f, [this]() { Picture(TEXT("42_monitor_from_eyes")); });
	}

	// The reset key.
	Then(0.3f, [this, World]()
	{
		Note(TEXT("Pressing reset (GameMode ResetRange)"));
		if (AHoldoverGameMode* GM = World->GetAuthGameMode<AHoldoverGameMode>())
		{
			GM->ResetRange();
		}
	});
	Then(2.f, [this, SteelList]()
	{
		for (AHoldoverSteelTarget* S : SteelList)
		{
			LogSteel(S, TEXT("after reset"));
		}
		LogScore(TEXT("after reset"));
	});
	for (int32 i = 0; i < SteelList.Num(); ++i)
	{
		AHoldoverSteelTarget* S = SteelList[i];
		if (S->Kind == EHoldoverSteelKind::HangingPlates)
		{
			continue;
		}
		const FString Name = FString::Printf(TEXT("5%d_%s_after_reset"), i, HoldoverTargetShots::KindName(S->Kind));
		Then(0.2f, [this, S]()
		{
			const FVector At = S->GetActorLocation() + FVector(0.f, 0.f, 70.f);
			const bool bRack = S->Kind == EHoldoverSteelKind::PlateRack;
			View(At + S->GetActorForwardVector() * (bRack ? 230.f : 320.f) + S->GetActorRightVector() * (bRack ? 30.f : 70.f)
				+ FVector(0.f, 0.f, bRack ? 70.f : 35.f), At, 65.f);
		});
		Then(2.f, [this, Name]() { Picture(Name); });
	}
	if (Monitor)
	{
		Then(0.2f, [this, Monitor]()
		{
			USceneComponent* S = Monitor->GetScreenComponent();
			if (S)
			{
				View(S->GetComponentLocation() + S->GetForwardVector() * 60.f, S->GetComponentLocation(), 50.f);
			}
		});
		Then(2.f, [this]() { Picture(TEXT("59_monitor_after_reset")); });
	}
}

void UHoldoverTargetShots::AddSteelSteps(int32 Index, AHoldoverSteelTarget* S)
{
	const FString Base = FString::Printf(TEXT("%d%d_%s"), 1 + Index / 10, Index % 10, HoldoverTargetShots::KindName(S->Kind));
	const FVector Fwd = S->GetActorForwardVector();
	const FVector Right = S->GetActorRightVector();
	const int32 N = S->NumPlates();

	Then(0.3f, [this, S, Fwd, Right]()
	{
		const FVector At = S->GetActorLocation() + FVector(0.f, 0.f, S->Kind == EHoldoverSteelKind::HangingPlates ? 110.f : 70.f);
		// The rack stands in the lane edge's bushes: look from closer and higher.
		const bool bRack = S->Kind == EHoldoverSteelKind::PlateRack;
		View(At + Fwd * (bRack ? 230.f : 320.f) + Right * (bRack ? 30.f : 70.f) + FVector(0.f, 0.f, bRack ? 70.f : 35.f), At, 65.f);
		LogSteel(S, TEXT("before"));
	});
	Then(3.f, [this, Base]() { Picture(Base + TEXT("_a_ready")); });

	// First hit on the first plate, photographed as it moves and after.
	Then(0.3f, [this, S, Fwd]()
	{
		const FVector Aim = S->GetPlateAimPoint(0);
		Fire(Aim, Aim + Fwd * 300.f);
	});
	Then(0.1f, [this, Base]() { Picture(Base + TEXT("_b_hit_0.1s")); });
	Then(0.25f, [this, Base]() { Picture(Base + TEXT("_c_hit_0.35s")); });
	Then(1.6f, [this, Base, S]()
	{
		Picture(Base + TEXT("_d_after_2s"));
		LogSteel(S, TEXT("2 s after a head hit on plate 1"));
	});

	// Poppers: a low body hit on the next one must leave it standing (they are calibrated to fall from the head).
	int32 FirstRest = 1;
	if (S->Kind == EHoldoverSteelKind::Popper && N > 1)
	{
		Then(0.3f, [this, S, Fwd]()
		{
			const FVector Pivot = S->GetPlatePivot(1);
			const FVector Head = S->GetPlateAimPoint(1);
			const FVector Aim = FMath::Lerp(Pivot, Head, 0.3f);
			Fire(Aim, Aim + Fwd * 300.f);
		});
		Then(1.8f, [this, Base, S]()
		{
			Picture(Base + TEXT("_e_low_hit"));
			LogSteel(S, TEXT("after a low body hit on popper 2 (it should still stand)"));
		});
	}

	// The rest, a little apart like a real string.
	for (int32 p = FirstRest; p < N; ++p)
	{
		Then(0.4f, [this, S, Fwd, p]()
		{
			const FVector Aim = S->GetPlateAimPoint(p);
			Fire(Aim, Aim + Fwd * 300.f);
		});
	}
	if (N > 1)
	{
		Then(2.f, [this, Base, S]()
		{
			Picture(Base + TEXT("_f_all_hit"));
			LogSteel(S, TEXT("after every plate was hit"));
		});
	}
}

void UHoldoverTargetShots::View(const FVector& From, const FVector& LookAt, float Fov)
{
	if (Camera)
	{
		Camera->SetActorLocationAndRotation(From, (LookAt - From).Rotation());
		Camera->GetCameraComponent()->SetFieldOfView(Fov);
	}
}

void UHoldoverTargetShots::Picture(const FString& Name)
{
	PendingPictures.Add(Name);
	Note(FString::Printf(TEXT("Picture %s"), *Name));
}

void UHoldoverTargetShots::Fire(const FVector& Target, const FVector& From)
{
	UWorld* World = GetWorld();
	UHoldoverBallisticsSubsystem* Ballistics = World ? World->GetSubsystem<UHoldoverBallisticsSubsystem>() : nullptr;
	if (!Ballistics)
	{
		Note(TEXT("No ballistics subsystem: cannot fire"));
		return;
	}
	if (UHoldoverScoreSubsystem* Score = World->GetSubsystem<UHoldoverScoreSubsystem>())
	{
		Score->NotifyShotFired(TEXT("TEST 9MM"));
	}
	FHoldoverBulletSpec Spec = HoldoverAmmo::GetLoad(TEXT("9x19_124_FMJ")); // 9 mm 124 grain at 360 m/s
	Spec.AccuracyMOA = 0.f;
	APawn* Pawn = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
	TArray<AActor*> Ignore;
	if (Pawn)
	{
		Ignore.Add(Pawn);
	}
	const FVector Dir = (Target - From).GetSafeNormal();
	Ballistics->FireBullet(Spec, FHoldoverLaunch(), From, Dir * Spec.MuzzleVelocity * 100.f, Pawn, Ignore);
}

void UHoldoverTargetShots::Note(const FString& Line)
{
	UE_LOG(LogTemp, Log, TEXT("[Holdover] TargetShots: %s"), *Line);
	Report.Add(Line);
}

void UHoldoverTargetShots::LogSteel(AHoldoverSteelTarget* S, const FString& When)
{
	if (!S)
	{
		return;
	}
	FString Line = FString::Printf(TEXT("%s (%s) %s:"), *S->Label, HoldoverTargetShots::KindName(S->Kind), *When);
	for (int32 p = 0; p < S->NumPlates(); ++p)
	{
		Line += FString::Printf(TEXT(" [%d: %d hits, %s]"), p + 1, S->GetPlateHits(p),
			S->Kind == EHoldoverSteelKind::HangingPlates ? TEXT("hanging") : (S->IsPlateDown(p) ? TEXT("DOWN") : TEXT("standing")));
	}
	Note(Line);
}

void UHoldoverTargetShots::LogScore(const FString& When)
{
	UHoldoverScoreSubsystem* Score = GetWorld() ? GetWorld()->GetSubsystem<UHoldoverScoreSubsystem>() : nullptr;
	if (!Score)
	{
		return;
	}
	int32 PaperScore = 0, Xs = 0, PaperHits = 0;
	Score->GetPaperTotals(PaperScore, Xs, PaperHits);
	Note(FString::Printf(TEXT("Score %s: %d shots, %d steel, %d paper, %d misses, %d in flight; paper %d-%dX from %d hits"),
		*When, Score->GetShotsFired(), Score->CountOutcome(EHoldoverShotOutcome::Steel), Score->CountOutcome(EHoldoverShotOutcome::Paper),
		Score->CountOutcome(EHoldoverShotOutcome::Miss), Score->CountOutcome(EHoldoverShotOutcome::InFlight), PaperScore, Xs, PaperHits));
}

void UHoldoverTargetShots::Finish()
{
	bDone = true;
	const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/targets/report.txt");
	FFileHelper::SaveStringArrayToFile(Report, *File);
	UE_LOG(LogTemp, Log, TEXT("[Holdover] TargetShots: done, report %s"), *File);
	if (HoldoverTargetShots::CVar.GetValueOnGameThread() == 1)
	{
		HoldoverTargetShots::CVar->Set(0, ECVF_SetByConsole);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			PC->ConsoleCommand(TEXT("quit"));
		}
	}
}
