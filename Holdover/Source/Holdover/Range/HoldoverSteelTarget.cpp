#include "Range/HoldoverSteelTarget.h"

#include "Audio/HoldoverAudio.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/HoldoverDebug.h"
#include "Core/HoldoverShapes.h"
#include "Core/HoldoverTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Scoring/HoldoverScoreSubsystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "TimerManager.h"

namespace HoldoverSteel
{
	constexpr float SteelDensity = 7850.f; // kg/m^3
	constexpr float Gravity = 9.81f;
	constexpr float MaxStep = 1.f / 240.f;
	constexpr float SpeedOfSound = 34300.f; // cm/s

	const FLinearColor BareSteel(0.055f, 0.052f, 0.05f);
	const FLinearColor RustySteel(0.16f, 0.085f, 0.045f);
	const FLinearColor Chain(0.09f, 0.085f, 0.08f);

	/** Steel sounds carry across the whole range: heard to about 250 m, duller with distance. */
	USoundAttenuation* FarAttenuation()
	{
		static TObjectPtr<USoundAttenuation> Att;
		if (!Att)
		{
			Att = NewObject<USoundAttenuation>(GetTransientPackage(), TEXT("HoldoverSteelAttenuation"));
			Att->AddToRoot();
			FSoundAttenuationSettings& S = Att->Attenuation;
			S.bAttenuate = true;
			S.bSpatialize = true;
			S.AttenuationShape = EAttenuationShape::Sphere;
			S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
			S.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);
			S.FalloffDistance = 25000.f;
			S.dBAttenuationAtMax = -50.f;
			S.bAttenuateWithLPF = true;
			S.LPFRadiusMin = 1000.f;
			S.LPFRadiusMax = 15000.f;
			S.LPFFrequencyAtMin = 20000.f;
			S.LPFFrequencyAtMax = 3500.f;
		}
		return Att;
	}

	USoundConcurrency* Concurrency()
	{
		static TObjectPtr<USoundConcurrency> Conc;
		if (!Conc)
		{
			Conc = NewObject<USoundConcurrency>(GetTransientPackage(), TEXT("HoldoverSteelConcurrency"));
			Conc->AddToRoot();
			Conc->Concurrency.MaxCount = 10;
			Conc->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopQuietest;
		}
		return Conc;
	}

	float DiscMass(float DiameterCm, float ThickCm)
	{
		const float R = DiameterCm * 0.005f;
		return PI * R * R * ThickCm * 0.01f * SteelDensity;
	}

	float BoxMass(float WCm, float HCm, float ThickCm)
	{
		return WCm * HCm * ThickCm * 1e-6f * SteelDensity;
	}
}

using namespace HoldoverSteel;

AHoldoverSteelTarget::AHoldoverSteelTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AHoldoverSteelTarget::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

// =====================================================================
// Building
// =====================================================================

void AHoldoverSteelTarget::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	SteelPhys = NewObject<UPhysicalMaterial>(this);
	SteelPhys->SurfaceType = SurfaceType2; // "Steel"

	switch (Kind)
	{
	case EHoldoverSteelKind::HangingPlates: BuildHanging(); break;
	case EHoldoverSteelKind::Popper:
		for (int32 i = 0; i < FMath::Max(1, PopperCount); ++i)
		{
			BuildPopper(((FMath::Max(1, PopperCount) - 1) * 0.5f - i) * PopperSpacing); // first on the shooter's left
		}
		break;
	case EHoldoverSteelKind::PlateRack:     BuildRack(); break;
	}

	for (FPiece& P : Pieces)
	{
		P.Angle = P.RestAngle;
		ApplyPose(P);
	}
}

UStaticMeshComponent* AHoldoverSteelTarget::Part(USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FRotator& Rot,
	const FVector& Size, const FLinearColor& Color, bool bBulletsHit, bool bSteel)
{
	UStaticMeshComponent* C = HoldoverShapes::AddShape(this, Parent, Mesh, Loc, Rot, Size, Color, bBulletsHit);
	if (!C)
	{
		return nullptr;
	}
	if (bBulletsHit)
	{
		C->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
		if (bSteel)
		{
			C->SetPhysMaterialOverride(SteelPhys);
		}
		AllParts.Add(C);
	}
	C->SetCastShadow(true);
	return C;
}

