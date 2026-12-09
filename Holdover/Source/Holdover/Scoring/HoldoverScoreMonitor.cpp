#include "Scoring/HoldoverScoreMonitor.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Core/HoldoverShapes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Range/HoldoverPaperTarget.h"
#include "Range/HoldoverSteelTarget.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Scoring/HoldoverScoreSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

// =====================================================================
// The screen: everything is painted by hand (no UMG asset needed).
// =====================================================================

class SHoldoverScoreScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHoldoverScoreScreen) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UWorld* InWorld, const FString& InLane)
	{
		World = InWorld;
		Lane = InLane;
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(AHoldoverScoreMonitor::PixelsX, AHoldoverScoreMonitor::PixelsY);
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	// Colours of a dark, high-contrast scoring display.
	inline static const FLinearColor Bg = FLinearColor(0.010f, 0.012f, 0.016f);
	inline static const FLinearColor Panel = FLinearColor(0.025f, 0.03f, 0.04f);
	inline static const FLinearColor Text = FLinearColor(0.82f, 0.85f, 0.88f);
	inline static const FLinearColor Dim = FLinearColor(0.32f, 0.35f, 0.40f);
	inline static const FLinearColor Accent = FLinearColor(0.10f, 0.55f, 0.95f);
	inline static const FLinearColor Good = FLinearColor(0.20f, 0.80f, 0.32f);
	inline static const FLinearColor Warn = FLinearColor(1.00f, 0.62f, 0.10f);
	inline static const FLinearColor Bad = FLinearColor(0.95f, 0.20f, 0.16f);
	inline static const FLinearColor PaperCol = FLinearColor(0.80f, 0.78f, 0.72f);

	void Box(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, FVector2f Pos, FVector2f Size, const FLinearColor& C) const
	{
		static const FSlateColorBrush White(FLinearColor::White);
		FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), &White, ESlateDrawEffect::None, C);
	}

	void Disc(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, FVector2f Centre, float Radius, const FLinearColor& C) const
	{
		const FSlateRoundedBoxBrush Round(FLinearColor::White, Radius);
		FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(FVector2f(Radius * 2.f, Radius * 2.f), FSlateLayoutTransform(Centre - FVector2f(Radius, Radius))),
			&Round, ESlateDrawEffect::None, C);
	}

	void Circle(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, FVector2f Centre, float Radius, const FLinearColor& C, float Thick) const
	{
		TArray<FVector2f> Pts;
		const int32 N = FMath::Clamp(FMath::RoundToInt(Radius * 0.6f), 24, 96);
		for (int32 i = 0; i <= N; ++i)
		{
			const float A = UE_TWO_PI * i / N;
			Pts.Add(Centre + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radius);
		}
		FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
	}

	void Line(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, FVector2f A, FVector2f B, const FLinearColor& C, float Thick) const
	{
		TArray<FVector2f> Pts = { A, B };
		FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
	}

	/** Draws text; Align 0 left, 0.5 centred, 1 right of Pos.X. Returns its width. */
	float Label(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, FVector2f Pos, const FString& S, int32 Size,
		const FLinearColor& C, bool bBold = false, float Align = 0.f) const
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
		float W = 0.f;
		if (FSlateApplication::IsInitialized())
		{
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			W = static_cast<float>(Measure->Measure(S, Font).X);
		}
		const FVector2f At(Pos.X - W * Align, Pos.Y);
		FSlateDrawElement::MakeText(Out, Layer, Geo.ToPaintGeometry(FVector2f(FMath::Max(W, 1.f) + 4.f, Size * 1.6f), FSlateLayoutTransform(At)),
			S, Font, ESlateDrawEffect::None, C);
		return W;
	}

	int32 PaintPaper(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const AHoldoverPaperTarget* T,
		const UHoldoverScoreSubsystem& Score, FVector2f Origin, float Size) const;
	int32 PaintSteel(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const UHoldoverScoreSubsystem& Score,
		FVector2f Origin, float Width) const;
	int32 PaintShots(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const UHoldoverScoreSubsystem& Score,
		FVector2f Origin, float Width, int32 Rows) const;

	TWeakObjectPtr<UWorld> World;
	FString Lane;
};

