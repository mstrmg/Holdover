#include "Environment/HoldoverAmbience.h"

#include "Audio/HoldoverAudio.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Environment/HoldoverEnvironment.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundWave.h"

// The settings menu's volume groups, when that work is in the build.
#if __has_include("Settings/HoldoverUserSettings.h")
#include "Settings/HoldoverUserSettings.h"
#define HOLDOVER_HAS_SOUND_GROUPS 1
#else
#define HOLDOVER_HAS_SOUND_GROUPS 0
#endif

namespace
{
	FHoldoverBirdSpecies Bird(const TCHAR* Name, float Dawn, float Day, float Dusk, float Night, FVector2D Gap, FIntPoint Bout,
		FVector2D Rest, FVector2D Dist, FVector2D Height, float Vol, float Shy, bool bAlarm = false)
	{
		FHoldoverBirdSpecies S;
		S.Name = Name; S.Dawn = Dawn; S.Day = Day; S.Dusk = Dusk; S.Night = Night; S.Gap = Gap; S.Bout = Bout; S.Rest = Rest;
		S.Distance = Dist; S.Height = Height; S.Volume = Vol; S.Shyness = Shy; S.bAlarm = bAlarm;
		return S;
	}

	float Rand(const FVector2D& R) { return FMath::FRandRange(R.X, R.Y); }
	// 0 at A, 1 at B, smooth between; works for falling ranges too (A > B), which FMath::SmoothStep does not.
	float AmbSmooth(float A, float B, float X) { return A <= B ? FMath::SmoothStep(A, B, X) : 1.f - FMath::SmoothStep(B, A, X); }
}

UHoldoverAmbience::UHoldoverAmbience()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	// Birds of an eastern deciduous forest in July (New Jersey). Songs per bout, gaps and rests follow how each species
	// actually sings: the vireo repeats short phrases all day long, even in the midday heat; the wood thrush's flute is
	// the sound of dawn and dusk; the pewee keeps singing into twilight; owls and whip-poor-wills own the night.
	//                Name             dawn  day   dusk  night  gap (s)        songs     rest (s)          dist (m)          height (m)       vol  shy  alarm
	Species.Add(Bird(TEXT("WoodThrush"), 1.0f, 0.3f, 1.0f, 0.0f, { 4.f, 9.f },  { 6, 16 },  { 40.f, 140.f },  { 25.f, 90.f },  { 3.f, 12.f },  0.9f, 0.7f));
	Species.Add(Bird(TEXT("Vireo"),      0.8f, 1.0f, 0.4f, 0.0f, { 1.6f, 3.2f }, { 10, 40 }, { 25.f, 80.f },   { 20.f, 70.f },  { 10.f, 22.f }, 0.75f, 0.4f));
	Species.Add(Bird(TEXT("Cardinal"),   1.0f, 0.5f, 0.6f, 0.0f, { 4.f, 10.f }, { 4, 12 },  { 40.f, 150.f },  { 20.f, 80.f },  { 4.f, 12.f },  0.9f, 0.5f, true));
	Species.Add(Bird(TEXT("Wren"),       0.9f, 0.6f, 0.4f, 0.0f, { 5.f, 10.f }, { 3, 8 },   { 40.f, 180.f },  { 15.f, 60.f },  { 0.5f, 4.f },  1.0f, 0.3f, true));
	Species.Add(Bird(TEXT("Chickadee"),  0.6f, 0.5f, 0.3f, 0.0f, { 3.f, 8.f },  { 2, 6 },   { 40.f, 200.f },  { 10.f, 50.f },  { 2.f, 10.f },  0.8f, 0.3f, true));
	Species.Add(Bird(TEXT("Towhee"),     0.7f, 0.4f, 0.3f, 0.0f, { 5.f, 9.f },  { 4, 10 },  { 60.f, 200.f },  { 20.f, 70.f },  { 0.3f, 3.f },  0.85f, 0.6f));
	Species.Add(Bird(TEXT("Pewee"),      1.0f, 0.6f, 0.8f, 0.0f, { 6.f, 14.f }, { 5, 20 },  { 60.f, 180.f },  { 25.f, 80.f },  { 10.f, 20.f }, 0.7f, 0.6f));
	Species.Add(Bird(TEXT("Dove"),       0.6f, 0.3f, 0.2f, 0.0f, { 12.f, 20.f },{ 2, 5 },   { 120.f, 400.f }, { 40.f, 120.f }, { 4.f, 15.f },  0.7f, 0.8f));
	Species.Add(Bird(TEXT("BlueJay"),    0.3f, 0.3f, 0.1f, 0.0f, { 2.f, 6.f },  { 2, 5 },   { 120.f, 400.f }, { 30.f, 100.f }, { 5.f, 15.f },  0.9f, 0.2f, true));
	Species.Add(Bird(TEXT("Crow"),       0.4f, 0.4f, 0.2f, 0.0f, { 1.f, 3.f },  { 3, 8 },   { 200.f, 500.f }, { 100.f, 300.f },{ 15.f, 25.f }, 1.0f, 0.2f, true));
	Species.Add(Bird(TEXT("Owl"),        0.2f, 0.0f, 0.3f, 1.0f, { 10.f, 25.f },{ 1, 4 },   { 300.f, 900.f }, { 80.f, 250.f }, { 8.f, 18.f },  1.0f, 0.9f));
	Species.Add(Bird(TEXT("Whippoorwill"),0.6f, 0.0f, 1.0f, 0.5f, { 1.0f, 1.4f },{ 20, 80 }, { 120.f, 600.f }, { 60.f, 200.f }, { 0.5f, 3.f },  0.9f, 0.9f));
}

