#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "HoldoverUserSettings.generated.h"

/** The graphics presets in the settings menu. All of them aim at 1920x1080. */
UENUM()
enum class EHoldoverGraphicsPreset : uint8
{
	Low,
	Medium,
	High,
	Ultra,
	Custom,
};

/** What the assisted reload does with a magazine that still has rounds in it. */
UENUM()
enum class EHoldoverPartialMag : uint8
{
	KeepInPouch, // stowed in the pouch, like a tactical reload
	Drop,        // dropped on the ground, like a speed reload
};

/** One rebindable action and its keys, as saved in GameUserSettings.ini. */
USTRUCT()
struct FHoldoverSavedBinding
{
	GENERATED_BODY()

	UPROPERTY(Config)
	FName Action;

	UPROPERTY(Config)
	FKey Primary;

	UPROPERTY(Config)
	FKey Secondary;
};

/** A rebindable action as the controls page lists it. */
struct FHoldoverBindingInfo
{
	FName Action;
	FText Name;
	FText Section;
	FText Description;
	FKey DefaultPrimary;
	FKey DefaultSecondary;
	/** The primary key can't be changed (Esc always opens the menu). */
	bool bPrimaryLocked = false;
};

/** The quality levels a graphics preset sets (0 low ... 3 epic), plus the render scale in percent. */
struct FHoldoverQualityLevels
{
	int32 ViewDistance = 3;
	int32 AntiAliasing = 3;
	int32 Shadows = 3;
	int32 GlobalIllumination = 3;
	int32 Reflections = 3;
	int32 PostProcess = 3;
	int32 Textures = 3;
	int32 Effects = 3;
	int32 Foliage = 3;
	int32 Shading = 3;
	float RenderScale = 0.f; // 0 = Auto: Unreal's own choice for the resolution (about 73% at 1080p), as the game has always run

	bool operator==(const FHoldoverQualityLevels& O) const;
};

DECLARE_MULTICAST_DELEGATE(FOnHoldoverSettingsChanged);

/**
 * Every player setting: the engine's display and quality settings plus Holdover's own (control mode, field of view,
 * mouse, gun sway, volumes, key bindings). Saved to Saved/Config/<Platform>/GameUserSettings.ini.
 * Set as the engine's GameUserSettingsClassName in DefaultEngine.ini. The settings menu (UI/) edits it.
 */
UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class HOLDOVER_API UHoldoverUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	/** The settings object (never null once the engine is up). */
	static UHoldoverUserSettings* Get();

	virtual void SetToDefaults() override;
	virtual void ApplyNonResolutionSettings() override;
	virtual void LoadSettings(bool bForceReload = false) override;

	/** Applies Holdover's own extras (volumes, brightness, motion blur) and tells listeners. Cheap; call after any change. */
	void ApplyHoldoverSettings();

	/** Tells the character, the input and the menu that something changed (without saving). */
	void NotifyChanged() { OnChanged.Broadcast(); }

	FOnHoldoverSettingsChanged OnChanged;

	// ---------- Gameplay ----------

	/** false = full manual (every step its own key), true = assisted (one key reloads). */
	UPROPERTY(Config)
	bool bAssistedMode = false;

	/** Assisted reload: what happens to a magazine that still has rounds. */
	UPROPERTY(Config)
	EHoldoverPartialMag AssistPartialMag = EHoldoverPartialMag::KeepInPouch;

	/** Assisted reload: drop the slide or bolt after the new magazine is in, when it was locked open. */
	UPROPERTY(Config)
	bool bAssistReleaseSlide = true;

	/** Horizontal field of view in degrees. */
	UPROPERTY(Config)
	float FieldOfView = 90.f;

	UPROPERTY(Config)
	float MouseSensitivity = 0.5f;

	/** Share of the mouse speed kept while aiming down the sights (1 = same as hip). */
	UPROPERTY(Config)
	float AimSensitivity = 1.f;

	UPROPERTY(Config)
	bool bInvertMouseY = false;

	/** How much the gun trails your view and moves with your body (0 = none, 1 = normal, 2 = heavy). */
	UPROPERTY(Config)
	float SwayStrength = 1.f;

	// ---------- Audio (0..1) ----------

	UPROPERTY(Config) float MasterVolume = 1.f;
	UPROPERTY(Config) float GunshotVolume = 1.f;
	UPROPERTY(Config) float HandlingVolume = 1.f;
	UPROPERTY(Config) float BrassVolume = 1.f;
	UPROPERTY(Config) float AmbienceVolume = 1.f;

	/** Volume while the game window is in the background (0 = muted). */
	UPROPERTY(Config) float BackgroundVolume = 0.f;

	// ---------- Graphics extras ----------

	/** Which preset the quality levels came from (Custom once any single level is changed). */
	UPROPERTY(Config)
	EHoldoverGraphicsPreset GraphicsPreset = EHoldoverGraphicsPreset::Ultra;

	UPROPERTY(Config)
	bool bMotionBlur = true;

	/** Display gamma (2.2 = as made). */
	UPROPERTY(Config)
	float Brightness = 2.2f;

	/** Small frame rate readout in the top right corner. */
	UPROPERTY(Config)
	bool bShowFrameRate = false;

	// ---------- Graphics presets ----------

	static FHoldoverQualityLevels PresetLevels(EHoldoverGraphicsPreset Preset);
	FHoldoverQualityLevels GetQualityLevels() const;
	void SetQualityLevels(const FHoldoverQualityLevels& Levels);
	/** Sets every quality level from a preset and applies it. */
	void ApplyGraphicsPreset(EHoldoverGraphicsPreset Preset);
	/** The preset that matches the current levels, or Custom. */
	EHoldoverGraphicsPreset MatchPreset() const;
	/** Render scale in percent of the output resolution (TSR upscales the rest); 0 = Auto (Unreal's own choice). */
	float GetRenderScale() const;
	void SetRenderScale(float Percent);

	// ---------- Key bindings ----------

	/** Every rebindable action, in menu order. */
	static const TArray<FHoldoverBindingInfo>& BindingInfos();
	static const FHoldoverBindingInfo* FindBindingInfo(FName Action);

	/** The key for an action (Slot 0 = primary, 1 = alternate); EKeys::Invalid when none. */
	FKey GetKey(FName Action, int32 Slot) const;

	/**
	 * Binds a key. If another action used that key, it gets this action's old key instead (a swap), and its name is
	 * returned in OutSwappedWith. Returns false when the key can't be used (reserved for the menu).
	 */
	bool SetKey(FName Action, int32 Slot, const FKey& Key, FName& OutSwappedWith);
	void ClearKey(FName Action, int32 Slot);
	void ResetBindings();
	/** Goes up by one each time a key changes, so the input can tell when to rebuild. */
	int32 GetBindingsRevision() const { return BindingsRevision; }

	/** Keys the menu keeps for itself (Esc). */
	static bool IsReservedKey(const FKey& Key);
	/** Which action (and slot) uses a key, if any. */
	bool FindKeyUser(const FKey& Key, FName& OutAction, int32& OutSlot) const;

	// ---------- Defaults per page ----------

	void ResetGameplay();
	void ResetAudio();
	void ResetGraphicsExtras();

private:
	UPROPERTY(Config)
	TArray<FHoldoverSavedBinding> KeyBindings;

	/** Bumped when the saved layout changes in a way old files need fixing for. */
	UPROPERTY(Config)
	int32 HoldoverSettingsVersion = 0;

	int32 BindingsRevision = 0;

	FHoldoverSavedBinding* FindSaved(FName Action);
	const FHoldoverSavedBinding* FindSaved(FName Action) const;
	void FillMissingBindings();
};