int32 SHoldoverScoreScreen::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
	int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const float W = AHoldoverScoreMonitor::PixelsX, H = AHoldoverScoreMonitor::PixelsY;
	Box(Out, Layer, Geo, FVector2f(0.f, 0.f), FVector2f(W, H), Bg);

	UHoldoverScoreSubsystem* Score = World.IsValid() ? World->GetSubsystem<UHoldoverScoreSubsystem>() : nullptr;

	// Header bar.
	Box(Out, Layer + 1, Geo, FVector2f(0.f, 0.f), FVector2f(W, 52.f), Panel);
	Label(Out, Layer + 2, Geo, FVector2f(20.f, 11.f), Lane, 18, Text, true);
	Label(Out, Layer + 2, Geo, FVector2f(150.f, 13.f), TEXT("TARGET SENSORS  ·  LIVE"), 15, Dim);
	Disc(Out, Layer + 2, Geo, FVector2f(W - 28.f, 26.f), 7.f, Good);
	if (!Score)
	{
		Label(Out, Layer + 2, Geo, FVector2f(W * 0.5f, H * 0.5f), TEXT("NO SIGNAL"), 30, Dim, true, 0.5f);
		return Layer + 3;
	}

	const TArray<FHoldoverShotRecord>& ShotList = Score->GetShots();
	if (ShotList.Num() > 0)
	{
		Label(Out, Layer + 2, Geo, FVector2f(W - 48.f, 13.f), ShotList.Last().Gun, 15, Dim, false, 1.f);
	}

	// Left: the paper target that was hit last, drawn to scale with its holes.
	const float FaceSize = 560.f;
	Layer = PaintPaper(Out, Layer + 1, Geo, Score->GetActivePaper(), *Score, FVector2f(20.f, 66.f), FaceSize);

	// Right column: counts, last shot, string, steel, recent shots.
	const float X0 = 610.f, CW = W - X0 - 20.f;
	float Y = 66.f;
	Box(Out, Layer, Geo, FVector2f(X0, Y), FVector2f(CW, 118.f), Panel);
	const int32 Fired = Score->GetShotsFired();
	const int32 Hits = Score->CountOutcome(EHoldoverShotOutcome::Paper) + Score->CountOutcome(EHoldoverShotOutcome::Steel);
	const int32 Misses = Score->CountOutcome(EHoldoverShotOutcome::Miss);
	auto Stat = [&](float X, const FString& Name, const FString& Value, const FLinearColor& C, int32 Size)
	{
		Label(Out, Layer + 1, Geo, FVector2f(X, Y + 10.f), Name, 13, Dim);
		Label(Out, Layer + 1, Geo, FVector2f(X, Y + 32.f + (40 - Size) * 0.5f), Value, Size, C, true);
	};
	Stat(X0 + 18.f, TEXT("SHOTS"), FString::FromInt(Fired), Text, 40);
	Stat(X0 + 128.f, TEXT("HITS"), FString::FromInt(Hits), Good, 40);
	Stat(X0 + 238.f, TEXT("MISSES"), FString::FromInt(Misses), Misses > 0 ? Bad : Dim, 40);
	int32 PScore = 0, PX = 0, PHits = 0;
	Score->GetPaperTotals(PScore, PX, PHits);
	// Paper totals get the widest slot (up to "999-99X") and a slightly smaller figure.
	Stat(X0 + 360.f, TEXT("PAPER"), FString::Printf(TEXT("%d-%dX"), PScore, PX), Text, 34);
	Y += 130.f;

	// Last shot, big, and the string's timing.
	Box(Out, Layer, Geo, FVector2f(X0, Y), FVector2f(CW, 96.f), Panel);
	if (ShotList.Num() > 0)
	{
		const FHoldoverShotRecord& L = ShotList.Last();
		FString What, Where;
		FLinearColor C = Text;
		switch (L.Outcome)
		{
		case EHoldoverShotOutcome::InFlight: What = TEXT("…"); Where = TEXT("in flight"); C = Dim; break;
		case EHoldoverShotOutcome::Miss: What = TEXT("MISS"); Where = TEXT("no target"); C = Bad; break;
		case EHoldoverShotOutcome::Paper:
			What = L.Ring > 0 ? FString::Printf(TEXT("%d%s"), L.Ring, L.bX ? TEXT("X") : TEXT("")) : TEXT("0");
			Where = L.Target;
			C = L.Ring >= 9 ? Good : (L.Ring >= 6 ? Text : Warn);
			break;
		case EHoldoverShotOutcome::Steel:
			What = L.bKnockedDown ? TEXT("DOWN") : TEXT("HIT");
			Where = FString::Printf(TEXT("%s  ·  plate %d"), *L.Target, L.Plate + 1);
			C = Good;
			break;
		}
		Label(Out, Layer + 1, Geo, FVector2f(X0 + 18.f, Y + 10.f), FString::Printf(TEXT("SHOT %d"), L.Number), 13, Dim);
		Label(Out, Layer + 1, Geo, FVector2f(X0 + 18.f, Y + 28.f), What, 40, C, true);
		Label(Out, Layer + 1, Geo, FVector2f(X0 + 200.f, Y + 22.f), Where, 18, Text);
		if (L.Flight > 0.f)
		{
			Label(Out, Layer + 1, Geo, FVector2f(X0 + 200.f, Y + 56.f), FString::Printf(TEXT("time of flight %.2f s"), L.Flight), 13, Dim);
		}
		const FString Split = L.Split >= 0.f ? FString::Printf(TEXT("%.2f"), L.Split) : TEXT("--");
		Label(Out, Layer + 1, Geo, FVector2f(X0 + CW - 18.f, Y + 10.f), TEXT("SPLIT"), 13, Dim, false, 1.f);
		Label(Out, Layer + 1, Geo, FVector2f(X0 + CW - 18.f, Y + 28.f), Split, 26, Text, true, 1.f);
		Label(Out, Layer + 1, Geo, FVector2f(X0 + CW - 18.f, Y + 64.f),
			FString::Printf(TEXT("string %d shots  %.2f s"), Score->GetStringShots(), Score->GetStringTime()), 12, Dim, false, 1.f);
	}
	else
	{
		Label(Out, Layer + 1, Geo, FVector2f(X0 + CW * 0.5f, Y + 34.f), TEXT("READY"), 26, Dim, true, 0.5f);
	}
	Y += 108.f;

	// Steel: one row per target with a chip per plate.
	Layer = PaintSteel(Out, Layer, Geo, *Score, FVector2f(X0, Y), CW);
	Y += 30.f + 34.f * FMath::Max(1, Score->GetSteel().Num());

	// Recent shots.
	const int32 Rows = FMath::Max(2, FMath::FloorToInt((H - 16.f - Y - 30.f) / 26.f));
	Layer = PaintShots(Out, Layer, Geo, *Score, FVector2f(X0, Y), CW, Rows);
	return Layer + 1;
}

