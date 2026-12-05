#include "Range/HoldoverDesertRange.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Core/HoldoverDebug.h"
#include "Core/HoldoverShapes.h"
#include "Core/HoldoverTypes.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace Desert
{
	/** Smooth wave in [-1, 1] from three sines. */
	float Wobble(float T, float Phase)
	{
		return 0.55f * FMath::Sin(T * 0.083f + Phase) + 0.30f * FMath::Sin(T * 0.197f + Phase * 2.3f)
			+ 0.15f * FMath::Sin(T * 0.471f + Phase * 3.7f);
	}

	float Perlin(float X, float Y)
	{
		return FMath::PerlinNoise2D(FVector2D(X, Y));
	}

	float SegmentDistance(const FVector2D& P, const FVector2D& A, const FVector2D& B, float* OutT = nullptr)
	{
		const FVector2D AB = B - A;
		const float Len2 = FMath::Max(static_cast<float>(AB.SizeSquared()), 1e-4f);
		const float T = FMath::Clamp(static_cast<float>(FVector2D::DotProduct(P - A, AB)) / Len2, 0.f, 1.f);
		if (OutT)
		{
			*OutT = T;
		}
		return static_cast<float>(FVector2D::Distance(P, A + AB * T));
	}

	/** Granite boulder hills: centre X, Y, radius, height (m). */
	struct FKoppie { float X, Y, R, H; };
	const FKoppie Koppies[] = {
		{ 392.f, 14.f, 78.f, 34.f },   // behind the backstop
		{ 180.f, -100.f, 42.f, 17.f }, // left, mid-range
		{ 96.f, 122.f, 48.f, 21.f },   // right, near
		{ 262.f, 152.f, 58.f, 27.f },  // right, far
		{ -60.f, -132.f, 38.f, 13.f }, // left, behind the line
		{ 300.f, -180.f, 64.f, 30.f }, // left, far
		{ 34.f, -214.f, 40.f, 15.f },  // left, out wide
		{ -88.f, 172.f, 52.f, 19.f },  // right, behind
		{ 460.f, -95.f, 70.f, 38.f },  // beyond the backstop, left
		{ 470.f, 120.f, 80.f, 42.f },  // beyond the backstop, right
	};

	// The two-track farm road: from the gate behind-left, past the parking spot, down the left side to the backstop.
	const FVector2D Track[] = {
		FVector2D(-150.f, -78.f), FVector2D(-100.f, -55.f), FVector2D(-55.f, -38.f), FVector2D(-28.f, -29.f), FVector2D(-12.f, -27.f),
		FVector2D(10.f, -27.5f), FVector2D(60.f, -29.f), FVector2D(120.f, -28.f), FVector2D(180.f, -30.f), FVector2D(240.f, -28.5f),
		FVector2D(290.f, -29.f), FVector2D(308.f, -25.f), FVector2D(312.f, -15.f) };

	constexpr float EyeX = -1.5f;

	// Spots for holdover.RangeShots: metres, eye height above ground, pitch, yaw.
	struct FShot { const TCHAR* Name; float X, Y, Up, Pitch, Yaw; };
	const FShot Shots[] = {
		{ TEXT("01_firing_line"), -1.5f, 0.f, 1.65f, -1.f, 0.f },
		{ TEXT("02_left"), -1.5f, 0.f, 1.65f, -2.f, -45.f },
		{ TEXT("03_right"), -1.5f, 0.f, 1.65f, -2.f, 50.f },
		{ TEXT("04_bench"), -3.2f, -1.6f, 1.65f, -16.f, 28.f },
		{ TEXT("05_track_back"), 150.f, -26.5f, 1.65f, -2.f, 178.f },
		{ TEXT("06_backstop"), 285.f, -3.f, 1.65f, 2.f, 3.f },
		{ TEXT("07_koppie"), 150.f, -62.f, 1.65f, 4.f, -70.f },
		{ TEXT("08_veld_right"), 55.f, 48.f, 1.65f, 2.f, 62.f },
		{ TEXT("09_arrival"), -26.f, -25.f, 1.65f, -2.f, 22.f },
		{ TEXT("10_overview"), -14.f, 0.f, 22.f, -12.f, 0.f },
		{ TEXT("11_wash"), 128.f, 34.f, 1.65f, -4.f, 95.f },
		{ TEXT("12_quiver"), 70.f, -58.f, 1.65f, 3.f, -20.f },
	};

	const int32 SignDistances[] = { 25, 50, 100, 150, 200, 250, 300 };

	// Paper sideways places (m) for the default distances 7-300 m. Near paper to the left, far paper to the right,
	// each one at a different angle from the eye so no paper hides behind a nearer one (evenly spaced, the 300 m
	// target sat exactly behind the 150 m one).
	const float PaperSides[] = { -6.4f, -4.8f, -3.2f, -1.6f, 0.f, 1.6f, 3.6f, 6.f, 11.f };

	// Steel (distance m, side m, half width m for keeping its line of sight clear). Checked so that no line from the
	// eye to paper or steel passes within 25 cm of anything nearer: a plate rack right at 10 m, three poppers right
	// at 20 m, three hanging plates left at 50 m, a 12 inch plate at 100 m, an 18 inch gong at 200 m and a 24 inch
	// gong at 300 m.
	struct FSteel { EHoldoverSteelKind Kind; float D, Side, Half; int32 Count; TArray<float> Sizes; const TCHAR* Name; };
	const TArray<FSteel>& SteelLayout()
	{
		static const TArray<FSteel> L = {
			{ EHoldoverSteelKind::PlateRack, 10.f, 3.f, 0.8f, 6, {}, TEXT("Plate rack") },
			{ EHoldoverSteelKind::Popper, 20.f, 9.f, 1.1f, 3, {}, TEXT("Poppers") },
			{ EHoldoverSteelKind::HangingPlates, 50.f, -7.5f, 0.7f, 3, { 20.3f, 25.4f, 30.5f }, TEXT("Plates") },
			{ EHoldoverSteelKind::HangingPlates, 100.f, -10.f, 0.4f, 1, { 30.5f }, TEXT("Plate") },
			{ EHoldoverSteelKind::HangingPlates, 200.f, 10.f, 0.5f, 1, { 45.7f }, TEXT("Gong") },
			{ EHoldoverSteelKind::HangingPlates, 300.f, -12.f, 0.6f, 1, { 61.f }, TEXT("Gong") },
		};
		return L;
	}

	/** Stands a mesh at P, turned by Yaw, leaning LeanDeg toward LeanYaw. */
	FTransform Stand(const FVector& P, float Yaw, float LeanDeg, float LeanYaw, const FVector& Scale)
	{
		const FQuat Turn(FRotator(0.f, Yaw, 0.f));
		const FQuat Lean = FQuat(FRotator(0.f, LeanYaw, 0.f)) * FQuat(FRotator(-LeanDeg, 0.f, 0.f)) * FQuat(FRotator(0.f, -LeanYaw, 0.f));
		return FTransform(Lean * Turn, P, Scale);
	}

	float HeightM(const UStaticMesh* M) { return M ? static_cast<float>(M->GetBounds().BoxExtent.Z * 0.02) : 1.f; }
	float WidthM(const UStaticMesh* M) { return M ? static_cast<float>(FMath::Max(M->GetBounds().BoxExtent.X, M->GetBounds().BoxExtent.Y) * 0.02) : 1.f; }
	float SizeM(const UStaticMesh* M) { return FMath::Max(HeightM(M), WidthM(M)); }

	UStaticMesh* Pick(const TArray<UStaticMesh*>& L, FRandomStream& R)
	{
		return L.Num() > 0 ? L[R.RandRange(0, L.Num() - 1)] : nullptr;
	}
}


AHoldoverDesertRange::AHoldoverDesertRange()
{
	Root->SetMobility(EComponentMobility::Static);
	TargetDistances = { 7.f, 10.f, 15.f, 25.f, 50.f, 100.f, 150.f, 200.f, 300.f };
	PrimaryActorTick.bCanEverTick = true; // only for holdover.RangeShots
	PrimaryActorTick.TickInterval = 0.1f;
}

void AHoldoverDesertRange::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateRangeShots(DeltaSeconds);
}

// ===========================================================================
// Layout

float AHoldoverDesertRange::Noise(float X, float Y, float Scale, float Off) const
{
	const float S = static_cast<float>(Seed % 997) * 0.37f;
	return FMath::Clamp(0.5f + 0.5f * Desert::Perlin(X / Scale + Off + S, Y / Scale - Off * 1.7f - S), 0.f, 1.f);
}

float AHoldoverDesertRange::LaneEdge(float X, float Y) const
{
	const float Ph = Y >= 0.f ? 2.1f : 5.3f;
	const float E = LaneHalfWidth + LaneWander * Desert::Wobble(X * 1.3f, Ph) + 1.5f * Desert::Wobble(X * 3.9f, Ph + 1.f);
	// Near the firing line the clearing is as wide as the pad and the parking spot.
	return FMath::Lerp(16.f, FMath::Max(E, 14.f), FMath::SmoothStep(3.f, 20.f, X));
}

float AHoldoverDesertRange::LaneOpen(float X, float Y) const
{
	if (X < -30.f || X > BackstopToe + 14.f)
	{
		return 0.f;
	}
	const float Rag = (Noise(X, Y, 5.f, 3.1f) - 0.5f) * 5.f;
	float Open = 1.f - FMath::SmoothStep(-2.f, 4.f, FMath::Abs(Y) - LaneEdge(X, Y) + Rag);
	Open *= FMath::SmoothStep(-28.f + 3.f * Desert::Wobble(Y, 1.f), -16.f, X);
	Open *= 1.f - FMath::SmoothStep(BackstopToe + 4.f, BackstopToe + 12.f, X);
	return Open;
}

float AHoldoverDesertRange::Backstop(float Y) const
{
	return BackstopToe + 1.5f * Desert::Wobble(Y * 2.5f, 4.4f);
}

float AHoldoverDesertRange::BackstopHeightAt(float X, float Y) const
{
	const float D = X - Backstop(Y);
	if (D <= 0.f || D > 22.f)
	{
		return 0.f;
	}
	// A bulldozed bank: steep face, rounded crest, long back slope; it fades out past the lane.
	const float Face = FMath::SmoothStep(0.f, 7.f, D);
	const float Back = 1.f - FMath::SmoothStep(11.f, 22.f, D);
	float H = BackstopHeight * FMath::Min(Face, Back);
	H *= 1.f - FMath::SmoothStep(LaneEdge(X, Y) + 6.f, LaneEdge(X, Y) + 20.f, FMath::Abs(Y));
	// Gullies washed down its face, and the churned earth where bullets land.
	H += 0.45f * (Noise(X, Y, 3.f, 8.8f) - 0.5f) * FMath::Min(Face, Back) - 0.35f * FMath::Pow(Noise(Y, 0.f, 4.f, 2.2f), 3.f) * Face;
	return FMath::Max(H, 0.f);
}

float AHoldoverDesertRange::KoppieAt(float X, float Y, float* OutRock) const
{
	float H = 0.f, Rock = 0.f;
	for (const Desert::FKoppie& K : Desert::Koppies)
	{
		const float DX = X - K.X, DY = Y - K.Y;
		const float D2 = DX * DX + DY * DY;
		const float Reach = K.R * 1.35f;
		if (D2 > Reach * Reach)
		{
			continue;
		}
		// Lumpy outline: the radius swells and shrinks with the angle and with noise.
		const float A = FMath::Atan2(DY, DX);
		const float R = K.R * (1.f + 0.18f * FMath::Sin(A * 3.f + K.X * 0.1f) + 0.12f * FMath::Sin(A * 5.f + K.Y * 0.07f)
			+ 0.25f * (Noise(X, Y, 18.f, K.R * 0.1f) - 0.5f));
		const float D = FMath::Sqrt(D2) / FMath::Max(R, 1.f);
		if (D >= 1.f)
		{
			continue;
		}
		const float F = FMath::Pow(1.f - D * D, 1.5f);
		// Granite domes: smooth shoulders, stepped by joints in the rock.
		const float Steps = 0.12f * FMath::Sin(F * 14.f + Noise(X, Y, 7.f, 1.f) * 3.f);
		H = FMath::Max(H, K.H * KoppieHeight * (F + Steps * F) + 1.2f * (Noise(X, Y, 4.f, 3.3f) - 0.5f) * F);
		Rock = FMath::Max(Rock, FMath::SmoothStep(0.08f, 0.35f, F));
	}
	if (OutRock)
	{
		*OutRock = Rock;
	}
	return H;
}

