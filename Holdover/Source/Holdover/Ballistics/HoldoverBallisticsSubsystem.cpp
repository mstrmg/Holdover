#include "Ballistics/HoldoverBallisticsSubsystem.h"

#include "Ballistics/HoldoverAtmosphere.h"
#include "Ballistics/HoldoverBallisticsMath.h"
#include "Core/HoldoverBulletReceiver.h"
#include "Core/HoldoverDebug.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Holdover.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace HBM = HoldoverBallisticsMath;

namespace
{

	HBM::Vec3 ToVec(const FVector& V) { return HBM::Vec3(V.X, V.Y, V.Z); }
	FVector ToFVector(const HBM::Vec3& V) { return FVector(V.X, V.Y, V.Z); }

	/** Normally distributed random number (mean 0, deviation 1). */
	float RandNormal()
	{
		const float U1 = FMath::Max(FMath::FRand(), 1e-6f);
		const float U2 = FMath::FRand();
		return FMath::Sqrt(-2.f * FMath::Loge(U1)) * FMath::Cos(2.f * PI * U2);
	}

	/** Unit vector horizontally to the right of a direction (Unreal: +Y is right of +X seen from above). */
	FVector RightOf(const FVector& Dir)
	{
		const FVector R(-Dir.Y, Dir.X, 0.f);
		return R.SizeSquared() > 1e-8f ? R.GetUnsafeNormal() : FVector::RightVector;
	}

	/** Turns Dir up by an angle (radians), about the horizontal axis to its right. */
	FVector PitchUp(const FVector& Dir, float Radians)
	{
		FVector Up = FVector::UpVector - Dir * FVector::DotProduct(FVector::UpVector, Dir);
		if (!Up.Normalize())
		{
			return Dir;
		}
		return (Dir * FMath::Cos(Radians) + Up * FMath::Sin(Radians)).GetSafeNormal();
	}

	/** Zero angles are solved once per load, barrel, sight height and zero distance. */
	TMap<FString, float> ZeroCache;

	constexpr float BallisticsMoaToRad = PI / (180.f * 60.f);
}

TStatId UHoldoverBallisticsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHoldoverBallisticsSubsystem, STATGROUP_Tickables);
}

bool UHoldoverBallisticsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UHoldoverBallisticsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Atmosphere = Collection.InitializeDependency<UHoldoverAtmosphereSubsystem>();

	// How each surface (DefaultEngine.ini PhysicalSurfaces) treats bullets. Ricochet angles are the
	// grazing angles below which bullets tend to glance off rather than dig in.
	Surfaces.SetNum(SurfaceType_Max);
	FHoldoverSurfaceBallistics Ground; // unknown surfaces behave like packed earth
	Ground.RicochetAngleDeg = 7.f;  Ground.RicochetSpeedKeep = 0.45f; Ground.RicochetAngleScale = 1.4f;
	for (FHoldoverSurfaceBallistics& S : Surfaces)
	{
		S = Ground;
	}

	FHoldoverSurfaceBallistics& Paper = Surfaces[SurfaceType1];
	Paper.RicochetAngleDeg = 0.f; Paper.bPenetrable = true; Paper.StrengthPa = 2e6f; Paper.DensityKgM3 = 700.f; Paper.MaxThicknessCm = 3.f;

	FHoldoverSurfaceBallistics& Steel = Surfaces[SurfaceType2]; // hardened target steel: glances or shatters the bullet
	Steel.RicochetAngleDeg = 25.f; Steel.RicochetSpeedKeep = 0.65f; Steel.RicochetAngleScale = 0.6f;

	FHoldoverSurfaceBallistics& Wood = Surfaces[SurfaceType3]; // pine posts, logs, tree trunks
	Wood.RicochetAngleDeg = 4.f; Wood.RicochetSpeedKeep = 0.4f; Wood.RicochetAngleScale = 1.5f;
	Wood.bPenetrable = true; Wood.StrengthPa = 28e6f; Wood.DensityKgM3 = 500.f; Wood.MaxThicknessCm = 60.f;

	FHoldoverSurfaceBallistics& Dirt = Surfaces[SurfaceType4];
	Dirt.RicochetAngleDeg = 7.f; Dirt.RicochetSpeedKeep = 0.45f; Dirt.RicochetAngleScale = 1.4f;

	FHoldoverSurfaceBallistics& Gravel = Surfaces[SurfaceType5];
	Gravel.RicochetAngleDeg = 12.f; Gravel.RicochetSpeedKeep = 0.55f; Gravel.RicochetAngleScale = 1.0f;

	FHoldoverSurfaceBallistics& Grass = Surfaces[SurfaceType6];
	Grass.RicochetAngleDeg = 6.f; Grass.RicochetSpeedKeep = 0.45f; Grass.RicochetAngleScale = 1.4f;

	FHoldoverSurfaceBallistics& Stone = Surfaces[SurfaceType7]; // concrete and rock
	Stone.RicochetAngleDeg = 20.f; Stone.RicochetSpeedKeep = 0.6f; Stone.RicochetAngleScale = 0.5f;

	FHoldoverSurfaceBallistics& Brass = Surfaces[SurfaceType8]; // spent cases on the ground: knocked aside
	Brass.RicochetAngleDeg = 0.f; Brass.bPenetrable = true; Brass.StrengthPa = 1e5f; Brass.DensityKgM3 = 100.f; Brass.MaxThicknessCm = 3.f;
}

