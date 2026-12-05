#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HoldoverScoreSubsystem.generated.h"

class AHoldoverPaperTarget;
class AHoldoverSteelTarget;
struct FHoldoverBulletImpact;
struct FHoldoverPaperHit;

/** What became of one shot. */
UENUM(BlueprintType)
enum class EHoldoverShotOutcome : uint8
{
	InFlight,
	Paper,
	Steel,
	Miss
};

/** One trigger pull that fired a round, and where its bullet ended up. */
USTRUCT(BlueprintType)
struct FHoldoverShotRecord
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") int32 Number = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") float FiredAt = 0.f;
	/** Seconds since the shot before it in the same string, or -1 for the first shot of a string. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") float Split = -1.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") FString Gun;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") EHoldoverShotOutcome Outcome = EHoldoverShotOutcome::InFlight;
	/** Target label, e.g. "Paper 25 m" or "Poppers 15 m". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") FString Target;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") int32 Ring = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") bool bX = false;
	/** Steel: which plate (from 0, left to right), and whether that hit put it down. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") int32 Plate = -1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") bool bKnockedDown = false;
	/** Time of flight to the target, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Score") float Flight = 0.f;
};

DECLARE_MULTICAST_DELEGATE(FHoldoverScoreChanged);

/**
 * Keeps score for the range like an electronic scoring system: every shot fired, where each bullet landed
 * (paper ring and X, which steel plate, or a miss), splits between shots and the hits on every target.
 * The scoring monitor on the bench shows it; Backspace (reset) clears it.
 */
UCLASS()
class HOLDOVER_API UHoldoverScoreSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** A round went off. */
	void NotifyShotFired(const FString& GunName);

	/** A bullet holed paper. Returns the shot number it belongs to (0 if it can't be matched). */
	int32 NotifyPaperHit(AHoldoverPaperTarget* Target, const FHoldoverPaperHit& Hit);

	/** A bullet struck a steel plate. */
	void NotifySteelHit(AHoldoverSteelTarget* Target, int32 Plate, const FHoldoverBulletImpact& Impact);

	/** A popper or rack plate landed. */
	void NotifySteelDown(AHoldoverSteelTarget* Target, int32 Plate);

	/** Steel the monitor lists, in range order. */
	void RegisterSteel(AHoldoverSteelTarget* Target);
	void RegisterPaper(AHoldoverPaperTarget* Target);

	/** Clears every count (the targets themselves are reset by the range). */
	void ResetAll();

	const TArray<FHoldoverShotRecord>& GetShots() const { return Shots; }
	int32 GetShotsFired() const { return Shots.Num(); }
	int32 CountOutcome(EHoldoverShotOutcome Outcome) const;

	/** Shots in the current string (a pause of String Gap seconds starts a new one) and its length in seconds. */
	int32 GetStringShots() const { return StringShots; }
	float GetStringTime() const { return StringShots > 1 ? LastShotTime - StringStart : 0.f; }

	/** The paper target hit most recently (the one the monitor shows). */
	AHoldoverPaperTarget* GetActivePaper() const { return ActivePaper.Get(); }
	const TArray<TWeakObjectPtr<AHoldoverSteelTarget>>& GetSteel() const { return Steel; }
	const TArray<TWeakObjectPtr<AHoldoverPaperTarget>>& GetPaper() const { return Paper; }

	/** Total paper score and X count over every paper target since the reset. */
	void GetPaperTotals(int32& OutScore, int32& OutX, int32& OutHits) const;

	/** Changes whenever anything on the monitor would change. */
	int32 GetRevision() const { return Revision; }
	FHoldoverScoreChanged OnChanged;

	/** A shot with no hit after this many seconds is a miss. */
	float MissAfter = 2.5f;

	/** A pause this long between shots starts a new string. */
	float StringGap = 5.f;

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** The oldest shot still in the air (or one just written off as a miss). */
	FHoldoverShotRecord* MatchShot(float Now);
	void Changed();
	float Now() const;

	TArray<FHoldoverShotRecord> Shots;
	TWeakObjectPtr<AHoldoverPaperTarget> ActivePaper;
	TArray<TWeakObjectPtr<AHoldoverSteelTarget>> Steel;
	TArray<TWeakObjectPtr<AHoldoverPaperTarget>> Paper;
	int32 StringShots = 0;
	float StringStart = 0.f;
	float LastShotTime = -100.f;
	int32 Revision = 0;
};
