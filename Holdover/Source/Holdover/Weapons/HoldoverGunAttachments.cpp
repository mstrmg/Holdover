#include "Weapons/HoldoverGunAttachments.h"

#include "Audio/HoldoverAudio.h"
#include "Ballistics/HoldoverAmmo.h"
#include "Ballistics/HoldoverAtmosphere.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Holdover.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ReferenceSkeleton.h"
#include "Weapons/HoldoverGun.h"
#include "Weapons/HoldoverGunData.h"
#include "Weapons/HoldoverMuzzleFX.h"

namespace
{
	const FName SlotDot(TEXT("Lens_Dot"));
	const FName SlotScope(TEXT("Lens_Scope"));
	const FName ParamDotUV(TEXT("DotUV"));
	const FName ParamDotColor(TEXT("DotColor"));
	const FName ParamDotBright(TEXT("DotBrightness"));
	const FName ParamViewTan(TEXT("ViewTan"));
	const FName ParamAxisTan(TEXT("AxisTan"));
	const FName ParamOptics(TEXT("ScopeOptics"));
	const FName ParamEye(TEXT("ScopeEye"));
	const FName ParamScopeBright(TEXT("ScopeBrightness"));
	const FName ParamReticleBright(TEXT("ReticleBrightness"));
	const FName ParamReticleColor(TEXT("ReticleColor"));
	const FName ParamScopeTex(TEXT("ScopeTex"));
	const FName ParamHeat(TEXT("HeatC"));
	const FName ParamGlowFrom(TEXT("GlowFromC"));
	const FName ParamHaze(TEXT("Haze"));

	/** Smallest dot drawn, in pixels: a 2 MOA dot is less than a pixel at 1080p, but the eye sees a bright point as bigger. */
	constexpr float MinDotPixels = 1.4f;

