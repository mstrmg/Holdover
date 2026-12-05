// The gunsmith page of the pause menu: pick a gun, then its optic, muzzle and ammo. Every choice is fitted at once and
// saved; the column on the right explains whatever the mouse is over, with the numbers that matter.

#include "Ballistics/HoldoverAmmo.h"
#include "Player/HoldoverCharacter.h"
#include "Player/HoldoverPlayerController.h"
#include "UI/HoldoverMenuPages.h"
#include "UI/HoldoverMenuStyle.h"
#include "Weapons/HoldoverAttachmentCatalog.h"
#include "Weapons/HoldoverGun.h"
#include "Weapons/HoldoverGunData.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "HoldoverGunsmith"

namespace S = HoldoverMenuStyle;

namespace
{
	struct FChoiceInfo
	{
		FText Title;
		FText Body;
		/** Short lines of numbers ("Weight: 400 g"). */
		TArray<FText> Specs;
	};

	FText Grams(float G) { return FText::Format(LOCTEXT("Grams", "{0} g"), FText::AsNumber(FMath::RoundToInt(G))); }

	FText BulletTypeText(EHoldoverBulletType T)
	{
		switch (T)
		{
		case EHoldoverBulletType::HollowPoint: return LOCTEXT("TypeHP", "hollow point (opens up on impact)");
		case EHoldoverBulletType::SoftPoint: return LOCTEXT("TypeSP", "soft point (lead tip, opens up)");
		case EHoldoverBulletType::OpenTipMatch: return LOCTEXT("TypeOTM", "match bullet (long, slippery, very consistent)");
		case EHoldoverBulletType::SteelCore: return LOCTEXT("TypeSteel", "steel core (goes through more)");
		default: return LOCTEXT("TypeFMJ", "full metal jacket (plain practice ball)");
		}
	}
}

class SHoldoverGunsmithPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHoldoverGunsmithPage) : _Controller(nullptr) {}
		SLATE_ARGUMENT(AHoldoverPlayerController*, Controller)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Controller = InArgs._Controller;
		if (AHoldoverCharacter* C = Character())
		{
			// Start on the gun in the hands.
			for (int32 i = 0; i < C->GetNumGunSlots(); ++i)
			{
				if (C->GetGunInSlot(i) && C->GetGunInSlot(i) == C->GetGun())
				{
					Slot = i;
				}
			}
		}
		Info = Intro();

		ChildSlot
		[
			SNew(SHorizontalBox)
			// Guns
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(300.f)
				[
					SNew(SBorder).BorderImage(S::Panel()).Padding(FMargin(14.f, 18.f))
					[
						SAssignNew(GunList, SVerticalBox)
					]
				]
			]
			// Choices
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(18.f, 0.f, 0.f, 0.f)
			[
				SNew(SBorder).BorderImage(S::Panel()).Padding(FMargin(22.f, 14.f, 12.f, 14.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SScrollBox)
						.ScrollBarStyle(&S::ScrollBar())
						.ScrollBarThickness(FVector2D(6.f, 6.f))
						+ SScrollBox::Slot().Padding(0.f, 0.f, 10.f, 10.f)
						[
							SAssignNew(Choices, SVerticalBox)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text_Lambda([this]() { return Status; })
						.Font(S::Font(14))
						.ColorAndOpacity(S::Good())
						.AutoWrapText(true)
					]
				]
			]
			// Info
			+ SHorizontalBox::Slot().AutoWidth().Padding(18.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(430.f)
				[
					MakeInfoColumn()
				]
			]
		];
		Rebuild();
	}

