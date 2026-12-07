#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HoldoverAmbience.generated.h"

class AHoldoverEnvironment;
class UAudioComponent;
class UReverbEffect;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
struct FHoldoverEnvState;

/** One kind of bird: when it sings, how often, how far away and how high. */
USTRUCT(BlueprintType)
struct FHoldoverBirdSpecies
{
	GENERATED_BODY()

	/** Sound set: /Game/Audio/Ambience/Birds/SW_Bird_<Name>_NN. */
	UPROPERTY(EditAnywhere, Category = "Bird") FString Name;
	/** How much it sings at dawn, in the day, at dusk and at night (0..1). */
	UPROPERTY(EditAnywhere, Category = "Bird") float Dawn = 1.f;
	UPROPERTY(EditAnywhere, Category = "Bird") float Day = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Bird") float Dusk = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Bird") float Night = 0.f;
	/** Seconds between songs within a bout. */
	UPROPERTY(EditAnywhere, Category = "Bird") FVector2D Gap = FVector2D(4.f, 9.f);
	/** Songs in a bout. */
	UPROPERTY(EditAnywhere, Category = "Bird") FIntPoint Bout = FIntPoint(4, 12);
	/** Seconds of silence between bouts (the bird feeds, or moves). */
	UPROPERTY(EditAnywhere, Category = "Bird") FVector2D Rest = FVector2D(30.f, 120.f);
	/** Metres from the listener. */
	UPROPERTY(EditAnywhere, Category = "Bird") FVector2D Distance = FVector2D(20.f, 80.f);
	/** Metres above the ground. */
	UPROPERTY(EditAnywhere, Category = "Bird") FVector2D Height = FVector2D(3.f, 15.f);
	UPROPERTY(EditAnywhere, Category = "Bird") float Volume = 1.f;
	/** How strongly gunfire silences it (0 = not at all, 1 = the last to sing again). */
	UPROPERTY(EditAnywhere, Category = "Bird") float Shyness = 0.6f;
	/** Picked as one of the birds that scold or call out after gunfire. */
	UPROPERTY(EditAnywhere, Category = "Bird") bool bAlarm = false;
};

/**
 * The sounds of the woods, driven by the environment (time of day, weather, the shared wind, gunfire):
 *  - wind through the crowns: a bed that swells with the gusts above you, plus rustling trees around you that each
 *    follow the gust at their own place, so you hear a gust come through the trees from upwind and pass;
 *    a gust's roar ahead of it, creaking trunks in strong wind;
 *  - birds that hold territories around the range and sing in bouts from a perch: a dawn chorus, different
 *    species through the day, owls and whip-poor-wills at night; gunfire silences them (the shy ones longest),
 *    scares up wings and sets off scolding calls;
 *  - insects: cicadas swelling in the afternoon heat, crickets and katydids from dusk;
 *  - small life: a squirrel in the leaves, a fly passing your ear, a mosquito at dusk;
 *  - distance: a highway far off, a light plane crossing, another range's shots, a dog;
 *  - rain on the leaves and drumming on the shelter roof when you stand under it, drips long after it stops,
 *    thunder that arrives as long after the flash as the strike is far away.
 * Recordings live in /Game/Audio/Ambience/<Set>/SW_<Name>_NN (tools/audio/make_ambience_audio.py,
 * sources and licences in docs/ASSETS.md); anything missing is simply silent.
 */
UCLASS(Config = Game, ClassGroup = (Holdover))
class HOLDOVER_API UHoldoverAmbience : public UActorComponent
{
	GENERATED_BODY()

public:
	UHoldoverAmbience();

	void Start(AHoldoverEnvironment* InEnv);
	void OnGunshot(const FVector& Where);
	void QueueThunder(float DelaySeconds, float DistanceKm, const FVector& Direction);