float UHoldoverAmbience::Mix() const
{
	float G = Volume;
#if HOLDOVER_HAS_SOUND_GROUPS
	G *= HoldoverAudio::GroupVolume(EHoldoverSoundGroup::Ambience);
#endif
	return G;
}

void UHoldoverAmbience::MakeSettings()
{
	// Birds, trees and critters: natural fall-off over 150 m, losing their highs to distance and leaves.
	NatureAtt = NewObject<USoundAttenuation>(this, TEXT("HoldoverNatureAttenuation"));
	{
		FSoundAttenuationSettings& S = NatureAtt->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		S.AttenuationShape = EAttenuationShape::Sphere;
		S.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);
		S.FalloffDistance = 25000.f;
		S.dBAttenuationAtMax = -50.f;
		S.bAttenuateWithLPF = true;
		S.LPFRadiusMin = 1500.f;
		S.LPFRadiusMax = 15000.f;
		S.LPFFrequencyAtMin = 20000.f;
		S.LPFFrequencyAtMax = 3500.f;
		S.bEnableReverbSend = ForestReverb > 0.f;
		S.ReverbWetLevelMin = 0.15f * ForestReverb;
		S.ReverbWetLevelMax = 0.7f * ForestReverb;
		S.ReverbDistanceMin = 500.f;
		S.ReverbDistanceMax = 15000.f;
	}
	// Far things (a plane, another range, thunder rolling): kilometres.
	FarAtt = NewObject<USoundAttenuation>(this, TEXT("HoldoverFarAttenuation"));
	{
		FSoundAttenuationSettings& S = FarAtt->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		S.AttenuationShapeExtents = FVector(20000.f, 0.f, 0.f);
		S.FalloffDistance = 300000.f;
		S.dBAttenuationAtMax = -30.f;
		S.bAttenuateWithLPF = true;
		S.LPFRadiusMin = 20000.f;
		S.LPFRadiusMax = 300000.f;
		S.LPFFrequencyAtMin = 6000.f;
		S.LPFFrequencyAtMax = 1200.f;
		S.bEnableReverbSend = ForestReverb > 0.f;
		S.ReverbWetLevelMin = 0.5f * ForestReverb;
		S.ReverbWetLevelMax = 0.9f * ForestReverb;
	}
	// The roof's drumming: loud right under it, muffled a few metres away.
	RoofAtt = NewObject<USoundAttenuation>(this, TEXT("HoldoverRoofAttenuation"));
	{
		FSoundAttenuationSettings& S = RoofAtt->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		S.AttenuationShapeExtents = FVector(150.f, 0.f, 0.f);
		S.FalloffDistance = 3000.f;
		S.dBAttenuationAtMax = -40.f;
		S.bAttenuateWithLPF = true;
		S.LPFRadiusMin = 200.f;
		S.LPFRadiusMax = 2000.f;
		S.LPFFrequencyAtMin = 20000.f;
		S.LPFFrequencyAtMax = 2500.f;
		S.SpatializationAlgorithm = ESoundSpatializationAlgorithm::SPATIALIZATION_Default;
		S.NonSpatializedRadiusStart = 400.f; // under the roof it is all around you
		S.NonSpatializedRadiusEnd = 150.f;
		S.NonSpatializedRadiusMode = ENonSpatializedRadiusSpeakerMapMode::OmniDirectional;
	}
	NatureConc = NewObject<USoundConcurrency>(this, TEXT("HoldoverNatureConcurrency"));
	NatureConc->Concurrency.MaxCount = 20;
	NatureConc->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopQuietest;

	if (ForestReverb > 0.f)
	{
		// A summer forest: no walls, lots of leaves. A short, soft, diffuse tail with the highs eaten by foliage.
		Reverb = NewObject<UReverbEffect>(this, TEXT("HoldoverForestReverb"));
		Reverb->Density = 0.35f;
		Reverb->Diffusion = 0.85f;
		Reverb->Gain = 0.3f;
		Reverb->GainHF = 0.45f;
		Reverb->DecayTime = 1.4f;
		Reverb->DecayHFRatio = 0.45f;
		Reverb->ReflectionsGain = 0.05f;
		Reverb->ReflectionsDelay = 0.03f;
		Reverb->LateGain = 0.7f;
		Reverb->LateDelay = 0.04f;
		Reverb->AirAbsorptionGainHF = 0.98f;
		UGameplayStatics::ActivateReverbEffect(this, Reverb, TEXT("HoldoverForest"), 0.f, 0.6f, 1.f);
	}
}

