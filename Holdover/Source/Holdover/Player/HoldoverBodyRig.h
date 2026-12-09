#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HoldoverBodyRig.generated.h"

class UPoseableMeshComponent;
class USkeletalMeshComponent;
class UHoldoverGunAnimator;
class UCameraComponent;

/** Curl angles (degrees) for one finger's three joints. */
USTRUCT(BlueprintType)
struct FHoldoverFingerCurl
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fingers") float J1 = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fingers") float J2 = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fingers") float J3 = 10.f;

	FHoldoverFingerCurl() = default;
	FHoldoverFingerCurl(float A, float B, float C) : J1(A), J2(B), J3(C) {}
};

/**
 * A separate skinned mesh that copies another poseable mesh bone by bone: each bone with the same name makes the same
 * move from its reference pose (component space). Used for the clothed body (tools/body/), which is skinned to Manny's
 * skeleton like the realistic arms. Bone scale is not copied, so bones the source shrinks to hide them don't crush the skin.
 */
struct FHoldoverFollowSkin
{
	TWeakObjectPtr<UPoseableMeshComponent> Skin;
	TWeakObjectPtr<UPoseableMeshComponent> Source;
	const class USkinnedAsset* CachedFor = nullptr;
	const class USkinnedAsset* CachedSource = nullptr;
	bool bReady = false;
	TArray<int32> ToSource;            // per skin bone: the source bone with the same name, or INDEX_NONE
	TArray<int32> Parents;
	TArray<int32> SourceParents;
	TArray<FTransform> RefLocal;
	TArray<FTransform> RefCS;
	TArray<FTransform> SourceRefCSInv;

	/** (Re)build the bone map when either mesh asset changed. Returns whether the skin can follow. */
	bool Cache(const TCHAR* Label);
	/** Pose the skin from the source's current bones. */
	void Update();
};

/** A whole-hand finger pose: thumb, index, middle, ring, pinky. */
USTRUCT(BlueprintType)
struct FHoldoverHandPose
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fingers")
	TArray<FHoldoverFingerCurl> Fingers;

	/** Which fingers this pose sets (others are left to the other poses). Bit 0 = thumb ... bit 4 = pinky. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fingers")
	int32 FingerMask = 0x1F;
};

/**
 * Poses the player's full body every frame: copies the locomotion pose from the (hidden)
 * animated body, then bends both arms with two-bone IK so the hands land on the gun's
 * hand targets, curls the fingers, and hides the head from the player's own eyes.
 * Works on two copies: the one you see (First Person rendering) and the one that casts
 * the shadow (with a head).
 */
UCLASS(ClassGroup = (Holdover), meta = (BlueprintSpawnableComponent))
class HOLDOVER_API UHoldoverBodyRig : public UActorComponent
{
	GENERATED_BODY()

public:
	UHoldoverBodyRig();

	void Setup(USkeletalMeshComponent* InDriver, UPoseableMeshComponent* InVisible, UPoseableMeshComponent* InShadow,
		UHoldoverGunAnimator* InAnimator, UCameraComponent* InCamera);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * First-person arms ("viewmodel"): InArmsDriver plays a ready-made idle hold animation (hidden),
	 * InArms is the copy you see. Each frame the arms are moved as one piece so their grip bone sits on
	 * the gun's GripHand socket; the left hand can be bent onto the gun with IK.
	 */
	void SetupArms(USkeletalMeshComponent* InArmsDriver, UPoseableMeshComponent* InArms);

	/**
	 * Realistic arms: InSkin is a separate mesh skinned in Manny's reference pose (bones matched by name). Every frame each
	 * matched bone gets the same move from the reference pose as the first-person arms' bone, so grips are unchanged.
	 */
	void SetupArmsSkin(UPoseableMeshComponent* InSkin);
	bool HasArmsSkin() const { return bSkinReady; }

	/**
	 * Clothed body (T-shirt, trousers, boots): InUpper follows the first-person arms mesh (its chest and shoulders),
	 * InLower follows the walking body (hips and legs). Either may be null. When a piece is ready the character stops
	 * drawing the mannequin part it replaces.
	 */
	void SetupBodySkins(UPoseableMeshComponent* InUpper, UPoseableMeshComponent* InLower);
	bool HasUpperBodySkin() const { return UpperSkin.bReady; }
	bool HasLowerBodySkin() const { return LowerSkin.bReady; }

