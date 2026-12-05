#include "Range/HoldoverRangeBuilder.h"

#include "Ballistics/HoldoverAtmosphere.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/HoldoverShapes.h"
#include "Core/HoldoverTypes.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Range/HoldoverPaperTarget.h"
#include "Range/HoldoverSteelTarget.h"
#include "Scoring/HoldoverScoreMonitor.h"
#include "Scoring/HoldoverScoreSubsystem.h"

AHoldoverRangeBuilder::AHoldoverRangeBuilder()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

FTransform AHoldoverRangeBuilder::GetFiringPosition() const
{
	// Capsule centre about 1 m up; the character drops onto the ground.
	return FTransform(GetActorRotation(), GetActorTransform().TransformPosition(FVector(-150.f, 0.f, 100.f)));
}

void AHoldoverRangeBuilder::BeginPlay()
{
	Super::BeginPlay();
	if (bSpawnLightingIfMissing)
	{
		SpawnLightingIfMissing();
	}
	BuildGeometry();
	ConfigureAtmosphere();
	SpawnTargets();
	SpawnSteel();
	SpawnMonitor();
}

void AHoldoverRangeBuilder::ConfigureAtmosphere()
{
	UWorld* World = GetWorld();
	UHoldoverAtmosphereSubsystem* Atmos = World ? World->GetSubsystem<UHoldoverAtmosphereSubsystem>() : nullptr;
	if (!Atmos)
	{
		return;
	}
	FHoldoverSite Site = Atmos->GetSite();
	Site.GroundZ = GetActorLocation().Z;
	Site.CanopyShelter = CanopyShelter;
	Site.CanopyHeightM = CanopyHeightM;
	// Heading and latitude belong to the weather system (it knows where the sun is); only force them here when asked.
	// World +X heading: the range's downrange heading, minus however the range actor is turned in the world.
	if (bSetCompassHeading)
	{
		Site.WorldXHeadingDeg = DownrangeHeadingDeg - GetActorRotation().Yaw;
	}
	Atmos->SetSite(Site);

	// Wind near the ground follows the terrain: give the air the range's ground height (world cm).
	TWeakObjectPtr<AHoldoverRangeBuilder> Self(this);
	Atmos->SetGroundHeightFunction([Self](float X, float Y) -> float
	{
		if (!Self.IsValid())
		{
			return 0.f;
		}
		const FTransform& T = Self->GetActorTransform();
		const FVector Local = T.InverseTransformPosition(FVector(X, Y, 0.f));
		return static_cast<float>(T.TransformPosition(FVector(Local.X, Local.Y, Self->TargetGroundZ(Local.X, Local.Y))).Z);
	});
}

void AHoldoverRangeBuilder::EndPlay(const EEndPlayReason::Type Reason)
{
	for (AActor* A : SpawnedHelpers)
	{
		if (IsValid(A))
		{
			A->Destroy();
		}
	}
	for (AHoldoverPaperTarget* T : Targets)
	{
		if (IsValid(T))
		{
			T->Destroy();
		}
	}
	for (AHoldoverSteelTarget* S : Steel)
	{
		if (IsValid(S))
		{
			S->Destroy();
		}
	}
	if (IsValid(Monitor))
	{
		Monitor->Destroy();
	}
	Super::EndPlay(Reason);
}

void AHoldoverRangeBuilder::BuildGeometry()
{
	UStaticMesh* Cube = HoldoverShapes::Cube();
	const float Len = RangeLength * 100.f;
	const float Wid = RangeWidth * 100.f;
	const float Behind = 1500.f; // ground behind the firing line

	auto Block = [&](const FVector& Loc, const FVector& Size, const FLinearColor& Color, const FRotator& Rot = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = HoldoverShapes::AddShape(this, Root, Cube, Loc, Rot, Size, Color, true);
		if (C)
		{
			C->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
		}
		return C;
	};

	// Ground slab, top at Z = 0.
	Block(FVector((Len - Behind) * 0.5f, 0.f, -25.f), FVector(Len + Behind + 1000.f, Wid + 2000.f, 50.f), HoldoverShapes::Ground);

	// Side walls (3 m high) along the lane.
	for (float Side : { -1.f, 1.f })
	{
		Block(FVector(Len * 0.5f, Side * (Wid * 0.5f + 50.f), 150.f), FVector(Len + 400.f, 100.f, 300.f), HoldoverShapes::Wall);
	}

	// Backstop berm: a tall earth wall with a sloped face.
	Block(FVector(Len + 400.f, 0.f, 400.f), FVector(800.f, Wid + 200.f, 800.f), HoldoverShapes::Berm);
	Block(FVector(Len - 150.f, 0.f, 120.f), FVector(500.f, Wid + 200.f, 400.f), HoldoverShapes::Berm, FRotator(-35.f, 0.f, 0.f));

	// Firing line: a white stripe across the lane at X = 0.
	HoldoverShapes::AddShape(this, Root, Cube, FVector(0.f, 0.f, 0.3f), FRotator::ZeroRotator, FVector(10.f, Wid, 0.6f), HoldoverShapes::White, false);

	// Shooting bench at the firing line, to the right of the shooter.
	Block(FVector(-30.f, 110.f, 88.f), FVector(70.f, 140.f, 5.f), HoldoverShapes::Wood);
	for (float Dx : { -55.f, -5.f })
	{
		for (float Dy : { 50.f, 170.f })
		{
			Block(FVector(Dx, Dy, 43.f), FVector(6.f, 6.f, 86.f), HoldoverShapes::Wood);
		}
	}

	// Distance posts on the left side of the lane, with a white band per 5 m.
	for (float D : TargetDistances)
	{
		const float X = D * 100.f;
		Block(FVector(X, -Wid * 0.5f + 60.f, 75.f), FVector(10.f, 10.f, 150.f), HoldoverShapes::Wood);
		const int32 Bands = FMath::Max(1, FMath::RoundToInt(D / 5.f));
		for (int32 b = 0; b < FMath::Min(Bands, 10); ++b)
		{
			HoldoverShapes::AddShape(this, Root, Cube, FVector(X - 5.5f, -Wid * 0.5f + 60.f, 140.f - b * 9.f),
				FRotator::ZeroRotator, FVector(1.f, 10.5f, 4.f), HoldoverShapes::White, false);
		}
	}
}

