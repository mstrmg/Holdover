#include "Weapons/HoldoverGunData.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Holdover.h"
#include "Sound/SoundBase.h"

UHoldoverGunData::UHoldoverGunData()
{
	ApplyPresetM9(this);
}

static FHoldoverBoneMotion MakeMove(FName Bone, const FVector& Translation)
{
	FHoldoverBoneMotion M;
	M.Bone = Bone;
	M.Translation = Translation;
	M.RotationDegrees = 0.f;
	return M;
}

static FHoldoverBoneMotion MakeTurn(FName Bone, const FVector& Axis, float Degrees, const FVector& Translation = FVector::ZeroVector)
{
	FHoldoverBoneMotion M;
	M.Bone = Bone;
	M.Translation = Translation;
	M.RotationAxis = Axis;
	M.RotationDegrees = Degrees;
	return M;
}

static void SetRecoil(UHoldoverGunData* D, float Pitch, float PitchVar, float Yaw, float YawBias, float Roll, float RollBias,
	float Back, float Rise, float Side, float Stiffness, float Damping, float Pivot, float Climb, float Wander, float WanderBias,
	float RecoveryK, float RecoveryC, float HeadFollow, float HeadPush, float Shake)
{
	D->RecoilPitchImpulse = Pitch;
	D->RecoilPitchVariance = PitchVar;
	D->RecoilYawImpulse = Yaw;
	D->RecoilYawBias = YawBias;
	D->RecoilRollImpulse = Roll;
	D->RecoilRollBias = RollBias;
	D->RecoilBackImpulse = Back;
	D->RecoilRiseImpulse = Rise;
	D->RecoilSideImpulse = Side;
	D->RecoilStiffness = Stiffness;
	D->RecoilDamping = Damping;
	D->RecoilPivotBehindGrip = Pivot;
	D->RecoilClimbImpulse = Climb;
	D->RecoilWanderImpulse = Wander;
	D->RecoilWanderBias = WanderBias;
	D->RecoilRecoveryStiffness = RecoveryK;
	D->RecoilRecoveryDamping = RecoveryC;
	D->RecoilHeadFollow = HeadFollow;
	D->RecoilHeadPush = HeadPush;
	D->RecoilShake = Shake;
}

static void SetFlash(UHoldoverGunData* D, EHoldoverMuzzleDevice Device, float Size, float Length, float Brightness,
	float FireballChance, float FaintChance, float Light, float Smoke)
{
	D->MuzzleDevice = Device;
	D->FlashSize = Size;
	D->FlashLength = Length;
	D->FlashBrightness = Brightness;
	D->FlashFireballChance = FireballChance;
	D->FlashFaintChance = FaintChance;
	D->FlashLightIntensity = Light;
	D->SmokeAmount = Smoke;
}

// Bone numbers come from docs/weapons/pistol_m9.md, converted to Unreal gun space
// (centimetres, X forward, Y right, Z up). A positive turn about +Y swings a part's
// top forward, so "rearward" turns of hammer tops are negative.
void UHoldoverGunData::ApplyPresetM9(UHoldoverGunData* D)
{
	D->GunId = TEXT("Pistol_M9");
	D->DisplayName = NSLOCTEXT("Holdover", "GunM9", "9 mm service pistol");
	D->bIsPistol = true;

	D->FallbackCasingSize = FVector(0.99f, 0.99f, 1.92f);
	D->FallbackRoundLength = 2.97f;
	D->FallbackMagazineSize = FVector(2.8f, 2.2f, 12.5f);

	D->ActionType = EHoldoverActionType::PistolSlide;
	D->SlideMotion = MakeMove(TEXT("Slide"), FVector(-6.0f, 0.f, 0.f));
	D->LockedBackFraction = 0.96f;
	D->EjectFraction = 0.85f;
	D->bLastRoundHoldOpen = true;
	D->bHasSlideStop = true;
	D->CycleTime = 0.07f;
	D->HandPullTime = 0.18f;
	D->SpringReturnTime = 0.05f;
	D->LockingMotion = MakeMove(TEXT("Barrel"), FVector(-0.9f, 0.f, -0.15f));
	D->LockingTravelFraction = 0.15f;
	D->HammerCockMotion = MakeTurn(TEXT("Hammer"), FVector(0.f, 1.f, 0.f), -60.f);
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 15.f);
	D->SlideStopUpMotion = MakeTurn(TEXT("SlideStop"), FVector(0.f, 1.f, 0.f), -8.f);
	D->MagReleaseMotion = MakeMove(TEXT("MagRelease"), FVector(0.f, 0.25f, 0.f));
	D->SafetyMotion = MakeTurn(TEXT("Safety"), FVector(0.f, 1.f, 0.f), -60.f);
	D->SelectorSafeFraction = 1.f;
	D->SelectorSemiFraction = 0.f;
	D->SelectorAutoFraction = 0.f;
	D->bHasSafety = true;
	D->bSafetyDecocks = true;
	D->bSafetyBlocksAction = false;
	D->bDoubleAction = true;
	D->bHasFullAuto = false;
	D->CyclicRateRPM = 600.f;

	D->MagazineCapacity = 15;
	D->StartingMagazines = 4;
	D->MagazineBone = TEXT("Magazine");
	D->MagazineOutDirection = FVector(-0.259f, 0.f, -0.966f);
	D->MagazineOutTravel = 12.5f;
	D->MagazineRockMotion = FHoldoverBoneMotion();
	D->MagazineSeatTime = 0.12f;
	D->MagFollowerBone = TEXT("MagFollower");
	D->FollowerOffsetPerRound = FVector(-0.119f, 0.f, -0.444f);

	D->Bullet.MuzzleVelocity = 360.f;
	D->Bullet.MassGrams = 8.0f;
	D->Bullet.DiameterMm = 9.01f;
	D->Bullet.DragCoefficient = 0.30f;
	D->Bullet.AccuracyMOA = 3.0f;
	D->Bullet.ZeroDistanceMeters = 25.f;
	D->Bullet.MaxFlightTime = 4.f;

	D->CaseEjectVelocity = FVector(-50.f, 380.f, 300.f); // right, up and a little back: lands 1 to 2 m away
	D->CaseEjectRandom = 60.f;
	D->CaseSpinDegPerSec = 3200.f;
	D->LiveRoundEjectScale = 0.35f;
	D->CaseMassGrams = 4.0f;
	D->RoundMassGrams = 12.0f;

	D->ReadyOffset = FVector(40.f, 7.f, -12.f);
	D->ReadyRotation = FRotator(-5.f, -2.f, 0.f);
	D->AimEyeRelief = 58.f;
	D->InspectOffset = FVector(32.f, 4.f, -14.f);
	D->InspectRotation = FRotator(5.f, -10.f, -35.f);
	D->AimTime = 0.4f;
	D->AimArc = FVector(3.f, 0.f, -1.f);
	D->SwayWeight = 1.f;

	// Snappy 9 mm: a quick flip that the hands bring straight back.
	SetRecoil(D, /*Pitch*/ 300.f, 0.18f, /*Yaw*/ 40.f, 5.f, /*Roll*/ 25.f, 6.f, /*Back, rise, side*/ 90.f, 25.f, 6.f,
		/*Stiffness, damping*/ 300.f, 26.f, /*Pivot*/ 6.f, /*Climb*/ 14.f, /*Wander*/ 5.f, 1.f, /*Recovery*/ 40.f, 12.6f,
		/*Head follow, push, shake*/ 0.04f, 0.04f, 0.10f);

	SetFlash(D, EHoldoverMuzzleDevice::Bare, /*Size*/ 8.f, /*Length*/ 12.f, /*Brightness*/ 1.f, /*Fireball*/ 0.3f, /*Faint*/ 0.25f,
		/*Light*/ 0.45f, /*Smoke*/ 1.f);
	D->FlashHaloSize = 5.f; // the slide hides the flame from behind the sights; the glow shows round it
	D->BrassSoundSet = TEXT("Pistol");
	D->ShotSounds.Reset();
	D->TailSounds.Reset();
	D->MechSounds.Reset();

	D->StovepipeChance = 0.f;
	D->DoubleFeedChance = 0.f;
	D->DudChance = 0.f;
}

