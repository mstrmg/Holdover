#include "UI/SHoldoverPauseMenu.h"

#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Player/HoldoverCharacter.h"
#include "Player/HoldoverPlayerController.h"
#include "Settings/HoldoverUserSettings.h"
#include "UI/HoldoverMenuPages.h"
#include "UI/HoldoverMenuStyle.h"
#include "UI/SHoldoverMenuWidgets.h"
#include "UI/SHoldoverSettingsPanel.h"
#include "Weapons/HoldoverGun.h"
#include "Weapons/HoldoverGunData.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "HoldoverMenu"

namespace S = HoldoverMenuStyle;

namespace
{
	const FName PageSettings(TEXT("Settings"));
}

void SHoldoverPauseMenu::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;

	ChildSlot
	[
		SNew(SOverlay)
		// Darkening over the range, strongest behind the menu column.
		+ SOverlay::Slot()
		[
			SNew(SImage)
			.Image(S::Backdrop())
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, bPeeking ? 0.f : 1.f)); })
		]
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
			.Padding(FMargin(64.f, 52.f, 56.f, 44.f))
			.ColorAndOpacity_Lambda([this]() { return FLinearColor(1.f, 1.f, 1.f, bPeeking ? 0.f : 1.f); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(300.f)[MakeNavColumn()]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(48.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox)
					.MaxDesiredWidth_Lambda([this]() { return FOptionalSize(bWidePage ? 1600.f : 1340.f); })
					.HAlign(HAlign_Fill)
					[
						SAssignNew(PageHost, SBox)
					]
				]
			]
		]
		// While peeking, only a small reminder stays on screen.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 40.f)
		[
			SNew(SBorder)
			.Visibility_Lambda([this]() { return bPeeking ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.BorderImage(S::Field())
			.Padding(FMargin(16.f, 8.f))
			[
				SNew(STextBlock).Text(LOCTEXT("Peeking", "Let go to bring the menu back")).Font(S::Font(15, TEXT("Bold"), 60)).ColorAndOpacity(S::Text())
			]
		]
		+ SOverlay::Slot()
		[
			MakeQuitConfirm()
		]
	];

	OpenPage(NAME_None);
}

TSharedRef<SWidget> SHoldoverPauseMenu::MakeNavColumn()
{
	TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
	auto AddItem = [&Items](const TSharedRef<SWidget>& W) { Items->AddSlot().AutoHeight().Padding(0.f, 2.f)[W]; };

	AddItem(MakeNavItem(LOCTEXT("Resume", "Resume"), NAME_None, [this]() { Resume(); }));
	AddItem(MakeNavItem(LOCTEXT("Settings", "Settings"), PageSettings, [this]() { OpenPage(PageSettings); }));
	for (const HoldoverMenu::FPage& P : HoldoverMenu::GetPages())
	{
		const FName Id = P.Id;
		AddItem(MakeNavItem(FText::FromString(P.Label), Id, [this, Id]() { OpenPage(Id); }));
	}
	Items->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 18.f)
	[
		SNew(SBox).HeightOverride(1.f).WidthOverride(220.f).HAlign(HAlign_Left)
		[
			SNew(SImage).Image(S::Solid()).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.10f))
		]
	];
	AddItem(MakeNavItem(LOCTEXT("ResetRange", "Reset the range"), NAME_None, [this]()
	{
		if (AHoldoverPlayerController* PC = Controller.Get())
		{
			PC->ResetRangeFromMenu();
		}
	}));
	AddItem(MakeNavItem(LOCTEXT("Quit", "Quit to desktop"), NAME_None, [this]() { bConfirmQuit = true; }, true));

	FString Version = TEXT("0.1");
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(LOCTEXT("Title", "HOLDOVER")).Font(S::Font(30, TEXT("Bold"), 240)).ColorAndOpacity(S::Text())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 6.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(22.f).HeightOverride(3.f)[SNew(SImage).Image(S::AccentBar())]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("Paused", "PAUSED")).Font(S::Font(14, TEXT("Bold"), 300)).ColorAndOpacity(S::Accent())
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 14.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(this, &SHoldoverPauseMenu::GetStatusLine)
			.Font(S::Font(14))
			.ColorAndOpacity(S::Muted())
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 44.f, 0.f, 0.f)
		[
			Items
		]
		+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SSpacer)]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text_Lambda([]()
			{
				const UHoldoverUserSettings* St = UHoldoverUserSettings::Get();
				const FKey Alt = St ? St->GetKey(TEXT("Menu"), 1) : FKey();
				return Alt.IsValid()
					? FText::Format(LOCTEXT("ResumeHintAlt", "Esc or {0} to go back"), SHoldoverKeyButton::KeyName(Alt))
					: LOCTEXT("ResumeHint", "Esc to go back");
			})
			.Font(S::Font(13))
			.ColorAndOpacity(S::Muted())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("Version", "Version {0}"), FText::FromString(Version))).Font(S::Font(12)).ColorAndOpacity(S::Faint())
		];
}