	UMaterialInterface* LoadAttachmentMaterial(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Attachments/%s.%s"), Name, Name);
		return Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
}

UHoldoverGunAttachments::UHoldoverGunAttachments()
{
	PrimaryComponentTick.bCanEverTick = false; // the gun drives it (BeforeGunVisuals / AfterGunVisuals), in its own order
}

AHoldoverGun* UHoldoverGunAttachments::Gun() const
{
	return Cast<AHoldoverGun>(GetOwner());
}

void UHoldoverGunAttachments::OnUnregister()
{
	ClearParts();
	Super::OnUnregister();
}

void UHoldoverGunAttachments::ClearParts()
{
	for (UStaticMeshComponent* P : Parts)
	{
		if (P)
		{
			P->DestroyComponent();
		}
	}
	Parts.Reset();
	if (HazeComp)
	{
		HazeComp->DestroyComponent();
		HazeComp = nullptr;
	}
	if (ScopeCapture)
	{
		ScopeCapture->DestroyComponent();
		ScopeCapture = nullptr;
	}
	OpticComp = nullptr;
	CanComp = nullptr;
	HazeMID = nullptr;
	DotMIDs.Reset();
	ScopeMIDs.Reset();
	HeatMIDs.Reset();
}

// =====================================================================
// Fitting
// =====================================================================

void UHoldoverGunAttachments::Apply(const FHoldoverGunLoadout& InLoadout)
{
	AHoldoverGun* G = Gun();
	const UHoldoverGunData* Data = G ? G->GetData() : nullptr;
	ClearParts();
	Optic = nullptr;
	Suppressor = nullptr;
	Mount = nullptr;
	Loadout = FHoldoverGunLoadout();
	if (!G || !Data)
	{
		return;
	}

	// Keep only what fits this gun.
	if (HoldoverAttachmentCatalog::OpticsFor(Data->GunId, Data->bIsPistol).Contains(InLoadout.Optic))
	{
		Optic = HoldoverAttachmentCatalog::FindOptic(InLoadout.Optic);
		Mount = HoldoverAttachmentCatalog::FindMount(Data->GunId);
		Loadout.Optic = InLoadout.Optic;
	}
	if (HoldoverAttachmentCatalog::SuppressorsFor(Data->GunId, Data->Bullet.Caliber).Contains(InLoadout.Muzzle))
	{
		Suppressor = HoldoverAttachmentCatalog::FindSuppressor(InLoadout.Muzzle);
		Loadout.Muzzle = InLoadout.Muzzle;
	}
	if (!InLoadout.Ammo.IsNone() && HoldoverAmmo::LoadsForCaliber(Data->Bullet.Caliber).Contains(InLoadout.Ammo))
	{
		Loadout.Ammo = InLoadout.Ammo;
	}

	// What the can does to each shot.
	G->ShotModifiers = FHoldoverShotModifiers();
	if (Suppressor)
	{
		G->ShotModifiers.VelocityScale = Suppressor->VelocityScale;
		G->ShotModifiers.ShiftUpMOA = Suppressor->ShiftUpMOA;
		G->ShotModifiers.ShiftRightMOA = Suppressor->ShiftRightMOA;
		G->ShotModifiers.ExtraDispersionMOA = Suppressor->ExtraDispersionMOA;
		LoadSuppressedSounds();
	}
	LastShotTime = -1000.f; // a fresh can is full of air: the first shot pops
	Heat = 0.f;
	bFolded = false;

	// Where things go on the model.
	FTransform MuzzleRest;
	MuzzleMesh = G->GetBoneRestMesh(Data->MuzzleSocket, MuzzleRest) ? MuzzleRest.GetLocation() : FVector::ZeroVector;
	if (Optic && Mount)
	{
		OpticBone = Mount->Bone;
		if (Mount->bPlate)
		{
			OpticOrigin = FVector(Mount->PlateX, 0.f, Mount->Top);
		}
		else
		{
			// On a rail: as far forward as the rail allows for a red dot (middle of the rail); a prism goes where the
			// eye relief puts it, as close as the rail lets it.
			const float Half = Optic->ClampLength * 0.5f;
			const float Lo = Mount->RailX0 + Half - Optic->ClampCenter;
			const float Hi = Mount->RailX1 - Half - Optic->ClampCenter;
			float X = (Optic->EyeRelief > 0.f) ? Mount->EyeX + Optic->EyeRelief - Optic->EyeEnd : 0.5f * (Mount->RailX0 + Mount->RailX1) - Optic->ClampCenter;
			X = (Lo <= Hi) ? FMath::Clamp(X, Lo, Hi) : 0.5f * (Lo + Hi);
			OpticOrigin = FVector(X, 0.f, Mount->Top);
		}
	}

	if (!G->UsesSkeletalMesh())
	{
		// Gray-box gun: no parts to show; the effects still apply.
		return;
	}

	if (Optic && Mount)
	{
		if (UStaticMesh* M = HoldoverAttachmentCatalog::LoadMesh(Mount->Mesh))
		{
			AddPart(M, FTransform::Identity, Mount->Bone);
		}
		if (UStaticMesh* M = HoldoverAttachmentCatalog::LoadMesh(Optic->Mesh))
		{
			OpticComp = AddPart(M, FTransform(OpticOrigin), Mount->Bone);
			SetupLenses(OpticComp);
		}
		if (Optic->Kind == EHoldoverOpticKind::Prism)
		{
			SetupScope();
		}
	}
	if (Suppressor)
	{
		// The can rides on whatever carries the muzzle (a pistol's barrel moves with the slide).
		FName MuzzleParent = NAME_None;
		if (const USkeletalMesh* Sk = Data->GunMesh)
		{
			const FReferenceSkeleton& Ref = Sk->GetRefSkeleton();
			const int32 Index = Ref.FindBoneIndex(Data->MuzzleSocket);
			const int32 Parent = (Index != INDEX_NONE) ? Ref.GetParentIndex(Index) : INDEX_NONE;
			if (Parent != INDEX_NONE)
			{
				MuzzleParent = Ref.GetBoneName(Parent);
			}
		}
		if (UStaticMesh* M = HoldoverAttachmentCatalog::LoadMesh(Suppressor->Mesh))
		{
			CanComp = AddPart(M, FTransform(MuzzleMesh), MuzzleParent);
			for (int32 i = 0; i < CanComp->GetNumMaterials(); ++i)
			{
				if (UMaterialInstanceDynamic* MID = CanComp->CreateDynamicMaterialInstance(i))
				{
					MID->SetScalarParameterValue(ParamGlowFrom, GlowFromHeat);
					HeatMIDs.Add(MID);
				}
			}
		}
		// Heat shimmer above the can (a normal world object, so the eye sees through it to the target).
		if (UMaterialInterface* HazeMat = LoadAttachmentMaterial(TEXT("M_HeatHaze")))
		{
			UStaticMesh* Plane = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
			if (Plane)
			{
				HazeComp = NewObject<UStaticMeshComponent>(G, NAME_None, RF_Transient);
				HazeComp->SetStaticMesh(Plane);
				HazeComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				HazeComp->SetCastShadow(false);
				HazeComp->SetUsingAbsoluteLocation(true);
				HazeComp->SetUsingAbsoluteRotation(true);
				HazeComp->SetUsingAbsoluteScale(true);
				HazeComp->SetVisibility(false);
				HazeComp->RegisterComponent();
				HazeMID = UMaterialInstanceDynamic::Create(HazeMat, this);
				HazeComp->SetMaterial(0, HazeMID);
			}
		}
	}
	UE_LOG(LogHoldover, Log, TEXT("[Attachments] %s: optic %s at %s on %s, can %s at %s, ammo %s"), *Data->GunId.ToString(),
		*Loadout.Optic.ToString(), *OpticOrigin.ToCompactString(), *OpticBone.ToString(), *Loadout.Muzzle.ToString(),
		*MuzzleMesh.ToCompactString(), *GetAmmoLoadId().ToString());
}

FTransform UHoldoverGunAttachments::BoneRelative(const FTransform& InMeshSpace, FName Bone) const
{
	FTransform BoneRest;
	if (!Bone.IsNone() && Gun() && Gun()->GetBoneRestMesh(Bone, BoneRest))
	{
		// Bone's rest transform may carry the importer's scale: undo it so the part keeps its size.
		return InMeshSpace * BoneRest.Inverse();
	}
	return InMeshSpace;
}

UStaticMeshComponent* UHoldoverGunAttachments::AddPart(UStaticMesh* Mesh, const FTransform& InMeshSpace, FName Bone)
{
	AHoldoverGun* G = Gun();
	FTransform BoneRest;
	const bool bOnBone = !Bone.IsNone() && G->GetBoneRestMesh(Bone, BoneRest);
	const FTransform Rel = BoneRelative(InMeshSpace, Bone);

	UStaticMeshComponent* Visible = nullptr;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const bool bShadow = (Pass == 1);
		UPoseableMeshComponent* Parent = bShadow ? G->GetShadowMesh() : G->GetVisibleMesh();
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(G, NAME_None, RF_Transient);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(bShadow);
		C->FirstPersonPrimitiveType = bShadow ? EFirstPersonPrimitiveType::WorldSpaceRepresentation : EFirstPersonPrimitiveType::FirstPerson;
		C->SetupAttachment(Parent, bOnBone ? Bone : NAME_None);
		C->SetRelativeTransform(Rel);
		C->RegisterComponent();
		Parts.Add(C);
		if (!bShadow)
		{
			Visible = C;
		}
	}
	return Visible;
}