// Numbers from docs/weapons/rifle_ak.md.
void UHoldoverGunData::ApplyPresetAK(UHoldoverGunData* D)
{
	ApplyPresetM9(D); // start from complete defaults, then override

	D->GunId = TEXT("Rifle_AK");
	D->DisplayName = NSLOCTEXT("Holdover", "GunAK", "7.62x39 rifle");
	D->bIsPistol = false;

	D->FallbackCasingSize = FVector(1.13f, 1.13f, 3.86f);
	D->FallbackRoundLength = 5.6f;
	D->FallbackMagazineSize = FVector(6.5f, 2.6f, 19.5f);

	D->ActionType = EHoldoverActionType::RotatingBolt;
	D->SlideMotion = MakeMove(TEXT("BoltCarrier"), FVector(-7.5f, 0.f, 0.f)); // 75 mm: matches the model and the timelines
	D->LockedBackFraction = 1.f;
	D->EjectFraction = 0.8f;
	D->bLastRoundHoldOpen = false;
	D->bHasSlideStop = false;
	D->CycleTime = 0.06f;         // back and home again in about a tenth of a second: 600 rounds a minute on auto
	D->HandPullTime = 0.24f;
	D->SpringReturnTime = 0.04f;
	D->LockingMotion = MakeTurn(TEXT("Bolt"), FVector(1.f, 0.f, 0.f), 35.f);
	D->LockingTravelFraction = 0.107f; // bolt unlocks in the first 8 mm of 75
	D->HammerCockMotion = FHoldoverBoneMotion();
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 12.f);
	D->SlideStopUpMotion = FHoldoverBoneMotion();
	D->MagReleaseMotion = MakeTurn(TEXT("MagRelease"), FVector(0.f, 1.f, 0.f), 12.f);
	// Selector: SAFE is the top position; AUTO is the middle, SEMI the bottom.
	D->SafetyMotion = MakeTurn(TEXT("Selector"), FVector(0.f, 1.f, 0.f), 24.f);
	D->SelectorSafeFraction = 0.f;
	D->SelectorAutoFraction = 0.5f;
	D->SelectorSemiFraction = 1.f;
	D->bHasSafety = true;
	D->bSafetyDecocks = false;
	D->bSafetyBlocksAction = true;
	D->bDoubleAction = false;
	D->bHasFullAuto = true;
	D->CyclicRateRPM = 600.f;

	D->MagazineCapacity = 30;
	D->StartingMagazines = 4;
	D->MagazineBone = TEXT("Magazine");
	D->MagazineOutDirection = FVector(0.f, 0.f, -1.f);
	D->MagazineOutTravel = 20.f;
	// Rock out: the mag's bottom swings forward about the front lug before it drops.
	D->MagazineRockMotion = MakeTurn(TEXT("Magazine"), FVector(0.f, 1.f, 0.f), -20.f);
	D->MagazineSeatTime = 0.18f;
	D->MagFollowerBone = TEXT("MagFollower");
	D->FollowerOffsetPerRound = FVector(0.15f, 0.f, -0.58f);

	D->Bullet.MuzzleVelocity = 715.f;
	D->Bullet.MassGrams = 7.97f;
	D->Bullet.DiameterMm = 7.92f;
	D->Bullet.DragCoefficient = 0.29f;
	D->Bullet.AccuracyMOA = 4.0f;
	D->Bullet.ZeroDistanceMeters = 50.f;
	D->Bullet.MaxFlightTime = 4.f;

	D->LiveRoundEjectScale = 0.3f;
	D->CaseMassGrams = 6.6f;
	D->RoundMassGrams = 16.3f;

	D->ReadyOffset = FVector(32.f, 10.f, -11.f);
	D->ReadyRotation = FRotator(-5.f, -3.f, 0.f);
	D->AimEyeRelief = 52.f;
	D->SightRearNotchDepth = 0.15f; // the leaf's notch is about 1.5 mm deep below its top edge
	D->InspectOffset = FVector(30.f, 6.f, -16.f);
	D->InspectRotation = FRotator(5.f, -15.f, -40.f);
	D->AimTime = 0.5f;
	D->AimArc = FVector(5.f, 0.f, -2.f);
	D->SwayWeight = 1.6f;

	// Heavy rolling push that wanders: loose damping and a lot of sideways climb.
	SetRecoil(D, /*Pitch*/ 150.f, 0.3f, /*Yaw*/ 70.f, 12.f, /*Roll*/ 40.f, 15.f, /*Back, rise, side*/ 75.f, 14.f, 10.f,
		/*Stiffness, damping*/ 210.f, 20.f, /*Pivot*/ 6.f, /*Climb*/ 18.f, /*Wander*/ 14.f, 4.f, /*Recovery*/ 25.f, 8.5f,
		/*Head follow, push, shake*/ 0.85f, 0.85f, 0.18f);

	SetFlash(D, EHoldoverMuzzleDevice::SlantBrake, /*Size*/ 13.f, /*Length*/ 24.f, /*Brightness*/ 1.1f, /*Fireball*/ 0.35f, /*Faint*/ 0.1f,
		/*Light*/ 0.7f, /*Smoke*/ 1.4f);
	D->BrassSoundSet = TEXT("Rifle");
	D->ShotVolume = 0.9f; // the three layers together stay just under full scale

	// Throws its brass hard, forward and to the right (lands 3 to 5 m away).
	D->CaseEjectVelocity = FVector(170.f, 620.f, 130.f);
	D->CaseEjectRandom = 90.f;
	D->CaseSpinDegPerSec = 2600.f;
}

