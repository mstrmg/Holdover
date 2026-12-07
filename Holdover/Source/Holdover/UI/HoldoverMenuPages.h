#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

class AHoldoverPlayerController;

/**
 * Pages of the pause menu. The menu lists them in its left column, sorted by Order. Settings is built in; other parts
 * of the game add their own page (gun customization, drills) by registering it, without editing the menu:
 *
 *   static HoldoverMenu::FAutoRegisterPage GRegisterGuns({ TEXT("Guns"), TEXT("Guns"), 20, true,
 *       [](AHoldoverPlayerController& PC) { return SNew(SMyPage).Controller(&PC); } });
 *
 * The game is paused while the menu is open: the world doesn't tick, Slate does.
 */
namespace HoldoverMenu
{
	struct FPage
	{
		/** Stable name, e.g. "Guns". */
		FName Id;
		/** Shown in the left column. */
		FString Label;
		/** Resume = 0, Settings = 10, Reset range = 900, Quit = 1000. */
		int32 Order = 100;
		/** true: the page gets the whole width right of the left column; false: a column the width of the settings list. */
		bool bWide = false;
		/** Builds the page; called each time it is opened. PC.GetPawn() is the AHoldoverCharacter. */
		TFunction<TSharedRef<SWidget>(AHoldoverPlayerController& PC)> Make;
	};

	HOLDOVER_API void RegisterPage(FPage Page);
	HOLDOVER_API const TArray<FPage>& GetPages();

	/** Registers a page from a file-scope static. */
	struct HOLDOVER_API FAutoRegisterPage
	{
		explicit FAutoRegisterPage(FPage Page) { RegisterPage(MoveTemp(Page)); }
	};
}
