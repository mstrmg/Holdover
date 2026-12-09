#include "Settings/HoldoverUserSettings.h"

#include "Holdover.h"
#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"

#define LOCTEXT_NAMESPACE "HoldoverSettings"

namespace
{
	// Bump when the saved bindings need fixing up for a new layout.
	constexpr int32 CurrentSettingsVersion = 1;

	FHoldoverBindingInfo Bind(const TCHAR* Action, FText Section, FText Name, FText Description, FKey Primary, FKey Secondary = EKeys::Invalid)
	{
		FHoldoverBindingInfo I;
		I.Action = FName(Action);
		I.Section = MoveTemp(Section);
		I.Name = MoveTemp(Name);
		I.Description = MoveTemp(Description);
		I.DefaultPrimary = Primary;
		I.DefaultSecondary = Secondary;
		return I;
	}
}

bool FHoldoverQualityLevels::operator==(const FHoldoverQualityLevels& O) const
{
	return ViewDistance == O.ViewDistance && AntiAliasing == O.AntiAliasing && Shadows == O.Shadows
		&& GlobalIllumination == O.GlobalIllumination && Reflections == O.Reflections && PostProcess == O.PostProcess
		&& Textures == O.Textures && Effects == O.Effects && Foliage == O.Foliage && Shading == O.Shading
		&& FMath::IsNearlyEqual(RenderScale, O.RenderScale, 0.5f);
}

UHoldoverUserSettings* UHoldoverUserSettings::Get()
{
	if (GEngine)
	{
		if (UHoldoverUserSettings* S = Cast<UHoldoverUserSettings>(GEngine->GetGameUserSettings()))
		{
			return S;
		}
	}
	// GameUserSettingsClassName is missing from DefaultEngine.ini: keep a private copy so the game still works.
	static TObjectPtr<UHoldoverUserSettings> Fallback;
	if (!Fallback)
	{
		UE_LOG(LogHoldover, Warning, TEXT("GameUserSettingsClassName is not HoldoverUserSettings; settings will not be saved."));
		Fallback = NewObject<UHoldoverUserSettings>(GetTransientPackage(), TEXT("HoldoverUserSettingsFallback"));
		Fallback->AddToRoot();
		Fallback->LoadSettings(true);
	}
	return Fallback;
}

void UHoldoverUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	ResetGameplay();
	ResetAudio();
	ResetGraphicsExtras();
	ResetBindings();
	// The look the forest was tuned with: every quality level at its top (Ultra), full 1080p.
	SetQualityLevels(PresetLevels(EHoldoverGraphicsPreset::Ultra));
	GraphicsPreset = EHoldoverGraphicsPreset::Ultra;
	SetScreenResolution(FIntPoint(1920, 1080));
	SetFrameRateLimit(60.f);
}

void UHoldoverUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);

	FieldOfView = FMath::Clamp(FieldOfView, 70.f, 110.f);
	MouseSensitivity = FMath::Clamp(MouseSensitivity, 0.05f, 3.f);
	AimSensitivity = FMath::Clamp(AimSensitivity, 0.2f, 1.5f);
	SwayStrength = FMath::Clamp(SwayStrength, 0.f, 2.f);
	Brightness = FMath::Clamp(Brightness, 1.6f, 2.8f);
	for (float* V : { &MasterVolume, &GunshotVolume, &HandlingVolume, &BrassVolume, &AmbienceVolume, &BackgroundVolume })
	{
		*V = FMath::Clamp(*V, 0.f, 1.f);
	}

	FillMissingBindings();
	++BindingsRevision;
	HoldoverSettingsVersion = CurrentSettingsVersion;
}

void UHoldoverUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();
	ApplyHoldoverSettings();
}

