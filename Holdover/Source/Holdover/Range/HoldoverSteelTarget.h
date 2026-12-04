#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/HoldoverBulletReceiver.h"
#include "HoldoverSteelTarget.generated.h"

class UPhysicalMaterial;
class UPrimitiveComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USoundBase;

/** What kind of steel this is. */
UENUM(BlueprintType)
enum class EHoldoverSteelKind : uint8
{
	/** Plates hanging on two chains each from a pipe between two posts. They swing back and twist when hit, then settle. */
	HangingPlates,
	/** An IPSC-style popper on a hinged base. Falls back only when a hit is strong enough and high enough (it is calibrated). */
	Popper,
	/** A rack of round plates in a row, each on its own hinge. A hit plate flips back and stays down. */
	PlateRack
};

/** Shape of a hanging plate. */
UENUM(BlueprintType)
enum class EHoldoverPlateShape : uint8
{
	Round,
	Rectangle
};

/**
 * Steel targets: hanging plates, poppers and plate racks. Every moving plate is a rigid body turning about one
 * fixed axis (the chain bar or the hinge), simulated here with real masses, so a hit reacts to the bullet's
 * momentum and to where it hits: a rifle swings a plate far more than a pistol, a far plate is hit by a slower
 * bullet, and a popper hit low in the body may rock and stay up. The plates are painted AR500 steel (surface
 * "Steel", SurfaceType2); bullet marks, the ping and fragments come from the impact effects.
 * The actor's +X faces the shooter, like the paper targets.
 */
UCLASS()
class HOLDOVER_API AHoldoverSteelTarget : public AActor, public IHoldoverBulletReceiver
{
	GENERATED_BODY()

public:
	AHoldoverSteelTarget();

	// IHoldoverBulletReceiver
	virtual bool ReceiveBulletHit(const FHoldoverBulletImpact& Impact, float& OutExitVelocityScale) override;

	virtual void Tick(float DeltaSeconds) override;

	/** Stands fallen poppers and plates back up (they swing up into place), stops any swinging. */
	void ResetSteel();

	/** Number of plates (hanging plates, rack plates; a popper has 1). */
	int32 NumPlates() const { return Pieces.Num(); }

	/** True when plate Index is lying down (popper or rack plate). Hanging plates never go down. */
	bool IsPlateDown(int32 Index) const;

	/** Hits per plate since the last reset. */
	int32 GetPlateHits(int32 Index) const { return Pieces.IsValidIndex(Index) ? Pieces[Index].Hits : 0; }

	/** World position of the middle of plate Index's face (a popper's head), as it hangs or stands now. */
	FVector GetPlateAimPoint(int32 Index) const;

	/** World position of the hinge or chain bar plate Index turns about. */
	FVector GetPlatePivot(int32 Index) const;

	/**
	 * Optional: world height of the ground at a world position, set by the range before spawning. Poppers then sit
	 * their base plate on sloping ground, on wooden sleepers where the ground drops away, instead of sinking into it.
	 */
	TFunction<float(const FVector&)> GroundHeightAt;

