#include "Player/HoldoverBodyRig.h"

#include "Animation/HoldoverGunAnimator.h"
#include "Animation/HoldoverGunAnimSet.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/HoldoverDebug.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkinnedAsset.h"
#include "GameFramework/Actor.h"
#include "ReferenceSkeleton.h"
#include "Player/HoldoverCharacter.h"
#include "Weapons/HoldoverGun.h"
#include "Weapons/HoldoverGunData.h"
#include "Holdover.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

static const TCHAR* GFingerNames[5] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };

UHoldoverBodyRig::UHoldoverBodyRig()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the animated body, the character and the gun have all moved this frame.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	InitDefaultPoses();
}

void UHoldoverBodyRig::InitDefaultPoses()
{
	auto Pose = [](std::initializer_list<FHoldoverFingerCurl> Curls, int32 Mask)
	{
		FHoldoverHandPose P;
		P.Fingers = Curls;
		P.FingerMask = Mask;
		return P;
	};
	using C = FHoldoverFingerCurl;
	// Order: thumb, index, middle, ring, pinky. Degrees for the three joints of each finger.
	HandPoses.Add(TEXT("Relaxed"), Pose({ C(10, 10, 5), C(15, 15, 10), C(18, 18, 10), C(20, 20, 12), C(22, 22, 12) }, 0x1F));
	HandPoses.Add(TEXT("Grip"), Pose({ C(20, 30, 20), C(10, 5, 5), C(75, 85, 50), C(78, 85, 50), C(80, 85, 50) }, 0x1F));
	HandPoses.Add(TEXT("IndexTrigger"), Pose({ C(0, 0, 0), C(35, 50, 25), C(0, 0, 0), C(0, 0, 0), C(0, 0, 0) }, 0x02));
	HandPoses.Add(TEXT("SupportWrap"), Pose({ C(15, 20, 10), C(60, 70, 40), C(65, 75, 45), C(68, 75, 45), C(70, 75, 45) }, 0x1F));
	HandPoses.Add(TEXT("PinchRack"), Pose({ C(10, 25, 20), C(45, 60, 40), C(70, 80, 50), C(72, 80, 50), C(75, 80, 50) }, 0x1F));
	HandPoses.Add(TEXT("OverhandRack"), Pose({ C(25, 30, 20), C(50, 55, 30), C(55, 60, 35), C(58, 60, 35), C(60, 60, 35) }, 0x1F));
	// Overhand rake (AK charging handle): palm on the top cover, fingers bent down the right side of the receiver about
	// 4 mm off it, thumb spread back along the left side about 9 mm clear (measured in Blender against the AK model).
	HandPoses.Add(TEXT("OverhandRake"), Pose({ C(-60, 0, 0), C(45, 40, 20), C(45, 40, 20), C(30, 40, 20), C(25, 40, 20) }, 0x1F));
	HandPoses.Add(TEXT("PalmMag"), Pose({ C(30, 30, 15), C(20, 25, 15), C(55, 60, 35), C(58, 60, 35), C(60, 60, 35) }, 0x1F));
	HandPoses.Add(TEXT("PalmMagIndex"), Pose({ C(30, 30, 15), C(0, 0, 0), C(55, 60, 35), C(58, 60, 35), C(60, 60, 35) }, 0x1F));
	// Flat, open hand: the mannequin's reference fingers are bent, so this straightens them a little.
	HandPoses.Add(TEXT("Open"), Pose({ C(0, 0, 0), C(-10, -20, -10), C(-10, -20, -10), C(-10, -20, -10), C(-10, -20, -10) }, 0x1F));
	HandPoses.Add(TEXT("ThumbPress"), Pose({ C(0, 0, 0), C(0, 0, 0), C(0, 0, 0), C(0, 0, 0), C(0, 0, 0) }, 0x01));
}

void UHoldoverBodyRig::Setup(USkeletalMeshComponent* InDriver, UPoseableMeshComponent* InVisible, UPoseableMeshComponent* InShadow,
	UHoldoverGunAnimator* InAnimator, UCameraComponent* InCamera)
{
	Driver = InDriver;
	Visible = InVisible;
	Shadow = InShadow;
	Animator = InAnimator;
	Camera = InCamera;
	CachedFor = nullptr;
}

void UHoldoverBodyRig::SetupArms(USkeletalMeshComponent* InArmsDriver, UPoseableMeshComponent* InArms)
{
	ArmsDriver = InArmsDriver;
	Arms = InArms;
}

void UHoldoverBodyRig::SetupArmsSkin(UPoseableMeshComponent* InSkin)
{
	ArmsSkin = InSkin;
	SkinCachedFor = nullptr;
	SkinCachedArms = nullptr;
	bSkinReady = CacheArmsSkin();
}

namespace
{
	void RefComponentSpace(const FReferenceSkeleton& Ref, TArray<int32>& OutParents, TArray<FTransform>& OutLocal, TArray<FTransform>& OutCS)
	{
		const TArray<FTransform>& Pose = Ref.GetRefBonePose();
		const int32 N = Pose.Num();
		OutParents.SetNum(N);
		OutLocal = Pose;
		OutCS.SetNum(N);
		for (int32 i = 0; i < N; ++i)
		{
			OutParents[i] = Ref.GetParentIndex(i);
			OutCS[i] = OutParents[i] == INDEX_NONE ? Pose[i] : Pose[i] * OutCS[OutParents[i]];
		}
	}

	// Frame through both shoulders and the middle of both hands; scale from the shoulder width.
	bool ShoulderFrame(const TMap<FName, FVector>& P, FTransform& Out, double& OutWidth)
	{
		const FVector* UL = P.Find(TEXT("upperarm_l")); const FVector* UR = P.Find(TEXT("upperarm_r"));
		const FVector* HL = P.Find(TEXT("hand_l")); const FVector* HR = P.Find(TEXT("hand_r"));
		if (!UL || !UR || !HL || !HR)
		{
			return false;
		}
		const FVector Mid = (*UL + *UR) * 0.5;
		const FVector X = *UL - *UR;
		const FVector Y = (*HL + *HR) * 0.5 - Mid;
		OutWidth = X.Size();
		Out = FTransform(FRotationMatrix::MakeFromXY(X, Y).ToQuat(), Mid);
		return OutWidth > 1.0;
	}
}

bool UHoldoverBodyRig::CacheArmsSkin()
{
	UPoseableMeshComponent* Skin = ArmsSkin.Get();
	UPoseableMeshComponent* ArmsMesh = Arms.Get();
	const USkinnedAsset* SA = Skin ? Skin->GetSkinnedAsset() : nullptr;
	const USkinnedAsset* AA = ArmsMesh ? ArmsMesh->GetSkinnedAsset() : nullptr;
	if (!SA || !AA)
	{
		return false;
	}
	if (SA == SkinCachedFor && AA == SkinCachedArms)
	{
		return bSkinReady;
	}
	SkinCachedFor = SA;
	SkinCachedArms = AA;
	const FReferenceSkeleton& SRef = SA->GetRefSkeleton();
	const FReferenceSkeleton& ARef = AA->GetRefSkeleton();
	TArray<FTransform> ArmsLocal, ArmsCS;
	RefComponentSpace(SRef, SkinParents, SkinRefLocal, SkinRefCS);
	RefComponentSpace(ARef, ArmsRefParents, ArmsLocal, ArmsCS);
	ArmsRefCSInv.SetNum(ArmsCS.Num());
	for (int32 i = 0; i < ArmsCS.Num(); ++i)
	{
		ArmsRefCSInv[i] = ArmsCS[i].Inverse();
	}
	SkinToArms.Init(INDEX_NONE, SkinRefCS.Num());
	TMap<FName, FVector> SkinPos, ArmsPos;
	int32 Matched = 0;
	for (int32 i = 0; i < SkinRefCS.Num(); ++i)
	{
		const FName Name = SRef.GetBoneName(i);
		const int32 A = ARef.FindBoneIndex(Name);
		if (A != INDEX_NONE)
		{
			SkinToArms[i] = A;
			SkinPos.Add(Name, SkinRefCS[i].GetLocation());
			ArmsPos.Add(Name, ArmsCS[A].GetLocation());
			++Matched;
		}
	}
	// Alignment of the two component spaces (should be identity; logged so a wrong export shows up).
	FTransform FS, FA;
	double WS = 0, WA = 0;
	SkinAlign = FTransform::Identity;
	if (ShoulderFrame(SkinPos, FS, WS) && ShoulderFrame(ArmsPos, FA, WA))
	{
		const FTransform Align = FS.Inverse() * FTransform(FQuat::Identity, FVector::ZeroVector, FVector(WA / WS)) * FA;
		double Worst = 0, WorstId = 0;
		FName WorstName, WorstNameId;
		for (const TPair<FName, FVector>& It : SkinPos)
		{
			const double D = FVector::Dist(Align.TransformPosition(It.Value), ArmsPos[It.Key]);
			const double DId = FVector::Dist(It.Value, ArmsPos[It.Key]);
			if (D > Worst) { Worst = D; WorstName = It.Key; }
			if (DId > WorstId) { WorstId = DId; WorstNameId = It.Key; }
		}
		const bool bIdentity = WorstId < 1.0;
		if (!bIdentity)
		{
			SkinAlign = Align;
		}
		UE_LOG(LogHoldover, Log, TEXT("[Hands] realistic arms: %d of %d bones matched. Without alignment worst bone %s %.2f cm; aligned (moved %.1f cm, turned %.1f deg, scale %.3f) worst %s %.2f cm. Using %s."),
			Matched, SkinRefCS.Num(), *WorstNameId.ToString(), WorstId, Align.GetLocation().Size(),
			FMath::RadiansToDegrees(Align.GetRotation().GetAngle()), Align.GetScale3D().X, *WorstName.ToString(), Worst,
			bIdentity ? TEXT("no alignment") : TEXT("the alignment"));
		if (!bIdentity && Worst > 2.0)
		{
			UE_LOG(LogHoldover, Warning, TEXT("[Hands] the realistic arms do not line up with the mannequin skeleton: showing the mannequin arms."));
			return false;
		}
	}
	if (Skin)
	{
		Skin->SetRelativeTransform(SkinAlign);
	}
	return Matched > 10;
}