	/** For the check recordings: three shots' worth of reaction at this many seconds from now. */
	void ScheduleTestShots(float InSeconds) { TestShotsAt = InSeconds; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ---------- Mix (1 = as designed) ----------

	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float Volume = 1.f;
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float WindVolume = 1.f;
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float BirdVolume = 1.5f;
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float InsectVolume = 1.f;
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float RainVolume = 1.f;
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float DistantVolume = 1.f;
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float ThunderVolume = 1.35f;

	/** Soft forest echo on the sounds placed in the world (birds, trees, critters). 0 = off. */
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float ForestReverb = 0.6f;

	/** How many birds hold territories around the range at once. */
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") int32 BirdCount = 9;

	/** Rustling trees placed around the listener. */
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") int32 TreeVoices = 6;

	/** Minutes between distant events (planes, shots from another range, a dog), on average. */
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") float DistantEventMinutes = 2.5f;

	/** Eastern-US summer woods (July). Filled in the constructor; can be replaced in config. */
	UPROPERTY(Config, EditAnywhere, Category = "Ambience") TArray<FHoldoverBirdSpecies> Species;

private:
	struct FLoop
	{
		TObjectPtr<UAudioComponent> Comp;
		float Volume = 0.f;   // current (smoothed)
		float Filter = 20000.f;
		bool bPlaying = false;
	};

	struct FBird
	{
		int32 Species = INDEX_NONE;
		FVector Perch = FVector::ZeroVector;
		float Next = 0.f;       // seconds until it sings (or until the rest ends)
		int32 SongsLeft = 0;    // in this bout
		int32 LastVariant = -1;
	};

	/** Bird songs now playing, so a gunshot can cut them off. */
	TArray<TWeakObjectPtr<UAudioComponent>> BirdSongs;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> LastSpawned;

	struct FTreeVoice
	{
		TObjectPtr<UAudioComponent> Comp;
		FVector Spot = FVector::ZeroVector;
		float Volume = 0.f;
	};

	struct FTimed
	{
		float At = 0.f;
		int32 Kind = 0;        // 0 thunder, 1 alarm call, 2 wing flush, 3 test shot
		float Km = 0.f;
		FVector Dir = FVector::ZeroVector;
	};

	struct FMover
	{
		TWeakObjectPtr<UAudioComponent> Comp;
		FVector From, To;
		float T = 0.f, Duration = 1.f;
	};

	AHoldoverEnvironment* Env = nullptr;

	// Beds
	FLoop WindBed, WindStrong, Cicadas, NightInsects, RainLight, RainHeavy, RainRoof, Traffic, ForestAir;
	TArray<FTreeVoice> Trees;
	FVector TreeCentre = FVector::ZeroVector;
	float CicadaSwell = 0.f;

	// Birds and one-shots
	TArray<FBird> Birds;
	TArray<FTimed> Timed;
	TArray<FMover> Movers;
	float NextGustSound = 3.f, NextCreak = 20.f, NextCritter = 30.f, NextFly = 40.f, NextDistant = 60.f, NextDrip = 1.f;
	float NextWoodpecker = 90.f;
	float LastFlush = -1000.f;
	float Clock = 0.f;
	float TestShotsAt = -1.f;
	float LastGustUpwind = 0.5f;
	TMap<FString, int32> LastPick;

	/** Keeps the looping sounds alive. */
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Owned;

	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> NatureAtt;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> FarAtt;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> RoofAtt;
	UPROPERTY(Transient) TObjectPtr<USoundConcurrency> NatureConc;
	UPROPERTY(Transient) TObjectPtr<UReverbEffect> Reverb;

	void MakeSettings();
	void StartLoop(FLoop& L, const TCHAR* Set, const TCHAR* Prefix, bool b3D = false);
	void Drive(FLoop& L, float Target, float DeltaTime, float Filter = 20000.f, float FadeSeconds = 2.f);

	void UpdateWind(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateBirds(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateInsects(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateRain(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateLife(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateDistant(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateTimed(const FHoldoverEnvState& S, float DeltaTime);
	void UpdateMovers(float DeltaTime);

	float SpeciesActivity(const FHoldoverBirdSpecies& Sp, const FHoldoverEnvState& S) const;
	void PlaceBird(FBird& B, const FHoldoverEnvState& S);
	FVector AroundListener(const FHoldoverEnvState& S, float MinM, float MaxM, float HeightMinM, float HeightMaxM) const;
	float GroundZ(const FVector& At) const;

	/** Plays one recording from a set at a place (or 2D when Att is null). Returns false when the set is empty. */
	bool PlayOne(const FString& Set, const FString& Prefix, const FVector& Where, float Vol, float PitchSpread = 0.03f,
		USoundAttenuation* Att = nullptr, float LowPass = 0.f);
	void PlayMoving(const FString& Set, const FString& Prefix, const FVector& From, const FVector& To, float Seconds, float Vol, USoundAttenuation* Att);
	float Mix() const; // the menu's ambience volume x Volume
};
