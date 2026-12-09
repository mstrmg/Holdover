#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapons/HoldoverAttachmentCatalog.h"
#include "HoldoverGunAttachments.generated.h"

class AHoldoverGun;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class USoundBase;
struct FHoldoverMuzzleMods;
struct FHoldoverBulletSpec;

/**
 * What is fitted to one gun (optic and its mount, suppressor, ammo) and everything it changes:
 *
 * - Parts: the meshes, on the right bone (a pistol's optic rides the slide, a pistol can rides the barrel), drawn in
 *   first person with a shadow copy, like the gun.
 * - Aiming: the optic's axis becomes the sight line; a prism needs the eye at its eye relief, so the gun comes back.
 * - Red dot: the dot is drawn on the lens where the optic's axis points in the world (collimated: only the gun's
 *   direction matters, not where the eye is), dot size from its MOA and the field of view.
 * - Prism: a scene capture looks along the axis; the rear lens shows it magnified, with the etched reticle, the field
 *   stop and the scope shadow when the eye is off the axis or at the wrong distance.
 * - Suppressor: quieter shot layers (the bullet's crack stays when it is supersonic), first round pop, almost no flash,
 *   lazy smoke, gas from the port, faster cycling and ejection, softer recoil, point of impact shift, heat (steam,
 *   shimmer, glow).
 * - Ammo: the load the magazines are filled with; heavier or faster loads kick harder.
 *
 * Lens and heat materials come from tools/unreal/import_attachments.py; without them the parts still show and every
 * effect except the lens pictures still works.
 */
UCLASS(ClassGroup = (Holdover))
class HOLDOVER_API UHoldoverGunAttachments : public UActorComponent
{
	GENERATED_BODY()

public:
	UHoldoverGunAttachments();

	/** Fits a loadout: removes the old parts, adds the new ones and sets every effect. Call after the gun's InitGun. */
	void Apply(const FHoldoverGunLoadout& InLoadout);

	const FHoldoverGunLoadout& GetLoadout() const { return Loadout; }
	const FHoldoverOpticDef* GetOptic() const { return Optic; }
	const FHoldoverSuppressorDef* GetSuppressor() const { return Suppressor; }

	/** The optic's sight line in the gun's own space (rest pose). False with iron sights. */
	bool GetOpticLineLocal(FVector& OutRear, FVector& OutFront) const;

	/** Eye relief the optic needs, cm (0: any). */
	float GetOpticEyeRelief() const;

	/** Distance the fitted optic is zeroed at, metres (0: the gun's own iron sight zero). */
	float GetOpticZeroMeters() const;

	/** The load chosen for this gun (the gun's default if none). */
	FName GetAmmoLoadId() const;

	// ---------- Per-shot hooks, called by the gun ----------

	/** Fills the flash and smoke changes for this shot. Returns true when a suppressor is fitted. */
	bool MakeMuzzleMods(FHoldoverMuzzleMods& Out) const;

	/** Plays this shot's sounds if a suppressor changes them. False: play the gun's normal shot. */
	bool PlayShotSounds(const FHoldoverBulletSpec& Load);

	/** Bookkeeping after each shot (heat, first round pop timer). */
	void NotifyShot();

	float GetCycleScale() const { return Suppressor ? Suppressor->CycleScale : 1.f; }
	float GetEjectScale() const { return Suppressor ? Suppressor->EjectScale : 1.f; }
	float GetRecoilScale() const { return Suppressor ? Suppressor->RecoilScale : 1.f; }

	/** Extra weight at the front of the gun, grams (for sway). */
	float GetAddedWeightGrams() const;

	/** Suppressor temperature above the air, degrees C. */
	float GetHeat() const { return Heat; }

	/** Called by the gun every frame before it poses its bones (folds a flip-up sight away under an optic). */
	void BeforeGunVisuals();

	/** Called by the gun every frame after it posed its bones: parts on moving bones, lens pictures, heat. */
	void AfterGunVisuals(float DeltaSeconds);

	virtual void OnUnregister() override;

	// ---------- Tuning ----------

	/** Seconds without a shot before the can is full of fresh air again (first round pop). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Suppressor", meta = (ClampMin = "1"))
	float FirstRoundPopSeconds = 25.f;

	/** Volume of the bullet's crack layer (supersonic loads through a can). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Suppressor", meta = (ClampMin = "0"))
	float CrackVolume = 0.9f;

	/** Can temperature (above the air) where it starts to steam and shimmer, and where it starts to glow, degrees C. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Suppressor")
	float SteamFromHeat = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Suppressor")
	float GlowFromHeat = 450.f;

	/** Red dot brightness (emissive strength of the dot; daylight needs a lot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Optic", meta = (ClampMin = "0"))
	float DotBrightness = 60.f;

	/** Red dot colour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Optic")
	FLinearColor DotColor = FLinearColor(1.f, 0.05f, 0.02f);

	/** Brightness of the picture through the prism (1 = the light a real prism lets through). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Optic", meta = (ClampMin = "0"))
	float ScopeBrightness = 0.88f;

	/** Reticle illumination brightness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Optic", meta = (ClampMin = "0"))
	float ReticleBrightness = 8.f;

	/** Size of the picture rendered for the prism, pixels (square). 768 is sharp at 1080p; 512 is cheaper. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Optic", meta = (ClampMin = "128", ClampMax = "2048"))
	int32 ScopeResolution = 768;

	/** The prism only renders its picture when the eye is this close to its rear lens, cm (saves the cost at low ready). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Optic", meta = (ClampMin = "5"))
	float ScopeRenderDistance = 30.f;

	/** How far the gun may come back toward the eye for a prism's eye relief, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachments|Optic", meta = (ClampMin = "0", ClampMax = "15"))
	float MaxEyeReliefPull = 8.f;

private:
	AHoldoverGun* Gun() const;
	void ClearParts();
	/** Adds a part (visible and shadow copy). Transform is in the gun mesh's component space; Bone is what it rides on. */
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, const FTransform& InMeshSpace, FName Bone);
	FTransform BoneRelative(const FTransform& InMeshSpace, FName Bone) const;
	FVector MeshToGun(const FVector& InMeshSpace) const;
	void SetupLenses(UStaticMeshComponent* Comp);
	void SetupScope();
	void UpdateOptic(float Dt);
	void UpdateHeat(float Dt);
	void LoadSuppressedSounds();

	FHoldoverGunLoadout Loadout;
	const FHoldoverOpticDef* Optic = nullptr;
	const FHoldoverSuppressorDef* Suppressor = nullptr;
	const FHoldoverMountDef* Mount = nullptr;

	/** Optic origin in mesh space (rest pose), the bone it rides on. */
	FVector OpticOrigin = FVector::ZeroVector;
	FName OpticBone;
	/** Muzzle in mesh space. */
	FVector MuzzleMesh = FVector::ZeroVector;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> OpticComp;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> CanComp;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> DotMIDs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ScopeMIDs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HeatMIDs;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> ScopeCapture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> ScopeTarget;

	/** Heat shimmer card above the can. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> HazeComp;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HazeMID;

	// Suppressed sound sets (empty until imported).
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> ShotSup;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> ShotSupPop;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> TailSup;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> Crack;
	int32 LastShot = -1, LastPop = -1, LastTail = -1, LastCrack = -1, LastMech = -1;

	float Heat = 0.f;
	double HeatTime = 0.0;
	float LastShotTime = -1000.f;
	bool bPopThisShot = false;
	float WispTimer = 0.f;
	bool bFolded = false;
};
