#include "Player/HoldoverPlayerController.h"

#include "Core/HoldoverGameMode.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/HoldoverCharacter.h"
#include "Settings/HoldoverUserSettings.h"
#include "UI/SHoldoverMenuWidgets.h"
#include "UI/SHoldoverPauseMenu.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Holdover.h"
#include "UI/SHoldoverSettingsPanel.h"
#include "UnrealClient.h"
#include "Widgets/Layout/SBox.h"

namespace
{
	TAutoConsoleVariable<int32> CVarMenuShots(TEXT("holdover.MenuShots"), 0,
		TEXT("1: open the pause menu, save a picture of each page to Saved/Screenshots/menu, then quit."));

	// Above the game, below the editor's own overlays.
	constexpr int32 MenuZOrder = 50;
	constexpr int32 FrameRateZOrder = 40;
}

void AHoldoverPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);

	if (!IsLocalController())
	{
		return;
	}

	// Quality levels, volumes, brightness and motion blur as the player left them.
	if (UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get())
	{
		Settings->ApplyNonResolutionSettings();
	}

	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		FrameRate = SNew(SBox)
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 18.f, 22.f, 0.f))
			.Visibility_Lambda([]()
			{
				const UHoldoverUserSettings* S = UHoldoverUserSettings::Get();
				return S && S->bShowFrameRate ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(SHoldoverFrameRate)
			];
		Viewport->AddViewportWidgetContent(FrameRate.ToSharedRef(), FrameRateZOrder);
	}

	ShotsTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &AHoldoverPlayerController::TickMenuShots), 0.25f);
}

bool AHoldoverPlayerController::TickMenuShots(float DeltaTime)
{
	// Waits for the console variable, then steps through the pages: open, wait for it to draw, take the picture.
	struct FShot { int32 Tab; const TCHAR* Name; };
	static const FShot Shots[] = {
		{ -1, TEXT("0_keys") }, { 0, TEXT("1_gameplay") }, { 1, TEXT("2_controls") }, { 2, TEXT("3_graphics") }, { 3, TEXT("4_audio") }, { 99, TEXT("5_assisted") },
	};
	constexpr int32 NumShots = UE_ARRAY_COUNT(Shots);
	if (ShotsStep < 0)
	{
		if (CVarMenuShots.GetValueOnGameThread() <= 0)
		{
			return true;
		}
		ShotsStep = 0;
		ShotsNextAt = FPlatformTime::Seconds() + 6.0; // let the range and its lighting settle
		UE_LOG(LogHoldover, Log, TEXT("[MenuShots] starting"));
		return true;
	}
	if (FPlatformTime::Seconds() < ShotsNextAt)
	{
		return true;
	}
	// The picture is taken a frame after it is asked for, so a setting changed for it is put back one step later.
	if (bShotsAssistOn && ShotsStep % 2 == 0)
	{
		bShotsAssistOn = false;
		if (UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get())
		{
			Settings->bAssistedMode = false; // the test never leaves a setting changed
			Settings->NotifyChanged();
		}
	}
	const int32 Index = ShotsStep / 2;
	if (Index >= NumShots)
	{
		UE_LOG(LogHoldover, Log, TEXT("[MenuShots] done"));
		CloseMenu();
		UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		return false;
	}
	const FShot& Shot = Shots[Index];
	if (ShotsStep % 2 == 0)
	{
		OpenMenu();
		SetMouseLocation(8, 8); // keep the cursor off the settings so the help column shows the page's own intro
		if (Menu.IsValid())
		{
			if (Shot.Tab < 0)
			{
				Menu->OpenPage(NAME_None);
			}
			else
			{
				if (Shot.Tab == 99)
				{
					if (UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get())
					{
						Settings->bAssistedMode = true;
						Settings->NotifyChanged();
						bShotsAssistOn = true;
					}
				}
				Menu->OpenPage(TEXT("Settings"));
				if (TSharedPtr<SHoldoverSettingsPanel> Panel = Menu->GetSettingsPanel())
				{
					Panel->SelectTab(Shot.Tab == 99 ? 0 : Shot.Tab);
				}
			}
		}
		ShotsNextAt = FPlatformTime::Seconds() + 1.5;
	}
	else
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots/menu") / FString::Printf(TEXT("%s.png"), Shot.Name);
		FScreenshotRequest::RequestScreenshot(File, true, false);
		UE_LOG(LogHoldover, Log, TEXT("[MenuShots] %s"), *File);
		ShotsNextAt = FPlatformTime::Seconds() + 1.0;
	}
	++ShotsStep;
	return true;
}

void AHoldoverPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ShotsTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ShotsTicker);
		ShotsTicker.Reset();
	}
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		if (Menu.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		}
		if (FrameRate.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(FrameRate.ToSharedRef());
		}
	}
	if (Menu.IsValid())
	{
		if (UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get())
		{
			Settings->SaveSettings();
		}
	}
	Menu.Reset();
	FrameRate.Reset();
	Super::EndPlay(EndPlayReason);
}

void AHoldoverPlayerController::OpenMenu()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Menu.IsValid() || !Viewport)
	{
		return;
	}
	if (AHoldoverCharacter* Char = Cast<AHoldoverCharacter>(GetPawn()))
	{
		Char->ReleaseHeldInputs(); // no trigger or rack left held down under the menu
	}
	SetPause(true);

	Menu = SNew(SHoldoverPauseMenu).Controller(this);
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), MenuZOrder);

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Menu);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	SetShowMouseCursor(true);
}

void AHoldoverPlayerController::CloseMenu()
{
	if (!Menu.IsValid())
	{
		return;
	}
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
	}
	Menu.Reset();

	if (UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get())
	{
		Settings->SaveSettings();
	}
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	SetPause(false);
}

void AHoldoverPlayerController::ResetRangeFromMenu()
{
	CloseMenu();
	// Exactly what the reset key does: the character refills its pouches and guns, and asks the game mode to clear the range.
	if (AHoldoverCharacter* Char = Cast<AHoldoverCharacter>(GetPawn()))
	{
		Char->ResetLoadout();
	}
	else if (AHoldoverGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AHoldoverGameMode>() : nullptr)
	{
		GM->ResetRange();
	}
}

void AHoldoverPlayerController::QuitFromMenu()
{
	if (UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get())
	{
		Settings->SaveSettings();
	}
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}