int32 SHoldoverScoreScreen::PaintPaper(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const AHoldoverPaperTarget* T,
	const UHoldoverScoreSubsystem& Score, FVector2f Origin, float Size) const
{
	Box(Out, Layer, Geo, Origin, FVector2f(Size, Size + 104.f), Panel);
	if (!T)
	{
		Label(Out, Layer + 1, Geo, Origin + FVector2f(Size * 0.5f, Size * 0.5f), TEXT("No paper hit yet"), 20, Dim, false, 0.5f);
		return Layer + 2;
	}
	const TArray<FHoldoverPaperHit>& Hits = T->GetHits();
	Label(Out, Layer + 1, Geo, Origin + FVector2f(18.f, 10.f), T->Label.IsEmpty() ? TEXT("PAPER") : T->Label.ToUpper(), 18, Text, true);
	int32 Sum = 0, Xs = 0;
	for (const FHoldoverPaperHit& H : Hits)
	{
		Sum += H.Ring;
		Xs += H.bX ? 1 : 0;
	}
	Label(Out, Layer + 1, Geo, Origin + FVector2f(Size - 18.f, 10.f), FString::Printf(TEXT("%d hits   %d-%dX"), Hits.Num(), Sum, Xs), 18, Text, true, 1.f);

	// The face, 48 cm across, centred on the bullseye.
	const float ViewCm = 48.f;
	const float FaceSize = Size - 36.f;
	const float S = FaceSize / ViewCm;
	const FVector2f Corner = Origin + FVector2f(18.f, 46.f);
	const FVector2f C = Corner + FVector2f(FaceSize * 0.5f, FaceSize * 0.5f);
	auto ToScreen = [&](const FVector2D& Cm) { return C + FVector2f(static_cast<float>(Cm.X), static_cast<float>(-Cm.Y)) * S; };

	const int32 L0 = Layer + 1;
	Box(Out, L0, Geo, Corner, FVector2f(FaceSize, FaceSize), PaperCol);
	int32 L = L0 + 1;
	const TArray<float>& Rings = T->RingRadii;
	for (int32 i = Rings.Num() - 1; i >= 0; --i)
	{
		const float R = Rings[i];
		if (R > T->BlackRadius + KINDA_SMALL_NUMBER)
		{
			Circle(Out, L, Geo, C, R * S, FLinearColor(0.05f, 0.05f, 0.05f), 1.6f);
			Label(Out, L, Geo, C + FVector2f((R - 1.25f) * S, -9.f), FString::FromInt(10 - i), 12, FLinearColor(0.1f, 0.1f, 0.1f), false, 0.5f);
		}
		else if (FMath::IsNearlyEqual(R, T->BlackRadius, 0.01f))
		{
			Disc(Out, L, Geo, C, R * S, FLinearColor(0.02f, 0.02f, 0.02f));
			++L;
			Label(Out, L, Geo, C + FVector2f((R - 1.25f) * S, -9.f), FString::FromInt(10 - i), 12, PaperCol * 0.8f, false, 0.5f);
		}
		else
		{
			Circle(Out, L, Geo, C, R * S, PaperCol * 0.85f, 1.3f);
		}
	}
	Circle(Out, L, Geo, C, T->XRadius * S, PaperCol * 0.6f, 1.f);
	++L;

	// Group: extreme spread (centre to centre) and the centre of the group.
	if (Hits.Num() > 0)
	{
		FVector2D Mean(0.0, 0.0);
		for (const FHoldoverPaperHit& H : Hits)
		{
			Mean += H.FacePosition;
		}
		Mean /= Hits.Num();
		float ES = 0.f;
		int32 A = 0, B = 0;
		for (int32 i = 0; i < Hits.Num(); ++i)
		{
			for (int32 j = i + 1; j < Hits.Num(); ++j)
			{
				const float D = static_cast<float>(FVector2D::Distance(Hits[i].FacePosition, Hits[j].FacePosition));
				if (D > ES)
				{
					ES = D;
					A = i;
					B = j;
				}
			}
		}
		if (Hits.Num() > 1)
		{
			Line(Out, L, Geo, ToScreen(Hits[A].FacePosition), ToScreen(Hits[B].FacePosition), Accent * 0.9f, 1.2f);
			const FVector2f M = ToScreen(Mean);
			Line(Out, L, Geo, M - FVector2f(9.f, 0.f), M + FVector2f(9.f, 0.f), Accent, 2.f);
			Line(Out, L, Geo, M - FVector2f(0.f, 9.f), M + FVector2f(0.f, 9.f), Accent, 2.f);
		}
		++L;

		// Holes: true size, the newest in red, each numbered by its shot.
		for (int32 i = 0; i < Hits.Num(); ++i)
		{
			const FHoldoverPaperHit& H = Hits[i];
			const bool bLast = i == Hits.Num() - 1;
			const FVector2f P = ToScreen(H.FacePosition);
			const float R = FMath::Max(H.DiameterCm * 0.5f * S, 4.f);
			Disc(Out, L, Geo, P, R + 2.f, bLast ? Bad : Warn);
			Disc(Out, L + 1, Geo, P, R, FLinearColor(0.08f, 0.07f, 0.06f));
			if (H.Shot > 0)
			{
				Label(Out, L + 2, Geo, P + FVector2f(R + 4.f, -R - 14.f), FString::FromInt(H.Shot), 11, bLast ? Bad : Warn, true);
			}
		}
		L += 3;

		// Numbers under the face.
		const float Dist = T->DistanceM;
		const float Moa = Dist > 1.f ? ES / (Dist * 0.029089f) : 0.f; // 1 MOA is 2.9 cm at 100 m
		const FVector2f Row = Origin + FVector2f(18.f, Size + 14.f);
		if (Hits.Num() > 1)
		{
			Label(Out, L, Geo, Row, FString::Printf(TEXT("GROUP  %.1f cm  (%.1f MOA)"), ES, Moa), 16, Text, true);
		}
		else
		{
			Label(Out, L, Geo, Row, TEXT("GROUP  one hole"), 16, Dim, true);
		}
		const FString RL = Mean.X >= 0.0 ? TEXT("right") : TEXT("left");
		const FString UD = Mean.Y >= 0.0 ? TEXT("high") : TEXT("low");
		Label(Out, L, Geo, Row + FVector2f(0.f, 28.f), FString::Printf(TEXT("CENTRE  %.1f cm %s, %.1f cm %s"),
			FMath::Abs(Mean.X), *RL, FMath::Abs(Mean.Y), *UD), 16, Text);
		if (Dist > 1.f)
		{
			Label(Out, L, Geo, Row + FVector2f(FaceSize, 28.f), FString::Printf(TEXT("%.0f m"), Dist), 16, Dim, false, 1.f);
		}
	}
	return L + 1;
}