void UHoldoverBodyRig::UpdateArmsSkin()
{
	UPoseableMeshComponent* Skin = ArmsSkin.Get();
	UPoseableMeshComponent* ArmsMesh = Arms.Get();
	if (!Skin || !ArmsMesh || !Skin->GetSkinnedAsset() || !ArmsMesh->GetSkinnedAsset())
	{
		return;
	}
	bSkinReady = CacheArmsSkin();
	// Hide the mannequin's own arms when the skin is drawn (render only: their bones still drive the skin).
	const bool bHideMannequinArms = bSkinReady && Skin->IsVisible();
	for (const FName& Bone : SkinHidesArmsBones)
	{
		if (ArmsMesh->GetBoneIndex(Bone) != INDEX_NONE && ArmsMesh->IsBoneHiddenByName(Bone) != bHideMannequinArms)
		{
			if (bHideMannequinArms)
			{
				ArmsMesh->HideBoneByName(Bone, EPhysBodyOp::PBO_None);
			}
			else
			{
				ArmsMesh->UnHideBoneByName(Bone);
			}
		}
	}
	if (!bSkinReady || !Skin->IsVisible() || Skin->BoneSpaceTransforms.Num() != SkinRefCS.Num()
		|| ArmsMesh->BoneSpaceTransforms.Num() != ArmsRefCSInv.Num())
	{
		return;
	}
	const TArray<FTransform>& AL = ArmsMesh->BoneSpaceTransforms;
	TArray<FTransform> ArmsCS;
	ArmsCS.SetNum(AL.Num());
	for (int32 i = 0; i < AL.Num(); ++i)
	{
		const int32 P = ArmsRefParents[i];
		ArmsCS[i] = P == INDEX_NONE ? AL[i] : AL[i] * ArmsCS[P];
	}
	const FTransform AlignInv = SkinAlign.Inverse();
	const int32 N = SkinRefCS.Num();
	TArray<FTransform> CS;
	CS.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		const int32 A = SkinToArms[i];
		const int32 P = SkinParents[i];
		if (A != INDEX_NONE)
		{
			// The skin bone makes the same move from its reference pose as the arms bone (in the arms' space).
			const FTransform Move = ArmsRefCSInv[A] * ArmsCS[A];
			CS[i] = SkinRefCS[i] * SkinAlign * Move * AlignInv;
		}
		else
		{
			CS[i] = P == INDEX_NONE ? SkinRefCS[i] : SkinRefLocal[i] * CS[P];
		}
		Skin->BoneSpaceTransforms[i] = P == INDEX_NONE ? CS[i] : CS[i].GetRelativeTransform(CS[P]);
	}
	Skin->RefreshBoneTransforms();
}

// =====================================================================
// Clothed body: skins that copy the mannequin pieces bone by bone
// =====================================================================

void UHoldoverBodyRig::SetupBodySkins(UPoseableMeshComponent* InUpper, UPoseableMeshComponent* InLower)
{
	UpperSkin = FHoldoverFollowSkin();
	UpperSkin.Skin = InUpper;
	UpperSkin.Source = Arms;
	UpperSkin.bReady = UpperSkin.Cache(TEXT("upper body (follows the first-person arms mesh)"));
	LowerSkin = FHoldoverFollowSkin();
	LowerSkin.Skin = InLower;
	LowerSkin.Source = Visible;
	LowerSkin.bReady = LowerSkin.Cache(TEXT("lower body (follows the walking body)"));
}

bool FHoldoverFollowSkin::Cache(const TCHAR* Label)
{
	UPoseableMeshComponent* S = Skin.Get();
	UPoseableMeshComponent* Src = Source.Get();
	const USkinnedAsset* SA = S ? S->GetSkinnedAsset() : nullptr;
	const USkinnedAsset* AA = Src ? Src->GetSkinnedAsset() : nullptr;
	if (!SA || !AA)
	{
		return false;
	}
	if (SA == CachedFor && AA == CachedSource)
	{
		return bReady;
	}
	CachedFor = SA;
	CachedSource = AA;
	const FReferenceSkeleton& SRef = SA->GetRefSkeleton();
	const FReferenceSkeleton& ARef = AA->GetRefSkeleton();
	TArray<FTransform> SrcLocal, SrcCS;
	RefComponentSpace(SRef, Parents, RefLocal, RefCS);
	RefComponentSpace(ARef, SourceParents, SrcLocal, SrcCS);
	SourceRefCSInv.SetNum(SrcCS.Num());
	for (int32 i = 0; i < SrcCS.Num(); ++i)
	{
		SourceRefCSInv[i] = SrcCS[i].Inverse();
	}
	ToSource.Init(INDEX_NONE, RefCS.Num());
	int32 Matched = 0;
	double Worst = 0.0;
	FName WorstName;
	for (int32 i = 0; i < RefCS.Num(); ++i)
	{
		const FName Name = SRef.GetBoneName(i);
		const int32 A = ARef.FindBoneIndex(Name);
		if (A == INDEX_NONE)
		{
			continue;
		}
		ToSource[i] = A;
		++Matched;
		const double D = FVector::Dist(RefCS[i].GetLocation(), SrcCS[A].GetLocation());
		if (D > Worst)
		{
			Worst = D;
			WorstName = Name;
		}
	}
	// The skins are exported on Manny's own skeleton, so the reference poses should match to well under a centimetre.
	UE_LOG(LogHoldover, Log, TEXT("[Body] realistic %s: %d of %d bones matched, worst bone %s %.2f cm off the mannequin."),
		Label, Matched, RefCS.Num(), *WorstName.ToString(), Worst);
	if (Worst > 2.0 || Matched < 10)
	{
		UE_LOG(LogHoldover, Warning, TEXT("[Body] the realistic %s does not line up with the mannequin skeleton: showing the mannequin."), Label);
		return false;
	}
	return true;
}

void FHoldoverFollowSkin::Update()
{
	UPoseableMeshComponent* S = Skin.Get();
	UPoseableMeshComponent* Src = Source.Get();
	if (!bReady || !S || !Src || !S->IsVisible() || S->BoneSpaceTransforms.Num() != RefCS.Num()
		|| Src->BoneSpaceTransforms.Num() != SourceRefCSInv.Num())
	{
		return;
	}
	const TArray<FTransform>& AL = Src->BoneSpaceTransforms;
	TArray<FTransform> SrcCS;
	SrcCS.SetNum(AL.Num());
	for (int32 i = 0; i < AL.Num(); ++i)
	{
		const int32 P = SourceParents[i];
		SrcCS[i] = P == INDEX_NONE ? AL[i] : AL[i] * SrcCS[P];
	}
	const int32 N = RefCS.Num();
	TArray<FTransform> CS;
	CS.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		const int32 A = ToSource[i];
		const int32 P = Parents[i];
		if (A != INDEX_NONE)
		{
			FTransform Move = SourceRefCSInv[A] * SrcCS[A];
			Move.SetScale3D(FVector::OneVector);   // hidden (shrunk) bones of the source must not crush the skin
			CS[i] = RefCS[i] * Move;
			CS[i].SetScale3D(FVector::OneVector);
		}
		else
		{
			CS[i] = P == INDEX_NONE ? RefCS[i] : RefLocal[i] * CS[P];
		}
		S->BoneSpaceTransforms[i] = P == INDEX_NONE ? CS[i] : CS[i].GetRelativeTransform(CS[P]);
	}
	S->RefreshBoneTransforms();
}

void UHoldoverBodyRig::UpdateBodySkins()
{
	for (FHoldoverFollowSkin* F : { &UpperSkin, &LowerSkin })
	{
		if (F->Skin.IsValid())
		{
			F->bReady = F->Cache(F == &UpperSkin ? TEXT("upper body") : TEXT("lower body"));
			F->Update();
		}
	}
}

void UHoldoverBodyRig::ScaleBonesToNothing(UPoseableMeshComponent* Mesh, const TArray<FName>& Bones) const
{
	const USkinnedAsset* Asset = Mesh ? Mesh->GetSkinnedAsset() : nullptr;
	if (!Asset)
	{
		return;
	}
	for (const FName& Name : Bones)
	{
		const int32 Index = Asset->GetRefSkeleton().FindBoneIndex(Name);
		if (Mesh->BoneSpaceTransforms.IsValidIndex(Index))
		{
			Mesh->BoneSpaceTransforms[Index].SetScale3D(FVector(0.001f));
		}
	}
}