FVector UHoldoverGunAttachments::MeshToGun(const FVector& InMeshSpace) const
{
	const AHoldoverGun* G = Gun();
	return (G && G->GetVisibleMesh()) ? G->GetVisibleMesh()->GetRelativeTransform().TransformPosition(InMeshSpace) : InMeshSpace;
}

void UHoldoverGunAttachments::SetupLenses(UStaticMeshComponent* Comp)
{
	if (!Comp)
	{
		return;
	}
	const int32 Dot = Comp->GetMaterialIndex(SlotDot);
	if (Dot != INDEX_NONE)
	{
		if (UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(Dot))
		{
			MID->SetVectorParameterValue(ParamDotColor, DotColor);
			MID->SetScalarParameterValue(ParamDotBright, DotBrightness);
			DotMIDs.Add(MID);
		}
	}
	const int32 Scope = Comp->GetMaterialIndex(SlotScope);
	if (Scope != INDEX_NONE)
	{
		if (UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(Scope))
		{
			ScopeMIDs.Add(MID);
		}
	}
}

void UHoldoverGunAttachments::SetupScope()
{
	AHoldoverGun* G = Gun();
	if (!Optic || !G || ScopeMIDs.Num() == 0)
	{
		return;
	}
	ScopeTarget = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
	ScopeTarget->RenderTargetFormat = RTF_RGBA16f;
	ScopeTarget->ClearColor = FLinearColor::Black;
	ScopeTarget->bAutoGenerateMips = false;
	ScopeTarget->InitAutoFormat(ScopeResolution, ScopeResolution);
	ScopeTarget->UpdateResourceImmediate(true);

	ScopeCapture = NewObject<USceneCaptureComponent2D>(G, NAME_None, RF_Transient);
	ScopeCapture->SetUsingAbsoluteLocation(true);
	ScopeCapture->SetUsingAbsoluteRotation(true);
	ScopeCapture->bCaptureEveryFrame = false;
	ScopeCapture->bCaptureOnMovement = false;
	ScopeCapture->bAlwaysPersistRenderingState = true;
	// Linear scene light (no tone curve): the lens shows it as light, and the main view's exposure applies once.
	ScopeCapture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDRNoAlpha;
	ScopeCapture->TextureTarget = ScopeTarget;
	// A little wider than the true field, so the picture is still there when the eye is off the axis.
	ScopeCapture->FOVAngle = Optic->TrueFovDeg * 1.15f;
	ScopeCapture->HiddenActors.Add(G);
	if (G->GetOwner())
	{
		ScopeCapture->HiddenActors.Add(G->GetOwner());
	}
	ScopeCapture->RegisterComponent();

	const float CaptureHalfTan = FMath::Tan(FMath::DegreesToRadians(ScopeCapture->FOVAngle * 0.5f));
	const float ApparentHalf = FMath::DegreesToRadians(Optic->TrueFovDeg * 0.5f) * Optic->Magnification;
	for (UMaterialInstanceDynamic* MID : ScopeMIDs)
	{
		MID->SetTextureParameterValue(ParamScopeTex, ScopeTarget);
		MID->SetVectorParameterValue(ParamOptics, FLinearColor(Optic->Magnification, ApparentHalf, CaptureHalfTan, 0.f));
		MID->SetScalarParameterValue(ParamScopeBright, ScopeBrightness);
		MID->SetScalarParameterValue(ParamReticleBright, ReticleBrightness);
		MID->SetVectorParameterValue(ParamReticleColor, DotColor);
	}
}