	/** Bones (and everything below them) not drawn on the mannequin arms while the realistic skin is shown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	TArray<FName> SkinHidesArmsBones = { TEXT("upperarm_l"), TEXT("upperarm_r") };

	/** Arms follow the gun (false = arms keep the locomotion pose, e.g. no gun in hand). Used on the shadow body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	bool bArmsOnGun = true;

	/** Hide the arms of the full body you see (the first-person arms replace them). The shadow body keeps its arms. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bHideBodyArms = true;

	/** Bones scaled to nothing on the full body you see when Hide Body Arms is on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	TArray<FName> BodyArmBones = { TEXT("spine_01") };

	/** Bones scaled to nothing on the first-person arms (head, legs). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	TArray<FName> ArmsHiddenBones = { TEXT("head"), TEXT("thigh_l"), TEXT("thigh_r") };

	/** Bone (or socket) on the arms that is placed on the gun's grip. weapon_r is where the idle animations hold the gun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FName ArmsGripBone = TEXT("hand_r");

	/** Where the idle animation holds the gun (its weapon_r bone) relative to the grip bone, pistol. Measured from MF_Pistol_Idle_ADS. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FTransform PistolWeaponInHand = FTransform(FRotator(-5.781f, 176.373f, 3.239f), FVector(-7.312f, 3.645f, -1.429f));

	/** Same for the rifle, measured from MF_Rifle_Idle_ADS. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FTransform RifleWeaponInHand = FTransform(FRotator(-8.935f, 171.404f, 14.858f), FVector(-7.218f, 3.418f, -0.947f));

	/** Fine adjustment of the grip, in the gun's frame (X along the barrel, Z up), pistol. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FTransform PistolArmsGripOffset = FTransform(FQuat::Identity, FVector(-1.f, 0.f, -1.f));

	/** Fine adjustment of the grip, in the gun's frame, rifle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FTransform RifleArmsGripOffset = FTransform::Identity;

	/**
	 * Where the arms' head bone sits relative to the eyes (cm, X forward, Y right, Z up). The arms' shoulders hang
	 * from here and both hands are bent onto the gun; if the gun is out of reach the arms slide forward just enough.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FVector PistolArmsHeadInCamera = FVector(-14.f, 0.f, -18.f);

	/** Same for the rifle (lower: the cheek rests on the stock, the shoulders sit well below the eye). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FVector RifleArmsHeadInCamera = FVector(-16.f, 4.f, -22.f);

	/** Place the arms so the animation's hand sits exactly on the grip (keeps the animation's arm shape) instead of hanging them from the anchor above. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bPistolArmsFollowGrip = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bRifleArmsFollowGrip = false;

	/** Sideways pull of the support elbow on the first-person arms (0 = straight down). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	float ArmsLeftElbowOutward = 0.1f;

	/** How much the first-person arms' body tilts with the view up and down (0 = stays upright like a real torso, 1 = tilts fully). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "1"))
	float ArmsBodyPitchFollow = 0.f;

	/** Looking down, the arms (from the shoulders out) turn down with the view about the eyes, while the torso stays
	 *  upright (1 = fully: the hands and gun look exactly as they do looking straight ahead). Without it the gun, which
	 *  stays in front of the eyes, was pulled into the chest and the arms crossed and went into each other. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "1"))
	float ArmsDownPitchFollow = 1.f;

	/** While holding the gun, keep the two arms apart: an elbow may not swing in past its hand much further than the
	 *  hand-made pose has it, nor out much further, and the left arm keeps clear of the right. Fixes the arms crossing
	 *  under the view at the ready (pistols). Fades out while a gun action moves the support hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bKeepArmsApart = true;
	/** How far (cm) an elbow may go further in past its hand than in the hand-made pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "20"))
	float ElbowInwardMargin = 4.f;
	/** How far (cm) an elbow may go further out from its shoulder than in the hand-made pose before it starts to cost. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "30"))
	float ElbowOutwardMargin = 3.f;
	/** Least distance (cm) between the two upper arm bones (X) and the two forearm bones (Y) of the first-person arms. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FVector2D ArmsApartClearance = FVector2D(10.5f, 8.5f);
	/** Cost of lifting an elbow above the shoulder-hand line while holding (it was 40, too weak to stop a support
	 *  elbow rising across the chest at the ready). Gun actions keep 40. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0"))
	float ElbowRaiseCost = 1500.f;

	/** Arms reach at most this fraction of their full length (1 = arm locked straight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0.8", ClampMax = "1"))
	float ArmsMaxReach = 0.97f;

	/** Bend the left arm onto the gun's support-hand target with IK (pistol / rifle). Always on during gun actions.
	 *  When off, the left hand keeps the place on the gun the idle animation gives it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bPistolLeftHandIK = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bRifleLeftHandIK = true;

	/** Rifle without left-hand IK: slide the animation's support hand along the barrel to this gun's SupportHand socket. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bLeftHandSlideToSupport = true;

	/** Also curl the left fingers from the gun timelines when the left hand IK is on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bLeftHandCurlFromTimeline = true;

	/** Turn the left hand's palm the other way when bending it onto a hand target (fixes a palm facing away from the gun). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bFlipLeftPalm = false;

	/** Nudge of the support hand from the gun's hand target, in the gun's frame (X along the barrel, Z up), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FVector PistolLeftHandOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	FVector RifleLeftHandOffset = FVector::ZeroVector;

	/** While the support hand is off its hand-made place for a gun action (racking, reloads), how much its elbow
	 *  follows the hand so the wrist stays straight (1), versus pointing down and outward (0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "1"))
	float TimelineElbowFromHand = 1.f;

	/** Swing each elbow around its circle (shoulder and hand stay put) to the place nearest the posed one that keeps
	 *  the wrist inside a real hand's range, and never lift it above the shoulder line toward the face. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bKeepWristsNatural = true;

	/** Most the wrist bends up or down (degrees) before the elbow swings to help. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "90"))
	float WristBendLimit = 35.f;

	/** Most the wrist bends sideways (degrees) before the elbow swings to help. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "90"))
	float WristSideLimit = 22.f;

	/** While picking where the elbow goes, keep the skin of the upper arm and forearm at least this far (cm) from the
	 *  eyes, so the arm never swings up in front of the face or gets cut open by the view. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "30"))
	float ArmEyeClearance = 9.f;
	/** Rough skin thickness around the upper arm and forearm bones (cm), for ArmEyeClearance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "10"))
	FVector2D ArmEyeRadius = FVector2D(5.5f, 4.f);

	/** How far (cm) the support hand lifts off along its palm half-way through leaving or returning to the gun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "10"))
	float SupportLiftOff = 4.f;
	/** How far the support hand's fingers open (0..1 toward flat) half-way through leaving or returning to the gun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "1"))
	float SupportLiftOffOpen = 0.8f;

	/** Keep the elbows steady: they ease to where the solver wants them instead of jumping there each frame, and
	 *  prefer staying where they were over a slightly better place across the circle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bSteadyElbows = true;
	/** How quickly a steady elbow follows (seconds to get about two thirds of the way). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "1"))
	float ElbowSmoothTime = 0.09f;
	/** Cost per degree squared of swinging the elbow away from last frame's place (stops it flipping between two
	 *  nearly equal choices). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "1"))
	float ElbowStickiness = 0.006f;
	/** Share of the plain down-and-out elbow direction mixed into the hand-made one, only when an arm is held nearly
	 *  straight (the pistol's push-out): then the hand-made direction says almost nothing about which way the elbow
	 *  points, and on its own it made the elbows whip around with every small move of the gun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "1"))
	float ElbowHintBias = 0.3f;

	/** Bone hidden on the body you see (hides the head and everything above it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	FName HiddenBone = TEXT("neck_01");

	/** Wrist sits this far behind the palm centre along the fingers (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	float PalmToWrist = 4.5f;

	/** ...and this far behind the palm surface (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	float PalmDepth = 1.5f;

	/** Elbows point down and slightly outward: sideways weight of the elbow hint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	float ElbowOutward = 0.45f;

	/** Axis in each finger bone's own space that curls the finger (flip the sign if fingers bend backward). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	FVector FingerCurlAxisRight = FVector(0.f, 0.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	FVector FingerCurlAxisLeft = FVector(0.f, 0.f, -1.f);

	/**
	 * Hold the gun with the hand-made poses in Data/HoldPoses (both hands and fingers posed in Blender around each
	 * gun model). The hands are locked to the gun; the elbows bend to reach it. Off = the old idle animation plus IK.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms")
	bool bUseHoldPoses = true;

	/** Chance (0..1) that after a gun action the hands settle into one of the gun's other holds
	 *  (Data/HoldPoses/<GunId>_Alt*.json) instead of the main one. It stays until the next action. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0", ClampMax = "1"))
	float AltHoldChance = 0.1f;

	/** Seconds the hands take to move into a new hold when no action carried them there (a visible regrip). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms", meta = (ClampMin = "0.05", ClampMax = "2"))
	float HoldRegripTime = 0.45f;

	/** Small hand life (all bounded so a hand never goes into the gun or toward the eye). */
	/** How far (cm) the support hand lifts off the gun at the middle of a regrip, and how far its fingers open (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "1.5"))
	float SupportRegripLift = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "0.5"))
	float SupportRegripOpen = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0.3", ClampMax = "2"))
	float SupportRegripTime = 0.9f;
	/** Chance that the support hand regrips after a gun action it stayed on the gun for. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "1"))
	float RegripAfterActionChance = 0.5f;
	/** Trigger finger laid along the frame (hand-fitted per gun) during gun actions; how fast it moves off and back (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life")
	bool bTriggerFingerOffDuringActions = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "1", ClampMax = "30"))
	float TriggerOffSpeed = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "1", ClampMax = "30"))
	float TriggerOnSpeed = 10.f;
	/** Seconds the trigger finger rests on the frame during an idle shift. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0.3", ClampMax = "5"))
	float TriggerShiftTime = 1.6f;
	/** Extra curl (deg) of the firing hand's lower three fingers when aiming (a firmer grip). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "3"))
	float AimSqueezeDegrees = 1.5f;
	/** The firing hand slowly creeps down the grip in quick strings of shots, then regrips after a pause (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "0.2"))
	float GripCreepPerShot = 0.07f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "0.6"))
	float GripCreepMax = 0.4f;
	/** Fast turns loosen the support hand a little (cm at most), so it seems to lag the gun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0", ClampMax = "0.8"))
	float TurnLiftMax = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arms|Life", meta = (ClampMin = "0"))
	float TurnLiftPerDegPerSec = 0.0025f;

	/** Idle moves called by the character: the support hand loosens and takes the gun again; the trigger finger
	 *  rests on the frame for a moment. */
	void StartSupportRegrip(float Strength);
	void StartTriggerShift();
	/** How far into aiming the player is (0..1), for the firmer grip. */
	void SetAimAlpha(float A) { AimAlphaNow = A; }
	/** A shot broke (for the grip creeping in quick strings). */
	void NotifyShot();