void UHoldoverAmbience::Start(AHoldoverEnvironment* InEnv)
{
	Env = InEnv;
	MakeSettings();

	StartLoop(WindBed, TEXT("Wind"), TEXT("Wind_Leaves"));
	StartLoop(WindStrong, TEXT("Wind"), TEXT("Wind_Strong"));
	StartLoop(Cicadas, TEXT("Insects"), TEXT("Insects_Cicada"));
	StartLoop(NightInsects, TEXT("Insects"), TEXT("Insects_Night"));
	StartLoop(RainLight, TEXT("Rain"), TEXT("Rain_Light"));
	StartLoop(RainHeavy, TEXT("Rain"), TEXT("Rain_Heavy"));
	StartLoop(RainRoof, TEXT("Rain"), TEXT("Rain_Roof"), true);
	StartLoop(Traffic, TEXT("Distant"), TEXT("Traffic"));
	StartLoop(ForestAir, TEXT("Distant"), TEXT("Forest_Air"));

	// Rustling trees around the listener, each one its own recording (or the same one started at a different place).
	const TArray<TObjectPtr<USoundBase>>& Rustle = HoldoverAudio::LoadSet(TEXT("Ambience/Wind"), TEXT("Wind_Rustle"));
	for (int32 i = 0; i < TreeVoices && Rustle.Num() > 0; ++i)
	{
		USoundBase* S = Rustle[i % Rustle.Num()];
		if (USoundWave* W = Cast<USoundWave>(S)) { W->bLooping = true; }
		FTreeVoice V;
		V.Comp = UGameplayStatics::SpawnSoundAtLocation(this, S, GetOwner()->GetActorLocation(), FRotator::ZeroRotator, 0.f, FMath::FRandRange(0.93f, 1.07f),
			FMath::FRandRange(0.f, 20.f), NatureAtt, nullptr, false);
		if (V.Comp)
		{
			Owned.Add(V.Comp);
			Trees.Add(V);
		}
	}

	Birds.SetNum(FMath::Max(0, BirdCount));
	for (FBird& B : Birds)
	{
		B.Next = FMath::FRandRange(1.f, 25.f);
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Ambience: wind %s, rustle %d, cicadas %s, night insects %s, rain %s/%s/%s, traffic %s, %d bird species."),
		WindBed.Comp ? TEXT("yes") : TEXT("missing"), Trees.Num(), Cicadas.Comp ? TEXT("yes") : TEXT("missing"),
		NightInsects.Comp ? TEXT("yes") : TEXT("missing"), RainLight.Comp ? TEXT("yes") : TEXT("missing"), RainHeavy.Comp ? TEXT("yes") : TEXT("missing"),
		RainRoof.Comp ? TEXT("yes") : TEXT("missing"), Traffic.Comp ? TEXT("yes") : TEXT("missing"), Species.Num());
}

void UHoldoverAmbience::StartLoop(FLoop& L, const TCHAR* Set, const TCHAR* Prefix, bool b3D)
{
	const TArray<TObjectPtr<USoundBase>>& Sounds = HoldoverAudio::LoadSet(FString(TEXT("Ambience/")) + Set, Prefix);
	if (Sounds.Num() == 0)
	{
		return;
	}
	USoundBase* S = Sounds[FMath::RandRange(0, Sounds.Num() - 1)];
	if (USoundWave* W = Cast<USoundWave>(S))
	{
		W->bLooping = true;
	}
	const float Start = FMath::FRandRange(0.f, FMath::Max(0.f, S->GetDuration() - 1.f));
	L.Comp = b3D
		? UGameplayStatics::SpawnSoundAtLocation(this, S, GetOwner()->GetActorLocation(), FRotator::ZeroRotator, 0.f, 1.f, Start, RoofAtt, nullptr, false)
		: UGameplayStatics::SpawnSound2D(this, S, 0.f, 1.f, Start, nullptr, false, false);
	if (L.Comp)
	{
		Owned.Add(L.Comp);
		L.Comp->SetLowPassFilterEnabled(true);
		L.Comp->SetLowPassFilterFrequency(20000.f);
		L.bPlaying = true;
	}
}

void UHoldoverAmbience::Drive(FLoop& L, float Target, float DeltaTime, float Filter, float FadeSeconds)
{
	if (!L.Comp)
	{
		return;
	}
	L.Volume = FMath::FInterpTo(L.Volume, FMath::Max(0.f, Target), DeltaTime, 1.f / FMath::Max(FadeSeconds, 0.05f));
	L.Filter = FMath::FInterpTo(L.Filter, Filter, DeltaTime, 1.5f);
	L.Comp->SetVolumeMultiplier(FMath::Max(L.Volume * Mix(), 0.0001f));
	L.Comp->SetLowPassFilterFrequency(L.Filter);
}

float UHoldoverAmbience::GroundZ(const FVector& At) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HoldoverAmbienceGround), false);
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 5000.f), At - FVector(0.f, 0.f, 8000.f), ECC_WorldStatic, Q))
	{
		return Hit.ImpactPoint.Z;
	}
	return At.Z - 165.f;
}

FVector UHoldoverAmbience::AroundListener(const FHoldoverEnvState& S, float MinM, float MaxM, float HeightMinM, float HeightMaxM) const
{
	const float Yaw = FMath::FRandRange(0.f, 360.f);
	const float D = FMath::FRandRange(MinM, MaxM) * 100.f;
	FVector P = S.Ears + FRotator(0.f, Yaw, 0.f).Vector() * D;
	P.Z = GroundZ(P) + FMath::FRandRange(HeightMinM, HeightMaxM) * 100.f;
	return P;
}

