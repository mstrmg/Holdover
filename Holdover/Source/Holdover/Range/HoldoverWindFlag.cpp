#include "Range/HoldoverWindFlag.h"

#include "Ballistics/HoldoverAtmosphere.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/HoldoverShapes.h"
#include "Engine/World.h"

AHoldoverWindFlag::AHoldoverWindFlag()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void AHoldoverWindFlag::BeginPlay()
{
	Super::BeginPlay();

	// Steel pole, a little ball on top; bullets pass the pole (thin) but it still blocks them if hit.
	HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cylinder(), FVector(0.f, 0.f, PoleHeight * 0.5f), FRotator::ZeroRotator,
		FVector(3.2f, 3.2f, PoleHeight), FLinearColor(0.32f, 0.33f, 0.33f), true);
	HoldoverShapes::AddShape(this, Root, HoldoverShapes::Sphere(), FVector(0.f, 0.f, PoleHeight + 2.f), FRotator::ZeroRotator,
		FVector(6.f), FLinearColor(0.75f, 0.72f, 0.2f), false);

	const float SegLen = FlagLength / NumSegments;
	for (int32 i = 0; i < NumSegments; ++i)
	{
		// Streamers taper: narrower towards the free end.
		const float W = FlagWidth * FMath::Lerp(1.f, 0.55f, static_cast<float>(i) / (NumSegments - 1));
		UStaticMeshComponent* S = HoldoverShapes::AddShape(this, Root, HoldoverShapes::Cube(), FVector(0.f, 0.f, PoleHeight),
			FRotator::ZeroRotator, FVector(SegLen + 0.5f, 0.4f, W), FlagColor, false);
		if (S)
		{
			S->SetMobility(EComponentMobility::Movable);
			S->SetCastShadow(true);
			Segments.Add(S);
		}
	}
}

void AHoldoverWindFlag::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	const UHoldoverAtmosphereSubsystem* Atmos = World ? World->GetSubsystem<UHoldoverAtmosphereSubsystem>() : nullptr;
	if (!Atmos || Segments.Num() == 0 || DeltaSeconds <= 0.f)
	{
		return;
	}

	const FVector Top = GetActorLocation() + FVector(0.f, 0.f, PoleHeight - 4.f);
	const FVector Wind = Atmos->GetWindAt(Top + FVector(FlagLength * 0.5f, 0.f, 0.f));
	const float Speed = FVector2D(Wind.X, Wind.Y).Size() / 100.f; // m/s

	// Angle from hanging straight down: roughly linear up to "standing out" at about 15 mph.
	const float TargetHang = FMath::Clamp(Speed / FullOutWindMps, 0.f, 1.f) * 88.f;
	// Cloth swings like a damped pendulum towards it.
	const float Stiff = 14.f, Damp = 5.f;
	HangVel += ((TargetHang - HangDeg) * Stiff - HangVel * Damp) * DeltaSeconds;
	HangDeg = FMath::Clamp(HangDeg + HangVel * DeltaSeconds, 0.f, 95.f);

	if (Speed > 0.05f)
	{
		const FVector2D Want = FVector2D(Wind.X, Wind.Y).GetSafeNormal();
		FlowDir = (FlowDir + (Want - FlowDir) * FMath::Min(1.f, DeltaSeconds * (1.f + Speed))).GetSafeNormal();
	}

	// Flutter: faster and harder in stronger wind, travelling down the streamer.
	FlutterPhase += DeltaSeconds * (2.f + Speed * 2.2f) * 2.f * PI;
	const float FlutterAmp = FMath::Clamp(Speed * 4.f, 0.f, 22.f);

	const FVector Flow(FlowDir.X, FlowDir.Y, 0.f);
	const FVector Side(-FlowDir.Y, FlowDir.X, 0.f);
	const float SegLen = FlagLength / Segments.Num();
	FVector Joint = Top;
	for (int32 i = 0; i < Segments.Num(); ++i)
	{
		const float T = static_cast<float>(i) / Segments.Num();
		// Free end droops a bit more in light air and waves more.
		const float Hang = FMath::DegreesToRadians(FMath::Clamp(HangDeg - (1.f - HangDeg / 90.f) * T * 12.f, 0.f, 95.f));
		const float Wave = FMath::DegreesToRadians(FlutterAmp * (0.3f + T) * FMath::Sin(FlutterPhase - T * 4.f));
		FVector Dir = Flow * FMath::Sin(Hang) - FVector::UpVector * FMath::Cos(Hang);
		Dir = (Dir * FMath::Cos(Wave) + Side * FMath::Sin(Wave)).GetSafeNormal();

		const FVector Centre = Joint + Dir * (SegLen * 0.5f);
		// The streamer's long axis follows Dir; its flat face stays upright-ish (cloth hangs from the pole edge).
		const FRotator Rot = FRotationMatrix::MakeFromXZ(Dir, FVector::UpVector - Dir * FVector::DotProduct(FVector::UpVector, Dir) + Flow * 0.01f).Rotator();
		// At full hang the cloth's width runs down from the pole, which is the segment's Z; when limp it folds along the pole.
		Segments[i]->SetWorldLocationAndRotation(Centre - FVector(0.f, 0.f, Segments[i]->GetComponentScale().Z * 50.f * FMath::Sin(Hang)), Rot);
		Joint += Dir * SegLen;
	}
}
