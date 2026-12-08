#include "Impacts/HoldoverImpactSubsystem.h"

#include "Audio/HoldoverAudio.h"
#include "Ballistics/HoldoverAmmo.h"
#include "Ballistics/HoldoverBallisticsSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/HoldoverBulletReceiver.h"
#include "Core/HoldoverShapes.h"
#include "Core/HoldoverTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Holdover.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Range/HoldoverPaperTarget.h"
#include "Range/HoldoverWoodsRange.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

static TAutoConsoleVariable<int32> CVarImpactShots(
	TEXT("holdover.ImpactShots"), 0,
	TEXT("1 = shoot paper, steel, soil, leaf litter, grass, moss, gravel, rock, a tree and a post from set spots, photograph each impact in slow motion and close up (Saved/Screenshots/impacts), then quit. 2 = the same without quitting."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarImpactFreeze(
	TEXT("holdover.ImpactFreeze"), 0,
	TEXT("1 = flying debris, dust and sparks hold still (for pictures)."),
	ECVF_Default);

namespace
{
	constexpr float HolePaper = 0.23f;   // bullet radius as a fraction of the paper decal's half width (gen_impact_textures.py HOLE_R)

	UMaterialInterface* LoadMat(const TCHAR* Path)
	{
		return Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}

	FVector RandomInCone(const FVector& Dir, float HalfAngleDeg)
	{
		return FMath::VRandCone(Dir, FMath::DegreesToRadians(HalfAngleDeg));
	}

	float Rand(float A, float B) { return FMath::FRandRange(A, B); }

	bool NameHas(const FString& Name, std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* W : Words)
		{
			if (Name.Contains(W, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}
}

// ===========================================================================
// Setup

TStatId UHoldoverImpactSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHoldoverImpactSubsystem, STATGROUP_Tickables);
}

bool UHoldoverImpactSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UHoldoverImpactSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UHoldoverBallisticsSubsystem>();
	Super::Initialize(Collection);
	if (UWorld* World = GetWorld())
	{
		if (UHoldoverBallisticsSubsystem* B = World->GetSubsystem<UHoldoverBallisticsSubsystem>())
		{
			BallisticsHandle = B->OnBulletImpact.AddUObject(this, &UHoldoverImpactSubsystem::OnBallisticsImpact);
		}
	}
}

void UHoldoverImpactSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UHoldoverBallisticsSubsystem* B = World->GetSubsystem<UHoldoverBallisticsSubsystem>())
		{
			B->OnBulletImpact.Remove(BallisticsHandle);
		}
	}
	Super::Deinitialize();
}

void UHoldoverImpactSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	EnsureReady();
}

void UHoldoverImpactSubsystem::EnsureReady()
{
	UWorld* World = GetWorld();
	if (bReady || !World || !World->HasBegunPlay())
	{
		return;
	}
	bReady = true;

	FActorSpawnParameters Params;
	Params.Name = TEXT("HoldoverImpacts");
	Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	Params.ObjectFlags = RF_Transient;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();

	MarkMaterials.SetNum(static_cast<int32>(EAtlas::Num));
	MarkMaterials[static_cast<int32>(EAtlas::Paper)] = LoadMat(TEXT("/Game/FX/Impacts/MI_Mark_Paper.MI_Mark_Paper"));
	MarkMaterials[static_cast<int32>(EAtlas::Steel)] = LoadMat(TEXT("/Game/FX/Impacts/MI_Mark_Steel.MI_Mark_Steel"));
	MarkMaterials[static_cast<int32>(EAtlas::Wood)] = LoadMat(TEXT("/Game/FX/Impacts/MI_Mark_Wood.MI_Mark_Wood"));
	MarkMaterials[static_cast<int32>(EAtlas::Ground)] = LoadMat(TEXT("/Game/FX/Impacts/MI_Mark_Ground.MI_Mark_Ground"));

	UStaticMesh* Plane = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/Plane.Plane"), nullptr, LOAD_NoWarn | LOAD_Quiet));

	auto MakePool = [&](const TCHAR* Name, const TCHAR* MatPath, int32 Count, int32 Floats, bool bShadow, TArray<FParticle>& Out, EKind Kind)
	{
		UMaterialInterface* Mat = LoadMat(MatPath);
		if (!Mat || !Plane)
		{
			if (!bWarned)
			{
				bWarned = true;
				UE_LOG(LogHoldover, Warning, TEXT("Impact materials not found in /Game/FX/Impacts (run tools/unreal/import_impacts.py): no debris or dust will show."));
			}
			return (UInstancedStaticMeshComponent*)nullptr;
		}
		UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(Holder, Name);
		ISM->SetStaticMesh(Plane);
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetupAttachment(Root);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCastShadow(bShadow);
		ISM->bReceivesDecals = false;
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetMaterial(0, Mat);
		ISM->RegisterComponent();
		ISM->SetNumCustomDataFloats(Floats);
		TArray<FTransform> Hidden;
		Hidden.Init(FTransform(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector::ZeroVector), Count);
		ISM->AddInstances(Hidden, false, true);
		Out.SetNum(Count);
		for (FParticle& P : Out)
		{
			P.Kind = Kind;
		}
		return ISM;
	};
	BitsISM = MakePool(TEXT("ImpactBits"), TEXT("/Game/FX/Impacts/M_ImpactBits.M_ImpactBits"), NumBits, 2, true, Bits, EKind::Bit);
	DustISM = MakePool(TEXT("ImpactDust"), TEXT("/Game/FX/Impacts/M_ImpactDust.M_ImpactDust"), NumDust, 5, false, Dust, EKind::Dust);
	SparkISM = MakePool(TEXT("ImpactSparks"), TEXT("/Game/FX/Impacts/M_ImpactSpark.M_ImpactSpark"), NumSparks, 4, false, Sparks, EKind::Spark);
	if (DustISM)
	{
		DustISM->SetTranslucentSortPriority(1);
	}
}

void UHoldoverImpactSubsystem::ClearAll(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (UHoldoverImpactSubsystem* S = World ? World->GetSubsystem<UHoldoverImpactSubsystem>() : nullptr)
	{
		S->ClearAllInternal();
	}
}

void UHoldoverImpactSubsystem::ClearAllInternal()
{
	for (UDecalComponent* D : Marks)
	{
		if (IsValid(D))
		{
			D->DestroyComponent();
		}
	}
	Marks.Reset();
	for (TArray<FParticle>* Pool : { &Bits, &Dust, &Sparks })
	{
		for (FParticle& P : *Pool)
		{
			if (P.bActive)
			{
				P.bActive = false;
				P.Life = -1.f; // hidden on the next update
			}
		}
	}
	PendingSounds.Reset();
}

void UHoldoverImpactSubsystem::ClearMarksOn(AActor* Actor)
{
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	UHoldoverImpactSubsystem* S = World ? World->GetSubsystem<UHoldoverImpactSubsystem>() : nullptr;
	if (!S)
	{
		return;
	}
	for (int32 i = S->Marks.Num() - 1; i >= 0; --i)
	{
		UDecalComponent* D = S->Marks[i];
		if (!IsValid(D) || D->GetOwner() == Actor || (D->GetAttachParent() && D->GetAttachParent()->GetOwner() == Actor))
		{
			if (IsValid(D))
			{
				D->DestroyComponent();
			}
			S->Marks.RemoveAt(i);
		}
	}
}

// ===========================================================================
// Entry

void UHoldoverImpactSubsystem::OnBallisticsImpact(const FHoldoverBulletImpact& Impact, EHoldoverImpactResult Result)
{
	SpawnImpact(Impact.Hit, Impact.Velocity, Impact.MassKg, Impact.DiameterCm,
		Result == EHoldoverImpactResult::Exited || Impact.bExit, Result == EHoldoverImpactResult::Ricocheted, Result == EHoldoverImpactResult::PassedThrough,
		Impact.bTumbling);
}

const TCHAR* UHoldoverImpactSubsystem::SurfaceName(EHoldoverImpactSurface Surface)
{
	switch (Surface)
	{
	case EHoldoverImpactSurface::Paper: return TEXT("Paper");
	case EHoldoverImpactSurface::Cardboard: return TEXT("Cardboard");
	case EHoldoverImpactSurface::Steel: return TEXT("Steel");
	case EHoldoverImpactSurface::Wood: return TEXT("Wood");
	case EHoldoverImpactSurface::Bark: return TEXT("Bark");
	case EHoldoverImpactSurface::Dirt: return TEXT("Dirt");
	case EHoldoverImpactSurface::Litter: return TEXT("Litter");
	case EHoldoverImpactSurface::Grass: return TEXT("Grass");
	case EHoldoverImpactSurface::Moss: return TEXT("Moss");
	case EHoldoverImpactSurface::Gravel: return TEXT("Gravel");
	case EHoldoverImpactSurface::Rock: return TEXT("Rock");
	case EHoldoverImpactSurface::Concrete: return TEXT("Concrete");
	default: return TEXT("Default");
	}
}

EHoldoverImpactSurface UHoldoverImpactSubsystem::ClassifySurface(const FHitResult& Hit) const
{
	AActor* Actor = Hit.GetActor();
	UPrimitiveComponent* Comp = Hit.GetComponent();

	// Paper targets: the thin backer carries the paper; its legs are sawn wood.
	if (AHoldoverPaperTarget* Target = Cast<AHoldoverPaperTarget>(Actor))
	{
		if (Comp && Comp->GetRelativeScale3D().X < 0.025f)
		{
			const FVector Local = Target->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
			const float FaceZ = Local.Z - Target->CentreHeight;
			const bool bOnPaper = FMath::Abs(Local.Y) <= Target->PaperSize.X * 0.5f && FMath::Abs(FaceZ) <= Target->PaperSize.Y * 0.5f;
			return bOnPaper ? EHoldoverImpactSurface::Paper : EHoldoverImpactSurface::Cardboard;
		}
		return EHoldoverImpactSurface::Wood;
	}

	EPhysicalSurface Surface = SurfaceType_Default;
	if (const UPhysicalMaterial* PM = Hit.PhysMaterial.Get())
	{
		Surface = PM->SurfaceType.GetValue();
	}

	// Instanced pieces of the forest: rocks, logs, stumps and the hidden trunk colliders of the trees.
	const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Comp);
	const FString MeshName = (ISM && ISM->GetStaticMesh()) ? ISM->GetStaticMesh()->GetName() : FString();
	if (ISM && (ISM->GetName().Contains(TEXT("Trunk")) || !ISM->IsVisible()))
	{
		return EHoldoverImpactSurface::Bark;
	}
	if (ISM && NameHas(MeshName, { TEXT("rock"), TEXT("boulder"), TEXT("stone"), TEXT("cliff"), TEXT("granite") }))
	{
		return EHoldoverImpactSurface::Rock;
	}
	if (ISM && NameHas(MeshName, { TEXT("trunk"), TEXT("stump"), TEXT("log"), TEXT("root"), TEXT("branch"), TEXT("twig"), TEXT("wood") }))
	{
		return EHoldoverImpactSurface::Bark;
	}

	switch (Surface)
	{
	case SurfaceType1: return EHoldoverImpactSurface::Paper;
	case SurfaceType2: return EHoldoverImpactSurface::Steel;
	case SurfaceType3: return EHoldoverImpactSurface::Wood;
	case SurfaceType5: return EHoldoverImpactSurface::Gravel;
	case SurfaceType6: return EHoldoverImpactSurface::Grass;
	case SurfaceType7: return EHoldoverImpactSurface::Concrete;
	case SurfaceType4:
	{
		// The woods range paints its floor: say which of grass, bare soil, gravel, moss or leaf litter is here.
		if (const AHoldoverWoodsRange* Woods = Cast<AHoldoverWoodsRange>(Actor))
		{
			const FVector L = Woods->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint) / 100.f;
			const FLinearColor W = Woods->SurfaceWeights(L.X, L.Y);
			const float Litter = FMath::Max(0.f, 1.f - W.R - W.G - W.B - W.A);
			const float Sum = W.R + W.G + W.B + W.A + Litter;
			float Pick = FMath::FRand() * FMath::Max(Sum, 1e-3f);
			if ((Pick -= W.R) < 0.f) return EHoldoverImpactSurface::Grass;
			if ((Pick -= W.G) < 0.f) return EHoldoverImpactSurface::Dirt;
			if ((Pick -= W.B) < 0.f) return EHoldoverImpactSurface::Gravel;
			if ((Pick -= W.A) < 0.f) return EHoldoverImpactSurface::Moss;
			return EHoldoverImpactSurface::Litter;
		}
		return EHoldoverImpactSurface::Dirt;
	}
	default:
		break;
	}
	// An unmarked floor (the gray test range, a level without physical materials) is treated as bare soil, so a shot
	// into the ground always throws dirt rather than the neutral chip of an unknown hard surface.
	if (Hit.ImpactNormal.Z > 0.6f && !ISM)
	{
		return EHoldoverImpactSurface::Dirt;
	}
	return EHoldoverImpactSurface::Default;
}

