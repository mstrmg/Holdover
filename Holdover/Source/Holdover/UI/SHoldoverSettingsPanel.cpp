#include "UI/SHoldoverSettingsPanel.h"

#include "Audio/HoldoverAudio.h"
#include "Containers/Ticker.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/HoldoverCharacter.h"
#include "Player/HoldoverPlayerController.h"
#include "Settings/HoldoverUserSettings.h"
#include "Sound/SoundBase.h"
#include "UI/HoldoverMenuStyle.h"
#include "Weapons/HoldoverGun.h"
#include "Weapons/HoldoverGunData.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "HoldoverSettings"

namespace S = HoldoverMenuStyle;

namespace
{
	FHoldoverSettingInfo MakeInfo(const FText& Title, const FText& Body, const FText& Default = FText::GetEmpty(), int32 Gpu = -1, int32 Cpu = -1, int32 Memory = -1)
	{
		FHoldoverSettingInfo I;
		I.Title = Title;
		I.Body = Body;
		I.Default = Default;
		I.GpuCost = Gpu;
		I.CpuCost = Cpu;
		I.MemoryCost = Memory;
		return I;
	}

	FText Percent(float V) { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.f))); }

	const TArray<FText>& LevelNames()
	{
		static const TArray<FText> Names = { LOCTEXT("Low", "Low"), LOCTEXT("Medium", "Medium"), LOCTEXT("High", "High"), LOCTEXT("Ultra", "Ultra") };
		return Names;
	}

	const TArray<FText>& OffOn()
	{
		static const TArray<FText> Names = { LOCTEXT("Off", "Off"), LOCTEXT("On", "On") };
		return Names;
	}

	const float FrameLimits[] = { 30.f, 60.f, 90.f, 120.f, 144.f, 165.f, 240.f, 0.f };
	const float BackgroundVolumes[] = { 0.f, 0.25f, 1.f };
	constexpr int32 SampleGunshots = 0, SampleHandling = 1, SampleImpacts = 2, SampleAmbience = 3, SampleMaster = 4;
	constexpr double ConfirmSeconds = 15.0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Building

void SHoldoverSettingsPanel::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;
	OnPeek = InArgs._OnPeek;
	Info = TabIntro(Tab);
	StatusColor = S::Muted();

	// Display resolutions this screen offers, at least 1280 wide; 1080p always in the list.
	TArray<FIntPoint> Supported;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported);
	for (const FIntPoint& R : Supported)
	{
		if (R.X >= 1280 && R.Y >= 720)
		{
			Resolutions.AddUnique(R);
		}
	}
	for (const FIntPoint& R : { FIntPoint(1280, 720), FIntPoint(1600, 900), FIntPoint(1920, 1080), FIntPoint(2560, 1440) })
	{
		if (Supported.Num() == 0 || R == FIntPoint(1920, 1080))
		{
			Resolutions.AddUnique(R);
		}
	}
	if (UHoldoverUserSettings* S0 = Settings())
	{
		Resolutions.AddUnique(S0->GetScreenResolution());
	}
	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeTabBar()
			]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 18.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBorder)
					.BorderImage(S::Panel())
					.Padding(FMargin(18.f, 4.f, 10.f, 14.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.f)
						[
							SAssignNew(Pages, SWidgetSwitcher)
							.WidgetIndex_Lambda([this]() { return int32(Tab); })
							+ SWidgetSwitcher::Slot()[MakeGameplayPage()]
							+ SWidgetSwitcher::Slot()[MakeControlsPage()]
							+ SWidgetSwitcher::Slot()[MakeGraphicsPage()]
							+ SWidgetSwitcher::Slot()[MakeAudioPage()]
						]
						// The footer sits inside the dark panel so its text never lands on the bright range.
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 14.f, 12.f)
						[
							SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(S::Solid()).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.08f))]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 14.f, 0.f)
						[
							MakeFooter()
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(18.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(400.f)
					[
						MakeInfoColumn()
					]
				]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			MakeConfirmBox()
		]
	];
}

SHoldoverSettingsPanel::~SHoldoverSettingsPanel()
{
	if (bConfirmOpen)
	{
		AnswerConfirm(false); // menu closed while asking: go back to what worked
	}
}

UHoldoverUserSettings* SHoldoverSettingsPanel::Settings() const
{
	return UHoldoverUserSettings::Get();
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeTabBar()
{
	TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
	const FText Names[] = { LOCTEXT("TabGameplay", "Gameplay"), LOCTEXT("TabControls", "Controls"), LOCTEXT("TabGraphics", "Graphics"), LOCTEXT("TabAudio", "Audio") };
	for (int32 i = 0; i < int32(ETab::Num); ++i)
	{
		const ETab ThisTab = ETab(i);
		Bar->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(&S::FlatButton())
			.ContentPadding(FMargin(18.f, 10.f, 18.f, 0.f))
			.OnClicked_Lambda([this, ThisTab]()
			{
				Tab = ThisTab;
				Info = TabIntro(Tab);
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Names[i].ToString().ToUpper()))
					.Font(S::Font(17, TEXT("Bold"), 200))
					.ColorAndOpacity_Lambda([this, ThisTab]() { return FSlateColor(Tab == ThisTab ? S::Text() : S::Muted()); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SBox).HeightOverride(3.f)
					[
						SNew(SImage)
						.Image(S::AccentBar())
						.ColorAndOpacity_Lambda([this, ThisTab]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, Tab == ThisTab ? 1.f : 0.f)); })
					]
				]
			]
		];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Bar]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(S::Solid()).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.10f))]
		];
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeScrollPage(const TSharedRef<SVerticalBox>& Content)
{
	return SNew(SScrollBox)
		.Style(&S::ScrollBox()) // soft fades where the list runs on above or below
		.ScrollBarStyle(&S::ScrollBar())
		.ScrollBarThickness(FVector2D(6.f, 6.f))
		.ScrollBarPadding(FMargin(8.f, 0.f, 0.f, 0.f))
		+ SScrollBox::Slot().Padding(0.f, 0.f, 6.f, 16.f)
		[
			Content
		];
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeInfoColumn()
{
	return SNew(SBorder)
		.BorderImage(S::Panel())
		.Padding(FMargin(26.f, 24.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(3.f).WidthOverride(36.f).HAlign(HAlign_Left)
				[
					SNew(SImage).Image(S::AccentBar())
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return Info.Title; })
				.Font(S::Font(22, TEXT("Bold")))
				.ColorAndOpacity(S::Text())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return Info.Body; })
				.Font(S::Font(15))
				.LineHeightPercentage(1.18f)
				.ColorAndOpacity(S::Muted())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Visibility_Lambda([this]() { return Info.Default.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				.Text_Lambda([this]() { return FText::Format(LOCTEXT("DefaultFmt", "Default: {0}"), Info.Default); })
				.Font(S::Font(14, TEXT("Bold"), 60))
				.ColorAndOpacity(S::Faint())
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				.Visibility_Lambda([this]() { return (Info.GpuCost >= 0 || Info.CpuCost >= 0 || Info.MemoryCost >= 0) ? EVisibility::Visible : EVisibility::Collapsed; })
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("CostTitle", "COST OF RAISING IT"))
					.Font(S::Font(12, TEXT("Bold"), 200))
					.ColorAndOpacity(S::Accent())
				]
				+ SVerticalBox::Slot().AutoHeight()[MakeCostLine(LOCTEXT("CostGpu", "Graphics card"), [this]() { return Info.GpuCost; })]
				+ SVerticalBox::Slot().AutoHeight()[MakeCostLine(LOCTEXT("CostCpu", "Processor"), [this]() { return Info.CpuCost; })]
				+ SVerticalBox::Slot().AutoHeight()[MakeCostLine(LOCTEXT("CostMem", "Memory"), [this]() { return Info.MemoryCost; })]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SSpacer)]
		];
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeCostLine(const FText& Label, TFunction<int32()> Cost)
{
	static const FText Words[] = { LOCTEXT("Cost0", "none"), LOCTEXT("Cost1", "low"), LOCTEXT("Cost2", "medium"), LOCTEXT("Cost3", "high") };
	TSharedRef<SHorizontalBox> Bars = SNew(SHorizontalBox);
	for (int32 i = 0; i < 3; ++i)
	{
		Bars->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(22.f).HeightOverride(6.f)
			[
				SNew(SImage)
				.Image(S::Solid())
				.ColorAndOpacity_Lambda([Cost, i]()
				{
					const int32 C = Cost();
					if (i >= C) return FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.10f));
					return FSlateColor(C >= 3 ? S::Warning() : (C == 2 ? S::Accent() : S::Good()));
				})
			]
		];
	}
	return SNew(SHorizontalBox)
		.Visibility_Lambda([Cost]() { return Cost() >= 0 ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 3.f)
		[
			SNew(STextBlock).Text(Label).Font(S::Font(14)).ColorAndOpacity(S::Muted())
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bars]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(58.f)
			[
				SNew(STextBlock)
				.Text_Lambda([Cost]() { return Words[FMath::Clamp(Cost(), 0, 3)]; })
				.Font(S::Font(13, TEXT("Bold")))
				.ColorAndOpacity(S::Text())
			]
		];
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeFooter()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(&S::OutlineButton())
			.ContentPadding(FMargin(18.f, 9.f))
			.OnClicked_Lambda([this]() { ResetCurrentPage(); return FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					return Tab == ETab::Controls ? LOCTEXT("ResetKeys", "Put back the default keys") : LOCTEXT("ResetPage", "Put this page back to defaults");
				})
				.Font(S::Font(14, TEXT("Bold"), 80))
				.ColorAndOpacity(S::Text())
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(22.f, 0.f)
		[
			SNew(STextBlock)
			.Text_Lambda([this]()
			{
				if (FPlatformTime::Seconds() < StatusUntil) return Status;
				return LOCTEXT("SavedHint", "Changes take effect right away and are saved when you close the menu.");
			})
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(FPlatformTime::Seconds() < StatusUntil ? StatusColor : S::Muted()); })
			.Font(S::Font(14))
			.AutoWrapText(true)
		];
}