// =====================================================================
// Queries
// =====================================================================

bool UHoldoverGunAttachments::GetOpticLineLocal(FVector& OutRear, FVector& OutFront) const
{
	if (!Optic || !Mount || !Gun() || !Gun()->UsesSkeletalMesh())
	{
		return false;
	}
	OutRear = MeshToGun(OpticOrigin + FVector(Optic->EyeEnd, 0.f, Optic->AxisHeight));
	OutFront = MeshToGun(OpticOrigin + FVector(Optic->FrontEnd, 0.f, Optic->AxisHeight));
	return true;
}

float UHoldoverGunAttachments::GetOpticEyeRelief() const
{
	return (Optic && Gun() && Gun()->UsesSkeletalMesh()) ? Optic->EyeRelief : 0.f;
}

float UHoldoverGunAttachments::GetOpticZeroMeters() const
{
	return (Optic && Gun() && Gun()->UsesSkeletalMesh()) ? Optic->ZeroMeters : 0.f;
}

FName UHoldoverGunAttachments::GetAmmoLoadId() const
{
	if (!Loadout.Ammo.IsNone())
	{
		return Loadout.Ammo;
	}
	const AHoldoverGun* G = Gun();
	return (G && G->GetData()) ? G->GetData()->Bullet.LoadId : NAME_None;
}