bool UHoldoverAmbience::PlayOne(const FString& Set, const FString& Prefix, const FVector& Where, float Vol, float PitchSpread,
	USoundAttenuation* Att, float LowPass)
{
	LastSpawned = nullptr;
	const TArray<TObjectPtr<USoundBase>>& Sounds = HoldoverAudio::LoadSet(TEXT("Ambience/") + Set, Prefix);
	if (Sounds.Num() == 0 || Vol <= 0.001f)
	{
		return Sounds.Num() > 0;
	}
	int32& Last = LastPick.FindOrAdd(Prefix, -1);
	USoundBase* S = HoldoverAudio::PickVariant(Sounds, Last);
	const float Pitch = FMath::FRandRange(1.f - PitchSpread, 1.f + PitchSpread);
	UAudioComponent* C = Att
		? UGameplayStatics::SpawnSoundAtLocation(this, S, Where, FRotator::ZeroRotator, Vol * Mix(), Pitch, 0.f, Att, NatureConc, true)
		: UGameplayStatics::SpawnSound2D(this, S, Vol * Mix(), Pitch, 0.f, NatureConc, false, true);
	if (C && LowPass > 0.f)
	{
		C->SetLowPassFilterEnabled(true);
		C->SetLowPassFilterFrequency(LowPass);
	}
	LastSpawned = C;
	return true;
}

void UHoldoverAmbience::PlayMoving(const FString& Set, const FString& Prefix, const FVector& From, const FVector& To, float Seconds, float Vol, USoundAttenuation* Att)
{
	const TArray<TObjectPtr<USoundBase>>& Sounds = HoldoverAudio::LoadSet(TEXT("Ambience/") + Set, Prefix);
	if (Sounds.Num() == 0)
	{
		return;
	}
	int32& Last = LastPick.FindOrAdd(Prefix, -1);
	USoundBase* S = HoldoverAudio::PickVariant(Sounds, Last);
	FMover M;
	M.Comp = UGameplayStatics::SpawnSoundAtLocation(this, S, From, FRotator::ZeroRotator, Vol * Mix(), FMath::FRandRange(0.95f, 1.05f), 0.f, Att, nullptr, true);
	M.From = From;
	M.To = To;
	M.Duration = FMath::Max(Seconds, 0.1f);
	if (M.Comp.IsValid())
	{
		Movers.Add(M);
	}
}

// ===========================================================================

void UHoldoverAmbience::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Env)
	{
		return;
	}
	const FHoldoverEnvState& S = Env->GetState();
	Clock += DeltaTime;
	UpdateWind(S, DeltaTime);
	UpdateBirds(S, DeltaTime);
	UpdateInsects(S, DeltaTime);
	UpdateRain(S, DeltaTime);
	UpdateLife(S, DeltaTime);
	UpdateDistant(S, DeltaTime);
	UpdateTimed(S, DeltaTime);
	UpdateMovers(DeltaTime);
	if (TestShotsAt >= 0.f)
	{
		TestShotsAt -= DeltaTime;
		if (TestShotsAt < 0.f)
		{
			for (int32 i = 0; i < 3; ++i)
			{
				Timed.Add({ Clock + i * 0.45f, 3, 0.f, FVector::ZeroVector });
			}
		}
	}
}

// ---------------------------------------------------------------------------
// Wind

void UHoldoverAmbience::UpdateWind(const FHoldoverEnvState& S, float DeltaTime)
{
	// Loudness of leaves in wind grows faster than the wind itself; their hiss gets brighter as it rises.
	const float V = S.CanopyWind;
	const float Leaves = FMath::Clamp(FMath::Pow(V / 6.f, 1.4f), 0.f, 1.3f);
	const float Bright = FMath::Lerp(2500.f, 16000.f, FMath::Clamp(V / 9.f, 0.f, 1.f));
	const float Rain = S.Rain;
	Drive(WindBed, WindVolume * (0.08f + Leaves) * (1.f - 0.35f * Rain), DeltaTime, Bright, 1.2f);
	Drive(WindStrong, WindVolume * AmbSmooth(4.5f, 11.f, V) * 0.9f, DeltaTime, 20000.f, 1.5f);
	Drive(ForestAir, DistantVolume * (0.25f + 0.1f * S.Night) * (1.f - 0.6f * Rain), DeltaTime);

	// Rustling trees: crowns 18-40 m away in a ring, each following the gust where it stands. When the listener walks
	// off, the far ones jump to fresh trees on the other side.
	const float MoveOn = 2200.f;
	for (int32 i = 0; i < Trees.Num(); ++i)
	{
		FTreeVoice& T = Trees[i];
		if (!T.Comp)
		{
			continue;
		}
		if (T.Spot.IsZero() || FVector::Dist2D(T.Spot, S.Ears) > 4500.f || FVector::Dist2D(T.Spot, S.Ears) < 900.f)
		{
			const float Yaw = (360.f / Trees.Num()) * i + FMath::FRandRange(-20.f, 20.f);
			FVector P = S.Ears + FRotator(0.f, Yaw, 0.f).Vector() * FMath::FRandRange(1800.f, 4000.f);
			P.Z = GroundZ(P) + FMath::FRandRange(1200.f, 2200.f);
			T.Spot = P;
			T.Comp->SetWorldLocation(P);
		}
		const float Local = Env->WindAt(T.Spot).Size() / 100.f;
		const float Gust = Env->GustAt(T.Spot);
		const float Target = WindVolume * FMath::Clamp(FMath::Pow(Local / 6.f, 1.5f) * FMath::Lerp(0.35f, 1.4f, Gust), 0.f, 1.5f);
		T.Volume = FMath::FInterpTo(T.Volume, Target, DeltaTime, 1.2f);
		T.Comp->SetVolumeMultiplier(FMath::Max(T.Volume * Mix(), 0.0001f));
	}
	(void)MoveOn;

	// A gust coming: its roar starts in the trees upwind a few seconds before it reaches you.
	NextGustSound -= DeltaTime;
	const FVector Upwind = S.Ears - S.WindDir * 6000.f + FVector(0.f, 0.f, 1500.f);
	const float GustUp = Env->GustAt(Upwind);
	if (NextGustSound <= 0.f && GustUp > 0.72f && LastGustUpwind <= 0.72f && S.WindMean > 1.5f)
	{
		const FVector Side = FVector::CrossProduct(S.WindDir, FVector::UpVector) * FMath::FRandRange(-3000.f, 3000.f);
		PlayMoving(TEXT("Wind"), TEXT("Wind_Gust"), Upwind + Side, S.Ears + S.WindDir * 3000.f + FVector(0.f, 0.f, 1500.f) + Side,
			FMath::FRandRange(5.f, 8.f), WindVolume * FMath::Clamp(S.WindMean / 5.f, 0.3f, 1.2f), NatureAtt);
		NextGustSound = FMath::FRandRange(6.f, 14.f);
	}
	LastGustUpwind = GustUp;

	// Old trunks creak and rub in strong wind.
	NextCreak -= DeltaTime;
	if (NextCreak <= 0.f)
	{
		NextCreak = FMath::FRandRange(15.f, 50.f);
		if (S.CanopyWind > 4.f)
		{
			PlayOne(TEXT("Wind"), TEXT("Tree_Creak"), AroundListener(S, 12.f, 45.f, 4.f, 12.f), WindVolume * AmbSmooth(4.f, 9.f, S.CanopyWind), 0.06f, NatureAtt);
		}
	}
}