int32 SHoldoverScoreScreen::PaintSteel(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const UHoldoverScoreSubsystem& Score,
	FVector2f Origin, float Width) const
{
	const TArray<TWeakObjectPtr<AHoldoverSteelTarget>>& Steel = Score.GetSteel();
	const float H = 30.f + 34.f * FMath::Max(1, Steel.Num()) - 8.f;
	Box(Out, Layer, Geo, Origin, FVector2f(Width, H), Panel);
	Label(Out, Layer + 1, Geo, Origin + FVector2f(18.f, 6.f), TEXT("STEEL"), 13, Dim);
	float Y = Origin.Y + 28.f;
	for (const TWeakObjectPtr<AHoldoverSteelTarget>& WS : Steel)
	{
		const AHoldoverSteelTarget* S = WS.Get();
		if (!S)
		{
			continue;
		}
		Label(Out, Layer + 1, Geo, FVector2f(Origin.X + 18.f, Y), S->Label, 16, Text);
		const bool bHinged = S->Kind != EHoldoverSteelKind::HangingPlates;
		int32 Hits = 0, Down = 0;
		for (int32 i = 0; i < S->NumPlates(); ++i)
		{
			const int32 N = S->GetPlateHits(i);
			Hits += N;
			const bool bDown = S->IsPlateDown(i);
			Down += bDown ? 1 : 0;
			const FVector2f P(Origin.X + 230.f + i * 30.f, Y + 12.f);
			if (bHinged)
			{
				// Standing: a white plate. Down: an empty ring.
				if (bDown)
				{
					Circle(Out, Layer + 1, Geo, P, 10.f, Good, 2.f);
				}
				else
				{
					Disc(Out, Layer + 1, Geo, P, 10.f, N > 0 ? Warn : FLinearColor(0.8f, 0.8f, 0.78f));
				}
			}
			else
			{
				Disc(Out, Layer + 1, Geo, P, 11.f, N > 0 ? Good : FLinearColor(0.25f, 0.27f, 0.3f));
				if (N > 0)
				{
					Label(Out, Layer + 2, Geo, P - FVector2f(0.f, 9.f), FString::FromInt(N), 11, Bg, true, 0.5f);
				}
			}
		}
		const FString Summary = bHinged ? FString::Printf(TEXT("%d/%d down"), Down, S->NumPlates()) : FString::Printf(TEXT("%d hits"), Hits);
		Label(Out, Layer + 1, Geo, FVector2f(Origin.X + Width - 18.f, Y), Summary, 16, bHinged && Down == S->NumPlates() ? Good : Text, false, 1.f);
		Y += 34.f;
	}
	if (Steel.Num() == 0)
	{
		Label(Out, Layer + 1, Geo, FVector2f(Origin.X + 18.f, Y), TEXT("none on this range"), 14, Dim);
	}
	return Layer + 3;
}

