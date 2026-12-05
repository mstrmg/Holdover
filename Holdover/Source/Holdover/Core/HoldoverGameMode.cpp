#include "Core/HoldoverGameMode.h"

#include "Engine/World.h"
#include "Environment/HoldoverEnvironment.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Player/HoldoverCharacter.h"
#include "Player/HoldoverPlayerController.h"
#include "Range/HoldoverWoodsRange.h"
#include "Range/HoldoverRangeBuilder.h"
#include "Weapons/HoldoverDebrisSubsystem.h"
#include "Weapons/HoldoverLoosePiece.h"

AHoldoverGameMode::AHoldoverGameMode()
{
	DefaultPawnClass = AHoldoverCharacter::StaticClass();
	PlayerControllerClass = AHoldoverPlayerController::StaticClass();
	HUDClass = nullptr;
}

void AHoldoverGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	const FString RangeOption = UGameplayStatics::ParseOption(Options, TEXT("Range"));
	if (RangeOption.Equals(TEXT("Gray"), ESearchCase::IgnoreCase) || RangeOption.Equals(TEXT("Grey"), ESearchCase::IgnoreCase))
	{
		bForestRange = false;
	}
	else if (RangeOption.Equals(TEXT("Forest"), ESearchCase::IgnoreCase))
	{
		bForestRange = true;
	}
}

AHoldoverRangeBuilder* AHoldoverGameMode::EnsureRange()
{
	if (Range)
	{
		return Range;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AHoldoverRangeBuilder> It(World); It; ++It)
	{
		Range = *It;
		return Range;
	}
	if (!bAutoBuildRange)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* RangeClass = bForestRange ? AHoldoverWoodsRange::StaticClass() : AHoldoverRangeBuilder::StaticClass();
	Range = World->SpawnActor<AHoldoverRangeBuilder>(RangeClass, FVector::ZeroVector, FRotator::ZeroRotator, Params);
	return Range;
}

void AHoldoverGameMode::EnsureEnvironment()
{
	// Time of day, weather and the sounds of the woods (one per world; a level can place its own).
	UWorld* World = GetWorld();
	if (!World || AHoldoverEnvironment::Get(World))
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	World->SpawnActor<AHoldoverEnvironment>(AHoldoverEnvironment::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
}

AActor* AHoldoverGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// A level with its own Player Start uses it. The engine's empty Entry map (where the game builds its ranges)
	// carries a stray Player Start of its own at (55, 79): that one is ignored, or you would start half a metre past
	// the firing line with the bench behind you.
	UWorld* World = GetWorld();
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (It->GetOutermost()->GetName().Contains(TEXT("/Engine/")))
		{
			continue;
		}
		return *It;
	}

	// Otherwise stand at the built range's firing line.
	if (AHoldoverRangeBuilder* R = EnsureRange())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform At = R->GetFiringPosition();
		return World->SpawnActor<APlayerStart>(APlayerStart::StaticClass(), At.GetLocation(), At.Rotator(), Params);
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void AHoldoverGameMode::StartPlay()
{
	EnsureRange();
	EnsureEnvironment();
	Super::StartPlay();
}

void AHoldoverGameMode::ResetRange()
{
	if (Range)
	{
		Range->ResetTargets();
	}
	if (UWorld* World = GetWorld())
	{
		if (UHoldoverDebrisSubsystem* Debris = World->GetSubsystem<UHoldoverDebrisSubsystem>())
		{
			Debris->ClearAll();
		}
		for (TActorIterator<AHoldoverLoosePiece> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
}