void SHoldoverSettingsPanel::SetStatus(const FText& Text, const FLinearColor& Color, double Seconds)
{
	Status = Text;
	StatusColor = Color;
	StatusUntil = FPlatformTime::Seconds() + Seconds;
}

// ---------------------------------------------------------------------------------------------------------------------
// Row helpers

TSharedRef<SWidget> SHoldoverSettingsPanel::Row(const FText& Label, const FHoldoverSettingInfo& RowInfo, const TSharedRef<SWidget>& Control, float Indent)
{
	return SNew(SHoldoverSettingRow)
		.Label(Label)
		.Info(RowInfo)
		.Indent(Indent)
		.OnHovered(FOnHoldoverInfo::CreateSP(this, &SHoldoverSettingsPanel::ShowInfo))
		[
			Control
		];
}

TSharedRef<SWidget> SHoldoverSettingsPanel::ChoiceRow(const FText& Label, const FHoldoverSettingInfo& RowInfo, const TArray<FText>& Options,
	TFunction<int32()> Get, TFunction<void(int32)> Set, float Indent)
{
	return Row(Label, RowInfo,
		SNew(SHoldoverChoice)
		.Options(Options)
		.Selected_Lambda([Get]() { return Get(); })
		.OnChanged_Lambda([Set](int32 V) { Set(V); }),
		Indent);
}

TSharedRef<SWidget> SHoldoverSettingsPanel::ToggleRow(const FText& Label, const FHoldoverSettingInfo& RowInfo, TFunction<bool()> Get, TFunction<void(bool)> Set)
{
	return Row(Label, RowInfo,
		SNew(SHoldoverChoice)
		.Options(OffOn())
		.Wrap(true)
		.Selected_Lambda([Get]() { return Get() ? 1 : 0; })
		.OnChanged_Lambda([Set](int32 V) { Set(V == 1); }));
}

TSharedRef<SWidget> SHoldoverSettingsPanel::SliderRow(const FText& Label, const FHoldoverSettingInfo& RowInfo, float Min, float Max, float Step,
	TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FText(float)> Format, TFunction<void()> OnReleased)
{
	return Row(Label, RowInfo,
		SNew(SHoldoverValueSlider)
		.Min(Min)
		.Max(Max)
		.Step(Step)
		.Value_Lambda([Get]() { return Get(); })
		.OnChanged_Lambda([Set](float V) { Set(V); })
		.Format_Lambda([Format](float V) { return Format(V); })
		.OnReleased_Lambda([OnReleased]() { if (OnReleased) OnReleased(); }));
}

TSharedRef<SWidget> SHoldoverSettingsPanel::QualityRow(const FText& Label, const FHoldoverSettingInfo& RowInfo,
	int32 (UHoldoverUserSettings::*Getter)() const, void (UHoldoverUserSettings::*Setter)(int32))
{
	return ChoiceRow(Label, RowInfo, LevelNames(),
		[this, Getter]() { UHoldoverUserSettings* St = Settings(); return St ? FMath::Clamp((St->*Getter)(), 0, 3) : 3; },
		[this, Setter](int32 V)
		{
			if (UHoldoverUserSettings* St = Settings())
			{
				(St->*Setter)(V);
				GraphicsChanged();
			}
		});
}

// ---------------------------------------------------------------------------------------------------------------------
// Tab intros (shown in the info column until the mouse is over a setting)