void UHoldoverUserSettings::ApplyHoldoverSettings()
{
	// Master volume on every audio device (the editor runs one per play window).
	if (GEngine)
	{
		if (FAudioDeviceManager* Devices = GEngine->GetAudioDeviceManager())
		{
			const float Master = MasterVolume;
			Devices->IterateOverAllDevices([Master](Audio::FDeviceId, FAudioDevice* Device)
			{
				if (Device)
				{
					Device->SetTransientPrimaryVolume(Master);
				}
			});
		}
		GEngine->DisplayGamma = Brightness;
	}
	FApp::SetUnfocusedVolumeMultiplier(BackgroundVolume);

	// Motion blur: off, or what the post-process quality level would give.
	if (IConsoleVariable* Blur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		static const int32 BlurPerLevel[4] = { 0, 3, 3, 4 };
		const int32 Level = FMath::Clamp(GetPostProcessingQuality(), 0, 3);
		Blur->Set(bMotionBlur ? BlurPerLevel[Level] : 0, ECVF_SetByGameSetting);
	}

	OnChanged.Broadcast();
}

// ---------------------------------------------------------------------------------------------------------------------
// Graphics presets

FHoldoverQualityLevels UHoldoverUserSettings::PresetLevels(EHoldoverGraphicsPreset Preset)
{
	FHoldoverQualityLevels L;
	switch (Preset)
	{
	case EHoldoverGraphicsPreset::Low:
		// Every level at its lowest: no Lumen (flat sky light), short draw distance, thin forest, 50% render scale.
		L.ViewDistance = 0; L.AntiAliasing = 0; L.Shadows = 0; L.GlobalIllumination = 0; L.Reflections = 0;
		L.PostProcess = 0; L.Textures = 0; L.Effects = 0; L.Foliage = 0; L.Shading = 0; L.RenderScale = 50.f;
		break;
	case EHoldoverGraphicsPreset::Medium:
		// Medium levels, but Lumen kept at High (without it the forest goes flat) and High textures; 67% render scale.
		L.ViewDistance = 1; L.AntiAliasing = 1; L.Shadows = 1; L.GlobalIllumination = 2; L.Reflections = 1;
		L.PostProcess = 1; L.Textures = 2; L.Effects = 1; L.Foliage = 1; L.Shading = 1; L.RenderScale = 67.f;
		break;
	case EHoldoverGraphicsPreset::High:
		// High levels with full textures, render scale left to Unreal (Auto) like Ultra.
		L.ViewDistance = 2; L.AntiAliasing = 2; L.Shadows = 2; L.GlobalIllumination = 2; L.Reflections = 2;
		L.PostProcess = 2; L.Textures = 3; L.Effects = 2; L.Foliage = 2; L.Shading = 2; L.RenderScale = 0.f;
		break;
	case EHoldoverGraphicsPreset::Ultra:
	case EHoldoverGraphicsPreset::Custom:
	default:
		break; // everything at 3, render scale Auto: exactly how the game has always looked
	}
	return L;
}

FHoldoverQualityLevels UHoldoverUserSettings::GetQualityLevels() const
{
	FHoldoverQualityLevels L;
	L.ViewDistance = GetViewDistanceQuality();
	L.AntiAliasing = GetAntiAliasingQuality();
	L.Shadows = GetShadowQuality();
	L.GlobalIllumination = GetGlobalIlluminationQuality();
	L.Reflections = GetReflectionQuality();
	L.PostProcess = GetPostProcessingQuality();
	L.Textures = GetTextureQuality();
	L.Effects = GetVisualEffectQuality();
	L.Foliage = GetFoliageQuality();
	L.Shading = GetShadingQuality();
	L.RenderScale = GetRenderScale();
	return L;
}

void UHoldoverUserSettings::SetQualityLevels(const FHoldoverQualityLevels& L)
{
	SetViewDistanceQuality(L.ViewDistance);
	SetAntiAliasingQuality(L.AntiAliasing);
	SetShadowQuality(L.Shadows);
	SetGlobalIlluminationQuality(L.GlobalIllumination);
	SetReflectionQuality(L.Reflections);
	SetPostProcessingQuality(L.PostProcess);
	SetTextureQuality(L.Textures);
	SetVisualEffectQuality(L.Effects);
	SetFoliageQuality(L.Foliage);
	SetShadingQuality(L.Shading);
	SetRenderScale(L.RenderScale);
}