void UHoldoverBodyRig::UpdateArms(const FTransform& CamTM)
{
	UPoseableMeshComponent* ArmsMesh = Arms.Get();
	USkeletalMeshComponent* Src = ArmsDriver.Get();
	const AHoldoverCharacter* Character = Cast<AHoldoverCharacter>(GetOwner());
	const AHoldoverGun* Gun = Character ? Character->GetGun() : nullptr;
	const UHoldoverGunData* Data = Gun ? Gun->GetData() : nullptr;
	if (!ArmsMesh || !Src || !Data || !ArmsMesh->GetSkinnedAsset() || !Src->GetSkeletalMeshAsset()
		|| ArmsMesh->BoneSpaceTransforms.Num() == 0 || ArmsMesh->GetSkinnedAsset() != CachedFor)
	{
		return;
	}

	LoadHoldPoses();
	if (UpdateArmsFromHold(ArmsMesh, Gun, Data, CamTM))
	{
		return;
	}

	ArmsMesh->CopyPoseFromSkeletalComponent(Src);
	ScaleBonesToNothing(ArmsMesh, ArmsHiddenBones);

	const FReferenceSkeleton& Ref = ArmsMesh->GetSkinnedAsset()->GetRefSkeleton();
	const int32 GripIndex = Ref.FindBoneIndex(ArmsGripBone);
	const int32 HeadIndex = Ref.FindBoneIndex(TEXT("head"));
	TArray<FTransform> CS;
	ComputeComponentSpace(ArmsMesh, CS);
	if (!CS.IsValidIndex(GripIndex) || !RightArm.bValid)
	{
		return;
	}
	// The Manny mesh has no weapon_r bone; the gun frame is the animation's weapon_r measured in hand_r.
	const FTransform& WeaponInHand = Data->bIsPistol ? PistolWeaponInHand : RifleWeaponInHand;
	const FTransform WeaponInArms = WeaponInHand * CS[GripIndex];
	const FTransform LeftInWeapon = LeftArm.bValid ? CS[LeftArm.Hand].GetRelativeTransform(WeaponInArms) : FTransform::Identity;

	// Where the shooting hand must be: the animation's gun frame on the gun's grip frame
	// (at the GripHand socket, turned like the gun: X along the barrel, Z up).
	const FTransform GunTM = Gun->GetActorTransform();
	const FTransform GunGrip(GunTM.GetRotation(), Gun->GetSocketWorldTransform(Data->GripHandSocket).GetLocation());
	const FTransform& Offset = Data->bIsPistol ? PistolArmsGripOffset : RifleArmsGripOffset;
	const FTransform WeaponWorld = Offset * GunGrip;
	FTransform HandRWorld = WeaponInHand.Inverse() * WeaponWorld;
	HandRWorld.SetScale3D(FVector::OneVector);

	// Body of the arms: facing where the eyes look (mesh forward is +Y), head bone just behind the eyes.
	// The body stays upright (turns with the view left and right only), like a real torso; tilting it with the
	// view would swing the shoulders and back into sight when looking down. The arms reach up or down with IK.
	const FRotator ViewRot = CamTM.Rotator();
	const FQuat UprightView = FRotator(ViewRot.Pitch * ArmsBodyPitchFollow, ViewRot.Yaw, 0.f).Quaternion();
	const FQuat ArmsRot = UprightView * FRotator(0.f, -90.f, 0.f).Quaternion();
	const FVector HeadLocal = CS.IsValidIndex(HeadIndex) ? CS[HeadIndex].GetLocation() : FVector(0.f, 0.f, 160.f);
	FVector ArmsLoc = CamTM.GetLocation() + UprightView.RotateVector(Data->bIsPistol ? PistolArmsHeadInCamera : RifleArmsHeadInCamera)
		- ArmsRot.RotateVector(HeadLocal);
	if (Data->bIsPistol ? bPistolArmsFollowGrip : bRifleArmsFollowGrip)
	{
		// Move the arms as one piece so the animation's hand lands on the grip: the arms keep the animation's
		// exact shape (no stretched forearms); the IK below then only fixes small turns.
		ArmsLoc = WeaponWorld.GetLocation() - ArmsRot.RotateVector(WeaponInArms.GetLocation());
	}

	// If the grip is out of reach, slide the arms toward it just enough.
	const float Upper = FVector::Dist(CS[RightArm.Upper].GetLocation(), CS[RightArm.Lower].GetLocation());
	const float Lower = FVector::Dist(CS[RightArm.Lower].GetLocation(), CS[RightArm.Hand].GetLocation());
	const float Reach = (Upper + Lower) * ArmsMaxReach;
	auto SlideToReach = [&](int32 UpperBone, const FVector& Target)
	{
		const FVector Shoulder = ArmsLoc + ArmsRot.RotateVector(CS[UpperBone].GetLocation());
		const FVector ToHand = Target - Shoulder;
		if (ToHand.Size() > Reach)
		{
			ArmsLoc += ToHand.GetSafeNormal() * (ToHand.Size() - Reach);
		}
	};
	SlideToReach(RightArm.Upper, HandRWorld.GetLocation());
	if (LeftArm.bValid && Animator.IsValid() && CS.IsValidIndex(LeftArm.Upper))
	{
		// The support hand must reach the handguard too (wrist a little behind the palm target).
		const FTransform LeftTarget = Animator->GetHandInCamera(true) * CamTM;
		SlideToReach(LeftArm.Upper, LeftTarget.GetLocation() - LeftTarget.GetRotation().GetAxisX() * PalmToWrist);
		SlideToReach(RightArm.Upper, HandRWorld.GetLocation());
	}
	ArmsMesh->SetWorldTransform(FTransform(ArmsRot, ArmsLoc));

	bElbowFromHand = true;
	SolveArmTo(ArmsMesh, RightArm, HandRWorld.GetLocation(), HandRWorld.GetRotation(), false, WeaponWorld);
	bElbowFromHand = false;

	// Support hand: onto the gun's support-hand target (and wherever the gun timelines take it), or where the
	// idle animation holds it relative to the gun.
	UHoldoverGunAnimator* Anim = Animator.Get();
	const bool bLeftIK = Anim && LeftArm.bValid
		&& ((Data->bIsPistol ? bPistolLeftHandIK : bRifleLeftHandIK) || Anim->MovesHands());
	if (!bLeftIK && LeftArm.bValid)
	{
		FTransform LeftOnGun = LeftInWeapon;
		if (bLeftHandSlideToSupport && !Data->bIsPistol)
		{
			// Same hand shape as the animation, slid along the barrel to this gun's handguard.
			const FVector GripLocal = Gun->GetSocketLocal(Data->GripHandSocket);
			const FVector SupportLocal = Gun->GetSocketLocal(Data->SupportHandSocket);
			FVector L = LeftOnGun.GetLocation();
			L.X = SupportLocal.X - GripLocal.X;
			LeftOnGun.SetLocation(L);
		}
		const FTransform HandLWorld = LeftOnGun * WeaponWorld;
		bElbowFromHand = true;
		SolveArmTo(ArmsMesh, LeftArm, HandLWorld.GetLocation(), HandLWorld.GetRotation(), true, HandLWorld);
		bElbowFromHand = false;
	}
	if (bLeftIK)
	{
		// The support elbow hangs down under the gun rather than out to the side, so the forearm stays out of view.
		const float SavedOutward = ElbowOutward;
		ElbowOutward = ArmsLeftElbowOutward;
		FTransform LeftTarget = Anim->GetHandInCamera(true) * CamTM;
		LeftTarget.AddToTranslation(GunTM.GetRotation().RotateVector(Data->bIsPistol ? PistolLeftHandOffset : RifleLeftHandOffset));
		SolveArm(ArmsMesh, LeftArm, LeftTarget, true);
		ElbowOutward = SavedOutward;
		if (bLeftHandCurlFromTimeline)
		{
			CurlFingers(ArmsMesh, LeftArm, Anim->GetFingerWeights(true), true);
		}
	}
	// Apply the new pose now. Only marking it dirty would leave it for the mesh's own tick, which ran earlier this
	// frame, so the arms would show last frame's pose while the gun shows this frame's: the hands trail the gun.
	ArmsMesh->RefreshBoneTransforms();
}

void UHoldoverBodyRig::CacheBones()
{
	UPoseableMeshComponent* Mesh = Visible.Get();
	const USkinnedAsset* Asset = Mesh ? Mesh->GetSkinnedAsset() : nullptr;
	if (!Asset || CachedFor == Asset)
	{
		return;
	}
	CachedFor = Asset;

	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	Parents.SetNum(Ref.GetNum());
	for (int32 i = 0; i < Ref.GetNum(); ++i)
	{
		Parents[i] = Ref.GetParentIndex(i);
	}
	HiddenIndex = Ref.FindBoneIndex(HiddenBone);

	// Reference pose in component space, to learn which way each hand's fingers and palm face.
	const TArray<FTransform>& RefPose = Ref.GetRefBonePose();
	TArray<FTransform> RefCS;
	RefCS.SetNum(RefPose.Num());
	for (int32 i = 0; i < RefPose.Num(); ++i)
	{
		RefCS[i] = Parents[i] == INDEX_NONE ? RefPose[i] : RefPose[i] * RefCS[Parents[i]];
	}

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* S = Side == 0 ? TEXT("_l") : TEXT("_r");
		FArmBones& Arm = Side == 0 ? LeftArm : RightArm;
		Arm = FArmBones();
		Arm.Upper = Ref.FindBoneIndex(FName(*FString::Printf(TEXT("upperarm%s"), S)));
		Arm.Lower = Ref.FindBoneIndex(FName(*FString::Printf(TEXT("lowerarm%s"), S)));
		Arm.Hand = Ref.FindBoneIndex(FName(*FString::Printf(TEXT("hand%s"), S)));
		for (int32 f = 0; f < 5; ++f)
		{
			for (int32 j = 1; j <= 3; ++j)
			{
				Arm.Fingers.Add(Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_0%d%s"), GFingerNames[f], j, S))));
			}
		}
		Arm.bValid = Arm.Upper != INDEX_NONE && Arm.Lower != INDEX_NONE && Arm.Hand != INDEX_NONE;
		if (!Arm.bValid)
		{
			continue;
		}

		const FTransform& HandCS = RefCS[Arm.Hand];
		const int32 Middle = Arm.Fingers[2 * 3];
		const int32 Index = Arm.Fingers[1 * 3];
		const int32 Pinky = Arm.Fingers[4 * 3];
		FVector FingersCS = (Middle != INDEX_NONE) ? (RefCS[Middle].GetLocation() - HandCS.GetLocation()) : HandCS.GetRotation().GetAxisX();
		FingersCS.Normalize();
		FVector Across = (Index != INDEX_NONE && Pinky != INDEX_NONE)
			? (RefCS[Index].GetLocation() - RefCS[Pinky].GetLocation()) : HandCS.GetRotation().GetAxisY();
		FVector PalmCS = FVector::CrossProduct(FingersCS, Across).GetSafeNormal();
		// The mannequin's reference pose has the palms facing down.
		if (PalmCS.Z > 0.f)
		{
			PalmCS = -PalmCS;
		}
		Arm.LocalFingers = HandCS.GetRotation().UnrotateVector(FingersCS);
		Arm.LocalPalm = HandCS.GetRotation().UnrotateVector(PalmCS);
		if (Side == 0 && bFlipLeftPalm)
		{
			Arm.LocalPalm = -Arm.LocalPalm;
		}
	}
}

void UHoldoverBodyRig::ComputeComponentSpace(UPoseableMeshComponent* Mesh, TArray<FTransform>& Out) const
{
	const TArray<FTransform>& Local = Mesh->BoneSpaceTransforms;
	Out.SetNum(Local.Num());
	for (int32 i = 0; i < Local.Num(); ++i)
	{
		const int32 P = Parents.IsValidIndex(i) ? Parents[i] : INDEX_NONE;
		Out[i] = P == INDEX_NONE ? Local[i] : Local[i] * Out[P];
	}
}

void UHoldoverBodyRig::PoseCopy(UPoseableMeshComponent* Mesh, bool bHideHead)
{
	Mesh->CopyPoseFromSkeletalComponent(Driver.Get());
	if (bHideHead && Mesh->BoneSpaceTransforms.IsValidIndex(HiddenIndex))
	{
		Mesh->BoneSpaceTransforms[HiddenIndex].SetScale3D(FVector(0.001f));
	}
}

void UHoldoverBodyRig::SolveArm(UPoseableMeshComponent* Mesh, const FArmBones& Arm, const FTransform& TargetWorld, bool bLeft)
{
	TArray<FTransform> CS;
	ComputeComponentSpace(Mesh, CS);
	if (!CS.IsValidIndex(Arm.Upper) || !CS.IsValidIndex(Arm.Lower) || !CS.IsValidIndex(Arm.Hand))
	{
		return;
	}
	const FTransform CompTM = Mesh->GetComponentTransform();
	const FTransform UpperW = CS[Arm.Upper] * CompTM;
	const FTransform LowerW = CS[Arm.Lower] * CompTM;
	const FTransform HandW = CS[Arm.Hand] * CompTM;

	const FVector A = UpperW.GetLocation();
	const FVector B = LowerW.GetLocation();
	const FVector C = HandW.GetLocation();
	const float L1 = FVector::Dist(A, B);
	const float L2 = FVector::Dist(B, C);
	if (L1 < KINDA_SMALL_NUMBER || L2 < KINDA_SMALL_NUMBER)
	{
		return;
	}

	// Hand orientation and wrist position from the palm target.
	const FQuat TargetBasis = TargetWorld.GetRotation();
	const FQuat LocalBasis = HoldoverAnim::HandBasis(Arm.LocalFingers, Arm.LocalPalm);
	const FQuat HandRot = TargetBasis * LocalBasis.Inverse();
	const FVector FingersW = TargetBasis.GetAxisX();
	const FVector PalmW = TargetBasis.GetAxisZ();
	const FVector Wrist = TargetWorld.GetLocation() - FingersW * PalmToWrist - PalmW * PalmDepth;
	SolveArmTo(Mesh, Arm, Wrist, HandRot, bLeft, TargetWorld);
}

namespace
{
	/** Closest distance between two line segments (sampled; plenty for arm bones). */
	float SegmentGap(const FVector& A, const FVector& B, const FVector& C, const FVector& D)
	{
		float Best = TNumericLimits<float>::Max();
		constexpr int32 Steps = 8;
		for (int32 i = 0; i <= Steps; ++i)
		{
			Best = FMath::Min(Best, float(FMath::PointDistToSegment(FMath::Lerp(A, B, float(i) / Steps), C, D)));
		}
		return Best;
	}
}