int32 SHoldoverScoreScreen::PaintShots(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const UHoldoverScoreSubsystem& Score,
	FVector2f Origin, float Width, int32 Rows) const
{
	const float H = AHoldoverScoreMonitor::PixelsY - 16.f - Origin.Y;
	Box(Out, Layer, Geo, Origin, FVector2f(Width, H), Panel);
	Label(Out, Layer + 1, Geo, Origin + FVector2f(18.f, 6.f), TEXT("SHOT"), 13, Dim);
	Label(Out, Layer + 1, Geo, Origin + FVector2f(90.f, 6.f), TEXT("SPLIT"), 13, Dim);
	Label(Out, Layer + 1, Geo, Origin + FVector2f(170.f, 6.f), TEXT("TARGET"), 13, Dim);
	Label(Out, Layer + 1, Geo, Origin + FVector2f(Width - 18.f, 6.f), TEXT("RESULT"), 13, Dim, false, 1.f);
	const TArray<FHoldoverShotRecord>& ShotList = Score.GetShots();
	float Y = Origin.Y + 30.f;
	for (int32 k = 0; k < Rows && k < ShotList.Num(); ++k)
	{
		const FHoldoverShotRecord& R = ShotList[ShotList.Num() - 1 - k];
		const FLinearColor RowCol = k == 0 ? Text : Text * 0.7f;
		Label(Out, Layer + 1, Geo, FVector2f(Origin.X + 18.f, Y), FString::FromInt(R.Number), 15, RowCol, true);
		Label(Out, Layer + 1, Geo, FVector2f(Origin.X + 90.f, Y), R.Split >= 0.f ? FString::Printf(TEXT("%.2f"), R.Split) : TEXT("--"), 15, RowCol);
		FString Target, Result;
		FLinearColor C = RowCol;
		switch (R.Outcome)
		{
		case EHoldoverShotOutcome::InFlight: Target = TEXT("…"); break;
		case EHoldoverShotOutcome::Miss: Target = TEXT("-"); Result = TEXT("MISS"); C = Bad; break;
		case EHoldoverShotOutcome::Paper:
			Target = R.Target;
			Result = FString::Printf(TEXT("%d%s"), R.Ring, R.bX ? TEXT("X") : TEXT(""));
			break;
		case EHoldoverShotOutcome::Steel:
			Target = FString::Printf(TEXT("%s · %d"), *R.Target, R.Plate + 1);
			Result = R.bKnockedDown ? TEXT("DOWN") : TEXT("HIT");
			C = Good;
			break;
		}
		Label(Out, Layer + 1, Geo, FVector2f(Origin.X + 170.f, Y), Target, 15, RowCol);
		Label(Out, Layer + 1, Geo, FVector2f(Origin.X + Width - 18.f, Y), Result, 15, C, true, 1.f);
		Y += 26.f;
	}
	return Layer + 2;
}