FHoldoverSettingInfo SHoldoverSettingsPanel::TabIntro(ETab ForTab) const
{
	switch (ForTab)
	{
	case ETab::Gameplay:
		return MakeInfo(LOCTEXT("IntroGameplay", "Gameplay"),
			LOCTEXT("IntroGameplayBody", "How the guns are run and how your eyes and hands feel: full manual or assisted reloads, field of view, mouse speed and how much the gun lags behind your view.\n\nMove the mouse over any setting to read what it does."));
	case ETab::Controls:
		return MakeInfo(LOCTEXT("IntroControls", "Controls"),
			LOCTEXT("IntroControlsBody", "Every gun operation has its own key. Click a key box, then press the new key, mouse button or wheel direction.\n\nIf that key was already used, the two actions swap keys, so nothing is ever left doing two things.\n\nRight-click a box to clear it. Esc cancels. Mouse look can't be moved; its speed is on the Gameplay page."));
	case ETab::Graphics:
		return MakeInfo(LOCTEXT("IntroGraphics", "Graphics"),
			LOCTEXT("IntroGraphicsBody", "Every preset is made for 1920 x 1080 at 60 frames a second. Ultra is the look the forest was built and tuned with.\n\nThe game stays paused behind the menu, so each change shows on the range straight away. Hold \"Look at the range\" to hide the menu and judge it.\n\nThe forest is heavy on the processor more than the graphics card: if the frame rate dips while turning, lower Foliage and View distance first."));
	case ETab::Audio:
	default:
		return MakeInfo(LOCTEXT("IntroAudio", "Audio"),
			LOCTEXT("IntroAudioBody", "Volumes for each kind of sound. Let go of a slider to hear a sample at the new level.\n\nGunshots are recorded loud, as they are on a real range; turning them down does not change how the other sounds are heard."));
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Gameplay

void SHoldoverSettingsPanel::GameplayChanged()
{
	if (UHoldoverUserSettings* St = Settings())
	{
		St->NotifyChanged();
	}
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeGameplayPage()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& W) { Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[W]; };
	UHoldoverUserSettings* St = Settings();
	if (!St)
	{
		return MakeScrollPage(Box);
	}
	TWeakObjectPtr<UHoldoverUserSettings> WeakSt(St);

	Add(S::SectionHeader(LOCTEXT("SecHandling", "Gun handling")));
	Add(ChoiceRow(LOCTEXT("Mode", "Controls mode"),
		MakeInfo(LOCTEXT("Mode", "Controls mode"),
			LOCTEXT("ModeBody", "Full manual: every step is its own key. Drop or stow the magazine, insert a new one, drop the slide. A fresh gun has an empty chamber until you rack it.\n\nAssisted: the \"magazine in\" key (E) does the whole reload: the old magazine comes out, a fresh one goes in, and the slide or bolt is dropped if it was locked open.\n\nIn both modes you still rack the first round in, clear jams with the right drill, run the safety and check the chamber yourself."),
			LOCTEXT("ModeDefault", "Full manual")),
		{ LOCTEXT("ModeManual", "Full manual"), LOCTEXT("ModeAssisted", "Assisted") },
		[WeakSt]() { return WeakSt.IsValid() && WeakSt->bAssistedMode ? 1 : 0; },
		[this, WeakSt](int32 V)
		{
			if (!WeakSt.IsValid()) return;
			WeakSt->bAssistedMode = V == 1;
			GameplayChanged();
			SetStatus(V == 1 ? LOCTEXT("AssistOn", "Assisted: E now does the whole reload.") : LOCTEXT("AssistOff", "Full manual: every step on its own key again."), S::Accent());
		}));

	// Sub-options, only shown in assisted mode.
	TSharedRef<SVerticalBox> Assist = SNew(SVerticalBox)
		.Visibility_Lambda([WeakSt]() { return WeakSt.IsValid() && WeakSt->bAssistedMode ? EVisibility::Visible : EVisibility::Collapsed; });
	Assist->AddSlot().AutoHeight().Padding(0.f, 1.f)
	[
		ChoiceRow(LOCTEXT("Partial", "Magazine with rounds left"),
			MakeInfo(LOCTEXT("Partial", "Magazine with rounds left"),
				LOCTEXT("PartialBody", "What the assisted reload does with the magazine coming out when it still has rounds in it.\n\nKeep in pouch: it goes to the back of your pouch with its rounds (a tactical reload; a little slower).\nDrop: it falls to the ground, like a speed reload. You can pick it up later with F.\n\nAn empty magazine is always dropped."),
				LOCTEXT("PartialDefault", "Keep in pouch")),
			{ LOCTEXT("KeepInPouch", "Keep in pouch"), LOCTEXT("DropMag", "Drop") },
			[WeakSt]() { return WeakSt.IsValid() && WeakSt->AssistPartialMag == EHoldoverPartialMag::Drop ? 1 : 0; },
			[this, WeakSt](int32 V) { if (WeakSt.IsValid()) { WeakSt->AssistPartialMag = V == 1 ? EHoldoverPartialMag::Drop : EHoldoverPartialMag::KeepInPouch; GameplayChanged(); } },
			24.f)
	];
	Assist->AddSlot().AutoHeight().Padding(0.f, 1.f)
	[
		ChoiceRow(LOCTEXT("Release", "Drop the slide after reloading"),
			MakeInfo(LOCTEXT("Release", "Drop the slide after reloading"),
				LOCTEXT("ReleaseBody", "When the slide or bolt is locked open on an empty gun, the assisted reload finishes by dropping it, which chambers a round.\n\nTurn this off to do that last step yourself with the slide stop (T) or by racking (R)."),
				LOCTEXT("On", "On")),
			OffOn(),
			[WeakSt]() { return WeakSt.IsValid() && WeakSt->bAssistReleaseSlide ? 1 : 0; },
			[this, WeakSt](int32 V) { if (WeakSt.IsValid()) { WeakSt->bAssistReleaseSlide = V == 1; GameplayChanged(); } },
			24.f)
	];
	Add(Assist);

	Add(S::SectionHeader(LOCTEXT("SecEyes", "Eyes")));
	Add(SliderRow(LOCTEXT("Fov", "Field of view"),
		MakeInfo(LOCTEXT("Fov", "Field of view"),
			LOCTEXT("FovBody", "How wide you see, side to side, in degrees. 90 is close to what your eyes take in on a monitor at a normal distance; your hands and the gun are drawn at the same angle, so nothing gets stretched.\n\nWider shows more of the range but makes far targets smaller."),
			LOCTEXT("FovDefault", "90°")),
		70.f, 110.f, 1.f,
		[WeakSt]() { return WeakSt.IsValid() ? WeakSt->FieldOfView : 90.f; },
		[this, WeakSt](float V) { if (WeakSt.IsValid()) { WeakSt->FieldOfView = V; GameplayChanged(); } },
		[](float V) { return FText::FromString(FString::Printf(TEXT("%d°"), FMath::RoundToInt(V))); }));

	Add(S::SectionHeader(LOCTEXT("SecMouse", "Mouse")));
	Add(SliderRow(LOCTEXT("Sens", "Mouse speed"),
		MakeInfo(LOCTEXT("Sens", "Mouse speed"), LOCTEXT("SensBody", "How far your view turns for a move of the mouse."), LOCTEXT("SensDefault", "0.50")),
		0.05f, 2.f, 0.01f,
		[WeakSt]() { return WeakSt.IsValid() ? WeakSt->MouseSensitivity : 0.5f; },
		[this, WeakSt](float V) { if (WeakSt.IsValid()) { WeakSt->MouseSensitivity = V; GameplayChanged(); } },
		[](float V) { return FText::FromString(FString::Printf(TEXT("%.2f"), V)); }));
	Add(SliderRow(LOCTEXT("AimSens", "Mouse speed while aiming"),
		MakeInfo(LOCTEXT("AimSens", "Mouse speed while aiming"),
			LOCTEXT("AimSensBody", "Share of the mouse speed you keep with the sights up. Below 100% makes fine corrections on far targets easier. It blends in as the gun comes up, so there is no jump."),
			LOCTEXT("AimSensDefault", "100%")),
		0.2f, 1.5f, 0.05f,
		[WeakSt]() { return WeakSt.IsValid() ? WeakSt->AimSensitivity : 1.f; },
		[this, WeakSt](float V) { if (WeakSt.IsValid()) { WeakSt->AimSensitivity = V; GameplayChanged(); } },
		[](float V) { return Percent(V); }));
	Add(ToggleRow(LOCTEXT("Invert", "Invert mouse up and down"),
		MakeInfo(LOCTEXT("Invert", "Invert mouse up and down"), LOCTEXT("InvertBody", "On: pushing the mouse forward looks down, like a flight stick."), LOCTEXT("Off", "Off")),
		[WeakSt]() { return WeakSt.IsValid() && WeakSt->bInvertMouseY; },
		[this, WeakSt](bool b) { if (WeakSt.IsValid()) { WeakSt->bInvertMouseY = b; GameplayChanged(); } }));

	Add(S::SectionHeader(LOCTEXT("SecWeight", "Gun weight")));
	Add(SliderRow(LOCTEXT("Sway", "Gun lag and sway"),
		MakeInfo(LOCTEXT("Sway", "Gun lag and sway"),
			LOCTEXT("SwayBody", "How much the gun trails behind your view when you turn and shifts when you start, stop or step sideways, as a real gun's weight does in your hands. Rifles lag more than pistols, and less while aiming.\n\n0% holds the gun fixed to your view; 200% is very heavy."),
			LOCTEXT("SwayDefault", "100%")),
		0.f, 2.f, 0.05f,
		[WeakSt]() { return WeakSt.IsValid() ? WeakSt->SwayStrength : 1.f; },
		[this, WeakSt](float V) { if (WeakSt.IsValid()) { WeakSt->SwayStrength = V; GameplayChanged(); } },
		[](float V) { return Percent(V); }));

	return MakeScrollPage(Box);
}

// ---------------------------------------------------------------------------------------------------------------------
// Controls

TSharedRef<SWidget> SHoldoverSettingsPanel::BindingRow(FName Action)
{
	const FHoldoverBindingInfo* BI = UHoldoverUserSettings::FindBindingInfo(Action);
	check(BI);
	FHoldoverSettingInfo RowInfo = MakeInfo(BI->Name, BI->Description,
		BI->DefaultSecondary.IsValid()
			? FText::Format(LOCTEXT("TwoKeys", "{0}, {1}"), SHoldoverKeyButton::KeyName(BI->DefaultPrimary), SHoldoverKeyButton::KeyName(BI->DefaultSecondary))
			: SHoldoverKeyButton::KeyName(BI->DefaultPrimary));

	auto KeyBox = [this, Action, BI](int32 Slot)
	{
		return SNew(SHoldoverKeyButton)
			.Locked(Slot == 0 && BI->bPrimaryLocked)
			.Key_Lambda([this, Action, Slot]() { UHoldoverUserSettings* St = Settings(); return St ? St->GetKey(Action, Slot) : FKey(); })
			.OnKeyChosen_Lambda([this, Action, Slot](const FKey& NewKey)
			{
				UHoldoverUserSettings* St = Settings();
				if (!St) return;
				if (UHoldoverUserSettings::IsReservedKey(NewKey))
				{
					SetStatus(LOCTEXT("Reserved", "Esc is kept for opening and closing this menu."), S::Warning());
					return;
				}
				FName Swapped;
				if (!St->SetKey(Action, Slot, NewKey, Swapped))
				{
					return;
				}
				St->NotifyChanged();
				const FHoldoverBindingInfo* Mine = UHoldoverUserSettings::FindBindingInfo(Action);
				const FHoldoverBindingInfo* Other = Swapped.IsNone() ? nullptr : UHoldoverUserSettings::FindBindingInfo(Swapped);
				if (Other && Swapped != Action)
				{
					SetStatus(FText::Format(LOCTEXT("Swapped", "{0} is now \"{1}\". \"{2}\" took its old key."),
						SHoldoverKeyButton::KeyName(NewKey), Mine->Name, Other->Name), S::Accent(), 8.0);
				}
				else
				{
					SetStatus(FText::Format(LOCTEXT("Bound", "{0} is now \"{1}\"."), SHoldoverKeyButton::KeyName(NewKey), Mine->Name), S::Good());
				}
			})
			.OnCleared_Lambda([this, Action, Slot]()
			{
				if (UHoldoverUserSettings* St = Settings())
				{
					St->ClearKey(Action, Slot);
					St->NotifyChanged();
				}
			});
	};

	return Row(BI->Name, RowInfo,
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)[KeyBox(0)]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f, 0.f, 0.f)[KeyBox(1)]);
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeControlsPage()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	// Column titles over the key boxes.
	Box->AddSlot().AutoHeight().Padding(14.f, 18.f, 10.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ControlsHint", "Click a box, then press the new key. Right-click clears it."))
			.Font(S::Font(14))
			.ColorAndOpacity(S::Muted())
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(380.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("KeyCol", "KEY")).Font(S::Font(12, TEXT("Bold"), 200)).ColorAndOpacity(S::Muted())
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("AltCol", "SECOND KEY")).Font(S::Font(12, TEXT("Bold"), 200)).ColorAndOpacity(S::Muted())
				]
			]
		]
	];

	FString LastSection;
	for (const FHoldoverBindingInfo& BI : UHoldoverUserSettings::BindingInfos())
	{
		if (BI.Section.ToString() != LastSection)
		{
			LastSection = BI.Section.ToString();
			Box->AddSlot().AutoHeight()[S::SectionHeader(BI.Section)];
			if (BI.Section.EqualTo(LOCTEXT("SecMove", "Moving")))
			{
				// Mouse look is fixed; show it so the list is complete.
				Box->AddSlot().AutoHeight().Padding(0.f, 1.f)
				[
					Row(LOCTEXT("Look", "Look around"),
						MakeInfo(LOCTEXT("Look", "Look around"), LOCTEXT("LookBody", "Always the mouse. Speed, aiming speed and invert are on the Gameplay page.")),
						SNew(SBorder).BorderImage(S::Field()).Padding(FMargin(10.f, 8.f)).HAlign(HAlign_Center)
						[
							SNew(STextBlock).Text(LOCTEXT("MouseFixed", "Mouse")).Font(S::Font(15, TEXT("Bold"), 30)).ColorAndOpacity(S::Muted())
						])
				];
			}
		}
		Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[BindingRow(BI.Action)];
	}
	return MakeScrollPage(Box);
}