TSharedRef<SWidget> SHoldoverPauseMenu::MakeNavItem(const FText& Label, FName PageId, TFunction<void()> OnClick, bool bDanger)
{
	const bool bIsPage = !PageId.IsNone();
	return SNew(SButton)
		.ButtonStyle(&S::FlatButton())
		.ContentPadding(FMargin(0.f, 8.f, 12.f, 8.f))
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			SNew(SHorizontalBox)
			// Amber marker on the open page.
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(4.f).HeightOverride(26.f)
				[
					SNew(SImage)
					.Image(S::AccentBar())
					.ColorAndOpacity_Lambda([this, PageId, bIsPage]()
					{
						return FSlateColor(FLinearColor(1.f, 1.f, 1.f, bIsPage && CurrentPage == PageId ? 1.f : 0.f));
					})
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(18.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(S::Font(22, TEXT("Bold"), 60))
				.ColorAndOpacity_Lambda([this, PageId, bIsPage, bDanger]()
				{
					if (bDanger) return FSlateColor(S::Warning());
					return FSlateColor(bIsPage && CurrentPage == PageId ? S::Text() : S::Text() * FLinearColor(1.f, 1.f, 1.f, 0.78f));
				})
			]
		];
}

FText SHoldoverPauseMenu::GetStatusLine() const
{
	const AHoldoverPlayerController* PC = Controller.Get();
	const AHoldoverCharacter* Char = PC ? Cast<AHoldoverCharacter>(PC->GetPawn()) : nullptr;
	const AHoldoverGun* Gun = Char ? Char->GetGun() : nullptr;
	const UHoldoverGunData* Data = Gun ? Gun->GetData() : nullptr;
	const UHoldoverUserSettings* St = UHoldoverUserSettings::Get();
	const FText Mode = St && St->bAssistedMode ? LOCTEXT("ModeAssisted", "Assisted") : LOCTEXT("ModeManual", "Full manual");
	if (!Data)
	{
		return Mode;
	}
	return FText::Format(LOCTEXT("StatusLine", "{0}\n{1} controls"), Data->DisplayName, Mode);
}

void SHoldoverPauseMenu::OpenPage(FName Id)
{
	if (!PageHost.IsValid())
	{
		return;
	}
	CurrentPage = Id;
	bWidePage = false;
	SettingsPanel.Reset();

	if (Id.IsNone())
	{
		PageHost->SetContent(MakeQuickReference());
		return;
	}
	if (Id == PageSettings)
	{
		PageHost->SetContent(
			SAssignNew(SettingsPanel, SHoldoverSettingsPanel)
			.Controller(Controller.Get())
			.OnPeek_Lambda([this](bool bOn) { bPeeking = bOn; }));
		return;
	}
	for (const HoldoverMenu::FPage& P : HoldoverMenu::GetPages())
	{
		if (P.Id == Id && P.Make && Controller.IsValid())
		{
			bWidePage = P.bWide;
			PageHost->SetContent(P.Make(*Controller.Get()));
			return;
		}
	}
	OpenPage(NAME_None);
}

