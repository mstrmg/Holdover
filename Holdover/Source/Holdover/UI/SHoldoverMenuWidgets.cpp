#include "UI/SHoldoverMenuWidgets.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/HoldoverMenuStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "HoldoverMenu"

namespace S = HoldoverMenuStyle;

// ---------------------------------------------------------------------------------------------------------------------
// SHoldoverSettingRow

void SHoldoverSettingRow::Construct(const FArguments& InArgs)
{
	Info = InArgs._Info;
	OnHovered = InArgs._OnHovered;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage_Lambda([this]() { return bHovered ? S::RowHover() : S::Row(); })
		.Padding(FMargin(14.f + InArgs._Indent, 6.f, 10.f, 6.f))
		[
			SNew(SBox).MinDesiredHeight(44.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					// A thin tick in front of sub-options, so they read as belonging to the line above.
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, InArgs._Indent > 0.f ? 10.f : 0.f, 0.f)
					[
						SNew(SBox).WidthOverride(InArgs._Indent > 0.f ? 10.f : 0.f).HeightOverride(2.f)
						[
							SNew(SImage).Image(S::Solid()).ColorAndOpacity(S::AccentDim())
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(InArgs._Label)
						.Font(S::Font(17))
						.ColorAndOpacity_Lambda([this]() { return FSlateColor(bHovered ? S::Text() : S::Text() * FLinearColor(1.f, 1.f, 1.f, 0.88f)); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(InArgs._ControlWidth)
					[
						InArgs._Control.Widget
					]
				]
			]
		]
	];
}

void SHoldoverSettingRow::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
	OnHovered.ExecuteIfBound(Info);
}

void SHoldoverSettingRow::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
}

// ---------------------------------------------------------------------------------------------------------------------
// SHoldoverChoice