void UHoldoverImpactSubsystem::SpawnImpact(const FHitResult& Hit, const FVector& Velocity, float MassKg, float DiameterCm,
	bool bExit, bool bRicochet, bool bPassedThrough, bool bTumbling)
{
	EnsureReady();
	if (!Holder)
	{
		return;
	}
	const FVector Dir = Velocity.GetSafeNormal();
	const float Speed = Velocity.Size() / 100.f; // m/s
	const float Energy = 0.5f * FMath::Max(MassKg, 0.001f) * Speed * Speed; // J
	const float Diameter = FMath::Max(DiameterCm, 0.4f);
	const bool bRifle = Speed >= RifleSpeed;
	EHoldoverImpactSurface Surface = ClassifySurface(Hit);
	if (bTestForce && (Surface == EHoldoverImpactSurface::Default || Surface == EHoldoverImpactSurface::Dirt || Surface == EHoldoverImpactSurface::Litter || Surface == EHoldoverImpactSurface::Grass
		|| Surface == EHoldoverImpactSurface::Moss || Surface == EHoldoverImpactSurface::Gravel))
	{
		Surface = TestForce;
	}

	if (TestStep >= 0)
	{
		TestLog.Add(FString::Printf(TEXT("hit %s at %s, %.0f m/s, %.0f J, %s"), SurfaceName(Surface), *Hit.ImpactPoint.ToCompactString(), Speed, Energy,
			bExit ? TEXT("exit") : bRicochet ? TEXT("ricochet") : bPassedThrough ? TEXT("through") : TEXT("stopped")));
		TestImpactTime = GetWorld()->GetTimeSeconds();
	}

	switch (Surface)
	{
	case EHoldoverImpactSurface::Paper:
	case EHoldoverImpactSurface::Cardboard:
		if (!bExit)
		{
			ImpactPaper(Hit, Dir, Speed, Diameter, Surface == EHoldoverImpactSurface::Cardboard, bRifle, bTumbling);
		}
		break;
	case EHoldoverImpactSurface::Steel:
		ImpactSteel(Hit, Dir, Speed, Diameter, Energy, bRifle);
		break;
	case EHoldoverImpactSurface::Wood:
	case EHoldoverImpactSurface::Bark:
		ImpactWood(Hit, Dir, Speed, Diameter, Energy, bExit, Surface == EHoldoverImpactSurface::Bark);
		break;
	case EHoldoverImpactSurface::Dirt:
	case EHoldoverImpactSurface::Litter:
	case EHoldoverImpactSurface::Grass:
	case EHoldoverImpactSurface::Moss:
		ImpactGround(Hit, Dir, Speed, Diameter, Energy, Surface, bRicochet);
		break;
	default:
		ImpactHard(Hit, Dir, Speed, Diameter, Energy, Surface, bRicochet);
		break;
	}

	if (bRicochet)
	{
		QueueSound(TEXT("Ricochet"), Hit.ImpactPoint, 0.9f, Rand(0.85f, 1.15f), true);
	}
}

// ===========================================================================
// Marks

UDecalComponent* UHoldoverImpactSubsystem::AddMark(EAtlas Atlas, int32 Frame, const FHitResult& Hit, const FVector& Point, const FVector& Normal,
	float WidthCm, float HeightCm, float DepthCm, float RollDeg, const FLinearColor& Tint)
{
	UMaterialInterface* Mat = MarkMaterials.IsValidIndex(static_cast<int32>(Atlas)) ? MarkMaterials[static_cast<int32>(Atlas)].Get() : nullptr;
	USceneComponent* Parent = Hit.GetComponent();
	if (!Mat)
	{
		return nullptr;
	}
	if (!Parent)
	{
		Parent = Holder->GetRootComponent();
	}

	// A decal projects along its X: point X into the surface, then turn it about that axis. The decal shader reads
	// its texture with U along the box's local Z and V along local -Y (DeferredDecal.usf swizzles the position .zyx),
	// so the mark's width (U) is the box's Z size and its height (V) the Y size.
	const FRotator Rot = (FRotationMatrix::MakeFromX(-Normal).ToQuat() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(RollDeg + MarkRollOffset))).Rotator();
	const FVector Size(DepthCm * 0.5f, HeightCm * 0.5f, WidthCm * 0.5f);
	UDecalComponent* D = UGameplayStatics::SpawnDecalAttached(Mat, Size, Parent, NAME_None, Point, Rot, EAttachLocation::KeepWorldPosition, 0.f);
	if (!D)
	{
		return nullptr;
	}
	D->SetFadeScreenSize(MarkFadeScreenSize);
	D->SortOrder = ++MarkSort;
	if (UMaterialInstanceDynamic* MID = D->CreateDynamicMaterialInstance())
	{
		MID->SetScalarParameterValue(TEXT("Frame"), static_cast<float>(Frame));
		MID->SetVectorParameterValue(TEXT("Tint"), Tint);
	}
	Marks.Add(D);
	while (Marks.Num() > MaxMarks)
	{
		if (IsValid(Marks[0]))
		{
			Marks[0]->DestroyComponent();
		}
		Marks.RemoveAt(0);
	}
	return D;
}

FLinearColor UHoldoverImpactSubsystem::MarkTint(float Bright) const
{
	const float B = Bright * Rand(0.88f, 1.08f);
	const float Warm = Rand(0.f, 0.04f);
	return FLinearColor(B * (1.f + Warm), B, B * (1.f - Warm), 1.f);
}

float UHoldoverImpactSubsystem::AlongRoll(const FVector& Normal, const FVector& Dir) const
{
	// Roll that lines the mark's +U axis (the decal box's local Z) up with Dir as it lies on the surface.
	const FQuat Base = FRotationMatrix::MakeFromX(-Normal).ToQuat();
	FVector T = Dir - Normal * FVector::DotProduct(Dir, Normal);
	if (!T.Normalize())
	{
		return Rand(0.f, 360.f);
	}
	const FVector Y = Base.GetAxisY();
	const FVector Z = Base.GetAxisZ();
	// Turning by A about X takes local Y to angle A; local Z sits 90 degrees on from Y, hence the -90.
	return FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(T, Z), FVector::DotProduct(T, Y))) - 90.f;
}

float UHoldoverImpactSubsystem::GrainRoll(const FHitResult& Hit, const FVector& Normal) const
{
	// Grain runs along the longest side of a timber; standing trees and logs run along their own up axis.
	const USceneComponent* C = Hit.GetComponent();
	FVector Grain = FVector::UpVector;
	if (C && !C->IsA<UInstancedStaticMeshComponent>())
	{
		const FVector S = C->GetComponentScale().GetAbs();
		const FTransform& T = C->GetComponentTransform();
		Grain = (S.X >= S.Y && S.X >= S.Z) ? T.GetUnitAxis(EAxis::X) : (S.Y >= S.Z ? T.GetUnitAxis(EAxis::Y) : T.GetUnitAxis(EAxis::Z));
	}
	else if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C))
	{
		FTransform IT;
		if (Hit.Item >= 0 && ISM->GetInstanceTransform(Hit.Item, IT, true))
		{
			Grain = IT.GetUnitAxis(EAxis::Z);
			if (ISM->GetStaticMesh() && NameHas(ISM->GetStaticMesh()->GetName(), { TEXT("trunk"), TEXT("log"), TEXT("branch") }))
			{
				// Fallen trunks lie along their longest side.
				const FVector E = ISM->GetStaticMesh()->GetBounds().BoxExtent * IT.GetScale3D().GetAbs();
				Grain = (E.X >= E.Y && E.X >= E.Z) ? IT.GetUnitAxis(EAxis::X) : (E.Y >= E.Z ? IT.GetUnitAxis(EAxis::Y) : IT.GetUnitAxis(EAxis::Z));
			}
		}
	}
	return AlongRoll(Normal, Grain);
}

// ===========================================================================
// Paper

void UHoldoverImpactSubsystem::ImpactPaper(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, bool bCardOnly, bool bRifle, bool bTumbling)
{
	const FVector N = Hit.ImpactNormal;
	// A tumbling bullet goes through sideways: an oval "keyhole" as long as the bullet, at any turn.
	const float Cos = bTumbling ? Rand(0.4f, 0.6f) : FMath::Clamp(-FVector::DotProduct(Dir, N), 0.35f, 1.f);
	// The decal is 1 / HolePaper bullet radii wide: the hole comes out the bullet's own size, longer when it went in at an angle.
	const float W = Diameter / HolePaper;
	const float Roll = bTumbling ? Rand(0.f, 360.f) : AlongRoll(N, Dir);
	const int32 Frame = bCardOnly ? 12 + FMath::RandRange(0, 3) : (bRifle ? 4 : 0) + FMath::RandRange(0, 3);
	// Centred in front of the face so it covers the printed rings but never reaches the back of the board.
	// The box reaches 1.7 cm out and 0.9 cm in (the shader fades the outer quarter of its depth), so it covers a printed
	// face standing proud of the board and bare board alike, without reaching the back of a 1.2 cm backer.
	AddMark(EAtlas::Paper, Frame, Hit, Hit.ImpactPoint + N * 0.4f, N, W / Cos, W, 2.6f, Roll, FLinearColor::White);

	// Exit on the back of the backer: find the back face along the bullet's path.
	FVector ExitP = Hit.ImpactPoint + Dir * 1.2f;
	FVector ExitN = -N;
	if (UPrimitiveComponent* Comp = Hit.GetComponent())
	{
		FHitResult Back;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverPaperExit), true);
		if (Comp->LineTraceComponent(Back, Hit.ImpactPoint + Dir * 20.f, Hit.ImpactPoint + Dir * 0.05f, Q))
		{
			ExitP = Back.ImpactPoint;
			ExitN = Back.ImpactNormal;
		}
	}
	const float WE = W * Rand(1.0f, 1.3f);
	AddMark(EAtlas::Paper, 8 + FMath::RandRange(0, 3), Hit, ExitP + ExitN * 0.2f, ExitN, WE / Cos, WE, 1.9f, Rand(0.f, 360.f), FLinearColor::White);

	// Paper confetti and cardboard flakes blown out of the back, a whisper of fibre dust both sides.
	const FParticle Floor = MakeFloor(Hit, false);
	FBitSpec Confetti;
	Confetti.Count = FMath::RandRange(2, 5);
	Confetti.Frames = { 14, 15, 15 };
	Confetti.SizeCm = FVector2D(0.25f, 0.7f) * (Diameter / 0.9f);
	Confetti.Speed = FVector2D(150.f, 600.f);
	Confetti.ConeDeg = 35.f;
	Confetti.bFlutter = true;
	Confetti.Life = 6.f;
	SpawnBits(Confetti, ExitP, Dir, Floor, 1.f);
	SpawnDust(ExitP, Dir * Rand(150.f, 300.f), 2.f, 14.f, 0.9f, 0.22f * DustAmount, FLinearColor(0.42f, 0.38f, 0.32f), 12, 15, 5.f, 6.f);
	SpawnDust(Hit.ImpactPoint, N * 40.f, 1.5f, 8.f, 0.5f, 0.1f * DustAmount, FLinearColor(0.5f, 0.5f, 0.48f), 12, 15, 2.f, 6.f);

	QueueSound(TEXT("Impact_Paper"), Hit.ImpactPoint, 0.5f, Rand(0.92f, 1.08f));
}