	/** Test shots: the largest gap (cm) between where a wrist is drawn and where it should be on the gun since the
	 *  last reset, both hands. Near zero means the drawn hands keep up with the gun. */
	float MaxHandMiss = 0.f;

	/** Test shots: the nearest any part of the first-person arms came to the eye since the last reset (cm from the
	 *  eye to the skin, roughly; below about 1 the arm is cut open or fills the view), and which bone it was. */
	float ClosestToEye = 1.e6f;
	FName ClosestToEyeBone;

	/** Test shots: how much the first-person arms moved, measured in the eye's frame since the last reset.
	 *  Path = total distance travelled (cm), Jump = the largest move in one frame (cm). Index 0 right, 1 left. */
	struct FArmMotion
	{
		float HandPath[2] = { 0.f, 0.f };
		float ElbowPath[2] = { 0.f, 0.f };
		float ShoulderPath[2] = { 0.f, 0.f };
		float ElbowJump[2] = { 0.f, 0.f };
		float Time = 0.f;
		int32 Frames = 0;
	};
	FArmMotion ArmMotion;
	void ResetArmMotion() { ArmMotion = FArmMotion(); bHaveLastJoints = false; }

	/** Eye relief (cm, eye to rear sight) of the hold pose for this gun, or 0 when there is no hold pose. */
	float GetHoldEyeRelief(const class UHoldoverGunData* Data);