// Numbers from docs/weapons/pistol_1911.md and tools/anim/gen_gun_anims.py (mm there, cm here; Y mirrored).
void UHoldoverGunData::ApplyPreset1911(UHoldoverGunData* D)
{
	ApplyPresetM9(D);

	D->GunId = TEXT("Pistol_1911");
	D->DisplayName = NSLOCTEXT("Holdover", "Gun1911", ".45 single-action pistol");
	D->bIsPistol = true;

	D->FallbackCasingSize = FVector(1.21f, 1.21f, 2.28f);
	D->FallbackRoundLength = 3.24f;
	D->FallbackMagazineSize = FVector(3.4f, 1.5f, 11.8f);

	D->ActionType = EHoldoverActionType::PistolSlide;
	D->SlideMotion = MakeMove(TEXT("Slide"), FVector(-6.2f, 0.f, 0.f));
	D->LockedBackFraction = 0.968f; // 60 of 62 mm
	D->EjectFraction = 0.85f;
	D->CycleTime = 0.078f;          // heavier slide, softer spring than the 9 mm
	D->HandPullTime = 0.18f;
	D->SpringReturnTime = 0.052f;
	// Barrel rides back 3 mm with the slide, then its rear swings down on the link.
	D->LockingMotion = MakeTurn(TEXT("Barrel"), FVector(0.f, 1.f, 0.f), -1.5f, FVector(-0.3f, 0.f, -0.2f));
	D->LockingTravelFraction = 0.1f;
	D->HammerCockMotion = MakeTurn(TEXT("Hammer"), FVector(0.f, 1.f, 0.f), -55.f);
	D->TriggerPullMotion = MakeMove(TEXT("Trigger"), FVector(-0.3f, 0.f, 0.f)); // a 1911 trigger slides straight back
	D->SlideStopUpMotion = MakeTurn(TEXT("SlideStop"), FVector(0.f, 1.f, 0.f), -6.f);
	D->MagReleaseMotion = MakeMove(TEXT("MagRelease"), FVector(0.f, 0.25f, 0.f));
	// Frame thumb safety: up = safe, 20 degrees down = fire.
	D->SafetyMotion = MakeTurn(TEXT("ThumbSafety"), FVector(0.f, 1.f, 0.f), 20.f);
	D->SelectorSafeFraction = 0.f;
	D->SelectorSemiFraction = 1.f;
	D->SelectorAutoFraction = 1.f;
	D->bHasSafety = true;
	D->bSafetyDecocks = false;
	D->bDoubleAction = false;   // single action: the hammer must be cocked (rack or thumb)

	D->MagazineCapacity = 7;
	D->MagazineOutDirection = FVector(-0.309f, 0.f, -0.951f); // grip raked 18 degrees
	D->MagazineOutTravel = 12.f;
	D->FollowerOffsetPerRound = FVector(-0.139f, 0.f, -0.428f);

	D->SightRearNotchDepth = 0.14f; // the rear sight's notch is about 1.4 mm deep

	D->Bullet.MuzzleVelocity = 255.f;  // 230 grain ball
	D->Bullet.MassGrams = 14.9f;
	D->Bullet.DiameterMm = 11.48f;
	D->Bullet.DragCoefficient = 0.29f;
	D->Bullet.AccuracyMOA = 3.5f;
	D->Bullet.ZeroDistanceMeters = 25.f;

	D->CaseEjectVelocity = FVector(-60.f, 420.f, 300.f); // right and up, a little back
	D->CaseEjectRandom = 70.f;
	D->CaseSpinDegPerSec = 2800.f;
	D->CaseMassGrams = 6.2f;
	D->RoundMassGrams = 21.f;

	// A slower, heavier shove than the 9 mm that lifts the muzzle further.
	SetRecoil(D, /*Pitch*/ 340.f, 0.15f, /*Yaw*/ 45.f, 6.f, /*Roll*/ 30.f, 8.f, /*Back, rise, side*/ 105.f, 30.f, 7.f,
		/*Stiffness, damping*/ 260.f, 25.f, /*Pivot*/ 6.f, /*Climb*/ 18.f, /*Wander*/ 6.f, 1.5f, /*Recovery*/ 35.f, 11.8f,
		/*Head follow, push, shake*/ 0.04f, 0.05f, 0.12f);

	// Low-pressure round: an orange puff, often small, and plenty of smoke.
	SetFlash(D, EHoldoverMuzzleDevice::Bare, /*Size*/ 9.f, /*Length*/ 10.f, /*Brightness*/ 0.9f, /*Fireball*/ 0.2f, /*Faint*/ 0.35f,
		/*Light*/ 0.4f, /*Smoke*/ 1.3f);
	D->BrassSoundSet = TEXT("Pistol");
}

// Numbers from docs/weapons/rifle_fal.md.
void UHoldoverGunData::ApplyPresetFAL(UHoldoverGunData* D)
{
	ApplyPresetAK(D);

	D->GunId = TEXT("Rifle_FAL");
	D->DisplayName = NSLOCTEXT("Holdover", "GunFAL", "7.62x51 battle rifle");
	D->bIsPistol = false;

	D->FallbackCasingSize = FVector(1.20f, 1.20f, 5.12f);
	D->FallbackRoundLength = 7.1f;
	D->FallbackMagazineSize = FVector(7.0f, 2.6f, 15.5f);

	D->ActionType = EHoldoverActionType::BoltCarrier;
	D->SlideMotion = MakeMove(TEXT("BoltCarrier"), FVector(-12.5f, 0.f, 0.f));
	D->LockedBackFraction = 0.97f;
	D->EjectFraction = 0.75f;
	D->bLastRoundHoldOpen = true;
	D->bHasSlideStop = true;
	D->CycleTime = 0.09f;
	D->HandPullTime = 0.28f;
	D->SpringReturnTime = 0.06f;
	D->LockingMotion = MakeTurn(TEXT("Bolt"), FVector(0.f, 1.f, 0.f), 4.f); // tilting bolt
	D->LockingTravelFraction = 0.08f;
	D->HammerCockMotion = FHoldoverBoneMotion();
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 10.f);
	D->SlideStopUpMotion = MakeTurn(TEXT("BoltCatch"), FVector(0.f, 1.f, 0.f), -6.f);
	D->MagReleaseMotion = MakeTurn(TEXT("MagRelease"), FVector(0.f, 1.f, 0.f), 12.f);
	D->SafetyMotion = MakeTurn(TEXT("Selector"), FVector(0.f, 1.f, 0.f), -90.f);
	D->SelectorSafeFraction = 0.f;
	D->SelectorSemiFraction = 1.f;
	D->SelectorAutoFraction = 1.f;
	D->bHasSafety = true;
	D->bSafetyDecocks = false;
	D->bSafetyBlocksAction = false;
	D->bDoubleAction = false;
	D->bHasFullAuto = false;

	D->MagazineCapacity = 20;
	D->MagazineOutDirection = FVector(0.f, 0.f, -1.f);
	D->MagazineOutTravel = 18.f;
	D->MagazineRockMotion = MakeTurn(TEXT("Magazine"), FVector(0.f, 1.f, 0.f), -15.f);
	D->MagazineSeatTime = 0.18f;
	D->FollowerOffsetPerRound = FVector(0.f, 0.f, -0.6f);

	D->Bullet.MuzzleVelocity = 840.f;
	D->Bullet.MassGrams = 9.5f;
	D->Bullet.DiameterMm = 7.82f;
	D->Bullet.DragCoefficient = 0.27f;
	D->Bullet.AccuracyMOA = 3.f;
	D->Bullet.ZeroDistanceMeters = 100.f;

	// Battle-rifle brass leaves violently, right and a little forward (5 m or more).
	D->CaseEjectVelocity = FVector(120.f, 720.f, 160.f);
	D->CaseEjectRandom = 110.f;
	D->CaseSpinDegPerSec = 2200.f;
	D->CaseMassGrams = 12.f;
	D->RoundMassGrams = 25.f;

	D->SwayWeight = 2.f;
	D->AimTime = 0.55f;

	// The hardest push: a big shove into the shoulder that moves the head and lifts the muzzle a long way.
	SetRecoil(D, /*Pitch*/ 200.f, 0.25f, /*Yaw*/ 60.f, 8.f, /*Roll*/ 35.f, 10.f, /*Back, rise, side*/ 105.f, 18.f, 9.f,
		/*Stiffness, damping*/ 190.f, 21.f, /*Pivot*/ 6.f, /*Climb*/ 34.f, /*Wander*/ 12.f, 3.f, /*Recovery*/ 16.f, 8.f,
		/*Head follow, push, shake*/ 0.85f, 0.85f, 0.28f);

	SetFlash(D, EHoldoverMuzzleDevice::SlottedHider, /*Size*/ 11.f, /*Length*/ 20.f, /*Brightness*/ 1.f, /*Fireball*/ 0.25f, /*Faint*/ 0.25f,
		/*Light*/ 0.7f, /*Smoke*/ 1.3f);
	D->FlashHaloSize = 4.f;
	D->BrassSoundSet = TEXT("Rifle");
}