void UHoldoverBodyRig::SolveArmTo(UPoseableMeshComponent* Mesh, const FArmBones& Arm, const FVector& Wrist, const FQuat& HandRot, bool bLeft,
	const FTransform& DebugTarget)
{
	TArray<FTransform> CS;
	ComputeComponentSpace(Mesh, CS);
	if (!CS.IsValidIndex(Arm.Upper) || !CS.IsValidIndex(Arm.Lower) || !CS.IsValidIndex(Arm.Hand))
	{
		return;
	}
	const FTransform CompTM = Mesh->GetComponentTransform();
	const FTransform UpperW = CS[Arm.Upper] * CompTM;
	const FTransform LowerW = CS[Arm.Lower] * CompTM;
	const FTransform HandW = CS[Arm.Hand] * CompTM;
	const FVector A = UpperW.GetLocation();
	const FVector B = LowerW.GetLocation();
	const FVector C = HandW.GetLocation();
	const float L1 = FVector::Dist(A, B);
	const float L2 = FVector::Dist(B, C);
	if (L1 < KINDA_SMALL_NUMBER || L2 < KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FTransform TargetWorld = DebugTarget;

	// Two-bone IK by the law of cosines.
	FVector ToWrist = Wrist - A;
	const float Reach = ToWrist.Size();
	const FVector U = Reach > KINDA_SMALL_NUMBER ? ToWrist / Reach : (C - A).GetSafeNormal();
	const float D = FMath::Clamp(Reach, FMath::Abs(L1 - L2) + 0.1f, L1 + L2 - 0.01f);

	const AActor* Owner = GetOwner();
	// The arms' own frame: the actor's, or while holding, the arms' (turned down with the view when looking down, so
	// the elbows land where they do looking straight ahead).
	const bool bFrame = bElbowFromHand && bHaveSolveFrame;
	const FVector Right = bFrame ? SolveFrame.GetRightVector() : (Owner ? Owner->GetActorRightVector() : FVector::RightVector);
	const FVector Fwd = bFrame ? SolveFrame.GetForwardVector() : (Owner ? Owner->GetActorForwardVector() : FVector::ForwardVector);
	const FVector Down = bFrame ? -SolveFrame.GetUpVector() : FVector(0.f, 0.f, -1.f);
	const FVector DefaultHint = Down + Right * (bLeft ? -ElbowOutward : ElbowOutward) - Fwd * 0.2f;
	FVector Hint = DefaultHint;
	if (bElbowFromHand)
	{
		// Put the elbow where the source pose's forearm points from this hand, so the wrist keeps its natural bend
		// (a sharply bent wrist tears the skin around it).
		const FVector ForearmInHand = HandW.GetRotation().UnrotateVector(B - C).GetSafeNormal();
		const FVector WantedElbow = Wrist + HandRot.RotateVector(ForearmInHand) * L2;
		const FVector ToElbow = WantedElbow - A;
		if (!ToElbow.IsNearlyZero())
		{
			const float W = FMath::Clamp(ElbowFromHandWeight, 0.f, 1.f);
			Hint = W >= 1.f ? ToElbow : FMath::Lerp(Hint.GetSafeNormal(), ToElbow.GetSafeNormal(), W);
		}
	}
	FVector N = Hint - U * FVector::DotProduct(Hint, U);
	if (bElbowFromHand && ElbowHintBias > 0.f)
	{
		// A nearly straight arm: the hand-made direction lies almost along the shoulder-hand line, so what is left of
		// it after taking that line out is tiny and swings wildly with each small move. Lean on down-and-out then.
		const FVector HN = Hint.GetSafeNormal();
		const FVector Perp = HN - U * FVector::DotProduct(HN, U);
		const float Wb = ElbowHintBias * FMath::Clamp(1.f - Perp.Size() / 0.35f, 0.f, 1.f);
		FVector DP = DefaultHint - U * FVector::DotProduct(DefaultHint, U);
		if (Wb > 0.f && DP.Normalize())
		{
			N = Perp + DP * Wb;
		}
	}
	if (!N.Normalize())
	{
		N = FVector(0.f, 0.f, -1.f);
	}

	// Last frame's elbow direction, for steadiness (component space, so turning the body moves it along).
	const UWorld* RigWorld = GetWorld();
	const double Now = RigWorld ? RigWorld->GetTimeSeconds() : 0.0;
	const float FrameDt = RigWorld ? FMath::Max(RigWorld->GetDeltaSeconds(), 1.e-4f) : 1.f / 60.f;
	FElbowMemory& Mem = ElbowMemory.FindOrAdd((static_cast<uint64>(reinterpret_cast<UPTRINT>(Mesh)) << 1) | (bLeft ? 1ull : 0ull));
	FVector PrevN = FVector::ZeroVector;
	if (bSteadyElbows && Mem.Time >= 0.0 && Now - Mem.Time < 0.25)
	{
		PrevN = CompTM.TransformVectorNoScale(Mem.N);
		PrevN -= U * FVector::DotProduct(PrevN, U);
		if (!PrevN.Normalize())
		{
			PrevN = FVector::ZeroVector;
		}
	}
	const bool bHavePrev = !PrevN.IsZero();

	const float CosA = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
	const float SinA = FMath::Sqrt(FMath::Max(0.f, 1.f - CosA * CosA));
	const FVector HandPos = A + U * D;

	// The elbow can sit anywhere on a circle around the shoulder-to-hand line. Starting from the posed side, swing it
	// to the nearest place where the wrist bends no more than a real one, keep it below the shoulder line and keep the
	// arm out of the eyes.
	if (bKeepWristsNatural && bElbowFromHand && !Arm.LocalFingers.IsNearlyZero() && !Arm.LocalPalm.IsNearlyZero())
	{
		const FVector Fingers = HandRot.RotateVector(Arm.LocalFingers).GetSafeNormal();
		const FVector Palm = HandRot.RotateVector(Arm.LocalPalm).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Palm, Fingers).GetSafeNormal();
		const FVector Swing = FVector::CrossProduct(U, N).GetSafeNormal();
		const FVector Up = bFrame ? SolveFrame.GetUpVector() : (Owner ? Owner->GetActorUpVector() : FVector::UpVector);
		const bool bEyeCheck = Camera.IsValid() && ArmEyeClearance > 0.f;
		const FVector EyePos = bEyeCheck ? Camera->GetComponentLocation() : FVector::ZeroVector;
		// Keep the arms apart while holding (see bKeepArmsApart): toward the body's middle for this arm.
		const float Apart = (bFrame && bKeepArmsApart) ? ApartWeight : 0.f;
		const FVector Inward = bLeft ? Right : -Right;
		const float RaiseCost = FMath::Lerp(40.f, FMath::Max(ElbowRaiseCost, 40.f), Apart);
		// With the keep-apart rules on, look all the way round the circle: the place that keeps the arms apart can
		// be more than a quarter turn from the hand-made direction.
		const int32 Span = Apart > 0.f ? 72 : 36;
		float BestCost = TNumericLimits<float>::Max();
		FVector BestN = N;
		for (int32 K = -Span; K <= Span; ++K)
		{
			const float Deg = 2.5f * K;
			const float Ang = FMath::DegreesToRadians(Deg);
			const FVector Cand = (N * FMath::Cos(Ang) + Swing * FMath::Sin(Ang)).GetSafeNormal();
			const FVector E = A + U * (L1 * CosA) + Cand * (L1 * SinA);
			const FVector F = (HandPos - E).GetSafeNormal();
			const float Along = FVector::DotProduct(F, Fingers);
			const float Bend = FMath::RadiansToDegrees(FMath::Abs(FMath::Atan2(FVector::DotProduct(F, Palm), Along)));
			const float Sway = FMath::RadiansToDegrees(FMath::Abs(FMath::Atan2(FVector::DotProduct(F, Side), Along)));
			const float Over = FMath::Square(FMath::Max(0.f, Bend - WristBendLimit)) + FMath::Square(FMath::Max(0.f, Sway - WristSideLimit));
			float Cost = Over + RaiseCost * FMath::Max(0.f, FVector::DotProduct(Cand, Up)) + 0.002f * FMath::Square(Deg);
			if (Apart > 0.f)
			{
				// No further in past the hand, or out from the shoulder, than the hand-made pose (plus a margin)...
				const float In = float(FVector::DotProduct(E - HandPos, Inward)) - FMath::Max(PosedInward, 0.f) - ElbowInwardMargin;
				const float Out = float(FVector::DotProduct(E - A, -Inward)) - PosedOutward - ElbowOutwardMargin;
				float Keep = 2000.f * FMath::Square(FMath::Max(0.f, In)) + 50.f * FMath::Square(FMath::Max(0.f, Out));
				// ...and clear of the other arm.
				if (bHaveOtherArm)
				{
					const float GapUpper = SegmentGap(A, E, OtherArm[0], OtherArm[1]);
					const float GapLower = SegmentGap(E, HandPos, OtherArm[1], OtherArm[2]);
					Keep += 2000.f * (FMath::Square(FMath::Max(0.f, float(ArmsApartClearance.X) - GapUpper))
						+ FMath::Square(FMath::Max(0.f, float(ArmsApartClearance.Y) - GapLower)));
				}
				Cost += Apart * Keep;
			}
			if (bHavePrev)
			{
				const float FromPrev = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Cand, PrevN), -1.f, 1.f)));
				Cost += ElbowStickiness * FMath::Square(FromPrev);
			}
			if (bEyeCheck)
			{
				// An elbow choice that puts the upper arm or forearm in front of the eyes costs more than any wrist bend.
				const float Near = FMath::Min(FMath::PointDistToSegment(EyePos, A, E) - ArmEyeRadius.X,
					FMath::PointDistToSegment(EyePos, E, HandPos) - ArmEyeRadius.Y);
				Cost += 20.f * FMath::Square(FMath::Max(0.f, ArmEyeClearance - Near));
			}
			if (Cost < BestCost)
			{
				BestCost = Cost;
				BestN = Cand;
			}
		}
		N = BestN;
	}
	if (bHavePrev && ElbowSmoothTime > 0.f)
	{
		// Ease toward the new place instead of jumping there.
		const float Alpha = 1.f - FMath::Exp(-FrameDt / ElbowSmoothTime);
		const FQuat Step = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(PrevN, N), Alpha);
		FVector Eased = Step.RotateVector(PrevN);
		Eased -= U * FVector::DotProduct(Eased, U);
		bool bUseEased = Eased.Normalize();
		if (bUseEased && Camera.IsValid() && ArmEyeClearance > 0.f)
		{
			// Easing must not drag the arm through the eyes (the sweep caught this at the start of quick actions):
			// if the eased elbow is in front of the eyes and the chosen one is clearer, go straight to the chosen one.
			const FVector EyePos = Camera->GetComponentLocation();
			auto EyeNear = [&](const FVector& Dir)
			{
				const FVector E = A + U * (L1 * CosA) + Dir * (L1 * SinA);
				return FMath::Min(FMath::PointDistToSegment(EyePos, A, E) - ArmEyeRadius.X,
					FMath::PointDistToSegment(EyePos, E, HandPos) - ArmEyeRadius.Y);
			};
			const float NearEased = EyeNear(Eased);
			bUseEased = NearEased >= ArmEyeClearance || NearEased >= EyeNear(N);
		}
		if (bUseEased)
		{
			N = Eased;
		}
	}
	Mem.N = CompTM.InverseTransformVectorNoScale(N);
	Mem.Time = Now;
	const FVector Elbow = A + U * (L1 * CosA) + N * (L1 * SinA);
	LastSolved[0] = A;
	LastSolved[1] = Elbow;
	LastSolved[2] = HandPos;

	const FQuat D1 = FQuat::FindBetweenNormals((B - A).GetSafeNormal(), (Elbow - A).GetSafeNormal());
	const FQuat D2 = FQuat::FindBetweenNormals(D1.RotateVector(C - B).GetSafeNormal(), (HandPos - Elbow).GetSafeNormal());

	FTransform NewUpper = UpperW;
	NewUpper.SetRotation(D1 * UpperW.GetRotation());
	FTransform NewLower = LowerW;
	NewLower.SetRotation(D2 * D1 * LowerW.GetRotation());
	NewLower.SetLocation(Elbow);
	FTransform NewHand = HandW;
	NewHand.SetRotation(HandRot);
	NewHand.SetLocation(HandPos);

	// Roll the forearm about its own length so the wrist keeps the twist it had in the source pose; otherwise
	// the forearm skin wrings like a candy wrapper when the hand is turned a long way.
	{
		const FQuat SourceRel = LowerW.GetRotation().Inverse() * HandW.GetRotation();
		const FQuat NewRel = NewLower.GetRotation().Inverse() * HandRot;
		const FQuat Delta = (NewRel * SourceRel.Inverse()).GetNormalized();
		const FVector Axis = NewLower.GetRotation().UnrotateVector(HandPos - Elbow).GetSafeNormal();
		if (!Axis.IsNearlyZero())
		{
			const FVector V(Delta.X, Delta.Y, Delta.Z);
			const FVector P = Axis * FVector::DotProduct(V, Axis);
			FQuat Twist(P.X, P.Y, P.Z, Delta.W);
			if (Twist.SizeSquared() > KINDA_SMALL_NUMBER)
			{
				Twist.Normalize();
				NewLower.SetRotation((NewLower.GetRotation() * Twist).GetNormalized());
			}
		}
	}

	// Back to parent-relative transforms (the clavicle above the upper arm is unchanged).
	const FTransform InvComp = CompTM.Inverse();
	const FTransform UpperCS = NewUpper * InvComp;
	const FTransform LowerCS = NewLower * InvComp;
	const FTransform HandCS = NewHand * InvComp;
	const int32 UpperParent = Parents[Arm.Upper];
	const FTransform UpperParentCS = UpperParent == INDEX_NONE ? FTransform::Identity : CS[UpperParent];

	auto SetLocal = [Mesh](int32 Index, const FTransform& ChildCS, const FTransform& ParentCS)
	{
		FTransform L = ChildCS.GetRelativeTransform(ParentCS);
		L.SetScale3D(Mesh->BoneSpaceTransforms[Index].GetScale3D());
		Mesh->BoneSpaceTransforms[Index] = L;
	};
	SetLocal(Arm.Upper, UpperCS, UpperParentCS);
	// Lower arm and hand are expected to be direct children (true for the UE5 mannequin);
	// twist bones in between keep their copied pose.
	SetLocal(Arm.Lower, LowerCS, Parents[Arm.Lower] == Arm.Upper ? UpperCS : CS[Parents[Arm.Lower]]);
	SetLocal(Arm.Hand, HandCS, Parents[Arm.Hand] == Arm.Lower ? LowerCS : CS[Parents[Arm.Hand]]);

	if (HoldoverDebug::Hands())
	{
		UWorld* World = GetWorld();
		DrawDebugLine(World, A, Elbow, FColor::Cyan, false, 0.f, 0, 0.3f);
		DrawDebugLine(World, Elbow, HandPos, FColor::Cyan, false, 0.f, 0, 0.3f);
		DrawDebugCoordinateSystem(World, TargetWorld.GetLocation(), TargetWorld.Rotator(), 4.f, false, 0.f, 0, 0.2f);
	}
}