// ---------------------------------------------------------------------------------------------------------------------
// Graphics

void SHoldoverSettingsPanel::GraphicsChanged()
{
	if (UHoldoverUserSettings* St = Settings())
	{
		St->GraphicsPreset = St->MatchPreset();
		St->ApplyNonResolutionSettings();
	}
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeGraphicsPage()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& W) { Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[W]; };
	UHoldoverUserSettings* St = Settings();
	if (!St)
	{
		return MakeScrollPage(Box);
	}
	TWeakObjectPtr<UHoldoverUserSettings> WeakSt(St);

	// ---- Preset
	Add(S::SectionHeader(LOCTEXT("SecPreset", "Preset")));
	Add(ChoiceRow(LOCTEXT("Preset", "Graphics preset"),
		MakeInfo(LOCTEXT("Preset", "Graphics preset"),
			LOCTEXT("PresetBody", "Sets every quality line below at once. All presets aim at 1920 x 1080.\n\nUltra: the look the forest was built with: full Lumen light, sharp shadows, the full forest, render scale Auto.\nHigh: one step down on light, shadows and plants; render scale Auto. Best first try if Ultra dips below 60.\nMedium: keeps Lumen light but thins the forest and draws at 67%, upscaled by TSR.\nLow: no Lumen (flat light under the trees), short draw distance, 50% upscaled.\n\nChange any single line and the preset shows Custom."),
			LOCTEXT("PresetDefault", "Ultra"), 3, 3, 2),
		{ LevelNames()[0], LevelNames()[1], LevelNames()[2], LevelNames()[3], LOCTEXT("Custom", "Custom") },
		[WeakSt]() { return WeakSt.IsValid() ? int32(WeakSt->MatchPreset()) : 3; },
		[this, WeakSt](int32 V)
		{
			if (!WeakSt.IsValid() || V == int32(EHoldoverGraphicsPreset::Custom)) return;
			WeakSt->ApplyGraphicsPreset(EHoldoverGraphicsPreset(V));
			SetStatus(FText::Format(LOCTEXT("PresetSet", "{0} preset applied."), LevelNames()[V]), S::Good());
		}));
	Add(Row(LOCTEXT("Bench", "Find the best preset for this PC"),
		MakeInfo(LOCTEXT("Bench", "Find the best preset for this PC"),
			LOCTEXT("BenchBody", "Runs Unreal's quick hardware test (a second or two, the screen may freeze briefly) and sets each quality line to what this PC should hold. You can fine-tune afterwards.\n\nThe test measures the graphics card and processor in general, not the forest itself: watch the frame rate readout on the range after."),
			FText::GetEmpty(), 0, 0, 0),
		SNew(SButton)
		.ButtonStyle(&S::OutlineButton())
		.ContentPadding(FMargin(12.f, 9.f))
		.HAlign(HAlign_Center)
		.IsEnabled_Lambda([this]() { return !bMeasuring; })
		.OnClicked_Lambda([this]() { RunBenchmark(); return FReply::Handled(); })
		[
			SNew(STextBlock)
			.Text_Lambda([this]() { return bMeasuring ? LOCTEXT("Measuring", "Measuring…") : LOCTEXT("Detect", "Detect"); })
			.Font(S::Font(15, TEXT("Bold"), 80))
			.ColorAndOpacity(S::Accent())
		]));
	Add(Row(LOCTEXT("Peek", "Look at the range"),
		MakeInfo(LOCTEXT("Peek", "Look at the range"), LOCTEXT("PeekBody", "Hold the button down to hide the menu and see the range with the current settings. Let go to come back.")),
		SNew(SButton)
		.ButtonStyle(&S::OutlineButton())
		.ContentPadding(FMargin(12.f, 9.f))
		.HAlign(HAlign_Center)
		.OnPressed_Lambda([this]() { OnPeek.ExecuteIfBound(true); })
		.OnReleased_Lambda([this]() { OnPeek.ExecuteIfBound(false); })
		[
			SNew(STextBlock).Text(LOCTEXT("HoldToLook", "Hold to look")).Font(S::Font(15, TEXT("Bold"), 80)).ColorAndOpacity(S::Text())
		]));

	// ---- Display
	Add(S::SectionHeader(LOCTEXT("SecDisplay", "Display")));
	Add(ChoiceRow(LOCTEXT("WindowMode", "Window"),
		MakeInfo(LOCTEXT("WindowMode", "Window"),
			LOCTEXT("WindowModeBody", "Fullscreen: the game owns the screen; the smoothest and lowest delay.\nBorderless: a full-screen window; switching to other programs is instant.\nWindowed: a normal window.\n\nYou get 15 seconds to keep a display change before it goes back by itself. (When you play inside the Unreal editor, window and resolution changes only take effect in a standalone game.)"),
			LOCTEXT("Fullscreen", "Fullscreen")),
		{ LOCTEXT("Fullscreen", "Fullscreen"), LOCTEXT("Borderless", "Borderless"), LOCTEXT("Windowed", "Windowed") },
		[WeakSt]() { return WeakSt.IsValid() ? FMath::Clamp(int32(WeakSt->GetFullscreenMode()), 0, 2) : 0; },
		[this, WeakSt](int32 V) { if (WeakSt.IsValid()) { WeakSt->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode(V)); ApplyDisplayChange(); } }));

	TArray<FText> ResNames;
	for (const FIntPoint& R : Resolutions)
	{
		const FString Size = FString::Printf(TEXT("%d x %d"), R.X, R.Y);
		ResNames.Add(R == FIntPoint(1920, 1080)
			? FText::Format(LOCTEXT("ResTarget", "{0}  (target)"), FText::FromString(Size))
			: FText::FromString(Size));
	}
	Add(ChoiceRow(LOCTEXT("Resolution", "Resolution"),
		MakeInfo(LOCTEXT("Resolution", "Resolution"),
			LOCTEXT("ResolutionBody", "The size of the picture sent to your screen. Holdover is made and tuned for 1920 x 1080. Higher costs a lot more on the graphics card; to save work, lower the render scale instead and keep this at your screen's size."),
			LOCTEXT("ResDefault", "1920 x 1080"), 3, 0, 1),
		ResNames,
		[this, WeakSt]() { return WeakSt.IsValid() ? FMath::Max(Resolutions.IndexOfByKey(WeakSt->GetScreenResolution()), 0) : 0; },
		[this, WeakSt](int32 V) { if (WeakSt.IsValid() && Resolutions.IsValidIndex(V)) { WeakSt->SetScreenResolution(Resolutions[V]); ApplyDisplayChange(); } }));

	// Auto first, then from softest to native.
	static const float Scales[] = { 0.f, 50.f, 58.f, 67.f, 75.f, 83.f, 100.f };
	TArray<FText> ScaleNames;
	for (float Sc : Scales)
	{
		ScaleNames.Add(Sc <= 0.f ? LOCTEXT("ScaleAuto", "Auto (about 73%)")
			: Sc >= 100.f ? LOCTEXT("ScaleNative", "100% (native)")
			: FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Sc))));
	}
	Add(ChoiceRow(LOCTEXT("RenderScale", "Render scale"),
		MakeInfo(LOCTEXT("RenderScale", "Render scale"),
			LOCTEXT("RenderScaleBody", "Share of the screen resolution the game actually draws, then sharpened up to full size by Unreal's temporal upscaler (TSR).\n\nAuto lets Unreal choose, which at 1080p is about 73% (around 1400 x 790): how the game has always run. 100% draws every pixel of 1920 x 1080: sharper far trees and leaves, but a lot more work for the graphics card. Lower values save more and look softer.\n\nIt only changes the graphics card's load, not the processor's."),
			LOCTEXT("RenderScaleDefault", "Auto"), 3, 0, 0),
		ScaleNames,
		[WeakSt]()
		{
			const float Now = WeakSt.IsValid() ? WeakSt->GetRenderScale() : 0.f;
			int32 Best = 0;
			for (int32 i = 1; i < int32(UE_ARRAY_COUNT(Scales)); ++i)
			{
				if (FMath::Abs(Scales[i] - Now) < FMath::Abs(Scales[Best] - Now)) Best = i;
			}
			return Best;
		},
		[this, WeakSt](int32 V)
		{
			if (WeakSt.IsValid() && V >= 0 && V < int32(UE_ARRAY_COUNT(Scales)))
			{
				WeakSt->SetRenderScale(Scales[V]);
				GraphicsChanged();
			}
		}));

	TArray<FText> LimitNames;
	for (float L : FrameLimits)
	{
		LimitNames.Add(L <= 0.f ? LOCTEXT("Unlimited", "Unlimited")
			: (FMath::IsNearlyEqual(L, 60.f) ? LOCTEXT("SixtyTarget", "60  (target)") : FText::AsNumber(FMath::RoundToInt(L))));
	}
	Add(ChoiceRow(LOCTEXT("FrameLimit", "Frame rate limit"),
		MakeInfo(LOCTEXT("FrameLimit", "Frame rate limit"),
			LOCTEXT("FrameLimitBody", "The most frames a second the game will draw. 60 is the target the game is tuned for; capping there keeps the pace even and the fans quieter. Higher only helps on a fast screen when the PC holds it in the forest."),
			LOCTEXT("SixtyDefault", "60"), 2, 2, 0),
		LimitNames,
		[WeakSt]()
		{
			if (!WeakSt.IsValid()) return 1;
			const float Now = WeakSt->GetFrameRateLimit();
			int32 Best = 0;
			for (int32 i = 0; i < int32(UE_ARRAY_COUNT(FrameLimits)); ++i)
			{
				if (FMath::IsNearlyEqual(FrameLimits[i], Now, 0.5f)) { Best = i; break; }
			}
			return Best;
		},
		[this, WeakSt](int32 V) { if (WeakSt.IsValid()) { WeakSt->SetFrameRateLimit(FrameLimits[V]); GraphicsChanged(); } }));
	Add(ToggleRow(LOCTEXT("VSync", "Vertical sync"),
		MakeInfo(LOCTEXT("VSync", "Vertical sync"),
			LOCTEXT("VSyncBody", "Waits for the screen before showing each frame: no tearing lines when you turn, but a little more delay, and a dip below the screen's rate drops straight to half. Usually best left off with the 60 cap."),
			LOCTEXT("Off", "Off")),
		[WeakSt]() { return WeakSt.IsValid() && WeakSt->IsVSyncEnabled(); },
		[this, WeakSt](bool b) { if (WeakSt.IsValid()) { WeakSt->SetVSyncEnabled(b); WeakSt->ApplySettings(false); } }));
	Add(SliderRow(LOCTEXT("Brightness", "Brightness"),
		MakeInfo(LOCTEXT("Brightness", "Brightness"),
			LOCTEXT("BrightnessBody", "Adjusts the screen's gamma: raise it if the shade under the trees is too dark to see on your monitor, lower it if blacks look grey. It doesn't change the light in the forest, only how your screen shows it."),
			LOCTEXT("BrightDefault", "2.2")),
		1.6f, 2.8f, 0.05f,
		[WeakSt]() { return WeakSt.IsValid() ? WeakSt->Brightness : 2.2f; },
		[WeakSt](float V) { if (WeakSt.IsValid()) { WeakSt->Brightness = V; WeakSt->ApplyHoldoverSettings(); } },
		[](float V) { return FText::FromString(FString::Printf(TEXT("%.2f"), V)); }));
	Add(ToggleRow(LOCTEXT("ShowFps", "Show frame rate"),
		MakeInfo(LOCTEXT("ShowFps", "Show frame rate"),
			LOCTEXT("ShowFpsBody", "A small readout in the top right corner: frames a second, the time of each frame and the slowest frame of the last second (that shows hitches the average hides). Green at 57 and up, amber from 45, red below."),
			LOCTEXT("Off", "Off")),
		[WeakSt]() { return WeakSt.IsValid() && WeakSt->bShowFrameRate; },
		[this, WeakSt](bool b) { if (WeakSt.IsValid()) { WeakSt->bShowFrameRate = b; GameplayChanged(); } }));

	// ---- Quality
	Add(S::SectionHeader(LOCTEXT("SecQuality", "Quality")));
	Add(QualityRow(LOCTEXT("GI", "Lighting (Lumen)"),
		MakeInfo(LOCTEXT("GI", "Lighting (Lumen)"),
			LOCTEXT("GIBody", "Light bouncing between the ground, leaves and trunks: the green glow under the canopy and soft shade. High and Ultra use Lumen; Low and Medium switch it off and the forest looks flat and dark.\n\nThe single biggest part of the look."),
			LOCTEXT("Ultra", "Ultra"), 3, 1, 1),
		&UHoldoverUserSettings::GetGlobalIlluminationQuality, &UHoldoverUserSettings::SetGlobalIlluminationQuality));
	Add(QualityRow(LOCTEXT("Shadows", "Shadows"),
		MakeInfo(LOCTEXT("Shadows", "Shadows"),
			LOCTEXT("ShadowsBody", "Sharpness and reach of sun shadows: the dapple of leaves on the lane, the gun's shadow on your hands. Lower levels blur them and fade them out sooner."),
			LOCTEXT("Ultra", "Ultra"), 3, 1, 2),
		&UHoldoverUserSettings::GetShadowQuality, &UHoldoverUserSettings::SetShadowQuality));
	Add(QualityRow(LOCTEXT("Foliage", "Foliage"),
		MakeInfo(LOCTEXT("Foliage", "Foliage"),
			LOCTEXT("FoliageBody", "How many ferns, saplings and small plants are drawn, and how far out. The forest floor is most of what is on screen, so this is the main cost on the processor."),
			LOCTEXT("Ultra", "Ultra"), 2, 3, 2),
		&UHoldoverUserSettings::GetFoliageQuality, &UHoldoverUserSettings::SetFoliageQuality));
	Add(QualityRow(LOCTEXT("ViewDist", "View distance"),
		MakeInfo(LOCTEXT("ViewDist", "View distance"),
			LOCTEXT("ViewDistBody", "How far away small objects keep being drawn: rocks, logs, distant brass and targets' details. Lower saves processor time in the forest; targets themselves are always drawn."),
			LOCTEXT("Ultra", "Ultra"), 1, 3, 1),
		&UHoldoverUserSettings::GetViewDistanceQuality, &UHoldoverUserSettings::SetViewDistanceQuality));
	Add(QualityRow(LOCTEXT("Reflections", "Reflections"),
		MakeInfo(LOCTEXT("Reflections", "Reflections"),
			LOCTEXT("ReflectionsBody", "Shine on steel plates, wet leaves and the gun's finish. Lower levels use rougher, cheaper reflections."),
			LOCTEXT("Ultra", "Ultra"), 2, 0, 1),
		&UHoldoverUserSettings::GetReflectionQuality, &UHoldoverUserSettings::SetReflectionQuality));
	Add(QualityRow(LOCTEXT("Textures", "Textures"),
		MakeInfo(LOCTEXT("Textures", "Textures"),
			LOCTEXT("TexturesBody", "Detail of surface pictures: bark, paper targets, the gun's markings. Holdover's textures top out at 2K, so Ultra fits easily in your graphics card's memory; lower only to free system memory."),
			LOCTEXT("Ultra", "Ultra"), 0, 0, 3),
		&UHoldoverUserSettings::GetTextureQuality, &UHoldoverUserSettings::SetTextureQuality));
	Add(QualityRow(LOCTEXT("Shading", "Materials"),
		MakeInfo(LOCTEXT("Shading", "Materials"),
			LOCTEXT("ShadingBody", "How surfaces respond to light: light through leaves, skin on your hands, worn metal. Lower levels simplify them."),
			LOCTEXT("Ultra", "Ultra"), 2, 0, 0),
		&UHoldoverUserSettings::GetShadingQuality, &UHoldoverUserSettings::SetShadingQuality));
	Add(QualityRow(LOCTEXT("Effects", "Effects"),
		MakeInfo(LOCTEXT("Effects", "Effects"),
			LOCTEXT("EffectsBody", "Muzzle flash, smoke, dust and fog detail."),
			LOCTEXT("Ultra", "Ultra"), 1, 1, 0),
		&UHoldoverUserSettings::GetVisualEffectQuality, &UHoldoverUserSettings::SetVisualEffectQuality));
	Add(QualityRow(LOCTEXT("PostProcess", "Post-processing"),
		MakeInfo(LOCTEXT("PostProcess", "Post-processing"),
			LOCTEXT("PostProcessBody", "The finishing on the picture: your eyes adjusting between shade and sun, haze, bloom around bright sky and depth of field."),
			LOCTEXT("Ultra", "Ultra"), 1, 0, 0),
		&UHoldoverUserSettings::GetPostProcessingQuality, &UHoldoverUserSettings::SetPostProcessingQuality));
	Add(QualityRow(LOCTEXT("AA", "Smoothing (anti-aliasing)"),
		MakeInfo(LOCTEXT("AA", "Smoothing (anti-aliasing)"),
			LOCTEXT("AABody", "How hard TSR works to smooth jagged edges and shimmer on thin twigs, grass and the front sight. Lower levels shimmer more in the forest."),
			LOCTEXT("Ultra", "Ultra"), 2, 0, 0),
		&UHoldoverUserSettings::GetAntiAliasingQuality, &UHoldoverUserSettings::SetAntiAliasingQuality));
	Add(ToggleRow(LOCTEXT("MotionBlur", "Motion blur"),
		MakeInfo(LOCTEXT("MotionBlur", "Motion blur"),
			LOCTEXT("MotionBlurBody", "Smears the picture when you turn quickly. Your eyes don't blur like that, and off makes it easier to follow the sights during fast turns; on is how the game has looked so far."),
			LOCTEXT("On", "On"), 1, 0, 0),
		[WeakSt]() { return WeakSt.IsValid() && WeakSt->bMotionBlur; },
		[WeakSt](bool b) { if (WeakSt.IsValid()) { WeakSt->bMotionBlur = b; WeakSt->ApplyHoldoverSettings(); } }));

	return MakeScrollPage(Box);
}