float UHoldoverGunAttachments::GetAddedWeightGrams() const
{
	float W = 0.f;
	if (Optic)
	{
		W += Optic->WeightGrams + (Mount ? Mount->WeightGrams : 0.f);
	}
	if (Suppressor)
	{
		W += Suppressor->WeightGrams;
	}
	return W;
}

// =====================================================================
// Shots
// =====================================================================

void UHoldoverGunAttachments::LoadSuppressedSounds()
{
	const AHoldoverGun* G = Gun();
	if (!G || !G->GetData())
	{
		return;
	}
	// Made by tools/audio/gen_suppressed_audio.py, imported to /Game/Audio/Guns/<GunId>/SW_<GunId>_<Layer>_NN.
	const FString Id = G->GetData()->GunId.ToString();
	const FString Folder = TEXT("Guns/") + Id;
	ShotSup = HoldoverAudio::LoadSet(Folder, Id + TEXT("_ShotSup"));
	ShotSupPop = HoldoverAudio::LoadSet(Folder, Id + TEXT("_ShotSupPop"));
	TailSup = HoldoverAudio::LoadSet(Folder, Id + TEXT("_TailSup"));
	Crack = HoldoverAudio::LoadSet(Folder, Id + TEXT("_Crack"));
}

bool UHoldoverGunAttachments::PlayShotSounds(const FHoldoverBulletSpec& Load)
{
	AHoldoverGun* G = Gun();
	const UHoldoverGunData* D = G ? G->GetData() : nullptr;
	if (!Suppressor || !D)
	{
		return false;
	}
	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	bPopThisShot = (Now - LastShotTime) > FirstRoundPopSeconds;

	// Blast: the can's own recordings, or the normal shot turned well down.
	if (bPopThisShot && ShotSupPop.Num() > 0)
	{
		HoldoverAudio::PlayAtEars(G, HoldoverAudio::PickVariant(ShotSupPop, LastPop), D->ShotVolume * FMath::FRandRange(0.92f, 1.f), 0.03f);
	}
	else if (ShotSup.Num() > 0)
	{
		HoldoverAudio::PlayAtEars(G, HoldoverAudio::PickVariant(ShotSup, LastShot), D->ShotVolume * (bPopThisShot ? Suppressor->PopVolume : 1.f)
			* FMath::FRandRange(0.92f, 1.f), 0.03f);
	}
	else
	{
		HoldoverAudio::PlayAtEars(G, HoldoverAudio::PickVariant(D->ShotSounds, LastShot), D->ShotVolume * Suppressor->ShotVolume
			* (bPopThisShot ? Suppressor->PopVolume : 1.f) * FMath::FRandRange(0.92f, 1.f), 0.05f);
	}

	// The bullet's sonic crack: the can does nothing about it.
	float SpeedOfSound = 343.f;
	if (const UHoldoverAtmosphereSubsystem* Air = World ? World->GetSubsystem<UHoldoverAtmosphereSubsystem>() : nullptr)
	{
		SpeedOfSound = Air->GetSpeedOfSound();
	}
	const float Velocity = Load.GetMuzzleVelocity(D->BarrelLengthInches, Load.ReferenceTempC) * Suppressor->VelocityScale;
	if (Velocity > SpeedOfSound * 1.02f && Crack.Num() > 0)
	{
		HoldoverAudio::PlayAtEars(G, HoldoverAudio::PickVariant(Crack, LastCrack), CrackVolume * FMath::FRandRange(0.9f, 1.f), 0.04f);
	}

	// The action is unchanged, only louder in comparison (and harder on gas guns).
	HoldoverAudio::PlayAtEars(G, HoldoverAudio::PickVariant(D->MechSounds, LastMech), D->MechVolume * Suppressor->MechVolume * FMath::FRandRange(0.85f, 1.f), 0.04f);

	// Echo off the trees: much smaller.
	if (TailSup.Num() > 0)
	{
		HoldoverAudio::PlayAtEars(G, HoldoverAudio::PickVariant(TailSup, LastTail), D->TailVolume * FMath::FRandRange(0.85f, 1.f), 0.02f, HoldoverAudio::TailConcurrency());
	}
	else
	{
		HoldoverAudio::PlayAtEars(G, HoldoverAudio::PickVariant(D->TailSounds, LastTail), D->TailVolume * Suppressor->TailVolume * FMath::FRandRange(0.85f, 1.f), 0.02f,
			HoldoverAudio::TailConcurrency());
	}
	return true;
}