void AHoldoverSteelTarget::BuildHanging()
{
	UStaticMesh* Cube = HoldoverShapes::Cube();
	UStaticMesh* Cyl = HoldoverShapes::Cylinder();
	const FRotator FaceX(90.f, 0.f, 0.f);   // a cylinder's axis turned to face the shooter
	const FRotator AlongY(0.f, 0.f, 90.f);  // a cylinder's axis turned across the lane

	const int32 N = FMath::Max(1, PlateSizes.Num());
	const float Span = (N - 1) * PlateSpacing;
	const float HalfBar = Span * 0.5f + FMath::Max(35.f, PlateSizes.Num() ? PlateSizes.Last() * 0.5f + 20.f : 35.f);
	const float PostTop = BarHeight + 6.f;

	// Two 2x4 uprights driven into the ground, each with a brace running back downrange, and a steel pipe on top.
	for (const float Side : { -1.f, 1.f })
	{
		const float Y = Side * (HalfBar + 2.5f);
		Part(Root, Cube, FVector(0.f, Y, PostTop * 0.5f - 15.f), FRotator::ZeroRotator, FVector(4.f, 9.f, PostTop + 30.f), HoldoverShapes::Wood, true, false);
		// Brace: from 2/3 up the post down to the ground 60 cm behind it.
		const FVector A(-2.f, Y, PostTop * 0.62f), B(-62.f, Y, -6.f);
		const FVector D = B - A;
		Part(Root, Cube, (A + B) * 0.5f, FRotationMatrix::MakeFromZ(D.GetSafeNormal()).Rotator(), FVector(4.f, 9.f, D.Size()), HoldoverShapes::Wood * 0.85f, true, false);
		// U bracket holding the pipe.
		Part(Root, Cube, FVector(0.f, Y, BarHeight - 2.2f), FRotator::ZeroRotator, FVector(6.f, 10.5f, 1.f), BareSteel, false, true);
	}
	Part(Root, Cyl, FVector(0.f, 0.f, BarHeight), AlongY, FVector(3.4f, 3.4f, HalfBar * 2.f + 16.f), RustySteel, true, true);

	for (int32 i = 0; i < N; ++i)
	{
		const float W = PlateSizes.IsValidIndex(i) ? PlateSizes[i] : 25.4f;
		const bool bRound = PlateShape == EHoldoverPlateShape::Round;
		const float H = bRound ? W : (PlateHeights.IsValidIndex(i) ? PlateHeights[i] : W * 1.5f);
		const float Y = Span * 0.5f - i * PlateSpacing; // first plate on the shooter's left (+Y)

		FPiece& P = Pieces.AddDefaulted_GetRef();
		P.PivotPos = FVector(0.f, Y, BarHeight);
		P.Axis = FVector::YAxisVector; // bottom swings downrange for a positive angle
		P.Pivot = NewObject<USceneComponent>(this);
		P.Pivot->SetMobility(EComponentMobility::Movable);
		P.Pivot->SetupAttachment(Root);
		P.Pivot->SetRelativeLocation(P.PivotPos);
		P.Pivot->RegisterComponent();
		AddInstanceComponent(P.Pivot);
		P.TwistPivot = NewObject<USceneComponent>(this);
		P.TwistPivot->SetMobility(EComponentMobility::Movable);
		P.TwistPivot->SetupAttachment(P.Pivot);
		P.TwistPivot->RegisterComponent();
		AddInstanceComponent(P.TwistPivot);

		// Plate, hanging below the chains. Its centre sits ChainLength + H/2 under the bar.
		const float CentreZ = -(ChainLength + 3.f + H * 0.5f);
		const float Spread = FMath::Clamp(W * 0.62f, 10.f, 30.f); // chain hooks near the top corners
		UStaticMeshComponent* Plate = bRound
			? Part(P.TwistPivot, Cyl, FVector(0.f, 0.f, CentreZ), FaceX, FVector(W, W, PlateThickness), PaintColor, true, true)
			: Part(P.TwistPivot, Cube, FVector(0.f, 0.f, CentreZ), FRotator::ZeroRotator, FVector(PlateThickness, W, H), PaintColor, true, true);
		if (Plate)
		{
			P.Hittable.Add(Plate);
		}

		// Two chains: links alternating flat and edge-on, from a shackle on the pipe to a hook in the plate.
		const float TopZ = CentreZ + H * 0.5f;
		float ChainSpan = 0.f; // cm, shackle to hook (the longer chain)
		for (const float S : { -0.5f, 0.5f })
		{
			const float CY = S * Spread;
			// Shackle around the pipe and the hook through the plate's hole.
			Part(P.TwistPivot, Cube, FVector(0.f, CY, -0.5f), FRotator::ZeroRotator, FVector(4.6f, 0.7f, 5.f), BareSteel, false, true);
			const float HookZ = bRound ? TopZ - (W * 0.5f - FMath::Sqrt(FMath::Max(0.f, FMath::Square(W * 0.5f) - CY * CY))) - 1.5f : TopZ - 1.5f;
			Part(P.TwistPivot, Cube, FVector(0.f, CY, HookZ + 1.6f), FRotator::ZeroRotator, FVector(2.2f, 0.6f, 4.f), BareSteel, false, true);
			const float From = -3.5f, To = HookZ + 3.6f;
			ChainSpan = FMath::Max(ChainSpan, From - To);
			const float Link = 3.0f;
			const int32 Links = FMath::Max(2, FMath::CeilToInt((From - To) / (Link * 0.78f)));
			for (int32 k = 0; k < Links; ++k)
			{
				const float Z = FMath::Lerp(From, To, (k + 0.5f) / Links);
				const bool bFlat = (k % 2) == 0;
				Part(P.TwistPivot, Cube, FVector(0.f, CY, Z), FRotator(0.f, bFlat ? 0.f : 90.f, 0.f),
					FVector(1.5f, 0.45f, Link), Chain, false, true);
			}
		}

		// Physics: a thin plate on two chains.
		const float Mass = bRound ? DiscMass(W, PlateThickness) : BoxMass(W, H, PlateThickness);
		const float L = -CentreZ * 0.01f; // pivot to centre of mass, m
		const float IOwn = bRound ? Mass * FMath::Square(W * 0.005f) / 4.f : Mass * FMath::Square(H * 0.01f) / 12.f;
		P.MassKg = Mass;
		P.CoM = FVector(0.f, 0.f, CentreZ);
		P.Centre = P.CoM;
		P.Inertia = Mass * L * L + IOwn;
		P.TwistInertia = bRound ? Mass * FMath::Square(W * 0.005f) / 4.f : Mass * FMath::Square(W * 0.01f) / 12.f;
		// Two-chain (bifilar) hanging: twisting lifts the plate, which pulls it back. k = m g d^2 / (4 l).
		const float ChainM = FMath::Max(0.05f, ChainSpan * 0.01f);
		P.TwistStiffness = Mass * Gravity * FMath::Square(Spread * 0.01f) / (4.f * ChainM);
		P.RestAngle = 0.f;
		P.MinAngle = -1.4f;
		P.MaxAngle = 1.4f;
		P.bHinged = false;
	}
}

