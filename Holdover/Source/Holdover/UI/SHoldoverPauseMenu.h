#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class AHoldoverPlayerController;
class SBox;
class SHoldoverSettingsPanel;

/**
 * The pause menu: a left column (Resume, Settings, pages other parts of the game register, Reset range, Quit) and the
 * open page on the right. Opens on a quick reference of the current keys, since the game shows no HUD.
 * The range stays visible behind a darkening that fades out to the right.
 */
class HOLDOVER_API SHoldoverPauseMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHoldoverPauseMenu) : _Controller(nullptr) {}
		SLATE_ARGUMENT(AHoldoverPlayerController*, Controller)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	TSharedPtr<SHoldoverSettingsPanel> GetSettingsPanel() const { return SettingsPanel; }

	/** Opens a page by id ("Settings", or a registered page's id). NAME_None = the quick reference. */
	void OpenPage(FName Id);

private:
	TWeakObjectPtr<AHoldoverPlayerController> Controller;
	FName CurrentPage;
	bool bWidePage = false;
	bool bPeeking = false;
	bool bConfirmQuit = false;
	TSharedPtr<SBox> PageHost;
	TSharedPtr<SHoldoverSettingsPanel> SettingsPanel;

	TSharedRef<SWidget> MakeNavColumn();
	TSharedRef<SWidget> MakeNavItem(const FText& Label, FName PageId, TFunction<void()> OnClick, bool bDanger = false);
	TSharedRef<SWidget> MakeQuickReference();
	TSharedRef<SWidget> MakeQuitConfirm();
	FText GetStatusLine() const;
	void Resume();
};
