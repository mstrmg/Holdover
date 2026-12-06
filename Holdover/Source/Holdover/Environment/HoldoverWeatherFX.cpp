#include "Environment/HoldoverWeatherFX.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Environment/HoldoverEnvironment.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const TCHAR* SphereMesh = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* CylinderMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* PlaneMesh = TEXT("/Engine/BasicShapes/Plane.Plane");
	// 0 at A, 1 at B, smooth between; works for falling ranges too (A > B), which FMath::SmoothStep does not.
	float FxSmooth(float A, float B, float X) { return A <= B ? FMath::SmoothStep(A, B, X) : 1.f - FMath::SmoothStep(B, A, X); }

	template <typename T>
	T* LoadByPath(const TCHAR* Path)
	{
		return Cast<T>(StaticLoadObject(T::StaticClass(), nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
}

UHoldoverWeatherFX::UHoldoverWeatherFX()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UStaticMeshComponent* UHoldoverWeatherFX::MakeMesh(const TCHAR* Mesh, const TCHAR* Material, bool bDynamic, TArray<TObjectPtr<UMaterialInstanceDynamic>>* OutMids)
{
	UStaticMesh* SM = LoadByPath<UStaticMesh>(Mesh);
	UMaterialInterface* M = LoadByPath<UMaterialInterface>(Material);
	if (!SM || !M)
	{
		return nullptr;
	}
	AActor* Owner = GetOwner();
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetStaticMesh(SM);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->bReceivesDecals = false;
	C->SetGenerateOverlapEvents(false);
	C->SetupAttachment(Owner->GetRootComponent());
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	if (bDynamic)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(M, this);
		C->SetMaterial(0, MID);
		if (OutMids) { OutMids->Add(MID); }
	}
	else
	{
		C->SetMaterial(0, M);
	}
	C->RegisterComponent();
	Owner->AddInstanceComponent(C);
	return C;
}

void UHoldoverWeatherFX::Start(AHoldoverEnvironment* InEnv)
{
	Env = InEnv;
	AActor* Owner = GetOwner();

	// The sky: a huge sphere drawn as part of the sky (also seen by the sky light, so grey clouds give grey light).
	SkyDome = MakeMesh(SphereMesh, TEXT("/Game/Environment/M_SkyDome.M_SkyDome"), false, nullptr);
	if (SkyDome)
	{
		SkyDome->SetWorldScale3D(FVector(60000.f)); // 30 km across... and then some
		SkyDome->bVisibleInRealTimeSkyCaptures = true;
		SkyDome->SetTranslucentSortPriority(-100);
		SkyDome->SetBoundsScale(1.f);
	}

	RainNear = MakeMesh(CylinderMesh, TEXT("/Game/Environment/MI_RainNear.MI_RainNear"), true, &RainMats);
	RainFar = MakeMesh(CylinderMesh, TEXT("/Game/Environment/MI_RainFar.MI_RainFar"), true, &RainMats);
	if (RainNear) { RainNear->SetWorldScale3D(FVector(7.f, 7.f, 24.f)); RainNear->SetVisibility(false); }
	if (RainFar) { RainFar->SetWorldScale3D(FVector(22.f, 22.f, 32.f)); RainFar->SetVisibility(false); }

	BuildDrips(Env->GetState());

	// Falling leaves and fireflies: small instanced cards, moved by hand each frame.
	auto MakeInstances = [&](const TCHAR* Mesh, const TCHAR* Material) -> UInstancedStaticMeshComponent*
	{
		UStaticMesh* SM = LoadByPath<UStaticMesh>(Mesh);
		UMaterialInterface* M = LoadByPath<UMaterialInterface>(Material);
		if (!SM || !M)
		{
			return nullptr;
		}
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
		C->SetStaticMesh(SM);
		C->SetMaterial(0, M);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetNumCustomDataFloats(1);
		C->SetupAttachment(Owner->GetRootComponent());
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->RegisterComponent();
		Owner->AddInstanceComponent(C);
		return C;
	};
	LeafMesh = MakeInstances(PlaneMesh, TEXT("/Game/Environment/M_FallingLeaf.M_FallingLeaf"));
	if (LeafMesh)
	{
		Leaves.SetNum(MaxLeaves);
		TArray<FTransform> Hidden;
		Hidden.Init(FTransform(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector::ZeroVector), MaxLeaves);
		LeafMesh->AddInstances(Hidden, false, true);
	}
	FlyMesh = MakeInstances(SphereMesh, TEXT("/Game/Environment/M_Firefly.M_Firefly"));
	if (FlyMesh)
	{
		Flies.SetNum(Fireflies);
		TArray<FTransform> Hidden;
		Hidden.Init(FTransform(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector::ZeroVector), Fireflies);
		FlyMesh->AddInstances(Hidden, false, true);
		for (FFly& F : Flies)
		{
			F.Phase = FMath::FRandRange(0.f, 6.f);
			F.Period = FMath::FRandRange(5.2f, 6.6f);
			F.Speed = FMath::FRandRange(15.f, 45.f);
			F.Heading = FMath::FRandRange(0.f, 360.f);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Weather FX: sky %s, rain %s, roof drips %d, leaves %s, fireflies %s."),
		SkyDome ? TEXT("yes") : TEXT("missing"), RainNear ? TEXT("yes") : TEXT("missing"), Drips.Num(),
		LeafMesh ? TEXT("yes") : TEXT("missing"), FlyMesh ? TEXT("yes") : TEXT("missing"));
}

float UHoldoverWeatherFX::GroundZ(const FVector& At) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverWeatherGround), false);
	if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, At.Z + 3000.f), FVector(At.X, At.Y, At.Z - 8000.f), ECC_WorldStatic, Q))
	{
		return Hit.ImpactPoint.Z;
	}
	return At.Z - 165.f;
}