void AHoldoverSteelTarget::CalibrateHinged(FPiece& P, float CalibrationNs, const FVector& CalibrationPoint)
{
	// The plate leans toward the shooter against its front stop by an angle a. To fall it must be pushed until its
	// centre of mass is over the hinge, which lifts it by h (1 - cos a). A centre hit with the calibration momentum
	// gives it just that energy (with a small margin), so lighter or lower hits leave it standing.
	const float Lever = FMath::Max(1.f, CalibrationPoint.Z) * 0.01f; // m above the hinge
	const float AngImpulse = CalibrationNs * MomentumTransfer * Lever * 0.85f;
	const float Energy = AngImpulse * AngImpulse / (2.f * P.Inertia);
	const float Hc = FMath::Max(0.01f, P.CoM.Z * 0.01f);
	const float CosA = FMath::Clamp(1.f - Energy / (P.MassKg * Gravity * Hc), FMath::Cos(FMath::DegreesToRadians(25.f)), 0.99999f);
	P.RestAngle = -FMath::Acos(CosA);
	P.MinAngle = P.RestAngle;
	P.bHinged = true;
}

void AHoldoverSteelTarget::BuildPopper(float Y)
{
	UStaticMesh* Cube = HoldoverShapes::Cube();
	UStaticMesh* Cyl = HoldoverShapes::Cylinder();
	const FRotator FaceX(90.f, 0.f, 0.f);
	const FRotator AlongY(0.f, 0.f, 90.f);
	const float HingeZ = 7.f;

	// On sloping ground, lift the level base so its highest corner just touches the ground; sleepers fill the rest.
	float Lift = 0.f;
	float GroundFront = 0.f, GroundBack = 0.f; // local ground heights under the two sleepers
	const bool bFitGround = static_cast<bool>(GroundHeightAt);
	if (bFitGround)
	{
		const FTransform& T = GetActorTransform();
		auto LocalGround = [&](float X, float Y2)
		{
			const FVector W = T.TransformPosition(FVector(X, Y2, 0.f));
			return GroundHeightAt(W) - T.GetLocation().Z;
		};
		float Highest = -1e6f;
		for (const float X : { 12.f, -38.f, -88.f })
		{
			for (const float Dy : { -18.f, 18.f })
			{
				Highest = FMath::Max(Highest, LocalGround(X, Y + Dy));
			}
		}
		Lift = Highest;
		GroundFront = FMath::Min(LocalGround(2.f, Y - 25.f), LocalGround(2.f, Y + 25.f));
		GroundBack = FMath::Min(LocalGround(-70.f, Y - 25.f), LocalGround(-70.f, Y + 25.f));
	}

	USceneComponent* Base = NewObject<USceneComponent>(this);
	Base->SetupAttachment(Root);
	Base->SetRelativeLocation(FVector(0.f, Y, Lift));
	Base->RegisterComponent();
	AddInstanceComponent(Base);

	// Wooden sleepers under the front and back of the base plate where the ground falls away (bedded 6 cm in).
	if (bFitGround)
	{
		for (const TPair<float, float>& S : { TPair<float, float>(2.f, GroundFront), TPair<float, float>(-70.f, GroundBack) })
		{
			const float Height = Lift - S.Value + 6.f;
			if (Height > 8.f)
			{
				Part(Base, Cube, FVector(S.Key, 0.f, -Height * 0.5f), FRotator::ZeroRotator, FVector(14.f, 50.f, Height),
					FLinearColor(0.15f, 0.12f, 0.09f), true, false); // weathered, soil-stained timber
			}
		}
	}

	// Base: a steel plate on the ground reaching back to catch the popper, two hinge knuckles, and the front stop.
	Part(Base, Cube, FVector(-38.f, 0.f, 0.6f), FRotator::ZeroRotator, FVector(100.f, 36.f, 1.2f), BareSteel, true, true);
	Part(Base, Cube, FVector(0.f, 0.f, HingeZ * 0.5f), FRotator::ZeroRotator, FVector(6.f, 30.f, HingeZ), BareSteel, true, true);
	Part(Base, Cyl, FVector(0.f, 0.f, HingeZ), AlongY, FVector(3.2f, 3.2f, 28.f), RustySteel, true, true);
	Part(Base, Cube, FVector(3.5f, 0.f, HingeZ + 6.f), FRotator::ZeroRotator, FVector(2.5f, 24.f, 9.f), BareSteel, true, true);
	// Rear catch: a rubber-topped bar the popper lands on.
	Part(Base, Cube, FVector(-62.f, 0.f, 4.5f), FRotator::ZeroRotator, FVector(5.f, 34.f, 6.f), FLinearColor(0.02f, 0.02f, 0.02f), true, false);

	FPiece& P = Pieces.AddDefaulted_GetRef();
	P.PivotPos = FVector(0.f, Y, HingeZ + Lift);
	P.Axis = -FVector::YAxisVector; // positive angle: the top goes downrange
	P.Pivot = NewObject<USceneComponent>(this);
	P.Pivot->SetMobility(EComponentMobility::Movable);
	P.Pivot->SetupAttachment(Root);
	P.Pivot->SetRelativeLocation(P.PivotPos);
	P.Pivot->RegisterComponent();
	AddInstanceComponent(P.Pivot);

	// Popper outline (from the hinge up): a body widening toward the bottom, a neck and a round head.
	const float Head = PopperHeadDiameter;
	const float HeadZ = PopperHeight - HingeZ - Head * 0.5f;
	const float BodyTop = HeadZ - Head * 0.32f;
	float Mass = 0.f, Moment = 0.f, Inertia = 0.f;
	auto AddMass = [&](float M, float Z, float OwnI)
	{
		Mass += M;
		Moment += M * Z;
		Inertia += M * FMath::Square(Z * 0.01f) + OwnI;
	};

	if (UStaticMeshComponent* C = Part(P.Pivot, Cyl, FVector(0.f, 0.f, HeadZ), FaceX, FVector(Head, Head, PlateThickness), PaintColor, true, true))
	{
		P.Hittable.Add(C);
	}
	{
		const float M = DiscMass(Head, PlateThickness);
		AddMass(M, HeadZ, M * FMath::Square(Head * 0.005f) / 4.f);
	}
	// Body in steps that widen from 11 cm under the neck to 21 cm at the hinge.
	const int32 Steps = 8;
	const float StepH = BodyTop / Steps;
	for (int32 s = 0; s < Steps; ++s)
	{
		const float Z0 = s * StepH;
		const float W = FMath::Lerp(21.f, 11.f, (s + 0.5f) / Steps);
		if (UStaticMeshComponent* C = Part(P.Pivot, Cube, FVector(0.f, 0.f, Z0 + StepH * 0.5f), FRotator::ZeroRotator,
			FVector(PlateThickness, W, StepH + 0.05f), PaintColor, true, true))
		{
			P.Hittable.Add(C);
		}
		const float M = BoxMass(W, StepH, PlateThickness);
		AddMass(M, Z0 + StepH * 0.5f, M * FMath::Square(StepH * 0.01f) / 12.f);
	}
	// Neck joining body and head.
	if (UStaticMeshComponent* C = Part(P.Pivot, Cube, FVector(0.f, 0.f, (BodyTop + HeadZ) * 0.5f), FRotator::ZeroRotator,
		FVector(PlateThickness, 10.f, HeadZ - BodyTop + 1.f), PaintColor, true, true))
	{
		P.Hittable.Add(C);
	}
	{
		const float M = BoxMass(10.f, HeadZ - BodyTop, PlateThickness);
		AddMass(M, (BodyTop + HeadZ) * 0.5f, 0.f);
	}
	// Hinge strap and bolts behind the body (bare steel, not painted).
	Part(P.Pivot, Cube, FVector(-1.8f, 0.f, 6.f), FRotator::ZeroRotator, FVector(2.5f, 22.f, 12.f), BareSteel, true, true);
	AddMass(BoxMass(22.f, 12.f, 2.5f), 6.f, 0.f);
	// Calibration zone: the upper part of the head, marked by a thin painted line on real poppers.
	Part(P.Pivot, Cube, FVector(PlateThickness * 0.5f + 0.03f, 0.f, HeadZ - Head * 0.15f), FRotator::ZeroRotator,
		FVector(0.05f, Head * 0.82f, 0.35f), PaintColor * 0.82f, false, false);

	P.MassKg = Mass;
	P.CoM = FVector(0.f, 0.f, Moment / Mass);
	P.Centre = FVector(0.f, 0.f, HeadZ);
	P.Inertia = Inertia;
	P.MaxAngle = FMath::DegreesToRadians(84.f);
	P.DownAngle = FMath::DegreesToRadians(60.f);
	CalibrateHinged(P, PopperCalibrationNs, FVector(0.f, 0.f, HeadZ));

	if (HoldoverDebug::Shots())
	{
		UE_LOG(LogTemp, Log, TEXT("[Holdover] %s popper: %.1f kg, centre of mass %.0f cm, leans %.1f deg"), *Label, Mass, P.CoM.Z,
			FMath::RadiansToDegrees(-P.RestAngle));
	}
}