void UHoldoverBodyRig::CurlFingers(UPoseableMeshComponent* Mesh, const FArmBones& Arm, const TMap<FName, float>& Weights, bool bLeft)
{
	if (Arm.Fingers.Num() != 15)
	{
		return;
	}

	// Full-hand poses blend by weight (topped up with Relaxed); partial poses (trigger finger,
	// thumb press) then override their own fingers by their weight.
	float Curl[15];
	float Total = 0.f;
	for (int32 i = 0; i < 15; ++i)
	{
		Curl[i] = 0.f;
	}
	for (const auto& W : Weights)
	{
		const FHoldoverHandPose* P = HandPoses.Find(W.Key);
		if (!P || P->FingerMask != 0x1F || W.Value <= 0.f || P->Fingers.Num() < 5)
		{
			continue;
		}
		Total += W.Value;
		for (int32 f = 0; f < 5; ++f)
		{
			Curl[f * 3 + 0] += P->Fingers[f].J1 * W.Value;
			Curl[f * 3 + 1] += P->Fingers[f].J2 * W.Value;
			Curl[f * 3 + 2] += P->Fingers[f].J3 * W.Value;
		}
	}
	const FHoldoverHandPose* Relaxed = HandPoses.Find(TEXT("Relaxed"));
	if (Total < 1.f && Relaxed && Relaxed->Fingers.Num() >= 5)
	{
		const float Fill = 1.f - Total;
		for (int32 f = 0; f < 5; ++f)
		{
			Curl[f * 3 + 0] += Relaxed->Fingers[f].J1 * Fill;
			Curl[f * 3 + 1] += Relaxed->Fingers[f].J2 * Fill;
			Curl[f * 3 + 2] += Relaxed->Fingers[f].J3 * Fill;
		}
		Total = 1.f;
	}
	for (int32 i = 0; i < 15; ++i)
	{
		Curl[i] /= FMath::Max(Total, KINDA_SMALL_NUMBER);
	}
	for (const auto& W : Weights)
	{
		const FHoldoverHandPose* P = HandPoses.Find(W.Key);
		if (!P || P->FingerMask == 0x1F || W.Value <= 0.f || P->Fingers.Num() < 5)
		{
			continue;
		}
		const float A = FMath::Clamp(W.Value, 0.f, 1.f);
		for (int32 f = 0; f < 5; ++f)
		{
			if (P->FingerMask & (1 << f))
			{
				Curl[f * 3 + 0] = FMath::Lerp(Curl[f * 3 + 0], P->Fingers[f].J1, A);
				Curl[f * 3 + 1] = FMath::Lerp(Curl[f * 3 + 1], P->Fingers[f].J2, A);
				Curl[f * 3 + 2] = FMath::Lerp(Curl[f * 3 + 2], P->Fingers[f].J3, A);
			}
		}
	}

	const FVector Axis = (bLeft ? FingerCurlAxisLeft : FingerCurlAxisRight).GetSafeNormal();
	if (Axis.IsNearlyZero())
	{
		return;
	}
	const TArray<FTransform>& RefPose = Mesh->GetSkinnedAsset()->GetRefSkeleton().GetRefBonePose();
	for (int32 i = 0; i < 15; ++i)
	{
		const int32 Bone = Arm.Fingers[i];
		if (Bone == INDEX_NONE || !Mesh->BoneSpaceTransforms.IsValidIndex(Bone) || !RefPose.IsValidIndex(Bone))
		{
			continue;
		}
		// Start from the reference finger pose so the curls are absolute, not added to the idle animation.
		FTransform& L = Mesh->BoneSpaceTransforms[Bone];
		L.SetRotation(RefPose[Bone].GetRotation() * FQuat(Axis, FMath::DegreesToRadians(Curl[i])));
	}
}

void UHoldoverBodyRig::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	USkeletalMeshComponent* Src = Driver.Get();
	UPoseableMeshComponent* Vis = Visible.Get();
	if (!Src || !Vis || !Src->GetSkeletalMeshAsset() || !Vis->GetSkinnedAsset())
	{
		return;
	}
	CacheBones();

	UHoldoverGunAnimator* Anim = Animator.Get();
	UCameraComponent* Cam = Camera.Get();
	const bool bIK = bArmsOnGun && Anim && Cam;
	const FTransform CamTM = Cam ? Cam->GetComponentTransform() : FTransform::Identity;

	for (UPoseableMeshComponent* Mesh : { Vis, Shadow.Get() })
	{
		if (!Mesh || !Mesh->GetSkinnedAsset() || Mesh->BoneSpaceTransforms.Num() == 0)
		{
			continue;
		}
		PoseCopy(Mesh, Mesh == Vis);
		const bool bHiddenArms = (Mesh == Vis) && bHideBodyArms && Arms.IsValid();
		if (bHiddenArms)
		{
			// The first-person arms replace these; the arm IK code stays for the shadow body.
			ScaleBonesToNothing(Mesh, BodyArmBones);
		}
		if (bIK && !bHiddenArms)
		{
			if (LeftArm.bValid)
			{
				SolveArm(Mesh, LeftArm, Anim->GetHandInCamera(true) * CamTM, true);
				CurlFingers(Mesh, LeftArm, Anim->GetFingerWeights(true), true);
			}
			if (RightArm.bValid)
			{
				SolveArm(Mesh, RightArm, Anim->GetHandInCamera(false) * CamTM, false);
				CurlFingers(Mesh, RightArm, Anim->GetFingerWeights(false), false);
			}
		}
		Mesh->RefreshBoneTransforms(); // now, not at the mesh's next tick (one frame late)
	}

	UpdateArms(CamTM);
	UpdateArmsSkin();
	UpdateBodySkins();
}

// =====================================================================
// Hold poses (Data/HoldPoses/<GunId>.json per gun, else <Pistol|Rifle>.json; posed in Blender around each gun model)
// =====================================================================

namespace
{
	bool ReadVec(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Obj.IsValid() || !Obj->TryGetArrayField(Field, Arr) || !Arr || Arr->Num() != 3)
		{
			return false;
		}
		Out = FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
		return true;
	}

	/** Rotation from its three turned axes (where X, Y and Z end up). */
	FQuat QuatFromAxes(const FVector& X, const FVector& Y, const FVector& Z)
	{
		return FQuat(FMatrix(X, Y, Z, FVector::ZeroVector)).GetNormalized();
	}
}

float UHoldoverBodyRig::GetHoldEyeRelief(const UHoldoverGunData* Data)
{
	if (!Data)
	{
		return 0.f;
	}
	LoadHoldPoses();
	const FHoldPose& Hold = FindHold(Data);
	return (bUseHoldPoses && Hold.bValid) ? Hold.EyeRelief : 0.f;
}