// Numbers from docs/weapons/carbine_ar.md.
void UHoldoverGunData::ApplyPresetAR(UHoldoverGunData* D)
{
	ApplyPresetAK(D);

	D->GunId = TEXT("Carbine_AR");
	D->DisplayName = NSLOCTEXT("Holdover", "GunAR", "5.56 carbine");
	D->bIsPistol = false;

	D->FallbackCasingSize = FVector(0.96f, 0.96f, 4.48f);
	D->FallbackRoundLength = 5.7f;
	D->FallbackMagazineSize = FVector(6.3f, 2.3f, 18.f);

	D->ActionType = EHoldoverActionType::BoltCarrier;
	D->SlideMotion = MakeMove(TEXT("BoltCarrier"), FVector(-9.5f, 0.f, 0.f));
	D->LockedBackFraction = 0.97f;
	D->EjectFraction = 0.7f;
	D->bLastRoundHoldOpen = true;
	D->bHasSlideStop = true;
	D->CycleTime = 0.08f;
	D->HandPullTime = 0.24f;
	D->SpringReturnTime = 0.055f;
	D->LockingMotion = MakeTurn(TEXT("Bolt"), FVector(1.f, 0.f, 0.f), 22.f);
	D->LockingTravelFraction = 0.084f;
	D->HammerCockMotion = FHoldoverBoneMotion();
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 8.f);
	D->SlideStopUpMotion = MakeTurn(TEXT("BoltCatch"), FVector(0.f, 1.f, 0.f), 8.f);
	D->MagReleaseMotion = MakeMove(TEXT("MagRelease"), FVector(0.f, -0.3f, 0.f));
	D->SafetyMotion = MakeTurn(TEXT("Selector"), FVector(0.f, 1.f, 0.f), -90.f);
	D->SelectorSafeFraction = 0.f;
	D->SelectorSemiFraction = 1.f;
	D->SelectorAutoFraction = 1.f;
	D->bHasSafety = true;
	D->bSafetyDecocks = false;
	D->bSafetyBlocksAction = false;
	D->bDoubleAction = false;
	D->bHasFullAuto = false;

	D->MagazineCapacity = 30;
	D->MagazineOutDirection = FVector(0.f, 0.f, -1.f);
	D->MagazineOutTravel = 17.f;
	D->MagazineRockMotion = FHoldoverBoneMotion();
	D->MagazineSeatTime = 0.12f;
	D->FollowerOffsetPerRound = FVector(0.f, 0.f, -0.45f);

	D->Bullet.MuzzleVelocity = 910.f; // 55 grain from a 16 inch barrel
	D->Bullet.MassGrams = 3.56f;
	D->Bullet.DiameterMm = 5.7f;
	D->Bullet.DragCoefficient = 0.25f;
	D->Bullet.AccuracyMOA = 2.5f;
	D->Bullet.ZeroDistanceMeters = 50.f;

	// Off the brass deflector: right and a little back, about the 4 o'clock direction.
	D->CaseEjectVelocity = FVector(-110.f, 470.f, 110.f);
	D->CaseEjectRandom = 80.f;
	D->CaseSpinDegPerSec = 2800.f;
	D->CaseMassGrams = 6.f;
	D->RoundMassGrams = 12.f;

	D->SwayWeight = 1.4f;

	// Light and quick: a straight, short push that settles fast.
	SetRecoil(D, /*Pitch*/ 110.f, 0.2f, /*Yaw*/ 35.f, 4.f, /*Roll*/ 18.f, 5.f, /*Back, rise, side*/ 55.f, 10.f, 4.f,
		/*Stiffness, damping*/ 300.f, 30.f, /*Pivot*/ 6.f, /*Climb*/ 14.f, /*Wander*/ 6.f, 1.5f, /*Recovery*/ 30.f, 11.f,
		/*Head follow, push, shake*/ 0.8f, 0.85f, 0.1f);

	SetFlash(D, EHoldoverMuzzleDevice::Birdcage, /*Size*/ 7.5f, /*Length*/ 11.f, /*Brightness*/ 0.9f, /*Fireball*/ 0.12f, /*Faint*/ 0.35f,
		/*Light*/ 0.5f, /*Smoke*/ 0.8f);
	D->FlashHaloSize = 5.f;
	D->BrassSoundSet = TEXT("Rifle");
}