// =====================================================================
// The monitor actor
// =====================================================================

AHoldoverScoreMonitor::AHoldoverScoreMonitor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AHoldoverScoreMonitor::BeginPlay()
{
	Super::BeginPlay();
	Build();
	if (UHoldoverScoreSubsystem* Score = GetWorld() ? GetWorld()->GetSubsystem<UHoldoverScoreSubsystem>() : nullptr)
	{
		ChangedHandle = Score->OnChanged.AddUObject(this, &AHoldoverScoreMonitor::Redraw);
	}
}

void AHoldoverScoreMonitor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UHoldoverScoreSubsystem* Score = GetWorld() ? GetWorld()->GetSubsystem<UHoldoverScoreSubsystem>() : nullptr)
	{
		Score->OnChanged.Remove(ChangedHandle);
	}
	Super::EndPlay(Reason);
}

void AHoldoverScoreMonitor::Build()
{
	UStaticMesh* Cube = HoldoverShapes::Cube();
	UStaticMesh* Cyl = HoldoverShapes::Cylinder();
	const FLinearColor Plastic(0.018f, 0.018f, 0.02f);
	const float Aspect = static_cast<float>(PixelsY) / PixelsX;
	const float SW = ScreenWidthCm, SH = ScreenWidthCm * Aspect;

	// Stand: weighted foot, a short post, then the screen in a rugged bezel leaning back.
	HoldoverShapes::AddShape(this, Root, Cube, FVector(-4.f, 0.f, 0.8f), FRotator::ZeroRotator, FVector(18.f, 24.f, 1.6f), Plastic, false);
	HoldoverShapes::AddShape(this, Root, Cyl, FVector(-6.f, 0.f, ScreenHeight * 0.5f), FRotator::ZeroRotator, FVector(3.5f, 3.5f, ScreenHeight - 2.f), Plastic * 1.5f, false);

	USceneComponent* Head = NewObject<USceneComponent>(this);
	Head->SetupAttachment(Root);
	Head->SetRelativeLocation(FVector(-3.f, 0.f, ScreenHeight));
	Head->SetRelativeRotation(FRotator(ScreenTilt, 0.f, 0.f)); // lean back: the face looks a little up
	Head->RegisterComponent();
	AddInstanceComponent(Head);

	HoldoverShapes::AddShape(this, Head, Cube, FVector(-1.6f, 0.f, 0.f), FRotator::ZeroRotator, FVector(3.2f, SW + 3.f, SH + 3.f), Plastic, false);
	// Rubber corner bumpers and a sun hood over the top edge, as on outdoor kit.
	for (const float Y : { -1.f, 1.f })
	{
		for (const float Z : { -1.f, 1.f })
		{
			// Centred outside the glass so they wrap the bezel corners without covering the picture.
			HoldoverShapes::AddShape(this, Head, Cube, FVector(-1.4f, Y * (SW * 0.5f + 2.3f), Z * (SH * 0.5f + 2.3f)), FRotator::ZeroRotator,
				FVector(4.2f, 4.f, 4.f), FLinearColor(0.035f, 0.035f, 0.035f), false);
		}
	}
	// A short hood sits flat on the bezel's top edge, from its back to 3 cm in front of the glass: no light gap,
	// and from your eyes (looking down at the screen) its edge stays above the top line.
	HoldoverShapes::AddShape(this, Head, Cube, FVector(-0.1f, 0.f, SH * 0.5f + 1.8f), FRotator::ZeroRotator, FVector(6.2f, SW + 3.f, 0.6f), Plastic, false);
	// Cable down to the bench.
	HoldoverShapes::AddShape(this, Root, Cyl, FVector(-9.f, 4.f, ScreenHeight * 0.45f), FRotator(0.f, 0.f, 6.f), FVector(0.7f, 0.7f, ScreenHeight * 0.9f), Plastic, false);

	ScreenWidget = SNew(SHoldoverScoreScreen, GetWorld(), LaneName);

	Screen = NewObject<UWidgetComponent>(this);
	Screen->SetupAttachment(Head);
	Screen->SetWidgetSpace(EWidgetSpace::World);
	Screen->SetDrawSize(FVector2D(PixelsX, PixelsY));
	Screen->SetPivot(FVector2D(0.5f, 0.5f));
	Screen->SetBlendMode(EWidgetBlendMode::Opaque);
	Screen->SetTwoSided(false);
	Screen->SetManuallyRedraw(true);
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetCastShadow(false);
	Screen->SetRelativeLocation(FVector(0.05f, 0.f, 0.f));
	const float Scale = SW / PixelsX;
	Screen->SetRelativeScale3D(FVector(1.f, Scale, Scale));
	Screen->RegisterComponent();
	AddInstanceComponent(Screen);
	Screen->SetSlateWidget(ScreenWidget);
	SetAmbientScale(AmbientScale, SceneTint);
	Redraw();
}