const UHoldoverBodyRig::FHoldPose& UHoldoverBodyRig::FindHoldConst(const UHoldoverGunData* Data) const
{
	// Each gun is posed on its own model (grips and handguards sit in different places); guns without their own
	// pose use the shared one for their kind.
	if (const FHoldPose* Own = GunHolds.Find(Data->GunId))
	{
		if (Own->bValid)
		{
			return *Own;
		}
	}
	return Data->bIsPistol ? PistolHold : RifleHold;
}

const UHoldoverBodyRig::FHoldPose& UHoldoverBodyRig::FindHold(const UHoldoverGunData* Data)
{
	const UPoseableMeshComponent* ArmsMesh = Arms.Get();
	if (ArmsMesh && ArmsMesh->GetSkinnedAsset() && !GunHolds.Contains(Data->GunId))
	{
		FHoldPose& Own = GunHolds.Add(Data->GunId);
		LoadHoldPose(Data->GunId.ToString(), Own, false);
		// The gun's other holds: <GunId>_Alt<Name>.json next to the main one.
		TArray<FHoldPose>& Alts = GunAltHolds.Add(Data->GunId);
		TArray<FString> Files;
		const FString Dir = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("HoldPoses"));
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(Dir, Data->GunId.ToString() + TEXT("_Alt*.json")), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			FHoldPose Alt;
			if (Own.bValid && LoadHoldPose(FPaths::GetBaseFilename(File), Alt, false) && Alt.Local.Num() == Own.Local.Num())
			{
				Alts.Add(MoveTemp(Alt));
			}
		}
	}
	return FindHoldConst(Data);
}

const UHoldoverBodyRig::FHoldPose& UHoldoverBodyRig::HoldByIndex(const UHoldoverGunData* Data, int32 Index) const
{
	const TArray<FHoldPose>* Alts = GunAltHolds.Find(Data->GunId);
	return (Alts && Alts->IsValidIndex(Index)) ? (*Alts)[Index] : FindHoldConst(Data);
}

const UHoldoverBodyRig::FHoldPose& UHoldoverBodyRig::UpdateActiveHold(const UHoldoverGunData* Data)
{
	const FHoldPose& Main = FindHold(Data);
	const TArray<FHoldPose>* Alts = GunAltHolds.Find(Data->GunId);
	if (HoldForGun != Data->GunId || !Main.bValid)
	{
		HoldForGun = Data->GunId;
		HoldFrom = HoldTo = -1;
		HoldBlend = 1.f;
		bHoldWasBusy = false;
		return Main;
	}
	// A new gun action (not a shot): choose where the hands go back to afterwards. The support hand leaves the gun
	// during the action, so it simply comes back to the new place; if it never left, it regrips once the action ends.
	UHoldoverGunAnimator* Anim = Animator.Get();
	const bool bBusy = Anim && Anim->IsBusyOrFidget();
	const FName Action = Anim ? Anim->GetCurrentAction() : NAME_None;
	if (bBusy && (!bHoldWasBusy || Action != LastHoldAction) && Alts && Alts->Num() > 0
		&& !Action.ToString().StartsWith(TEXT("Fire")) && !Action.ToString().StartsWith(TEXT("DryFire")))
	{
		const int32 Next = FMath::FRand() < AltHoldChance ? FMath::RandRange(0, Alts->Num() - 1) : -1;
		if (Next != HoldTo)
		{
			// Start from wherever the hands are now (mid-blend included).
			if (HoldBlend < 1.f)
			{
				HoldFrom = HoldBlend < 0.5f ? HoldFrom : HoldTo;
			}
			else
			{
				HoldFrom = HoldTo;
			}
			HoldTo = Next;
			HoldBlend = 0.f;
		}
	}
	LastHoldAction = bBusy ? Action : NAME_None;
	bHoldWasBusy = bBusy;
	if (HoldBlend < 1.f)
	{
		const float Away = bBusy ? FMath::Clamp(Anim->GetHandAway(true), 0.f, 1.f) : 0.f;
		const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 1.f / 60.f;
		// While the support hand is off the gun the switch is hidden; otherwise it moves over HoldRegripTime once idle.
		HoldBlend = FMath::Max(HoldBlend, Away >= 0.98f ? 1.f : 0.f);
		if (!bBusy)
		{
			HoldBlend = FMath::Min(1.f, HoldBlend + Dt / FMath::Max(HoldRegripTime, 0.05f));
		}
	}
	if (HoldBlend >= 1.f || HoldFrom == HoldTo)
	{
		HoldBlend = 1.f;
		HoldFrom = HoldTo;
		return HoldByIndex(Data, HoldTo);
	}
	const FHoldPose& A = HoldByIndex(Data, HoldFrom);
	const FHoldPose& B = HoldByIndex(Data, HoldTo);
	const float T = FMath::SmoothStep(0.f, 1.f, HoldBlend);
	BlendedHold = B;
	for (int32 i = 0; i < BlendedHold.Local.Num() && i < A.Local.Num(); ++i)
	{
		BlendedHold.Local[i].Blend(A.Local[i], B.Local[i], T);
	}
	BlendedHold.HandRInGun.Blend(A.HandRInGun, B.HandRInGun, T);
	BlendedHold.HandLInGun.Blend(A.HandLInGun, B.HandLInGun, T);
	BlendedHold.Eye = Main.Eye;
	BlendedHold.EyeRelief = Main.EyeRelief;
	return BlendedHold;
}

void UHoldoverBodyRig::LoadHoldPoses()
{
	const UPoseableMeshComponent* ArmsMesh = Arms.Get();
	const USkinnedAsset* Asset = ArmsMesh ? ArmsMesh->GetSkinnedAsset() : nullptr;
	if (!Asset || HoldCachedFor == Asset)
	{
		return;
	}
	HoldCachedFor = Asset;
	PistolHold = FHoldPose();
	RifleHold = FHoldPose();
	GunHolds.Reset();
	GunAltHolds.Reset();
	HoldForGun = NAME_None;
	LoadHoldPose(TEXT("Pistol"), PistolHold);
	LoadHoldPose(TEXT("Rifle"), RifleHold);
}

bool UHoldoverBodyRig::LoadHoldPose(const FString& Name, FHoldPose& Out, bool bWarnIfMissing) const
{
	const UPoseableMeshComponent* ArmsMesh = Arms.Get();
	const USkinnedAsset* Asset = ArmsMesh ? ArmsMesh->GetSkinnedAsset() : nullptr;
	if (!Asset)
	{
		return false;
	}
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("HoldPoses"), Name + TEXT(".json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		if (bWarnIfMissing)
		{
			UE_LOG(LogHoldover, Warning, TEXT("Hold pose %s not found; the arms use the idle animation."), *Path);
		}
		return false;
	}
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogHoldover, Warning, TEXT("Hold pose %s is unreadable."), *Path);
		return false;
	}
	const TSharedPtr<FJsonObject>* Bones = nullptr;
	const TSharedPtr<FJsonObject>* GunObj = nullptr;
	FVector Eye;
	if (!Root->TryGetObjectField(TEXT("bones"), Bones) || !Root->TryGetObjectField(TEXT("gun"), GunObj) || !ReadVec(Root, TEXT("eye"), Eye))
	{
		UE_LOG(LogHoldover, Warning, TEXT("Hold pose %s is missing bones, gun or eye."), *Path);
		return false;
	}

	// Component space: each bone turned from its reference pose by the stored rotation, at the stored place.
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const TArray<FTransform>& RefPose = Ref.GetRefBonePose();
	const int32 Num = Ref.GetNum();
	TArray<FTransform> RefCS, CS;
	RefCS.SetNum(Num);
	CS.SetNum(Num);
	for (int32 i = 0; i < Num; ++i)
	{
		const int32 P = Ref.GetParentIndex(i);
		RefCS[i] = P == INDEX_NONE ? RefPose[i] : RefPose[i] * RefCS[P];
		const TSharedPtr<FJsonObject>* B = nullptr;
		FVector Loc, DX, DY, DZ;
		if ((*Bones)->TryGetObjectField(Ref.GetBoneName(i).ToString(), B) && ReadVec(*B, TEXT("loc"), Loc)
			&& ReadVec(*B, TEXT("dx"), DX) && ReadVec(*B, TEXT("dy"), DY) && ReadVec(*B, TEXT("dz"), DZ))
		{
			CS[i] = FTransform((QuatFromAxes(DX, DY, DZ) * RefCS[i].GetRotation()).GetNormalized(), Loc);
		}
		else
		{
			CS[i] = P == INDEX_NONE ? RefPose[i] : RefPose[i] * CS[P];
			CS[i].SetScale3D(FVector::OneVector);
		}
	}
	Out.Local.SetNum(Num);
	for (int32 i = 0; i < Num; ++i)
	{
		const int32 P = Ref.GetParentIndex(i);
		Out.Local[i] = P == INDEX_NONE ? CS[i] : CS[i].GetRelativeTransform(CS[P]);
		Out.Local[i].SetScale3D(FVector::OneVector);
	}

	// The trigger finger laid along the frame (fitted in Blender with the same hand), if the file has it.
	Out.IndexOff.Reset();
	const TSharedPtr<FJsonObject>* OffObj = nullptr;
	if (Root->TryGetObjectField(TEXT("index_off"), OffObj))
	{
		TArray<FQuat> Rots;
		FTransform PrevCS;
		for (int32 j = 1; j <= 3; ++j)
		{
			const FName BoneName(*FString::Printf(TEXT("index_%02d_r"), j));
			const int32 Bi = Ref.FindBoneIndex(BoneName);
			const TSharedPtr<FJsonObject>* B = nullptr;
			FVector Loc, DX, DY, DZ;
			if (Bi == INDEX_NONE || Ref.GetParentIndex(Bi) == INDEX_NONE || !(*OffObj)->TryGetObjectField(BoneName.ToString(), B)
				|| !ReadVec(*B, TEXT("loc"), Loc) || !ReadVec(*B, TEXT("dx"), DX) || !ReadVec(*B, TEXT("dy"), DY) || !ReadVec(*B, TEXT("dz"), DZ))
			{
				break;
			}
			const FTransform C((QuatFromAxes(DX, DY, DZ) * RefCS[Bi].GetRotation()).GetNormalized(), Loc);
			const FTransform& Par = j == 1 ? CS[Ref.GetParentIndex(Bi)] : PrevCS;
			Rots.Add(C.GetRelativeTransform(Par).GetRotation().GetNormalized());
			PrevCS = C;
		}
		if (Rots.Num() == 3)
		{
			Out.IndexOff = MoveTemp(Rots);
		}
	}

	FVector GLoc, GX, GY, GZ;
	if (!ReadVec(*GunObj, TEXT("loc"), GLoc) || !ReadVec(*GunObj, TEXT("x"), GX) || !ReadVec(*GunObj, TEXT("y"), GY) || !ReadVec(*GunObj, TEXT("z"), GZ))
	{
		return false;
	}
	const FTransform GunCS(QuatFromAxes(GX, GY, GZ), GLoc);
	const int32 HandR = Ref.FindBoneIndex(TEXT("hand_r"));
	const int32 HandL = Ref.FindBoneIndex(TEXT("hand_l"));
	if (HandR == INDEX_NONE || HandL == INDEX_NONE)
	{
		return false;
	}
	Out.HandRInGun = CS[HandR].GetRelativeTransform(GunCS);
	Out.HandLInGun = CS[HandL].GetRelativeTransform(GunCS);
	Out.Eye = Eye;
	Out.EyeRelief = static_cast<float>(Root->GetNumberField(TEXT("eye_relief_cm")));
	Out.bValid = true;
	UE_LOG(LogHoldover, Log, TEXT("Loaded hold pose %s (eye relief %.1f cm)."), *Path, Out.EyeRelief);
	return true;
}

