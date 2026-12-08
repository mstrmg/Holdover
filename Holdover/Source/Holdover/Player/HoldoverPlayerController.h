#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/PlayerController.h"
#include "HoldoverPlayerController.generated.h"

class SHoldoverPauseMenu;
class SWidget;

/**
 * The player's controller. Owns the pause menu (Esc, or the second menu key, Tab by default) and the optional frame
 * rate readout, and applies the saved settings when play starts.
 */
UCLASS()
class HOLDOVER_API AHoldoverPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Pauses the game, lets go of every held key and shows the menu with the mouse cursor. */
	void OpenMenu();
	/** Saves the settings, hides the menu and goes back to the game. */
	void CloseMenu();
	bool IsMenuOpen() const { return Menu.IsValid(); }

	/** The menu's "Reset the range": the same as the reset key, then back to the game. */
	void ResetRangeFromMenu();
	void QuitFromMenu();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SHoldoverPauseMenu> Menu;
	TSharedPtr<SWidget> FrameRate;

	// Picture test (holdover.MenuShots 1): opens each page, saves a picture of it, then quits.
	FTSTicker::FDelegateHandle ShotsTicker;
	int32 ShotsStep = -1;
	double ShotsNextAt = 0.0;
	bool bShotsAssistOn = false; // assisted mode switched on for the picture, put back once the picture is saved
	bool TickMenuShots(float DeltaTime);
};
