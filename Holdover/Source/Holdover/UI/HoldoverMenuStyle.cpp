#include "UI/HoldoverMenuStyle.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace HoldoverMenuStyle
{
	namespace
	{
		FLinearColor Hex(uint8 R, uint8 G, uint8 B, float Alpha = 1.f)
		{
			FLinearColor C(FColor(R, G, B)); // sRGB to linear
			C.A = Alpha;
			return C;
		}

		/** A 1x48 strip in the panel's color, solid at one end and clear at the other: the fade at a list's cut edge. */
		UTexture2D* MakeFadeTexture(bool bSolidAtTop)
		{
			const int32 H = 56;
			UTexture2D* T = UTexture2D::CreateTransient(1, H, PF_B8G8R8A8, bSolidAtTop ? TEXT("HoldoverMenuFadeTop") : TEXT("HoldoverMenuFadeBottom"));
			if (!T)
			{
				return nullptr;
			}
			T->SRGB = true;
			T->Filter = TF_Bilinear;
			T->AddressX = TA_Clamp;
			T->AddressY = TA_Clamp;
			uint8* Pixels = static_cast<uint8*>(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
			for (int32 Y = 0; Y < H; ++Y)
			{
				const float V = Y / float(H - 1);
				// Fully solid over the last quarter next to the cut edge, then easing out, so no clipped letters show.
				const float Edge = bSolidAtTop ? 1.f - V : V;
				const float Solid = FMath::SmoothStep(0.f, 0.75f, Edge);
				uint8* P = Pixels + Y * 4;
				P[0] = 20; // B
				P[1] = 19; // G
				P[2] = 18; // R
				P[3] = uint8(FMath::RoundToInt(Solid * 255.f));
			}
			T->GetPlatformData()->Mips[0].BulkData.Unlock();
			T->UpdateResource();
			T->AddToRoot();
			return T;
		}

		/** A 256x1 strip from dark (left) to lighter (right), made once at runtime. */
		UTexture2D* MakeBackdropTexture()
		{
			const int32 W = 256;
			UTexture2D* T = UTexture2D::CreateTransient(W, 1, PF_B8G8R8A8, TEXT("HoldoverMenuBackdrop"));
			if (!T)
			{
				return nullptr;
			}
			T->SRGB = true;
			T->Filter = TF_Bilinear;
			T->AddressX = TA_Clamp;
			T->AddressY = TA_Clamp;
			uint8* Pixels = static_cast<uint8*>(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
			for (int32 X = 0; X < W; ++X)
			{
				// Near-opaque behind the menu column, easing out to a light veil on the right so the range shows.
				const float U = X / float(W - 1);
				const float Ease = FMath::SmoothStep(0.25f, 1.f, U);
				const float Alpha = FMath::Lerp(0.90f, 0.30f, Ease);
				uint8* P = Pixels + X * 4;
				P[0] = 10;  // B
				P[1] = 11;  // G
				P[2] = 12;  // R
				P[3] = uint8(FMath::RoundToInt(Alpha * 255.f));
			}
			T->GetPlatformData()->Mips[0].BulkData.Unlock();
			T->UpdateResource();
			T->AddToRoot();
			return T;
		}

		struct FBrushes
		{
			FSlateRoundedBoxBrush Panel{ Hex(18, 19, 20, 0.86f), 6.f };
			FSlateRoundedBoxBrush Card{ Hex(30, 31, 32, 0.78f), 6.f, Hex(255, 255, 255, 0.05f), 1.f };
			FSlateRoundedBoxBrush Row{ Hex(255, 255, 255, 0.0f), 4.f };
			FSlateRoundedBoxBrush RowHover{ Hex(212, 162, 76, 0.08f), 4.f, Hex(212, 162, 76, 0.22f), 1.f };
			FSlateRoundedBoxBrush Field{ Hex(8, 8, 9, 0.55f), 4.f, Hex(255, 255, 255, 0.09f), 1.f };
			FSlateRoundedBoxBrush FieldHover{ Hex(8, 8, 9, 0.65f), 4.f, Hex(255, 255, 255, 0.28f), 1.f };
			FSlateRoundedBoxBrush FieldActive{ Hex(212, 162, 76, 0.14f), 4.f, Hex(212, 162, 76, 1.f), 2.f };
			FSlateColorBrush AccentBar{ Hex(212, 162, 76) };
			FSlateColorBrush Solid{ FLinearColor::White };
			FSlateRoundedBoxBrush Transparent{ FLinearColor::Transparent, 4.f };
			FSlateRoundedBoxBrush HoverWash{ Hex(255, 255, 255, 0.06f), 4.f };
			FSlateRoundedBoxBrush PressWash{ Hex(255, 255, 255, 0.10f), 4.f };
			FSlateRoundedBoxBrush Outline{ Hex(255, 255, 255, 0.02f), 4.f, Hex(255, 255, 255, 0.30f), 1.f };
			FSlateRoundedBoxBrush OutlineHover{ Hex(212, 162, 76, 0.12f), 4.f, Hex(212, 162, 76, 1.f), 1.f };
			FSlateRoundedBoxBrush SliderBar{ Hex(255, 255, 255, 0.16f), 2.f };
			FSlateRoundedBoxBrush SliderThumb{ Hex(232, 228, 220), 8.f, Hex(212, 162, 76), 2.f };
			FSlateRoundedBoxBrush SliderThumbHover{ Hex(255, 255, 255), 8.f, Hex(212, 162, 76), 3.f };
			FSlateRoundedBoxBrush ScrollThumb{ Hex(255, 255, 255, 0.18f), 3.f };
			FSlateRoundedBoxBrush ScrollThumbHover{ Hex(212, 162, 76, 0.7f), 3.f };
			FSlateNoResource None;
			FSlateBrush Backdrop;

			FButtonStyle FlatButton;
			FButtonStyle OutlineButton;
			FSliderStyle Slider;
			FScrollBarStyle ScrollBar;
			FSlateBrush FadeTop;
			FSlateBrush FadeBottom;
			FScrollBoxStyle ScrollBox;

			FBrushes()
			{
				SliderThumb.ImageSize = FVector2f(16.f, 16.f);
				SliderThumbHover.ImageSize = FVector2f(18.f, 18.f);

				Backdrop.DrawAs = ESlateBrushDrawType::Image;
				Backdrop.ImageSize = FVector2f(256.f, 1.f);
				Backdrop.TintColor = FSlateColor(FLinearColor::White);
				if (UTexture2D* T = MakeBackdropTexture())
				{
					Backdrop.SetResourceObject(T);
				}
				else
				{
					Backdrop.DrawAs = ESlateBrushDrawType::Box;
					Backdrop.TintColor = FSlateColor(Hex(10, 11, 12, 0.7f));
				}

				FlatButton = FButtonStyle()
					.SetNormal(Transparent)
					.SetHovered(HoverWash)
					.SetPressed(PressWash)
					.SetDisabled(Transparent)
					.SetNormalPadding(FMargin(0.f))
					.SetPressedPadding(FMargin(0.f));
				OutlineButton = FButtonStyle()
					.SetNormal(Outline)
					.SetHovered(OutlineHover)
					.SetPressed(OutlineHover)
					.SetDisabled(Transparent)
					.SetNormalPadding(FMargin(0.f))
					.SetPressedPadding(FMargin(0.f));

				Slider = FSliderStyle()
					.SetNormalBarImage(SliderBar)
					.SetHoveredBarImage(SliderBar)
					.SetDisabledBarImage(SliderBar)
					.SetNormalThumbImage(SliderThumb)
					.SetHoveredThumbImage(SliderThumbHover)
					.SetDisabledThumbImage(SliderThumb)
					.SetBarThickness(4.f);

				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					FSlateBrush& Fade = Pass == 0 ? FadeTop : FadeBottom;
					Fade.ImageSize = FVector2f(8.f, 56.f);
					if (UTexture2D* T = MakeFadeTexture(Pass == 0))
					{
						Fade.DrawAs = ESlateBrushDrawType::Image;
						Fade.SetResourceObject(T);
					}
					else
					{
						Fade.DrawAs = ESlateBrushDrawType::NoDrawType;
					}
				}
				ScrollBox = FCoreStyle::Get().GetWidgetStyle<FScrollBoxStyle>("ScrollBox");
				ScrollBox
					.SetTopShadowBrush(FadeTop)
					.SetBottomShadowBrush(FadeBottom);

				ScrollBar = FCoreStyle::Get().GetWidgetStyle<FScrollBarStyle>("ScrollBar");
				ScrollBar
					.SetVerticalBackgroundImage(None)
					.SetVerticalTopSlotImage(None)
					.SetVerticalBottomSlotImage(None)
					.SetNormalThumbImage(ScrollThumb)
					.SetHoveredThumbImage(ScrollThumbHover)
					.SetDraggedThumbImage(ScrollThumbHover);
			}
		};

		FBrushes& B()
		{
			static FBrushes Brushes;
			return Brushes;
		}
	}

	FLinearColor Text() { return Hex(234, 231, 224); }
	FLinearColor Muted() { return Hex(160, 158, 150); }
	FLinearColor Faint() { return Hex(108, 107, 102); }
	FLinearColor Accent() { return Hex(212, 162, 76); }
	FLinearColor AccentDim() { return Hex(212, 162, 76, 0.35f); }
	FLinearColor Warning() { return Hex(201, 92, 72); }
	FLinearColor Good() { return Hex(138, 170, 120); }

	FSlateFontInfo Font(int32 Size, const FName Weight, int32 LetterSpacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Weight, Size);
		F.LetterSpacing = LetterSpacing;
		return F;
	}

	const FSlateBrush* Panel() { return &B().Panel; }
	const FSlateBrush* Card() { return &B().Card; }
	const FSlateBrush* Row() { return &B().Row; }
	const FSlateBrush* RowHover() { return &B().RowHover; }
	const FSlateBrush* Field() { return &B().Field; }
	const FSlateBrush* FieldHover() { return &B().FieldHover; }
	const FSlateBrush* FieldActive() { return &B().FieldActive; }
	const FSlateBrush* AccentBar() { return &B().AccentBar; }
	const FSlateBrush* Solid() { return &B().Solid; }
	const FSlateBrush* Backdrop() { return &B().Backdrop; }
	const FButtonStyle& FlatButton() { return B().FlatButton; }
	const FButtonStyle& OutlineButton() { return B().OutlineButton; }
	const FSliderStyle& Slider() { return B().Slider; }
	const FScrollBarStyle& ScrollBar() { return B().ScrollBar; }
	const FScrollBoxStyle& ScrollBox() { return B().ScrollBox; }

	TSharedRef<SWidget> SectionHeader(const FText& Title)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 28.f, 4.f, 8.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Title.ToString().ToUpper()))
				.Font(Font(13, TEXT("Bold"), 220))
				.ColorAndOpacity(Accent())
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 0.f, 4.f, 6.f))
			[
				SNew(SBox).HeightOverride(1.f)
				[
					SNew(SImage).Image(Solid()).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.08f))
				]
			];
	}

	TSharedRef<SWidget> MakeCard(const TSharedRef<SWidget>& Content, const FMargin& Padding)
	{
		return SNew(SBorder).BorderImage(Card()).Padding(Padding)[Content];
	}

	TSharedRef<SWidget> MakeButton(const FText& Label, FSimpleDelegate OnClicked, bool bPrimary)
	{
		return SNew(SButton)
			.ButtonStyle(bPrimary ? &OutlineButton() : &FlatButton())
			.ContentPadding(FMargin(20.f, 9.f))
			.OnClicked_Lambda([OnClicked]()
			{
				OnClicked.ExecuteIfBound();
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(Font(15, TEXT("Bold"), 120))
				.ColorAndOpacity(bPrimary ? Accent() : Text())
			];
	}
}