	/** Short name for the scoring monitor, e.g. "Poppers 15 m". Set by the range. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel")
	FString Label;

	/** Distance from the firing line in metres (for the monitor). Set by the range. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel")
	float DistanceM = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel")
	EHoldoverSteelKind Kind = EHoldoverSteelKind::HangingPlates;

	// ---------------- Hanging plates ----------------

	/** Plate sizes in cm, left to right as the shooter sees them (round: diameter; rectangle: width, height in Plate Heights). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging")
	TArray<float> PlateSizes = { 20.3f, 25.4f, 30.5f };

	/** Rectangle plates only: heights in cm, same order as Plate Sizes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging")
	TArray<float> PlateHeights;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging")
	EHoldoverPlateShape PlateShape = EHoldoverPlateShape::Round;

	/** Centre-to-centre spacing between hanging plates, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging")
	float PlateSpacing = 55.f;

	/** Height of the chain bar above the ground, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging")
	float BarHeight = 150.f;

	/** Chain length from the bar to the top of the plate, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging")
	float ChainLength = 22.f;

	/** How fast a swing dies away (1/s). Air and the chain links rubbing on the bar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging", meta = (ClampMin = "0"))
	float SwingDamping = 0.35f;

	/** How fast a twist dies away (1/s). The two chains wind and unwind. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Hanging", meta = (ClampMin = "0"))
	float TwistDamping = 0.9f;

	// ---------------- Popper ----------------

	/** Poppers standing side by side in this group. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Popper")
	int32 PopperCount = 1;

	/** Centre-to-centre spacing between poppers, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Popper")
	float PopperSpacing = 100.f;

	/** Height of the popper from the hinge to the top of the head, cm (an IPSC popper is 85 cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Popper")
	float PopperHeight = 85.f;

	/** Head diameter, cm (IPSC popper: 30 cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Popper")
	float PopperHeadDiameter = 30.f;

	/**
	 * Calibration, like a real popper: the bullet momentum (newton-seconds, bullet mass x speed) that, striking the
	 * middle of the head, just knocks it down. 2.3 is a light 9 mm load; anything weaker or lower on the body may
	 * leave it standing. Rack plates use Rack Calibration.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Popper", meta = (ClampMin = "0.2"))
	float PopperCalibrationNs = 2.3f;

	// ---------------- Plate rack ----------------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Rack")
	int32 RackPlates = 6;

	/** Rack plate diameter, cm (8 inch). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Rack")
	float RackPlateDiameter = 20.3f;

	/** Centre-to-centre spacing on the rack, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Rack")
	float RackSpacing = 30.f;

	/** Height of the plate centres above the ground, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Rack")
	float RackPlateHeight = 105.f;

	/** Momentum (N s) at the plate centre that just tips a rack plate over. Rack plates fall easily. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel|Rack", meta = (ClampMin = "0.2"))
	float RackCalibrationNs = 1.2f;

	// ---------------- All steel ----------------

	/** AR500 plate thickness, cm (3/8 inch). Sets each plate's mass. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel")
	float PlateThickness = 0.95f;

	/**
	 * Share of the bullet's momentum the plate takes. Lead splashes outward and some fragments fly back toward the
	 * shooter, so a bit more than the bullet's own momentum is given to the plate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel", meta = (ClampMin = "0", ClampMax = "2"))
	float MomentumTransfer = 1.15f;

	/** How much of the speed is kept when a falling plate hits its stop or the ground (0 = dead stop). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel", meta = (ClampMin = "0", ClampMax = "1"))
	float StopBounce = 0.28f;

	/** Paint colour of the plates. Ranges repaint steel white so hits show as grey lead splashes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel")
	FLinearColor PaintColor = FLinearColor(0.70f, 0.70f, 0.67f);

	/** Seconds a popper or rack plate takes to swing back up on reset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel")
	float ResetTime = 0.7f;

	/** Volume of the steel's own motion sounds (chains, hinge, falling). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Steel")
	float SoundVolume = 1.f;

protected:
	virtual void BeginPlay() override;

private:
	/** One rigid plate turning about one axis. All vectors in the actor's local space, in cm, at angle 0. */
	struct FPiece
	{
		TObjectPtr<USceneComponent> Pivot;               // turns about Axis
		TObjectPtr<USceneComponent> TwistPivot;          // hanging plates: turns about Z under the swing
		TArray<TObjectPtr<UPrimitiveComponent>> Hittable; // the painted steel the bullets react to
		FVector PivotPos = FVector::ZeroVector;          // where the axis passes through
		FVector Axis = FVector::YAxisVector;             // positive angle = the plate moves downrange
		FVector CoM = FVector::ZeroVector;               // centre of mass relative to the pivot (cm)
		FVector Centre = FVector::ZeroVector;            // centre of the face relative to the pivot (cm, for the monitor)
		float MassKg = 1.f;
		float Inertia = 1.f;          // kg m^2 about Axis
		float TwistInertia = 0.f;     // kg m^2 about the vertical axis (hanging plates)
		float TwistStiffness = 0.f;   // N m per radian of twist (two chains)
		float Angle = 0.f;            // rad
		float Rate = 0.f;             // rad/s
		float Twist = 0.f;            // rad
		float TwistRate = 0.f;        // rad/s
		float RestAngle = 0.f;        // where it sits at rest (poppers lean slightly toward the shooter on their stop)
		float MinAngle = -1.4f;       // stops
		float MaxAngle = 1.4f;
		float DownAngle = 1.f;        // beyond this it counts as down
		bool bHinged = false;         // popper or rack plate (falls); else hanging
		bool bDown = false;
		bool bAsleep = true;
		bool bResetting = false;
		float ResetFrom = 0.f;
		float ResetT = 0.f;
		float LastClank = -10.f;
		int32 Hits = 0;
	};

	void Build();
	void BuildHanging();
	void BuildPopper(float Y);
	void BuildRack();

	/** Adds a painted or bare steel part to a piece (or the stand when Parent is the root). */
	UStaticMeshComponent* Part(USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FRotator& Rot,
		const FVector& Size, const FLinearColor& Color, bool bBulletsHit, bool bSteel);

	/** Hinge piece set-up shared by the popper and rack plates. Computes the forward lean that calibrates it. */
	void CalibrateHinged(FPiece& P, float CalibrationNs, const FVector& CalibrationPoint);

	/** Gravity torque about the piece axis at angle A (N m). */
	float GravityTorque(const FPiece& P, float A) const;

	FQuat PieceRotation(const FPiece& P) const;
	void ApplyPose(FPiece& P);
	bool StepPiece(FPiece& P, float Dt);

	void PlayClank(FPiece& P, float Speed, bool bOnGround);
	void PlayChains(const FPiece& P, float Strength);
	void PlayMotion(const TArray<TObjectPtr<USoundBase>>& Set, int32& Last, const FVector& Where, float Volume, float Pitch);

	UPROPERTY(VisibleAnywhere, Category = "Steel")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> SteelPhys;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> AllParts;

	TArray<FPiece> Pieces;
	bool bBuilt = false;

	int32 LastChain = -1;
	int32 LastClankSound = -1;
	int32 LastFall = -1;
};