void SHoldoverSettingsPanel::ApplyDisplayChange()
{
	UHoldoverUserSettings* St = Settings();
	if (!St)
	{
		return;
	}
	St->ApplyResolutionSettings(false);
	bConfirmOpen = true;
	ConfirmDeadline = FPlatformTime::Seconds() + ConfirmSeconds;
}

void SHoldoverSettingsPanel::AnswerConfirm(bool bKeep)
{
	bConfirmOpen = false;
	UHoldoverUserSettings* St = Settings();
	if (!St)
	{
		return;
	}
	if (bKeep)
	{
		St->ConfirmVideoMode();
		St->SaveSettings();
		SetStatus(LOCTEXT("DisplayKept", "Display settings kept."), S::Good());
	}
	else
	{
		St->RevertVideoMode();
		St->ApplyResolutionSettings(false);
		SetStatus(LOCTEXT("DisplayReverted", "Display settings put back."), S::Muted());
	}
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeConfirmBox()
{
	return SNew(SBorder)
		.Visibility_Lambda([this]() { return bConfirmOpen ? EVisibility::Visible : EVisibility::Collapsed; })
		.BorderImage(S::Card())
		.BorderBackgroundColor(FLinearColor(1.f, 1.f, 1.f, 1.f))
		.Padding(FMargin(36.f, 30.f))
		[
			SNew(SBox).WidthOverride(520.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(LOCTEXT("KeepTitle", "Keep these display settings?")).Font(S::Font(24, TEXT("Bold"))).ColorAndOpacity(S::Text())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 24.f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						const int32 Left = FMath::Max(0, FMath::CeilToInt(ConfirmDeadline - FPlatformTime::Seconds()));
						return FText::Format(LOCTEXT("KeepBody", "Going back to the old ones in {0} seconds."), Left);
					})
					.Font(S::Font(16))
					.ColorAndOpacity(S::Muted())
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
					[
						S::MakeButton(LOCTEXT("GoBack", "Go back"), FSimpleDelegate::CreateSP(this, &SHoldoverSettingsPanel::AnswerConfirm, false))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						S::MakeButton(LOCTEXT("KeepDisplay", "Keep"), FSimpleDelegate::CreateSP(this, &SHoldoverSettingsPanel::AnswerConfirm, true), true)
					]
				]
			]
		];
}