float AHoldoverDesertRange::WashDistance(float X, float Y) const
{
	// A dry sandy stream bed winding across the range between the 100 and 150 m targets.
	const float Free = 126.f + 30.f * Desert::Wobble(Y * 0.8f, 2.1f) + 9.f * Desert::Wobble(Y * 2.6f, 5.f);
	const float Centre = FMath::Lerp(127.f + 2.f * Desert::Wobble(Y * 3.f, 1.f), Free, FMath::SmoothStep(20.f, 45.f, FMath::Abs(Y)));
	return FMath::Abs(X - Centre);
}

float AHoldoverDesertRange::TrackDistance(float X, float Y, float* OutRut) const
{
	float Best = TNumericLimits<float>::Max();
	for (int32 i = 0; i + 1 < UE_ARRAY_COUNT(Desert::Track); ++i)
	{
		Best = FMath::Min(Best, Desert::SegmentDistance(FVector2D(X, Y), Desert::Track[i], Desert::Track[i + 1]));
	}
	if (OutRut)
	{
		// Two wheel ruts 1.7 m apart, each about 45 cm wide, wandering a little.
		const float Off = Best + 0.12f * Desert::Wobble(X * 6.f + Y, 3.f);
		*OutRut = 1.f - FMath::SmoothStep(0.12f, 0.32f, FMath::Abs(Off - 0.85f));
	}
	return Best;
}

float AHoldoverDesertRange::TargetSideM(int32 Index) const
{
	if (TargetDistances.Num() == UE_ARRAY_COUNT(Desert::PaperSides))
	{
		return Desert::PaperSides[FMath::Clamp(Index, 0, TargetDistances.Num() - 1)];
	}
	return Super::TargetSideM(Index);
}

float AHoldoverDesertRange::TargetY(int32 Index) const
{
	return TargetSideM(Index);
}

void AHoldoverDesertRange::DefaultSteelLayout(TArray<FHoldoverSteelPlacement>& Out) const
{
	for (const Desert::FSteel& S : Desert::SteelLayout())
	{
		FHoldoverSteelPlacement& P = Out.AddDefaulted_GetRef();
		P.Kind = S.Kind;
		P.DistanceM = S.D;
		P.SideM = S.Side;
		P.Count = S.Count;
		P.Sizes = S.Sizes;
		P.Name = S.Name;
	}
}

FTransform AHoldoverDesertRange::MonitorTransform() const
{
	// Your bench stands on the 12 cm concrete slab under the shade roof.
	FTransform T = Super::MonitorTransform();
	T.AddToTranslation(FVector(0.f, 0.f, 12.f));
	return T;
}

float AHoldoverDesertRange::FireDistance(float X, float Y) const
{
	float Best = BIG_NUMBER;
	for (int32 i = 0; i < TargetDistances.Num(); ++i)
	{
		const float D = TargetDistances[i];
		const float End = D + 3.f;
		const float XC = FMath::Min(X, End);
		const float Side = FMath::Abs(Y - TargetY(i) * (XC - Desert::EyeX) / (D - Desert::EyeX));
		Best = FMath::Min(Best, FMath::Sqrt(Side * Side + FMath::Square(FMath::Max(X - End, 0.f))));
	}
	// Lines of sight to the steel, as wide as the steel (racks and popper rows are wide).
	for (const Desert::FSteel& S : Desert::SteelLayout())
	{
		const float End = S.D + 3.f;
		const float XC = FMath::Min(X, End);
		const float K = (XC - Desert::EyeX) / (S.D - Desert::EyeX);
		const float Side = FMath::Max(FMath::Abs(Y - S.Side * K) - S.Half * K, 0.f);
		Best = FMath::Min(Best, FMath::Sqrt(Side * Side + FMath::Square(FMath::Max(X - End, 0.f))));
	}
	return Best;
}

float AHoldoverDesertRange::SignY(float D) const
{
	// Inside the left edge, clear of the nearer targets' lines of sight.
	float SY = -12.f - 0.02f * D;
	for (int32 i = 0; i < TargetDistances.Num(); ++i)
	{
		const float TD = TargetDistances[i];
		if (TD >= D - 1.f)
		{
			continue;
		}
		const float K = (TD - Desert::EyeX) / (D - Desert::EyeX);
		if (FMath::Abs(SY * K - TargetY(i)) < 1.2f)
		{
			SY = FMath::Min(SY, (TargetY(i) - 1.2f) / K);
		}
	}
	return SY;
}

bool AHoldoverDesertRange::OnPad(float X, float Y, float Margin) const
{
	return X > -8.f - Margin && X < 1.4f + Margin && FMath::Abs(Y) < 11.5f + Margin;
}

bool AHoldoverDesertRange::KeepClear(float X, float Y, float Margin) const
{
	if (OnPad(X, Y, 1.5f + Margin))
	{
		return true;
	}
	if (X > -24.f - Margin && X < -9.f + Margin && Y > -34.f - Margin && Y < -13.f + Margin)
	{
		return true; // the parking spot
	}
	if (TrackDistance(X, Y) < 2.1f + Margin * 0.5f)
	{
		return true;
	}
	if (X > Backstop(Y) - 4.f - Margin * 0.5f && X < Backstop(Y) + 8.f && FMath::Abs(Y) < LaneEdge(X, Y) + 4.f)
	{
		return true; // the backstop, where the bullets land
	}
	for (const int32 SD : Desert::SignDistances)
	{
		const float SX = static_cast<float>(SD);
		const float SY = SignY(SX);
		if (FVector2D::Distance(FVector2D(X, Y), FVector2D(SX, SY)) < 1.2f + Margin * 0.5f)
		{
			return true;
		}
		if (X > 1.f && X < SX && FMath::Abs(Y - SY * (X - Desert::EyeX) / (SX - Desert::EyeX)) < 0.35f + Margin * 0.3f)
		{
			return true;
		}
	}
	return X < BackstopToe && FireDistance(X, Y) < Margin + 0.8f;
}

bool AHoldoverDesertRange::KeepLow(float X, float Y) const
{
	return LaneOpen(X, Y) > 0.35f || KeepClear(X, Y, 3.f);
}

bool AHoldoverDesertRange::NearShotSpot(float X, float Y, float Radius, float Cone) const
{
	for (const Desert::FShot& S : Desert::Shots)
	{
		const FVector2D To = FVector2D(X, Y) - FVector2D(S.X, S.Y);
		const float D = static_cast<float>(To.Size());
		if (D < Radius || (S.Up > 3.f && D < 8.f))
		{
			return true;
		}
		if (D < Cone && S.Pitch < 20.f && S.Up < 3.f)
		{
			const float Rad = FMath::DegreesToRadians(S.Yaw);
			if (FVector2D::DotProduct(To, FVector2D(FMath::Cos(Rad), FMath::Sin(Rad))) > D * 0.9f)
			{
				return true;
			}
		}
	}
	return false;
}

float AHoldoverDesertRange::GroundHeightM(float X, float Y) const
{
	const float Open = LaneOpen(X, Y);

	// The plain rises gently downrange, so the far targets stand above the scrub.
	float H = FarRise * FMath::Pow(FMath::SmoothStep(0.f, BackstopToe, X), 1.3f);
	H -= 1.5f * FMath::SmoothStep(20.f, 140.f, -X); // and falls away behind the line

	// Rolling veld outside the lane; the lane itself was graded smooth long ago.
	const float Roll = 0.65f * Desert::Perlin(X / 74.f + 2.3f, Y / 74.f - 1.1f) + 0.35f * Desert::Perlin(X / 29.f - 4.1f, Y / 29.f + 0.6f);
	H += RollHeight * Roll * (1.f - 0.85f * Open);
	H += (0.22f * Desert::Perlin(X / 7.5f + 3.7f, Y / 7.5f - 2.9f) + 0.06f * Desert::Perlin(X / 1.8f - 1.3f, Y / 1.8f + 5.1f)) * (1.f - 0.6f * Open)
		+ 0.03f * Desert::Perlin(X / 0.9f, Y / 0.9f);

	// Granite hills.
	H += KoppieAt(X, Y);

	// Mid-distance hills and the mountains on the horizon (well outside the detailed ground).
	const float Far = static_cast<float>(FVector2D::Distance(FVector2D(X, Y), FVector2D(120.f, 0.f)));
	if (Far > 420.f)
	{
		const float Hills = 55.f * FMath::SmoothStep(420.f, 900.f, Far) * (0.5f + 0.5f * Desert::Perlin(X / 260.f + 7.1f, Y / 260.f - 3.3f));
		const float Ridge = 1.f - FMath::Abs(Desert::Perlin(X / 700.f + 1.7f, Y / 700.f + 4.2f));
		const float Ridge2 = 1.f - FMath::Abs(Desert::Perlin(X / 230.f - 6.4f, Y / 230.f + 2.8f));
		// Higher mountains ahead (downrange) than behind.
		const float Ahead = FMath::Lerp(0.45f, 1.f, FMath::SmoothStep(-600.f, 900.f, X));
		const float Mount = MountainHeight * Ahead * FMath::SmoothStep(950.f, 2300.f, Far) * (0.35f + 0.65f * Ridge * Ridge) * (0.75f + 0.25f * Ridge2);
		H += Hills + Mount;
	}

	// The dry wash.
	const float Wd = WashDistance(X, Y);
	const float WashW = 4.5f + 2.5f * Noise(X, Y, 25.f, 6.6f);
	if (Wd < WashW * 1.6f)
	{
		const float Cut = 1.f - FMath::SmoothStep(WashW * 0.45f, WashW * 1.15f, Wd);
		H -= WashDepth * Cut * (1.f - 0.6f * FMath::SmoothStep(30.f, 120.f, FMath::Abs(Y))) + 0.05f * Desert::Perlin(X / 1.3f, Y / 3.f) * Cut;
	}

	// The two-track: a slight cut, with ruts.
	float Rut = 0.f;
	const float Td = TrackDistance(X, Y, &Rut);
	if (Td < 4.f)
	{
		const float Road = 1.f - FMath::SmoothStep(1.4f, 3.5f, Td);
		H = FMath::Lerp(H, H * 0.6f + 0.4f * (FarRise * FMath::Pow(FMath::SmoothStep(0.f, BackstopToe, X), 1.3f)), Road * 0.5f);
		H -= 0.07f * Rut * Road + 0.04f * Road;
	}

	H += BackstopHeightAt(X, Y);

	// The firing pad and the ground under its shelter are levelled; so is the parking spot.
	const float Pad = (1.f - FMath::SmoothStep(1.5f, 5.f, X)) * FMath::SmoothStep(-14.f, -9.f, X) * (1.f - FMath::SmoothStep(12.f, 16.f, FMath::Abs(Y)));
	H = FMath::Lerp(H, 0.f, Pad);
	return H;
}

