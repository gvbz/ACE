#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/**
 * New interface, automation build C (gvbz, 2026-12-06 and 2026-12-07; Automation_Set_Plan "Build C"): the options of the three recovery
 * functions (Health Recovery, Stamina Recovery, Mana Recovery), with no Slate and no client, so they can be tested alone.
 * - Combat Threshold (in a fight) and Non-Combat Threshold (not in a fight): 5 to 95% in steps of 5. Emergency Below (Health Recovery
 *   only): 0 to 95% in steps of 5, 0 turns it off.
 * - Recovery Priority: an ordered list of the function's methods, each on or off. Health Recovery has two lists, Normal and Emergency,
 *   each with its own order and on and off states; the others have one (Normal).
 * - The options are the slot's own (PersonalUIShortcuts::FSlot::Recovery), kept per character with it ("recovery" in the slot's file).
 */
namespace PersonalUIRecovery
{
	/** The vital a recovery function restores; the order of the queue (health, then stamina, then mana). */
	enum class EVital : uint8
	{
		Health,
		Stamina,
		Mana,
		Count,
	};
	inline constexpr int32 NumVitals = int32(EVital::Count);
	/** "Health", "Stamina", "Mana" (the warning's word). */
	const TCHAR* VitalName(EVital Vital);
	/** "Health Recovery", "Stamina Recovery", "Mana Recovery". */
	const TCHAR* FunctionName(EVital Vital);
	/** The game's BoosterEnum of a kit or a food (ACE's PropertyAttribute2nd): 1 or 2 health, 3 or 4 stamina, 5 or 6 mana; unset for others. */
	TOptional<EVital> VitalOfBooster(int32 Booster);

	/** The methods; which ones a function has, and their names, depend on its vital. */
	enum class EMethod : uint8
	{
		/** Healing Kit, Stamina Kit, Mana Kit. */
		Kit,
		StaminaToHealth,
		ManaToHealth,
		HealSelf,
		RevitalizeSelf,
		StaminaToMana,
		/** Food or Potion. */
		Food,
		Count,
	};
	/** "Healing Kit" (or "Stamina Kit", "Mana Kit" by the vital), "Stamina to Health", ..., "Food or Potion". */
	const TCHAR* MethodName(EMethod Method, EVital Vital);
	/** The file's word: "kit", "stamina_to_health", ..., "food". */
	const TCHAR* MethodKey(EMethod Method);
	TOptional<EMethod> MethodFromKey(const FString& Key);
	/** A spell method (the highest level of its Self spell the character knows). */
	bool IsSpell(EMethod Method);
	/** The function's methods in their first order (the Normal list). */
	TArray<EMethod> MethodsOf(EVital Vital);

	struct FMethodState
	{
		EMethod Method = EMethod::Kit;
		bool bOn = true;
		bool operator==(const FMethodState& Other) const { return Method == Other.Method && bOn == Other.bOn; }
	};

	/** Which list Recovery Priority shows (Health Recovery's radio buttons). */
	enum class EList : uint8
	{
		Normal,
		Emergency,
	};
	/** "Normal", "Emergency". */
	const TCHAR* ListName(EList List);

	inline constexpr int32 ThresholdMin = 5;
	inline constexpr int32 ThresholdMax = 95;
	inline constexpr int32 EmergencyMin = 0;
	inline constexpr int32 ThresholdStep = 5;

	struct FOptions
	{
		int32 Combat = 45;
		int32 NonCombat = 45;
		/** Health Recovery only; 0: off. */
		int32 Emergency = 0;
		TArray<FMethodState> Normal;
		/** Health Recovery only (empty for the others). */
		TArray<FMethodState> Urgent;
		bool operator==(const FOptions& Other) const;
		bool operator!=(const FOptions& Other) const { return !(*this == Other); }
		const TArray<FMethodState>& ListOf(EList List) const { return List == EList::Emergency ? Urgent : Normal; }
		TArray<FMethodState>& ListOf(EList List) { return List == EList::Emergency ? Urgent : Normal; }
	};
	/** The first values: Health 45, 45, 15; Stamina 45, 45; Mana 30, 45; the lists in the first order, all on but the Emergency list's Healing Kit. */
	FOptions Defaults(EVital Vital);
	/** Health Recovery has Emergency Below and the second list. */
	bool HasEmergency(EVital Vital);
	/** A threshold to its range in steps of 5. */
	int32 SnapThreshold(int32 Value, bool bEmergency);
	/**
	 * As read from a file: values snapped to their ranges; each list holds every method of the function once (an unknown or repeated one
	 * dropped, a missing one added at the end, on); a function with no second list has none. Problems: what was changed.
	 */
	void Normalize(FOptions& Options, EVital Vital, TArray<FString>* Problems = nullptr);

	// --- Recovery Priority's three buttons ---------------------------------------------------------------------------------------------
	bool CanMoveUp(const TArray<FMethodState>& List, int32 Index);
	bool CanMoveDown(const TArray<FMethodState>& List, int32 Index);
	/** The row one up (or down); false when it cannot move. */
	bool MoveUp(TArray<FMethodState>& List, int32 Index);
	bool MoveDown(TArray<FMethodState>& List, int32 Index);
	bool Toggle(TArray<FMethodState>& List, int32 Index);

	// --- The file -----------------------------------------------------------------------------------------------------------------------
	/** {"combat":45,"non_combat":45,"emergency":15,"normal":[{"method":"kit","on":true},...],"emergency_list":[...]}. */
	TSharedRef<FJsonObject> ToJson(const FOptions& Options, EVital Vital);
	/** Missing fields read as the first values; then Normalize. */
	FOptions FromJson(const TSharedPtr<FJsonObject>& Json, EVital Vital, TArray<FString>* Problems = nullptr);
	/** "45/45/15 normal [kit on, ...] emergency [...]" for the log. */
	FString Describe(const FOptions& Options, EVital Vital);

	// --- Recovery Items' kinds ---------------------------------------------------------------------------------------------------------
	/** What a Recovery Items row is (FListItem::Role): a caster stands for itself, a kit or food for its whole class. */
	enum class ERole : uint8
	{
		None,
		Caster,
		Kit,
		Food,
	};
	/** "Caster", "Kit", "Food or Potion" (the row's grey word). */
	const TCHAR* RoleName(ERole Role);
}