void UHoldoverUserSettings::ApplyGraphicsPreset(EHoldoverGraphicsPreset Preset)
{
	if (Preset == EHoldoverGraphicsPreset::Custom)
	{
		GraphicsPreset = EHoldoverGraphicsPreset::Custom;
		return;
	}
	SetQualityLevels(PresetLevels(Preset));
	GraphicsPreset = Preset;
	ApplyNonResolutionSettings();
}

EHoldoverGraphicsPreset UHoldoverUserSettings::MatchPreset() const
{
	const FHoldoverQualityLevels Now = GetQualityLevels();
	for (EHoldoverGraphicsPreset P : { EHoldoverGraphicsPreset::Low, EHoldoverGraphicsPreset::Medium, EHoldoverGraphicsPreset::High, EHoldoverGraphicsPreset::Ultra })
	{
		if (PresetLevels(P) == Now)
		{
			return P;
		}
	}
	return EHoldoverGraphicsPreset::Custom;
}

float UHoldoverUserSettings::GetRenderScale() const
{
	float Normalized = 1.f, Value = 100.f, MinValue = 0.f, MaxValue = 100.f;
	const_cast<UHoldoverUserSettings*>(this)->GetResolutionScaleInformationEx(Normalized, Value, MinValue, MaxValue);
	// 0 (what a fresh install stores) is Auto: Unreal picks the share itself (about 73% at 1080p, upscaled by TSR).
	return Value > 1.f ? FMath::Clamp(Value, 50.f, 100.f) : 0.f;
}

void UHoldoverUserSettings::SetRenderScale(float Percent)
{
	if (Percent <= 1.f)
	{
		// Back to Auto: store 0 like a fresh install and hand the screen percentage back to Unreal's own default.
		ScalabilityQuality.ResolutionQuality = 0.f;
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
		{
			CVar->Set(0.f, ECVF_SetByScalability);
		}
		return;
	}
	SetResolutionScaleValueEx(FMath::Clamp(Percent, 50.f, 100.f));
}

// ---------------------------------------------------------------------------------------------------------------------
// Key bindings