bool UHoldoverGunAttachments::MakeMuzzleMods(FHoldoverMuzzleMods& Out) const
{
	if (!Suppressor)
	{
		return false;
	}
	Out.ForwardCm = Suppressor->Length;
	// A can full of air burns it on the first shot: a short orange flash. After that, almost nothing.
	Out.FlashScale = bPopThisShot ? Suppressor->PopFlashScale : Suppressor->FlashScale;
	Out.LightScale = Out.FlashScale;
	Out.SizeScale = bPopThisShot ? 0.6f : 0.35f;
	Out.bForceFaint = !bPopThisShot;
	Out.bNoFireball = true;
	// Smoke leaves the can slowly and lingers in front of it.
	Out.SmokeScale = Suppressor->SmokeScale;
	Out.SmokeSpeedScale = 0.35f;
	Out.PortSmokeScale = Suppressor->PortSmokeScale;
	return true;
}

void UHoldoverGunAttachments::NotifyShot()
{
	if (UWorld* World = GetWorld())
	{
		LastShotTime = World->GetTimeSeconds();
	}
	if (Suppressor)
	{
		UpdateHeat(0.f);
		Heat += Suppressor->HeatPerShot;
	}
}

// =====================================================================
// Every frame
// =====================================================================

void UHoldoverGunAttachments::BeforeGunVisuals()
{
	AHoldoverGun* G = Gun();
	// A flip-up rear sight lies flat under an optic (it would block the view).
	if (G && Optic && Mount && !Mount->FoldBone.IsNone())
	{
		G->AddBoneOffset(Mount->FoldBone, FVector::ZeroVector, FQuat(Mount->FoldAxis.GetSafeNormal(), FMath::DegreesToRadians(Mount->FoldDegrees)));
	}
}

void UHoldoverGunAttachments::AfterGunVisuals(float DeltaSeconds)
{
	// Parts on moving bones (a pistol's slide and barrel) follow the pose the gun just set.
	for (UStaticMeshComponent* P : Parts)
	{
		if (P && P->GetAttachSocketName() != NAME_None)
		{
			P->UpdateComponentToWorld();
		}
	}
	UpdateOptic(DeltaSeconds);
	UpdateHeat(DeltaSeconds);
}