void AHoldoverRangeBuilder::SpawnTargets()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const int32 Count = TargetDistances.Num();
	for (int32 i = 0; i < Count; ++i)
	{
		const float X = TargetDistances[i] * 100.f;
		// Spread targets across the lane so near ones do not hide far ones.
		const float Y = (i - (Count - 1) * 0.5f) * TargetSpacing;
		const FVector Loc = GetActorTransform().TransformPosition(FVector(X, Y, TargetGroundZ(X, Y)));
		// Target's +X faces the shooter.
		const FRotator Rot = (GetActorRotation().Quaternion() * FRotator(0.f, 180.f, 0.f).Quaternion()).Rotator();

		const FTransform At(Rot, Loc);
		if (AHoldoverPaperTarget* T = World->SpawnActorDeferred<AHoldoverPaperTarget>(AHoldoverPaperTarget::StaticClass(), At, this, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			T->DistanceM = TargetDistances[i];
			T->Label = FString::Printf(TEXT("Paper %.0f m"), TargetDistances[i]);
			T->FinishSpawning(At);
			Targets.Add(T);
			if (UHoldoverScoreSubsystem* Score = World->GetSubsystem<UHoldoverScoreSubsystem>())
			{
				Score->RegisterPaper(T);
			}
		}
	}
}

void AHoldoverRangeBuilder::ResetTargets()
{
	for (AHoldoverPaperTarget* T : Targets)
	{
		if (IsValid(T))
		{
			T->ResetPaper();
		}
	}
	for (AHoldoverSteelTarget* S : Steel)
	{
		if (IsValid(S))
		{
			S->ResetSteel();
		}
	}
	if (UHoldoverScoreSubsystem* Score = GetWorld() ? GetWorld()->GetSubsystem<UHoldoverScoreSubsystem>() : nullptr)
	{
		Score->ResetAll();
	}
}

void AHoldoverRangeBuilder::DefaultSteelLayout(TArray<FHoldoverSteelPlacement>& Out) const
{
	// Gray range: paper at 5-50 m spread from 4 m left to 4 m right. Steel sits where no line of sight to paper
	// passes: a plate rack right at 12 m, two poppers left at 18 m, three hanging plates right at 30 m and a
	// big plate far left at 50 m.
	auto Add = [&Out](EHoldoverSteelKind Kind, float D, float Side, int32 Count, TArray<float> Sizes, const TCHAR* Name)
	{
		FHoldoverSteelPlacement& P = Out.AddDefaulted_GetRef();
		P.Kind = Kind;
		P.DistanceM = D;
		P.SideM = Side;
		P.Count = Count;
		P.Sizes = MoveTemp(Sizes);
		P.Name = Name;
	};
	Add(EHoldoverSteelKind::PlateRack, 12.f, 5.8f, 6, {}, TEXT("Plate rack"));
	Add(EHoldoverSteelKind::Popper, 18.f, -4.0f, 2, {}, TEXT("Poppers"));
	Add(EHoldoverSteelKind::HangingPlates, 30.f, 8.f, 3, { 20.3f, 25.4f, 30.5f }, TEXT("Plates"));
	Add(EHoldoverSteelKind::HangingPlates, 50.f, -8.f, 1, { 45.7f }, TEXT("Gong"));
}