const TArray<FHoldoverBindingInfo>& UHoldoverUserSettings::BindingInfos()
{
	static TArray<FHoldoverBindingInfo> Infos;
	if (Infos.Num() > 0)
	{
		return Infos;
	}
	const FText Move = LOCTEXT("SecMove", "Moving");
	const FText Gun = LOCTEXT("SecGun", "Shooting and the action");
	const FText Mags = LOCTEXT("SecMags", "Magazines and checks");
	const FText Guns = LOCTEXT("SecGuns", "Guns and the range");

	Infos.Add(Bind(TEXT("MoveForward"), Move, LOCTEXT("MoveForward", "Walk forward"), LOCTEXT("MoveForwardD", "Walk forward."), EKeys::W));
	Infos.Add(Bind(TEXT("MoveBack"), Move, LOCTEXT("MoveBack", "Walk back"), LOCTEXT("MoveBackD", "Step backwards."), EKeys::S));
	Infos.Add(Bind(TEXT("MoveLeft"), Move, LOCTEXT("MoveLeft", "Step left"), LOCTEXT("MoveLeftD", "Side-step to the left."), EKeys::A));
	Infos.Add(Bind(TEXT("MoveRight"), Move, LOCTEXT("MoveRight", "Step right"), LOCTEXT("MoveRightD", "Side-step to the right."), EKeys::D));
	Infos.Add(Bind(TEXT("Jog"), Move, LOCTEXT("Jog", "Jog (hold)"), LOCTEXT("JogD", "Hold to jog instead of walking. You always walk slowly while aiming."), EKeys::LeftShift));

	Infos.Add(Bind(TEXT("Trigger"), Gun, LOCTEXT("Trigger", "Trigger"), LOCTEXT("TriggerD", "Press the trigger. Hold it for full auto when a rifle's selector is on auto. The trigger has to be let go to reset between shots."), EKeys::LeftMouseButton));
	Infos.Add(Bind(TEXT("Aim"), Gun, LOCTEXT("Aim", "Aim (hold)"), LOCTEXT("AimD", "Hold to bring the sights up to your eye. Let go to lower the gun."), EKeys::RightMouseButton));
	Infos.Add(Bind(TEXT("Rack"), Gun, LOCTEXT("Rack", "Rack the slide / charging handle"), LOCTEXT("RackD", "Tap to work the slide or charging handle all the way. Hold to keep it at the rear and let go to send it forward. On a locked-open slide it slingshots it. Racking a loaded gun throws out the live round."), EKeys::R));
	Infos.Add(Bind(TEXT("SlideStop"), Gun, LOCTEXT("SlideStop", "Slide stop / bolt release"), LOCTEXT("SlideStopD", "Slide locked open: drops it forward and chambers a round. While you hold the slide back with Rack: locks it open."), EKeys::T));
	Infos.Add(Bind(TEXT("Safety"), Gun, LOCTEXT("Safety", "Safety / selector"), LOCTEXT("SafetyD", "Pistols: safety (or decocker) on and off. Rifles: steps the selector through safe, auto and semi."), EKeys::V));

	Infos.Add(Bind(TEXT("MagDrop"), Mags, LOCTEXT("MagDrop", "Drop the magazine"), LOCTEXT("MagDropD", "Press the release and let the magazine fall. It stays on the ground with whatever rounds it had."), EKeys::Q));
	Infos.Add(Bind(TEXT("MagStow"), Mags, LOCTEXT("MagStow", "Stow the magazine"), LOCTEXT("MagStowD", "Pull the magazine out and put it back in the belt pouch (a retention reload). It goes to the back of the pouch."), EKeys::G));
	Infos.Add(Bind(TEXT("MagInsert"), Mags, LOCTEXT("MagInsert", "Magazine in  (assisted: reload)"), LOCTEXT("MagInsertD", "Full manual: take a magazine from the pouch and seat it (the gun must be empty of a magazine).\nAssisted mode: the whole reload on this one key: the old magazine comes out, a fresh one goes in and, if you choose so on the Gameplay page, the slide is dropped. Racking a fresh gun and clearing jams stay manual."), EKeys::E));
	Infos.Add(Bind(TEXT("MagCheck"), Mags, LOCTEXT("MagCheck", "Magazine check (hold)"), LOCTEXT("MagCheckD", "Hold to pull the magazine part way and look at how many rounds are in it. There is no ammo counter on screen."), EKeys::C));
	Infos.Add(Bind(TEXT("PressCheck"), Mags, LOCTEXT("PressCheck", "Press check (hold)"), LOCTEXT("PressCheckD", "Hold to open the action a little and look into the chamber."), EKeys::X));
	Infos.Add(Bind(TEXT("Interact"), Mags, LOCTEXT("Interact", "Pick up"), LOCTEXT("InteractD", "Pick up what you are looking at: a dropped magazine (back to the pouch, rounds and all) or a live round."), EKeys::F));

	Infos.Add(Bind(TEXT("Gun1"), Guns, LOCTEXT("Gun1", "9 mm service pistol"), LOCTEXT("Gun1D", "Switch to the 9 mm double-action pistol. Each gun keeps its own magazine, chamber and slide state."), EKeys::One));
	Infos.Add(Bind(TEXT("Gun2"), Guns, LOCTEXT("Gun2", "7.62x39 rifle"), LOCTEXT("Gun2D", "Switch to the 7.62x39 rifle."), EKeys::Two));
	Infos.Add(Bind(TEXT("Gun3"), Guns, LOCTEXT("Gun3", ".45 single-action pistol"), LOCTEXT("Gun3D", "Switch to the .45 single-action pistol."), EKeys::Three));
	Infos.Add(Bind(TEXT("Gun4"), Guns, LOCTEXT("Gun4", "7.62x51 battle rifle"), LOCTEXT("Gun4D", "Switch to the 7.62x51 battle rifle."), EKeys::Four));
	Infos.Add(Bind(TEXT("Gun5"), Guns, LOCTEXT("Gun5", "5.56 carbine"), LOCTEXT("Gun5D", "Switch to the 5.56 carbine."), EKeys::Five));
	Infos.Add(Bind(TEXT("Gun6"), Guns, LOCTEXT("Gun6", "5.56 rifle, carry handle"), LOCTEXT("Gun6D", "Switch to the 5.56 rifle with the carry handle."), EKeys::Six));
	Infos.Add(Bind(TEXT("Gun7"), Guns, LOCTEXT("Gun7", "9 mm striker pistol"), LOCTEXT("Gun7D", "Switch to the 9 mm striker-fired pistol: no hammer and no safety lever, a light trigger."), EKeys::Seven));
	Infos.Add(Bind(TEXT("Gun8"), Guns, LOCTEXT("Gun8", "7.62x54R bolt-action rifle"), LOCTEXT("Gun8D", "Switch to the bolt-action rifle. Rack opens the bolt, rack again closes it; load clips with the bolt open."), EKeys::Eight));
	Infos.Add(Bind(TEXT("Gun9"), Guns, LOCTEXT("Gun9", "7.62x39 carbine, clip-fed"), LOCTEXT("Gun9D", "Switch to the clip-fed carbine. Its magazine is fixed: load stripper clips with the bolt open."), EKeys::Nine));
	Infos.Add(Bind(TEXT("Gun10"), Guns, LOCTEXT("Gun10", ".30-30 lever-action rifle"), LOCTEXT("Gun10D", "Switch to the lever-action rifle. Rack swings the lever down, rack again brings it up; rounds go in one at a time through the side gate."), EKeys::Zero));
	Infos.Add(Bind(TEXT("ResetRange"), Guns, LOCTEXT("ResetRange", "Reset the range"), LOCTEXT("ResetRangeD", "Refill the pouches, a fresh magazine in each gun with an empty chamber, fresh paper, fallen steel stood back up, the score cleared and the brass picked up."), EKeys::BackSpace));

	FHoldoverBindingInfo MenuInfo = Bind(TEXT("Menu"), Guns, LOCTEXT("Menu", "Open this menu"), LOCTEXT("MenuD", "Esc always opens the menu. You can set a second key; Tab is there by default because Esc stops the game when you play inside the Unreal editor."), EKeys::Escape, EKeys::Tab);
	MenuInfo.bPrimaryLocked = true;
	Infos.Add(MenuInfo);
	return Infos;
}