void UHoldoverBodyRig::StartSupportRegrip(float Strength)
{
	if (RegripT < 0.f)
	{
		RegripT = 0.f;
		RegripStrength = FMath::Clamp(Strength, 0.f, 1.f);
	}
}

void UHoldoverBodyRig::StartTriggerShift()
{
	TriggerShiftLeft = TriggerShiftTime;
}

void UHoldoverBodyRig::NotifyShot()
{
	QuickShots = SinceShot < 0.6f ? QuickShots + 1 : 1;
	SinceShot = 0.f;
	// Starts after about five quick shots, a few millimetres at most.
	GripCreep = FMath::Max(GripCreep, FMath::Clamp((QuickShots - 4) * GripCreepPerShot, 0.f, GripCreepMax));
}

void UHoldoverBodyRig::UpdateHandLife(const AHoldoverGun* Gun, const FTransform& CamTM, float Dt)
{
	UHoldoverGunAnimator* Anim = Animator.Get();
	const bool bBusy = Anim && Anim->IsBusyOrFidget();
	const FName Action = bBusy ? Anim->GetCurrentAction() : NAME_None;
	const float Away = bBusy ? FMath::Clamp(Anim->GetHandAway(true), 0.f, 1.f) : 0.f;
	SinceShot += Dt;

	// After an action the support hand stayed on the gun for, it sometimes loosens and takes the gun again.
	if (bBusy)
	{
		MaxAwayInAction = (!bLifeWasBusy || Action != LifeLastAction) ? Away : FMath::Max(MaxAwayInAction, Away);
		PendingRegripIn = -1.f;
	}
	else if (bLifeWasBusy && MaxAwayInAction < 0.3f && HoldBlend >= 1.f && FMath::FRand() < RegripAfterActionChance)
	{
		PendingRegripIn = FMath::FRandRange(0.1f, 0.4f);
	}
	if (PendingRegripIn >= 0.f)
	{
		PendingRegripIn -= Dt;
		if (PendingRegripIn < 0.f)
		{
			StartSupportRegrip(0.6f);
		}
	}
	if (RegripT >= 0.f)
	{
		RegripT += Dt / FMath::Max(SupportRegripTime, 0.1f);
		if (RegripT >= 1.f)
		{
			RegripT = -1.f;
		}
	}
	LifeLastAction = Action;
	bLifeWasBusy = bBusy;

	// Trigger finger: along the frame during gun actions and idle shifts, straight back for the trigger.
	TriggerShiftLeft = FMath::Max(0.f, TriggerShiftLeft - Dt);
	const bool bTrigger = Gun && Gun->IsTriggerHeld();
	const float WantOff = (!bTrigger && ((bTriggerFingerOffDuringActions && bBusy) || TriggerShiftLeft > 0.f)) ? 1.f : 0.f;
	TriggerOff = FMath::FInterpConstantTo(TriggerOff, WantOff, Dt, WantOff > TriggerOff ? TriggerOffSpeed : (bTrigger ? 30.f : TriggerOnSpeed));

	// Firmer grip while aiming; grip creep undone with a regrip after a pause in shooting.
	Squeeze = FMath::FInterpTo(Squeeze, FMath::Clamp(AimAlphaNow, 0.f, 1.f), Dt, 4.f);
	if (SinceShot > 1.f && GripCreep > 0.f)
	{
		GripCreep = FMath::FInterpConstantTo(GripCreep, 0.f, Dt, FMath::Max(GripCreepMax, 0.01f) / 0.35f);
	}

	// Fast turns: the support hand loosens a touch, so it seems to lag behind the gun.
	const float Yaw = CamTM.Rotator().Yaw;
	const float Rate = bLifeHasYaw ? FMath::Abs(FRotator::NormalizeAxis(Yaw - LastViewYaw)) / FMath::Max(Dt, 1.e-3f) : 0.f;
	LastViewYaw = Yaw;
	bLifeHasYaw = true;
	TurnLift = FMath::FInterpTo(TurnLift, FMath::Min(TurnLiftMax, Rate * TurnLiftPerDegPerSec), Dt, 8.f);
}