const FHoldoverSurfaceBallistics& UHoldoverBallisticsSubsystem::GetSurface(EPhysicalSurface Surface) const
{
	const int32 Index = static_cast<int32>(Surface);
	return Surfaces.IsValidIndex(Index) ? Surfaces[Index] : Surfaces[0];
}

// =====================================================================
// Launch
// =====================================================================

float UHoldoverBallisticsSubsystem::ComputeZeroAngle(const FHoldoverBulletSpec& Spec, float BarrelInches, float SightHeightCm, float GravityZ)
{
	const FString Key = FString::Printf(TEXT("%s|%.2f|%.2f|%.1f|%.3f|%.1f"), *Spec.LoadId.ToString(), BarrelInches, SightHeightCm,
		Spec.ZeroDistanceMeters, Spec.BallisticCoefficient, Spec.MuzzleVelocity);
	if (const float* Cached = ZeroCache.Find(Key))
	{
		return *Cached;
	}

	// The gun was zeroed once, on a standard day (15 C, sea level, no wind); the sights stay put after that.
	HBM::FFlight F;
	F.Model = Spec.DragModel == EHoldoverDragModel::G7 ? HBM::EDragModel::G7 : HBM::EDragModel::G1;
	F.BcKgM2 = Spec.BallisticCoefficient * HBM::KgM2PerLbIn2;
	F.AirDensity = 1.225;
	F.SoundSpeed = 340.3;
	F.Gravity = HBM::Vec3(0.0, 0.0, -FMath::Abs(GravityZ) / 100.0);
	const double Mv = Spec.GetMuzzleVelocity(BarrelInches, Spec.ReferenceTempC);
	const float Angle = static_cast<float>(HBM::SolveZeroElevation(F, Mv, SightHeightCm / 100.0, Spec.ZeroDistanceMeters));
	ZeroCache.Add(Key, Angle);
	return Angle;
}

float UHoldoverBallisticsSubsystem::RollMuzzleVelocity(const FHoldoverBulletSpec& Spec, float BarrelInches) const
{
	const float PowderTemp = Atmosphere ? Atmosphere->GetWeather().TemperatureC : Spec.ReferenceTempC;
	const float Mean = Spec.GetMuzzleVelocity(BarrelInches, PowderTemp);
	return FMath::Max(50.f, Mean + RandNormal() * Spec.MuzzleVelocitySD);
}