const FHoldoverBindingInfo* UHoldoverUserSettings::FindBindingInfo(FName Action)
{
	return BindingInfos().FindByPredicate([Action](const FHoldoverBindingInfo& I) { return I.Action == Action; });
}

FHoldoverSavedBinding* UHoldoverUserSettings::FindSaved(FName Action)
{
	return KeyBindings.FindByPredicate([Action](const FHoldoverSavedBinding& B) { return B.Action == Action; });
}

const FHoldoverSavedBinding* UHoldoverUserSettings::FindSaved(FName Action) const
{
	return KeyBindings.FindByPredicate([Action](const FHoldoverSavedBinding& B) { return B.Action == Action; });
}

void UHoldoverUserSettings::FillMissingBindings()
{
	// Drop saved actions that no longer exist, add new ones with their default keys.
	KeyBindings.RemoveAll([](const FHoldoverSavedBinding& B) { return FindBindingInfo(B.Action) == nullptr; });
	for (const FHoldoverBindingInfo& I : BindingInfos())
	{
		FHoldoverSavedBinding* B = FindSaved(I.Action);
		if (!B)
		{
			B = &KeyBindings.AddDefaulted_GetRef();
			B->Action = I.Action;
			B->Primary = I.DefaultPrimary;
			B->Secondary = I.DefaultSecondary;
		}
		if (I.bPrimaryLocked)
		{
			B->Primary = I.DefaultPrimary;
		}
	}
}

