#pragma once

#include "CoreMinimal.h"
#include "UI/SHoldoverMenuWidgets.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class AHoldoverPlayerController;
class SVerticalBox;
class SWidgetSwitcher;
class UHoldoverUserSettings;

/**
 * The settings: four tabs (Gameplay, Controls, Graphics, Audio), a scrolling list of settings, and an info column that
 * explains whatever the mouse is over (what it does, its default, what it costs). Every change applies at once;
 * the menu saves when it closes.
 */
class HOLDOVER_API SHoldoverSettingsPanel : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnPeek, bool);

	SLATE_BEGIN_ARGS(SHoldoverSettingsPanel) : _Controller(nullptr) {}
		SLATE_ARGUMENT(AHoldoverPlayerController*, Controller)
		/** Hold-to-look button on the graphics page: true while held (the menu hides itself). */
		SLATE_EVENT(FOnPeek, OnPeek)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SHoldoverSettingsPanel() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** Shows a tab: 0 Gameplay, 1 Controls, 2 Graphics, 3 Audio (used by the picture test). */
	void SelectTab(int32 Index);

	/** Esc while a confirm box is up answers it; returns true when handled. */
	bool HandleEscape();

private:
	enum class ETab : uint8 { Gameplay, Controls, Graphics, Audio, Num };

	TWeakObjectPtr<AHoldoverPlayerController> Controller;
	FOnPeek OnPeek;
	ETab Tab = ETab::Gameplay;
	TSharedPtr<SWidgetSwitcher> Pages;

	// Info column
	FHoldoverSettingInfo Info;
	void ShowInfo(const FHoldoverSettingInfo& InInfo) { Info = InInfo; }
	FHoldoverSettingInfo TabIntro(ETab ForTab) const;
	TSharedRef<SWidget> MakeInfoColumn();
	TSharedRef<SWidget> MakeCostLine(const FText& Label, TFunction<int32()> Cost);

	// Status line at the bottom (key swaps, benchmark result...)
	FText Status;
	FLinearColor StatusColor;
	double StatusUntil = 0.0;
	void SetStatus(const FText& Text, const FLinearColor& Color, double Seconds = 6.0);

	// Pages
	TSharedRef<SWidget> MakeTabBar();
	TSharedRef<SWidget> MakeScrollPage(const TSharedRef<SVerticalBox>& Content);
	TSharedRef<SWidget> MakeGameplayPage();
	TSharedRef<SWidget> MakeControlsPage();
	TSharedRef<SWidget> MakeGraphicsPage();
	TSharedRef<SWidget> MakeAudioPage();
	TSharedRef<SWidget> MakeFooter();
	void ResetCurrentPage();

	// Row helpers
	TSharedRef<SWidget> Row(const FText& Label, const FHoldoverSettingInfo& RowInfo, const TSharedRef<SWidget>& Control, float Indent = 0.f);
	TSharedRef<SWidget> ChoiceRow(const FText& Label, const FHoldoverSettingInfo& RowInfo, const TArray<FText>& Options,
		TFunction<int32()> Get, TFunction<void(int32)> Set, float Indent = 0.f);
	TSharedRef<SWidget> ToggleRow(const FText& Label, const FHoldoverSettingInfo& RowInfo, TFunction<bool()> Get, TFunction<void(bool)> Set);
	TSharedRef<SWidget> SliderRow(const FText& Label, const FHoldoverSettingInfo& RowInfo, float Min, float Max, float Step,
		TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FText(float)> Format, TFunction<void()> OnReleased = nullptr);
	TSharedRef<SWidget> QualityRow(const FText& Label, const FHoldoverSettingInfo& RowInfo, int32 (UHoldoverUserSettings::*Getter)() const,
		void (UHoldoverUserSettings::*Setter)(int32));
	TSharedRef<SWidget> BindingRow(FName Action);

	// Changes
	UHoldoverUserSettings* Settings() const;
	void GameplayChanged();
	void GraphicsChanged();
	void AudioChanged();

	// Display changes wait for a "keep these?" answer
	bool bConfirmOpen = false;
	double ConfirmDeadline = 0.0;
	TArray<FIntPoint> Resolutions;
	void ApplyDisplayChange();
	void AnswerConfirm(bool bKeep);
	TSharedRef<SWidget> MakeConfirmBox();

	// Hardware benchmark
	bool bMeasuring = false;
	void RunBenchmark();

	// Audio samples
	void PlaySample(int32 Group);
};