// ===========================================================================
// Steel

void UHoldoverImpactSubsystem::ImpactSteel(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy, bool bRifle)
{
	const FVector N = Hit.ImpactNormal;
	const float SinA = FMath::Clamp(-FVector::DotProduct(Dir, N), 0.f, 1.f); // 1 = square on
	const float S = FMath::Clamp(FMath::Sqrt(Energy / 600.f), 0.6f, 2.4f);
	const float Cal = FMath::Clamp(Diameter / 0.9f, 0.6f, 1.6f);
	const FVector Along = (Dir - N * FVector::DotProduct(Dir, N)).GetSafeNormal();

	if (SinA < 0.34f)
	{
		// Glancing: lead and paint wiped along the plate.
		const float L = 11.f * Cal * Rand(0.85f, 1.15f);
		AddMark(EAtlas::Steel, 6 + FMath::RandRange(0, 1), Hit, Hit.ImpactPoint, N, L, L * 0.45f, 4.f, AlongRoll(N, Dir), FLinearColor::White);
	}
	else if (bRifle)
	{
		const float W = 13.f * Cal * Rand(0.85f, 1.15f) * FMath::Sqrt(S / 1.6f);
		AddMark(EAtlas::Steel, 8 + FMath::RandRange(0, 3), Hit, Hit.ImpactPoint, N, W, W, 4.f, Rand(0.f, 360.f), FLinearColor::White);
	}
	else
	{
		const float W = 18.f * Cal * Rand(0.85f, 1.2f);
		AddMark(EAtlas::Steel, FMath::RandRange(0, 5), Hit, Hit.ImpactPoint, N, W / FMath::Max(SinA, 0.6f), W, 4.f, AlongRoll(N, Dir), FLinearColor::White);
	}

	// The bullet comes apart on the plate: its pieces fly out flat along the face, more of them downrange of the strike.
	const FParticle Floor = MakeFloor(Hit, false);
	FBitSpec Frags;
	Frags.Count = FMath::RoundToInt(Rand(14.f, 26.f) * S);
	Frags.Frames = { 10, 10, 11 };
	Frags.SizeCm = FVector2D(0.12f, 0.35f);
	Frags.Speed = FVector2D(1500.f, 4000.f);
	Frags.ConeDeg = 180.f;
	Frags.Brightness = 1.2f;
	Frags.Life = 1.2f;
	Frags.Drag = 1.5f;
	for (int32 i = 0; i < Frags.Count; ++i)
	{
		// Directions in the plate's plane (a thin disc), tilted a little off the face.
		const float A = Rand(0.f, 2.f * PI);
		const FVector T1 = FVector::CrossProduct(N, FMath::Abs(N.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
		const FVector T2 = FVector::CrossProduct(N, T1);
		FVector D = (T1 * FMath::Cos(A) + T2 * FMath::Sin(A) + N * Rand(0.03f, 0.25f) + Along * (1.f - SinA) * 1.5f).GetSafeNormal();
		FBitSpec One = Frags;
		One.Count = 1;
		One.ConeDeg = 2.f;
		SpawnBits(One, Hit.ImpactPoint + N * 0.3f, D, Floor, 1.f);
	}

	// Lead dust: a grey ring of smoke that spreads along the plate.
	const FLinearColor Lead(0.2f, 0.2f, 0.21f);
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector Out = (N * 0.4f + FMath::VRand() * 0.8f).GetSafeNormal();
		SpawnDust(Hit.ImpactPoint + N * 1.f, Out * Rand(120.f, 260.f) * S, 3.f * Cal, Rand(12.f, 20.f) * FMath::Sqrt(S), Rand(0.5f, 0.9f),
			Rand(0.08f, 0.14f) * DustAmount, Lead, 0, 7, 10.f, 4.f);
	}

	// Jacketed rifle bullets throw sparks and a short flash; lead pistol bullets only now and then a dull orange spark.
	const int32 NumSpark = FMath::RoundToInt((bRifle ? Rand(14.f, 26.f) * S : (FMath::FRand() < 0.3f ? Rand(1.f, 4.f) : 0.f)) * SparkAmount);
	if (NumSpark > 0)
	{
		SpawnSparks(Hit.ImpactPoint + N * 0.5f, N, Along * (1.f - SinA), NumSpark, bRifle ? 1800.f : 1000.f, 0.8f,
			bRifle ? FLinearColor(1.f, 0.55f, 0.22f) : FLinearColor(1.f, 0.4f, 0.12f), bRifle ? 0.8f : 0.4f);
	}
	if (bRifle)
	{
		// Flash where the jacket vaporises: one bright card, a frame or two.
		if (FParticle* P = Grab(EKind::Spark))
		{
			// 3 cm toward the eye, so the glow sits over the strike from any angle and doesn't sink into the steel.
			FVector ToEye = N;
			const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
			if (PC && PC->PlayerCameraManager)
			{
				ToEye = (PC->PlayerCameraManager->GetCameraLocation() - Hit.ImpactPoint).GetSafeNormal(UE_SMALL_NUMBER, N);
			}
			P->Pos = Hit.ImpactPoint + ToEye * 3.f;
			P->Vel = FVector::ZeroVector;
			P->Life = Rand(0.012f, 0.025f);
			P->Size0 = FVector2D(4.f, 4.f) * FMath::Sqrt(S);
			P->Size1 = P->Size0 * 1.5f;
			P->Peak = 1.2f * SparkAmount;
			P->Color = FLinearColor(1.f, 0.75f, 0.45f);
			P->Gravity = 0.f;
			P->Drag = 0.f;
			P->bFacing = true;
		}
	}

	// The ring: a big plate rings lower and longer than a small popper head.
	float Radius = 20.f;
	if (const UPrimitiveComponent* C = Hit.GetComponent())
	{
		Radius = FMath::Max(C->Bounds.SphereRadius, 4.f);
	}
	const float Pitch = FMath::Clamp(FMath::Sqrt(22.f / Radius), 0.62f, 1.6f) * Rand(0.97f, 1.03f);
	QueueSound(bRifle ? TEXT("Impact_SteelRifle") : TEXT("Impact_Steel"), Hit.ImpactPoint, FMath::Clamp(0.7f + 0.15f * S, 0.7f, 1.1f), Pitch, true);
}

// ===========================================================================
// Wood and bark

void UHoldoverImpactSubsystem::ImpactWood(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy, bool bExit, bool bBark)
{
	const FVector N = Hit.ImpactNormal;
	const float S = FMath::Clamp(FMath::Sqrt(Energy / 600.f), 0.6f, 2.4f);
	const float Roll = GrainRoll(Hit, N);
	// Trunk colliders are simple cylinders: the visible bark can sit a few cm off them, so bark marks project deeper.
	const float Depth = bBark ? 40.f : 4.f;
	// Darker on bark: fresh wood in a shaded trunk or log shouldn't glow. One brightness for all channels and only a
	// slight warm shift, so the browns never drift to pink.
	const FLinearColor Tint = MarkTint(bBark ? 0.8f : 1.f);
	if (bBark)
	{
		const float W = 8.f * FMath::Sqrt(S) * Rand(0.8f, 1.2f);
		AddMark(EAtlas::Wood, 8 + FMath::RandRange(0, 3), Hit, Hit.ImpactPoint, N, W, W * 1.2f, Depth, Roll, Tint);
	}
	else if (bExit)
	{
		const float W = Diameter * 10.f * FMath::Pow(S, 0.3f) * Rand(0.9f, 1.3f);
		AddMark(EAtlas::Wood, 4 + FMath::RandRange(0, 3), Hit, Hit.ImpactPoint, N, W * 1.4f, W, Depth, Roll, Tint);
	}
	else
	{
		const float W = Diameter * 14.3f * Rand(0.9f, 1.1f);
		AddMark(EAtlas::Wood, FMath::RandRange(0, 3), Hit, Hit.ImpactPoint, N, W, W, Depth, Roll, Tint);
	}

	// Splinters, chips and bark flakes: thrown back toward the shooter on entry, forward out of an exit.
	const FVector R = Dir - 2.f * FVector::DotProduct(Dir, N) * N;
	const FVector Throw = bExit ? Dir : (N * 0.75f + R * 0.45f).GetSafeNormal();
	const FParticle Floor = MakeFloor(Hit, false);
	FBitSpec Spl;
	Spl.Count = FMath::RoundToInt(Rand(4.f, 8.f) * S * (bExit ? 1.6f : 1.f));
	Spl.Frames = { 4, 7, 7, 6 };
	Spl.SizeCm = FVector2D(0.6f, 2.2f) * (bExit ? 1.4f : 1.f);
	Spl.Speed = FVector2D(250.f, 900.f);
	Spl.ConeDeg = 40.f;
	Spl.Aspect = 3.f;
	Spl.Life = 5.f;
	SpawnBits(Spl, Hit.ImpactPoint + N * 0.5f, Throw, Floor, 1.f);
	if (bBark)
	{
		FBitSpec Chips;
		Chips.Count = FMath::RoundToInt(Rand(6.f, 12.f) * S);
		Chips.Frames = { 5, 5, 6 };
		Chips.SizeCm = FVector2D(0.5f, 2.2f);
		Chips.Speed = FVector2D(200.f, 700.f);
		Chips.ConeDeg = 45.f;
		Chips.Life = 5.f;
		SpawnBits(Chips, Hit.ImpactPoint + N * 0.5f, Throw, Floor, 1.f);
	}
	const FLinearColor Sawdust = bBark ? FLinearColor(0.2f, 0.16f, 0.11f) : FLinearColor(0.38f, 0.3f, 0.2f);
	for (int32 i = 0; i < 2; ++i)
	{
		SpawnDust(Hit.ImpactPoint + N * 1.f, Throw * Rand(80.f, 200.f), 3.f, Rand(14.f, 24.f) * S, Rand(0.8f, 1.5f), Rand(0.2f, 0.35f) * DustAmount,
			Sawdust, 0, 7, 6.f, 4.f);
	}
	QueueSound(bBark ? TEXT("Impact_Bark") : TEXT("Impact_Wood"), Hit.ImpactPoint, 0.8f, Rand(0.9f, 1.1f));
}

// ===========================================================================
// Soft ground

void UHoldoverImpactSubsystem::ImpactGround(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy,
	EHoldoverImpactSurface Surface, bool bRicochet)
{
	const FVector N = Hit.ImpactNormal;
	const float S = FMath::Clamp(FMath::Sqrt(Energy / 600.f), 0.6f, 2.4f);
	const float SinA = FMath::Clamp(-FVector::DotProduct(Dir, N), 0.15f, 1.f);
	const FVector R = Dir - 2.f * FVector::DotProduct(Dir, N) * N;
	// Earth is thrown up and on in the bullet's direction: more along the ground the flatter it came in.
	const FVector Throw = (N * (0.4f + 0.6f * SinA) + R * (1.1f - SinA)).GetSafeNormal();
	const float Stretch = FMath::Clamp(1.f / SinA, 1.f, 1.5f);  // the textures already reach further downrange

	int32 Frame0 = 0;
	// Greyer browns (round 4: the soil spray read orange).
	FLinearColor Soil(0.095f, 0.082f, 0.07f), DryDust(0.18f, 0.16f, 0.14f);
	float PuffGain = 1.f;  // leaves and moss throw up fine debris that reads faint against the dark floor: more of it
	switch (Surface)
	{
	case EHoldoverImpactSurface::Litter: Frame0 = 4; DryDust = FLinearColor(0.26f, 0.22f, 0.17f); PuffGain = 1.8f; break;
	case EHoldoverImpactSurface::Grass: Frame0 = 12; break;
	case EHoldoverImpactSurface::Moss: Frame0 = 14; Soil = FLinearColor(0.11f, 0.1f, 0.075f); DryDust = FLinearColor(0.3f, 0.27f, 0.22f); PuffGain = 1.6f; break;  // pale grey-brown: reads against green
	default: break;
	}
	const int32 FrameSpan = (Surface == EHoldoverImpactSurface::Grass || Surface == EHoldoverImpactSurface::Moss) ? 1 : 3;
	// The crater fills about a fifth of the decal's width; the thrown earth and torn litter reach most of the way out.
	const float W = Rand(16.f, 22.f) * S;
	AddMark(EAtlas::Ground, Frame0 + FMath::RandRange(0, FrameSpan), Hit, Hit.ImpactPoint, N, W * Stretch, W, 14.f, AlongRoll(N, Dir),
		MarkTint(1.f));

	// A jet of soil spraying out of the strike, then the puff it leaves hanging, then a thin haze that drifts away.
	SpawnJet(Hit.ImpactPoint, Throw, 9.f * S, 40.f * S, Rand(0.35f, 0.6f), 0.85f * DustAmount, Soil);
	if (FMath::FRand() < 0.6f)
	{
		SpawnJet(Hit.ImpactPoint, RandomInCone(Throw, 25.f), 6.f * S, 28.f * S, Rand(0.25f, 0.45f), 0.6f * DustAmount, Soil);
	}
	const int32 Puffs = FMath::RandRange(2, 4);
	for (int32 i = 0; i < Puffs; ++i)
	{
		SpawnDust(Hit.ImpactPoint + N * 3.f, RandomInCone(Throw, 30.f) * Rand(120.f, 320.f) * FMath::Sqrt(S), Rand(6.f, 10.f) * S, Rand(25.f, 45.f) * S,
			Rand(1.8f, 3.2f), FMath::Min(Rand(0.28f, 0.42f) * PuffGain, 0.7f) * DustAmount, DryDust, 0, 7, 12.f, 2.5f, Rand(0.f, 0.04f));
	}
	SpawnDust(Hit.ImpactPoint + N * 10.f, Throw * 60.f, 20.f * S, 80.f * S, Rand(4.f, 6.f), 0.1f * PuffGain * DustAmount, DryDust, 12, 15, 6.f, 1.5f, 0.15f);

	const FParticle Floor = MakeFloor(Hit, true);
	FBitSpec Clods;
	Clods.Count = FMath::RoundToInt(Rand(14.f, 24.f) * S * (Surface == EHoldoverImpactSurface::Dirt ? 1.f : 0.6f));
	Clods.Frames = { 8, 9, 9, 9 };
	Clods.SizeCm = FVector2D(0.35f, 1.8f);
	Clods.Speed = FVector2D(250.f, 900.f) * FMath::Sqrt(S);
	Clods.ConeDeg = 32.f;
	Clods.Brightness = 1.f;
	Clods.Life = 3.f;
	SpawnBits(Clods, Hit.ImpactPoint + N * 1.f, Throw, Floor, 1.f);

	if (Surface == EHoldoverImpactSurface::Litter)
	{
		FBitSpec Leaves;
		Leaves.Count = FMath::RoundToInt(Rand(7.f, 14.f) * S);
		Leaves.Frames = { 0, 1, 3, 3 };
		Leaves.SizeCm = FVector2D(1.5f, 5.f);
		Leaves.Speed = FVector2D(200.f, 550.f);
		Leaves.ConeDeg = 35.f;
		Leaves.bFlutter = true;
		Leaves.Life = 9.f;
		SpawnBits(Leaves, Hit.ImpactPoint + N * 2.f, Throw, Floor, 1.f);
	}
	else if (Surface == EHoldoverImpactSurface::Grass || Surface == EHoldoverImpactSurface::Moss)
	{
		FBitSpec Green;
		Green.Count = FMath::RoundToInt(Rand(6.f, 12.f) * S);
		Green.Frames = Surface == EHoldoverImpactSurface::Grass ? TArray<int32>{ 12, 12, 2 } : TArray<int32>{ 13, 13 };
		Green.SizeCm = FVector2D(1.f, 3.5f);
		Green.Speed = FVector2D(150.f, 500.f);
		Green.ConeDeg = 35.f;
		Green.bFlutter = Surface == EHoldoverImpactSurface::Grass;
		Green.Brightness = Surface == EHoldoverImpactSurface::Moss ? 1.4f : 1.f;  // moss tufts read black in shade
		Green.Life = 6.f;
		SpawnBits(Green, Hit.ImpactPoint + N * 2.f, Throw, Floor, 1.f);
	}

	const TCHAR* Set = Surface == EHoldoverImpactSurface::Litter ? TEXT("Impact_Litter") : TEXT("Impact_Dirt");
	QueueSound(Set, Hit.ImpactPoint, FMath::Clamp(0.55f + 0.2f * S, 0.5f, 1.f), Rand(0.9f, 1.1f));
}

// ===========================================================================
// Hard: gravel, rock, concrete, anything unknown

void UHoldoverImpactSubsystem::ImpactHard(const FHitResult& Hit, const FVector& Dir, float Speed, float Diameter, float Energy,
	EHoldoverImpactSurface Surface, bool bRicochet)
{
	const FVector N = Hit.ImpactNormal;
	const float S = FMath::Clamp(FMath::Sqrt(Energy / 600.f), 0.6f, 2.4f);
	const float SinA = FMath::Clamp(-FVector::DotProduct(Dir, N), 0.1f, 1.f);
	const FVector R = Dir - 2.f * FVector::DotProduct(Dir, N) * N;
	const FVector Throw = (N * (0.3f + 0.7f * SinA) + R * (1.2f - SinA)).GetSafeNormal();
	const bool bGravel = Surface == EHoldoverImpactSurface::Gravel;
	const bool bRifle = Speed >= RifleSpeed;

	const float W = (bGravel ? Rand(12.f, 16.f) : Rand(9.f, 13.f)) * S;
	AddMark(EAtlas::Ground, (bGravel ? 10 : 8) + FMath::RandRange(0, 1), Hit, Hit.ImpactPoint, N, W * FMath::Clamp(1.f / SinA, 1.f, 1.8f), W, 10.f, AlongRoll(N, Dir),
		MarkTint(1.f));

	const FLinearColor Powder = bGravel ? FLinearColor(0.22f, 0.2f, 0.17f) : FLinearColor(0.3f, 0.29f, 0.27f);
	SpawnJet(Hit.ImpactPoint, Throw, 5.f * S, 26.f * S, Rand(0.15f, 0.3f), 0.6f * DustAmount, Powder);
	for (int32 i = 0; i < 2; ++i)
	{
		SpawnDust(Hit.ImpactPoint + N * 2.f, RandomInCone(Throw, 35.f) * Rand(150.f, 350.f), 4.f * S, Rand(18.f, 30.f) * S, Rand(1.2f, 2.f),
			Rand(0.15f, 0.25f) * DustAmount, Powder, 0, 7, 8.f, 3.f);
	}
	const FParticle Floor = MakeFloor(Hit, bGravel);
	FBitSpec Chips;
	Chips.Count = FMath::RoundToInt(Rand(8.f, 16.f) * S);
	Chips.Frames = bGravel ? TArray<int32>{ 10, 10, 11, 9 } : TArray<int32>{ 11, 11, 10 };
	Chips.SizeCm = bGravel ? FVector2D(0.4f, 1.6f) : FVector2D(0.2f, 0.9f);
	Chips.Speed = FVector2D(500.f, 1600.f);
	Chips.ConeDeg = 45.f;
	Chips.Life = 3.f;
	SpawnBits(Chips, Hit.ImpactPoint + N * 0.5f, Throw, Floor, 1.f);

	// Jacketed bullets strike sparks off stone now and then; a lead bullet seldom does.
	const float SparkChance = bRifle ? 0.7f : 0.15f;
	if (FMath::FRand() < SparkChance * SparkAmount)
	{
		SpawnSparks(Hit.ImpactPoint + N * 0.5f, N, R, FMath::RandRange(2, bRifle ? 9 : 3), bRifle ? 2200.f : 1200.f, 0.3f,
			FLinearColor(1.f, 0.62f, 0.3f), bRifle ? 0.9f : 0.5f);
	}

	QueueSound(bGravel ? TEXT("Impact_Gravel") : TEXT("Impact_Rock"), Hit.ImpactPoint, 0.8f, Rand(0.9f, 1.1f));
	// A shallow hit on stone sings off even when the bullet's own flight doesn't report a ricochet.
	if (!bRicochet && !bGravel && SinA < 0.45f && FMath::FRand() < 0.6f)
	{
		QueueSound(TEXT("Ricochet"), Hit.ImpactPoint, 0.7f, Rand(0.85f, 1.15f), true);
	}
}

// ===========================================================================
// Particles

UHoldoverImpactSubsystem::FParticle UHoldoverImpactSubsystem::MakeFloor(const FHitResult& Hit, bool bGroundHit) const
{
	FParticle F;
	if (bGroundHit)
	{
		F.FloorP = Hit.ImpactPoint;
		F.FloorN = Hit.ImpactNormal;
		return F;
	}
	// Pieces from a plate, a target or a tree fall to the ground under it.
	F.FloorP = Hit.ImpactPoint - FVector(0.f, 0.f, 200.f);
	F.FloorN = FVector::UpVector;
	if (UWorld* World = GetWorld())
	{
		FHitResult Down;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverImpactFloor), false);
		if (Hit.GetActor())
		{
			Q.AddIgnoredActor(Hit.GetActor());
		}
		if (World->LineTraceSingleByChannel(Down, Hit.ImpactPoint + Hit.ImpactNormal * 2.f, Hit.ImpactPoint - FVector(0.f, 0.f, 600.f), ECC_HoldoverBullet, Q))
		{
			F.FloorP = Down.ImpactPoint;
			F.FloorN = Down.ImpactNormal;
		}
	}
	return F;
}