TSharedRef<SWidget> SHoldoverPauseMenu::MakeQuickReference()
{
	// The current keys, grouped like the controls page, in two columns: there is no HUD to remind you.
	const UHoldoverUserSettings* St = UHoldoverUserSettings::Get();
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	int32 SectionIndex = -1;
	FString LastSection;
	for (const FHoldoverBindingInfo& BI : UHoldoverUserSettings::BindingInfos())
	{
		if (BI.Section.ToString() != LastSection)
		{
			LastSection = BI.Section.ToString();
			++SectionIndex;
			(SectionIndex % 2 == 0 ? Left : Right)->AddSlot().AutoHeight()[S::SectionHeader(BI.Section)];
		}
		const FKey K0 = St ? St->GetKey(BI.Action, 0) : BI.DefaultPrimary;
		const FKey K1 = St ? St->GetKey(BI.Action, 1) : BI.DefaultSecondary;
		FText Keys = SHoldoverKeyButton::KeyName(K0);
		if (K1.IsValid())
		{
			Keys = FText::Format(LOCTEXT("KeysOr", "{0} / {1}"), Keys, SHoldoverKeyButton::KeyName(K1));
		}
		FText Name = BI.Name;
		if (BI.Action == TEXT("MagInsert") && St)
		{
			Name = St->bAssistedMode ? LOCTEXT("QuickReload", "Reload (assisted)") : LOCTEXT("QuickMagIn", "Magazine in");
		}
		(SectionIndex % 2 == 0 ? Left : Right)->AddSlot().AutoHeight().Padding(4.f, 3.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).MinDesiredWidth(150.f)
				[
					SNew(SBorder).BorderImage(S::Field()).Padding(FMargin(10.f, 5.f)).HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(Keys).Font(S::Font(14, TEXT("Bold"), 30)).ColorAndOpacity(S::Text())
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text(Name).Font(S::Font(16)).ColorAndOpacity(S::Muted())
			]
		];
	}

	return SNew(SBorder)
		.BorderImage(S::Panel())
		.Padding(FMargin(34.f, 26.f, 28.f, 26.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("QuickTitle", "Your keys")).Font(S::Font(28, TEXT("Bold"))).ColorAndOpacity(S::Text())
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("QuickBody", "A fresh gun has a full magazine and an empty chamber: rack it before the first shot. Change any key under Settings, Controls."))
				.Font(S::Font(15))
				.ColorAndOpacity(S::Muted())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SScrollBox).Style(&S::ScrollBox())
				.ScrollBarStyle(&S::ScrollBar())
				+ SScrollBox::Slot()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 28.f, 0.f)[Left]
					+ SHorizontalBox::Slot().FillWidth(1.f)[Right]
				]
			]
		];
}

TSharedRef<SWidget> SHoldoverPauseMenu::MakeQuitConfirm()
{
	return SNew(SBorder)
		.Visibility_Lambda([this]() { return bConfirmQuit ? EVisibility::Visible : EVisibility::Collapsed; })
		.BorderImage(S::Solid())
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(S::Card())
			.Padding(FMargin(36.f, 30.f))
			[
				SNew(SBox).WidthOverride(460.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(LOCTEXT("QuitTitle", "Quit to desktop?")).Font(S::Font(24, TEXT("Bold"))).ColorAndOpacity(S::Text())
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 24.f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("QuitBody", "Your settings are saved. The range, the brass on the ground and the rounds in each magazine are not."))
						.Font(S::Font(16))
						.ColorAndOpacity(S::Muted())
						.AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
						[
							S::MakeButton(LOCTEXT("Stay", "Stay"), FSimpleDelegate::CreateLambda([this]() { bConfirmQuit = false; }))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							S::MakeButton(LOCTEXT("QuitYes", "Quit"), FSimpleDelegate::CreateLambda([this]()
							{
								bConfirmQuit = false;
								if (AHoldoverPlayerController* PC = Controller.Get())
								{
									PC->QuitFromMenu();
								}
							}), true)
						]
					]
				]
			]
		];
}

void SHoldoverPauseMenu::Resume()
{
	if (AHoldoverPlayerController* PC = Controller.Get())
	{
		PC->CloseMenu();
	}
}

FReply SHoldoverPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	const UHoldoverUserSettings* St = UHoldoverUserSettings::Get();
	const FKey Alt = St ? St->GetKey(TEXT("Menu"), 1) : FKey();

	if (K == EKeys::Escape)
	{
		if (bConfirmQuit)
		{
			bConfirmQuit = false;
		}
		else if (SettingsPanel.IsValid() && SettingsPanel->HandleEscape())
		{
		}
		else if (!CurrentPage.IsNone())
		{
			OpenPage(NAME_None);
		}
		else
		{
			Resume();
		}
		return FReply::Handled();
	}
	if (Alt.IsValid() && K == Alt && !bConfirmQuit)
	{
		Resume();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

#undef LOCTEXT_NAMESPACE