void AHoldoverScoreMonitor::SetAmbientScale(float InScale, const FLinearColor& InSceneTint)
{
	AmbientScale = FMath::Clamp(InScale, 0.0005f, 1.f);
	SceneTint = InSceneTint;
	if (Screen)
	{
		// A screen makes its own light: the twilight colour grading must not tint it, so divide that back out.
		const float B = ScreenBrightness * AmbientScale;
		Screen->SetTintColorAndOpacity(FLinearColor(B / FMath::Max(SceneTint.R, 0.1f), B / FMath::Max(SceneTint.G, 0.1f), B / FMath::Max(SceneTint.B, 0.1f), 1.f));
	}
}

void AHoldoverScoreMonitor::Redraw()
{
	if (Screen)
	{
		Screen->RequestRedraw();
	}
}

void AHoldoverScoreMonitor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFacePlayer && !bFacedPlayer)
	{
		FacePlayer();
	}
	// Steel standing back up after a reset and plates still swinging change the screen without a new shot.
	Redraw();
}

void AHoldoverScoreMonitor::FacePlayer()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	// Wait until the player has landed on the ground after spawning.
	if (Pawn->GetVelocity().SizeSquared() > 25.f && World->GetTimeSeconds() < 5.f)
	{
		return;
	}
	bFacedPlayer = true;
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector To = Eye - GetActorLocation();
	if (To.Size2D() < 20.f)
	{
		return;
	}
	SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
	UE_LOG(LogTemp, Log, TEXT("[Holdover] Score monitor at %s turned to face the player's eyes at %s (%.0f cm away)"),
		*GetActorLocation().ToString(), *Eye.ToString(), To.Size());
}

USceneComponent* AHoldoverScoreMonitor::GetScreenComponent() const
{
	return Screen;
}