FKey UHoldoverUserSettings::GetKey(FName Action, int32 Slot) const
{
	if (const FHoldoverSavedBinding* B = FindSaved(Action))
	{
		return Slot == 0 ? B->Primary : B->Secondary;
	}
	if (const FHoldoverBindingInfo* I = FindBindingInfo(Action))
	{
		return Slot == 0 ? I->DefaultPrimary : I->DefaultSecondary;
	}
	return EKeys::Invalid;
}

bool UHoldoverUserSettings::IsReservedKey(const FKey& Key)
{
	return Key == EKeys::Escape;
}

bool UHoldoverUserSettings::FindKeyUser(const FKey& Key, FName& OutAction, int32& OutSlot) const
{
	if (!Key.IsValid())
	{
		return false;
	}
	for (const FHoldoverSavedBinding& B : KeyBindings)
	{
		if (B.Primary == Key) { OutAction = B.Action; OutSlot = 0; return true; }
		if (B.Secondary == Key) { OutAction = B.Action; OutSlot = 1; return true; }
	}
	return false;
}

bool UHoldoverUserSettings::SetKey(FName Action, int32 Slot, const FKey& Key, FName& OutSwappedWith)
{
	OutSwappedWith = NAME_None;
	FillMissingBindings();
	FHoldoverSavedBinding* B = FindSaved(Action);
	const FHoldoverBindingInfo* Info = FindBindingInfo(Action);
	if (!B || !Info || !Key.IsValid() || IsReservedKey(Key) || (Slot == 0 && Info->bPrimaryLocked))
	{
		return false;
	}
	FKey& Target = Slot == 0 ? B->Primary : B->Secondary;
	if (Target == Key)
	{
		return true;
	}
	const FKey Old = Target;

	FName OtherAction;
	int32 OtherSlot = 0;
	if (FindKeyUser(Key, OtherAction, OtherSlot))
	{
		FHoldoverSavedBinding* Other = FindSaved(OtherAction);
		const FHoldoverBindingInfo* OtherInfo = FindBindingInfo(OtherAction);
		if (Other && OtherInfo)
		{
			FKey& OtherKey = OtherSlot == 0 ? Other->Primary : Other->Secondary;
			// A locked key (the menu's Esc) never moves; it can't be the one found here since Esc is reserved.
			OtherKey = (OtherAction == Action) ? EKeys::Invalid : Old;
			OutSwappedWith = OtherAction;
		}
	}
	Target = Key;
	++BindingsRevision;
	// The same key in both slots of one action is pointless.
	if (B->Primary == B->Secondary)
	{
		B->Secondary = EKeys::Invalid;
	}
	return true;
}

void UHoldoverUserSettings::ClearKey(FName Action, int32 Slot)
{
	FHoldoverSavedBinding* B = FindSaved(Action);
	const FHoldoverBindingInfo* Info = FindBindingInfo(Action);
	if (!B || !Info || (Slot == 0 && Info->bPrimaryLocked))
	{
		return;
	}
	(Slot == 0 ? B->Primary : B->Secondary) = EKeys::Invalid;
	++BindingsRevision;
}

void UHoldoverUserSettings::ResetBindings()
{
	KeyBindings.Reset();
	FillMissingBindings();
	++BindingsRevision;
}

// ---------------------------------------------------------------------------------------------------------------------
// Page defaults

void UHoldoverUserSettings::ResetGameplay()
{
	bAssistedMode = false;
	AssistPartialMag = EHoldoverPartialMag::KeepInPouch;
	bAssistReleaseSlide = true;
	FieldOfView = 90.f;
	MouseSensitivity = 0.5f;
	AimSensitivity = 1.f;
	bInvertMouseY = false;
	SwayStrength = 1.f;
}

void UHoldoverUserSettings::ResetAudio()
{
	MasterVolume = 1.f;
	GunshotVolume = 1.f;
	HandlingVolume = 1.f;
	BrassVolume = 1.f;
	AmbienceVolume = 1.f;
	BackgroundVolume = 0.f;
}

void UHoldoverUserSettings::ResetGraphicsExtras()
{
	bMotionBlur = true;
	Brightness = 2.2f;
	bShowFrameRate = false;
}

#undef LOCTEXT_NAMESPACE