void SHoldoverChoice::Construct(const FArguments& InArgs)
{
	Options = InArgs._Options;
	Selected = InArgs._Selected;
	OnChanged = InArgs._OnChanged;
	bWrap = InArgs._Wrap;

	auto Arrow = [this](bool bLeft)
	{
		return SNew(SButton)
			.ButtonStyle(&S::FlatButton())
			.ContentPadding(FMargin(14.f, 2.f))
			.VAlign(VAlign_Center)
			.IsEnabled_Lambda([this, bLeft]()
			{
				if (bWrap || Options.Num() < 2) return Options.Num() > 1;
				const int32 Sel = Selected.Get();
				return bLeft ? Sel > 0 : Sel < Options.Num() - 1;
			})
			.OnClicked_Lambda([this, bLeft]() { Step(bLeft ? -1 : 1); return FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(FText::FromString(bLeft ? TEXT("‹") : TEXT("›")))
				.Font(S::Font(24, TEXT("Bold")))
				.ColorAndOpacity(S::Accent())
			];
	};

	TSharedRef<SHorizontalBox> Pips = SNew(SHorizontalBox);
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		Pips->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
		[
			SNew(SBox).HeightOverride(3.f)
			[
				SNew(SImage)
				.Image(S::Solid())
				.ColorAndOpacity_Lambda([this, i]()
				{
					return FSlateColor(i == Selected.Get() ? S::Accent() : FLinearColor(1.f, 1.f, 1.f, 0.12f));
				})
			]
		];
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(S::Field())
		.Padding(FMargin(2.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Arrow(true)]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&S::FlatButton())
				.ContentPadding(FMargin(6.f, 6.f, 6.f, 4.f))
				.OnClicked_Lambda([this]() { Step(1); return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(this, &SHoldoverChoice::GetLabel)
						.Font(S::Font(16, TEXT("Bold"), 40))
						.ColorAndOpacity(S::Text())
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(18.f, 6.f, 18.f, 0.f))
					[
						Pips
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()[Arrow(false)]
		]
	];
}

void SHoldoverChoice::Step(int32 Delta)
{
	const int32 Num = Options.Num();
	if (Num == 0)
	{
		return;
	}
	int32 Next = Selected.Get() + Delta;
	if (Next < 0 || Next >= Num)
	{
		if (!bWrap && Num > 2)
		{
			// Clicking the value on the last option goes back to the first, the arrows stop at the ends.
			Next = Delta > 0 ? 0 : Num - 1;
		}
		else
		{
			Next = (Next + Num) % Num;
		}
	}
	OnChanged.ExecuteIfBound(Next);
}

FText SHoldoverChoice::GetLabel() const
{
	const int32 Sel = Selected.Get();
	return Options.IsValidIndex(Sel) ? Options[Sel] : FText::GetEmpty();
}

// ---------------------------------------------------------------------------------------------------------------------
// SHoldoverValueSlider

void SHoldoverValueSlider::Construct(const FArguments& InArgs)
{
	Min = InArgs._Min;
	Max = InArgs._Max;
	StepSize = InArgs._Step;
	Value = InArgs._Value;
	OnChanged = InArgs._OnChanged;
	Format = InArgs._Format;
	FSimpleDelegate OnReleased = InArgs._OnReleased;

	ChildSlot
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f, 14.f, 0.f)
		[
			SNew(SSlider)
			.Style(&S::Slider())
			.MinValue(Min)
			.MaxValue(Max)
			.StepSize(StepSize)
			.MouseUsesStep(true)
			.SliderBarColor(S::Accent())
			.Value_Lambda([this]() { return Value.Get(); })
			.OnValueChanged_Lambda([this](float V) { OnChanged.ExecuteIfBound(V); })
			.OnMouseCaptureEnd_Lambda([OnReleased]() { OnReleased.ExecuteIfBound(); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(S::Field())
			.Padding(FMargin(8.f, 5.f))
			[
				SNew(SBox).WidthOverride(74.f)
				[
					SNew(STextBlock)
					.Justification(ETextJustify::Center)
					.Font(S::Font(15, TEXT("Bold")))
					.ColorAndOpacity(S::Text())
					.Text_Lambda([this]()
					{
						const float V = Value.Get();
						return Format.IsBound() ? Format.Execute(V) : FText::AsNumber(V);
					})
				]
			]
		]
	];
}

// ---------------------------------------------------------------------------------------------------------------------
// SHoldoverKeyButton

void SHoldoverKeyButton::Construct(const FArguments& InArgs)
{
	Key = InArgs._Key;
	bLocked = InArgs._Locked;
	OnKeyChosen = InArgs._OnKeyChosen;
	OnCleared = InArgs._OnCleared;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(this, &SHoldoverKeyButton::GetBrush)
		.Padding(FMargin(10.f, 8.f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(this, &SHoldoverKeyButton::GetLabel)
			.Font(S::Font(15, TEXT("Bold"), 30))
			.ColorAndOpacity(this, &SHoldoverKeyButton::GetLabelColor)
		]
	];
}

FText SHoldoverKeyButton::KeyName(const FKey& K)
{
	if (!K.IsValid())
	{
		return LOCTEXT("NoKey", "—"); // em dash: nothing bound
	}
	if (K == EKeys::LeftMouseButton) return LOCTEXT("LMB", "Left mouse");
	if (K == EKeys::RightMouseButton) return LOCTEXT("RMB", "Right mouse");
	if (K == EKeys::MiddleMouseButton) return LOCTEXT("MMB", "Middle mouse");
	if (K == EKeys::ThumbMouseButton) return LOCTEXT("Mouse4", "Mouse 4 (back)");
	if (K == EKeys::ThumbMouseButton2) return LOCTEXT("Mouse5", "Mouse 5 (forward)");
	if (K == EKeys::MouseScrollUp) return LOCTEXT("WheelUp", "Wheel up");
	if (K == EKeys::MouseScrollDown) return LOCTEXT("WheelDown", "Wheel down");
	return K.GetDisplayName(true);
}

const FSlateBrush* SHoldoverKeyButton::GetBrush() const
{
	if (bCapturing) return S::FieldActive();
	if (bHovered && !bLocked) return S::FieldHover();
	return S::Field();
}

FText SHoldoverKeyButton::GetLabel() const
{
	if (bCapturing)
	{
		return LOCTEXT("PressKey", "Press a key…");
	}
	return KeyName(Key.Get());
}

FSlateColor SHoldoverKeyButton::GetLabelColor() const
{
	if (bCapturing) return S::Accent();
	if (bLocked) return S::Muted();
	return Key.Get().IsValid() ? S::Text() : S::Faint();
}

FReply SHoldoverKeyButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bCapturing)
	{
		return Commit(MouseEvent.GetEffectingButton());
	}
	if (bLocked)
	{
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		OnCleared.ExecuteIfBound();
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bPressed = true;
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SHoldoverKeyButton::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bPressed && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && !bCapturing)
	{
		bPressed = false;
		// Start listening: every key and mouse button now comes here until one is chosen.
		bCapturing = true;
		return FReply::Handled()
			.CaptureMouse(SharedThis(this))
			.SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	bPressed = false;
	return FReply::Unhandled();
}