void UHoldoverWeatherFX::BuildDrips(const FHoldoverEnvState& S)
{
	// Water running off the shelter roof: a curtain of drips along its front and back edges. The roof is only
	// known once the environment has looked round the range (after Start), so this is tried again each frame.
	if (bDripsBuilt || !S.Roof.IsValid)
	{
		return;
	}
	bDripsBuilt = true;
	{
		const float Ground = GroundZ(FVector(S.Roof.GetCenter().X, S.Roof.GetCenter().Y, S.Roof.Min.Z));
		for (const float X : { S.Roof.Max.X - 2.f, S.Roof.Min.X + 2.f })
		{
			const float Top = (X > S.Roof.GetCenter().X ? S.Roof.Max.Z - 20.f : S.Roof.Min.Z + 40.f);
			if (UStaticMeshComponent* D = MakeMesh(PlaneMesh, TEXT("/Game/Environment/MI_RoofDrips.MI_RoofDrips"), true, &DripMats))
			{
				const float H = FMath::Max(100.f, Top - Ground);
				D->SetWorldLocationAndRotation(FVector(X, S.Roof.GetCenter().Y, Ground + H * 0.5f), FRotator(90.f, 0.f, 0.f));
				D->SetWorldScale3D(FVector(H / 100.f, S.Roof.GetSize().Y / 100.f, 1.f));
				D->SetVisibility(false);
				Drips.Add(D);
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Weather FX: roof drips %d along the shelter's edges."), Drips.Num());
}

void UHoldoverWeatherFX::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Env)
	{
		return;
	}
	Clock += DeltaTime;
	const FHoldoverEnvState& S = Env->GetState();
	BuildDrips(S);
	UpdateSky(S);
	UpdateRain(S, DeltaTime);
	UpdateLeaves(S, DeltaTime);
	UpdateFireflies(S, DeltaTime);
}

void UHoldoverWeatherFX::UpdateSky(const FHoldoverEnvState& S)
{
	if (SkyDome)
	{
		SkyDome->SetWorldLocation(S.Ears);
	}
}

void UHoldoverWeatherFX::UpdateRain(const FHoldoverEnvState& S, float DeltaTime)
{
	// The shells sit on the eye and lean into the wind the drops are blown by (they fall at about 9 m/s).
	const FVector Wind = Env->WindAt(S.Ears + FVector(0.f, 0.f, 600.f));
	const FVector Fall = FVector(Wind.X, Wind.Y, -900.f);
	const FQuat Lean = FQuat::FindBetweenNormals(FVector::UpVector, (-Fall).GetSafeNormal());
	const bool bRain = S.Rain > 0.01f;
	for (UStaticMeshComponent* C : { RainNear.Get(), RainFar.Get() })
	{
		if (!C)
		{
			continue;
		}
		C->SetVisibility(bRain);
		if (bRain)
		{
			C->SetWorldLocationAndRotation(S.Ears + FVector(0.f, 0.f, 300.f), Lean);
		}
	}
	for (UMaterialInstanceDynamic* M : RainMats)
	{
		M->SetScalarParameterValue(TEXT("Amount"), S.Rain * RainOpacity);
	}

	// Roof drips: as much as it rains, then a fading trickle while the roof is still wet.
	const float Target = FMath::Max(S.Rain, 0.25f * FxSmooth(0.35f, 1.f, S.Wetness) * (1.f - S.Rain));
	DripAmount = FMath::FInterpTo(DripAmount, Target, DeltaTime, 0.3f);
	for (UStaticMeshComponent* D : Drips)
	{
		D->SetVisibility(DripAmount > 0.01f);
	}
	for (UMaterialInstanceDynamic* M : DripMats)
	{
		M->SetScalarParameterValue(TEXT("Amount"), DripAmount);
	}
}

void UHoldoverWeatherFX::UpdateLeaves(const FHoldoverEnvState& S, float DeltaTime)
{
	if (!LeafMesh)
	{
		return;
	}
	// A summer wood lets very few leaves go: a yellowed one now and then, more in gusts, many in a storm.
	const float Gusting = FMath::Max(0.f, S.CanopyWind * (S.GustHere - 0.35f));
	LeafDebt += DeltaTime * (LeavesCalm + LeavesPerGust * Gusting + 0.4f * S.Rain * S.Look.Gustiness);
	while (LeafDebt >= 1.f)
	{
		LeafDebt -= 1.f;
		for (FLeaf& L : Leaves)
		{
			if (L.bActive)
			{
				continue;
			}
			// Let go from the crowns upwind of the eye, so they drift past in view.
			const FVector Up = -S.WindDir * FMath::FRandRange(0.f, 900.f);
			const FVector Around = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(200.f, 1800.f);
			FVector P = S.Ears + Up + Around;
			L.GroundZ = GroundZ(P);
			P.Z = FMath::Max(L.GroundZ + FMath::FRandRange(700.f, 1600.f), S.Ears.Z + 300.f);
			L.Pos = P;
			L.Vel = FVector(0.f, 0.f, -60.f);
			L.Spin = FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f));
			L.Rate = FRotator(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-260.f, 260.f));
			L.Phase = FMath::FRandRange(0.f, 6.f);
			L.Swing = FMath::FRandRange(20.f, 60.f);
			L.Size = FMath::FRandRange(0.05f, 0.09f);
			L.Kind = FMath::RandRange(0, 3);
			L.Landed = -1.f;
			L.bActive = true;
			LeafMesh->SetCustomDataValue(&L - Leaves.GetData(), 0, static_cast<float>(L.Kind), false);
			break;
		}
	}

	TArray<FTransform> Xf;
	Xf.SetNum(Leaves.Num());
	for (int32 i = 0; i < Leaves.Num(); ++i)
	{
		FLeaf& L = Leaves[i];
		if (!L.bActive)
		{
			Xf[i] = FTransform(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector::ZeroVector);
			continue;
		}
		if (L.Landed < 0.f)
		{
			// Drag pulls the leaf toward the wind; it falls at under a metre and a half a second, rocking side to side.
			const FVector W = Env->WindAt(L.Pos);
			L.Vel += (FVector(W.X, W.Y, -110.f) - L.Vel) * FMath::Min(1.f, DeltaTime * 2.2f);
			L.Phase += DeltaTime * 3.1f;
			const FVector Side = FVector::CrossProduct(L.Vel.GetSafeNormal2D(), FVector::UpVector);
			L.Pos += L.Vel * DeltaTime + Side * FMath::Cos(L.Phase) * L.Swing * DeltaTime * 3.f;
			L.Pos.Z += FMath::Sin(L.Phase * 2.f) * 18.f * DeltaTime;
			L.Spin += L.Rate * DeltaTime;
			if (L.Pos.Z <= L.GroundZ + 1.5f)
			{
				L.Pos.Z = L.GroundZ + 1.f;
				L.Landed = 0.f;
				L.Spin = FRotator(FMath::FRandRange(-8.f, 8.f), L.Spin.Yaw, FMath::FRandRange(-8.f, 8.f));
			}
			// Gone too far to matter.
			if (FVector::Dist2D(L.Pos, S.Ears) > 6000.f)
			{
				L.bActive = false;
			}
		}
		else
		{
			L.Landed += DeltaTime;
			if (L.Landed > LeafLife)
			{
				L.bActive = false;
			}
		}
		const float Fade = L.Landed > LeafLife - 3.f ? FMath::Clamp((LeafLife - L.Landed) / 3.f, 0.f, 1.f) : 1.f;
		Xf[i] = L.bActive ? FTransform(L.Spin, L.Pos, FVector(L.Size * Fade)) : FTransform(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector::ZeroVector);
	}
	LeafMesh->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
}