void SHoldoverSettingsPanel::SelectTab(int32 Index)
{
	Tab = ETab(FMath::Clamp(Index, 0, int32(ETab::Num) - 1));
	Info = TabIntro(Tab);
}

bool SHoldoverSettingsPanel::HandleEscape()
{
	if (bConfirmOpen)
	{
		AnswerConfirm(false);
		return true;
	}
	return false;
}

void SHoldoverSettingsPanel::RunBenchmark()
{
	if (bMeasuring)
	{
		return;
	}
	bMeasuring = true;
	SetStatus(LOCTEXT("Benchmarking", "Measuring this PC…"), S::Accent(), 30.0);
	// Wait a moment so "Measuring" is drawn before the test freezes the screen.
	TWeakPtr<SHoldoverSettingsPanel> WeakThis = SharedThis(this);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		TSharedPtr<SHoldoverSettingsPanel> Self = WeakThis.Pin();
		UHoldoverUserSettings* St = UHoldoverUserSettings::Get();
		if (St)
		{
			St->RunHardwareBenchmark();
			St->ApplyHardwareBenchmarkResults();
			St->GraphicsPreset = St->MatchPreset();
			St->ApplyHoldoverSettings();
		}
		if (Self.IsValid())
		{
			Self->bMeasuring = false;
			const EHoldoverGraphicsPreset P = St ? St->MatchPreset() : EHoldoverGraphicsPreset::Custom;
			const FText Name = P == EHoldoverGraphicsPreset::Custom ? LOCTEXT("Custom", "Custom") : LevelNames()[int32(P)];
			Self->SetStatus(FText::Format(LOCTEXT("BenchDone", "Done: this PC was matched to {0}. Check the frame rate on the range."), Name), S::Good(), 10.0);
		}
		return false; // run once
	}), 0.15f);
}