// ---------------------------------------------------------------------------
// Birds

float UHoldoverAmbience::SpeciesActivity(const FHoldoverBirdSpecies& Sp, const FHoldoverEnvState& S) const
{
	const bool bMorning = S.Hours < 12.f;
	// Dawn chorus: the first two hours after first light are the busiest of the day.
	const float SinceDawn = S.Hours - 5.f;
	const float Chorus = bMorning ? FMath::Clamp(1.f - FMath::Abs(SinceDawn - 0.8f) / 1.8f, 0.f, 1.f) : 0.f;
	const float DayPart = S.Daylight * (1.f - S.Twilight);
	float A = Sp.Day * DayPart + Sp.Night * S.Night;
	A += (bMorning ? Sp.Dawn : Sp.Dusk) * S.Twilight;
	A += Sp.Dawn * Chorus * 1.6f * (Sp.Night > 0.5f ? 0.f : 1.f); // the dawn chorus is reliably full
	// The midday lull, wind and rain keep birds quiet.
	const float Midday = FMath::Clamp(1.f - FMath::Abs(S.Hours - 14.f) / 2.5f, 0.f, 1.f);
	A *= 1.f - 0.35f * Midday;
	A *= 1.f - AmbSmooth(4.f, 10.f, S.WindMean) * 0.8f;
	A *= S.Look.Birds * (1.f - 0.85f * S.Rain);
	return FMath::Max(0.f, A);
}

void UHoldoverAmbience::PlaceBird(FBird& B, const FHoldoverEnvState& S)
{
	// Pick the species for this territory by how active each is right now.
	float Total = 0.f;
	TArray<float> W;
	W.SetNum(Species.Num());
	for (int32 i = 0; i < Species.Num(); ++i)
	{
		W[i] = SpeciesActivity(Species[i], S);
		// Fewer of the loud, far-carrying callers than of the songbirds.
		if (Species[i].Name == TEXT("Crow") || Species[i].Name == TEXT("BlueJay") || Species[i].Name == TEXT("Dove"))
		{
			W[i] *= 0.4f;
		}
		Total += W[i];
	}
	B.Species = INDEX_NONE;
	if (Total <= 0.01f)
	{
		return;
	}
	float R = FMath::FRand() * Total;
	for (int32 i = 0; i < Species.Num(); ++i)
	{
		R -= W[i];
		if (R <= 0.f)
		{
			B.Species = i;
			break;
		}
	}
	if (B.Species == INDEX_NONE)
	{
		B.Species = Species.Num() - 1;
	}
	const FHoldoverBirdSpecies& Sp = Species[B.Species];
	B.Perch = AroundListener(S, Sp.Distance.X, Sp.Distance.Y, Sp.Height.X, Sp.Height.Y);
	B.SongsLeft = FMath::RandRange(Sp.Bout.X, Sp.Bout.Y);
}