FLinearColor AHoldoverDesertRange::SurfaceWeights(float X, float Y) const
{
	const float Open = LaneOpen(X, Y);
	float Sand = 0.f, Soil = 0.f, Gravel = 0.f, Rock = 0.f;

	// Pale wind-blown sand: the wash bed, drifts in hollows and in the lee of the shrubs, patches in the lane.
	const float Wd = WashDistance(X, Y);
	const float WashW = 4.5f + 2.5f * Noise(X, Y, 25.f, 6.6f);
	Sand = 1.f - FMath::SmoothStep(WashW * 0.6f, WashW * 1.3f + 1.5f * Noise(X, Y, 2.f, 1.f), Wd);
	Sand = FMath::Max(Sand, 0.85f * FMath::SmoothStep(0.62f, 0.78f, Noise(X, Y, 11.f, 4.4f)));
	Sand = FMath::Max(Sand, 0.6f * Open * FMath::SmoothStep(0.55f, 0.7f, Noise(X, Y, 6.f, 9.1f)));

	// Worn red soil: the two-track (deep in the ruts, lighter on the hump between), trodden paths to the targets,
	// the scraped ground round the pad, and the bulldozed backstop.
	float Rut = 0.f;
	const float Td = TrackDistance(X, Y, &Rut);
	if (Td < 3.f)
	{
		Soil = FMath::Max(Soil, 0.95f * Rut + 0.35f * (1.f - FMath::SmoothStep(0.4f, 2.2f, Td)) * (1.f - Rut));
	}
	if (X > 0.f && X < BackstopToe)
	{
		for (int32 i = 0; i < TargetDistances.Num(); ++i)
		{
			const float D = TargetDistances[i];
			const FVector2D From(D - 2.f, -27.5f);
			const float Dist = Desert::SegmentDistance(FVector2D(X, Y), From, FVector2D(D - 0.5f, TargetY(i)));
			Soil = FMath::Max(Soil, 0.55f * (1.f - FMath::SmoothStep(0.2f, 0.7f, Dist + (Noise(X, Y, 0.7f, 3.f) - 0.5f) * 0.4f)));
			// The ground right behind each target stand is trampled bare.
			Soil = FMath::Max(Soil, 0.6f * (1.f - FMath::SmoothStep(0.6f, 2.f, static_cast<float>(FVector2D::Distance(FVector2D(X, Y), FVector2D(D + 0.4f, TargetY(i)))))));
		}
	}
	const float Berm = BackstopHeightAt(X, Y);
	if (Berm > 0.05f)
	{
		Soil = FMath::Max(Soil, FMath::SmoothStep(0.05f, 0.9f, Berm) * (0.85f + 0.15f * Noise(X, Y, 1.5f, 6.f)));
		Sand *= 0.3f;
	}
	if (OnPad(X, Y, 3.f) && !OnPad(X, Y, 0.f))
	{
		Soil = FMath::Max(Soil, 0.5f * Noise(X, Y, 1.4f, 2.f));
	}

	// Gravel: the parking spot behind the pad and a ring round the concrete.
	{
		const float InPark = FMath::Min(FMath::Min(X + 24.f, -9.f - X), FMath::Min(Y + 34.f, -13.f - Y)) + (Noise(X, Y, 1.f, 5.5f) - 0.5f) * 1.5f;
		Gravel = FMath::SmoothStep(-0.3f, 1.f, InPark);
		const float Ring = FMath::Min3(1.4f - X + 1.2f, X + 8.f + 1.2f, 11.5f - FMath::Abs(Y) + 1.2f);
		Gravel = FMath::Max(Gravel, 0.8f * FMath::SmoothStep(0.f, 0.8f, Ring + (Noise(X, Y, 0.8f, 1.5f) - 0.5f) * 0.8f));
	}

	// Bare bedrock: the boulder hills, flat granite pavements in the veld, and steep slopes far away.
	float KRock = 0.f;
	KoppieAt(X, Y, &KRock);
	Rock = KRock * (0.6f + 0.4f * Noise(X, Y, 5.f, 7.7f));
	Rock = FMath::Max(Rock, (1.f - Open) * FMath::SmoothStep(0.76f, 0.84f, Noise(X, Y, 26.f, 2.9f)));
	if (!InDetail(X, Y))
	{
		const float E = 4.f;
		const float Sx = GroundHeightM(X + E, Y) - GroundHeightM(X - E, Y);
		const float Sy = GroundHeightM(X, Y + E) - GroundHeightM(X, Y - E);
		const float Slope = FMath::Sqrt(Sx * Sx + Sy * Sy) / (2.f * E);
		Rock = FMath::Max(Rock, FMath::SmoothStep(0.35f, 0.7f, Slope + (Noise(X, Y, 60.f, 1.1f) - 0.5f) * 0.3f));
		Sand = FMath::Max(Sand, 0.5f * FMath::SmoothStep(0.6f, 0.75f, Noise(X, Y, 90.f, 3.3f)) * (1.f - Rock));
	}

	Gravel = FMath::Clamp(Gravel, 0.f, 1.f);
	Soil = FMath::Clamp(Soil * (1.f - Gravel), 0.f, 1.f);
	Sand = FMath::Clamp(Sand * (1.f - Soil) * (1.f - Gravel), 0.f, 1.f);
	Rock = FMath::Clamp(Rock * (1.f - Soil) * (1.f - Gravel) * (1.f - 0.7f * Sand), 0.f, 1.f);
	return FLinearColor(Sand, Soil, Gravel, Rock);
}

FVector AHoldoverDesertRange::At(float X, float Y, float Sink) const
{
	return FVector(X * 100.f, Y * 100.f, GroundHeight(X * 100.f, Y * 100.f) - Sink);
}

FVector AHoldoverDesertRange::AtLow(float X, float Y, float R, float Sink) const
{
	float Low = GroundHeightM(X, Y);
	for (int32 k = 0; k < 6; ++k)
	{
		const float A = k * (UE_TWO_PI / 6.f);
		Low = FMath::Min(Low, GroundHeightM(X + R * FMath::Cos(A), Y + R * FMath::Sin(A)));
	}
	return FVector(X * 100.f, Y * 100.f, Low * 100.f - Sink);
}

// ===========================================================================
// Build

void AHoldoverDesertRange::BuildGeometry()
{
	const double Start = FPlatformTime::Seconds();

	DirtPhys = NewObject<UPhysicalMaterial>(this);
	DirtPhys->SurfaceType = SurfaceType4; // "Dirt"
	RockPhys = NewObject<UPhysicalMaterial>(this);
	RockPhys->SurfaceType = SurfaceType7; // "Concrete" (closest to granite)
	WoodPhys = NewObject<UPhysicalMaterial>(this);
	WoodPhys->SurfaceType = SurfaceType3; // "Wood"
	MetalPhys = NewObject<UPhysicalMaterial>(this);
	MetalPhys->SurfaceType = SurfaceType2; // "Steel"

	FindAssets();
	BuildGround();
	PlaceRangeProps();
	BuildFences();
	BuildPowerLine();

	// Each layer has its own stream, so changing one density doesn't reshuffle the others.
	FRandomStream R1(Seed), R2(Seed + 11), R3(Seed + 22), R4(Seed + 33), R5(Seed + 44), R6(Seed + 55), R7(Seed + 66),
		R8(Seed + 77), R9(Seed + 88), R10(Seed + 99);
	PileKoppies(R1);
	ScatterOutcrops(R2);
	ScatterStones(R3);
	GrowQuiverTrees(R4);
	GrowShrubs(R5);
	GrowSucculents(R6);
	GrowGrass(R7);
	GrowFlowers(R8);
	ScatterDeadWood(R9);
	Flush();

	int32 Instances = 0;
	for (const auto& Pair : Batches)
	{
		Instances += Pair.Value ? Pair.Value->GetInstanceCount() : 0;
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert range built in %.2f s: %d pieces in %d batches."), FPlatformTime::Seconds() - Start, Instances, Batches.Num());
}

// ---------------------------------------------------------------------------
// Ground

void AHoldoverDesertRange::BuildGround()
{
	TArray<UStaticMesh*> Tiles;
	bool bAll = true;
	for (int32 I = 0; I < TilesX && bAll; ++I)
	{
		for (int32 J = 0; J < TilesY; ++J)
		{
			UStaticMesh* M = LoadMesh(GroundFolder() / GroundTileName(I, J));
			if (!M)
			{
				bAll = false;
				break;
			}
			Tiles.Add(M);
		}
	}
	UStaticMesh* FarMesh = LoadMesh(GroundFolder() / GroundFarName());
	if (!bAll || !FarMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Holdover] Desert ground tiles v%d not baked (run tools/unreal/build_desert_ground.py); using a generated ground."), GroundVersion);
		BuildGeneratedGround();
	}
	else
	{
		Tiles.Add(FarMesh);
		for (UStaticMesh* M : Tiles)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(M);
			C->SetMobility(EComponentMobility::Static);
			C->SetupAttachment(Root);
			C->SetCollisionProfileName(TEXT("BlockAll"));
			C->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
			C->SetPhysMaterialOverride(DirtPhys);
			C->RegisterComponent();
			AddInstanceComponent(C);
			GroundParts.Add(C);
		}
	}

	// A floor far below the edges, so the world never ends in a void.
	if (UStaticMeshComponent* Skirt = HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(),
		FVector(0.f, 0.f, -2000.f), FRotator::ZeroRotator, FVector(800000.f, 800000.f, 100.f), FLinearColor(0.2f, 0.16f, 0.12f), true))
	{
		Skirt->SetCastShadow(false);
	}
}

void AHoldoverDesertRange::BuildGeneratedGround()
{
	// Stand-in until the tiles are baked: the detailed area only, at 1 m.
	UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this, TEXT("DesertGround"));
	PM->SetMobility(EComponentMobility::Static);
	PM->SetupAttachment(Root);
	PM->bUseComplexAsSimpleCollision = true;
	PM->bUseAsyncCooking = false;
	PM->SetCollisionProfileName(TEXT("BlockAll"));
	PM->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
	PM->SetPhysMaterialOverride(DirtPhys);
	PM->RegisterComponent();
	AddInstanceComponent(PM);
	GroundParts.Add(PM);

	constexpr float Cell = 1.f;
	const float X0 = GroundX0, X1 = GroundX0 + TilesX * TileSize, Y0 = GroundY0, Y1 = GroundY0 + TilesY * TileSize;
	const int32 NX = FMath::RoundToInt((X1 - X0) / Cell), NY = FMath::RoundToInt((Y1 - Y0) / Cell);
	UMaterialInterface* Mat = LoadMaterial(GroundMaterialPath());
	for (int32 Strip = 0; Strip < NX; Strip += 64)
	{
		TArray<FVector> V;
		TArray<int32> T;
		TArray<FVector> N;
		TArray<FVector2D> UV;
		TArray<FLinearColor> Col;
		const int32 SX = FMath::Min(64, NX - Strip);
		for (int32 i = 0; i <= SX; ++i)
		{
			for (int32 j = 0; j <= NY; ++j)
			{
				const float X = X0 + (Strip + i) * Cell, Y = Y0 + j * Cell;
				const float Hx = GroundHeightM(X + 0.25f, Y) - GroundHeightM(X - 0.25f, Y);
				const float Hy = GroundHeightM(X, Y + 0.25f) - GroundHeightM(X, Y - 0.25f);
				V.Add(FVector(X * 100.f, Y * 100.f, GroundHeightM(X, Y) * 100.f));
				N.Add(FVector(-Hx, -Hy, 0.5f).GetSafeNormal());
				UV.Add(FVector2D(X / 2.f, Y / 2.f));
				Col.Add(SurfaceWeights(X, Y));
			}
		}
		for (int32 i = 0; i < SX; ++i)
		{
			for (int32 j = 0; j < NY; ++j)
			{
				const int32 A = i * (NY + 1) + j, B = (i + 1) * (NY + 1) + j;
				T.Append({ A, B, B + 1, A, B + 1, A + 1 });
			}
		}
		const int32 Section = Strip / 64;
		PM->CreateMeshSection_LinearColor(Section, V, T, N, UV, Col, TArray<FProcMeshTangent>(), true);
		if (Mat)
		{
			PM->SetMaterial(Section, Mat);
		}
	}
}