float UHoldoverBallisticsSubsystem::ComputeStability(const FHoldoverBulletSpec& Spec, const FHoldoverLaunch& Launch, float MuzzleVelocityMps) const
{
	if (Launch.TwistInches <= 0.f)
	{
		return 0.f;
	}
	const float TempC = Atmosphere ? Atmosphere->GetWeather().TemperatureC : 15.f;
	const float Pressure = Atmosphere ? Atmosphere->GetStationPressurePa() : 101325.f;
	return static_cast<float>(HBM::MillerStability(Spec.GetMassGrains(), Spec.DiameterMm / 25.4, Spec.BulletLengthMm / 25.4,
		Launch.TwistInches, MuzzleVelocityMps * HBM::FpsPerMps, TempC, Pressure));
}

void UHoldoverBallisticsSubsystem::FireBullet(const FHoldoverBulletSpec& Spec, const FHoldoverLaunch& Launch, const FVector& Origin,
	const FVector& Velocity, AActor* Shooter, const TArray<AActor*>& IgnoreActors)
{
	if (Bullets.Num() >= MaxBullets)
	{
		Bullets.RemoveAt(0);
	}

	FBullet& B = Bullets.AddDefaulted_GetRef();
	B.Position = Origin;
	B.Velocity = Velocity;
	B.DragModel = static_cast<uint8>(Spec.DragModel);
	B.BcKgM2 = Spec.BallisticCoefficient * static_cast<float>(HBM::KgM2PerLbIn2);
	B.MassKg = Spec.GetMassKg();
	B.DiameterCm = Spec.DiameterMm * 0.1f;
	B.MaxAge = Spec.MaxFlightTime;
	B.BulletType = Spec.BulletType;
	B.LoadId = Spec.LoadId;
	B.Caliber = Spec.Caliber;
	B.Shooter = Shooter;
	B.SpinSign = Launch.bRightHandTwist ? 1.f : -1.f;
	for (AActor* A : IgnoreActors)
	{
		B.Ignore.Add(A);
	}

	// Gyroscopic stability: a bullet spun too slowly for its length wobbles (loses some BC) or tumbles.
	const float SpeedMps = Velocity.Size() / 100.f;
	B.Stability = ComputeStability(Spec, Launch, SpeedMps);
	if (Launch.TwistInches > 0.f)
	{
		if (B.Stability < 1.f)
		{
			B.bTumbling = true;   // keyholes: flies sideways, slows fast, scatters wide
			B.DragScale = 2.5f;
			B.Velocity = FMath::VRandCone(B.Velocity.GetSafeNormal(), FMath::DegreesToRadians(0.6f)) * B.Velocity.Size();
		}
		else if (B.Stability < 1.4f)
		{
			B.DragScale = 1.f + (1.4f - B.Stability) * 0.25f;
		}

		// Aerodynamic jump: a crosswind at the muzzle tips a spinning bullet up or down.
		if (Atmosphere && !B.bTumbling)
		{
			const FVector Dir = B.Velocity.GetSafeNormal();
			const float CrossMps = FVector::DotProduct(Atmosphere->GetWindAt(Origin), RightOf(Dir)) / 100.f; // + = blowing to the right (from the left)
			const double LengthCal = Spec.BulletLengthMm / FMath::Max(Spec.DiameterMm, 1.f);
			const float JumpMoa = static_cast<float>(HBM::AeroJumpMoaPerMph(B.Stability, LengthCal) * CrossMps * HBM::MphPerMps) * B.SpinSign;
			B.Velocity = PitchUp(Dir, JumpMoa * BallisticsMoaToRad) * B.Velocity.Size();
		}
	}
}

// =====================================================================
// Flight
// =====================================================================

void UHoldoverBallisticsSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || Bullets.Num() == 0 || DeltaTime <= 0.f)
	{
		return;
	}

	const float GravityZ = World->GetGravityZ();
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime / MaxStep), 1, 64);
	const float Dt = DeltaTime / Steps;

	for (int32 i = Bullets.Num() - 1; i >= 0; --i)
	{
		bool bAlive = true;
		for (int32 s = 0; s < Steps && bAlive; ++s)
		{
			bAlive = StepBullet(Bullets[i], Dt, GravityZ);
		}
		if (!bAlive)
		{
			Bullets.RemoveAtSwap(i);
		}
	}
}

bool UHoldoverBallisticsSubsystem::StepBullet(FBullet& B, float Dt, float GravityZ)
{
	UWorld* World = GetWorld();

	B.Age += Dt;
	if (B.Age > B.MaxAge || B.Velocity.SizeSquared() < 1500.f * 1500.f)
	{
		return false;
	}

	// Physics in metres (HoldoverBallisticsMath): drag on the speed through the moving air, gravity, Coriolis.
	HBM::FFlight F;
	F.Model = B.DragModel == static_cast<uint8>(EHoldoverDragModel::G7) ? HBM::EDragModel::G7 : HBM::EDragModel::G1;
	F.BcKgM2 = B.BcKgM2;
	F.DragScale = B.DragScale;
	F.Gravity = HBM::Vec3(0.0, 0.0, GravityZ / 100.0);
	FVector Wind = FVector::ZeroVector;
	if (Atmosphere)
	{
		F.AirDensity = Atmosphere->GetAirDensity();
		F.SoundSpeed = Atmosphere->GetSpeedOfSound();
		Wind = Atmosphere->GetWindAt(B.Position) / 100.f;
		// Unreal's axes are left-handed, so the cross product comes out mirrored: flip the spin to get the true Coriolis push.
		F.EarthSpin = ToVec(-Atmosphere->GetEarthSpin());
	}

	HBM::Vec3 Move;
	HBM::Vec3 Vel = ToVec(B.Velocity / 100.f);
	HBM::Step(F, Move, Vel, ToVec(Wind), Dt);
	B.Velocity = ToFVector(Vel) * 100.f;

	FVector Start = B.Position;
	FVector End = B.Position + ToFVector(Move) * 100.f;

	// Spin drift: the spinning bullet slowly slides the way it spins (right for right-hand twist).
	if (!B.bTumbling && B.Stability > 0.f)
	{
		const float Drift = static_cast<float>(HBM::SpinDriftMetres(B.Stability, B.Age)) * 100.f;
		End += RightOf(B.Velocity.GetSafeNormal()) * ((Drift - B.SpinDriftDone) * B.SpinSign);
		B.SpinDriftDone = Drift;
	}
	B.DistanceM += FVector::Dist(Start, End) / 100.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(HoldoverBullet), /*bTraceComplex*/ true);
	Params.bReturnPhysicalMaterial = true;
	for (const TWeakObjectPtr<AActor>& A : B.Ignore)
	{
		if (A.IsValid())
		{
			Params.AddIgnoredActor(A.Get());
		}
	}

	for (int32 Guard = 0; Guard <= MaxPassThroughs + MaxRicochets; ++Guard)
	{
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_HoldoverBullet, Params);

		if (HoldoverDebug::Bullets())
		{
			const FColor C = B.Ricochets > 0 ? FColor::Purple : (B.bTumbling ? FColor::Yellow : (bHit ? FColor::Red : FColor::Orange));
			DrawDebugLine(World, Start, bHit ? Hit.ImpactPoint : End, C, false, 4.f, 0, 0.15f);
		}

		if (!bHit)
		{
			B.Position = End;
			return true;
		}

		const FVector Dir = (End - Start).GetSafeNormal();
		const FVector HitPoint = Hit.ImpactPoint;
		bool bNewPath = false;
		if (!HandleContact(B, Hit, Dir, Start, Params, bNewPath))
		{
			if (HoldoverDebug::Bullets())
			{
				DrawDebugPoint(World, HitPoint, 8.f, FColor::Red, false, 6.f);
			}
			return false;
		}

		if (bNewPath)
		{
			// Ricochet or exit: the bullet starts a fresh path from Start next step.
			B.Position = Start;
			return true;
		}

		// Carry on along the same path behind the thin object.
		if (FVector::DotProduct(End - Start, Dir) <= 0.f)
		{
			B.Position = Start;
			return true;
		}
	}

	B.Position = End;
	return true;
}