// Numbers from docs/weapons/rifle_m16.md: a 20 inch A2 rifle with the fixed carry handle. Same action as the carbine,
// longer barrel, rifle-length buffer and a heavier, calmer push.
void UHoldoverGunData::ApplyPresetM16(UHoldoverGunData* D)
{
	ApplyPresetAR(D);

	D->GunId = TEXT("Rifle_M16");
	D->DisplayName = NSLOCTEXT("Holdover", "GunM16", "5.56 rifle, carry handle");

	D->FallbackMagazineSize = FVector(6.3f, 2.3f, 19.f);
	D->SlideMotion = MakeMove(TEXT("BoltCarrier"), FVector(-9.5f, 0.f, 0.f));
	D->CycleTime = 0.085f;      // rifle buffer: a touch slower than the carbine
	// Selector marked SAFE, SEMI, BURST. The game has no burst mode yet, so BURST fires like SEMI for now.
	D->SafetyMotion = MakeTurn(TEXT("Selector"), FVector(0.f, 1.f, 0.f), -90.f);
	D->SelectorSafeFraction = 0.f;
	D->SelectorSemiFraction = 1.f;
	D->SelectorAutoFraction = 1.f;
	D->bHasFullAuto = false;

	D->MagazineCapacity = 30;
	D->MagazineOutTravel = 18.f;

	D->Bullet.MuzzleVelocity = 945.f; // 62 grain from a 20 inch barrel
	D->Bullet.MassGrams = 4.0f;
	D->Bullet.AccuracyMOA = 2.f;
	D->Bullet.ZeroDistanceMeters = 50.f;

	D->SwayWeight = 1.6f;   // longer and heavier than the carbine
	D->AimEyeRelief = 60.f; // the carry handle's rear aperture sits further from the eye

	SetRecoil(D, /*Pitch*/ 95.f, 0.2f, /*Yaw*/ 30.f, 4.f, /*Roll*/ 15.f, 5.f, /*Back, rise, side*/ 50.f, 8.f, 3.5f,
		/*Stiffness, damping*/ 290.f, 30.f, /*Pivot*/ 6.f, /*Climb*/ 12.f, /*Wander*/ 5.f, 1.2f, /*Recovery*/ 30.f, 11.f,
		/*Head follow, push, shake*/ 0.8f, 0.85f, 0.09f);

	// A2 compensator: the closed bottom keeps the flash up and away from the ground.
	SetFlash(D, EHoldoverMuzzleDevice::Birdcage, /*Size*/ 7.f, /*Length*/ 10.f, /*Brightness*/ 0.85f, /*Fireball*/ 0.1f, /*Faint*/ 0.4f,
		/*Light*/ 0.45f, /*Smoke*/ 0.8f);
}

// Glock 17-style striker pistol (Miles picked it 2026-12-09). Numbers from docs/weapons/pistol_g17.md once the model is
// built; until then the real gun's sizes. Striker fired: no hammer, no safety lever, no second strike on a dud (the slide
// has to be racked to reset the striker), a short light trigger. The trigger blade safety is part of the trigger pull.
void UHoldoverGunData::ApplyPresetG17(UHoldoverGunData* D)
{
	ApplyPresetM9(D);

	D->GunId = TEXT("Pistol_G17");
	D->DisplayName = NSLOCTEXT("Holdover", "GunG17", "9 mm striker pistol");
	D->bIsPistol = true;

	D->FallbackMagazineSize = FVector(3.0f, 2.3f, 12.f);

	D->ActionType = EHoldoverActionType::PistolSlide;
	D->SlideMotion = MakeMove(TEXT("Slide"), FVector(-6.2f, 0.f, 0.f)); // measured on the model: 62 mm to the frame stop
	D->LockedBackFraction = 0.935f;  // the slide stop holds it at about 58 mm
	D->EjectFraction = 0.85f;
	D->bLastRoundHoldOpen = true;
	D->bHasSlideStop = true;
	D->CycleTime = 0.065f;      // light slide, stiff spring
	D->HandPullTime = 0.17f;
	D->SpringReturnTime = 0.045f;
	// Tilting barrel: rides back about 3 mm with the slide, then tips about 2.5 degrees on the locking block cam.
	// The Barrel bone sits at the muzzle (176 mm), so the tip alone drops the chamber end about 4.5 mm.
	D->LockingMotion = MakeTurn(TEXT("Barrel"), FVector(0.f, 1.f, 0.f), -2.5f, FVector(-0.3f, 0.f, 0.f));
	D->LockingTravelFraction = 0.12f;
	// The striker sits inside the slide; it is held about 5 mm back when cocked and snaps forward on the shot.
	D->HammerCockMotion = MakeMove(TEXT("Striker"), FVector(-0.5f, 0.f, 0.f));
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 10.f);
	D->SlideStopUpMotion = MakeTurn(TEXT("SlideStop"), FVector(0.f, 1.f, 0.f), -5.f);
	D->MagReleaseMotion = MakeMove(TEXT("MagRelease"), FVector(0.f, 0.2f, 0.f));
	D->SafetyMotion = FHoldoverBoneMotion();
	D->SelectorSafeFraction = 0.f;
	D->SelectorSemiFraction = 0.f;
	D->SelectorAutoFraction = 0.f;
	D->bHasSafety = false;
	D->bSafetyDecocks = false;
	D->bSafetyBlocksAction = false;
	D->bDoubleAction = false;   // a dud needs a tap-rack: the trigger cannot strike twice
	D->bHasFullAuto = false;

	D->MagazineCapacity = 17;
	D->MagazineOutDirection = FVector(-0.375f, 0.f, -0.927f); // grip raked about 22 degrees
	D->MagazineOutTravel = 12.f;
	D->FollowerOffsetPerRound = FVector(-0.128f, 0.f, -0.315f); // 3.4 mm per round along the raked magazine

	D->Bullet.MuzzleVelocity = 355.f; // 124 grain from a 114 mm barrel
	D->Bullet.MassGrams = 8.0f;
	D->Bullet.AccuracyMOA = 3.0f;
	D->Bullet.ZeroDistanceMeters = 25.f;

	D->CaseEjectVelocity = FVector(-40.f, 400.f, 320.f);
	D->CaseEjectRandom = 70.f;

	D->SwayWeight = 0.9f;   // lighter than the steel-framed pistols

	// Light polymer gun, low bore: a quick snap, a touch more flip than the steel 9 mm, settles fast.
	SetRecoil(D, /*Pitch*/ 320.f, 0.2f, /*Yaw*/ 40.f, 5.f, /*Roll*/ 25.f, 6.f, /*Back, rise, side*/ 90.f, 25.f, 6.f,
		/*Stiffness, damping*/ 310.f, 27.f, /*Pivot*/ 6.f, /*Climb*/ 15.f, /*Wander*/ 5.f, 1.f, /*Recovery*/ 42.f, 13.f,
		/*Head follow, push, shake*/ 0.04f, 0.04f, 0.10f);
}