UHoldoverImpactSubsystem::FParticle* UHoldoverImpactSubsystem::Grab(EKind Kind)
{
	TArray<FParticle>& Pool = Kind == EKind::Bit ? Bits : Kind == EKind::Dust ? Dust : Sparks;
	int32& Next = Kind == EKind::Bit ? NextBit : Kind == EKind::Dust ? NextDust : NextSpark;
	if (Pool.Num() == 0)
	{
		return nullptr;
	}
	// Prefer a free slot near the cursor; otherwise reuse the oldest (the cursor's).
	for (int32 i = 0; i < 16; ++i)
	{
		const int32 Idx = (Next + i) % Pool.Num();
		if (!Pool[Idx].bActive)
		{
			Next = (Idx + 1) % Pool.Num();
			Pool[Idx] = FParticle();
			Pool[Idx].Kind = Kind;
			Pool[Idx].bActive = true;
			return &Pool[Idx];
		}
	}
	const int32 Idx = Next;
	Next = (Next + 1) % Pool.Num();
	Pool[Idx] = FParticle();
	Pool[Idx].Kind = Kind;
	Pool[Idx].bActive = true;
	return &Pool[Idx];
}

void UHoldoverImpactSubsystem::SpawnBits(const FBitSpec& Spec, const FVector& At, const FVector& Dir, const FParticle& Floor, float Scale)
{
	if (!BitsISM || Spec.Frames.Num() == 0)
	{
		return;
	}
	const int32 Count = FMath::Max(0, FMath::RoundToInt(Spec.Count * DebrisAmount * Scale));
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle* P = Grab(EKind::Bit);
		if (!P)
		{
			return;
		}
		const FVector D = RandomInCone(Dir, Spec.ConeDeg * Rand(0.2f, 1.f));
		// Most pieces are slow; a few are thrown hard.
		const float T = FMath::Pow(FMath::FRand(), 1.8f);
		P->Pos = At + FMath::VRand() * 0.5f;
		P->Vel = D * FMath::Lerp(Spec.Speed.X, Spec.Speed.Y, T);
		P->Life = Spec.Life * Rand(0.7f, 1.2f);
		P->Drag = Spec.bFlutter ? Rand(3.5f, 6.f) : Spec.Drag * Rand(0.6f, 1.4f);
		P->Gravity = 1.f;
		P->bFlutter = Spec.bFlutter;
		P->Rot = FQuat(FMath::VRand(), Rand(0.f, 2.f * PI));
		P->SpinAxis = FMath::VRand();
		P->SpinRate = Rand(360.f, 2200.f) * (Spec.bFlutter ? 0.4f : 1.f);
		const float Sz = FMath::Lerp(Spec.SizeCm.X, Spec.SizeCm.Y, FMath::Pow(FMath::FRand(), 1.6f));
		P->Size0 = P->Size1 = FVector2D(Sz * FMath::Sqrt(Spec.Aspect), Sz / FMath::Sqrt(Spec.Aspect));
		P->Frame = static_cast<float>(Spec.Frames[FMath::RandRange(0, Spec.Frames.Num() - 1)]);
		P->Peak = Spec.Brightness * Rand(0.8f, 1.15f);
		P->FloorP = Floor.FloorP;
		P->FloorN = Floor.FloorN;
		P->Phase = Rand(0.f, 2.f * PI);
	}
}