void UHoldoverGunAttachments::UpdateHeat(float Dt)
{
	UWorld* World = GetWorld();
	if (!Suppressor || !World)
	{
		return;
	}
	// Cools toward the air temperature; it keeps cooling while the gun is put away.
	const double Now = World->GetTimeSeconds();
	const float Elapsed = (HeatTime > 0.0) ? float(Now - HeatTime) : 0.f;
	HeatTime = Now;
	Heat *= FMath::Exp(-Elapsed / FMath::Max(Suppressor->CoolSeconds, 1.f));
	if (Heat < 0.5f)
	{
		Heat = 0.f;
	}
	if (Dt <= 0.f)
	{
		return; // called from NotifyShot to bring the cooling up to date
	}

	for (UMaterialInstanceDynamic* MID : HeatMIDs)
	{
		MID->SetScalarParameterValue(ParamHeat, Heat);
	}

	AHoldoverGun* G = Gun();
	const float Steam = FMath::Clamp((Heat - SteamFromHeat) / FMath::Max(SteamFromHeat * 3.f, 1.f), 0.f, 1.f);
	const FTransform CanTM = CanComp ? CanComp->GetComponentTransform() : (G ? G->GetActorTransform() : FTransform::Identity);

	// Shimmer: hot air rising off the can bends the view through the sights.
	if (HazeComp && HazeMID)
	{
		const bool bShow = Steam > 0.f && G && !G->IsHidden();
		HazeComp->SetVisibility(bShow);
		if (bShow)
		{
			const FVector Axis = CanTM.GetUnitAxis(EAxis::X);
			const FVector Center = CanTM.TransformPosition(FVector(Suppressor->Length * 0.55f, 0.f, Suppressor->Radius + 4.f));
			FVector ToEye = FVector::UpVector;
			if (const UCameraComponent* Cam = G->GetOwner() ? G->GetOwner()->FindComponentByClass<UCameraComponent>() : nullptr)
			{
				ToEye = Cam->GetComponentLocation() - Center;
			}
			ToEye -= Axis * (ToEye | Axis);
			if (ToEye.Normalize())
			{
				HazeComp->SetWorldLocationAndRotation(Center, FRotationMatrix::MakeFromXZ(Axis, ToEye).ToQuat());
				HazeComp->SetWorldScale3D(FVector(Suppressor->Length * 1.2f / 100.f, 9.f / 100.f, 1.f));
			}
			HazeMID->SetScalarParameterValue(ParamHaze, Steam);
		}
	}

	// Wisps of steam and burnt oil off a hot can, more the hotter it is.
	if (Steam > 0.f && G && !G->IsHidden() && G->GetMuzzleFX())
	{
		WispTimer -= Dt;
		if (WispTimer <= 0.f)
		{
			const FVector P = CanTM.TransformPosition(FVector(FMath::FRandRange(0.1f, 0.9f) * Suppressor->Length, FMath::FRandRange(-0.4f, 0.4f) * Suppressor->Radius,
				Suppressor->Radius * 0.9f));
			G->GetMuzzleFX()->Wisp(P, 0.3f + 0.7f * Steam);
			WispTimer = FMath::Lerp(1.6f, 0.2f, Steam) * FMath::FRandRange(0.6f, 1.4f);
		}
	}
}