// Mosin-Nagant M1891-style bolt-action rifle (Miles picked it 2026-12-09; built 2026-12-10, pivots in
// docs/weapons/rifle_mosin.md). Five rounds in a fixed box magazine, filled from a five-round
// stripper clip or one at a time through the open bolt; the hinged floor plate dumps them.
void UHoldoverGunData::ApplyPresetMosin(UHoldoverGunData* D)
{
	ApplyPresetAK(D);
	D->HandPropShift = FVector(0.f, -2.f, 0.f); // the loading hand is kept 2 cm right of the clip (gen_gun_anims load_action)
	D->bRightHandFollowsTimeline = true; // bolt or lever, clips and rounds are worked by the right hand
	D->ReadyGripRaise = 4.4f; // grip 4.0 cm below the bore, the AK's 8.4: the same bore height at low ready as the AK

	D->GunId = TEXT("Rifle_Mosin");
	D->DisplayName = NSLOCTEXT("Holdover", "GunMosin", "7.62x54R bolt-action rifle");
	D->bIsPistol = false;

	D->FallbackCasingSize = FVector(1.44f, 1.44f, 5.36f);
	D->FallbackRoundLength = 7.7f;
	D->FallbackMagazineSize = FVector(8.f, 2.2f, 5.f);

	D->ActionType = EHoldoverActionType::BoltAction;
	D->bManualAction = true;
	// The bolt body slides back about 95 mm; the handle first turns up 90 degrees about the bore (unlocking and cocking).
	D->SlideMotion = MakeMove(TEXT("Bolt"), FVector(-9.5f, 0.f, 0.f));
	D->LockingMotion = MakeTurn(TEXT("Bolt"), FVector(1.f, 0.f, 0.f), -90.f);
	D->LockingTravelFraction = 0.06f;
	D->LockedBackFraction = 1.f;
	D->EjectFraction = 0.9f;
	D->bLastRoundHoldOpen = false;
	D->bHasSlideStop = false;
	D->HandPullTime = 0.3f;
	D->SpringReturnTime = 0.22f;   // the hand's push home, not a spring
	D->HammerCockMotion = FHoldoverBoneMotion(); // the cocking piece moves with the bolt
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 12.f);
	D->SlideStopUpMotion = FHoldoverBoneMotion();
	D->MagReleaseMotion = FHoldoverBoneMotion();
	D->SafetyMotion = FHoldoverBoneMotion();
	D->bHasSafety = false;
	D->bSafetyBlocksAction = false;
	D->bSafetyDecocks = false;
	D->bDoubleAction = false;
	D->bHasFullAuto = false;

	D->bFixedMagazine = true;
	D->MagazineCapacity = 5;
	D->ClipRounds = 5;
	D->StartingMagazines = 6;     // clips
	D->StartingLooseRounds = 10;
	D->bFloorPlateDump = true;
	// Hinged at its front end (26.4, 0, -71 mm): the rear swings down about 70 degrees (same sign as the hammers' cocking turn).
	D->FloorPlateMotion = MakeTurn(TEXT("FloorPlate"), FVector(0.f, 1.f, 0.f), -70.f);
	D->MagazineBone = NAME_None;
	D->MagazineRockMotion = FHoldoverBoneMotion();
	D->MagFollowerBone = TEXT("MagFollower");
	D->FollowerOffsetPerRound = FVector(0.f, 0.f, -1.1f); // single column, 11 mm per round; rides on the floor plate

	D->Bullet.MuzzleVelocity = 860.f;  // 148 grain light ball from the M1891's 800 mm barrel
	D->Bullet.MassGrams = 9.6f;
	D->Bullet.DiameterMm = 7.92f;
	D->Bullet.DragCoefficient = 0.27f;
	D->Bullet.AccuracyMOA = 2.5f;
	D->Bullet.ZeroDistanceMeters = 50.f;

	// Thrown out by the ejector as the hand pulls the bolt back: a short arc to the right.
	D->CaseEjectVelocity = FVector(-40.f, 260.f, 140.f);
	D->CaseEjectRandom = 50.f;
	D->CaseSpinDegPerSec = 1400.f;
	D->LiveRoundEjectScale = 0.8f;
	D->CaseMassGrams = 12.f;
	D->RoundMassGrams = 22.f;

	D->ReadyOffset = FVector(30.f, 10.f, -12.f);
	D->AimEyeRelief = 50.f;
	D->SightRearNotchDepth = 0.15f;
	D->AimTime = 0.6f;
	D->SwayWeight = 2.2f;   // long and heavy

	// A big, slow shove into the shoulder; the long heavy rifle barely flips.
	SetRecoil(D, /*Pitch*/ 120.f, 0.2f, /*Yaw*/ 35.f, 6.f, /*Roll*/ 25.f, 8.f, /*Back, rise, side*/ 110.f, 12.f, 5.f,
		/*Stiffness, damping*/ 200.f, 22.f, /*Pivot*/ 6.f, /*Climb*/ 16.f, /*Wander*/ 6.f, 1.5f, /*Recovery*/ 22.f, 9.f,
		/*Head follow, push, shake*/ 0.9f, 1.0f, 0.22f);

	SetFlash(D, EHoldoverMuzzleDevice::Bare, /*Size*/ 14.f, /*Length*/ 22.f, /*Brightness*/ 1.f, /*Fireball*/ 0.4f, /*Faint*/ 0.1f,
		/*Light*/ 0.7f, /*Smoke*/ 1.6f);
	D->BrassSoundSet = TEXT("Rifle");

	D->StovepipeChance = 0.f;
	D->DoubleFeedChance = 0.f;
	D->DudChance = 0.f;
}

// SKS-style carbine (Miles picked it 2026-12-09): gas-operated, ten rounds in a fixed magazine filled from a ten-round
// stripper clip through the open bolt. The follower holds the bolt open when it is empty; a pull on the handle lets it
// go. The magazine's floor plate swings open to empty it. Same 7.62x39 round as the AK.
void UHoldoverGunData::ApplyPresetSKS(UHoldoverGunData* D)
{
	ApplyPresetAK(D);
	D->HandPropShift = FVector(0.f, -2.f, 0.f); // the loading hand is kept 2 cm right of the clip (gen_gun_anims load_action)
	D->bRightHandFollowsTimeline = true; // bolt or lever, clips and rounds are worked by the right hand
	D->ReadyGripRaise = 3.4f; // grip 5.0 cm below the bore, the AK's 8.4: the same bore height at low ready as the AK

	D->GunId = TEXT("Rifle_SKS");
	D->DisplayName = NSLOCTEXT("Holdover", "GunSKS", "7.62x39 carbine, clip-fed");
	D->bIsPistol = false;

	D->FallbackMagazineSize = FVector(8.f, 2.6f, 4.f);

	D->ActionType = EHoldoverActionType::BoltCarrier;
	D->SlideMotion = MakeMove(TEXT("BoltCarrier"), FVector(-9.f, 0.f, 0.f));
	D->LockedBackFraction = 0.97f;
	D->EjectFraction = 0.8f;
	D->bLastRoundHoldOpen = true;
	D->bHasSlideStop = false;
	D->CycleTime = 0.075f;
	D->HandPullTime = 0.24f;
	D->SpringReturnTime = 0.045f;
	// Model built 2026-12-10 (tools/blender/build_sks_v2.py): 1020 mm, 520 mm barrel, carrier travel 90 mm.
	// Tilting bolt: its rear drops into the receiver to lock, and lifts as the carrier starts back.
	D->LockingMotion = MakeTurn(TEXT("Bolt"), FVector(0.f, 1.f, 0.f), 5.f);
	D->LockingTravelFraction = 0.12f;
	D->HammerCockMotion = MakeTurn(TEXT("Hammer"), FVector(0.f, 1.f, 0.f), -50.f);
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 10.f);
	D->SlideStopUpMotion = FHoldoverBoneMotion();
	D->MagReleaseMotion = FHoldoverBoneMotion();
	// Safety behind the trigger: pushed forward and up it blocks the trigger.
	D->SafetyMotion = MakeTurn(TEXT("Safety"), FVector(0.f, 1.f, 0.f), 20.f);
	D->SelectorSafeFraction = 1.f;
	D->SelectorSemiFraction = 0.f;
	D->SelectorAutoFraction = 0.f;
	D->bHasSafety = true;
	D->bSafetyBlocksAction = false;
	D->bSafetyDecocks = false;
	D->bDoubleAction = false;
	D->bHasFullAuto = false;

	D->bFixedMagazine = true;
	D->MagazineCapacity = 10;
	D->ClipRounds = 10;
	D->StartingMagazines = 6;     // clips
	D->StartingLooseRounds = 10;
	D->bFloorPlateDump = true;
	D->FloorPlateMotion = MakeTurn(TEXT("FloorPlate"), FVector(0.f, 1.f, 0.f), -60.f); // front hinge: the rear drops
	D->MagazineBone = NAME_None;
	D->MagazineRockMotion = FHoldoverBoneMotion();
	D->MagFollowerBone = TEXT("MagFollower");
	D->FollowerOffsetPerRound = FVector(0.f, 0.f, -0.5f);

	D->Bullet.MuzzleVelocity = 735.f;
	D->Bullet.AccuracyMOA = 3.0f;

	D->CaseEjectVelocity = FVector(60.f, 520.f, 220.f);
	D->SwayWeight = 1.7f;
	D->AimEyeRelief = 50.f;

	// Softer than the AK: heavier rifle, longer barrel, no brake.
	SetRecoil(D, /*Pitch*/ 130.f, 0.25f, /*Yaw*/ 50.f, 8.f, /*Roll*/ 30.f, 10.f, /*Back, rise, side*/ 70.f, 12.f, 7.f,
		/*Stiffness, damping*/ 220.f, 22.f, /*Pivot*/ 6.f, /*Climb*/ 14.f, /*Wander*/ 9.f, 2.5f, /*Recovery*/ 26.f, 9.f,
		/*Head follow, push, shake*/ 0.85f, 0.85f, 0.15f);
	SetFlash(D, EHoldoverMuzzleDevice::Bare, /*Size*/ 11.f, /*Length*/ 18.f, /*Brightness*/ 1.f, /*Fireball*/ 0.3f, /*Faint*/ 0.15f,
		/*Light*/ 0.6f, /*Smoke*/ 1.3f);
}