void UHoldoverImpactSubsystem::SpawnDust(const FVector& At, const FVector& Vel, float Size0, float Size1, float Life, float Opacity,
	const FLinearColor& Color, int32 FrameLo, int32 FrameHi, float Rise, float Drag, float Delay)
{
	if (!DustISM || Opacity <= 0.f)
	{
		return;
	}
	if (FParticle* P = Grab(EKind::Dust))
	{
		P->Pos = At;
		P->FloorP = At; // start point (dust doesn't land)
		P->Vel = Vel;
		P->Size0 = FVector2D(Size0, Size0);
		P->Size1 = FVector2D(Size1, Size1);
		P->Life = Life;
		P->Delay = Delay;
		P->Peak = Opacity;
		P->Color = Color * Rand(0.9f, 1.1f);
		P->Frame = static_cast<float>(FMath::RandRange(FrameLo, FrameHi));
		P->Gravity = Rise;
		P->Drag = Drag;
		P->bFacing = true;
		P->SpinRate = Rand(-25.f, 25.f);
		P->Phase = Rand(0.f, 360.f);
	}
}

void UHoldoverImpactSubsystem::SpawnJet(const FVector& At, const FVector& Dir, float Width, float Length, float Life, float Opacity, const FLinearColor& Color)
{
	if (!DustISM || Opacity <= 0.f)
	{
		return;
	}
	if (FParticle* P = Grab(EKind::Dust))
	{
		P->Pos = At;
		P->FloorP = At;
		P->SpinAxis = Dir.GetSafeNormal();
		P->Vel = FVector::ZeroVector;
		P->Size0 = FVector2D(Length * 0.3f, Width);
		P->Size1 = FVector2D(Length, Width * 2.2f);
		P->Life = Life;
		P->Peak = Opacity;
		P->Color = Color * Rand(0.9f, 1.1f);
		P->Frame = static_cast<float>(FMath::RandRange(8, 11));
		P->Gravity = 0.f;
		P->Drag = 0.f;
		P->bFacing = false;
	}
}

void UHoldoverImpactSubsystem::SpawnSparks(const FVector& At, const FVector& Normal, const FVector& Along, int32 Count, float Speed, float Flat,
	const FLinearColor& Color, float Brightness)
{
	if (!SparkISM)
	{
		return;
	}
	const FVector T1 = FVector::CrossProduct(Normal, FMath::Abs(Normal.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	const FVector T2 = FVector::CrossProduct(Normal, T1);
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle* P = Grab(EKind::Spark);
		if (!P)
		{
			return;
		}
		const float A = Rand(0.f, 2.f * PI);
		const FVector InPlane = T1 * FMath::Cos(A) + T2 * FMath::Sin(A);
		const FVector D = (InPlane * Flat + Normal * Rand(0.1f, 1.f) * (1.f - Flat * 0.8f) + Along * 0.8f).GetSafeNormal();
		P->Pos = At;
		P->Vel = D * Speed * Rand(0.35f, 1.f);
		P->Life = Rand(0.08f, 0.35f);
		P->Drag = Rand(1.f, 3.f);
		P->Gravity = 1.f;
		P->Size0 = P->Size1 = FVector2D(1.f, Rand(0.12f, 0.25f));
		P->Peak = Brightness * Rand(0.6f, 1.2f);
		P->Color = Color;
		P->bFacing = false;
	}
}

void UHoldoverImpactSubsystem::UpdateParticles(float Dt)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const FVector Cam = (PC && PC->PlayerCameraManager) ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const float G = World ? World->GetGravityZ() : -980.f;
	const bool bFreeze = CVarImpactFreeze.GetValueOnGameThread() != 0;
	const float Step = bFreeze ? 0.f : Dt;
	const FTransform HiddenT(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector::ZeroVector);

	auto FacingRot = [&](const FVector& Pos, float SpinDeg)
	{
		FVector ToCam = (Cam - Pos).GetSafeNormal();
		if (ToCam.IsNearlyZero())
		{
			ToCam = FVector::UpVector;
		}
		const FVector Ref = FMath::Abs(ToCam.Z) > 0.95f ? FVector::ForwardVector : FVector::UpVector;
		const FVector Side = FVector::CrossProduct(Ref, ToCam).GetSafeNormal().RotateAngleAxis(SpinDeg, ToCam);
		return FRotationMatrix::MakeFromZX(ToCam, Side).ToQuat();
	};
	auto AxialRot = [&](const FVector& Pos, const FVector& Axis)
	{
		FVector ToCam = Cam - Pos;
		FVector Nrm = ToCam - Axis * FVector::DotProduct(ToCam, Axis);
		if (!Nrm.Normalize())
		{
			Nrm = FVector::UpVector;
		}
		return FRotationMatrix::MakeFromXZ(Axis, Nrm).ToQuat();
	};

	auto Run = [&](TArray<FParticle>& Pool, UInstancedStaticMeshComponent* ISM, int32 NumFloats)
	{
		if (!ISM)
		{
			return;
		}
		bool bDirty = false;
		float Data[6] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
		for (int32 i = 0; i < Pool.Num(); ++i)
		{
			FParticle& P = Pool[i];
			if (!P.bActive)
			{
				if (P.Life < 0.f)
				{
					// Just finished: park it out of sight once.
					ISM->UpdateInstanceTransform(i, HiddenT, true, false, true);
					P.Life = 0.f;
					bDirty = true;
				}
				continue;
			}
			if (P.Delay > 0.f)
			{
				P.Delay -= Step;
				continue;
			}
			P.Age += Step;
			const float F = FMath::Clamp(P.Age / FMath::Max(P.Life, 1e-3f), 0.f, 1.f);
			FTransform T;
			bool bDone = false;

			if (P.Kind == EKind::Bit)
			{
				if (!P.bResting)
				{
					P.Vel += FVector(0.f, 0.f, G * P.Gravity) * Step;
					P.Vel -= P.Vel * FMath::Min(P.Drag * Step, 0.9f);
					FVector Move = P.Vel * Step;
					if (P.bFlutter)
					{
						// Leaves and paper see-saw down: they slide sideways as they tip.
						const float W = P.Age * 7.f + P.Phase;
						Move += FVector(FMath::Cos(W), FMath::Sin(W * 0.8f), 0.f) * 60.f * Step * FMath::Min(P.Age * 3.f, 1.f);
						Move += Wind * Step * 0.6f;
					}
					P.Pos += Move;
					P.Rot = FQuat(P.SpinAxis, FMath::DegreesToRadians(P.SpinRate * Step)) * P.Rot;
					const float Below = FVector::DotProduct(P.Pos - P.FloorP, P.FloorN);
					if (Below < 0.f)
					{
						P.Pos -= P.FloorN * Below;
						const float Vn = FVector::DotProduct(P.Vel, P.FloorN);
						FVector Vt = P.Vel - P.FloorN * Vn;
						P.Vel = Vt * 0.45f - P.FloorN * Vn * 0.22f;
						P.SpinRate *= 0.5f;
						if (P.Vel.Size() < 70.f || P.bFlutter)
						{
							// Come to rest lying on the ground, at a random turn.
							P.bResting = true;
							P.RestAge = 0.f;
							P.Pos += P.FloorN * 0.15f;
							P.Rot = FRotationMatrix::MakeFromZ(P.FloorN).ToQuat() * FQuat(FVector::UpVector, Rand(0.f, 2.f * PI));
						}
					}
				}
				else
				{
					P.RestAge += Step;
				}
				float Shrink = 1.f;
				if (P.bResting)
				{
					Shrink = 1.f - FMath::Clamp((P.RestAge - RestTime) / 2.f, 0.f, 1.f);
					bDone = P.RestAge > RestTime + 2.f;
				}
				else
				{
					bDone = P.Age > P.Life + 8.f; // never landed (fell off an edge)
				}
				T = FTransform(P.Rot, P.Pos, FVector(P.Size0.X / 100.f * Shrink, P.Size0.Y / 100.f * Shrink, 1.f));
				Data[0] = P.Frame;
				Data[1] = P.Peak;
			}
			else if (P.Kind == EKind::Dust)
			{
				bDone = P.Age >= P.Life;
				const float Grow = 1.f - FMath::Pow(1.f - F, 2.6f);
				const FVector2D Size = FMath::Lerp(P.Size0, P.Size1, Grow);
				float Alpha;
				if (P.bFacing)
				{
					const float Travel = P.Drag > 0.f ? (1.f - FMath::Exp(-P.Drag * P.Age)) / P.Drag : P.Age;
					P.Pos = P.FloorP + P.Vel * Travel + FVector(0.f, 0.f, 0.5f * P.Gravity * P.Age * P.Age) + Wind * P.Age;
					T = FTransform(FacingRot(P.Pos, P.Phase + P.SpinRate * P.Age), P.Pos, FVector(Size.X / 100.f, Size.Y / 100.f, 1.f));
					Alpha = P.Peak * FMath::Clamp(P.Age / 0.05f, 0.f, 1.f) * FMath::Pow(1.f - F, 1.5f);
				}
				else
				{
					// Jet: rooted at the strike, shooting out along its axis, falling back as it fades.
					const FVector Axis = P.SpinAxis;
					const FVector Center = P.FloorP + Axis * Size.X * 0.5f;
					T = FTransform(AxialRot(Center, Axis), Center, FVector(Size.X / 100.f, Size.Y / 100.f, 1.f));
					Alpha = P.Peak * FMath::Pow(1.f - F, 1.3f);
				}
				Data[0] = P.Frame;
				Data[1] = Alpha;
				Data[2] = P.Color.R;
				Data[3] = P.Color.G;
				Data[4] = P.Color.B;
			}
			else
			{
				bDone = P.Age >= P.Life;
				P.Vel += FVector(0.f, 0.f, G * P.Gravity) * Step;
				P.Vel -= P.Vel * FMath::Min(P.Drag * Step, 0.9f);
				P.Pos += P.Vel * Step;
				const float Bright = P.Peak * FMath::Pow(1.f - F, 1.2f);
				if (P.bFacing)
				{
					const FVector2D Size = FMath::Lerp(P.Size0, P.Size1, F);
					T = FTransform(FacingRot(P.Pos, 0.f), P.Pos, FVector(Size.X / 100.f, Size.Y / 100.f, 1.f));
				}
				else
				{
					// A streak as long as the spark travels in about a hundredth of a second (what the eye blurs).
					const float Speed = P.Vel.Size();
					const FVector Axis = Speed > 1.f ? P.Vel / Speed : FVector::UpVector;
					const float Len = FMath::Clamp(Speed * 0.005f, 0.5f, 12.f);
					const FVector Center = P.Pos - Axis * Len * 0.5f;
					T = FTransform(AxialRot(Center, Axis), Center, FVector(Len / 100.f, P.Size0.Y / 100.f, 1.f));
				}
				Data[0] = Bright;
				Data[1] = P.Color.R;
				Data[2] = P.Color.G;
				Data[3] = P.Color.B;
			}

			if (bDone)
			{
				P.bActive = false;
				ISM->UpdateInstanceTransform(i, HiddenT, true, false, true);
				bDirty = true;
				continue;
			}
			ISM->UpdateInstanceTransform(i, T, true, false, true);
			ISM->SetCustomData(i, TArrayView<const float>(Data, NumFloats), false);
			bDirty = true;
		}
		if (bDirty)
		{
			ISM->MarkRenderStateDirty();
		}
	};
	Run(Bits, BitsISM, 2);
	Run(Dust, DustISM, 5);
	Run(Sparks, SparkISM, 4);
}