void AHoldoverRangeBuilder::SpawnSteel()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	TArray<FHoldoverSteelPlacement> Layout = SteelLayout;
	if (Layout.Num() == 0)
	{
		DefaultSteelLayout(Layout);
	}
	// Steel faces the shooter like the paper (+X toward the firing line).
	const FRotator Rot = (GetActorRotation().Quaternion() * FRotator(0.f, 180.f, 0.f).Quaternion()).Rotator();
	UHoldoverScoreSubsystem* Score = World->GetSubsystem<UHoldoverScoreSubsystem>();
	for (const FHoldoverSteelPlacement& P : Layout)
	{
		const float X = P.DistanceM * 100.f, Y = P.SideM * 100.f;
		const FTransform At(Rot, GetActorTransform().TransformPosition(FVector(X, Y, TargetGroundZ(X, Y))));
		AHoldoverSteelTarget* S = World->SpawnActorDeferred<AHoldoverSteelTarget>(AHoldoverSteelTarget::StaticClass(), At, this, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!S)
		{
			continue;
		}
		S->Kind = P.Kind;
		S->DistanceM = P.DistanceM;
		S->Label = FString::Printf(TEXT("%s %.0f m"), *P.Name, P.DistanceM);
		switch (P.Kind)
		{
		case EHoldoverSteelKind::HangingPlates:
			if (P.Sizes.Num() > 0)
			{
				S->PlateSizes = P.Sizes;
			}
			if (P.BarHeight > 0.f)
			{
				S->BarHeight = P.BarHeight;
			}
			break;
		case EHoldoverSteelKind::Popper:
			S->PopperCount = FMath::Max(1, P.Count);
			break;
		case EHoldoverSteelKind::PlateRack:
			S->RackPlates = FMath::Max(1, P.Count);
			break;
		}
		S->GroundHeightAt = [this](const FVector& World)
		{
			const FTransform& T = GetActorTransform();
			const FVector L = T.InverseTransformPosition(World);
			return T.TransformPosition(FVector(L.X, L.Y, TargetGroundZ(L.X, L.Y))).Z;
		};
		S->FinishSpawning(At);
		Steel.Add(S);
		if (Score)
		{
			Score->RegisterSteel(S);
		}
	}
}

FTransform AHoldoverRangeBuilder::MonitorTransform() const
{
	// On the shooting bench to the shooter's right (bench top 90.5 cm, X -65..5, Y 40..180), at its corner nearest
	// you (you stand at X -150, Y 0). It turns to face your eyes once you are in the game.
	const FVector At(-50.f, 58.f, TargetGroundZ(-50.f, 58.f) + 90.5f);
	const FVector Eye(-138.f, 0.f, 0.f);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Eye.Y - At.Y, Eye.X - At.X));
	return FTransform(FRotator(0.f, Yaw, 0.f), At);
}

void AHoldoverRangeBuilder::SpawnMonitor()
{
	UWorld* World = GetWorld();
	if (!World || !bScoreMonitor)
	{
		return;
	}
	const FTransform At = MonitorTransform() * GetActorTransform();
	Monitor = World->SpawnActorDeferred<AHoldoverScoreMonitor>(AHoldoverScoreMonitor::StaticClass(), At, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Monitor)
	{
		Monitor->ScreenBrightness = MonitorBrightness;
		Monitor->FinishSpawning(At);
	}
}

bool AHoldoverRangeBuilder::LevelHasSun() const
{
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			return true;
		}
	}
	return false;
}

void AHoldoverRangeBuilder::SpawnLightingIfMissing()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (LevelHasSun())
	{
		return; // the level already has its own lighting
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Sun. The light shines along its +X, so pitch it down by the elevation.
	const FRotator SunRot(-SunElevation, SunAzimuth, 0.f);
	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.f, 0.f, 1000.f), SunRot, Params))
	{
		Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			L->SetIntensity(10.f); // lux; auto exposure adapts
			L->SetAtmosphereSunLight(true);
			L->SetDynamicShadowCascades(4);
		}
		SpawnedHelpers.Add(Sun);
	}

	if (ASkyAtmosphere* Sky = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		SpawnedHelpers.Add(Sky);
	}

	if (ASkyLight* SkyLight = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0.f, 0.f, 500.f), FRotator::ZeroRotator, Params))
	{
		SkyLight->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (USkyLightComponent* C = SkyLight->GetLightComponent())
		{
			C->bRealTimeCapture = true;
			C->SetIntensity(1.f);
			C->MarkRenderStateDirty();
			C->RecaptureSky();
		}
		SpawnedHelpers.Add(SkyLight);
	}

	if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		if (UExponentialHeightFogComponent* F = Fog->GetComponent())
		{
			F->SetFogDensity(0.01f);
			F->SetVolumetricFog(true);
		}
		SpawnedHelpers.Add(Fog);
	}
}