void AHoldoverSteelTarget::BuildRack()
{
	UStaticMesh* Cube = HoldoverShapes::Cube();
	UStaticMesh* Cyl = HoldoverShapes::Cylinder();
	const FRotator FaceX(90.f, 0.f, 0.f);
	const FRotator AlongY(0.f, 0.f, 90.f);

	const int32 N = FMath::Max(1, RackPlates);
	const float R = RackPlateDiameter * 0.5f;
	const float Arm = 7.f;                              // hinge to the bottom of the plate
	const float HingeZ = RackPlateHeight - R - Arm;
	const float Span = (N - 1) * RackSpacing;
	const float Half = Span * 0.5f + RackSpacing * 0.5f + 6.f;

	// Frame: two splayed feet, two square-tube uprights, the hinge beam, a front stop bar and the rear catch.
	for (const float Side : { -1.f, 1.f })
	{
		const float Y = Side * Half;
		Part(Root, Cube, FVector(-15.f, Y, 2.5f), FRotator::ZeroRotator, FVector(80.f, 5.f, 5.f), BareSteel, true, true);
		Part(Root, Cube, FVector(0.f, Y, HingeZ * 0.5f), FRotator::ZeroRotator, FVector(5.f, 5.f, HingeZ), BareSteel, true, true);
		const FVector A(-1.f, Y, HingeZ * 0.55f), B(-48.f, Y, 4.f);
		const FVector D = B - A;
		Part(Root, Cube, (A + B) * 0.5f, FRotationMatrix::MakeFromZ(D.GetSafeNormal()).Rotator(), FVector(3.5f, 3.5f, D.Size()), BareSteel, true, true);
		// Rear catch arms.
		Part(Root, Cube, FVector(-13.f, Y, HingeZ - 1.f), FRotator::ZeroRotator, FVector(26.f, 4.f, 4.f), BareSteel, true, true);
	}
	Part(Root, Cube, FVector(0.f, 0.f, HingeZ - 2.5f), FRotator::ZeroRotator, FVector(5.f, Half * 2.f + 5.f, 5.f), BareSteel, true, true);
	Part(Root, Cube, FVector(4.5f, 0.f, HingeZ + 4.f), FRotator::ZeroRotator, FVector(2.f, Half * 2.f, 3.f), BareSteel, true, true);
	Part(Root, Cyl, FVector(-25.f, 0.f, HingeZ - 2.f), AlongY, FVector(3.f, 3.f, Half * 2.f + 4.f), RustySteel, true, true);

	for (int32 i = 0; i < N; ++i)
	{
		const float Y = Span * 0.5f - i * RackSpacing;
		FPiece& P = Pieces.AddDefaulted_GetRef();
		P.PivotPos = FVector(0.f, Y, HingeZ);
		P.Axis = -FVector::YAxisVector;
		P.Pivot = NewObject<USceneComponent>(this);
		P.Pivot->SetMobility(EComponentMobility::Movable);
		P.Pivot->SetupAttachment(Root);
		P.Pivot->SetRelativeLocation(P.PivotPos);
		P.Pivot->RegisterComponent();
		AddInstanceComponent(P.Pivot);

		const float CZ = Arm + R;
		if (UStaticMeshComponent* C = Part(P.Pivot, Cyl, FVector(0.f, 0.f, CZ), FaceX, FVector(RackPlateDiameter, RackPlateDiameter, PlateThickness), PaintColor, true, true))
		{
			P.Hittable.Add(C);
		}
		// Flat bar arm bolted behind the plate, and the hinge sleeve around the beam's pin.
		Part(P.Pivot, Cube, FVector(-1.f, 0.f, (Arm + CZ) * 0.5f), FRotator::ZeroRotator, FVector(1.f, 4.f, CZ - 1.f), BareSteel, true, true);
		Part(P.Pivot, Cyl, FVector(-1.f, 0.f, 0.f), AlongY, FVector(2.8f, 2.8f, 6.f), BareSteel, false, true);

		const float MPlate = DiscMass(RackPlateDiameter, PlateThickness);
		const float MArm = BoxMass(4.f, CZ, 1.f);
		P.MassKg = MPlate + MArm;
		P.CoM = FVector(0.f, 0.f, (MPlate * CZ + MArm * CZ * 0.5f) / P.MassKg);
		P.Centre = FVector(0.f, 0.f, CZ);
		P.Inertia = MPlate * (FMath::Square(CZ * 0.01f) + FMath::Square(R * 0.01f) / 4.f) + MArm * FMath::Square(CZ * 0.01f) / 3.f;
		P.MaxAngle = FMath::DegreesToRadians(78.f);
		P.DownAngle = FMath::DegreesToRadians(55.f);
		CalibrateHinged(P, RackCalibrationNs, FVector(0.f, 0.f, CZ));
	}
}

