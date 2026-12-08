#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HoldoverScoreMonitor.generated.h"

class USceneComponent;
class UWidgetComponent;
class SWidget;

/**
 * The range's electronic scoring monitor: a screen on a stand on the shooting bench, like the target-sensor
 * systems real ranges use. It shows the last paper target hit with every hole numbered, the ring and X of each
 * shot, group size and centre, the shot count with hits and misses, splits, and which steel is still standing.
 * Nothing is drawn over the player's view: you glance down at it. The actor's +X faces the shooter.
 */
UCLASS()
class HOLDOVER_API AHoldoverScoreMonitor : public AActor
{
	GENERATED_BODY()

public:
	AHoldoverScoreMonitor();

	virtual void Tick(float DeltaSeconds) override;

	/** The screen surface (its +X is the side that shows the picture). */
	USceneComponent* GetScreenComponent() const;

	/** Screen brightness: 1 on the gray range (weak sun); in a range lit by a real-strength sun about 450 (the forest sets it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monitor", meta = (ClampMin = "0.1", ClampMax = "2000"))
	float ScreenBrightness = 1.f;

	float AmbientScale = 1.f;
	FLinearColor SceneTint = FLinearColor::White;

	/**
	 * Auto-brightness, like a real outdoor panel's light sensor: the time of day and weather (Environment) turn the
	 * screen down as the light falls, 1 = full brightness, so it is not a white glare at dusk and night.
	 */
	void SetAmbientScale(float InScale, const FLinearColor& InSceneTint = FLinearColor::White);

	/** Width of the visible screen, cm (about a 17 inch panel). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monitor")
	float ScreenWidthCm = 37.f;

	/** How far the screen leans back, degrees, so it reads well when you look down at it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monitor")
	float ScreenTilt = 14.f;

	/** Height of the screen's centre above the bench top, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monitor")
	float ScreenHeight = 21.f;

	/** Turn on the bench to face where the player stands when the game starts (only around the vertical axis). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monitor")
	bool bFacePlayer = true;

	/** Lane name shown on the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monitor")
	FString LaneName = TEXT("LANE 1");

	/** Screen resolution in pixels. */
	static constexpr int32 PixelsX = 1200;
	static constexpr int32 PixelsY = 750;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Build();
	void Redraw();
	void FacePlayer();

	UPROPERTY(VisibleAnywhere, Category = "Monitor")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TObjectPtr<UWidgetComponent> Screen;

	TSharedPtr<SWidget> ScreenWidget;
	FDelegateHandle ChangedHandle;
	bool bFacedPlayer = false;
};
