#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Core/HoldoverTypes.h"
#include "Weapons/HoldoverAttachmentCatalog.h"
#include "HoldoverCharacter.generated.h"

struct FHoldoverPlayTest;

class UCameraComponent;
class UPoseableMeshComponent;
class USceneComponent;
class UInputMappingContext;
class UHoldoverInputSet;
class UHoldoverGunAnimator;
class UHoldoverBodyRig;
class UHoldoverGunData;
class AHoldoverGun;
class UAnimInstance;
class USkeletalMesh;
class USkeletalMeshComponent;
class UAnimSequence;
struct FInputActionValue;

/**
 * The player: seen through their own eyes, full body, holding one gun with both hands.
 * Every gun operation is its own input (full manual controls). See docs/CONTROLS.md.
 */
UCLASS(Config = Game)
class HOLDOVER_API AHoldoverCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AHoldoverCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

	AHoldoverGun* GetGun() const { return Gun; }

	/** Gun data of a slot (loads it if needed), for the gunsmith page. Null past the last slot. */
	UHoldoverGunData* GetGunDataForSlot(int32 Slot);

	/** The gun of a slot if it has been taken out already (null before). */
	AHoldoverGun* GetGunInSlot(int32 Slot) const { return Guns.IsValidIndex(Slot) ? Guns[Slot].Get() : nullptr; }

	/** Number of gun slots. */
	int32 GetNumGunSlots() const;

	/**
	 * Fits an optic, suppressor and ammo to a gun and saves the choice. A new ammo choice refills that gun's
	 * magazines with it (the gun is reloaded with an empty chamber, as after Reset range).
	 */
	void SetGunLoadout(int32 Slot, const FHoldoverGunLoadout& Loadout);

	/** Switches to the gun in the given slot (0 = M9, 1 = AK, 2 = 1911, 3 = FAL, 4 = AR). */
	void SelectGun(int32 Slot);

	/** Refills the pouches, puts a full mag in the gun with an empty chamber, clears the range. */
	void ResetLoadout();

	/** Takes the player's settings (field of view, mouse, sway, keys, control mode) from UHoldoverUserSettings. */
	void ApplyUserSettings();

	/** Lets go of every held input (trigger, aim, rack, checks), e.g. when the menu opens. */
	void ReleaseHeldInputs();

	// ---------- Eye view ----------

	/** Horizontal field of view, degrees. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Eye View", meta = (ClampMin = "60", ClampMax = "120"))
	float FieldOfView = 90.f;

	/** Eye height above the floor, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye View")
	float EyeHeight = 165.f;

	/** Eyes sit this far in front of the body's centre line, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye View")
	float EyeForward = 12.f;

	/** First Person rendering scale for the hands and gun: draws them this much nearer the eye (the picture is the
	 *  same) so they never poke into walls. Below 1 it also pushes them into the near clipping distance, which cut
	 *  the arms and gun open when they came close to the face, so it is off (1) on the open range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye View", meta = (ClampMin = "0.1", ClampMax = "1"))
	float FirstPersonScale = 1.f;

	/** Up-down head motion while walking, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye View")
	float WalkBobHeight = 0.35f;

	/** Mouse sensitivity multiplier. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Eye View", meta = (ClampMin = "0.05", ClampMax = "5"))
	float MouseSensitivity = 0.5f;

	// ---------- Gun weight: the gun trails a little behind where you look and move ----------

	/** Overall strength of the gun lag (0 = gun locked to the view, 1 = default, 2 = heavy). Meant for the settings menu. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Gun Sway", meta = (ClampMin = "0", ClampMax = "2"))
	float SwayStrength = 1.f;

	/** How hard the arms pull the gun back onto the look direction. Lower = more lag. Divided by the gun's Sway Weight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway", meta = (ClampMin = "50", ClampMax = "5000"))
	float SwayStiffness = 600.f;

	/** 1 = the gun settles without overshooting; lower = it swings past and back a little. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway", meta = (ClampMin = "0.2", ClampMax = "2"))
	float SwayDampingRatio = 0.75f;

	/** Largest angle the gun can trail behind the view, degrees (reached gently, never a hard stop). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway", meta = (ClampMin = "0", ClampMax = "20"))
	float SwayMaxDegrees = 6.f;

	/** The gun cants this much (degrees of roll per degree of sideways lag) when you turn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway")
	float SwayRollPerYaw = 0.35f;

	/** The gun turns about a point this far behind the shooting hand (the wrist and forearm), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway")
	float SwayPivotBehindGrip = 12.f;

	/** Lag while aiming, as a fraction of the lag at ready (arms locked out, gun braced). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway", meta = (ClampMin = "0", ClampMax = "1"))
	float SwayWhileAiming = 0.6f;

	/** During thumb actions done while aiming (safety, slide release), how much less the gun moves (0 = the full
	 *  timeline move, 1 = none), so the sights stay at the eye. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float AimKeepGunDamping = 0.7f;

	/** While the hand works the slide or bolt (R held or a rack under way), the gun is lifted if needed so the action
	 *  stays at most this many degrees below the middle of the view, and the gun and both hands stay in sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun|Racking", meta = (ClampMin = "5", ClampMax = "40"))
	float RackKeepInViewDegrees = 10.f;

	/** While racking, the gun is also pushed out if needed so the slide or bolt stays at least this far (cm) in front
	 *  of the eye, and the hand working it does not fill the view (the AR's handle sits right under the eye). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun|Racking", meta = (ClampMin = "10", ClampMax = "70"))
	float RackKeepMinDistance = 40.f;

	/** The same two limits for rifles. A shouldered rifle lifted to pistol height filled the middle of the view with the
	 *  receiver and the arm over it (play test round 4, AR), so rifles stay lower and go further out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun|Racking", meta = (ClampMin = "5", ClampMax = "40"))
	float RackKeepInViewDegreesRifle = 16.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun|Racking", meta = (ClampMin = "10", ClampMax = "80"))
	float RackKeepMinDistanceRifle = 52.f;

	/** How quickly the gun rises into view for a rack, and settles back afterwards (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun|Racking", meta = (ClampMin = "0.5", ClampMax = "30"))
	float RackKeepInViewSpeed = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun|Racking", meta = (ClampMin = "0.5", ClampMax = "30"))
	float RackKeepInViewReturnSpeed = 4.f;

	/** Starting, stopping and strafing shift the gun: cm/s of hand speed per cm/s of body speed change. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway")
	float MoveInertia = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway", meta = (ClampMin = "10", ClampMax = "2000"))
	float MoveSwayStiffness = 140.f;

	/** Largest shift from moving, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun Sway", meta = (ClampMin = "0", ClampMax = "10"))
	float MoveSwayMaxCm = 2.5f;

	// ---------- Life: small motions that make the hold look alive ----------

	/** Breathing: the gun rises and falls a little with each breath (cm, degrees, breaths per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "1"))
	float BreathHeight = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "2"))
	float BreathPitch = 0.18f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0.05", ClampMax = "1"))
	float BreathRate = 0.23f;

	/** Tired arms: after this many seconds aiming a rifle, its sway grows, up to (1 + TiredSwayGain) after TiredRampSeconds more. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "120"))
	float TiredAfterSeconds = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "1", ClampMax = "300"))
	float TiredRampSeconds = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "3"))
	float TiredSwayGain = 0.6f;

	/** Shake right after a quick gun action (degrees at its start; fades over TremorFade seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "1"))
	float TremorDegrees = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0.1", ClampMax = "5"))
	float TremorFade = 0.9f;

	/** Walking: the gun bobs and rolls a little with each step (cm, degrees); the view itself stays steady. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "2"))
	float GunStepBob = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "5"))
	float GunStepRoll = 0.7f;

	/** Standing still without aiming or shooting: a small fidget every FidgetMin..FidgetMax seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "2", ClampMax = "120"))
	float FidgetMin = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "2", ClampMax = "120"))
	float FidgetMax = 20.f;

	/** After this long without doing anything the gun is lowered and the grip relaxes; any input brings it back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "5", ClampMax = "600"))
	float RelaxAfterSeconds = 30.f;
	/** How far the relaxed gun sinks (cm) and dips its muzzle (degrees): pistol, rifle. Checked as the "Relax" timeline. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life")
	FVector2D RelaxDrop = FVector2D(3.5f, 5.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life")
	FVector2D RelaxPitch = FVector2D(9.f, 12.f);

	/** Shooter style, picked once per session: how much the gun may be canted (deg) and carried higher/lower (cm) at ready. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "5"))
	float StyleCantRange = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Life", meta = (ClampMin = "0", ClampMax = "3"))
	float StyleHeightRange = 0.6f;

	// ---------- Movement ----------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float WalkSpeed = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float JogSpeed = 380.f;

	/** Moving while aiming is slower. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float AimWalkSpeed = 90.f;

	// ---------- Body (optional: the Manny mannequin from the Third Person content pack) ----------

	UPROPERTY(Config, EditAnywhere, Category = "Body")
	TSoftObjectPtr<USkeletalMesh> BodyMesh;

	UPROPERTY(Config, EditAnywhere, Category = "Body")
	TSoftClassPtr<UAnimInstance> BodyAnimClass;

	/** Realistic skin for the first-person arms and hands (fitted to Manny's skeleton, tools/hands/). Missing = mannequin arms. */
	UPROPERTY(EditAnywhere, Category = "Body")
	TSoftObjectPtr<USkeletalMesh> ArmsSkinMesh;

	/** Show the realistic arms and hands instead of the mannequin's (same grips: the skin follows the mannequin bone by bone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	bool bRealisticArms = true;

	/** First-person arms: idle hold animation looped while holding a pistol (Manny skeleton). */
	UPROPERTY(Config, EditAnywhere, Category = "Body")
	TSoftObjectPtr<UAnimSequence> PistolArmsIdle;

	/** First-person arms: idle hold animation looped while holding a rifle (Manny skeleton). */
	UPROPERTY(Config, EditAnywhere, Category = "Body")
	TSoftObjectPtr<UAnimSequence> RifleArmsIdle;

	/**
	 * Hold the gun at the distance the first-person arms' animation holds it (closer to the eyes than the gun data's
	 * ready offset and eye relief), so the arms keep their natural bent shape. Off = use the gun data's values.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	bool bHoldAtArmsDistance = true;

	/** Shooting-hand grip point at the ready, relative to the eyes (cm, X forward, Y right, Z up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	FVector PistolReadyGrip = FVector(32.f, 6.f, -18.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	FVector RifleReadyGrip = FVector(24.f, 10.f, -24.f);

	/** How far ahead of the eyes the shooting hand is when aiming (cm); the sights still line up with the eye. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	float PistolAimGripForward = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body")
	float RifleAimGripForward = 22.f;

	// ---------- Guns ----------

	/** Gun data per slot. An empty slot uses the built-in preset (slot 0 M9-style pistol, slot 1 AK-style rifle). */
	UPROPERTY(Config, EditAnywhere, Category = "Guns")
	TArray<TSoftObjectPtr<UHoldoverGunData>> GunSlots;

	/** Pick-up reach, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guns")
	float ReachDistance = 220.f;

	/** Pick-up (F): how far off the look line a mag or round can be and still be the one you mean, cm close up... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guns")
	float PickupRadius = 12.f;

	/** ...and as an angle further out, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guns")
	float PickupConeDeg = 8.f;

protected:
	virtual void BeginPlay() override;

private:
	/** The loose mag or live round F would pick up right now, or null. */
	class AHoldoverLoosePiece* FindPickup() const;

	// Input handlers
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnJogStart();
	void OnJogEnd();
	void OnTriggerPressed();
	void OnTriggerReleased();
	void OnAimPressed();
	void OnAimReleased();
	void OnRackPressed();
	void OnRackReleased();
	void OnSlideStop();
	void OnMagDrop();
	void OnMagStow();
	void OnMagInsert();
	void OnMagCheckPressed();
	void OnMagCheckReleased();
	void OnPressCheckPressed();
	void OnPressCheckReleased();
	void OnSafety();
	void OnInteract();
	void OnSelectPistol();
	void OnSelectRifle();
	void OnSelect1911();
	void OnSelectFAL();
	void OnSelectAR();
	void OnSelectM16();
	void OnResetRange();
	void OnMenu();

	// Assisted mode: one key reloads. The steps (old mag out, new mag in, slide dropped) run one after the other.
	void OnAssistedReload();
	void RunAssistQueue();
	TArray<FName> AssistQueue;
	TWeakObjectPtr<AHoldoverGun> AssistGun;

	/** Rebuilds the key layout when the bindings or the control mode changed. */
	void RefreshInputContexts(bool bForce);
	int32 AppliedBindingsRevision = -1;
	bool bAppliedAssisted = false;
	/** Share of the mouse speed kept while aiming, and invert, from the settings menu. */
	float AimLookScale = 1.f;
	bool bInvertLookY = false;

	// Gun and animation glue
	void SpawnGun(int32 Slot);
	void LoadGun(AHoldoverGun* InGun);
	UHoldoverGunData* LoadGunData(int32 Slot);
	void OnGunFired(AHoldoverGun* InGun);
	void OnGunDryFire(AHoldoverGun* InGun);
	void OnAnimEvent(FName EventName);
	bool PlayAction(FName Action, bool bHoldable, FName HoldKey);
	bool CanStartAction() const;
	TArray<FHoldoverMagazine>& Pouch();
	bool TakeMagFromPouch(FHoldoverMagazine& Out);
	void ShowCheck(const FString& Text, float Seconds);

	// Per-frame
	void UpdateHold(float DeltaSeconds);
	void UpdateRecoil(float DeltaSeconds);
	void UpdateSway(float DeltaSeconds);
	void UpdateAimAlpha(float DeltaSeconds, bool bWantAim, float AimTime);
	void SetupBody();

	// Test tools (holdover.DebugView, holdover.TestShots)
	void UpdateDebugView();
	void UpdateTestShots(float DeltaSeconds);
	void UpdateFireTest();
	void UpdateActionTest();
	/** holdover.TestShots 7: fires each gun with a slide or bolt stop until the mag is empty, logs whether the slide or
	 *  bolt stayed back, and photographs it from the eye and close beside the gun (Saved/Screenshots/test/empty_*.png). */
	void UpdateEmptyTest();

	// holdover.TestShots 9: the full play test (Player/HoldoverPlayTest.cpp).
	void UpdatePlayTest(float DeltaSeconds);
	void BuildPlayTest(int32 Slot);
	TSharedPtr<FHoldoverPlayTest> PlayTest;
	int32 EmptyGun = -1;
	int32 EmptyShots = 0;
	float EmptyNext = 0.f;
	int32 EmptyPhase = 0;
	/** holdover.TestShots 5: plays every action of every gun, logs how near the arms come to the eye, and takes an
	 *  eye-view picture at the closest moment of each action. */
	void UpdateAnimSweep(float DeltaSeconds);
	TArray<FName> SweepActions;
	int32 SweepSlot = -1;
	int32 SweepIndex = 0;
	int32 SweepPhase = 0;
	float SweepWait = 0.f;
	float SweepWorst = 0.f;
	float SweepWorstT = 0.f;
	FName SweepWorstBone;

	/** holdover.TestShots 8: arm steadiness. For each gun, with steady elbows off and then on: stand at the ready, aim,
	 *  look around and fire, and log how far the shoulders, elbows and hands travel as seen from the eye ([Steady]). */
	void UpdateSteadyTest(float DeltaSeconds);
	int32 SteadySlot = -1;
	int32 SteadyPass = 0;
	int32 SteadyPhase = 0;
	float SteadyPhaseTime = 0.f;
	float SteadyShotTime = 0.f;
	float SteadyBaseYaw = 0.f;

	/** Test runs: put the player back where the run started (a pile of dropped mags underfoot once moved them mid-run). */
	void ResetTestStand();
	bool bTestStandSet = false;
	FVector TestStandLocation = FVector::ZeroVector;
	FRotator TestStandRotation = FRotator::ZeroRotator;

	/** holdover.TestShots 6: film strips (several pictures through each mag and inspect action) from the eye and the side. */
	void UpdateAnimFilm(float DeltaSeconds);
	int32 FilmIndex = 0;
	int32 FilmFrame = 0;
	int32 FilmPhase = 0;
	int32 FilmView = 0;
	float FilmWait = 0.f;
	void LogArmDiagnostics(const FString& Label) const;
	/** holdover.AttachShots 1: fits every optic and the suppressor to every gun in turn and photographs them from the
	 *  eye (aimed), the side and close beside the gun, fires the suppressed gun (flash held still) and heats the can;
	 *  pictures in Saved/Screenshots/attach, then the saved loadouts are put back and the game quits. */
	void UpdateAttachShots(float DeltaSeconds);
	struct FAttachShot { int32 Slot; FName Optic; FName Muzzle; FString Name; };
	TArray<FAttachShot> AttachPlan;
	TArray<TPair<FName, FHoldoverGunLoadout>> AttachSaved;
	int32 AttachIndex = -1;
	int32 AttachPhase = 0;
	float AttachTime = 0.f;
	int32 AttachShotsFired = 0;

	UPROPERTY(Transient)
	TObjectPtr<class ACameraActor> DebugCam;
	int32 AppliedDebugView = 0;
	float TestTime = 0.f;
	int32 TestStep = 0;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCameraComponent> Camera;

	/** The gun hangs here; moved every frame relative to the eyes. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> GunHold;

	/** The body the player sees (head hidden), posed by the body rig. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPoseableMeshComponent> BodyVisible;

	/** Full body (with head) that only casts the shadow. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPoseableMeshComponent> BodyShadow;

	/** Plays the first-person arms' idle hold animation; never drawn. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> ArmsDriver;

	/** The first-person arms you see, moved with the gun by the body rig. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPoseableMeshComponent> ArmsMesh;

	/** Realistic arms and hands drawn in place of ArmsMesh, posed from it every frame. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPoseableMeshComponent> ArmsSkin;

	void UpdateArmsAnimation();

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UHoldoverGunAnimator> Animator;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UHoldoverBodyRig> BodyRig;

	UPROPERTY(Transient)
	TObjectPtr<UHoldoverInputSet> Inputs;

	UPROPERTY(Transient)
	TObjectPtr<AHoldoverGun> Gun;

	/** One gun per slot; guns not in the hands keep their state. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AHoldoverGun>> Guns;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHoldoverGunData>> LoadedGunData;

	int32 CurrentSlot = 0;
	int32 NextMagId = 1;

	/** Magazines in the belt pouches, per gun. */
	TMap<FName, TArray<FHoldoverMagazine>> Pouches;

	/** Loose live rounds picked up, per gun. */
	TMap<FName, int32> LooseRounds;

	// Hold state
	bool bAimHeld = false;
	bool bJog = false;
	float AimAlpha = 0.f;
	float AimAlphaVel = 0.f;
	FName HoldKey;

	// Recoil. Kick: the gun jumping in the hands, a fast spring per channel (pitch, yaw, roll in degrees; back, rise,
	// side in cm). Climb: the slower drift of the whole aim (pitch, yaw, degrees) that the shooter pulls back.
	// Shake: the short tremor of the blast. Head: the share of all that the eyes take (cheek on the stock).
	static constexpr int32 NumKick = 6;
	float Kick[NumKick] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	float KickVel[NumKick] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	float Climb[2] = { 0.f, 0.f };
	float ClimbVel[2] = { 0.f, 0.f };
	float ShakeAmp = 0.f;
	float ShakeTime = 10.f;
	FVector ShakePhase = FVector::ZeroVector;
	FRotator HeadKick = FRotator::ZeroRotator;
	float HeadPush = 0.f;
	void ResetRecoil();
	void ApplyHeadKick();
	float WalkPhase = 0.f;

	// Life state
	void UpdateLife(float DeltaSeconds);
	FTransform LifeOffset(const FTransform& Held, const FVector& GripLocal, float Aim) const;
	float LifeTime = 0.f;
	float BreathPhase = 0.f;
	float AimHeldTime = 0.f;
	float Tired = 0.f;
	float TremorAmp = 0.f;
	float IdleTime = 0.f;
	float NextFidgetAt = 15.f;
	float RelaxWeight = 0.f;
	bool bWasAnimBusy = false;
	FRotator LastControlRot = FRotator::ZeroRotator;
	float StyleCant = 0.f;
	float StyleHeight = 0.f;

	// Gun lag state. SwayAngle is the gun's angle minus the view's (pitch, yaw, degrees); SwayGunVel is the gun's
	// own turn speed (deg/s). MoveSway is the shift from body motion (cm, view space).
	FVector2D SwayAngle = FVector2D::ZeroVector;
	FVector2D SwayGunVel = FVector2D::ZeroVector;
	FRotator PrevViewRotation = FRotator::ZeroRotator;
	bool bHavePrevView = false;
	FVector MoveSway = FVector::ZeroVector;
	FVector MoveSwayVel = FVector::ZeroVector;
	FVector PrevViewVelocity = FVector::ZeroVector;

	FTransform BaseGunInCamera = FTransform::Identity;

	/** Current lift (cm, view up) that keeps the slide or bolt in sight while it is racked. */
	float RackViewLift = 0.f;
	/** Current push (cm, view forward) for the same reason. */
	float RackViewPush = 0.f;
	/** Angle (degrees, positive = below the middle of the view) of the slide or bolt last frame. */
	float ActionViewDownDegrees = 0.f;
};