FReply SHoldoverKeyButton::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bCapturing)
	{
		return FReply::Unhandled(); // let the page scroll
	}
	return Commit(MouseEvent.GetWheelDelta() > 0.f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown);
}

FReply SHoldoverKeyButton::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!bCapturing)
	{
		return FReply::Unhandled();
	}
	const FKey K = InKeyEvent.GetKey();
	if (K == EKeys::Escape)
	{
		return Cancel();
	}
	if (K.IsGamepadKey() || K.IsTouch())
	{
		return FReply::Handled();
	}
	return Commit(K);
}

FReply SHoldoverKeyButton::Commit(const FKey& NewKey)
{
	bCapturing = false;
	OnKeyChosen.ExecuteIfBound(NewKey);
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SHoldoverKeyButton::Cancel()
{
	bCapturing = false;
	return FReply::Handled().ReleaseMouseCapture();
}

void SHoldoverKeyButton::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	SCompoundWidget::OnMouseCaptureLost(CaptureLostEvent);
	bCapturing = false;
	bPressed = false;
}

void SHoldoverKeyButton::OnFocusLost(const FFocusEvent& InFocusEvent)
{
	SCompoundWidget::OnFocusLost(InFocusEvent);
	if (bCapturing)
	{
		bCapturing = false;
		if (FSlateApplication::IsInitialized() && HasMouseCapture())
		{
			FSlateApplication::Get().ReleaseAllPointerCapture();
		}
	}
}

void SHoldoverKeyButton::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
}

void SHoldoverKeyButton::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
	if (!bCapturing)
	{
		bPressed = false;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// SHoldoverFrameRate

void SHoldoverFrameRate::Construct(const FArguments& InArgs)
{
	Color = S::Text();
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(S::Field())
		.Padding(FMargin(10.f, 5.f))
		[
			SNew(STextBlock)
			.Font(S::Font(14, TEXT("Bold"), 40))
			.Text_Lambda([this]() { return Label; })
			.ColorAndOpacity_Lambda([this]() { return Color; })
		]
	];
}

void SHoldoverFrameRate::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const double Dt = FMath::Clamp<double>(InDeltaTime, 1.0 / 1000.0, 1.0);
	SmoothedDelta = FMath::Lerp(SmoothedDelta, Dt, 0.08);
	// The slowest frame of the last second shows hitches the average hides.
	if (InCurrentTime > WorstResetAt)
	{
		WorstDelta = Dt;
		WorstResetAt = InCurrentTime + 1.0;
	}
	WorstDelta = FMath::Max(WorstDelta, Dt);

	const double Fps = 1.0 / SmoothedDelta;
	Label = FText::FromString(FString::Printf(TEXT("%.0f fps   %.1f ms   worst %.0f ms"), Fps, SmoothedDelta * 1000.0, WorstDelta * 1000.0));
	Color = Fps >= 57.0 ? S::Good() : (Fps >= 45.0 ? S::Accent() : S::Warning());
}

#undef LOCTEXT_NAMESPACE