void UHoldoverGunAttachments::UpdateOptic(float Dt)
{
	AHoldoverGun* G = Gun();
	if (!Optic || !OpticComp || !G || (DotMIDs.Num() == 0 && ScopeMIDs.Num() == 0))
	{
		return;
	}
	const UCameraComponent* Cam = G->GetOwner() ? G->GetOwner()->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!Cam)
	{
		return;
	}
	FVector2D Viewport(1920.f, 1080.f);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(Viewport);
	}
	if (Viewport.X < 1.f || Viewport.Y < 1.f)
	{
		return;
	}
	const float Aspect = Viewport.X / Viewport.Y;
	const FTransform CamTM = Cam->GetComponentTransform();
	const float TanH = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Cam->FieldOfView, 10.f, 170.f) * 0.5f));
	const FTransform OpticTM = OpticComp->GetComponentTransform();
	const FVector Axis = OpticTM.GetUnitAxis(EAxis::X);

	// Where the optic points, on the screen: a collimated sight shows the dot (and the picture's centre) there,
	// whatever the eye does. Camera space: X forward, Y right, Z up.
	const FVector Dir = CamTM.InverseTransformVectorNoScale(Axis);
	const bool bFacing = Dir.X > 0.05f;
	const float Tx = bFacing ? Dir.Y / Dir.X : 100.f;
	const float Ty = bFacing ? -Dir.Z / Dir.X : 100.f;

	for (UMaterialInstanceDynamic* MID : DotMIDs)
	{
		const float U = 0.5f + 0.5f * Tx / TanH;
		const float V = 0.5f + 0.5f * Ty / TanH * Aspect;
		const float R = FMath::Max(FMath::Tan(FMath::DegreesToRadians(Optic->DotMOA / 120.f)) / TanH * 0.5f, MinDotPixels / Viewport.X);
		MID->SetVectorParameterValue(ParamDotUV, FLinearColor(U, V, R, Aspect));
		MID->SetScalarParameterValue(ParamDotBright, DotBrightness);
		MID->SetVectorParameterValue(ParamDotColor, DotColor);
	}

	if (ScopeMIDs.Num() > 0)
	{
		// The eye against the exit pupil: off the axis (sideways) or at the wrong distance, the scope shadow closes in.
		const FVector Ocular = OpticTM.TransformPosition(FVector(Optic->OcularX, 0.f, Optic->AxisHeight));
		const FVector Objective = OpticTM.TransformPosition(FVector(Optic->ObjectiveX, 0.f, Optic->AxisHeight));
		const FVector D = CamTM.GetLocation() - Ocular;
		const float Behind = -(D | Axis);
		const FVector Lateral = D + Axis * Behind;
		const float PupilR = FMath::Max(Optic->ExitPupil * 0.5f, 0.05f);
		const float Ex = (Lateral | CamTM.GetUnitAxis(EAxis::Y)) / PupilR;
		const float Ey = -(Lateral | CamTM.GetUnitAxis(EAxis::Z)) / PupilR;
		const float Ez = (Behind - Optic->EyeRelief) / FMath::Max(Optic->EyeRelief * 0.5f, 0.5f);

		// Cant: the reticle turns with the gun, the world doesn't.
		const FVector CamUp = CamTM.GetUnitAxis(EAxis::Z);
		const FVector GunUp = OpticTM.GetUnitAxis(EAxis::Z);
		const FVector CU = (CamUp - Axis * (CamUp | Axis)).GetSafeNormal();
		const FVector GU = (GunUp - Axis * (GunUp | Axis)).GetSafeNormal();
		const float Cant = FMath::Atan2(((CU ^ GU) | Axis), (CU | GU));

		for (UMaterialInstanceDynamic* MID : ScopeMIDs)
		{
			MID->SetVectorParameterValue(ParamViewTan, FLinearColor(TanH, TanH / Aspect, 0.f, 0.f));
			MID->SetVectorParameterValue(ParamAxisTan, FLinearColor(Tx, Ty, Cant, 0.f));
			MID->SetVectorParameterValue(ParamEye, FLinearColor(Ex, Ey, Ez, 0.f));
			MID->SetScalarParameterValue(ParamScopeBright, ScopeBrightness);
			MID->SetScalarParameterValue(ParamReticleBright, ReticleBrightness);
		}

		// Render the world through the objective only when an eye is near the rear lens (it costs a second view).
		const bool bNear = !G->IsHidden() && Behind > -2.f && Behind < ScopeRenderDistance && Lateral.Size() < 4.f;
		if (ScopeCapture && bNear)
		{
			ScopeCapture->SetWorldLocationAndRotation(Objective, FRotationMatrix::MakeFromXZ(Axis, CamUp).ToQuat());
			ScopeCapture->CaptureSceneDeferred();
		}
	}
}