// =====================================================================
// Contacts
// =====================================================================

FHoldoverBulletImpact UHoldoverBallisticsSubsystem::MakeImpact(const FBullet& B, const FHitResult& Hit) const
{
	FHoldoverBulletImpact I;
	I.Hit = Hit;
	I.Velocity = B.Velocity;
	I.MassKg = B.MassKg;
	I.DiameterCm = B.DiameterCm;
	I.Shooter = B.Shooter;
	I.SpeedMps = B.Velocity.Size() / 100.f;
	I.EnergyJ = 0.5f * B.MassKg * I.SpeedMps * I.SpeedMps;
	I.MomentumNs = B.MassKg * I.SpeedMps;
	const FVector Dir = B.Velocity.GetSafeNormal();
	I.IncidenceDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-FVector::DotProduct(Dir, Hit.ImpactNormal), 0.f, 1.f)));
	I.TimeOfFlight = B.Age;
	I.DistanceM = B.DistanceM;
	I.LoadId = B.LoadId;
	I.Caliber = B.Caliber;
	I.bAfterRicochet = B.Ricochets > 0;
	I.bTumbling = B.bTumbling;
	I.bSupersonic = Atmosphere ? I.SpeedMps > Atmosphere->GetSpeedOfSound() : I.SpeedMps > 343.f;
	return I;
}

void UHoldoverBallisticsSubsystem::Broadcast(FHoldoverBulletImpact& Impact, EHoldoverImpactResult Result, const FVector& OutDir, float OutSpeedMps)
{
	Impact.OutDirection = OutDir;
	Impact.OutSpeedMps = OutSpeedMps;
	Impact.bExit = (Result == EHoldoverImpactResult::Exited);
	OnBulletImpact.Broadcast(Impact, Result);

	if (HoldoverDebug::Shots() && GEngine && Impact.DistanceM > 1.f)
	{
		static const TCHAR* Names[] = { TEXT("stopped"), TEXT("through"), TEXT("exit"), TEXT("ricochet") };
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Cyan, FString::Printf(TEXT("%s at %.0f m: %.0f m/s, %.0f J, %.2f s, %.0f deg"),
			Names[static_cast<int32>(Result)], Impact.DistanceM, Impact.SpeedMps, Impact.EnergyJ, Impact.TimeOfFlight, Impact.IncidenceDeg));
	}
}

bool UHoldoverBallisticsSubsystem::FindExit(const FHitResult& Entry, const FVector& Dir, float MaxDepthCm, FHitResult& OutExit) const
{
	UWorld* World = GetWorld();
	const UPrimitiveComponent* Comp = Entry.GetComponent();
	if (!World || !Comp || MaxDepthCm <= 0.5f)
	{
		return false;
	}

	// Trace backwards from the furthest the bullet could get, towards the entry hole. Surfaces only
	// block from their outside, so the first face of the same object met on the way back is the exit.
	FCollisionQueryParams P(SCENE_QUERY_STAT(HoldoverBulletExit), /*bTraceComplex*/ true);
	P.bReturnPhysicalMaterial = true;
	FVector From = Entry.ImpactPoint + Dir * MaxDepthCm;
	const FVector To = Entry.ImpactPoint + Dir * 0.05f;
	for (int32 Attempt = 0; Attempt < 4; ++Attempt)
	{
		FHitResult H;
		if (!World->LineTraceSingleByChannel(H, From, To, ECC_HoldoverBullet, P))
		{
			return false; // the far point is inside the object: thicker than the bullet can get through
		}
		if (H.GetComponent() == Comp && H.Item == Entry.Item)
		{
			if (FVector::Dist(H.ImpactPoint, Entry.ImpactPoint) < 0.2f)
			{
				return false;
			}
			OutExit = H;
			return true;
		}
		// Something else behind (another tree): step past it and look again.
		From = H.ImpactPoint - Dir * 0.1f;
		if (FVector::DotProduct(From - To, Dir) <= 0.f)
		{
			return false;
		}
	}
	return false;
}