// ===========================================================================
// Sound

USoundAttenuation* UHoldoverImpactSubsystem::Attenuation(bool bFar)
{
	TObjectPtr<USoundAttenuation>& Att = bFar ? FarAtt : NearAtt;
	if (!Att)
	{
		Att = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& S = Att->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.AttenuationShape = EAttenuationShape::Sphere;
		S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		S.AttenuationShapeExtents = FVector(bFar ? 300.f : 150.f, 0.f, 0.f);
		// Steel and ricochets carry the length of the range; a thud in the dirt dies out in a few tens of metres.
		S.FalloffDistance = bFar ? 30000.f : 7000.f;
		S.dBAttenuationAtMax = -50.f;
		S.bAttenuateWithLPF = true;
		S.LPFRadiusMin = bFar ? 2000.f : 800.f;
		S.LPFRadiusMax = bFar ? 30000.f : 7000.f;
		S.LPFFrequencyAtMin = 20000.f;
		S.LPFFrequencyAtMax = bFar ? 4500.f : 3000.f;
	}
	return Att;
}

void UHoldoverImpactSubsystem::QueueSound(const FString& Set, const FVector& Location, float InVolume, float Pitch, bool bFar)
{
	// Missing sets fall back to their nearest kin, so a partial import still sounds right.
	static const TMap<FString, FString> Fallback = {
		{ TEXT("Impact_Litter"), TEXT("Impact_Dirt") },
		{ TEXT("Impact_Bark"), TEXT("Impact_Wood") },
		{ TEXT("Impact_Gravel"), TEXT("Impact_Rock") },
		{ TEXT("Impact_SteelRifle"), TEXT("Impact_Steel") },
	};
	FString Name = Set;
	const TArray<TObjectPtr<USoundBase>>* List = &HoldoverAudio::LoadSet(TEXT("Impacts"), Name);
	if (List->Num() == 0)
	{
		if (const FString* F = Fallback.Find(Set))
		{
			Name = *F;
			List = &HoldoverAudio::LoadSet(TEXT("Impacts"), Name);
		}
	}
	USoundBase* Sound = HoldoverAudio::PickVariant(*List, LastVariant.FindOrAdd(Name, -1));
	if (!Sound)
	{
		return;
	}
	FPendingSound P;
	P.Sound = Sound;
	P.Location = Location;
	P.Volume = InVolume * Volume;
	P.Pitch = Pitch;
	P.bFar = bFar;
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC && PC->PlayerCameraManager)
	{
		P.Delay = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Location) / 100.f / FMath::Max(SpeedOfSound, 1.f);
	}
	PendingSounds.Add(P);
}

// ===========================================================================
// Tick

void UHoldoverImpactSubsystem::Tick(float DeltaTime)
{
	EnsureReady();
	UpdateParticles(DeltaTime);

	for (int32 i = PendingSounds.Num() - 1; i >= 0; --i)
	{
		FPendingSound& S = PendingSounds[i];
		S.Delay -= DeltaTime;
		if (S.Delay <= 0.f)
		{
			if (!Concurrency)
			{
				Concurrency = NewObject<USoundConcurrency>(this);
				Concurrency->Concurrency.MaxCount = 10;
				Concurrency->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopQuietest;
			}
			if (USoundBase* Sound = S.Sound.Get())
			{
				UGameplayStatics::PlaySoundAtLocation(this, Sound, S.Location, FRotator::ZeroRotator, S.Volume, S.Pitch, 0.f,
					Attenuation(S.bFar), Concurrency);
			}
			PendingSounds.RemoveAtSwap(i);
		}
	}

	UpdateTestShots(DeltaTime);
}

// ===========================================================================
// Test pictures: holdover.ImpactShots 1

void UHoldoverImpactSubsystem::PlaceTestCamera(const FVector& At, const FVector& LookAt)
{
	HideOccluders(At, LookAt);
	if (TestCamera)
	{
		TestCamera->SetActorLocationAndRotation(At, (LookAt - At).Rotation());
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			if (PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->SetGameCameraCutThisFrame(); // no motion blur or eye-adaptation smear from the jump
			}
		}
	}
}

void UHoldoverImpactSubsystem::HideOccluders(const FVector& From, const FVector& To)
{
	// Test pictures only: ferns, grass and trees have no collision, so the line-of-fire check can't see them, and from
	// the side they often stand between the camera and the strike. Hide whatever plant does (not rocks, logs or the
	// ground, which stop bullets and belong in the picture).
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector Seg = To - From;
	const float Len = static_cast<float>(Seg.Size());
	if (Len < 1.f)
	{
		return;
	}
	const FVector Dir = Seg / Len;
	auto Blocks = [&](const FVector& C, float Radius)
	{
		const float T = static_cast<float>(FVector::DotProduct(C - From, Dir));
		if (T < 5.f || T > Len - 15.f)
		{
			return false; // behind the camera, or right at the strike
		}
		return FVector::DistSquared(From + Dir * T, C) < FMath::Square(Radius);
	};
	int32 Hidden = 0;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		UPrimitiveComponent* C = *It;
		if (!C || C->GetWorld() != World || !C->IsVisible() || C->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			continue;
		}
		if (C->GetOwner() == TestCamera || C->IsA<UDecalComponent>())
		{
			continue;
		}
		if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C))
		{
			if (ISM == DustISM || ISM == BitsISM || ISM == SparkISM || !ISM->GetStaticMesh())
			{
				continue;
			}
			const float MeshR = static_cast<float>(ISM->GetStaticMesh()->GetBounds().SphereRadius);
			for (int32 i = 0; i < ISM->GetInstanceCount(); ++i)
			{
				FTransform T;
				if (!ISM->GetInstanceTransform(i, T, true) || T.GetScale3D().IsNearlyZero())
				{
					continue;
				}
				const FVector Ctr = T.TransformPosition(ISM->GetStaticMesh()->GetBounds().Origin);
				if (Blocks(Ctr, MeshR * static_cast<float>(T.GetMaximumAxisScale()) * 0.8f))
				{
					T.SetScale3D(FVector(0.001f));
					ISM->UpdateInstanceTransform(i, T, true, true, true);
					++Hidden;
				}
			}
		}
		else if (C->Bounds.SphereRadius < 800.0 && Blocks(C->Bounds.Origin, static_cast<float>(C->Bounds.SphereRadius) * 0.7f)
			&& !C->Bounds.GetBox().ExpandBy(30.0).IsInside(To))
		{
			C->SetVisibility(false, true);
			++Hidden;
		}
	}
	if (Hidden > 0)
	{
		TestLog.Add(FString::Printf(TEXT("camera: hid %d plants in the way"), Hidden));
	}
}

void UHoldoverImpactSubsystem::TestScreenshot(const FString& Label)
{
	const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/impacts") / Label + TEXT(".png");
	FScreenshotRequest::RequestScreenshot(File, false, false);
	TestLog.Add(FString::Printf(TEXT("picture %s"), *Label));
	UE_LOG(LogHoldover, Log, TEXT("[Impacts] picture %s"), *File);
}