	/** Named finger poses used by the gun timelines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	TMap<FName, FHoldoverHandPose> HandPoses;

private:
	struct FArmBones
	{
		int32 Upper = INDEX_NONE;
		int32 Lower = INDEX_NONE;
		int32 Hand = INDEX_NONE;
		TArray<int32> Fingers; // 15 entries: thumb, index, middle, ring, pinky x 3 joints
		FVector LocalFingers = FVector::ForwardVector; // hand bone space
		FVector LocalPalm = FVector::UpVector;          // hand bone space, out of the palm
		bool bValid = false;
	};

	/** A hold pose from Data/HoldPoses, turned into the arms mesh's bone transforms. */
	struct FHoldPose
	{
		bool bValid = false;
		TArray<FTransform> Local;   // parent-relative, one per bone of the arms mesh
		FTransform HandRInGun;      // hand_r relative to the gun mesh
		FTransform HandLInGun;      // hand_l relative to the gun mesh
		FVector Eye = FVector::ZeroVector; // the eye, in the mesh's component space (cm)
		float EyeRelief = 0.f;
		TArray<FQuat> IndexOff;     // index_01..03_r parent-relative rotations with the finger off the trigger (may be empty)
	};

	void CacheBones();
	void LoadHoldPoses();
	bool LoadHoldPose(const FString& Name, FHoldPose& Out, bool bWarnIfMissing = true) const;
	/** The gun's own hold pose (Data/HoldPoses/<GunId>.json) if it has one, else the shared Pistol or Rifle pose. */
	const FHoldPose& FindHold(const class UHoldoverGunData* Data);
	const FHoldPose& FindHoldConst(const class UHoldoverGunData* Data) const;
	bool UpdateArmsFromHold(UPoseableMeshComponent* ArmsMesh, const class AHoldoverGun* Gun, const class UHoldoverGunData* Data,
		const FTransform& CamTM);
	void PoseCopy(UPoseableMeshComponent* Mesh, bool bHideHead);
	void SolveArm(UPoseableMeshComponent* Mesh, const FArmBones& Arm, const FTransform& TargetWorld, bool bLeft);
	/** Two-bone IK putting the hand bone at Wrist with rotation HandRot (world). */
	void SolveArmTo(UPoseableMeshComponent* Mesh, const FArmBones& Arm, const FVector& Wrist, const FQuat& HandRot, bool bLeft,
		const FTransform& DebugTarget);
	void CurlFingers(UPoseableMeshComponent* Mesh, const FArmBones& Arm, const TMap<FName, float>& Weights, bool bLeft);
	void ComputeComponentSpace(UPoseableMeshComponent* Mesh, TArray<FTransform>& Out) const;
	void InitDefaultPoses();
	void UpdateArms(const FTransform& CamTM);
	void ScaleBonesToNothing(UPoseableMeshComponent* Mesh, const TArray<FName>& Bones) const;