private:
	TWeakObjectPtr<AHoldoverPlayerController> Controller;
	int32 Slot = 0;
	FChoiceInfo Info;
	FText Status;
	TSharedPtr<SVerticalBox> GunList;
	TSharedPtr<SVerticalBox> Choices;
	TSharedPtr<SVerticalBox> SpecBox;

	AHoldoverCharacter* Character() const
	{
		return Controller.IsValid() ? Cast<AHoldoverCharacter>(Controller->GetPawn()) : nullptr;
	}

	UHoldoverGunData* Data() const
	{
		AHoldoverCharacter* C = Character();
		return C ? C->GetGunDataForSlot(Slot) : nullptr;
	}

	FHoldoverGunLoadout Current() const
	{
		const UHoldoverGunData* D = Data();
		return D ? HoldoverAttachmentCatalog::LoadSaved(D->GunId) : FHoldoverGunLoadout();
	}

	FChoiceInfo Intro() const
	{
		FChoiceInfo I;
		I.Title = LOCTEXT("IntroTitle", "Gunsmith");
		I.Body = LOCTEXT("IntroBody",
			"Pick a gun on the left, then what to fit to it. Each choice is fitted at once and kept for next time.\n\n"
			"Optics replace the iron sights as what you aim with. A suppressor changes the sound, the flash, the recoil and "
			"how the gun runs. Ammo changes the bullet: speed, drop, wind drift, recoil and, with a suppressor, whether it "
			"still cracks.\n\nChanging the ammo refills that gun's magazines with it; the gun is then unloaded, so rack it.");
		return I;
	}

	// ---------- Layout ----------

	TSharedRef<SWidget> MakeInfoColumn()
	{
		return SNew(SBorder)
			.BorderImage(S::Panel())
			.Padding(FMargin(26.f, 24.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(3.f).WidthOverride(36.f).HAlign(HAlign_Left)[SNew(SImage).Image(S::AccentBar())]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text_Lambda([this]() { return Info.Title; }).Font(S::Font(22, TEXT("Bold"))).ColorAndOpacity(S::Text()).AutoWrapText(true)
				]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 14.f, 0.f, 0.f)
				[
					SNew(SScrollBox)
					.ScrollBarStyle(&S::ScrollBar())
					.ScrollBarThickness(FVector2D(4.f, 4.f))
					+ SScrollBox::Slot()
					[
						SNew(STextBlock).Text_Lambda([this]() { return Info.Body; }).Font(S::Font(15)).LineHeightPercentage(1.18f)
						.ColorAndOpacity(S::Muted()).AutoWrapText(true)
					]
					+ SScrollBox::Slot().Padding(0.f, 18.f, 0.f, 0.f)
					[
						SAssignNew(SpecBox, SVerticalBox)
					]
				]
			];
	}

	void ShowInfo(const FChoiceInfo& In)
	{
		Info = In;
		if (!SpecBox.IsValid())
		{
			return;
		}
		SpecBox->ClearChildren();
		if (In.Specs.Num() > 0)
		{
			SpecBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(STextBlock).Text(LOCTEXT("Numbers", "NUMBERS")).Font(S::Font(12, TEXT("Bold"), 200)).ColorAndOpacity(S::Accent())
			];
		}
		for (const FText& Line : In.Specs)
		{
			SpecBox->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(STextBlock).Text(Line).Font(S::Font(14)).ColorAndOpacity(S::Text()).AutoWrapText(true)
			];
		}
	}

	/** One selectable line: amber bar and bright text when chosen; hovering explains it. */
	TSharedRef<SWidget> ChoiceButton(const FText& Name, const FText& Sub, TFunction<bool()> IsChosen, TFunction<void()> OnPick, const FChoiceInfo& RowInfo)
	{
		return SNew(SButton)
			.ButtonStyle(&S::FlatButton())
			.ContentPadding(FMargin(0.f, 8.f, 12.f, 8.f))
			.OnClicked_Lambda([OnPick]() { OnPick(); return FReply::Handled(); })
			.OnHovered_Lambda([this, RowInfo]() { ShowInfo(RowInfo); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)
				[
					SNew(SBox).WidthOverride(3.f)
					[
						SNew(SImage).Image(S::AccentBar())
						.ColorAndOpacity_Lambda([IsChosen]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, IsChosen() ? 1.f : 0.f)); })
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Name).Font(S::Font(17, TEXT("Bold")))
						.ColorAndOpacity_Lambda([IsChosen]() { return FSlateColor(IsChosen() ? S::Text() : S::Muted()); })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text(Sub).Font(S::Font(13)).ColorAndOpacity(S::Faint()).AutoWrapText(true)
					]
				]
			];
	}

	void Rebuild()
	{
		AHoldoverCharacter* C = Character();
		GunList->ClearChildren();
		Choices->ClearChildren();
		if (!C)
		{
			return;
		}

		GunList->AddSlot().AutoHeight().Padding(8.f, 0.f, 0.f, 10.f)
		[
			SNew(STextBlock).Text(LOCTEXT("GunsHead", "GUNS")).Font(S::Font(12, TEXT("Bold"), 200)).ColorAndOpacity(S::Accent())
		];
		for (int32 i = 0; i < C->GetNumGunSlots(); ++i)
		{
			const UHoldoverGunData* D = C->GetGunDataForSlot(i);
			if (!D)
			{
				continue;
			}
			FChoiceInfo GI;
			GI.Title = D->DisplayName;
			GI.Body = LOCTEXT("GunPickBody", "Click to see and change what is fitted to this gun.");
			GI.Specs = DescribeLoadout(D, HoldoverAttachmentCatalog::LoadSaved(D->GunId));
			GunList->AddSlot().AutoHeight()
			[
				ChoiceButton(D->DisplayName, FText::Format(LOCTEXT("KeyN", "Key {0}"), FText::AsNumber(i + 1)),
					[this, i]() { return Slot == i; },
					[this, i]() { Slot = i; Status = FText::GetEmpty(); bDirty = true; },
					GI)
			];
		}

		const UHoldoverGunData* D = Data();
		if (!D)
		{
			return;
		}
		const FHoldoverGunLoadout L = Current();

		// ---- Optic ----
		Choices->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 6.f)[S::SectionHeader(LOCTEXT("SecOptic", "Optic"))];
		{
			FChoiceInfo I;
			I.Title = LOCTEXT("Irons", "Iron sights");
			I.Body = D->bIsPistol
				? LOCTEXT("IronsPistolBody", "The pistol's own front and rear sights: line the front post up in the rear notch, level across the top, "
					"and put the target on top of the post. Your eye can only focus on one: the front sight should be sharp, the target soft.")
				: LOCTEXT("IronsRifleBody", "The rifle's own sights: look through (or over) the rear sight, put the front post on the target. "
					"The longer the distance between them, the more precise; they take more time than a dot.");
			I.Specs.Add(FText::Format(LOCTEXT("ZeroIron", "Zeroed at {0} m with the default ammo"), FText::AsNumber(FMath::RoundToInt(D->Bullet.ZeroDistanceMeters))));
			AddChoice(I.Title, LOCTEXT("IronsSub", "No optic"), [L]() { return L.Optic.IsNone(); }, [this]() { Fit([](FHoldoverGunLoadout& X) { X.Optic = NAME_None; }); }, I);
		}
		const TArray<FName> Optics = HoldoverAttachmentCatalog::OpticsFor(D->GunId, D->bIsPistol);
		for (const FName Id : Optics)
		{
			const FHoldoverOpticDef* O = HoldoverAttachmentCatalog::FindOptic(Id);
			FChoiceInfo I;
			I.Title = O->Name;
			I.Body = O->Description;
			if (O->Magnification > 1.f)
			{
				I.Specs.Add(FText::Format(LOCTEXT("Mag", "Magnification: {0}x, field of view {1} degrees"), FText::AsNumber(O->Magnification), FText::AsNumber(O->TrueFovDeg)));
				I.Specs.Add(FText::Format(LOCTEXT("Relief", "Eye relief: {0} cm"), FText::AsNumber(O->EyeRelief)));
			}
			else
			{
				I.Specs.Add(FText::Format(LOCTEXT("Dot", "Dot: {0} MOA, 1x, no eye relief"), FText::AsNumber(O->DotMOA)));
			}
			FNumberFormattingOptions OneDecimal;
			OneDecimal.MaximumFractionalDigits = 1;
			const FHoldoverMountDef* M = HoldoverAttachmentCatalog::FindMount(D->GunId);
			const float AxisAboveBore = (M ? M->Top : 0.f) + O->AxisHeight;
			if (const AHoldoverGun* G = C->GetGunInSlot(Slot))
			{
				FVector Rear, Front;
				G->GetSightsLocal(Rear, Front);
				const float IronH = Rear.Z - G->GetSocketLocal(D->MuzzleSocket).Z;
				I.Specs.Add(FText::Format(LOCTEXT("Height", "Sight line {0} cm above the bore (irons: {1} cm)"),
					FText::AsNumber(AxisAboveBore, &OneDecimal), FText::AsNumber(IronH, &OneDecimal)));
			}
			else
			{
				I.Specs.Add(FText::Format(LOCTEXT("HeightOnly", "Sight line {0} cm above the bore"), FText::AsNumber(AxisAboveBore, &OneDecimal)));
			}
			I.Specs.Add(FText::Format(LOCTEXT("ZeroOpt", "Zeroed at {0} m"), FText::AsNumber(FMath::RoundToInt(O->ZeroMeters))));
			I.Specs.Add(FText::Format(LOCTEXT("Weight", "Weight: {0}"), Grams(O->WeightGrams + (M ? M->WeightGrams : 0.f))));
			AddChoice(O->Name, FText::FromString(O->Kind == EHoldoverOpticKind::Prism ? TEXT("Magnified, etched reticle") : TEXT("Collimated red dot")),
				[L, Id]() { return L.Optic == Id; }, [this, Id]() { Fit([Id](FHoldoverGunLoadout& X) { X.Optic = Id; }); }, I);
		}
		if (Optics.Num() == 0)
		{
			Choices->AddSlot().AutoHeight().Padding(17.f, 4.f)
			[
				SNew(STextBlock).Text(LOCTEXT("NoOptic", "No optic mount for this gun yet.")).Font(S::Font(14)).ColorAndOpacity(S::Faint())
			];
		}

		// ---- Muzzle ----
		Choices->AddSlot().AutoHeight().Padding(0.f, 22.f, 0.f, 6.f)[S::SectionHeader(LOCTEXT("SecMuzzle", "Muzzle"))];
		{
			FChoiceInfo I;
			I.Title = LOCTEXT("Bare", "Standard muzzle");
			I.Body = LOCTEXT("BareBody", "The gun as it comes: its own muzzle (a bare barrel, a brake or a flash hider). Full noise, full flash, "
				"full recoil. Wear your ear protection.");
			AddChoice(I.Title, LOCTEXT("BareSub", "No suppressor"), [L]() { return L.Muzzle.IsNone(); }, [this]() { Fit([](FHoldoverGunLoadout& X) { X.Muzzle = NAME_None; }); }, I);
		}
		for (const FName Id : HoldoverAttachmentCatalog::SuppressorsFor(D->GunId, D->Bullet.Caliber))
		{
			const FHoldoverSuppressorDef* Sp = HoldoverAttachmentCatalog::FindSuppressor(Id);
			FChoiceInfo I;
			I.Title = Sp->Name;
			I.Body = Sp->Description;
			FNumberFormattingOptions OneDecimal;
			OneDecimal.MaximumFractionalDigits = 1;
			I.Specs.Add(FText::Format(LOCTEXT("SupSize", "Adds {0} cm of length, {1} cm wide"), FText::AsNumber(Sp->Length, &OneDecimal), FText::AsNumber(Sp->Radius * 2.f, &OneDecimal)));
			I.Specs.Add(FText::Format(LOCTEXT("SupRecoil", "Recoil {0}% softer"), FText::AsNumber(FMath::RoundToInt((1.f - Sp->RecoilScale) * 100.f))));
			I.Specs.Add(FText::Format(LOCTEXT("SupPoi", "Point of impact moves {0} MOA up, {1} MOA right"), FText::AsNumber(Sp->ShiftUpMOA, &OneDecimal), FText::AsNumber(Sp->ShiftRightMOA, &OneDecimal)));
			I.Specs.Add(FText::Format(LOCTEXT("Weight", "Weight: {0}"), Grams(Sp->WeightGrams)));
			AddChoice(Sp->Name, LOCTEXT("SupSub", "Quieter, no flash, softer recoil"), [L, Id]() { return L.Muzzle == Id; }, [this, Id]() { Fit([Id](FHoldoverGunLoadout& X) { X.Muzzle = Id; }); }, I);
		}

		// ---- Ammo ----
		Choices->AddSlot().AutoHeight().Padding(0.f, 22.f, 0.f, 6.f)[S::SectionHeader(LOCTEXT("SecAmmo", "Ammo"))];
		const FName CurrentAmmo = L.Ammo.IsNone() ? D->Bullet.LoadId : L.Ammo;
		for (const FName Id : HoldoverAmmo::LoadsForCaliber(D->Bullet.Caliber))
		{
			const FHoldoverBulletSpec* B = HoldoverAmmo::FindLoad(Id);
			if (!B)
			{
				continue;
			}
			const FChoiceInfo I = DescribeAmmo(D, *B, L);
			const bool bDefault = (Id == D->Bullet.LoadId);
			const float V = B->GetMuzzleVelocity(D->BarrelLengthInches, B->ReferenceTempC);
			const FText Sub = FText::Format(LOCTEXT("AmmoSub", "{0} m/s from this barrel{1}"), FText::AsNumber(FMath::RoundToInt(V)),
				bDefault ? LOCTEXT("DefaultTag", ", the default") : FText::GetEmpty());
			AddChoice(B->DisplayName, Sub, [CurrentAmmo, Id]() { return CurrentAmmo == Id; },
				[this, Id, D]() { Fit([Id, D](FHoldoverGunLoadout& X) { X.Ammo = (Id == D->Bullet.LoadId) ? NAME_None : Id; }); }, I);
		}
	}

	void AddChoice(const FText& Name, const FText& Sub, TFunction<bool()> IsChosen, TFunction<void()> OnPick, const FChoiceInfo& RowInfo)
	{
		Choices->AddSlot().AutoHeight()[ChoiceButton(Name, Sub, MoveTemp(IsChosen), MoveTemp(OnPick), RowInfo)];
	}

	FChoiceInfo DescribeAmmo(const UHoldoverGunData* D, const FHoldoverBulletSpec& B, const FHoldoverGunLoadout& L) const
	{
		FChoiceInfo I;
		I.Title = B.DisplayName;
		const float V = B.GetMuzzleVelocity(D->BarrelLengthInches, B.ReferenceTempC);
		const float Energy = 0.5f * B.GetMassKg() * V * V;
		const bool bSubsonic = V < 340.f;
		FText Sound;
		if (bSubsonic)
		{
			Sound = LOCTEXT("SubsonicBody", "Slower than sound: no bullet crack. With a suppressor this is as quiet as this gun gets.");
		}
		else
		{
			Sound = L.Muzzle.IsNone() ? LOCTEXT("SuperBody", "Faster than sound: the bullet cracks as it flies.")
				: LOCTEXT("SuperSupBody", "Faster than sound: even with the suppressor you hear the bullet's sharp crack.");
		}
		// Recoil against the default load: bullet momentum plus the powder gas.
		auto Momentum = [D](const FHoldoverBulletSpec& X)
		{
			const float XV = X.GetMuzzleVelocity(D->BarrelLengthInches, X.ReferenceTempC);
			return X.MassGrams * XV + X.PowderChargeGrains * 0.0648f * XV * 1.7f;
		};
		const float Rel = Momentum(B) / FMath::Max(Momentum(D->Bullet), 1.f);
		I.Body = FText::Format(LOCTEXT("AmmoBody", "A {0} bullet: {1}.\n\n{2}\n\nThe sights are zeroed with the default load, so a different load "
			"hits a little higher or lower; check on paper."), FText::AsNumber(FMath::RoundToInt(B.GetMassGrains())), BulletTypeText(B.BulletType), Sound);
		FNumberFormattingOptions TwoDec;
		TwoDec.MinimumFractionalDigits = 3;
		TwoDec.MaximumFractionalDigits = 3;
		I.Specs.Add(FText::Format(LOCTEXT("Bullet", "Bullet: {0} gr ({1} g)"), FText::AsNumber(FMath::RoundToInt(B.GetMassGrains())), FText::AsNumber(B.MassGrams)));
		I.Specs.Add(FText::Format(LOCTEXT("Vel", "Speed: {0} m/s from this {1} inch barrel"), FText::AsNumber(FMath::RoundToInt(V)), FText::AsNumber(D->BarrelLengthInches)));
		I.Specs.Add(FText::Format(LOCTEXT("Energy", "Energy: {0} J"), FText::AsNumber(FMath::RoundToInt(Energy))));
		I.Specs.Add(FText::Format(LOCTEXT("BC", "Ballistic coefficient: {0}"), FText::AsNumber(B.BallisticCoefficient, &TwoDec)));
		I.Specs.Add(FText::Format(LOCTEXT("Group", "Groups: about {0} MOA"), FText::AsNumber(B.AccuracyMOA)));
		I.Specs.Add(FText::Format(LOCTEXT("Kick", "Recoil: {0}% of the default load"), FText::AsNumber(FMath::RoundToInt(Rel * 100.f))));
		return I;
	}

	TArray<FText> DescribeLoadout(const UHoldoverGunData* D, const FHoldoverGunLoadout& L) const
	{
		TArray<FText> Out;
		const FHoldoverOpticDef* O = HoldoverAttachmentCatalog::FindOptic(L.Optic);
		const FHoldoverSuppressorDef* Sp = HoldoverAttachmentCatalog::FindSuppressor(L.Muzzle);
		const FHoldoverBulletSpec* B = HoldoverAmmo::FindLoad(L.Ammo.IsNone() ? D->Bullet.LoadId : L.Ammo);
		Out.Add(FText::Format(LOCTEXT("LOptic", "Optic: {0}"), O ? O->Name : LOCTEXT("Irons", "Iron sights")));
		Out.Add(FText::Format(LOCTEXT("LMuzzle", "Muzzle: {0}"), Sp ? Sp->Name : LOCTEXT("Bare", "Standard muzzle")));
		Out.Add(FText::Format(LOCTEXT("LAmmo", "Ammo: {0}"), B ? B->DisplayName : D->Bullet.DisplayName));
		return Out;
	}

	void Fit(TFunction<void(FHoldoverGunLoadout&)> Change)
	{
		AHoldoverCharacter* C = Character();
		const UHoldoverGunData* D = Data();
		if (!C || !D)
		{
			return;
		}
		FHoldoverGunLoadout L = Current();
		const FHoldoverGunLoadout Before = L;
		Change(L);
		if (L == Before)
		{
			return;
		}
		C->SetGunLoadout(Slot, L);
		Status = (L.Ammo != Before.Ammo)
			? FText::Format(LOCTEXT("FittedAmmo", "Fitted to the {0}. Magazines refilled with the new ammo: rack to load."), D->DisplayName)
			: FText::Format(LOCTEXT("Fitted", "Fitted to the {0}."), D->DisplayName);
		bDirty = true; // rebuilt on the next tick, not inside the click of a button that is about to be replaced
	}

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
	{
		SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
		if (bDirty)
		{
			bDirty = false;
			Rebuild();
		}
	}

	bool bDirty = false;
};

static HoldoverMenu::FAutoRegisterPage GRegisterGunsmith({ TEXT("Gunsmith"), TEXT("Gunsmith"), 20, true,
	[](AHoldoverPlayerController& PC) -> TSharedRef<SWidget> { return SNew(SHoldoverGunsmithPage).Controller(&PC); } });

#undef LOCTEXT_NAMESPACE