void UHoldoverImpactSubsystem::BuildTestStations()
{
	UWorld* World = GetWorld();
	TestStations.Reset();
	const FVector Up = FVector::UpVector;
	const FName Pistol = TEXT("9x19_124_FMJ");
	const FName Big = TEXT("45ACP_230_FMJ");
	const FName Rifle = TEXT("762x39_123_FMJ");
	const FName Rifle556 = TEXT("556x45_62_M855");

	AHoldoverWoodsRange* Woods = nullptr;
	for (TActorIterator<AHoldoverWoodsRange> It(World); It; ++It)
	{
		Woods = *It;
		break;
	}
	const FTransform RangeT = Woods ? Woods->GetActorTransform() : FTransform::Identity;
	const FVector Fwd = RangeT.GetUnitAxis(EAxis::X);
	const FVector Right = RangeT.GetUnitAxis(EAxis::Y);

	auto GroundAt = [&](float Xm, float Ym, FVector& OutP, FVector& OutN)
	{
		const FVector P = RangeT.TransformPosition(FVector(Xm * 100.f, Ym * 100.f, 0.f));
		FHitResult H;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverImpactTest), true);
		if (World->LineTraceSingleByChannel(H, P + Up * 3000.f, P - Up * 3000.f, ECC_HoldoverBullet, Q))
		{
			OutP = H.ImpactPoint;
			OutN = H.ImpactNormal;
			// Not an instanced piece, and not the huge safety floor far under the woods map (where the ground has a gap).
			return H.GetComponent() && !H.GetComponent()->IsA<UInstancedStaticMeshComponent>()
				&& H.GetComponent()->Bounds.BoxExtent.X < 50000.0;
		}
		return false;
	};

	// ---- Paper: a group on the nearest target, then front, close and back views.
	{
		AHoldoverPaperTarget* Best = nullptr;
		float BestD = 1e9f;
		for (TActorIterator<AHoldoverPaperTarget> It(World); It; ++It)
		{
			const float D = FMath::Abs(FVector::Dist2D(It->GetActorLocation(), RangeT.GetLocation()) - 700.f);
			if (D < BestD)
			{
				BestD = D;
				Best = *It;
			}
		}
		if (Best)
		{
			FTestStation S;
			S.Name = TEXT("paper");
			S.Normal = Best->GetActorForwardVector();
			const FVector R = Best->GetActorRightVector();
			S.Target = Best->GetActorLocation() + Up * Best->CentreHeight;
			S.From = S.Target + S.Normal * 700.f + Up * 15.f;
			S.SideCam = S.Target + S.Normal * 70.f - R * 55.f + Up * 8.f;
			S.CloseCam = S.Target + S.Normal * 32.f + Up * 3.f;
			S.BackCam = S.Target - S.Normal * 55.f + R * 10.f + Up * 5.f;
			S.Shots = { { Pistol, FVector2D(-1.5f, 2.f), true }, { Pistol, FVector2D(3.f, -1.f) }, { Pistol, FVector2D(-4.f, -3.5f) },
				{ Big, FVector2D(5.5f, 4.f) }, { Rifle556, FVector2D(-7.f, 6.f) }, { Rifle, FVector2D(1.f, -8.f) }, { Pistol, FVector2D(12.f, -2.f) } };
			TestStations.Add(S);
		}
	}

	// ---- Steel: a painted plate on a post (test only), struck square by pistol and rifle, and at a glance.
	{
		FVector G, GN;
		GroundAt(10.f, -3.f, G, GN);
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		TestPlate = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
		if (TestPlate)
		{
			USceneComponent* Root = NewObject<USceneComponent>(TestPlate, TEXT("Root"));
			TestPlate->SetRootComponent(Root);
			Root->RegisterComponent();
			const FVector Centre = G + Up * 110.f;
			Root->SetWorldLocationAndRotation(Centre, (-Fwd).Rotation());
			UStaticMeshComponent* Plate = HoldoverShapes::AddShape(TestPlate, Root, HoldoverShapes::Cube(), FVector::ZeroVector, FRotator::ZeroRotator,
				FVector(1.f, 30.f, 45.f), FLinearColor(0.62f, 0.6f, 0.55f), true);
			HoldoverShapes::AddShape(TestPlate, Root, HoldoverShapes::Cube(), FVector(-4.f, 0.f, -60.f), FRotator::ZeroRotator,
				FVector(4.f, 4.f, 120.f), FLinearColor(0.05f, 0.05f, 0.05f), true);
			if (Plate)
			{
				Plate->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
				UPhysicalMaterial* Steel = NewObject<UPhysicalMaterial>(TestPlate);
				Steel->SurfaceType = SurfaceType2;
				Plate->SetPhysMaterialOverride(Steel);
			}
			FTestStation S;
			S.Name = TEXT("steel");
			S.Normal = -Fwd;
			S.Target = Centre + S.Normal * 0.5f;
			S.From = S.Target + S.Normal * 900.f + Up * 20.f;
			S.SideCam = S.Target + S.Normal * 120.f + Right * 110.f + Up * 15.f;
			S.CloseCam = S.Target + S.Normal * 45.f + Up * 4.f;
			S.Shots = { { Rifle, FVector2D(-5.f, 8.f), true }, { Pistol, FVector2D(6.f, -6.f), true }, { Pistol, FVector2D(-8.f, -12.f) },
				{ Big, FVector2D(7.f, 12.f) }, { Rifle556, FVector2D(0.f, 0.f) }, { Pistol, FVector2D(8.f, 4.f), false, 72.f } };
			TestStations.Add(S);
		}
	}

	// ---- Ground: the spot of the woods range where each kind of floor is strongest.
	struct FGroundKind { const TCHAR* Name; EHoldoverImpactSurface Surface; int32 Channel; FName Load; };
	const FGroundKind Kinds[] = {
		{ TEXT("soil"), EHoldoverImpactSurface::Dirt, 1, Rifle },
		{ TEXT("litter"), EHoldoverImpactSurface::Litter, 4, Pistol },
		{ TEXT("grass"), EHoldoverImpactSurface::Grass, 0, Rifle556 },
		{ TEXT("moss"), EHoldoverImpactSurface::Moss, 3, Pistol },
		{ TEXT("gravel"), EHoldoverImpactSurface::Gravel, 2, Rifle },
	};
	for (const FGroundKind& K : Kinds)
	{
		// Out in the open lane (sunlit, no ferns in front of the camera), 6 to 35 m out; the surface is forced, the
		// floor paint only picks the most fitting spot.
		FVector BestP = FVector::ZeroVector, BestN = Up;
		float Best = -1e9f;
		for (float X = 6.f; X <= 35.f; X += 1.f)
		{
			for (float Y = -5.f; Y <= 5.f; Y += 1.f)
			{
				float W = 0.f;
				if (Woods)
				{
					const FLinearColor C = Woods->SurfaceWeights(X, Y);
					const float L = FMath::Max(0.f, 1.f - C.R - C.G - C.B - C.A);
					W = K.Channel == 0 ? C.R : K.Channel == 1 ? C.G : K.Channel == 2 ? C.B : K.Channel == 3 ? C.A : L;
				}
				else
				{
					W = (X == 10.f && Y == (&K - Kinds) * 2.f - 4.f) ? 1.f : 0.f; // gray range: one spot each, 2 m apart
				}
				W -= FMath::Abs(Y) * 0.02f + X * 0.004f; // prefer the lane centre and spots near the shooter
				W -= 0.3f * FMath::Abs(Y - (&K - Kinds) * 2.f + 4.f) / 5.f; // keep the stations apart
				if (W > Best)
				{
					FVector P, N;
					if (GroundAt(X, Y, P, N))
					{
						Best = W;
						BestP = P;
						BestN = N;
					}
				}
			}
		}
		if (Best < -1e8f)
		{
			continue;
		}
		FTestStation S;
		S.Name = K.Name;
		S.bForce = true;
		S.Force = K.Surface;
		S.Target = BestP;
		S.Normal = BestN;
		S.From = S.Target - Fwd * 300.f + Up * 140.f;
		S.SideCam = S.Target + Right * 200.f - Fwd * 50.f + Up * 60.f;
		S.CloseCam = S.Target - Fwd * 35.f + Up * 70.f;
		S.Shots = { { K.Load, FVector2D::ZeroVector, true }, { K.Load == Pistol ? Rifle : Pistol, FVector2D(30.f, 15.f) } };
		TestStations.Add(S);
	}

	// ---- A standing tree beside the lane, a fallen log, a rock, and a post of the shelter.
	if (Woods)
	{
		// The trees' bullets stop on hidden cylinders (the Megaplant trunks have no collision of their own): take the
		// nearest one beside the lane and strike it at chest height from the lane side.
		TInlineComponentArray<UInstancedStaticMeshComponent*> ISMs(Woods);
		{
			UInstancedStaticMeshComponent* Trunks = nullptr;
			for (UInstancedStaticMeshComponent* C : ISMs)
			{
				if (C && C->GetName().Contains(TEXT("TrunkColliders")))
				{
					Trunks = C;
					break;
				}
			}
			int32 BestI = INDEX_NONE;
			float BestD = 1e9f;
			FTransform BestT;
			for (int32 i = 0; Trunks && i < Trunks->GetInstanceCount(); ++i)
			{
				FTransform T;
				Trunks->GetInstanceTransform(i, T, true);
				const FVector L = RangeT.InverseTransformPosition(T.GetLocation()) / 100.f;
				const float Radius = float(T.GetScale3D().X) * 50.f;
				if (L.X < 8.f || L.X > 45.f || FMath::Abs(L.Y) < 3.5f || FMath::Abs(L.Y) > 18.f || Radius < 12.f)
				{
					continue;
				}
				const float D = float(FMath::Abs(L.Y) + L.X * 0.25) - Radius * 0.05f; // near, and a good thick trunk
				if (D < BestD)
				{
					BestD = D;
					BestI = i;
					BestT = T;
				}
			}
			if (BestI != INDEX_NONE)
			{
				const float HalfH = float(BestT.GetScale3D().Z) * 50.f;
				const FVector Base = BestT.GetLocation() - Up * (HalfH - 20.f);
				const FVector Ctr = Base + Up * 130.f;
				const FVector L = RangeT.InverseTransformPosition(Ctr);
				const FVector LanePt = RangeT.TransformPosition(FVector(L.X - 300.f, 0.f, L.Z));
				const FVector ToLane = (LanePt - Ctr).GetSafeNormal2D();
				FHitResult H;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverImpactTest), true);
				if (Trunks->LineTraceComponent(H, Ctr + ToLane * 500.f, Ctr, Q))
				{
					FTestStation S;
					S.Name = TEXT("tree");
					S.Target = H.ImpactPoint;
					S.Normal = H.ImpactNormal;
					S.TargetComp = Trunks;
					const FVector T = FVector::CrossProduct(Up, S.Normal).GetSafeNormal();
					S.From = S.Target + S.Normal * 500.f + Up * 25.f;
					S.SideCam = S.Target + S.Normal * 150.f + T * 120.f + Up * 15.f;
					S.CloseCam = S.Target + S.Normal * 45.f + Up * 3.f;
					S.Shots = { { Rifle, FVector2D::ZeroVector, true }, { Pistol, FVector2D(-6.f, 14.f) } };
					TestStations.Add(S);
				}
				else
				{
					TestLog.Add(TEXT("tree: could not find the trunk's surface"));
				}
			}
			else
			{
				TestLog.Add(TEXT("no tree found beside the lane"));
			}
		}

		auto FindPiece = [&](std::initializer_list<const TCHAR*> Words, const TCHAR* Name, FName Load)
		{
			// Candidates near the lane, nearest first; only pieces that stop bullets count.
			struct FCand { UInstancedStaticMeshComponent* C; FTransform T; float D; };
			TArray<FCand> Cands;
			for (UInstancedStaticMeshComponent* C : ISMs)
			{
				if (!C || !C->GetStaticMesh() || C->GetCollisionEnabled() == ECollisionEnabled::NoCollision
					|| C->GetCollisionResponseToChannel(ECC_HoldoverBullet) != ECR_Block || !NameHas(C->GetStaticMesh()->GetName(), Words))
				{
					continue;
				}
				for (int32 i = 0; i < C->GetInstanceCount(); ++i)
				{
					FTransform T;
					C->GetInstanceTransform(i, T, true);
					const FVector L = RangeT.InverseTransformPosition(T.GetLocation()) / 100.f;
					if (L.X < 4.f || L.X > 90.f)
					{
						continue;
					}
					Cands.Add({ C, T, float(FMath::Abs(L.Y) + L.X * 0.3) });
				}
			}
			Cands.Sort([](const FCand& A, const FCand& B) { return A.D < B.D; });
			for (int32 k = 0; k < FMath::Min(Cands.Num(), 12); ++k)
			{
				const FCand& Cand = Cands[k];
				// Look for its top from above and from the lane side, then check that a bullet from there reaches it.
				const FVector Mid = Cand.T.GetLocation() + Up * 40.f;
				const FVector ToLane = (RangeT.TransformPosition(FVector(RangeT.InverseTransformPosition(Mid).X, 0.f, 0.f)) - Mid).GetSafeNormal2D();
				FHitResult H;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverImpactTest), true);
				if (!Cand.C->LineTraceComponent(H, Mid + ToLane * 400.f + Up * 150.f, Mid - ToLane * 100.f - Up * 60.f, Q))
				{
					continue;
				}
				const FVector From = H.ImpactPoint + (H.ImpactNormal * 0.6f + ToLane * 0.6f + Up * 0.3f).GetSafeNormal() * 500.f;
				FHitResult W;
				FCollisionQueryParams WQ(SCENE_QUERY_STAT(HoldoverImpactTest), true);
				if (APawn* Pawn = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr)
				{
					WQ.AddIgnoredActor(Pawn);
				}
				const FVector Dir = (H.ImpactPoint - From).GetSafeNormal();
				if (!World->LineTraceSingleByChannel(W, From, H.ImpactPoint + Dir * 20.f, ECC_HoldoverBullet, WQ) || W.GetComponent() != Cand.C
					|| FVector::Dist(W.ImpactPoint, H.ImpactPoint) > 30.f)
				{
					continue; // a fern, another rock or the slope is in the way, or bullets pass through it
				}
				FTestStation S;
				S.Name = Name;
				S.Target = W.ImpactPoint;
				S.Normal = W.ImpactNormal;
				S.TargetComp = Cand.C;
				S.From = From;
				const FVector T = FVector::CrossProduct(Up, ToLane).GetSafeNormal();
				S.SideCam = S.Target + ToLane * 160.f + T * 110.f + Up * 60.f;
				S.CloseCam = S.Target + W.ImpactNormal * 45.f + Up * 10.f;
				S.Shots = { { Load, FVector2D::ZeroVector, true }, { Load == Pistol ? Rifle : Pistol, FVector2D(10.f, 6.f) } };
				TestStations.Add(S);
				return;
			}
			TestLog.Add(FString::Printf(TEXT("no %s near the lane that a bullet can reach (%d tried)"), Name, FMath::Min(Cands.Num(), 12)));
		};
		FindPiece({ TEXT("rock"), TEXT("boulder"), TEXT("stone") }, TEXT("rock"), Rifle);
		FindPiece({ TEXT("trunk"), TEXT("log") }, TEXT("log"), Pistol);

		// Shelter post: the nearest upright timber with the wood surface.
		TInlineComponentArray<UStaticMeshComponent*> Comps(Woods);
		UStaticMeshComponent* Post = nullptr;
		float BestD = 1e9f;
		for (UStaticMeshComponent* C : Comps)
		{
			if (!C || C->IsA<UInstancedStaticMeshComponent>() || !C->GetBodyInstance())
			{
				continue;
			}
			const UPhysicalMaterial* PM = C->GetBodyInstance()->GetSimplePhysicalMaterial();
			if (!PM || PM->SurfaceType != SurfaceType3)
			{
				continue;
			}
			const FVector S = C->GetComponentScale().GetAbs();
			if (FMath::Abs(C->GetComponentTransform().GetUnitAxis(EAxis::X).Z) < 0.8f || S.X < 1.f)
			{
				continue; // only upright posts (beams lie along X)
			}
			const float D = FVector::Dist(C->GetComponentLocation(), RangeT.GetLocation());
			if (D < BestD)
			{
				BestD = D;
				Post = C;
			}
		}
		if (Post)
		{
			const FVector C = Post->GetComponentLocation();
			const FVector From = C + (RangeT.GetLocation() - C).GetSafeNormal2D() * 400.f;
			FHitResult H;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverImpactTest), true);
			if (Post->LineTraceComponent(H, From, C, Q))
			{
				FTestStation S;
				S.Name = TEXT("post");
				S.TargetComp = Post;
				S.Target = H.ImpactPoint;
				S.Normal = H.ImpactNormal;
				S.From = S.Target + S.Normal * 450.f;
				const FVector T = FVector::CrossProduct(Up, S.Normal).GetSafeNormal();
				S.SideCam = S.Target + S.Normal * 130.f + T * 100.f + Up * 10.f;
				S.CloseCam = S.Target + S.Normal * 40.f + Up * 3.f;
				S.Shots = { { Pistol, FVector2D::ZeroVector, true }, { Rifle, FVector2D(0.f, 12.f) } };
				TestStations.Add(S);
			}
		}
	}

	// Clear line of fire: if anything (a fern, the shelter, a slope) stands between the muzzle and the mark, move the
	// muzzle up to just in front of it, so the test strikes the surface it is meant to.
	FCollisionQueryParams CQ(SCENE_QUERY_STAT(HoldoverImpactTest), true);
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			CQ.AddIgnoredActor(Pawn);
			TArray<AActor*> Attached;
			Pawn->GetAttachedActors(Attached, true, true);
			CQ.AddIgnoredActors(Attached);
		}
	}
	if (TestCamera)
	{
		CQ.AddIgnoredActor(TestCamera);
	}
	for (FTestStation& S : TestStations)
	{
		const FVector Dir = (S.Target - S.From).GetSafeNormal();
		FHitResult H;
		if (World->LineTraceSingleByChannel(H, S.From, S.Target - Dir * 3.f, ECC_HoldoverBullet, CQ)
			&& !(S.TargetComp.IsValid() && H.GetComponent() == S.TargetComp.Get()))
		{
			const float Gap = FMath::Max(float(FVector::Dist(H.ImpactPoint, S.Target)) - 40.f, 60.f);
			TestLog.Add(FString::Printf(TEXT("station %s: %s was in the way at %.0f cm from the mark, muzzle moved to %.0f cm"),
				*S.Name, H.GetComponent() ? *H.GetComponent()->GetName() : TEXT("?"), FVector::Dist(H.ImpactPoint, S.Target), Gap));
			S.From = S.Target - Dir * Gap;
		}
		TestLog.Add(FString::Printf(TEXT("station %s at %s normal %s"), *S.Name, *S.Target.ToCompactString(), *S.Normal.ToCompactString()));
	}
}