// ---------------------------------------------------------------------------
// Assets

UStaticMesh* AHoldoverDesertRange::LoadMesh(const FString& Path) const
{
	FString P = Path;
	if (!P.Contains(TEXT(".")))
	{
		P += TEXT(".") + FPaths::GetBaseFilename(Path);
	}
	return Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *P, nullptr, LOAD_NoWarn | LOAD_Quiet));
}

UMaterialInterface* AHoldoverDesertRange::LoadMaterial(const FString& Path) const
{
	return Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
}

TArray<UStaticMesh*> AHoldoverDesertRange::MeshesUnder(const FString& Folder, const TCHAR* Skip) const
{
	TArray<UStaticMesh*> Out;
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({ Folder }, false);
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*Folder));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	TArray<FAssetData> Found;
	Registry.GetAssets(Filter, Found);
	Found.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });
	for (const FAssetData& A : Found)
	{
		if (Skip && A.AssetName.ToString().Contains(Skip))
		{
			continue;
		}
		if (UStaticMesh* M = Cast<UStaticMesh>(A.GetAsset()))
		{
			Out.Add(M);
		}
	}
	return Out;
}

void AHoldoverDesertRange::FindAssets()
{
	const FString PH = TEXT("/Game/Range/Desert/PolyHaven/");
	const FString WPH = TEXT("/Game/Range/Woods/PolyHaven/");
	auto Add = [this](TArray<UStaticMesh*>& L, const FString& Folder, const TCHAR* Skip = nullptr)
	{
		const TArray<UStaticMesh*> Found = MeshesUnder(Folder, Skip);
		if (Found.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Holdover] Desert: nothing in %s"), *Folder);
		}
		L.Append(Found);
	};

	for (const TCHAR* B : { TEXT("namaqualand_boulder_02"), TEXT("namaqualand_boulder_03"), TEXT("namaqualand_boulder_04"),
		TEXT("namaqualand_boulder_05"), TEXT("namaqualand_boulder_06") })
	{
		Add(Boulders, PH + B);
	}
	Add(BoulderPiles, PH + TEXT("namaqualand_boulders_01"));
	Add(Cliffs, PH + TEXT("namaqualand_cliff_01"));
	Add(Cliffs, PH + TEXT("namaqualand_cliff_02"));
	Add(Rocks, PH + TEXT("namaqualand_rocks_01"));
	Add(Rocks, PH + TEXT("sand_rocks_small_01"));
	Add(Stones, PH + TEXT("namaqualand_stones_01"));
	Add(Pebbles, WPH + TEXT("stone_01"));
	Add(QuiverTrees, PH + TEXT("quiver_tree_01"));
	Add(QuiverTrees, PH + TEXT("quiver_tree_02"));
	Add(DeadQuiver, PH + TEXT("dead_quiver_trunk"));
	Add(BigShrubs, PH + TEXT("searsia_burchellii"));
	Add(BigShrubs, PH + TEXT("searsia_lucida"));
	Add(Shrubs, PH + TEXT("wild_rooibos_bush"));
	Add(Shrubs, PH + TEXT("didelta_spinosa"));
	Add(Shrubs, PH + TEXT("othonna_cerarioides"));
	Add(LowShrubs, PH + TEXT("didelta_spinosa"));
	Add(LowShrubs, PH + TEXT("wild_rooibos_bush"));
	Add(Succulents, PH + TEXT("cheiridopsis_succulent"));
	Add(Succulents, PH + TEXT("crystalline_iceplant"));
	Add(Succulents, PH + TEXT("leipoldtia_schultzei"));
	for (const TCHAR* F : { TEXT("flower_empodium"), TEXT("flower_gazania"), TEXT("flower_heliophila"), TEXT("flower_stinkkruid"), TEXT("flower_ursinia") })
	{
		Add(Flowers, PH + F);
	}
	Add(Grass, WPH + TEXT("grass_medium_01"), TEXT("tiny"));
	Add(Grass, WPH + TEXT("grass_medium_02"));
	Add(DeadWood, PH + TEXT("dead_quiver_branch_01"));
	Add(DeadWood, PH + TEXT("dead_quiver_branch_02"));
	Add(DeadWood, WPH + TEXT("dry_branches_medium_01"));
	Add(Litter, PH + TEXT("bark_debris_01"));
	Add(Litter, PH + TEXT("dry_quiver_leaf"));

	// The grass meshes are summer green: each gets a dry, bleached version of its own material.
	for (UStaticMesh* M : Grass)
	{
		const FString Path = M->GetPathName();
		const TCHAR* Id = Path.Contains(TEXT("grass_medium_02")) ? TEXT("02") : TEXT("01");
		if (UMaterialInterface* Base = LoadMaterial(MaterialFolder() / FString::Printf(TEXT("MI_DesertDryGrass_%s.MI_DesertDryGrass_%s"), Id, Id)))
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, this);
			MID->SetVectorParameterValue(TEXT("Tint"), DryGrassTint);
			DryGrassMats.Add(M, MID);
			KeepAlive.Add(MID);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert assets: %d boulders, %d piles, %d cliffs, %d rocks, %d stones, %d quiver trees, %d dead quiver, %d big shrubs, %d shrubs, %d succulents, %d flowers, %d grass, %d dead wood, %d litter"),
		Boulders.Num(), BoulderPiles.Num(), Cliffs.Num(), Rocks.Num(), Stones.Num(), QuiverTrees.Num(), DeadQuiver.Num(), BigShrubs.Num(), Shrubs.Num(),
		Succulents.Num(), Flowers.Num(), Grass.Num(), DeadWood.Num(), Litter.Num());
	for (const TArray<UStaticMesh*>* L : { &Boulders, &BoulderPiles, &Cliffs, &QuiverTrees, &BigShrubs, &Shrubs, &Succulents, &Flowers })
	{
		for (const UStaticMesh* M : *L)
		{
			UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert mesh %s: %.2f m tall, %.2f m wide"), *M->GetName(), Desert::HeightM(M), Desert::WidthM(M));
		}
	}
}

// ---------------------------------------------------------------------------
// Instancing

UHierarchicalInstancedStaticMeshComponent* AHoldoverDesertRange::Batch(UStaticMesh* Mesh, bool bCollide, float CullM, bool bShadow, UMaterialInterface* Override)
{
	if (!Mesh)
	{
		return nullptr;
	}
	const FName Key(*FString::Printf(TEXT("%s_%d_%d_%d_%s"), *Mesh->GetPathName(), bCollide ? 1 : 0, FMath::RoundToInt(CullM), bShadow ? 1 : 0,
		Override ? *Override->GetName() : TEXT("")));
	if (TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* Found = Batches.Find(Key))
	{
		return *Found;
	}
	UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
	H->SetStaticMesh(Mesh);
	H->SetMobility(EComponentMobility::Static);
	H->SetupAttachment(Root);
	if (bCollide)
	{
		H->SetCollisionProfileName(TEXT("BlockAll"));
		H->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
		H->SetPhysMaterialOverride(RockPhys);
	}
	else
	{
		H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		H->SetGenerateOverlapEvents(false);
	}
	if (CullM > 0.f)
	{
		H->SetCullDistances(FMath::RoundToInt(CullM * 80.f), FMath::RoundToInt(CullM * 100.f));
	}
	if (Override)
	{
		for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i)
		{
			H->SetMaterial(i, Override);
		}
	}
	H->SetCastShadow(bShadow);
	H->RegisterComponent();
	AddInstanceComponent(H);
	Batches.Add(Key, H);
	return H;
}

void AHoldoverDesertRange::AddStatic(UStaticMesh* Mesh, const FTransform& T, bool bCollide, float CullM, bool bShadow, UMaterialInterface* Override)
{
	if (UHierarchicalInstancedStaticMeshComponent* H = Batch(Mesh, bCollide, CullM, bShadow, Override))
	{
		Pending.FindOrAdd(H).Add(T);
	}
}

bool AHoldoverDesertRange::PlaceFrom(const TArray<UStaticMesh*>& L, FRandomStream& R, const FTransform& T, bool bCollide, float CullM, bool bShadow, UMaterialInterface* Override)
{
	if (UStaticMesh* M = Desert::Pick(L, R))
	{
		AddStatic(M, T, bCollide, CullM, bShadow, Override);
		return true;
	}
	return false;
}

void AHoldoverDesertRange::Flush()
{
	for (auto& Pair : Pending)
	{
		if (Pair.Key && Pair.Value.Num() > 0)
		{
			Pair.Key->AddInstances(Pair.Value, false);
		}
	}
	Pending.Reset();
}

// ---------------------------------------------------------------------------
// Rocks