	struct FElbowMemory
	{
		FVector N = FVector::ZeroVector; // elbow direction off the shoulder-hand line, in the mesh's component space
		double Time = -1.0;
	};
	TMap<uint64, FElbowMemory> ElbowMemory; // per mesh and side
	FVector LastJoints[6]; // test shots: shoulder, elbow, hand (right, then left) in the eye's frame
	bool bHaveLastJoints = false;

	bool bElbowFromHand = false; // set while solving the first-person arms
	// Set while solving the first-person arms in a hold (see bKeepArmsApart, ArmsDownPitchFollow).
	bool bHaveSolveFrame = false;
	FQuat SolveFrame = FQuat::Identity;  // world: forward, right, up of the (leaned) arms
	float ApartWeight = 0.f;             // 0..1, how much the keep-apart rules count
	float PosedInward = 0.f;             // cm, the hand-made pose's elbow in past its hand
	float PosedOutward = 0.f;            // cm, the hand-made pose's elbow out from its shoulder
	bool bHaveOtherArm = false;
	FVector OtherArm[3];                 // the arm solved first: shoulder, elbow, wrist (world)
	FVector LastSolved[3];               // the arm just solved: shoulder, elbow, wrist (world)
	float ElbowFromHandWeight = 1.f; // with bElbowFromHand: 1 = elbow fully from the hand, 0 = the down-and-out hint
	TWeakObjectPtr<USkeletalMeshComponent> ArmsDriver;
	TWeakObjectPtr<UPoseableMeshComponent> Arms;