// ---------------------------------------------------------------------------------------------------------------------
// Audio

void SHoldoverSettingsPanel::AudioChanged()
{
	if (UHoldoverUserSettings* St = Settings())
	{
		St->ApplyHoldoverSettings();
	}
}

void SHoldoverSettingsPanel::PlaySample(int32 Group)
{
	AHoldoverPlayerController* PC = Controller.Get();
	const AHoldoverCharacter* Char = PC ? Cast<AHoldoverCharacter>(PC->GetPawn()) : nullptr;
	const AHoldoverGun* Gun = Char ? Char->GetGun() : nullptr;
	const UHoldoverGunData* Data = Gun ? Gun->GetData() : nullptr;
	if (!PC)
	{
		return;
	}
	static int32 LastShot = -1, LastTail = -1, LastHandling = -1, LastImpact = -1;
	auto Play = [PC](USoundBase* Sound, float Volume)
	{
		if (Sound && Volume > 0.f)
		{
			// A menu sound: it plays while the game is paused.
			UGameplayStatics::PlaySound2D(PC, Sound, Volume, 1.f, 0.f, nullptr, nullptr, true);
		}
	};
	switch (Group)
	{
	case SampleGunshots:
	case SampleMaster:
		if (Data)
		{
			const float V = HoldoverAudio::GroupVolume(EHoldoverSoundGroup::Gunshots);
			Play(HoldoverAudio::PickVariant(Data->ShotSounds, LastShot), Data->ShotVolume * V);
			Play(HoldoverAudio::PickVariant(Data->TailSounds, LastTail), Data->TailVolume * V);
		}
		break;
	case SampleHandling:
		if (Data)
		{
			for (const TCHAR* Name : { TEXT("SlideBack"), TEXT("ChargeBack"), TEXT("MagIn") })
			{
				if (const FHoldoverSoundList* List = Data->HandlingSounds.Find(FName(Name)))
				{
					Play(HoldoverAudio::PickVariant(List->Sounds, LastHandling), Data->HandlingVolume * HoldoverAudio::GroupVolume(EHoldoverSoundGroup::Handling));
					break;
				}
			}
		}
		break;
	case SampleImpacts:
	{
		const TArray<TObjectPtr<USoundBase>>& Set = HoldoverAudio::LoadSet(TEXT("Brass"), TEXT("Mag_Hard"));
		Play(HoldoverAudio::PickVariant(Set, LastImpact), 0.8f * HoldoverAudio::GroupVolume(EHoldoverSoundGroup::Impacts));
		break;
	}
	default:
		break; // ambience plays on its own on the range
	}
}