void UHoldoverWeatherFX::UpdateFireflies(const FHoldoverEnvState& S, float DeltaTime)
{
	if (!FlyMesh)
	{
		return;
	}
	// Fireflies (Photinus) come out after sunset on warm, still, dry summer evenings and fade out before midnight.
	const float AfterSunset = FxSmooth(-1.f, -6.f, S.SunElevation) * (S.Hours > 12.f ? 1.f : 0.f);
	const float Late = 1.f - FxSmooth(22.5f, 23.9f, S.Hours);
	const float Weather = (1.f - FxSmooth(0.f, 0.15f, S.Rain)) * (1.f - FxSmooth(2.5f, 5.f, S.WindMean));
	const float Active = AfterSunset * Late * Weather;
	const int32 Showing = FMath::RoundToInt(Flies.Num() * Active);

	TArray<FTransform> Xf;
	Xf.SetNum(Flies.Num());
	for (int32 i = 0; i < Flies.Num(); ++i)
	{
		FFly& F = Flies[i];
		if (i >= Showing)
		{
			Xf[i] = FTransform(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector::ZeroVector);
			continue;
		}
		if (F.Home.IsZero() || FVector::Dist2D(F.Home, S.Ears) > 3500.f)
		{
			FVector P = S.Ears + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(400.f, 2800.f);
			P.Z = GroundZ(P) + FMath::FRandRange(40.f, 220.f);
			F.Home = F.Pos = P;
		}
		// Slow wandering flight, then the flash: a half-second glow while the beetle swoops up (the "J").
		F.Heading += FMath::FRandRange(-60.f, 60.f) * DeltaTime;
		F.Pos += FRotator(0.f, F.Heading, 0.f).Vector() * F.Speed * DeltaTime;
		F.Pos += (F.Home - F.Pos) * 0.05f * DeltaTime;
		F.Phase += DeltaTime;
		if (F.Phase > F.Period)
		{
			F.Phase -= F.Period;
			F.Period = FMath::FRandRange(5.f, 7.f);
		}
		const float T = F.Phase;
		const float Glow = T < 0.55f ? FMath::Sin(T / 0.55f * UE_PI) : 0.f;
		F.Pos.Z += (T < 0.55f ? 60.f : -5.f) * DeltaTime;
		FlyMesh->SetCustomDataValue(i, 0, Glow, false);
		Xf[i] = FTransform(FQuat::Identity, F.Pos, FVector(0.012f));
	}
	FlyMesh->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
}