bool UHoldoverBodyRig::UpdateArmsFromHold(UPoseableMeshComponent* ArmsMesh, const AHoldoverGun* Gun, const UHoldoverGunData* Data,
	const FTransform& CamTM)
{
	const FHoldPose& Hold = UpdateActiveHold(Data);
	if (!bUseHoldPoses || !Hold.bValid || !Gun->UsesSkeletalMesh() || Hold.Local.Num() != ArmsMesh->BoneSpaceTransforms.Num()
		|| !RightArm.bValid || !LeftArm.bValid)
	{
		return false;
	}

	// The whole hand-made pose: body, arms, hands and fingers.
	ArmsMesh->BoneSpaceTransforms = Hold.Local;
	ScaleBonesToNothing(ArmsMesh, ArmsHiddenBones);
	TArray<FTransform> CS;
	ComputeComponentSpace(ArmsMesh, CS);

	// Body upright and facing where the eyes look (mesh forward is +Y), with the pose's eye at the camera.
	const FRotator ViewRot = CamTM.Rotator();
	const float BodyPitch = ViewRot.Pitch * ArmsBodyPitchFollow;
	const FQuat UprightView = FRotator(BodyPitch, ViewRot.Yaw, 0.f).Quaternion();
	const FQuat ArmsRot = UprightView * FRotator(0.f, -90.f, 0.f).Quaternion();
	FVector ArmsLoc = CamTM.GetLocation() - ArmsRot.RotateVector(Hold.Eye);

	// Looking down: the arms turn down with the view about the eyes (the torso stays upright), so the hands and the
	// gun keep the shape they have looking straight ahead instead of being pushed into the chest.
	const float ArmsPitch = BodyPitch + FMath::Min(ViewRot.Pitch - BodyPitch, 0.f) * FMath::Clamp(ArmsDownPitchFollow, 0.f, 1.f);
	const FQuat ArmsView = FRotator(ArmsPitch, ViewRot.Yaw, 0.f).Quaternion();
	if (ArmsPitch < BodyPitch - 0.01f)
	{
		const FQuat LeanCS = (ArmsRot.Inverse() * (ArmsView * UprightView.Inverse()) * ArmsRot).GetNormalized();
		for (const FArmBones* Arm : { &RightArm, &LeftArm })
		{
			const int32 Bone = Arm->Upper;
			const int32 Parent = Parents.IsValidIndex(Bone) ? Parents[Bone] : INDEX_NONE;
			if (!CS.IsValidIndex(Bone) || !CS.IsValidIndex(Parent))
			{
				continue;
			}
			FTransform Leaned = CS[Bone];
			Leaned.SetRotation((LeanCS * Leaned.GetRotation()).GetNormalized());
			Leaned.SetLocation(Hold.Eye + LeanCS.RotateVector(Leaned.GetLocation() - Hold.Eye));
			FTransform L = Leaned.GetRelativeTransform(CS[Parent]);
			L.SetScale3D(ArmsMesh->BoneSpaceTransforms[Bone].GetScale3D());
			ArmsMesh->BoneSpaceTransforms[Bone] = L;
		}
		ComputeComponentSpace(ArmsMesh, CS);
	}

	// Both hands exactly where the pose has them on the gun.
	const FTransform GunTM = Gun->GetMeshWorldTransform();
	FTransform HandRWorld = Hold.HandRInGun * GunTM;
	HandRWorld.SetScale3D(FVector::OneVector);
	FTransform HandLWorld = Hold.HandLInGun * GunTM;
	HandLWorld.SetScale3D(FVector::OneVector);

	// If a hand is out of reach (gun pushed out, recoil), slide the body toward it just enough. An arm the pose
	// holds nearly straight (the pistol's isosceles) may stay as straight as posed, so its elbow and wrist keep
	// the posed angles.
	const float Upper = FVector::Dist(CS[RightArm.Upper].GetLocation(), CS[RightArm.Lower].GetLocation());
	const float Lower = FVector::Dist(CS[RightArm.Lower].GetLocation(), CS[RightArm.Hand].GetLocation());
	const float Reach = (Upper + Lower) * ArmsMaxReach;
	auto SlideToReach = [&](const FArmBones& Arm, const FVector& Target)
	{
		const float PosedReach = FVector::Dist(CS[Arm.Upper].GetLocation(), CS[Arm.Hand].GetLocation()) + 0.5f;
		const float Limit = FMath::Min(FMath::Max(Reach, PosedReach), Upper + Lower - 0.05f);
		const FVector Shoulder = ArmsLoc + ArmsRot.RotateVector(CS[Arm.Upper].GetLocation());
		const FVector ToHand = Target - Shoulder;
		if (ToHand.Size() > Limit)
		{
			ArmsLoc += ToHand.GetSafeNormal() * (ToHand.Size() - Limit);
		}
	};
	// The support hand keeps its hand-made place on the gun until a gun action (racking, reloads, checks) moves it;
	// then it blends to the timeline's target by how far the timeline has taken it away, so it never pops.
	UHoldoverGunAnimator* Anim = Animator.Get();
	const float Away = (Anim && Anim->MovesHands()) ? FMath::Clamp(Anim->GetHandAway(true), 0.f, 1.f) : 0.f;
	FVector LeftWrist = HandLWorld.GetLocation();
	FQuat LeftRot = HandLWorld.GetRotation();
	FTransform LeftDebug = HandLWorld;
	if (Away > 0.f)
	{
		FTransform LeftTarget = Anim->GetHandInCamera(true) * CamTM;
		LeftTarget.AddToTranslation(GunTM.GetRotation().RotateVector(Data->bIsPistol ? PistolLeftHandOffset : RifleLeftHandOffset));
		const FQuat TargetBasis = LeftTarget.GetRotation();
		const FQuat TimelineRot = TargetBasis * HoldoverAnim::HandBasis(LeftArm.LocalFingers, LeftArm.LocalPalm).Inverse();
		const FVector TimelineWrist = LeftTarget.GetLocation() - TargetBasis.GetAxisX() * PalmToWrist - TargetBasis.GetAxisZ() * PalmDepth;
		LeftWrist = FMath::Lerp(LeftWrist, TimelineWrist, Away);
		LeftRot = FQuat::Slerp(LeftRot, TimelineRot, Away).GetNormalized();
		LeftDebug = LeftTarget;
	}

	// Small hand life: the support hand's regrip and turn lag lift it off the gun (never into it), the firing hand
	// creeps a few millimetres down the grip in quick strings of shots.
	const float LifeDt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 1.f / 60.f;
	UpdateHandLife(Gun, CamTM, LifeDt);
	const float Regrip = RegripT >= 0.f ? FMath::Sin(PI * RegripT) * RegripStrength * (1.f - Away) : 0.f;
	// Leaving the gun or coming back to it, the support hand lifts off along its palm and opens its fingers first
	// (both peak half-way), so the wrapped fingers don't drag through the handguard.
	const float LiftOffK = (Away > 0.f && Away < 1.f) ? FMath::Sin(PI * Away) : 0.f;
	const float Lift = SupportRegripLift * Regrip + TurnLift * (1.f - Away) + SupportLiftOff * LiftOffK;
	if (Lift > 0.f)
	{
		LeftWrist -= LeftRot.RotateVector(LeftArm.LocalPalm).GetSafeNormal() * Lift;
	}
	if (GripCreep > 0.f)
	{
		FVector Down = HandRWorld.GetRotation().RotateVector(FVector::CrossProduct(RightArm.LocalFingers, RightArm.LocalPalm)).GetSafeNormal();
		if (FVector::DotProduct(Down, GunTM.GetRotation().GetUpVector()) > 0.f)
		{
			Down = -Down;
		}
		HandRWorld.AddToTranslation(Down * GripCreep);
	}

	SlideToReach(RightArm, HandRWorld.GetLocation());
	SlideToReach(LeftArm, LeftWrist);
	SlideToReach(RightArm, HandRWorld.GetLocation());
	ArmsMesh->SetWorldTransform(FTransform(ArmsRot, ArmsLoc));

	// The hand-made pose's elbows, for keeping the arms apart (component space: +X is the body's left).
	auto PosedElbow = [&CS](const FArmBones& Arm, bool bLeft, float& OutIn, float& OutOut)
	{
		const FVector Inward(bLeft ? -1.f : 1.f, 0.f, 0.f);
		OutIn = float(FVector::DotProduct(CS[Arm.Lower].GetLocation() - CS[Arm.Hand].GetLocation(), Inward));
		OutOut = float(FVector::DotProduct(CS[Arm.Lower].GetLocation() - CS[Arm.Upper].GetLocation(), -Inward));
	};
	bHaveSolveFrame = true;
	SolveFrame = ArmsView;
	ApartWeight = 1.f - Away;
	bHaveOtherArm = false;
	PosedElbow(RightArm, false, PosedInward, PosedOutward);

	bElbowFromHand = true;
	SolveArmTo(ArmsMesh, RightArm, HandRWorld.GetLocation(), HandRWorld.GetRotation(), false, HandRWorld);
	OtherArm[0] = LastSolved[0];
	OtherArm[1] = LastSolved[1];
	OtherArm[2] = LastSolved[2];
	bHaveOtherArm = true;
	PosedElbow(LeftArm, true, PosedInward, PosedOutward);
	const float SavedOutward = ElbowOutward;
	ElbowOutward = ArmsLeftElbowOutward;
	ElbowFromHandWeight = FMath::Lerp(1.f, TimelineElbowFromHand, Away);
	SolveArmTo(ArmsMesh, LeftArm, LeftWrist, LeftRot, true, LeftDebug);
	ElbowFromHandWeight = 1.f;
	ElbowOutward = SavedOutward;
	bElbowFromHand = false;
	bHaveSolveFrame = false;
	bHaveOtherArm = false;

	// Fingers: the hand-made grip, blended toward the timeline's finger pose as the hand leaves.
	if (Away > 0.f && bLeftHandCurlFromTimeline && LeftArm.Fingers.Num() == 15)
	{
		FQuat Held[15];
		for (int32 i = 0; i < 15; ++i)
		{
			const int32 Bone = LeftArm.Fingers[i];
			Held[i] = ArmsMesh->BoneSpaceTransforms.IsValidIndex(Bone) ? ArmsMesh->BoneSpaceTransforms[Bone].GetRotation() : FQuat::Identity;
		}
		CurlFingers(ArmsMesh, LeftArm, Anim->GetFingerWeights(true), true);
		for (int32 i = 0; i < 15; ++i)
		{
			const int32 Bone = LeftArm.Fingers[i];
			if (ArmsMesh->BoneSpaceTransforms.IsValidIndex(Bone))
			{
				FTransform& L = ArmsMesh->BoneSpaceTransforms[Bone];
				L.SetRotation(FQuat::Slerp(Held[i], L.GetRotation(), Away).GetNormalized());
			}
		}
	}
	// Trigger finger along the frame, firmer grip when aiming, support fingers opening in a regrip.
	if (RightArm.Fingers.Num() == 15)
	{
		const float Off = FMath::SmoothStep(0.f, 1.f, TriggerOff);
		if (Off > 0.f && Hold.IndexOff.Num() == 3)
		{
			for (int32 j = 0; j < 3; ++j)
			{
				const int32 Bone = RightArm.Fingers[3 + j];
				if (ArmsMesh->BoneSpaceTransforms.IsValidIndex(Bone))
				{
					FTransform& L = ArmsMesh->BoneSpaceTransforms[Bone];
					L.SetRotation(FQuat::Slerp(L.GetRotation(), Hold.IndexOff[j], Off).GetNormalized());
				}
			}
		}
		const FVector Axis = FingerCurlAxisRight.GetSafeNormal();
		if (Squeeze > 0.01f && AimSqueezeDegrees > 0.f && !Axis.IsNearlyZero())
		{
			for (int32 f = 2; f < 5; ++f)
			{
				for (int32 k = 0; k < 2; ++k)
				{
					const int32 Bone = RightArm.Fingers[f * 3 + k];
					if (ArmsMesh->BoneSpaceTransforms.IsValidIndex(Bone))
					{
						FTransform& L = ArmsMesh->BoneSpaceTransforms[Bone];
						const float Deg = AimSqueezeDegrees * Squeeze * (k == 0 ? 1.f : 0.5f);
						L.SetRotation(L.GetRotation() * FQuat(Axis, FMath::DegreesToRadians(Deg)));
					}
				}
			}
		}
	}
	const float Open = FMath::Max(SupportRegripOpen * Regrip, SupportLiftOffOpen * LiftOffK);
	if (Open > 0.f && LeftArm.Fingers.Num() == 15)
	{
		const TArray<FTransform>& RefPose = ArmsMesh->GetSkinnedAsset()->GetRefSkeleton().GetRefBonePose();
		for (int32 i = 0; i < 15; ++i)
		{
			const int32 Bone = LeftArm.Fingers[i];
			if (ArmsMesh->BoneSpaceTransforms.IsValidIndex(Bone) && RefPose.IsValidIndex(Bone))
			{
				FTransform& L = ArmsMesh->BoneSpaceTransforms[Bone];
				L.SetRotation(FQuat::Slerp(L.GetRotation(), RefPose[Bone].GetRotation(), i < 3 ? Open * 0.5f : Open).GetNormalized());
			}
		}
	}
	// Apply the new pose now. Only marking it dirty would leave it for the mesh's own tick, which ran earlier this
	// frame, so the arms would show last frame's pose while the gun shows this frame's: the hands trail the gun.
	ArmsMesh->RefreshBoneTransforms();
	if (HoldoverDebug::TestShots() > 0)
	{
		// What the renderer gets this frame (the refreshed bones) against where the wrists belong now.
		const float MissR = FVector::Dist(ArmsMesh->GetBoneLocation(ArmsMesh->GetBoneName(RightArm.Hand)), HandRWorld.GetLocation());
		const float MissL = FVector::Dist(ArmsMesh->GetBoneLocation(ArmsMesh->GetBoneName(LeftArm.Hand)), LeftWrist);
		MaxHandMiss = FMath::Max3(MaxHandMiss, MissR, MissL);

		// How much the arms move, seen from the eye.
		{
			static const TCHAR* Joints[6] = { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") };
			FVector Now[6];
			for (int32 j = 0; j < 6; ++j)
			{
				Now[j] = CamTM.InverseTransformPositionNoScale(ArmsMesh->GetBoneLocation(Joints[j]));
			}
			if (bHaveLastJoints)
			{
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const float Sh = FVector::Dist(Now[Side * 3], LastJoints[Side * 3]);
					const float El = FVector::Dist(Now[Side * 3 + 1], LastJoints[Side * 3 + 1]);
					const float Ha = FVector::Dist(Now[Side * 3 + 2], LastJoints[Side * 3 + 2]);
					ArmMotion.ShoulderPath[Side] += Sh;
					ArmMotion.ElbowPath[Side] += El;
					ArmMotion.HandPath[Side] += Ha;
					ArmMotion.ElbowJump[Side] = FMath::Max(ArmMotion.ElbowJump[Side], El);
				}
				ArmMotion.Time += GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
				++ArmMotion.Frames;
			}
			for (int32 j = 0; j < 6; ++j)
			{
				LastJoints[j] = Now[j];
			}
			bHaveLastJoints = true;
		}

		// How close the arms come to the eye: each limb as a rounded tube (radius = rough skin thickness).
		struct FLimb { const TCHAR* A; const TCHAR* B; float Radius; };
		static const FLimb Limbs[] = {
			{ TEXT("upperarm_l"), TEXT("lowerarm_l"), 5.5f }, { TEXT("lowerarm_l"), TEXT("hand_l"), 4.f }, { TEXT("hand_l"), TEXT("middle_01_l"), 3.f },
			{ TEXT("index_01_l"), TEXT("index_03_l"), 1.f }, { TEXT("middle_01_l"), TEXT("middle_03_l"), 1.f }, { TEXT("thumb_01_l"), TEXT("thumb_03_l"), 1.2f },
			{ TEXT("upperarm_r"), TEXT("lowerarm_r"), 5.5f }, { TEXT("lowerarm_r"), TEXT("hand_r"), 4.f }, { TEXT("hand_r"), TEXT("middle_01_r"), 3.f },
			{ TEXT("index_01_r"), TEXT("index_03_r"), 1.f }, { TEXT("middle_01_r"), TEXT("middle_03_r"), 1.f }, { TEXT("thumb_01_r"), TEXT("thumb_03_r"), 1.2f },
		};
		const FVector Eye = CamTM.GetLocation();
		for (const FLimb& L : Limbs)
		{
			if (ArmsMesh->GetBoneIndex(L.A) == INDEX_NONE || ArmsMesh->GetBoneIndex(L.B) == INDEX_NONE)
			{
				continue;
			}
			const FVector A = ArmsMesh->GetBoneLocation(L.A);
			const FVector B = ArmsMesh->GetBoneLocation(L.B);
			const float D = FMath::PointDistToSegment(Eye, A, B) - L.Radius;
			if (D < ClosestToEye)
			{
				ClosestToEye = D;
				ClosestToEyeBone = L.A;
			}
		}
	}
	return true;
}