void UHoldoverImpactSubsystem::UpdateTestShots(float DeltaTime)
{
	const int32 Mode = CVarImpactShots.GetValueOnGameThread();
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (Mode <= 0 || !PC || !World)
	{
		return;
	}
	const float Real = FApp::GetDeltaTime(); // real seconds, not slowed by the time dilation
	TestClock += Real;
	AWorldSettings* WS = World->GetWorldSettings();

	if (TestStep < 0)
	{
		if (TestClock < 8.f)
		{
			return; // let the range build, shaders settle and the eye adapt
		}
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
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ACameraActor* Cam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, P))
		{
			Cam->GetCameraComponent()->SetFieldOfView(60.f);
			Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
			// Still pictures: no motion blur (the slow-motion frames would smear the debris) and no depth of field.
			FPostProcessSettings& PP = Cam->GetCameraComponent()->PostProcessSettings;
			PP.bOverride_MotionBlurAmount = true;
			PP.MotionBlurAmount = 0.f;
			PP.bOverride_DepthOfFieldFocalDistance = true;
			PP.DepthOfFieldFocalDistance = 0.f;
			Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f;
			PC->SetViewTarget(Cam);
			TestCamera = Cam;
		}
		BuildTestStations();
		TestStep = 1;
		TestStation = 0;
		TestShot = 0;
		TestPhase = 0;
		TestClock = 0.f;
	}

	auto Finish = [&]()
	{
		WS->SetTimeDilation(1.f);
		const FString LogFile = FPaths::ProjectSavedDir() / TEXT("Screenshots/impacts/impacts_log.txt");
		FFileHelper::SaveStringArrayToFile(TestLog, *LogFile);
		UE_LOG(LogHoldover, Log, TEXT("[Impacts] test pictures done, log in %s"), *LogFile);
		TestStep = 2;
		bTestForce = false;
		if (Mode == 1)
		{
			CVarImpactShots->Set(0, ECVF_SetByConsole);
			PC->ConsoleCommand(TEXT("quit"));
		}
	};
	if (TestStep == 2)
	{
		return;
	}
	if (!TestStations.IsValidIndex(TestStation))
	{
		Finish();
		return;
	}
	const FTestStation& S = TestStations[TestStation];
	bTestForce = S.bForce;
	TestForce = S.Force;
	const FVector Up = FVector::UpVector;
	FVector R = FVector::CrossProduct(Up, S.Normal).GetSafeNormal();
	if (R.IsNearlyZero())
	{
		R = FVector::RightVector;
	}
	const FVector U = FVector::CrossProduct(S.Normal, R).GetSafeNormal();
	const FString Base = FString::Printf(TEXT("%02d_%s"), TestStation, *S.Name);

	switch (TestPhase)
	{
	case 0: // camera on the side view, let the exposure settle
		PlaceTestCamera(S.SideCam, S.Target);
		TestClock = 0.f;
		TestPhase = 1;
		break;
	case 1:
		if (TestClock > 2.5f)
		{
			TestScreenshot(Base + TEXT("_0before"));
			TestClock = 0.f;
			TestPhase = 2;
		}
		break;
	case 2: // fire the next shot
	{
		if (!S.Shots.IsValidIndex(TestShot))
		{
			TestPhase = 10;
			TestClock = 0.f;
			break;
		}
		const FTestShot& Shot = S.Shots[TestShot];
		const FVector Aim = S.Target + R * Shot.Offset.X + U * Shot.Offset.Y;
		FVector From = S.From + R * Shot.Offset.X + U * Shot.Offset.Y;
		if (Shot.FromAngleDeg != 0.f)
		{
			From = Aim + (S.Normal.RotateAngleAxis(Shot.FromAngleDeg, U)) * 600.f;
		}
		const FHoldoverBulletSpec Spec = HoldoverAmmo::GetLoad(Shot.Load);
		if (UHoldoverBallisticsSubsystem* B = World->GetSubsystem<UHoldoverBallisticsSubsystem>())
		{
			if (Shot.bSlowMo)
			{
				WS->SetTimeDilation(0.02f);
			}
			TestImpactTime = -1.f;
			TestFireTime = World->GetTimeSeconds();
			TArray<AActor*> Ignore;
			if (APawn* Pawn = PC->GetPawn())
			{
				Ignore.Add(Pawn);
				Pawn->GetAttachedActors(Ignore, false, true);
			}
			if (TestCamera)
			{
				Ignore.Add(TestCamera);
			}
			B->FireBullet(Spec, FHoldoverLaunch(), From, (Aim - From).GetSafeNormal() * Spec.MuzzleVelocity * 100.f, nullptr, Ignore);
			TestLog.Add(FString::Printf(TEXT("%s shot %d: %s from %s"), *S.Name, TestShot, *Shot.Load.ToString(), *From.ToCompactString()));
		}
		TestFrame = 0;
		TestClock = 0.f;
		TestPhase = Shot.bSlowMo ? 3 : 4;
		break;
	}
	case 3: // slow motion: pictures at set moments after the strike
	{
		static const float Moments[] = { 0.003f, 0.012f, 0.03f, 0.07f, 0.15f, 0.35f, 0.8f, 2.0f };
		if (TestImpactTime < 0.f)
		{
			if (World->GetTimeSeconds() - TestFireTime > 0.5f)
			{
				TestLog.Add(FString::Printf(TEXT("%s shot %d: no impact seen"), *S.Name, TestShot));
				WS->SetTimeDilation(1.f);
				++TestShot;
				TestPhase = 2;
			}
			break;
		}
		const float Since = World->GetTimeSeconds() - TestImpactTime;
		if (TestFrame < UE_ARRAY_COUNT(Moments) && Since >= Moments[TestFrame])
		{
			if (Moments[TestFrame] > 0.3f)
			{
				WS->SetTimeDilation(0.25f);
			}
			TestScreenshot(FString::Printf(TEXT("%s_s%d_t%04d"), *Base, TestShot, FMath::RoundToInt(Moments[TestFrame] * 1000.f)));
			++TestFrame;
		}
		if (TestFrame >= UE_ARRAY_COUNT(Moments))
		{
			WS->SetTimeDilation(1.f);
			++TestShot;
			TestClock = 0.f;
			TestPhase = 2;
		}
		break;
	}
	case 4: // normal speed: just let it land
		if (TestClock > 0.4f)
		{
			++TestShot;
			TestPhase = 2;
		}
		break;
	// A picture is taken when the frame is drawn, after this tick: the camera only moves a moment after each one.
	case 10: // all shots done: the marks close up (and from behind for paper)
		if (TestClock > 2.f)
		{
			TestScreenshot(Base + TEXT("_1after"));
			TestClock = 0.f;
			TestPhase = 20;
		}
		break;
	case 20:
		if (TestClock > 0.3f)
		{
			PlaceTestCamera(S.CloseCam, S.Target);
			TestClock = 0.f;
			TestPhase = 11;
		}
		break;
	case 11:
		if (TestClock > 2.5f)
		{
			TestScreenshot(Base + TEXT("_2close"));
			TestClock = 0.f;
			TestPhase = S.BackCam.IsZero() ? 13 : 21;
		}
		break;
	case 21:
		if (TestClock > 0.3f)
		{
			PlaceTestCamera(S.BackCam, S.Target - S.Normal * 2.f);
			TestClock = 0.f;
			TestPhase = 12;
		}
		break;
	case 12:
		if (TestClock > 2.5f)
		{
			TestScreenshot(Base + TEXT("_3back"));
			TestClock = 0.f;
			TestPhase = 13;
		}
		break;
	case 13:
		if (TestClock > 0.3f)
		{
			++TestStation;
			TestShot = 0;
			TestPhase = 0;
			TestClock = 0.f;
		}
		break;
	default: // next station
		++TestStation;
		TestShot = 0;
		TestPhase = 0;
		TestClock = 0.f;
		break;
	}
}