void UHoldoverAmbience::UpdateBirds(const FHoldoverEnvState& S, float DeltaTime)
{
	for (FBird& B : Birds)
	{
		B.Next -= DeltaTime;
		if (B.Next > 0.f)
		{
			continue;
		}
		if (B.Species == INDEX_NONE || B.SongsLeft <= 0)
		{
			// Rest over: the territory's bird starts a new bout, maybe from another tree, maybe another bird altogether.
			PlaceBird(B, S);
			B.Next = B.Species == INDEX_NONE ? FMath::FRandRange(10.f, 40.f) : FMath::FRandRange(0.f, 4.f);
			continue;
		}
		const FHoldoverBirdSpecies& Sp = Species[B.Species];
		// Gunfire: a bird waits until the woods have been quiet long enough for its nerve.
		if (S.Disturbance > (1.f - Sp.Shyness) * 0.6f + 0.05f)
		{
			B.Next = FMath::FRandRange(3.f, 8.f);
			continue;
		}
		const float Act = SpeciesActivity(Sp, S);
		if (FMath::FRand() > FMath::Clamp(Act * 1.4f, 0.05f, 1.f))
		{
			B.SongsLeft = 0;
			B.Next = Rand(Sp.Rest);
			continue;
		}
		const FString Prefix = TEXT("Bird_") + Sp.Name;
		if (!PlayOne(TEXT("Birds"), Prefix, B.Perch, BirdVolume * Sp.Volume * FMath::FRandRange(0.8f, 1.f), 0.025f, NatureAtt))
		{
			B.Species = INDEX_NONE; // no recording of this one: let another species take the territory
			B.Next = 1.f;
			continue;
		}
		if (LastSpawned)
		{
			BirdSongs.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& W) { return !W.IsValid() || !W->IsPlaying(); });
			BirdSongs.Add(LastSpawned);
		}
		--B.SongsLeft;
		B.Next = B.SongsLeft > 0 ? Rand(Sp.Gap) : Rand(Sp.Rest);
	}

	// A woodpecker drums now and then on a dead trunk.
	NextWoodpecker -= DeltaTime;
	if (NextWoodpecker <= 0.f)
	{
		NextWoodpecker = FMath::FRandRange(60.f, 240.f);
		if (S.Daylight > 0.5f && S.Rain < 0.3f && S.Disturbance < 0.3f)
		{
			PlayOne(TEXT("Birds"), TEXT("Bird_Woodpecker"), AroundListener(S, 40.f, 140.f, 6.f, 18.f), BirdVolume * 0.9f, 0.03f, NatureAtt);
		}
	}
}

void UHoldoverAmbience::OnGunshot(const FVector& Where)
{
	if (!Env)
	{
		return;
	}
	const FHoldoverEnvState& S = Env->GetState();
	// Any bird mid-bout stops at once, even in the middle of a song.
	for (const TWeakObjectPtr<UAudioComponent>& W : BirdSongs)
	{
		if (W.IsValid() && W->IsPlaying()) { W->FadeOut(FMath::FRandRange(0.12f, 0.35f), 0.f); }
	}
	BirdSongs.Reset();
	for (FBird& B : Birds)
	{
		if (B.Species != INDEX_NONE)
		{
			B.SongsLeft = 0;
			B.Next = FMath::Max(B.Next, FMath::FRandRange(15.f, 40.f));
		}
	}
	// The first shot after a quiet spell sends birds up off the branches nearby, and a few seconds later the bold ones
	// scold: a jay, a wren, a cardinal's chip, crows far off.
	if (Clock - LastFlush > 45.f && S.Daylight > 0.2f && S.Rain < 0.5f)
	{
		LastFlush = Clock;
		const int32 Flocks = FMath::RandRange(1, 3);
		for (int32 i = 0; i < Flocks; ++i)
		{
			Timed.Add({ Clock + FMath::FRandRange(0.2f, 1.2f), 2, 0.f, FVector::ZeroVector });
		}
		const int32 Calls = FMath::RandRange(1, 3);
		for (int32 i = 0; i < Calls; ++i)
		{
			Timed.Add({ Clock + FMath::FRandRange(3.f, 18.f), 1, 0.f, FVector::ZeroVector });
		}
	}
	NextCritter = FMath::Max(NextCritter, 60.f);
}

// ---------------------------------------------------------------------------
// Insects

void UHoldoverAmbience::UpdateInsects(const FHoldoverEnvState& S, float DeltaTime)
{
	// Cicadas sing in the heat (late morning to early evening), in long swells that rise and fall in waves.
	const float Heat = AmbSmooth(9.5f, 12.f, S.Hours) * (1.f - AmbSmooth(18.5f, 20.f, S.Hours));
	CicadaSwell += DeltaTime;
	const float Swell = 0.55f + 0.45f * FMath::Sin(CicadaSwell * 0.21f) * FMath::Sin(CicadaSwell * 0.067f + 1.3f);
	const float Cool = 1.f - 0.6f * S.Look.CloudCover * S.Look.CloudDarkness;
	Drive(Cicadas, InsectVolume * 0.8f * Heat * Swell * Cool * S.Look.Insects * (1.f - S.Rain), DeltaTime, 20000.f, 3.f);

	// Crickets and katydids from dusk to dawn (they don't stop for gunfire, and keep going in light drizzle).
	const float Dark = 1.f - AmbSmooth(-8.f, 2.f, S.SunElevation);
	Drive(NightInsects, InsectVolume * 0.85f * Dark * S.Look.Insects * (1.f - 0.8f * AmbSmooth(0.3f, 0.8f, S.Rain)), DeltaTime, 20000.f, 4.f);
}

// ---------------------------------------------------------------------------
// Rain