	// Realistic arms skin (SetupArmsSkin)
	TWeakObjectPtr<UPoseableMeshComponent> ArmsSkin;
	const class USkinnedAsset* SkinCachedFor = nullptr;
	const class USkinnedAsset* SkinCachedArms = nullptr;
	bool bSkinReady = false;
	TArray<int32> SkinToArms;      // per skin bone: the arms bone with the same name, or INDEX_NONE
	TArray<int32> SkinParents;
	TArray<int32> ArmsRefParents;
	TArray<FTransform> SkinRefLocal;
	TArray<FTransform> SkinRefCS;
	TArray<FTransform> ArmsRefCSInv; // inverse reference component-space transform per arms bone
	FTransform SkinAlign;           // skin component space -> arms component space (identity when the export is right)
	bool CacheArmsSkin();
	void UpdateArmsSkin();

	// Clothed body (SetupBodySkins)
	FHoldoverFollowSkin UpperSkin;
	FHoldoverFollowSkin LowerSkin;
	void UpdateBodySkins();
	TWeakObjectPtr<USkeletalMeshComponent> Driver;
	TWeakObjectPtr<UPoseableMeshComponent> Visible;
	TWeakObjectPtr<UPoseableMeshComponent> Shadow;
	TWeakObjectPtr<UHoldoverGunAnimator> Animator;
	TWeakObjectPtr<UCameraComponent> Camera;

	FArmBones LeftArm;
	FArmBones RightArm;
	int32 HiddenIndex = INDEX_NONE;
	const void* CachedFor = nullptr;
	TArray<int32> Parents;
	FHoldPose PistolHold;
	FHoldPose RifleHold;
	TMap<FName, FHoldPose> GunHolds; // per gun, loaded on first use (an invalid entry means the gun has none)
	TMap<FName, TArray<FHoldPose>> GunAltHolds; // per gun, its other holds (may be empty)
	/** Which hold the hands are in or moving to: -1 = the main hold, else an index into the gun's other holds. */
	int32 HoldFrom = -1;
	int32 HoldTo = -1;
	float HoldBlend = 1.f;       // 0 = HoldFrom, 1 = HoldTo
	FName HoldForGun;
	FName LastHoldAction;
	bool bHoldWasBusy = false;
	FHoldPose BlendedHold;
	const FHoldPose& HoldByIndex(const class UHoldoverGunData* Data, int32 Index) const;
	/** The hold to draw this frame: picks a new hold when a gun action starts, and blends into it. */
	const FHoldPose& UpdateActiveHold(const class UHoldoverGunData* Data);
	const void* HoldCachedFor = nullptr;

	/** Small hand life state (see the Arms|Life settings). */
	void UpdateHandLife(const class AHoldoverGun* Gun, const FTransform& CamTM, float Dt);
	float AimAlphaNow = 0.f;
	float RegripT = -1.f;          // 0..1 through a support regrip, < 0 = none
	float RegripStrength = 1.f;
	float PendingRegripIn = -1.f;  // seconds until a regrip after an action, < 0 = none
	float TriggerShiftLeft = 0.f;  // seconds left of an idle trigger-finger shift
	float TriggerOff = 0.f;        // 0 = on the trigger, 1 = along the frame
	float Squeeze = 0.f;
	float GripCreep = 0.f;         // cm down the grip
	int32 QuickShots = 0;
	float SinceShot = 100.f;
	float TurnLift = 0.f;
	float LastViewYaw = 0.f;
	bool bLifeHasYaw = false;
	FName LifeLastAction;
	bool bLifeWasBusy = false;
	float MaxAwayInAction = 0.f;
};
