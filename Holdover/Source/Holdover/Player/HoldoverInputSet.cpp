#include "Player/HoldoverInputSet.h"

#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"
#include "Settings/HoldoverUserSettings.h"

UInputAction* UHoldoverInputSet::MakeAction(const TCHAR* Name, bool bAxis2D)
{
	UInputAction* A = NewObject<UInputAction>(this, FName(Name));
	A->ValueType = bAxis2D ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;
	return A;
}

void UHoldoverInputSet::Build()
{
	Move = MakeAction(TEXT("IA_Move"), true);
	Look = MakeAction(TEXT("IA_Look"), true);
	Jog = MakeAction(TEXT("IA_Jog"), false);
	Trigger = MakeAction(TEXT("IA_Trigger"), false);
	Aim = MakeAction(TEXT("IA_Aim"), false);
	Rack = MakeAction(TEXT("IA_Rack"), false);
	SlideStop = MakeAction(TEXT("IA_SlideStop"), false);
	MagDrop = MakeAction(TEXT("IA_MagDrop"), false);
	MagStow = MakeAction(TEXT("IA_MagStow"), false);
	MagInsert = MakeAction(TEXT("IA_MagInsert"), false);
	MagCheck = MakeAction(TEXT("IA_MagCheck"), false);
	PressCheck = MakeAction(TEXT("IA_PressCheck"), false);
	Safety = MakeAction(TEXT("IA_Safety"), false);
	Interact = MakeAction(TEXT("IA_Interact"), false);
	SelectPistol = MakeAction(TEXT("IA_SelectPistol"), false);
	SelectRifle = MakeAction(TEXT("IA_SelectRifle"), false);
	Select1911 = MakeAction(TEXT("IA_Select1911"), false);
	SelectFAL = MakeAction(TEXT("IA_SelectFAL"), false);
	SelectAR = MakeAction(TEXT("IA_SelectAR"), false);
	SelectM16 = MakeAction(TEXT("IA_SelectM16"), false);
	SelectG17 = MakeAction(TEXT("IA_SelectG17"), false);
	SelectMosin = MakeAction(TEXT("IA_SelectMosin"), false);
	SelectSKS = MakeAction(TEXT("IA_SelectSKS"), false);
	SelectLever = MakeAction(TEXT("IA_SelectLever"), false);
	ResetRange = MakeAction(TEXT("IA_ResetRange"), false);
	Reload = MakeAction(TEXT("IA_Reload"), false);
	Menu = MakeAction(TEXT("IA_Menu"), false);

	RebuildContexts();
}

void UHoldoverInputSet::RebuildContexts()
{
	// New objects each time: a context already handed to the input subsystem is never edited in place.
	const UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get();
	ManualContext = NewObject<UInputMappingContext>(this, MakeUniqueObjectName(this, UInputMappingContext::StaticClass(), TEXT("IMC_Manual")));
	AssistedContext = NewObject<UInputMappingContext>(this, MakeUniqueObjectName(this, UInputMappingContext::StaticClass(), TEXT("IMC_Assisted")));
	MapCommon(ManualContext, Settings, false);
	MapCommon(AssistedContext, Settings, true);
}

UInputMappingContext* UHoldoverInputSet::GetActiveContext() const
{
	const UHoldoverUserSettings* Settings = UHoldoverUserSettings::Get();
	return (Settings && Settings->bAssistedMode) ? AssistedContext : ManualContext;
}

void UHoldoverInputSet::MapBinding(UInputMappingContext* C, const UHoldoverUserSettings* Settings, FName Binding, UInputAction* Action)
{
	for (int32 Slot = 0; Slot < 2; ++Slot)
	{
		const FKey Key = Settings ? Settings->GetKey(Binding, Slot) : EKeys::Invalid;
		if (Key.IsValid())
		{
			C->MapKey(Action, Key);
		}
	}
}

void UHoldoverInputSet::MapCommon(UInputMappingContext* C, const UHoldoverUserSettings* Settings, bool bAssisted)
{
	// Walking: the move action's X is right, Y is forward. Each direction can have two keys.
	for (int32 Slot = 0; Slot < 2; ++Slot)
	{
		const FKey Forward = Settings->GetKey(TEXT("MoveForward"), Slot);
		const FKey Back = Settings->GetKey(TEXT("MoveBack"), Slot);
		const FKey Left = Settings->GetKey(TEXT("MoveLeft"), Slot);
		const FKey Right = Settings->GetKey(TEXT("MoveRight"), Slot);
		if (Forward.IsValid())
		{
			FEnhancedActionKeyMapping& W = C->MapKey(Move, Forward);
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(this);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			W.Modifiers.Add(Swizzle);
		}
		if (Back.IsValid())
		{
			FEnhancedActionKeyMapping& S = C->MapKey(Move, Back);
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(this);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			S.Modifiers.Add(Swizzle);
			S.Modifiers.Add(NewObject<UInputModifierNegate>(this));
		}
		if (Right.IsValid())
		{
			C->MapKey(Move, Right);
		}
		if (Left.IsValid())
		{
			FEnhancedActionKeyMapping& A = C->MapKey(Move, Left);
			A.Modifiers.Add(NewObject<UInputModifierNegate>(this));
		}
	}

	// Mouse: X turns, Y looks up and down (mouse forward = look up). Invert and speed are applied by the character.
	{
		FEnhancedActionKeyMapping& M = C->MapKey(Look, EKeys::Mouse2D);
		UInputModifierNegate* NegY = NewObject<UInputModifierNegate>(this);
		NegY->bX = false;
		NegY->bY = true;
		NegY->bZ = false;
		M.Modifiers.Add(NegY);
	}

	MapBinding(C, Settings, TEXT("Jog"), Jog);
	MapBinding(C, Settings, TEXT("Trigger"), Trigger);
	MapBinding(C, Settings, TEXT("Aim"), Aim);
	MapBinding(C, Settings, TEXT("Rack"), Rack);
	MapBinding(C, Settings, TEXT("SlideStop"), SlideStop);
	MapBinding(C, Settings, TEXT("MagDrop"), MagDrop);
	MapBinding(C, Settings, TEXT("MagStow"), MagStow);
	// Assisted mode: the "magazine in" key does the whole reload.
	MapBinding(C, Settings, TEXT("MagInsert"), bAssisted ? Reload.Get() : MagInsert.Get());
	MapBinding(C, Settings, TEXT("MagCheck"), MagCheck);
	MapBinding(C, Settings, TEXT("PressCheck"), PressCheck);
	MapBinding(C, Settings, TEXT("Safety"), Safety);
	MapBinding(C, Settings, TEXT("Interact"), Interact);
	MapBinding(C, Settings, TEXT("Gun1"), SelectPistol);
	MapBinding(C, Settings, TEXT("Gun2"), SelectRifle);
	MapBinding(C, Settings, TEXT("Gun3"), Select1911);
	MapBinding(C, Settings, TEXT("Gun4"), SelectFAL);
	MapBinding(C, Settings, TEXT("Gun5"), SelectAR);
	MapBinding(C, Settings, TEXT("Gun6"), SelectM16);
	MapBinding(C, Settings, TEXT("Gun7"), SelectG17);
	MapBinding(C, Settings, TEXT("Gun8"), SelectMosin);
	MapBinding(C, Settings, TEXT("Gun9"), SelectSKS);
	MapBinding(C, Settings, TEXT("Gun10"), SelectLever);
	MapBinding(C, Settings, TEXT("ResetRange"), ResetRange);
	MapBinding(C, Settings, TEXT("Menu"), Menu);
}