// Lever-action rifle in .30-30, Winchester 1894-style carbine (Miles added it 2026-12-09). Six rounds in a tube under
// the barrel, pushed in one at a time through the loading gate on the right of the receiver, with the action open or
// shut. Lever down opens the bolt, throws the case straight up and cocks the hammer; lever up feeds and locks.
void UHoldoverGunData::ApplyPresetLever(UHoldoverGunData* D)
{
	ApplyPresetAK(D);
	D->bRightHandFollowsTimeline = true; // bolt or lever, clips and rounds are worked by the right hand
	D->ReadyGripRaise = 4.0f; // grip 4.4 cm below the bore, the AK's 8.4: the same bore height at low ready as the AK

	D->GunId = TEXT("Rifle_Lever");
	D->DisplayName = NSLOCTEXT("Holdover", "GunLever", ".30-30 lever-action rifle");
	D->bIsPistol = false;

	D->FallbackCasingSize = FVector(1.28f, 1.28f, 5.13f);
	D->FallbackRoundLength = 6.4f;
	D->FallbackMagazineSize = FVector(40.f, 1.8f, 1.8f);

	D->ActionType = EHoldoverActionType::LeverAction;
	D->bManualAction = true;
	// Model built 2026-12-15 (tools/blender/build_lever_v2.py): 963 mm, 508 mm barrel; numbers from docs/weapons/rifle_lever.md.
	D->SlideMotion = MakeMove(TEXT("Bolt"), FVector(-7.5f, 0.f, 0.f));
	D->ActionHandleMotion = MakeTurn(TEXT("Lever"), FVector(0.f, 1.f, 0.f), -55.f);
	// The link follows the lever all the way; the carrier tips up only at the end of the stroke (lifting the next
	// round to the chamber) and drops as soon as the lever starts back. Driven by the action, so both stay open
	// while the lever is held down (as timeline keys they snapped shut when the opening move ended).
	{
		FHoldoverLinkedMotion Link;
		Link.Motion = MakeTurn(TEXT("LeverLink"), FVector(0.f, 1.f, 0.f), -10.f);
		FHoldoverLinkedMotion Carrier;
		Carrier.Motion = MakeTurn(TEXT("Carrier"), FVector(0.f, 1.f, 0.f), -13.f);
		Carrier.StartFraction = 0.85f;
		D->ActionLinkedMotions = { Link, Carrier };
	}
	// The hand in the loop goes 0.6 of the way round with the lever (the palm stays near the stock's wrist), the
	// same at every moment, so it doesn't let go of the lever while it is held open.
	D->GripHandRidesActionHandle = 0.6f;
	D->HandPropShift = FVector(0.f, -3.f, 1.8f); // round raised to its gate; the loading hand is kept 3 cm right of it (gen_gun_anims RoundLoad)
	// The locking bolt drops 13 mm (at 12 it still touches the bolt) in the first part of the lever's swing, and the
	// bolt only starts back once it is clear.
	D->LockingMotion = MakeMove(TEXT("LockingBolt"), FVector(0.f, 0.f, -1.3f));
	D->LockingTravelFraction = 0.15f;
	D->SlideMotionDelay = 0.15f;
	D->LockedBackFraction = 1.f;
	D->EjectFraction = 0.9f;
	D->bLastRoundHoldOpen = false;
	D->bHasSlideStop = false;
	D->HandPullTime = 0.2f;
	D->SpringReturnTime = 0.16f;  // lever snapped back up by hand
	D->HammerCockMotion = MakeTurn(TEXT("Hammer"), FVector(0.f, 1.f, 0.f), -45.f);   // -50 hits the receiver
	D->TriggerPullMotion = MakeTurn(TEXT("Trigger"), FVector(0.f, 1.f, 0.f), 10.f);
	D->SlideStopUpMotion = FHoldoverBoneMotion();
	D->MagReleaseMotion = FHoldoverBoneMotion();
	D->SafetyMotion = FHoldoverBoneMotion();
	D->bHasSafety = false;
	D->bSafetyBlocksAction = false;
	D->bSafetyDecocks = false;
	D->bDoubleAction = false;
	D->bHasFullAuto = false;

	D->bFixedMagazine = true;
	D->MagazineCapacity = 6;
	D->ClipRounds = 0;
	D->bLoadingGate = true;
	D->StartingMagazines = 0;
	D->StartingLooseRounds = 40;
	D->bFloorPlateDump = false;
	D->MagazineBone = NAME_None;
	D->MagazineRockMotion = FHoldoverBoneMotion();
	D->MagFollowerBone = TEXT("MagFollower");
	D->FollowerOffsetPerRound = FVector(6.5f, 0.f, 0.f); // each round in the tube pushes the follower forward

	D->Bullet.MuzzleVelocity = 690.f;  // 150 grain flat nose from a 20 inch barrel
	D->Bullet.MassGrams = 9.7f;
	D->Bullet.DiameterMm = 7.82f;
	D->Bullet.DragCoefficient = 0.37f; // blunt flat-nose bullet (safe in a tube magazine)
	D->Bullet.AccuracyMOA = 3.0f;
	D->Bullet.ZeroDistanceMeters = 50.f;

	// Top ejection: the case flies up and a little back over the shooter's shoulder.
	D->CaseEjectVelocity = FVector(-60.f, 40.f, 380.f);
	D->CaseEjectRandom = 50.f;
	D->CaseSpinDegPerSec = 1600.f;
	D->LiveRoundEjectScale = 0.7f;
	D->CaseMassGrams = 8.f;
	D->RoundMassGrams = 18.f;

	D->AimEyeRelief = 48.f;
	D->SwayWeight = 1.5f;

	SetRecoil(D, /*Pitch*/ 140.f, 0.2f, /*Yaw*/ 35.f, 5.f, /*Roll*/ 25.f, 7.f, /*Back, rise, side*/ 85.f, 14.f, 5.f,
		/*Stiffness, damping*/ 210.f, 22.f, /*Pivot*/ 6.f, /*Climb*/ 15.f, /*Wander*/ 6.f, 1.5f, /*Recovery*/ 24.f, 9.f,
		/*Head follow, push, shake*/ 0.85f, 0.9f, 0.16f);
	SetFlash(D, EHoldoverMuzzleDevice::Bare, /*Size*/ 12.f, /*Length*/ 18.f, /*Brightness*/ 1.f, /*Fireball*/ 0.35f, /*Faint*/ 0.15f,
		/*Light*/ 0.6f, /*Smoke*/ 1.3f);

	D->StovepipeChance = 0.f;
	D->DoubleFeedChance = 0.f;
	D->DudChance = 0.f;
}

