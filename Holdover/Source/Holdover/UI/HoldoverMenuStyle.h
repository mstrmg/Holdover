#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SWidget.h"

/**
 * The look of every menu page: colors, fonts, brushes and a few building blocks, so pages from other parts of the
 * game (gun customization, drills) match the settings menu. Everything is made in code (no assets).
 *
 * Palette: warm charcoal panels, off-white text, a muted range-flag amber for what is selected.
 */
namespace HoldoverMenuStyle
{
	// Colors (linear, ready for Slate).
	HOLDOVER_API FLinearColor Text();        // main text, warm off-white
	HOLDOVER_API FLinearColor Muted();       // secondary text
	HOLDOVER_API FLinearColor Faint();       // hints, disabled
	HOLDOVER_API FLinearColor Accent();      // amber: selection, slider fill, focus
	HOLDOVER_API FLinearColor AccentDim();   // amber at low strength (hover wash)
	HOLDOVER_API FLinearColor Warning();     // brick red: quit, conflicts
	HOLDOVER_API FLinearColor Good();        // sage green: saved, low cost

	/** Roboto at a size; Weight is "Light", "Regular" or "Bold". LetterSpacing in 1/1000 em. */
	HOLDOVER_API FSlateFontInfo Font(int32 Size, const FName Weight = TEXT("Regular"), int32 LetterSpacing = 0);

	// Brushes (owned by the style, valid for the whole game).
	HOLDOVER_API const FSlateBrush* Panel();       // big translucent panel
	HOLDOVER_API const FSlateBrush* Card();        // card inside a panel
	HOLDOVER_API const FSlateBrush* Row();         // a setting row
	HOLDOVER_API const FSlateBrush* RowHover();    // a setting row under the mouse
	HOLDOVER_API const FSlateBrush* Field();       // a control's well (choice, key)
	HOLDOVER_API const FSlateBrush* FieldHover();
	HOLDOVER_API const FSlateBrush* FieldActive(); // amber outline (capturing a key)
	HOLDOVER_API const FSlateBrush* AccentBar();   // solid amber (selected tab underline, nav marker)
	HOLDOVER_API const FSlateBrush* Solid();       // plain white, tint it
	HOLDOVER_API const FSlateBrush* Backdrop();    // left-to-right darkening over the whole screen
	HOLDOVER_API const FButtonStyle& FlatButton(); // borderless button with a soft hover wash
	HOLDOVER_API const FButtonStyle& OutlineButton(); // outlined button (Keep, Reset page)
	HOLDOVER_API const FSliderStyle& Slider();
	HOLDOVER_API const FScrollBarStyle& ScrollBar();
	HOLDOVER_API const FScrollBoxStyle& ScrollBox(); // list with soft fades at the edges where it runs on

	/** An upper-case, spaced-out section title with a thin rule under it. */
	HOLDOVER_API TSharedRef<SWidget> SectionHeader(const FText& Title);

	/** A card with padding around some content. */
	HOLDOVER_API TSharedRef<SWidget> MakeCard(const TSharedRef<SWidget>& Content, const FMargin& Padding = FMargin(24.f));

	/** A text button in the menu's style. bPrimary = amber outline. */
	HOLDOVER_API TSharedRef<SWidget> MakeButton(const FText& Label, FSimpleDelegate OnClicked, bool bPrimary = false);
}
