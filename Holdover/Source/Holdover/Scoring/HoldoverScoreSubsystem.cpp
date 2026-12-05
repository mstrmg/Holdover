#include "Scoring/HoldoverScoreSubsystem.h"

#include "Core/HoldoverBulletReceiver.h"
#include "Engine/World.h"
#include "Range/HoldoverPaperTarget.h"
#include "Range/HoldoverSteelTarget.h"

TStatId UHoldoverScoreSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHoldoverScoreSubsystem, STATGROUP_Tickables);
}

bool UHoldoverScoreSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

float UHoldoverScoreSubsystem::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.f;
}

void UHoldoverScoreSubsystem::Changed()
{
	++Revision;
	OnChanged.Broadcast();
}

void UHoldoverScoreSubsystem::NotifyShotFired(const FString& GunName)
{
	const float T = Now();
	FHoldoverShotRecord& R = Shots.AddDefaulted_GetRef();
	R.Number = Shots.Num();
	R.FiredAt = T;
	R.Gun = GunName;
	if (T - LastShotTime > StringGap || StringShots == 0)
	{
		StringShots = 1;
		StringStart = T;
		R.Split = -1.f;
	}
	else
	{
		++StringShots;
		R.Split = T - LastShotTime;
	}
	LastShotTime = T;
	Changed();
}

FHoldoverShotRecord* UHoldoverScoreSubsystem::MatchShot(float T)
{
	for (FHoldoverShotRecord& R : Shots)
	{
		if (R.Outcome == EHoldoverShotOutcome::InFlight)
		{
			return &R;
		}
	}
	// A slow bullet may land after it was written off: give the hit to the latest recent miss.
	for (int32 i = Shots.Num() - 1; i >= 0; --i)
	{
		if (T - Shots[i].FiredAt > MissAfter * 2.f)
		{
			break;
		}
		if (Shots[i].Outcome == EHoldoverShotOutcome::Miss)
		{
			return &Shots[i];
		}
	}
	return nullptr;
}

int32 UHoldoverScoreSubsystem::NotifyPaperHit(AHoldoverPaperTarget* Target, const FHoldoverPaperHit& Hit)
{
	const float T = Now();
	ActivePaper = Target;
	RegisterPaper(Target);
	int32 Number = 0;
	if (FHoldoverShotRecord* R = MatchShot(T))
	{
		R->Outcome = EHoldoverShotOutcome::Paper;
		R->Target = Target ? Target->Label : FString();
		R->Ring = Hit.Ring;
		R->bX = Hit.bX;
		R->Flight = T - R->FiredAt;
		Number = R->Number;
	}
	Changed();
	return Number;
}

void UHoldoverScoreSubsystem::NotifySteelHit(AHoldoverSteelTarget* Target, int32 Plate, const FHoldoverBulletImpact& Impact)
{
	const float T = Now();
	RegisterSteel(Target);
	if (FHoldoverShotRecord* R = MatchShot(T))
	{
		R->Outcome = EHoldoverShotOutcome::Steel;
		R->Target = Target ? Target->Label : FString();
		R->Plate = Plate;
		R->Flight = T - R->FiredAt;
	}
	Changed();
}

void UHoldoverScoreSubsystem::NotifySteelDown(AHoldoverSteelTarget* Target, int32 Plate)
{
	// The plate lands a moment after the hit: mark the latest hit on it as the one that put it down.
	for (int32 i = Shots.Num() - 1; i >= 0; --i)
	{
		FHoldoverShotRecord& R = Shots[i];
		if (R.Outcome == EHoldoverShotOutcome::Steel && R.Plate == Plate && Target && R.Target == Target->Label)
		{
			R.bKnockedDown = true;
			break;
		}
	}
	Changed();
}

void UHoldoverScoreSubsystem::RegisterSteel(AHoldoverSteelTarget* Target)
{
	if (Target && !Steel.Contains(Target))
	{
		Steel.Add(Target);
	}
}

void UHoldoverScoreSubsystem::RegisterPaper(AHoldoverPaperTarget* Target)
{
	if (Target && !Paper.Contains(Target))
	{
		Paper.Add(Target);
	}
}

void UHoldoverScoreSubsystem::ResetAll()
{
	Shots.Reset();
	ActivePaper = nullptr;
	StringShots = 0;
	StringStart = 0.f;
	LastShotTime = -100.f;
	Changed();
}

int32 UHoldoverScoreSubsystem::CountOutcome(EHoldoverShotOutcome Outcome) const
{
	int32 N = 0;
	for (const FHoldoverShotRecord& R : Shots)
	{
		N += R.Outcome == Outcome ? 1 : 0;
	}
	return N;
}

void UHoldoverScoreSubsystem::GetPaperTotals(int32& OutScore, int32& OutX, int32& OutHits) const
{
	OutScore = OutX = OutHits = 0;
	for (const TWeakObjectPtr<AHoldoverPaperTarget>& P : Paper)
	{
		if (!P.IsValid())
		{
			continue;
		}
		for (const FHoldoverPaperHit& H : P->GetHits())
		{
			OutScore += H.Ring;
			OutX += H.bX ? 1 : 0;
			++OutHits;
		}
	}
}

void UHoldoverScoreSubsystem::Tick(float DeltaTime)
{
	const float T = Now();
	bool bAny = false;
	for (FHoldoverShotRecord& R : Shots)
	{
		if (R.Outcome == EHoldoverShotOutcome::InFlight && T - R.FiredAt > MissAfter)
		{
			R.Outcome = EHoldoverShotOutcome::Miss;
			bAny = true;
		}
	}
	if (bAny)
	{
		Changed();
	}
}