void UHoldoverAmbience::UpdateRain(const FHoldoverEnvState& S, float DeltaTime)
{
	const float R = S.Rain;
	// Under the roof the rain on the leaves outside is a little muffled and the roof drums overhead.
	const float Out = S.bUnderRoof ? 9000.f : 20000.f;
	Drive(RainLight, RainVolume * AmbSmooth(0.f, 0.35f, R) * (1.f - 0.5f * AmbSmooth(0.6f, 1.f, R)), DeltaTime, Out, 3.f);
	// The heaviest rain eases off a little at the very top, so thunder still stands out in a storm.
	Drive(RainHeavy, RainVolume * AmbSmooth(0.35f, 1.f, R) * (1.f - 0.25f * AmbSmooth(0.7f, 1.f, R)), DeltaTime, Out, 3.f);
	if (RainRoof.Comp)
	{
		if (S.Roof.IsValid)
		{
			// Sound comes from the nearest point of the roof (overhead when under it).
			const FVector P(FMath::Clamp(S.Ears.X, S.Roof.Min.X, S.Roof.Max.X), FMath::Clamp(S.Ears.Y, S.Roof.Min.Y, S.Roof.Max.Y), S.Roof.Max.Z);
			RainRoof.Comp->SetWorldLocation(P);
		}
		// Drips keep tapping the boards for a while after the rain.
		const float Drum = S.Roof.IsValid ? FMath::Max(R, 0.08f * AmbSmooth(0.3f, 0.9f, S.Wetness)) : 0.f;
		Drive(RainRoof, RainVolume * 1.1f * Drum, DeltaTime, 20000.f, 3.f);
	}

	// Drops falling from the leaves: during rain, and for a long time after it stops while the canopy is still wet.
	NextDrip -= DeltaTime;
	if (NextDrip <= 0.f)
	{
		const float Rate = 0.4f + 4.f * R + 2.5f * S.Wetness * (1.f - R);
		NextDrip = -FMath::Loge(FMath::Max(FMath::FRand(), 0.02f)) / Rate;
		if (S.Wetness > 0.15f || R > 0.05f)
		{
			FVector P = S.Ears + FVector(FMath::FRandRange(-500.f, 500.f), FMath::FRandRange(-500.f, 500.f), 0.f);
			P.Z = GroundZ(P) + 20.f;
			PlayOne(TEXT("Rain"), TEXT("Drip"), P, RainVolume * FMath::FRandRange(0.3f, 0.8f) * FMath::Max(S.Wetness, R), 0.12f, NatureAtt);
		}
	}
}

// ---------------------------------------------------------------------------
// Small life

void UHoldoverAmbience::UpdateLife(const FHoldoverEnvState& S, float DeltaTime)
{
	// A squirrel or chipmunk scurrying through dry leaves.
	NextCritter -= DeltaTime;
	if (NextCritter <= 0.f)
	{
		NextCritter = FMath::FRandRange(30.f, 120.f);
		if (S.Daylight > 0.3f && S.Rain < 0.2f && S.Disturbance < 0.25f && S.Wetness < 0.5f)
		{
			const FVector A = AroundListener(S, 10.f, 30.f, 0.05f, 0.2f);
			const FVector B = A + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(200.f, 600.f);
			PlayMoving(TEXT("Life"), TEXT("Critter"), A, B, FMath::FRandRange(1.5f, 3.f), 0.9f, NatureAtt);
		}
	}
	// A fly zipping past your ear in the warm hours, a mosquito whining at dusk.
	NextFly -= DeltaTime;
	if (NextFly <= 0.f)
	{
		NextFly = FMath::FRandRange(45.f, 150.f);
		const bool bDusk = S.Twilight > 0.4f && S.Hours > 12.f;
		const bool bWarm = S.Hours > 9.f && S.Hours < 19.f && S.Daylight > 0.5f;
		if ((bDusk || bWarm) && S.Rain < 0.1f && S.WindMean < 4.f)
		{
			const FVector Side = FRotator(0.f, S.View.Yaw + FMath::FRandRange(-100.f, 100.f) + 90.f, 0.f).Vector();
			const FVector Mid = S.Ears + FVector(0.f, 0.f, FMath::FRandRange(-20.f, 25.f));
			const FVector Pass = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * 250.f;
			PlayMoving(TEXT("Insects"), bDusk ? TEXT("Mosquito") : TEXT("Fly_Pass"), Mid + Side * 60.f - Pass, Mid + Side * 30.f + Pass,
				FMath::FRandRange(1.2f, 2.5f), InsectVolume * (bDusk ? 0.25f : 0.3f), NatureAtt); // a passing whine or buzz is thin
		}
	}
}

// ---------------------------------------------------------------------------
// Distance

void UHoldoverAmbience::UpdateDistant(const FHoldoverEnvState& S, float DeltaTime)
{
	// A highway beyond the hills: a faint hum, busier at the commuting hours, almost gone late at night.
	const float H = S.Hours;
	const float Rush = 0.45f + 0.35f * FMath::Exp(-FMath::Square((H - 7.8f) / 1.3f)) + 0.35f * FMath::Exp(-FMath::Square((H - 17.3f) / 1.5f));
	const float Busy = H < 5.f || H > 23.f ? 0.2f : Rush;
	Drive(Traffic, DistantVolume * 0.35f * Busy * (1.f - 0.7f * S.Rain) * (1.f - 0.5f * AmbSmooth(3.f, 8.f, S.WindMean)), DeltaTime, 1800.f, 5.f);

	NextDistant -= DeltaTime;
	if (NextDistant > 0.f)
	{
		return;
	}
	NextDistant = FMath::FRandRange(0.5f, 1.5f) * DistantEventMinutes * 60.f;
	if (S.Rain > 0.4f)
	{
		return;
	}
	const float Roll = FMath::FRand();
	const bool bDay = H > 7.f && H < 20.f;
	if (Roll < 0.35f && S.Look.CloudCover < 0.95f)
	{
		// A light plane or a high jet crossing the sky: 1-2 km up, heard for most of a minute.
		const float Yaw = FMath::FRandRange(0.f, 360.f);
		const FVector Across = FRotator(0.f, Yaw, 0.f).Vector();
		const FVector Off = FRotator(0.f, Yaw + 90.f, 0.f).Vector() * FMath::FRandRange(-150000.f, 150000.f);
		const FVector Up(0.f, 0.f, FMath::FRandRange(80000.f, 200000.f));
		PlayMoving(TEXT("Distant"), TEXT("Plane"), S.Ears - Across * 250000.f + Off + Up, S.Ears + Across * 250000.f + Off + Up,
			FMath::FRandRange(45.f, 70.f), DistantVolume * 1.2f, FarAtt);
	}
	else if (Roll < 0.7f && bDay)
	{
		// Somebody else shooting at a range a couple of kilometres off (always the same direction: north-east).
		const FVector Far = S.Ears + FVector(140000.f, -120000.f, 0.f);
		PlayOne(TEXT("Distant"), TEXT("Gunfire"), Far, DistantVolume * 1.4f, 0.04f, FarAtt, 2500.f);
	}
	else if (Roll < 0.85f)
	{
		PlayOne(TEXT("Distant"), TEXT("Dog"), S.Ears + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(40000.f, 90000.f),
			DistantVolume, 0.05f, FarAtt, 3500.f);
	}
}