bool UHoldoverGunData::ApplyPresetForSlot(UHoldoverGunData* D, int32 Slot)
{
	switch (Slot)
	{
	case 0: ApplyPresetM9(D); return true;
	case 1: ApplyPresetAK(D); return true;
	case 2: ApplyPreset1911(D); return true;
	case 3: ApplyPresetFAL(D); return true;
	case 4: ApplyPresetAR(D); return true;
	case 5: ApplyPresetM16(D); return true;
	case 6: ApplyPresetG17(D); return true;
	case 7: ApplyPresetMosin(D); return true;
	case 8: ApplyPresetSKS(D); return true;
	case 9: ApplyPresetLever(D); return true;
	default: return false;
	}
}

void UHoldoverGunData::LoadImportedArt(UHoldoverGunData* D)
{
	if (!D || D->GunId.IsNone())
	{
		return;
	}
	// The Blender exports are imported to /Game/Guns/<GunId>/ with their file names (tools/unreal/import_guns.py).
	static const TMap<FName, FString> Calibers = {
		{TEXT("Pistol_M9"), TEXT("9mm")},
		{TEXT("Pistol_1911"), TEXT("45ACP")},
		{TEXT("Rifle_AK"), TEXT("762x39")},
		{TEXT("Rifle_FAL"), TEXT("762x51")},
		{TEXT("Carbine_AR"), TEXT("556")},
		{TEXT("Rifle_M16"), TEXT("556x45")},
		{TEXT("Pistol_G17"), TEXT("9mm")},
		{TEXT("Rifle_Mosin"), TEXT("762x54R")},
		{TEXT("Rifle_SKS"), TEXT("762x39")},
		{TEXT("Rifle_Lever"), TEXT("3030")},
	};
	const FString Id = D->GunId.ToString();
	const FString Folder = FString::Printf(TEXT("/Game/Guns/%s/"), *Id);
	auto Load = [&Folder](const FString& Name) -> UObject*
	{
		const FString Path = Folder + Name + TEXT(".") + Name;
		return StaticLoadObject(UObject::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	if (!D->GunMesh)
	{
		D->GunMesh = Cast<USkeletalMesh>(Load(TEXT("SK_") + Id));
	}
	if (!D->MagazineMesh)
	{
		D->MagazineMesh = Cast<UStaticMesh>(Load(TEXT("SM_") + Id + TEXT("_Mag")));
		if (!D->MagazineMesh && D->bFixedMagazine)
		{
			// fixed-magazine rifles: the piece the hand carries to the gun is the stripper clip
			D->MagazineMesh = Cast<UStaticMesh>(Load(TEXT("SM_") + Id + TEXT("_Clip")));
		}
	}
	if (!D->ClipLoadedMesh && D->bFixedMagazine && D->ClipRounds > 0)
	{
		D->ClipLoadedMesh = Cast<UStaticMesh>(Load(TEXT("SM_") + Id + TEXT("_ClipLoaded")));
	}
	if (const FString* Cal = Calibers.Find(D->GunId))
	{
		if (!D->RoundMesh)
		{
			D->RoundMesh = Cast<UStaticMesh>(Load(TEXT("SM_Round_") + *Cal));
		}
		if (!D->CasingMesh)
		{
			D->CasingMesh = Cast<UStaticMesh>(Load(TEXT("SM_Casing_") + *Cal));
		}
	}
	// Sounds made by tools/audio/gen_gun_audio.py and imported by tools/unreal/import_fx.py:
	// /Game/Audio/Guns/<GunId>/SW_<GunId>_<Layer>_01, _02, ...
	const FString SoundFolder = FString::Printf(TEXT("/Game/Audio/Guns/%s/"), *Id);
	auto LoadSet = [&SoundFolder, &Id](TArray<TObjectPtr<USoundBase>>& Out, const TCHAR* Layer)
	{
		if (Out.Num() > 0)
		{
			return;
		}
		for (int32 i = 1; i <= 16; ++i)
		{
			const FString Name = FString::Printf(TEXT("SW_%s_%s_%02d"), *Id, Layer, i);
			const FString Path = SoundFolder + Name + TEXT(".") + Name;
			USoundBase* S = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
			if (!S)
			{
				break;
			}
			Out.Add(S);
		}
	};
	LoadSet(D->ShotSounds, TEXT("Shot"));
	LoadSet(D->TailSounds, TEXT("Tail"));
	LoadSet(D->MechSounds, TEXT("Mech"));
	static const TCHAR* HandlingNames[] = { TEXT("SlideBack"), TEXT("SlideForward"), TEXT("SlideLock"), TEXT("SlideSeat"),
		TEXT("ChargeBack"), TEXT("BoltForward"), TEXT("BoltLock"), TEXT("DryFire"), TEXT("Decock"), TEXT("SafetyClick"),
		TEXT("MagRelease"), TEXT("MagIn"), TEXT("MagBump"), TEXT("MagTap"), TEXT("MagPouch"), TEXT("Draw"), TEXT("Holster") };
	for (const TCHAR* HName : HandlingNames)
	{
		if (D->HandlingSounds.Contains(HName))
		{
			continue;
		}
		TArray<TObjectPtr<USoundBase>> Found;
		LoadSet(Found, HName);
		if (Found.Num() > 0)
		{
			D->HandlingSounds.Add(HName).Sounds = MoveTemp(Found);
		}
	}

	UE_LOG(LogHoldover, Log, TEXT("Gun art for %s: model %s, magazine %s, sounds %d shot / %d tail / %d action / %d handling"), *Id,
		D->GunMesh ? TEXT("imported") : TEXT("missing (gray stand-in)"),
		D->MagazineMesh ? TEXT("imported") : TEXT("missing"),
		D->ShotSounds.Num(), D->TailSounds.Num(), D->MechSounds.Num(), D->HandlingSounds.Num());
}
