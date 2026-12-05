#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HoldoverTargetShots.generated.h"

class ACameraActor;
class AHoldoverSteelTarget;

/**
 * Check run for the targets and the scoring monitor: holdover.TargetShots 1 (quit at the end) or 2 (stay).
 * Hides the player, then for every steel target: photographs it, shoots it with test 9 mm bullets (a popper also
 * gets a low hit that must not drop it), photographs the hit, the swing or fall and the result. Shoots a group into
 * the 10 m paper and one shot over the berm (a miss), photographs the monitor up close and from the eyes, presses
 * the range reset and photographs everything again. Pictures: Saved/Screenshots/targets/*.png. Each step and every
 * plate's state is written to the log with [Holdover] TargetShots, and to Saved/Screenshots/targets/report.txt.
 */
UCLASS()
class HOLDOVER_API UHoldoverTargetShots : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FStep
	{
		float Wait = 0.f;            // seconds after the previous step
		TFunction<void()> Do;
	};

	void Start();
	void Then(float Wait, TFunction<void()> Do) { Steps.Add({ Wait, MoveTemp(Do) }); }
	void View(const FVector& From, const FVector& LookAt, float Fov);
	void Picture(const FString& Name);
	void Fire(const FVector& Target, const FVector& From);
	void Note(const FString& Line);
	void LogSteel(AHoldoverSteelTarget* Target, const FString& When);
	void LogScore(const FString& When);
	void AddSteelSteps(int32 Index, AHoldoverSteelTarget* Target);
	void Finish();

	TArray<FStep> Steps;
	TArray<FString> PendingPictures; // taken one per frame: a second request in the same frame is dropped
	bool bLoggedSpawn = false;
	TArray<FString> Report;
	int32 Next = 0;
	float Clock = 0.f;
	bool bStarted = false;
	bool bDone = false;
	FVector EyePos = FVector::ZeroVector;
	FRotator EyeRot = FRotator::ZeroRotator;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;
};