bool UHoldoverBallisticsSubsystem::HandleContact(FBullet& B, const FHitResult& Hit, const FVector& Dir, FVector& InOutStart,
	FCollisionQueryParams& Params, bool& bOutNewPath)
{
	bOutNewPath = false;
	FHoldoverBulletImpact Impact = MakeImpact(B, Hit);

	// Push physics objects (dropped mags, casings, cans).
	if (UPrimitiveComponent* Comp = Hit.GetComponent())
	{
		if (Comp->IsSimulatingPhysics())
		{
			Comp->AddImpulseAtLocation(B.Velocity * B.MassKg, Hit.ImpactPoint, Hit.BoneName);
		}
	}

	// Targets decide for themselves (paper lets it through, steel stops it).
	AActor* HitActor = Hit.GetActor();
	if (IHoldoverBulletReceiver* Receiver = Cast<IHoldoverBulletReceiver>(HitActor))
	{
		float ExitScale = 1.f;
		const bool bPass = Receiver->ReceiveBulletHit(Impact, ExitScale);
		if (!bPass || B.PassThroughs >= MaxPassThroughs)
		{
			Broadcast(Impact, EHoldoverImpactResult::Stopped, FVector::ZeroVector, 0.f);
			return false;
		}
		++B.PassThroughs;
		B.Velocity *= FMath::Clamp(ExitScale, 0.f, 1.f);
		Broadcast(Impact, EHoldoverImpactResult::PassedThrough, Dir, B.Velocity.Size() / 100.f);
		InOutStart = Hit.ImpactPoint + Dir * 0.5f;
		Params.AddIgnoredActor(HitActor);
		B.Ignore.Add(HitActor);
		return true;
	}

	const UPhysicalMaterial* PhysMat = Hit.PhysMaterial.Get();
	const EPhysicalSurface SurfaceType = PhysMat ? PhysMat->SurfaceType.GetValue() : SurfaceType_Default;
	const FHoldoverSurfaceBallistics& S = GetSurface(SurfaceType);
	const float Speed = B.Velocity.Size() / 100.f;
	const FVector N = Hit.ImpactNormal;

	// ---------- Ricochet ----------
	// Below the surface's critical angle a bullet tends to glance off. Slow, round-nosed pistol bullets
	// glance more readily than fast rifle bullets, which tend to break up instead; hollow points break up.
	float CriticalDeg = S.RicochetAngleDeg * FMath::Clamp(FMath::Sqrt(400.f / FMath::Max(Speed, 50.f)), 0.6f, 1.4f);
	if (B.BulletType == EHoldoverBulletType::HollowPoint || B.BulletType == EHoldoverBulletType::SoftPoint)
	{
		CriticalDeg *= 0.7f;
	}
	if (B.Ricochets < MaxRicochets && CriticalDeg > 0.f && Impact.IncidenceDeg < CriticalDeg)
	{
		const float Ratio = Impact.IncidenceDeg / CriticalDeg;
		if (FMath::FRand() < 1.f - Ratio * Ratio)
		{
			FVector Along = Dir - N * FVector::DotProduct(Dir, N);
			Along = Along.GetSafeNormal();
			const float OutDeg = FMath::Clamp(Impact.IncidenceDeg * S.RicochetAngleScale * FMath::FRandRange(0.6f, 1.4f), 0.5f, 25.f);
			FVector Out = (Along * FMath::Cos(FMath::DegreesToRadians(OutDeg)) + N * FMath::Sin(FMath::DegreesToRadians(OutDeg))).GetSafeNormal();
			// Glances also throw the bullet sideways a few degrees.
			Out = Out.RotateAngleAxis(RandNormal() * 6.f, N).GetSafeNormal();
			const float Keep = FMath::Clamp(S.RicochetSpeedKeep * (1.f - 0.3f * Ratio) * FMath::FRandRange(0.9f, 1.1f), 0.1f, 0.9f);

			Broadcast(Impact, EHoldoverImpactResult::Ricocheted, Out, Speed * Keep);

			++B.Ricochets;
			B.Velocity = Out * (Speed * Keep * 100.f);
			B.bTumbling = true;   // deformed and tumbling: slows quickly, wanders
			B.DragScale = 3.f;
			if (SurfaceType == SurfaceType2 || SurfaceType == SurfaceType5 || SurfaceType == SurfaceType7)
			{
				B.MassKg *= 0.8f; // hard surfaces strip some jacket and lead
			}
			InOutStart = Hit.ImpactPoint + N * 0.3f + Out * 0.2f;
			bOutNewPath = true;
			return true;
		}
	}

	// ---------- Penetration ----------
	if (S.bPenetrable && B.PassThroughs < MaxPassThroughs)
	{
		float Strength = S.StrengthPa;
		switch (B.BulletType)
		{
		case EHoldoverBulletType::HollowPoint: Strength *= 1.8f; break; // opens up, digs less
		case EHoldoverBulletType::SoftPoint:   Strength *= 1.5f; break;
		case EHoldoverBulletType::SteelCore:   Strength *= 0.75f; break;
		default: break;
		}
		const float Radius = B.DiameterCm * 0.005f; // m
		float Area = PI * Radius * Radius;
		if (B.bTumbling)
		{
			Area *= 2.5f; // going in sideways
		}
		const float Depth = static_cast<float>(HBM::PenetrationDepth(B.MassKg, Area, Speed, Strength, S.DensityKgM3, 1.0)) * 100.f; // cm
		FHitResult Exit;
		if (FindExit(Hit, Dir, FMath::Min(Depth, S.MaxThicknessCm), Exit))
		{
			const float Thickness = FVector::Dist(Hit.ImpactPoint, Exit.ImpactPoint) / 100.f;
			const float OutSpeed = static_cast<float>(HBM::SpeedAfterPenetration(B.MassKg, Area, Speed, Strength, S.DensityKgM3, 1.0, Thickness));
			if (OutSpeed > 30.f)
			{
				// Wood and the like turn the bullet a little and set it yawing.
				const float TurnDeg = FMath::Clamp(Thickness * 100.f * 0.25f, 0.5f, 8.f);
				const FVector OutDir = FMath::VRandCone(Dir, FMath::DegreesToRadians(TurnDeg));
				Broadcast(Impact, EHoldoverImpactResult::PassedThrough, OutDir, OutSpeed);

				++B.PassThroughs;
				B.Velocity = OutDir * (OutSpeed * 100.f);
				if (Thickness > 0.06f)
				{
					B.bTumbling = true;
					B.DragScale = FMath::Max(B.DragScale, 2.f);
				}
				else
				{
					B.DragScale = FMath::Max(B.DragScale, 1.3f);
				}

				FHoldoverBulletImpact ExitImpact = MakeImpact(B, Exit);
				ExitImpact.IncidenceDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(OutDir, Exit.ImpactNormal), 0.f, 1.f)));
				Broadcast(ExitImpact, EHoldoverImpactResult::Exited, OutDir, OutSpeed);

				InOutStart = Exit.ImpactPoint + OutDir * 0.5f;
				bOutNewPath = true;
				return true;
			}
		}
	}

	Broadcast(Impact, EHoldoverImpactResult::Stopped, FVector::ZeroVector, 0.f);
	return false;
}