// =====================================================================
// Motion
// =====================================================================

FQuat AHoldoverSteelTarget::PieceRotation(const FPiece& P) const
{
	return FQuat(P.Axis, P.Angle);
}

void AHoldoverSteelTarget::ApplyPose(FPiece& P)
{
	if (P.Pivot)
	{
		P.Pivot->SetRelativeRotation(PieceRotation(P));
	}
	if (P.TwistPivot)
	{
		P.TwistPivot->SetRelativeRotation(FQuat(FVector::ZAxisVector, P.Twist));
	}
}

float AHoldoverSteelTarget::GravityTorque(const FPiece& P, float A) const
{
	const FVector R = FQuat(P.Axis, A).RotateVector(P.CoM) * 0.01f; // m
	const FVector F(0.f, 0.f, -P.MassKg * Gravity);
	return FVector::DotProduct(FVector::CrossProduct(R, F), P.Axis);
}

bool AHoldoverSteelTarget::StepPiece(FPiece& P, float Dt)
{
	if (P.bResetting)
	{
		P.ResetT += Dt / FMath::Max(0.05f, ResetTime);
		const float T = FMath::Clamp(P.ResetT, 0.f, 1.f);
		P.Angle = FMath::Lerp(P.ResetFrom, P.RestAngle, FMath::SmoothStep(0.f, 1.f, T));
		P.Rate = 0.f;
		if (T >= 1.f)
		{
			P.bResetting = false;
			P.bDown = false;
			P.Angle = P.RestAngle;
			PlayClank(P, 0.6f, false);
			return false;
		}
		return true;
	}

	// Swing (or fall) about the axis.
	const float Damping = P.bHinged ? 0.06f : SwingDamping;
	const float Acc = GravityTorque(P, P.Angle) / FMath::Max(P.Inertia, 1e-4f) - Damping * P.Rate;
	P.Rate += Acc * Dt;
	P.Angle += P.Rate * Dt;

	// Stops: the popper's front stop and the ground or rear catch behind it.
	if (P.Angle < P.MinAngle)
	{
		const float Impact = -P.Rate;
		P.Angle = P.MinAngle;
		P.Rate = Impact > 0.f ? Impact * StopBounce : 0.f;
		if (Impact > 0.12f)
		{
			PlayClank(P, Impact, false);
		}
		if (P.Rate < 0.04f)
		{
			P.Rate = 0.f;
		}
	}
	else if (P.Angle > P.MaxAngle)
	{
		const float Impact = P.Rate;
		P.Angle = P.MaxAngle;
		P.Rate = Impact > 0.f ? -Impact * StopBounce : 0.f;
		if (Impact > 0.12f)
		{
			PlayClank(P, Impact, true);
		}
		if (P.Rate > -0.04f)
		{
			P.Rate = 0.f;
		}
		if (P.bHinged && !P.bDown)
		{
			P.bDown = true;
			const int32 Index = static_cast<int32>(&P - Pieces.GetData());
			if (UHoldoverScoreSubsystem* Score = GetWorld() ? GetWorld()->GetSubsystem<UHoldoverScoreSubsystem>() : nullptr)
			{
				Score->NotifySteelDown(this, Index);
			}
		}
	}

	// Twist on the two chains.
	if (P.TwistInertia > 0.f)
	{
		const float TAcc = -P.TwistStiffness * FMath::Sin(P.Twist) / P.TwistInertia - TwistDamping * P.TwistRate;
		P.TwistRate += TAcc * Dt;
		P.Twist = FMath::Clamp(P.Twist + P.TwistRate * Dt, -1.2f, 1.2f);
	}

	// Asleep once it has settled.
	const bool bAtRest = FMath::Abs(P.Rate) < 0.003f && FMath::Abs(P.TwistRate) < 0.003f && FMath::Abs(P.Twist) < 0.002f;
	if (bAtRest)
	{
		if (P.bHinged)
		{
			const bool bOnStop = P.Angle <= P.MinAngle + 1e-4f || P.Angle >= P.MaxAngle - 1e-4f;
			if (bOnStop)
			{
				P.Rate = 0.f;
				return false;
			}
		}
		else if (FMath::Abs(P.Angle) < 0.002f)
		{
			P.Angle = 0.f;
			P.Twist = 0.f;
			P.Rate = P.TwistRate = 0.f;
			return false;
		}
	}
	return true;
}

void AHoldoverSteelTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / MaxStep), 1, 32);
	bool bAnyAwake = false;
	for (FPiece& P : Pieces)
	{
		if (P.bAsleep)
		{
			continue;
		}
		bool bAwake = true;
		for (int32 s = 0; s < Steps && bAwake; ++s)
		{
			bAwake = StepPiece(P, Dt / Steps);
		}
		P.bAsleep = !bAwake;
		ApplyPose(P);
		bAnyAwake |= bAwake;
	}
	if (!bAnyAwake)
	{
		SetActorTickEnabled(false);
	}
}

// =====================================================================
// Hits
// =====================================================================

bool AHoldoverSteelTarget::ReceiveBulletHit(const FHoldoverBulletImpact& Impact, float& OutExitVelocityScale)
{
	OutExitVelocityScale = 0.f;
	UPrimitiveComponent* HitComp = Impact.Hit.GetComponent();
	int32 Index = INDEX_NONE;
	for (int32 i = 0; i < Pieces.Num() && Index == INDEX_NONE; ++i)
	{
		if (Pieces[i].Hittable.Contains(HitComp))
		{
			Index = i;
		}
	}
	if (Index == INDEX_NONE)
	{
		return false; // the frame or base: the bullet stops there and nothing moves
	}

	FPiece& P = Pieces[Index];
	const FTransform& TM = GetActorTransform();
	const FVector LocalHit = TM.InverseTransformPosition(Impact.Hit.ImpactPoint);
	// Impulse in N s (kg m/s): velocity is cm/s.
	const FVector J = TM.InverseTransformVectorNoScale(Impact.Velocity) * 0.01f * Impact.MassKg * MomentumTransfer;
	const FVector Arm = (LocalHit - P.PivotPos) * 0.01f;

	if (!P.bResetting)
	{
		const float Before = P.Rate;
		P.Rate += FVector::DotProduct(FVector::CrossProduct(Arm, J), P.Axis) / FMath::Max(P.Inertia, 1e-4f);
		if (P.bHinged && P.Rate < 0.f && P.Angle <= P.MinAngle + 1e-3f)
		{
			P.Rate = 0.f; // pushed into its front stop (a shot from behind)
		}
		if (P.TwistInertia > 0.f)
		{
			const FVector TwistAxis = PieceRotation(P).RotateVector(FVector::ZAxisVector);
			P.TwistRate += FVector::DotProduct(FVector::CrossProduct(Arm, J), TwistAxis) / P.TwistInertia;
			PlayChains(P, FMath::Abs(P.Rate - Before));
		}
		P.bAsleep = false;
		SetActorTickEnabled(true);
	}

	++P.Hits;
	if (UHoldoverScoreSubsystem* Score = GetWorld() ? GetWorld()->GetSubsystem<UHoldoverScoreSubsystem>() : nullptr)
	{
		Score->NotifySteelHit(this, Index, Impact);
	}

	if (HoldoverDebug::Shots() && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Cyan, FString::Printf(TEXT("%s plate %d: %.2f N s, now %.2f rad/s"),
			*Label, Index + 1, J.Size(), P.Rate));
	}
	return false; // steel stops the bullet; the lead splashes
}

