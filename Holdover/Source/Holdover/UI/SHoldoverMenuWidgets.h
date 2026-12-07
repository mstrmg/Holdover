#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

/** What the info column says about the setting under the mouse. */
struct FHoldoverSettingInfo
{
	FText Title;
	FText Body;
	/** "Default: 90°" etc. Empty = not shown. */
	FText Default;
	/** Rough cost of raising this setting, 0..3 (none, low, medium, high); -1 = not shown. */
	int32 GpuCost = -1;
	int32 CpuCost = -1;
	int32 MemoryCost = -1;
};

DECLARE_DELEGATE_OneParam(FOnHoldoverInfo, const FHoldoverSettingInfo&);

/**
 * One line of a settings page: name on the left, control on the right, an amber wash when the mouse is over it.
 * Hovering sends the line's explanation to the info column.
 */
class HOLDOVER_API SHoldoverSettingRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHoldoverSettingRow) : _Indent(0.f), _ControlWidth(380.f) {}
		SLATE_ATTRIBUTE(FText, Label)
		SLATE_ARGUMENT(FHoldoverSettingInfo, Info)
		SLATE_EVENT(FOnHoldoverInfo, OnHovered)
		/** Extra left space for sub-options (assisted mode details). */
		SLATE_ARGUMENT(float, Indent)
		SLATE_ARGUMENT(float, ControlWidth)
		SLATE_DEFAULT_SLOT(FArguments, Control)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

private:
	FHoldoverSettingInfo Info;
	FOnHoldoverInfo OnHovered;
	bool bHovered = false;
};

/** "‹  High  ›" with a row of position marks under the value. Click the arrows, or the value to go forward. */
class HOLDOVER_API SHoldoverChoice : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnChoice, int32);

	SLATE_BEGIN_ARGS(SHoldoverChoice) : _Wrap(false) {}
		SLATE_ARGUMENT(TArray<FText>, Options)
		SLATE_ATTRIBUTE(int32, Selected)
		SLATE_EVENT(FOnChoice, OnChanged)
		/** Going past the last option comes back to the first (toggles). */
		SLATE_ARGUMENT(bool, Wrap)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TArray<FText> Options;
	TAttribute<int32> Selected;
	FOnChoice OnChanged;
	bool bWrap = false;

	void Step(int32 Delta);
	FText GetLabel() const;
};

/** A slider with its value written beside it. */
class HOLDOVER_API SHoldoverValueSlider : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnValue, float);
	DECLARE_DELEGATE_RetVal_OneParam(FText, FFormatValue, float);

	SLATE_BEGIN_ARGS(SHoldoverValueSlider) : _Min(0.f), _Max(1.f), _Step(0.01f) {}
		SLATE_ARGUMENT(float, Min)
		SLATE_ARGUMENT(float, Max)
		SLATE_ARGUMENT(float, Step)
		SLATE_ATTRIBUTE(float, Value)
		SLATE_EVENT(FOnValue, OnChanged)
		/** Called when the player lets go of the handle (play a sample sound, save). */
		SLATE_EVENT(FSimpleDelegate, OnReleased)
		SLATE_EVENT(FFormatValue, Format)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	float Min = 0.f, Max = 1.f, StepSize = 0.01f;
	TAttribute<float> Value;
	FOnValue OnChanged;
	FFormatValue Format;
};

/**
 * A key box on the controls page. Click it, then press a key or mouse button (or turn the wheel) to bind it.
 * Esc cancels; right-click clears it.
 */
class HOLDOVER_API SHoldoverKeyButton : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnKeyChosen, const FKey&);

	SLATE_BEGIN_ARGS(SHoldoverKeyButton) : _Locked(false) {}
		SLATE_ATTRIBUTE(FKey, Key)
		SLATE_ARGUMENT(bool, Locked)
		SLATE_EVENT(FOnKeyChosen, OnKeyChosen)
		SLATE_EVENT(FSimpleDelegate, OnCleared)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual void OnFocusLost(const FFocusEvent& InFocusEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

	/** Short, readable name for a key ("Left mouse", "Left Shift", "Wheel up"). */
	static FText KeyName(const FKey& Key);

private:
	TAttribute<FKey> Key;
	bool bLocked = false;
	bool bCapturing = false;
	bool bPressed = false;
	bool bHovered = false;
	FOnKeyChosen OnKeyChosen;
	FSimpleDelegate OnCleared;

	FReply Commit(const FKey& NewKey);
	FReply Cancel();
	const struct FSlateBrush* GetBrush() const;
	FText GetLabel() const;
	FSlateColor GetLabelColor() const;
};

/** Small frame rate readout for the top right corner (settings: Show frame rate). */
class HOLDOVER_API SHoldoverFrameRate : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHoldoverFrameRate) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	double SmoothedDelta = 1.0 / 60.0;
	double WorstDelta = 0.0;
	double WorstResetAt = 0.0;
	FText Label;
	FSlateColor Color;
};