void AHoldoverDesertRange::PileKoppies(FRandomStream& R)
{
	// Each granite hill wears a jumble of rounded boulders, biggest on its crown, rock faces on its steep side.
	int32 Placed = 0;
	for (const Desert::FKoppie& K : Desert::Koppies)
	{
		const float Area = UE_PI * K.R * K.R;
		const bool bInside = InDetail(K.X, K.Y);
		const int32 Count = FMath::RoundToInt(Area / (bInside ? 55.f : 140.f) * RockDensity);
		for (int32 n = 0; n < Count; ++n)
		{
			const float A = R.FRandRange(0.f, UE_TWO_PI);
			const float D = FMath::Sqrt(R.FRand()) * K.R * 1.05f;
			const float PX = K.X + D * FMath::Cos(A), PY = K.Y + D * FMath::Sin(A);
			float Rocky = 0.f;
			KoppieAt(PX, PY, &Rocky);
			if (Rocky < 0.05f || R.FRand() > 0.35f + 0.65f * Rocky || KeepClear(PX, PY, 6.f) || NearShotSpot(PX, PY, 4.f, 10.f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			const float Crown = 1.f - D / K.R; // 1 at the top
			const float Roll = L.FRand();
			const TArray<UStaticMesh*>* List = &Boulders;
			float Want = FMath::Lerp(1.5f, 6.5f, Crown) * L.FRandRange(0.6f, 1.4f);
			if (Roll < 0.12f && Cliffs.Num() > 0)
			{
				List = &Cliffs;
				Want = L.FRandRange(6.f, 14.f);
			}
			else if (Roll < 0.3f && BoulderPiles.Num() > 0)
			{
				List = &BoulderPiles;
				Want = L.FRandRange(4.f, 9.f);
			}
			UStaticMesh* M = Desert::Pick(*List, L);
			if (!M)
			{
				continue;
			}
			const float S = FMath::Clamp(Want / Desert::SizeM(M), 0.2f, 12.f);
			const float Sink = Desert::HeightM(M) * S * 100.f * L.FRandRange(0.15f, 0.35f);
			AddStatic(M, FTransform(FRotator(L.FRandRange(-10.f, 10.f), L.FRandRange(0.f, 360.f), L.FRandRange(-10.f, 10.f)),
				AtLow(PX, PY, Desert::WidthM(M) * S * 0.35f, Sink), FVector(S * L.FRandRange(0.9f, 1.1f), S * L.FRandRange(0.9f, 1.1f), S * L.FRandRange(0.8f, 1.05f))),
				true, 0.f);
			++Placed;
			// Smaller boulders tumbled at its foot.
			const int32 Kids = bInside ? L.RandRange(0, 3) : 0;
			for (int32 k = 0; k < Kids; ++k)
			{
				UStaticMesh* B = Desert::Pick(Boulders, L);
				const float KA = L.FRandRange(0.f, UE_TWO_PI), KD = Want * L.FRandRange(0.5f, 0.9f);
				const float QX = PX + KD * FMath::Cos(KA), QY = PY + KD * FMath::Sin(KA);
				if (!B || KeepClear(QX, QY, 3.f))
				{
					continue;
				}
				const float KS = FMath::Clamp(L.FRandRange(0.6f, 2.2f) / Desert::SizeM(B), 0.1f, 6.f);
				AddStatic(B, FTransform(FRotator(L.FRandRange(-20.f, 20.f), L.FRandRange(0.f, 360.f), L.FRandRange(-20.f, 20.f)),
					AtLow(QX, QY, 0.3f, Desert::HeightM(B) * KS * 100.f * 0.25f), FVector(KS)), true, 0.f);
				++Placed;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d koppie rocks"), Placed);
}

void AHoldoverDesertRange::ScatterOutcrops(FRandomStream& R)
{
	// Loose boulders and low outcrops across the plain: in clusters where the bedrock comes near the surface.
	constexpr float Cell = 7.f;
	const float X1 = GroundX0 + TilesX * TileSize, Y1 = GroundY0 + TilesY * TileSize;
	int32 Placed = 0;
	for (float X = GroundX0 + 2.f; X < X1 - 2.f; X += Cell)
	{
		for (float Y = GroundY0 + 2.f; Y < Y1 - 2.f; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			const float Roll = R.FRand();
			const float Rocky = Noise(PX, PY, 34.f, 5.2f);
			const float Chance = (0.04f + 0.5f * FMath::SmoothStep(0.55f, 0.8f, Rocky)) * RockDensity * Density;
			if (Roll > Chance || KeepClear(PX, PY, 2.5f) || NearShotSpot(PX, PY, 3.f, 9.f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			const bool bLane = LaneOpen(PX, PY) > 0.3f;
			// In the lane only low, half-buried rocks.
			UStaticMesh* M = Desert::Pick(bLane || L.FRand() < 0.55f ? Rocks : Boulders, L);
			if (!M)
			{
				continue;
			}
			const float Want = bLane ? L.FRandRange(0.3f, 0.8f) : L.FRandRange(0.5f, 2.6f);
			const float S = FMath::Clamp(Want / Desert::SizeM(M), 0.1f, 8.f);
			AddStatic(M, FTransform(FRotator(L.FRandRange(-15.f, 15.f), L.FRandRange(0.f, 360.f), L.FRandRange(-15.f, 15.f)),
				AtLow(PX, PY, Desert::WidthM(M) * S * 0.3f, Desert::HeightM(M) * S * 100.f * L.FRandRange(0.25f, 0.5f)), FVector(S)), true, Want < 1.f ? SmallCull * 2.f : 0.f);
			++Placed;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d outcrop rocks"), Placed);
}

void AHoldoverDesertRange::ScatterStones(FRandomStream& R)
{
	// Quartz and granite stones lying everywhere on the surface, thicker on the rocky ground.
	if (Stones.Num() + Pebbles.Num() + Rocks.Num() == 0)
	{
		return;
	}
	constexpr float Cell = 1.6f;
	int32 Placed = 0;
	for (float X = -60.f; X < BackstopToe + 30.f; X += Cell)
	{
		for (float Y = -DetailReach; Y < DetailReach; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			const float Roll = R.FRand();
			const FLinearColor W = SurfaceWeights(PX, PY);
			float Chance = (0.18f + 0.5f * Noise(PX, PY, 9.f, 3.7f)) * (1.f - 0.8f * W.R) * (1.f - W.B) * (1.f - 0.6f * W.G);
			Chance *= StoneDensity * Density;
			if (Roll > Chance || OnPad(PX, PY, 0.5f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			const float U = L.FRand();
			const TArray<UStaticMesh*>& List = U < 0.55f ? Stones : (U < 0.8f ? Pebbles : Rocks);
			UStaticMesh* M = Desert::Pick(List.Num() > 0 ? List : Stones, L);
			if (!M)
			{
				continue;
			}
			const float Want = &List == &Rocks ? L.FRandRange(0.12f, 0.3f) : L.FRandRange(0.4f, 1.2f) * FMath::Min(Desert::SizeM(M), 1.2f);
			const float S = FMath::Clamp(Want / Desert::SizeM(M), 0.05f, 3.f);
			AddStatic(M, FTransform(FRotator(L.FRandRange(-10.f, 10.f), L.FRandRange(0.f, 360.f), 0.f), At(PX, PY, Desert::HeightM(M) * S * 30.f), FVector(S)),
				false, SmallCull, false);
			++Placed;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d stones"), Placed);
}

// ---------------------------------------------------------------------------
// Plants

void AHoldoverDesertRange::GrowQuiverTrees(FRandomStream& R)
{
	// Quiver trees stand alone or in loose groups, mostly on the rocky slopes of the hills; a few dead ones.
	if (QuiverTrees.Num() == 0)
	{
		return;
	}
	constexpr float Cell = 14.f;
	const float X1 = GroundX0 + TilesX * TileSize, Y1 = GroundY0 + TilesY * TileSize;
	int32 Placed = 0;
	for (float X = GroundX0 + 3.f; X < X1 - 3.f; X += Cell)
	{
		for (float Y = GroundY0 + 3.f; Y < Y1 - 3.f; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			float Rocky = 0.f;
			KoppieAt(PX, PY, &Rocky);
			const float Grove = Noise(PX, PY, 45.f, 8.3f);
			const float Chance = (0.03f + 0.35f * Rocky + 0.25f * FMath::SmoothStep(0.6f, 0.8f, Grove)) * QuiverTreeDensity * Density;
			if (R.FRand() > Chance || KeepLow(PX, PY) || LaneOpen(PX, PY) > 0.05f || NearShotSpot(PX, PY, 4.f, 12.f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			const bool bDead = DeadQuiver.Num() > 0 && L.FRand() < 0.12f;
			UStaticMesh* M = Desert::Pick(bDead ? DeadQuiver : QuiverTrees, L);
			const float Want = bDead ? L.FRandRange(1.5f, 4.f) : L.FRandRange(2.5f, 7.f);
			const float S = FMath::Clamp(Want / Desert::HeightM(M), 0.3f, 4.f);
			const FVector Scale(S * L.FRandRange(0.9f, 1.1f), S * L.FRandRange(0.9f, 1.1f), S);
			AddStatic(M, Desert::Stand(AtLow(PX, PY, 0.5f, 10.f), L.FRandRange(0.f, 360.f), bDead ? L.FRandRange(0.f, 25.f) : L.FRandRange(0.f, 6.f),
				L.FRandRange(0.f, 360.f), Scale), true, 0.f);
			++Placed;
			// Fallen leaves and bark round its foot.
			for (int32 k = 0; k < 6 && Litter.Num() > 0; ++k)
			{
				const float A = L.FRandRange(0.f, UE_TWO_PI), D = L.FRandRange(0.3f, Want * 0.5f);
				const float QX = PX + D * FMath::Cos(A), QY = PY + D * FMath::Sin(A);
				UStaticMesh* B = Desert::Pick(Litter, L);
				const float BS = FMath::Clamp(L.FRandRange(0.15f, 0.5f) / Desert::SizeM(B), 0.05f, 3.f);
				AddStatic(B, FTransform(FRotator(0.f, L.FRandRange(0.f, 360.f), 0.f), At(QX, QY, 1.f), FVector(BS)), false, SmallCull, false);
			}
		}
	}
	// Two by the firing line, so the place has its character from the first look.
	for (const FVector2D& P : { FVector2D(-18.f, 21.f), FVector2D(9.f, -40.f) })
	{
		FRandomStream L(Seed + static_cast<int32>(P.X * 7.0));
		UStaticMesh* M = Desert::Pick(QuiverTrees, L);
		const float S = FMath::Clamp(L.FRandRange(4.f, 5.5f) / Desert::HeightM(M), 0.3f, 4.f);
		AddStatic(M, Desert::Stand(AtLow(static_cast<float>(P.X), static_cast<float>(P.Y), 0.5f, 10.f), L.FRandRange(0.f, 360.f), 3.f, L.FRandRange(0.f, 360.f), FVector(S)), true, 0.f);
		++Placed;
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d quiver trees"), Placed);
}

void AHoldoverDesertRange::GrowShrubs(FRandomStream& R)
{
	// The veld: grey-green and russet bushes a pace or two apart, bigger and closer on the hill feet and in the wash,
	// sparse and low in the cleared lane, none on the lines of fire.
	constexpr float Cell = 2.3f;
	const float X1 = GroundX0 + TilesX * TileSize, Y1 = GroundY0 + TilesY * TileSize;
	int32 Placed = 0;
	for (float X = GroundX0 + 0.5f; X < X1 - 0.5f; X += Cell)
	{
		for (float Y = GroundY0 + 0.5f; Y < Y1 - 0.5f; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			const float Roll = R.FRand();
			const bool bNear = FMath::Abs(PY) < DetailReach + 40.f || FVector2D(PX, PY).Size() < DetailReach + 40.f;
			const float Open = LaneOpen(PX, PY);
			float Rocky = 0.f;
			KoppieAt(PX, PY, &Rocky);
			const float Wd = WashDistance(PX, PY);
			const float Patch = Noise(PX, PY, 13.f, 1.9f);
			float Chance = (0.3f + 0.45f * Patch) * (1.f - 0.55f * Rocky) + (Wd < 9.f ? 0.35f : 0.f) + (Rocky > 0.2f && Rocky < 0.7f ? 0.2f : 0.f);
			Chance *= FMath::Lerp(1.f, 0.12f, Open) * (bNear ? 1.f : 0.45f) * ShrubDensity * Density;
			const FLinearColor W = SurfaceWeights(PX, PY);
			if (Roll > Chance || W.G > 0.5f || W.B > 0.3f || KeepClear(PX, PY, Open > 0.3f ? 1.f : 2.f) || NearShotSpot(PX, PY, 2.f, 6.f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			const bool bLow = KeepLow(PX, PY);
			const bool bBig = !bLow && BigShrubs.Num() > 0 && L.FRand() < (Wd < 9.f || Rocky > 0.15f ? 0.4f : 0.12f);
			const TArray<UStaticMesh*>& List = bBig ? BigShrubs : (bLow ? LowShrubs : Shrubs);
			UStaticMesh* M = Desert::Pick(List.Num() > 0 ? List : Shrubs, L);
			if (!M)
			{
				continue;
			}
			const float Want = bBig ? L.FRandRange(1.4f, 3.2f) : (bLow ? L.FRandRange(0.25f, 0.55f) : L.FRandRange(0.4f, 1.3f));
			const float S = FMath::Clamp(Want / Desert::HeightM(M), 0.15f, 4.f);
			const FVector Scale(S * L.FRandRange(0.85f, 1.2f), S * L.FRandRange(0.85f, 1.2f), S);
			AddStatic(M, Desert::Stand(AtLow(PX, PY, 0.2f, 4.f), L.FRandRange(0.f, 360.f), L.FRandRange(0.f, 6.f), L.FRandRange(0.f, 360.f), Scale),
				false, bBig ? 0.f : 260.f, true);
			++Placed;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d shrubs"), Placed);
}

void AHoldoverDesertRange::GrowSucculents(FRandomStream& R)
{
	// Low succulent cushions and creeping ice plants between the bushes and on the rock.
	if (Succulents.Num() == 0)
	{
		return;
	}
	constexpr float Cell = 1.4f;
	int32 Placed = 0;
	for (float X = -70.f; X < BackstopToe + 40.f; X += Cell)
	{
		for (float Y = -DetailReach; Y < DetailReach; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			const float Roll = R.FRand();
			const FLinearColor W = SurfaceWeights(PX, PY);
			float Chance = (0.06f + 0.3f * FMath::SmoothStep(0.5f, 0.8f, Noise(PX, PY, 8.f, 2.6f))) * (1.f - W.G) * (1.f - W.B) * (1.f - 0.7f * W.R) * (1.f + W.A);
			Chance *= FMath::Lerp(1.f, 0.4f, LaneOpen(PX, PY)) * SucculentDensity * Density;
			if (Roll > Chance || KeepClear(PX, PY, 0.3f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			UStaticMesh* M = Desert::Pick(Succulents, L);
			const float Want = L.FRandRange(0.15f, 0.55f);
			const float S = FMath::Clamp(Want / Desert::SizeM(M), 0.1f, 4.f);
			AddStatic(M, FTransform(FRotator(L.FRandRange(-5.f, 5.f), L.FRandRange(0.f, 360.f), 0.f), At(PX, PY, 1.f), FVector(S)), false, SmallCull, false);
			++Placed;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d succulents"), Placed);
}

void AHoldoverDesertRange::GrowGrass(FRandomStream& R)
{
	// Tufts of dry bunch grass: in the sand, along the wash, on the hump between the track's ruts.
	if (Grass.Num() == 0)
	{
		return;
	}
	constexpr float Cell = 1.1f;
	int32 Placed = 0;
	for (float X = -60.f; X < BackstopToe + 30.f; X += Cell)
	{
		for (float Y = -DetailReach; Y < DetailReach; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			const float Roll = R.FRand();
			const FLinearColor W = SurfaceWeights(PX, PY);
			float Rut = 0.f;
			const float Td = TrackDistance(PX, PY, &Rut);
			const bool bHump = Td < 0.45f;
			const float Drift = Noise(PX, PY, 10.f, 7.2f);
			float Chance = (0.05f + 0.3f * FMath::SmoothStep(0.55f, 0.8f, Drift) + 0.25f * W.R) * (1.f - W.A) * (1.f - W.B);
			if (bHump)
			{
				Chance = 0.7f;
			}
			else if (W.G > 0.3f || KeepClear(PX, PY, 0.4f))
			{
				continue;
			}
			if (Roll > Chance * GrassDensity * Density)
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			const int32 Clumps = L.RandRange(1, bHump ? 2 : 4);
			for (int32 k = 0; k < Clumps; ++k)
			{
				const float QX = PX + (k ? L.FRandRange(-0.35f, 0.35f) : 0.f), QY = PY + (k ? L.FRandRange(-0.35f, 0.35f) : 0.f);
				const float S = L.FRandRange(0.45f, 1.1f) * (KeepLow(QX, QY) ? 0.7f : 1.f);
				UStaticMesh* M = Desert::Pick(Grass, L);
				AddStatic(M, FTransform(FRotator(L.FRandRange(-6.f, 6.f), L.FRandRange(0.f, 360.f), 0.f), At(QX, QY, 2.f), FVector(S, S, S * L.FRandRange(0.8f, 1.3f))),
					false, SmallCull, false, DryGrassMats.FindRef(M));
				++Placed;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d grass tufts"), Placed);
}

void AHoldoverDesertRange::GrowFlowers(FRandomStream& R)
{
	// The last of the spring flowers: small drifts of orange, yellow and white in the sandier hollows.
	if (Flowers.Num() == 0)
	{
		return;
	}
	constexpr float Cell = 2.f;
	int32 Placed = 0;
	for (float X = -50.f; X < BackstopToe; X += Cell)
	{
		for (float Y = -DetailReach; Y < DetailReach; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			const float Drift = Noise(PX, PY, 16.f, 11.4f);
			if (R.FRand() > 0.7f * FMath::SmoothStep(0.68f, 0.82f, Drift) * FlowerDensity * Density || KeepClear(PX, PY, 0.5f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			// One kind per drift.
			const int32 Kind = FMath::Clamp(static_cast<int32>(Noise(PX, PY, 30.f, 5.5f) * Flowers.Num() * 1.6f) % Flowers.Num(), 0, Flowers.Num() - 1);
			UStaticMesh* M = Flowers[Kind];
			const int32 N = L.RandRange(2, 7);
			for (int32 k = 0; k < N; ++k)
			{
				const float QX = PX + L.FRandRange(-1.f, 1.f), QY = PY + L.FRandRange(-1.f, 1.f);
				const float S = FMath::Clamp(L.FRandRange(0.12f, 0.3f) / Desert::SizeM(M), 0.1f, 4.f);
				AddStatic(M, FTransform(FRotator(L.FRandRange(-5.f, 5.f), L.FRandRange(0.f, 360.f), 0.f), At(QX, QY, 1.f), FVector(S)), false, SmallCull * 0.8f, false);
				++Placed;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d flowers"), Placed);
}

void AHoldoverDesertRange::ScatterDeadWood(FRandomStream& R)
{
	// Dead branches, bleached sticks and bark: dropped by the bushes, washed up along the wash.
	if (DeadWood.Num() + Litter.Num() == 0)
	{
		return;
	}
	constexpr float Cell = 5.f;
	int32 Placed = 0;
	for (float X = -60.f; X < BackstopToe + 30.f; X += Cell)
	{
		for (float Y = -DetailReach; Y < DetailReach; Y += Cell)
		{
			const float PX = X + R.FRand() * Cell, PY = Y + R.FRand() * Cell;
			const float Wd = WashDistance(PX, PY);
			const float Chance = (0.1f + (Wd < 7.f ? 0.5f : 0.f)) * Density;
			if (R.FRand() > Chance || KeepClear(PX, PY, 0.5f))
			{
				continue;
			}
			FRandomStream L(R.RandHelper(1 << 30));
			const bool bStick = L.FRand() < 0.6f;
			UStaticMesh* M = Desert::Pick(bStick ? DeadWood : Litter, L);
			if (!M)
			{
				continue;
			}
			const float Want = bStick ? L.FRandRange(0.4f, 1.6f) : L.FRandRange(0.2f, 0.6f);
			const float S = FMath::Clamp(Want / Desert::SizeM(M), 0.05f, 4.f);
			AddStatic(M, FTransform(FRotator(L.FRandRange(-6.f, 6.f), L.FRandRange(0.f, 360.f), L.FRandRange(-6.f, 6.f)), At(PX, PY, 2.f), FVector(S)),
				false, SmallCull, false);
			++Placed;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Desert: %d dead wood"), Placed);
}

// ===========================================================================
// Range furniture

bool AHoldoverDesertRange::PlaceProp(const TArray<FString>& Names, const FVector& LocM, float YawDeg, bool bCollide, float Scale, float Pitch, float Roll)
{
	UStaticMesh* Mesh = nullptr;
	for (const FString& N : Names)
	{
		if (N.StartsWith(TEXT("/")) && !N.Contains(TEXT(".")) && N.EndsWith(TEXT("/")))
		{
			// A folder: its first mesh.
			const TArray<UStaticMesh*> In = MeshesUnder(N.LeftChop(1));
			Mesh = In.Num() > 0 ? In[0] : nullptr;
		}
		else
		{
			Mesh = N.StartsWith(TEXT("/")) ? LoadMesh(N) : LoadMesh(TEXT("/Game/Range/Props/") + N);
		}
		if (Mesh)
		{
			break;
		}
	}
	if (!Mesh)
	{
		return false;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetMobility(EComponentMobility::Static);
	C->SetupAttachment(Root);
	const FVector G = At(LocM.X, LocM.Y);
	C->SetRelativeLocation(FVector(G.X, G.Y, G.Z + LocM.Z * 100.f));
	C->SetRelativeRotation(FRotator(Pitch, YawDeg, Roll));
	C->SetRelativeScale3D(FVector(Scale));
	if (bCollide)
	{
		C->SetCollisionProfileName(TEXT("BlockAll"));
		C->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
	}
	else
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	C->RegisterComponent();
	AddInstanceComponent(C);
	return true;
}

UStaticMeshComponent* AHoldoverDesertRange::Beam(const FVector& A, const FVector& B, float W, float H, UMaterialInterface* Mat, float Roll, bool bCollide)
{
	// A box from A to B (cm), W wide and H deep, its length along local X.
	const FVector D = B - A;
	const FRotator Rot = FRotationMatrix::MakeFromX(D.GetSafeNormal()).Rotator() + FRotator(0.f, 0.f, Roll);
	UStaticMeshComponent* C = HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(), (A + B) * 0.5f, Rot,
		FVector(D.Size(), W, H), FLinearColor(0.3f, 0.25f, 0.2f), bCollide);
	if (C)
	{
		if (bCollide)
		{
			C->SetCollisionResponseToChannel(ECC_HoldoverBullet, ECR_Block);
			C->SetPhysMaterialOverride(WoodPhys);
		}
		if (Mat)
		{
			C->SetMaterial(0, Mat);
		}
	}
	return C;
}

UStaticMeshComponent* AHoldoverDesertRange::Rod(const FVector& A, const FVector& B, float Diameter, UMaterialInterface* Mat, const FLinearColor& Color, bool bCollide)
{
	// A cylinder from A to B (cm). Without collision it joins an instanced batch (fence posts, wires: thousands).
	const FVector D = B - A;
	const FRotator Rot = FRotationMatrix::MakeFromZ(D.GetSafeNormal()).Rotator();
	if (!bCollide)
	{
		UMaterialInterface* Use = Mat;
		if (!Use)
		{
			const uint32 Key = Color.ToFColor(false).DWColor();
			if (UMaterialInterface** Found = ColorMats.Find(Key))
			{
				Use = *Found;
			}
			else if (UMaterialInterface* BaseMat = HoldoverShapes::BaseMaterial())
			{
				UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this);
				MID->SetVectorParameterValue(TEXT("Color"), Color);
				KeepAlive.Add(MID);
				ColorMats.Add(Key, MID);
				Use = MID;
			}
		}
		AddStatic(HoldoverShapes::Cylinder(), FTransform(Rot, (A + B) * 0.5f, FVector(Diameter / 100.f, Diameter / 100.f, D.Size() / 100.f)),
			false, Diameter < 2.f ? 700.f : 0.f, Diameter >= 2.f, Use);
		return nullptr;
	}
	UStaticMeshComponent* C = HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cylinder(), (A + B) * 0.5f, Rot, FVector(Diameter, Diameter, D.Size()), Color, bCollide);
	if (C && Mat)
	{
		C->SetMaterial(0, Mat);
	}
	return C;
}

void AHoldoverDesertRange::BuildShelter()
{
	// A concrete firing line under a steel-framed shade roof of rusty corrugated iron, open at the front.
	UMaterialInterface* Concrete = LoadMaterial(MaterialFolder() / TEXT("MI_DesertConcrete.MI_DesertConcrete"));
	UMaterialInterface* Steel = LoadMaterial(MaterialFolder() / TEXT("MI_DesertSteel.MI_DesertSteel"));
	UMaterialInterface* Roof = LoadMaterial(MaterialFolder() / TEXT("MI_DesertRoof.MI_DesertRoof"));
	UMaterialInterface* Timber = LoadMaterial(MaterialFolder() / TEXT("MI_DesertTimber.MI_DesertTimber"));

	// The slab: 9.4 m deep, 23 m wide, 12 cm proud of the ground, its front edge chipped by years of boots.
	if (UStaticMeshComponent* Slab = Beam(FVector(-800.f, 0.f, 0.f), FVector(140.f, 0.f, 0.f), 2300.f, 24.f, Concrete))
	{
		Slab->SetPhysMaterialOverride(RockPhys);
	}
	const float Front = 40.f, Back = -720.f, Half = 1060.f;
	const float FrontH = 300.f, BackH = 250.f;
	for (float Y = -Half; Y <= Half + 1.f; Y += Half / 2.f)
	{
		for (const float X : { Front, Back })
		{
			const float Top = X == Front ? FrontH : BackH;
			if (UStaticMeshComponent* P = Beam(FVector(X, Y, 0.f), FVector(X, Y, Top + 12.f), 10.f, 10.f, Steel))
			{
				P->SetPhysMaterialOverride(MetalPhys);
			}
		}
	}
	Beam(FVector(Front, -Half - 30.f, FrontH + 6.f), FVector(Front, Half + 30.f, FrontH + 6.f), 8.f, 15.f, Steel);
	Beam(FVector(Back, -Half - 30.f, BackH + 6.f), FVector(Back, Half + 30.f, BackH + 6.f), 8.f, 15.f, Steel);
	const float Slope = (FrontH - BackH) / (Front - Back);
	for (float Y = -Half; Y <= Half + 1.f; Y += Half / 4.f)
	{
		Beam(FVector(Back - 50.f, Y, BackH + 18.f - 50.f * Slope), FVector(Front + 80.f, Y, FrontH + 18.f + 80.f * Slope), 6.f, 12.f, Steel);
	}
	// Roof sheets, slightly overlapped, each with its own little sag.
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan(Slope));
	int32 k = 0;
	for (float Y = -Half - 40.f; Y < Half + 40.f; Y += 86.f, ++k)
	{
		const float Z0 = BackH + 26.f - 50.f * Slope + (k % 3) * 0.6f;
		const float Z1 = FrontH + 26.f + 80.f * Slope + (k % 2) * 0.8f;
		if (UStaticMeshComponent* Sheet = Beam(FVector(Back - 50.f, Y + 45.f, Z0), FVector(Front + 80.f, Y + 45.f, Z1), 92.f, 1.5f, Roof))
		{
			Sheet->SetPhysMaterialOverride(MetalPhys);
		}
	}
	(void)Pitch;
	// Sun-bleached timber baffle boards along the front edge of the roof.
	Beam(FVector(Front + 82.f, -Half - 40.f, FrontH + 8.f), FVector(Front + 82.f, Half + 40.f, FrontH + 8.f), 4.f, 40.f, Timber);
	// Bay dividers: low timber screens between the benches.
	for (const float Y : { -260.f, 260.f, 780.f, -780.f })
	{
		Beam(FVector(-140.f, Y, 0.f), FVector(-140.f, Y, 160.f), 8.f, 8.f, Timber);
		Beam(FVector(30.f, Y, 0.f), FVector(30.f, Y, 160.f), 8.f, 8.f, Timber);
		for (float Z = 25.f; Z < 160.f; Z += 22.f)
		{
			Beam(FVector(-140.f, Y + 3.f, Z), FVector(30.f, Y + 3.f, Z), 2.5f, 19.f, Timber);
		}
	}
}

void AHoldoverDesertRange::PlaceSign(float X, float Y, const FString& Label)
{
	// A painted board on a steel post, facing the firing line.
	UMaterialInterface* Steel = LoadMaterial(MaterialFolder() / TEXT("MI_DesertSteel.MI_DesertSteel"));
	const FVector G = At(X, Y);
	Rod(G - FVector(0, 0, 40.f), G + FVector(0, 0, 150.f), 6.f, Steel, FLinearColor(0.2f, 0.15f, 0.1f), true);
	HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(), G + FVector(-4.f, 0.f, 140.f), FRotator::ZeroRotator, FVector(2.f, 70.f, 42.f), FLinearColor(0.75f, 0.72f, 0.66f), true);
	UTextRenderComponent* T = NewObject<UTextRenderComponent>(this);
	T->SetupAttachment(Root);
	T->SetRelativeLocation(G + FVector(-5.5f, 0.f, 140.f));
	T->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	T->SetText(FText::FromString(Label));
	T->SetTextRenderColor(FColor(25, 22, 20));
	T->SetWorldSize(26.f);
	T->SetHorizontalAlignment(EHTA_Center);
	T->SetVerticalAlignment(EVRTA_TextCenter);
	T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	T->RegisterComponent();
	AddInstanceComponent(T);
}

void AHoldoverDesertRange::PlaceRangeProps()
{
	constexpr float FaceShooter = 90.f; // the Blender props face Blender -Y (Unreal +Y)
	auto Text = [this](const FString& Label, const FVector& Where, float YawDeg, float Size, const FColor& Color)
	{
		UTextRenderComponent* T = NewObject<UTextRenderComponent>(this);
		T->SetupAttachment(Root);
		T->SetRelativeLocation(Where);
		T->SetRelativeRotation(FRotator(0.f, YawDeg, 0.f));
		T->SetText(FText::FromString(Label));
		T->SetTextRenderColor(Color);
		T->SetWorldSize(Size);
		T->SetHorizontalAlignment(EHTA_Center);
		T->SetVerticalAlignment(EVRTA_TextCenter);
		T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		T->RegisterComponent();
		AddInstanceComponent(T);
	};

	BuildShelter();
	constexpr float Slab = 0.12f; // props stand on the slab

	// Benches: yours just to your right, then four more bays.
	for (const float BY : { 1.1f, -5.2f, 6.4f, -10.f, 10.f })
	{
		if (!PlaceProp({ TEXT("SM_ShootingBench"), TEXT("SM_Bench") }, FVector(-0.3f, BY, Slab), FaceShooter))
		{
			HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(), At(-0.3f, BY) + FVector(0, 0, 100.f), FRotator::ZeroRotator, FVector(75.f, 140.f, 5.f), HoldoverShapes::Wood, true);
		}
	}
	for (const FVector& S : { FVector(-1.1f, -5.2f, Slab), FVector(-1.1f, 6.4f, Slab), FVector(-1.2f, 10.f, Slab) })
	{
		PlaceProp({ TEXT("SM_Stool") }, S, FaceShooter + 12.f);
	}
	PlaceProp({ TEXT("SM_AmmoCan") }, FVector(-0.45f, 1.55f, Slab + 0.905f), 90.f);
	PlaceProp({ TEXT("SM_SandbagRest"), TEXT("SM_Sandbags") }, FVector(-0.25f, -5.2f, Slab + 0.905f), FaceShooter);
	PlaceProp({ TEXT("SM_BrassBin"), TEXT("SM_SpentBrassBin") }, FVector(-2.6f, 3.4f, Slab), FaceShooter);

	// Kit on and behind the line: Poly Haven props (CC0).
	const FString PH = TEXT("/Game/Range/Desert/PolyHaven/");
	const FString WPH = TEXT("/Game/Range/Woods/PolyHaven/");
	PlaceProp({ PH + TEXT("ammo_box/") }, FVector(-0.4f, -4.7f, Slab + 0.905f), 80.f);
	PlaceProp({ PH + TEXT("ammo_box/") }, FVector(-1.6f, -7.4f, Slab), 12.f);
	PlaceProp({ PH + TEXT("wooden_military_crate/"), WPH + TEXT("old_military_crate/") }, FVector(-2.f, -8.2f, Slab), 95.f);
	PlaceProp({ PH + TEXT("metal_jerrycan_green/") }, FVector(-6.6f, -9.6f, Slab), 20.f);
	PlaceProp({ PH + TEXT("plastic_jerrycan/") }, FVector(-6.7f, -8.9f, Slab), 35.f);
	PlaceProp({ PH + TEXT("metal_jerrycan/") }, FVector(-6.5f, 9.8f, Slab), -15.f);
	PlaceProp({ PH + TEXT("plastic_crate_01/") }, FVector(-6.4f, 8.6f, Slab), 4.f);
	PlaceProp({ PH + TEXT("metal_trash_can/"), TEXT("/Game/Range/Woods/PolyHaven/Barrel_02/") }, FVector(-7.f, -2.6f, Slab), 30.f);
	PlaceProp({ PH + TEXT("plastic_monobloc_chair_01/") }, FVector(-5.4f, -3.8f, Slab), 140.f);
	PlaceProp({ PH + TEXT("plastic_monobloc_chair_01/") }, FVector(-5.9f, -5.2f, Slab), 205.f);
	PlaceProp({ PH + TEXT("outdoor_table_chair_set_01/") }, FVector(-5.6f, 4.6f, Slab), 180.f);
	PlaceProp({ PH + TEXT("portable_generator/") }, FVector(-8.9f, 6.5f, 0.f), 100.f);
	// Concrete barriers close the ends of the line.
	for (const float Y : { -12.3f, 12.3f })
	{
		PlaceProp({ PH + TEXT("concrete_road_barrier/") }, FVector(-0.5f, Y, 0.f), 0.f);
		PlaceProp({ PH + TEXT("concrete_road_barrier/") }, FVector(-4.2f, Y, 0.f), 0.f);
	}
	// A stack of old tyres by the parking spot and a rim lying in the sand.
	PlaceProp({ PH + TEXT("old_tyre/") }, FVector(-12.f, -14.5f, 0.f), 10.f);
	PlaceProp({ PH + TEXT("old_tyre/") }, FVector(-12.f, -14.5f, 0.22f), 47.f);
	PlaceProp({ PH + TEXT("old_tyre/") }, FVector(-12.7f, -15.6f, 0.f), 0.f, true, 1.f, 80.f, 0.f);
	PlaceProp({ PH + TEXT("rusted_wheel_rim_01/") }, FVector(-30.f, -40.f, 0.02f), 33.f, true, 1.f, 0.f, 82.f);
	PlaceProp({ PH + TEXT("barrel_03/") }, FVector(-10.6f, -12.2f, 0.f), 70.f);
	PlaceProp({ PH + TEXT("wooden_picnic_table/") }, FVector(-14.f, 9.f, 0.f), 75.f);
	// A tyre and a broken target frame at the foot of the backstop.
	PlaceProp({ PH + TEXT("old_tyre/") }, FVector(BackstopToe - 2.5f, 14.f, 0.f), 5.f, true, 1.f, 85.f, 10.f);
	PlaceProp({ PH + TEXT("old_tyre/") }, FVector(BackstopToe - 3.f, -16.f, 0.f), 60.f);

	// Firing line: a painted line on the slab's front edge.
	HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(), FVector(125.f, 0.f, 12.4f), FRotator::ZeroRotator, FVector(8.f, 2200.f, 1.f), FLinearColor(0.75f, 0.55f, 0.05f), false);

	// Distance boards along the left, facing you.
	for (const int32 D : Desert::SignDistances)
	{
		const float X = static_cast<float>(D);
		const FString Id = FString::FromInt(D);
		if (!PlaceProp({ TEXT("SM_DistanceMarker_") + Id + TEXT("m"), TEXT("SM_Sign_") + Id + TEXT("m") }, FVector(X, SignY(X), 0.f), FaceShooter))
		{
			PlaceSign(X, SignY(X), Id + TEXT(" m"));
		}
	}
	if (!PlaceProp({ TEXT("SM_Sign_FiringLine"), TEXT("SM_FiringLineSign") }, FVector(0.6f, -12.9f, 0.f), FaceShooter))
	{
		Text(TEXT("FIRING LINE"), At(0.6f, -12.9f) + FVector(0, 0, 160.f), 180.f, 16.f, FColor(200, 160, 20));
	}
	PlaceProp({ TEXT("SM_Sign_CeaseFire"), TEXT("SM_CeaseFireSign") }, FVector(-10.f, -13.f, 0.f), FaceShooter + 25.f);

	// A red range flag on a pole at the left end: up while the range is live.
	{
		const FVector G = At(-1.f, -14.2f);
		Rod(G - FVector(0, 0, 50.f), G + FVector(0, 0, 520.f), 5.f, LoadMaterial(MaterialFolder() / TEXT("MI_DesertSteel.MI_DesertSteel")), FLinearColor(0.4f, 0.4f, 0.4f), true);
		HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(), G + FVector(0.f, -45.f, 470.f), FRotator(0.f, 0.f, -4.f), FVector(0.6f, 85.f, 55.f), FLinearColor(0.55f, 0.04f, 0.03f), false);
	}

	// A range rules board on the shelter's back left post.
	const FVector Board = At(-7.1f, -10.6f) + FVector(12.f, 0.f, 162.f);
	HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(), Board, FRotator::ZeroRotator, FVector(2.f, 70.f, 52.f), FLinearColor(0.62f, 0.6f, 0.55f), false);
	Text(TEXT("RANGE RULES"), Board + FVector(1.6f, 0.f, 18.f), 0.f, 6.f, FColor(20, 20, 20));
	Text(TEXT("Treat every gun as loaded"), Board + FVector(1.6f, 0.f, 8.f), 0.f, 3.2f, FColor(30, 30, 30));
	Text(TEXT("Muzzle downrange"), Board + FVector(1.6f, 0.f, 2.f), 0.f, 3.2f, FColor(30, 30, 30));
	Text(TEXT("Finger off the trigger"), Board + FVector(1.6f, 0.f, -4.f), 0.f, 3.2f, FColor(30, 30, 30));
	Text(TEXT("Eyes and ears on"), Board + FVector(1.6f, 0.f, -10.f), 0.f, 3.2f, FColor(30, 30, 30));
	Text(TEXT("CEASE FIRE means stop"), Board + FVector(1.6f, 0.f, -18.f), 0.f, 3.4f, FColor(120, 10, 10));
}

void AHoldoverDesertRange::BuildFences()
{
	// Farm fences of crooked wooden posts and plain wire, along both sides of the range and across the back.
	UMaterialInterface* Timber = LoadMaterial(MaterialFolder() / TEXT("MI_DesertTimber.MI_DesertTimber"));
	const FLinearColor Wire(0.32f, 0.3f, 0.28f);
	auto Run = [&](const FVector2D& A, const FVector2D& B, int32 Salt)
	{
		FRandomStream L(Seed + Salt);
		const float Len = static_cast<float>(FVector2D::Distance(A, B));
		const int32 N = FMath::Max(1, FMath::RoundToInt(Len / 4.5f));
		TArray<FVector> Tops;
		for (int32 i = 0; i <= N; ++i)
		{
			const FVector2D P = FMath::Lerp(A, B, static_cast<float>(i) / N) + FVector2D(L.FRandRange(-0.15f, 0.15f), L.FRandRange(-0.15f, 0.15f));
			const float PX = static_cast<float>(P.X), PY = static_cast<float>(P.Y);
			if (KeepClear(PX, PY, 0.f) && TrackDistance(PX, PY) < 2.5f)
			{
				Tops.Add(FVector::ZeroVector); // a gap where the track goes through
				continue;
			}
			const FVector G = At(PX, PY);
			const float H = (i % 6 == 0 ? 135.f : 118.f) + L.FRandRange(-6.f, 6.f);
			const FVector Lean(L.FRandRange(-5.f, 5.f), L.FRandRange(-5.f, 5.f), 0.f);
			Rod(G - FVector(0, 0, 30.f), G + FVector(0, 0, H) + Lean, i % 6 == 0 ? 14.f : 9.f, Timber, FLinearColor(0.35f, 0.3f, 0.24f), false);
			Tops.Add(G + Lean * 0.9f);
		}
		for (int32 i = 0; i < Tops.Num() - 1; ++i)
		{
			if (Tops[i].IsZero() || Tops[i + 1].IsZero())
			{
				continue;
			}
			for (const float Z : { 30.f, 58.f, 86.f, 112.f })
			{
				const FVector Sag(0.f, 0.f, -2.5f);
				const FVector Mid = (Tops[i] + Tops[i + 1]) * 0.5f + Sag;
				Rod(Tops[i] + FVector(0, 0, Z), Mid + FVector(0, 0, Z), 0.5f, nullptr, Wire, false);
				Rod(Mid + FVector(0, 0, Z), Tops[i + 1] + FVector(0, 0, Z), 0.5f, nullptr, Wire, false);
			}
		}
	};
	Run(FVector2D(-40.f, -62.f), FVector2D(350.f, -64.f), 1);
	Run(FVector2D(-40.f, 66.f), FVector2D(350.f, 63.f), 2);
	Run(FVector2D(-40.f, -62.f), FVector2D(-40.f, 66.f), 3);
}

void AHoldoverDesertRange::BuildPowerLine()
{
	// A farm power line on wooden poles crossing the plain behind the range, from horizon to horizon.
	UMaterialInterface* Timber = LoadMaterial(MaterialFolder() / TEXT("MI_DesertTimber.MI_DesertTimber"));
	const FLinearColor Wire(0.12f, 0.12f, 0.12f);
	TArray<TArray<FVector>> Spans;
	FVector Prev[3];
	bool bHave = false;
	for (float Y = -1400.f; Y <= 1400.f; Y += 70.f)
	{
		const float X = -95.f + 25.f * Desert::Wobble(Y * 0.2f, 1.7f);
		const FVector G = At(X, Y);
		const float H = 900.f;
		Rod(G - FVector(0, 0, 80.f), G + FVector(0, 0, H), 24.f, Timber, FLinearColor(0.3f, 0.25f, 0.2f), FMath::Abs(Y) < 240.f);
		Rod(G + FVector(0, -130.f, H - 40.f), G + FVector(0, 130.f, H - 40.f), 11.f, Timber, FLinearColor(0.3f, 0.25f, 0.2f), false);
		const FVector Pts[3] = { G + FVector(0, -115.f, H - 30.f), G + FVector(0, 0.f, H + 5.f), G + FVector(0, 115.f, H - 30.f) };
		if (bHave)
		{
			for (int32 w = 0; w < 3; ++w)
			{
				// Each wire sags in a few straight pieces.
				constexpr int32 Pieces = 6;
				FVector Last = Prev[w];
				for (int32 s = 1; s <= Pieces; ++s)
				{
					const float T = static_cast<float>(s) / Pieces;
					const FVector P = FMath::Lerp(Prev[w], Pts[w], T) - FVector(0, 0, 160.f * 4.f * T * (1.f - T));
					Rod(Last, P, 1.6f, nullptr, Wire, false);
					Last = P;
				}
			}
		}
		for (int32 w = 0; w < 3; ++w)
		{
			Prev[w] = Pts[w];
		}
		bHave = true;
	}
}

// ===========================================================================
// Light

void AHoldoverDesertRange::SpawnLightingIfMissing()
{
	UWorld* World = GetWorld();
	if (!World || LevelHasSun())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const FRotator SunRot(-SunPitch, SunBearing + 180.f, 0.f); // the light travels away from where the sun stands
	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.f, 0.f, 1000.f), GetActorRotation() + SunRot, Params))
	{
		Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			L->SetIntensity(SunLux);
			L->bUseTemperature = true;
			L->Temperature = SunKelvin;
			L->SetAtmosphereSunLight(true);
			L->LightSourceAngle = 0.53f;
			L->DynamicShadowDistanceMovableLight = 30000.f;
			L->MarkRenderStateDirty();
		}
		SpawnedHelpers.Add(Sun);
	}

	if (ASkyAtmosphere* Sky = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		if (USkyAtmosphereComponent* C = Sky->GetComponent())
		{
			// Dry air: a deep sky overhead, a little dust low down.
			C->SetMieScatteringScale(C->MieScatteringScale * SkyHaze);
			C->SetMieAnisotropy(0.8f);
		}
		SpawnedHelpers.Add(Sky);
	}

	if (bClouds)
	{
		if (AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>(AVolumetricCloud::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
		{
			SpawnedHelpers.Add(Clouds);
		}
	}

	if (ASkyLight* SkyLight = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0.f, 0.f, 500.f), FRotator::ZeroRotator, Params))
	{
		SkyLight->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (USkyLightComponent* C = SkyLight->GetLightComponent())
		{
			C->bRealTimeCapture = true;
			C->SetIntensity(SkyLightIntensity);
			C->MarkRenderStateDirty();
			C->RecaptureSky();
		}
		SpawnedHelpers.Add(SkyLight);
	}

	if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		if (UExponentialHeightFogComponent* F = Fog->GetComponent())
		{
			F->SetFogDensity(FogDensity);
			F->SetFogHeightFalloff(FogFalloff);
			F->SetFogInscatteringColor(FogColor);
			F->SetStartDistance(3000.f);
			F->SetVolumetricFog(false);
			F->SetDirectionalInscatteringExponent(8.f);
			F->SetDirectionalInscatteringColor(FLinearColor(0.4f, 0.32f, 0.22f));
		}
		SpawnedHelpers.Add(Fog);
	}

	if (APostProcessVolume* PP = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		PP->bUnbound = true;
		FPostProcessSettings& S = PP->Settings;
		S.bOverride_AutoExposureMethod = true;
		S.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		S.bOverride_AutoExposureMinBrightness = true;
		S.AutoExposureMinBrightness = EyeMinEV;
		S.bOverride_AutoExposureMaxBrightness = true;
		S.AutoExposureMaxBrightness = EyeMaxEV;
		S.bOverride_AutoExposureSpeedUp = true;
		S.AutoExposureSpeedUp = 2.f;
		S.bOverride_AutoExposureSpeedDown = true;
		S.AutoExposureSpeedDown = 1.f;
		S.bOverride_AutoExposureBias = true;
		S.AutoExposureBias = ExposureBias;
		S.bOverride_LocalExposureHighlightContrastScale = true;
		S.LocalExposureHighlightContrastScale = HighlightContrast;
		S.bOverride_LocalExposureShadowContrastScale = true;
		S.LocalExposureShadowContrastScale = ShadowContrast;
		S.bOverride_WhiteTemp = true;
		S.WhiteTemp = WhiteBalance;
		S.bOverride_ColorSaturation = true;
		S.ColorSaturation = FVector4(1.f, 1.f, 1.f, Saturation);
		S.bOverride_ColorContrast = true;
		S.ColorContrast = FVector4(1.f, 1.f, 1.f, Contrast);
		S.bOverride_VignetteIntensity = true;
		S.VignetteIntensity = 0.f;
		S.bOverride_BloomIntensity = true;
		S.BloomIntensity = Bloom;
		SpawnedHelpers.Add(PP);
	}
}

// ===========================================================================
// Check pictures

void AHoldoverDesertRange::UpdateRangeShots(float DeltaSeconds)
{
	const int32 Mode = HoldoverDebug::RangeShots();
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (Mode <= 0 || !PC)
	{
		return;
	}
#if WITH_EDITOR
	if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
	{
		return;
	}
#endif
	ShotClock += DeltaSeconds;
	constexpr float Settle = 7.f;
	if (ShotStep == 0)
	{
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
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ACameraActor* Cam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params))
		{
			Cam->GetCameraComponent()->SetFieldOfView(90.f);
			Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
			PC->SetViewTarget(Cam);
			ShotCamera = Cam;
		}
		ShotStep = 1;
		ShotClock = 0.f;
	}
	const int32 Spot = (ShotStep - 1) / 2;
	if (Spot >= UE_ARRAY_COUNT(Desert::Shots))
	{
		if (Mode == 1)
		{
			HoldoverDebug::CVarRangeShots->Set(0, ECVF_SetByConsole);
			PC->ConsoleCommand(TEXT("quit"));
		}
		return;
	}
	const Desert::FShot& S = Desert::Shots[Spot];
	if ((ShotStep % 2) == 1)
	{
		if (ShotCamera)
		{
			const float Z = OnPad(S.X, S.Y) ? 12.f : 0.f; // the slab
			const FVector Local(S.X * 100.f, S.Y * 100.f, GroundHeightM(S.X, S.Y) * 100.f + Z + S.Up * 100.f);
			ShotCamera->SetActorLocationAndRotation(GetActorTransform().TransformPosition(Local),
				(GetActorRotation().Quaternion() * FRotator(S.Pitch, S.Yaw, 0.f).Quaternion()).Rotator());
		}
		ShotClock = 0.f;
		ShotFrameStart = GFrameCounter;
		++ShotStep;
	}
	else if (ShotClock >= Settle)
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/range") / (FString(S.Name) + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		const double Fps = static_cast<double>(GFrameCounter - ShotFrameStart) / FMath::Max(ShotClock, 0.1f);
		UE_LOG(LogTemp, Log, TEXT("[Holdover] Range shot %s, %.0f fps while settling"), *File, Fps);
		ShotClock = 0.f;
		++ShotStep;
	}
}