bool AHoldoverSteelTarget::IsPlateDown(int32 Index) const
{
	return Pieces.IsValidIndex(Index) && Pieces[Index].bHinged && (Pieces[Index].bDown || Pieces[Index].Angle > Pieces[Index].DownAngle);
}

FVector AHoldoverSteelTarget::GetPlateAimPoint(int32 Index) const
{
	if (!Pieces.IsValidIndex(Index) || !Pieces[Index].Pivot)
	{
		return GetActorLocation();
	}
	return Pieces[Index].Pivot->GetComponentTransform().TransformPosition(Pieces[Index].Centre);
}

FVector AHoldoverSteelTarget::GetPlatePivot(int32 Index) const
{
	if (!Pieces.IsValidIndex(Index) || !Pieces[Index].Pivot)
	{
		return GetActorLocation();
	}
	return Pieces[Index].Pivot->GetComponentLocation();
}

void AHoldoverSteelTarget::ResetSteel()
{
	bool bAny = false;
	for (FPiece& P : Pieces)
	{
		P.Hits = 0;
		if (P.bHinged)
		{
			if (P.Angle > P.RestAngle + 0.01f)
			{
				P.bResetting = true;
				P.ResetFrom = P.Angle;
				P.ResetT = 0.f;
				P.bAsleep = false;
				bAny = true;
			}
			else
			{
				P.bDown = false;
			}
		}
	}
	if (bAny)
	{
		SetActorTickEnabled(true);
	}
}