TSharedRef<SWidget> SHoldoverSettingsPanel::MakeAudioPage()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& W) { Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[W]; };
	UHoldoverUserSettings* St = Settings();
	if (!St)
	{
		return MakeScrollPage(Box);
	}
	TWeakObjectPtr<UHoldoverUserSettings> WeakSt(St);

	auto Volume = [this, WeakSt, &Add](const FText& Label, const FText& Body, float UHoldoverUserSettings::*Member, int32 Sample)
	{
		Add(SliderRow(Label, MakeInfo(Label, Body, LOCTEXT("Hundred", "100%")), 0.f, 1.f, 0.01f,
			[WeakSt, Member]() { return WeakSt.IsValid() ? WeakSt.Get()->*Member : 1.f; },
			[this, WeakSt, Member](float V) { if (WeakSt.IsValid()) { WeakSt.Get()->*Member = V; AudioChanged(); } },
			[](float V) { return Percent(V); },
			[this, Sample]() { PlaySample(Sample); }));
	};

	Add(S::SectionHeader(LOCTEXT("SecVolume", "Volume")));
	Volume(LOCTEXT("Master", "Master"), LOCTEXT("MasterBody", "Everything the game plays, on top of the lines below."), &UHoldoverUserSettings::MasterVolume, SampleMaster);
	Volume(LOCTEXT("Gunshots", "Gunshots"), LOCTEXT("GunshotsBody", "The shot itself, the action cycling and the echo rolling back off the forest."), &UHoldoverUserSettings::GunshotVolume, SampleGunshots);
	Volume(LOCTEXT("Handling", "Gun handling"), LOCTEXT("HandlingBody", "Racking, the slide stop, magazines going in and out, safety clicks and dry fire: the quiet sounds that tell you what the gun is doing without looking."), &UHoldoverUserSettings::HandlingVolume, SampleHandling);
	Volume(LOCTEXT("Impacts", "Impacts and brass"), LOCTEXT("ImpactsBody", "Bullets hitting targets, steel and ground, brass and magazines landing at your feet."), &UHoldoverUserSettings::BrassVolume, SampleImpacts);
	Volume(LOCTEXT("Ambience", "Forest"), LOCTEXT("AmbienceBody", "Wind in the leaves, birds and insects, weather."), &UHoldoverUserSettings::AmbienceVolume, SampleAmbience);

	Add(S::SectionHeader(LOCTEXT("SecOther", "When you switch away")));
	Add(ChoiceRow(LOCTEXT("Background", "Sound in the background"),
		MakeInfo(LOCTEXT("Background", "Sound in the background"),
			LOCTEXT("BackgroundBody", "What you hear while another window is in front of the game."),
			LOCTEXT("Muted", "Muted")),
		{ LOCTEXT("Muted", "Muted"), LOCTEXT("Quiet", "Quiet"), LOCTEXT("Full", "Full") },
		[WeakSt]()
		{
			if (!WeakSt.IsValid()) return 0;
			const float V = WeakSt->BackgroundVolume;
			return V <= 0.01f ? 0 : (V < 0.6f ? 1 : 2);
		},
		[this, WeakSt](int32 V) { if (WeakSt.IsValid()) { WeakSt->BackgroundVolume = BackgroundVolumes[V]; AudioChanged(); } }));

	return MakeScrollPage(Box);
}

// ---------------------------------------------------------------------------------------------------------------------

void SHoldoverSettingsPanel::ResetCurrentPage()
{
	UHoldoverUserSettings* St = Settings();
	if (!St)
	{
		return;
	}
	switch (Tab)
	{
	case ETab::Gameplay:
		St->ResetGameplay();
		St->NotifyChanged();
		break;
	case ETab::Controls:
		St->ResetBindings();
		St->NotifyChanged();
		break;
	case ETab::Graphics:
		St->ResetGraphicsExtras();
		St->SetFrameRateLimit(60.f);
		St->SetVSyncEnabled(false);
		St->ApplyGraphicsPreset(EHoldoverGraphicsPreset::Ultra);
		St->ApplySettings(false);
		break;
	case ETab::Audio:
		St->ResetAudio();
		St->ApplyHoldoverSettings();
		break;
	default:
		break;
	}
	SetStatus(LOCTEXT("PageReset", "Defaults put back on this page."), S::Good());
}

void SHoldoverSettingsPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bConfirmOpen && FPlatformTime::Seconds() >= ConfirmDeadline)
	{
		AnswerConfirm(false);
	}
}

#undef LOCTEXT_NAMESPACE