// ---------------------------------------------------------------------------
// Things that happen later: thunder, scolding calls, wings.

void UHoldoverAmbience::QueueThunder(float DelaySeconds, float DistanceKm, const FVector& Direction)
{
	FTimed T;
	T.At = Clock + DelaySeconds;
	T.Kind = 0;
	T.Km = DistanceKm;
	T.Dir = Direction;
	Timed.Add(T);
}

void UHoldoverAmbience::UpdateTimed(const FHoldoverEnvState& S, float DeltaTime)
{
	for (int32 i = Timed.Num() - 1; i >= 0; --i)
	{
		const FTimed T = Timed[i];
		if (Clock < T.At)
		{
			continue;
		}
		Timed.RemoveAt(i);
		switch (T.Kind)
		{
		case 0:
		{
			// Close strikes crack and boom; far ones rumble low and long. Air eats the highs over distance.
			const bool bClose = T.Km < 1.5f;
			const float Vol = ThunderVolume * FMath::Clamp(1.1f / FMath::Sqrt(FMath::Max(T.Km, 0.3f)), 0.3f, 1.1f);
			const float LowPass = FMath::Lerp(14000.f, 700.f, FMath::Clamp((T.Km - 0.5f) / 8.f, 0.f, 1.f));
			// Thunder fills the whole sky: placed near so only its direction is heard, its loudness is the strike's
			// distance above (the world falloff would make every strike faint).
			const FVector Where = S.Ears + T.Dir * 3000.f + FVector(0.f, 0.f, 2000.f);
			if (!PlayOne(TEXT("Rain"), bClose ? TEXT("Thunder_Close") : TEXT("Thunder_Far"), Where, Vol, 0.06f, FarAtt, LowPass) && bClose)
			{
				PlayOne(TEXT("Rain"), TEXT("Thunder_Far"), Where, Vol, 0.06f, FarAtt, LowPass);
			}
			break;
		}
		case 1:
		{
			TArray<int32> Callers;
			for (int32 k = 0; k < Species.Num(); ++k)
			{
				if (Species[k].bAlarm && SpeciesActivity(Species[k], S) > 0.05f)
				{
					Callers.Add(k);
				}
			}
			if (Callers.Num() > 0)
			{
				const FHoldoverBirdSpecies& Sp = Species[Callers[FMath::RandRange(0, Callers.Num() - 1)]];
				const FVector P = AroundListener(S, Sp.Distance.X, Sp.Distance.Y, Sp.Height.X, Sp.Height.Y);
				// Scolds are the species' alarm set when there is one. Without one, only birds whose ordinary call is a
				// harsh call anyway (jay, crow) fall back to it: a cardinal's song is not a scold.
				const bool bCallIsHarsh = Sp.Name == TEXT("BlueJay") || Sp.Name == TEXT("Crow");
				if (!PlayOne(TEXT("Birds"), TEXT("Bird_") + Sp.Name + TEXT("_Alarm"), P, BirdVolume * Sp.Volume, 0.03f, NatureAtt) && bCallIsHarsh)
				{
					PlayOne(TEXT("Birds"), TEXT("Bird_") + Sp.Name, P, BirdVolume * Sp.Volume, 0.03f, NatureAtt);
				}
			}
			break;
		}
		case 2:
		{
			const FVector A = AroundListener(S, 12.f, 40.f, 4.f, 12.f);
			const FVector B = A + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * 1500.f + FVector(0.f, 0.f, 500.f);
			PlayMoving(TEXT("Birds"), TEXT("Bird_Flush"), A, B, 2.f, BirdVolume * 0.9f, NatureAtt);
			break;
		}
		case 3:
			Env->NotifyGunshot(S.Ears + FRotator(0.f, S.View.Yaw, 0.f).Vector() * 60.f);
			break;
		default:
			break;
		}
	}
}

void UHoldoverAmbience::UpdateMovers(float DeltaTime)
{
	for (int32 i = Movers.Num() - 1; i >= 0; --i)
	{
		FMover& M = Movers[i];
		M.T += DeltaTime;
		UAudioComponent* C = M.Comp.Get();
		if (!C || !C->IsPlaying() || M.T > M.Duration + 5.f)
		{
			Movers.RemoveAtSwap(i);
			continue;
		}
		C->SetWorldLocation(FMath::Lerp(M.From, M.To, FMath::Clamp(M.T / M.Duration, 0.f, 1.f)));
	}
}