// =====================================================================
// Sounds (motion only; the ping of the hit comes from the impact effects)
// =====================================================================

void AHoldoverSteelTarget::PlayMotion(const TArray<TObjectPtr<USoundBase>>& Set, int32& Last, const FVector& Where, float Volume, float Pitch)
{
	UWorld* World = GetWorld();
	USoundBase* Sound = HoldoverAudio::PickVariant(Set, Last);
	Volume *= HoldoverAudio::GroupVolume(EHoldoverSoundGroup::Impacts); // the menu's "Impacts and brass" slider
	if (!World || !Sound || Volume <= 0.01f)
	{
		return;
	}
	// Sound takes time to come back from far steel (0.3 s from 100 m).
	float Delay = 0.f;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			Delay = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Where) / SpeedOfSound;
		}
	}
	TWeakObjectPtr<UWorld> WeakWorld(World);
	TWeakObjectPtr<USoundBase> WeakSound(Sound);
	auto Play = [WeakWorld, WeakSound, Where, Volume, Pitch]()
	{
		if (WeakWorld.IsValid() && WeakSound.IsValid())
		{
			UGameplayStatics::PlaySoundAtLocation(WeakWorld.Get(), WeakSound.Get(), Where, FRotator::ZeroRotator, Volume, Pitch, 0.f,
				FarAttenuation(), HoldoverSteel::Concurrency());
		}
	};
	if (Delay < 0.01f)
	{
		Play();
	}
	else
	{
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(Play), Delay, false);
	}
}

void AHoldoverSteelTarget::PlayClank(FPiece& P, float Speed, bool bOnGround)
{
	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (Now - P.LastClank < 0.06f)
	{
		return;
	}
	P.LastClank = Now;
	const FVector Where = GetActorTransform().TransformPosition(P.PivotPos + PieceRotation(P).RotateVector(P.Centre));
	const float Volume = SoundVolume * FMath::Clamp(Speed / 3.f, 0.15f, 1.f);
	// Heavier steel sounds lower.
	const float Pitch = FMath::Clamp(FMath::Sqrt(4.f / FMath::Max(P.MassKg, 0.5f)), 0.7f, 1.4f) * FMath::FRandRange(0.95f, 1.05f);
	if (bOnGround)
	{
		PlayMotion(HoldoverAudio::LoadSet(TEXT("Range"), Kind == EHoldoverSteelKind::PlateRack ? TEXT("Steel_RackFall") : TEXT("Steel_Fall")),
			LastFall, Where, Volume, Pitch);
	}
	else
	{
		PlayMotion(HoldoverAudio::LoadSet(TEXT("Range"), TEXT("Steel_Clank")), LastClankSound, Where, Volume * 0.8f, Pitch);
	}
}

void AHoldoverSteelTarget::PlayChains(const FPiece& P, float Strength)
{
	const FVector Where = GetActorTransform().TransformPosition(P.PivotPos);
	const float Volume = SoundVolume * FMath::Clamp(Strength / 4.f, 0.2f, 1.f);
	PlayMotion(HoldoverAudio::LoadSet(TEXT("Range"), TEXT("Steel_Chain")), LastChain, Where, Volume, FMath::FRandRange(0.92f, 1.08f));
}
