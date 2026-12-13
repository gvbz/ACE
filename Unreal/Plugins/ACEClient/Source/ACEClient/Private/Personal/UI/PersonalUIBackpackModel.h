#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIWindowFrame.h"

class FJsonObject;
class UACEClientSubsystem;
struct FACEWorldObject;

/**
 * New interface, stage D2: what the Backpack page shows, with no Slate, so it can be tested on a made-up inventory with no
 * server. The page (PersonalUIBackpackPage.h) draws a snapshot; PersonalUIBackpack (PersonalUIBackpack.h) reads one from the
 * client a few times a second and hands it to the page when it differs from the one before.
 *
 * Where the values come from (the client's own inventory panel reads the same; it is told nothing either, it compares a hash
 * of the session's objects every frame, UACEUIGameplayBinder::HashInventoryOverlayState):
 * - Worn items: the session's objects with a wielded location that the player wields (FACESession::GetEquippedItems), put in
 *   the place whose equipment location they cover, as the binder's doll slot table does.
 * - Packs: the main backpack (the player), then the side packs in the session's order (GetPlayerPackGuids); each pack's
 *   items in the session's order (GetPackItemGuids) and its number of slots (ItemsCapacity; 102 and 24 when the server sent none).
 * - Burden: the player's encumbrance over buffed Strength * (150 + 30 per carrying augmentation), as the binder works it out.
 */
struct FPersonalUIBackpackItem
{
	/** 0: no item (an empty equipment place). */
	int32 Guid = 0;
	/** The one-line tooltip: what the client's retail tooltip shows there (a pack item: its name with its stack size; a worn item: its name). */
	FString Tip;
	/** The stack size drawn on the icon; 0 or 1: none. */
	int32 Count = 0;
	/** The icon as retail draws it: the underlay for the item's type, the icon, its overlay and its effects. */
	int32 IconId = 0;
	int32 OverlayId = 0;
	int32 UnderlayId = 0;
	int32 Effects = 0;
	int32 ItemType = 0;
	int32 Structure = 0;
	int32 MaxStructure = 0;
	/** Stage D3: the item's kind (Select All, joining a stack) and how many one stack holds (1 or 0: it does not stack). */
	int32 WeenieClass = 0;
	int32 MaxStack = 0;
	/** Stage D4: the material (salvage: Select All matches by material and by full or partial); 0: none. */
	int32 MaterialType = 0;
	/** Server windows run 2: retail's offered mark (in the sell list, the trade or the salvage queue), in its icon as retail draws it. */
	bool bOffered = false;

	bool operator==(const FPersonalUIBackpackItem& Other) const = default;
};

struct FPersonalUIBackpackPack
{
	/** The main backpack: the player's own id. */
	int32 Guid = 0;
	bool bMain = false;
	/** The heading of its block: Backpack, or the pack's name (stage D4: the name gvbz gave it, when there is one). */
	FString Name;
	/** Stage D4: the name with no name given (the server's name; Backpack for the main backpack). */
	FString DefaultName;
	/** Stage D4: Name is a name given with Rename Pack. */
	bool bNamed = false;
	/**
	 * Stage D5 1b: a focus (the magic school foci). The server puts it in a pack place, but it is no container: nothing goes in it.
	 * It has no slots, no block, no pack window, takes no drops and is left out of Move to Pack (PersonalUIBackpack::IsFocus).
	 */
	bool bFocus = false;
	/** Every slot is drawn, filled or empty. */
	int32 Slots = 0;
	/** A side pack's own icon in the packs column. */
	FPersonalUIBackpackItem Icon;
	/** In the pack's order; no more than Slots. */
	TArray<FPersonalUIBackpackItem> Items;

	bool operator==(const FPersonalUIBackpackPack& Other) const = default;
};

struct FPersonalUIBackpackSnapshot
{
	/** False: no character in the world (the page shows no packs and no worn items). */
	bool bValid = false;
	FString Server;
	FString Character;
	int32 PlayerGuid = 0;
	/** The main backpack first, then the side packs in their order: the packs column. */
	TArray<FPersonalUIBackpackPack> Packs;
	/**
	 * The side pack places of the packs column, as retail: the character's ContainersCapacity (7 when the server sends none),
	 * 1 to 24, never fewer than the side packs it has. Places past the side packs are empty.
	 */
	int32 PackPlaces = 0;
	/** The Aetheria sigil places unlocked (the player's AetheriaUnlocked: 1, 2 and 4 for the three); a locked one is hidden, as retail. */
	int32 SigilsUnlocked = 0;
	/** One entry per equipment place (PersonalUIBackpack::Places); Guid 0 where nothing is worn. */
	TArray<FPersonalUIBackpackItem> Worn;
	int32 Burden = 0;
	/** What the character carries at 100%. */
	int32 Capacity = 0;
	/** Changes when the character's look does (what it wears): the model is drawn again. */
	uint32 ModelHash = 0;

	const FPersonalUIBackpackPack* FindPack(int32 Guid) const;
	int32 PackIndex(int32 Guid) const;
};

namespace PersonalUIBackpack
{
	/**
	 * An equipment place: its name in backpack_rects.json, the equipment location it holds (the client's own equipment panel,
	 * GDollSlots in ACEUIGameplayBinder.cpp), the game's empty-slot symbol, and its place in the equipment block in css px.
	 * Stage D4: the json's names are the client's: RightWrist and RightRing are in the left column on screen (the character
	 * faces the viewer).
	 */
	struct FPlace
	{
		const TCHAR* Name;
		int64 Mask;
		uint32 EmptyIconDid;
		int32 LeftCss;
		int32 TopCss;
	};
	TConstArrayView<FPlace> Places();
	int32 FindPlace(const TCHAR* Name);
	/** A worn item's wielded location shows in a place (the binder's ItemMatchesDollSlot: shirts and pants by their clothing bits). */
	bool WornInPlace(int64 WieldedLocation, int64 PlaceMask);
	/** A sigil place's Aetheria bit (1, 2 or 4); 0 for every other place. */
	int32 SigilBit(int32 Place);
	/** A place shows, as retail (ACEUIGameplayBinder::RefreshInventoryOverlays): a sigil place only once its Aetheria is unlocked. */
	bool IsPlaceShown(int32 Place, int32 SigilsUnlocked);

	// --- Packs column --------------------------------------------------------------------------------------------------------
	/** Side pack places when the server sends no ContainersCapacity. */
	inline constexpr int32 DefaultPackPlaces = 7;
	/** Retail's side pack places for a ContainersCapacity and the side packs the character has. */
	int32 PackPlacesFor(int32 ContainersCapacity, int32 SidePacks);
	/** Retail's empty pack place symbol (ItemSlot_Container, ACEUIGameplayBinder.cpp DidEmptyPackSlot). */
	inline constexpr uint32 EmptyPackIconDid = 0x06000F6Eu;
	/** The packs column's tooltip, retail's texts: Main Pack; <name> (<items>/<slots> items) for a side pack; a focus: its name. */
	FString PackTip(const FPersonalUIBackpackPack& Pack);
	/**
	 * Stage D5 1b: an object in a pack place is a focus, not a pack. The server keeps packs and foci in one list of pack places
	 * (UseBackpackSlot: a Container weenie, or RequiresBackpackSlot) and tells them apart by the weenie type, which it does not
	 * send. The client sees a pack as ItemType Container (0x200) with its ItemsCapacity, and a focus as neither (the foci are
	 * ItemType Misc, no ItemsCapacity, with the RequiresPackSlot description flag).
	 */
	bool IsFocus(int32 ItemType, int32 ItemsCapacity);

	/** Slots in a row of a pack's grid, and the rows a pack with that many slots has. */
	inline constexpr int32 Columns = 17;
	int32 RowsFor(int32 Slots);

	// --- Burden --------------------------------------------------------------------------------------------------------------
	/** Carried over capacity: 1 is 100%. */
	float BurdenRatio(int32 Burden, int32 Capacity);
	/** The meter's filled share: its full height is 300%. */
	float BurdenFill(float Ratio);
	/** The percentage under the meter, rounded down as retail's. */
	int32 BurdenPercent(float Ratio);
	FString BurdenText(float Ratio);

	// --- Open packs ----------------------------------------------------------------------------------------------------------
	/**
	 * Which packs of the column are open, per character and server. The first time a character is seen only the main backpack
	 * is open. Saved in Saved/Personal/UIBackpack.json and used again at the next login; a pack that is no longer there is
	 * dropped from it (once the inventory has settled, so a pack the server has not sent yet is not taken for gone).
	 */
	/** Automation build 2 (2026-12-05): the toggles kept per character, off at first. */
	enum class EAuto : uint8
	{
		Combine,
		Recharge,
		BuyComponents,
	};
	inline constexpr int32 NumAuto = 3;

	class FOpenPacks
	{
	public:
		/** <server>/<character>, lower case. */
		static FString Key(const FString& Server, const FString& Character);

		/** The character the state is for now; a new one starts with the main backpack open. True when the character changed. */
		bool SetCharacter(const FString& Key);
		const FString& GetCharacter() const { return Current; }
		bool IsMainOpen() const;
		bool IsOpen(const FPersonalUIBackpackPack& Pack) const;
		/** True when it changed. */
		bool SetOpen(const FPersonalUIBackpackPack& Pack, bool bOpen);
		/** Drops the open side packs that are not in the snapshot. True when one was dropped. */
		bool DropMissing(const FPersonalUIBackpackSnapshot& Snapshot);
		/** The open packs that are there, in the column's order: one block each. */
		TArray<int32> Blocks(const FPersonalUIBackpackSnapshot& Snapshot) const;

		// Stage D3: protection, kept with the open packs per character and server.
		/** Marked by Protect Items. */
		bool IsItemProtected(int32 Guid) const;
		/** Protect Pack is on for the pack (the main backpack is the player's id). */
		bool IsPackProtected(int32 PackGuid) const;
		/** Show Protected Items (on the first time). */
		bool IsShowProtected() const;
		/** True when it changed. */
		bool SetItemProtected(int32 Guid, bool bProtected);
		bool SetPackProtected(int32 PackGuid, bool bProtected);
		bool SetShowProtected(bool bShow);
		/** Drops the marked items and protected packs that are no longer in the snapshot. True when one was dropped. */
		bool DropMissingProtection(const FPersonalUIBackpackSnapshot& Snapshot);
		int32 NumProtectedItems() const;
		/** After-merge build 1: changes with the character, the protection or Show Protected Items (unique across objects). */
		uint64 GetProtectionRevision() const { return ProtectionRevision; }

		// Stage D4: pack names and pack windows, kept with the open packs per character and server.
		/** The longest name Rename Pack keeps. */
		static inline constexpr int32 MaxNameLength = 24;
		/** The name given to a pack (the main backpack is the player's id), or empty. */
		FString PackName(int32 PackGuid) const;
		/** Names a pack (trimmed, at most MaxNameLength characters); an empty name forgets it. True when it changed. */
		bool SetPackName(int32 PackGuid, const FString& Name);
		/** Writes the names given into a snapshot's packs (Name, bNamed); DefaultName keeps the other. */
		void ApplyNames(FPersonalUIBackpackSnapshot& Snapshot) const;
		/** The packs with a pack window open, in the order they were opened. */
		TArray<int32> PackWindows() const;
		/** Any character has a pack window kept open (the inventory is read with no page open). */
		bool HasAnyPackWindows() const;
		bool IsPackWindowOpen(int32 PackGuid) const;
		/** True when it changed. The window's place and size stay saved when it closes. */
		bool SetPackWindowOpen(int32 PackGuid, bool bOpen);
		/** A pack window's place, size and pin (the desk's saved state), or null. */
		const FPersonalUIWindowSaved* PackWindowState(int32 PackGuid) const;
		void SetPackWindowState(int32 PackGuid, const FPersonalUIWindowSaved& State);
		/** 2026-11-30: forgets the saved size of every pack window of the character now (places and pins stay); how many had one. */
		int32 ForgetPackWindowSizes();
		/** Drops the names and pack windows of packs that are no longer in the snapshot. True when one was dropped. */
		bool DropMissingPackState(const FPersonalUIBackpackSnapshot& Snapshot);

		// Automation build 2: Auto Combine, Recharge Equipment and Automatically Buy Spell Components, kept per character and server.
		bool IsAuto(EAuto Which) const;
		/** True when it changed. */
		bool SetAuto(EAuto Which, bool bOn);

		TSharedRef<FJsonObject> ToJson() const;
		void FromJson(const TSharedPtr<FJsonObject>& Json);
		bool Load(const FString& Path);
		bool Save(const FString& Path) const;

	private:
		struct FState
		{
			bool bMain = true;
			TArray<int32> Packs;
			TArray<int32> ProtectedItems;
			TArray<int32> ProtectedPacks;
			bool bShowProtected = true;
			TMap<int32, FString> Names;
			TArray<int32> Windows;
			TMap<int32, FPersonalUIWindowSaved> WindowStates;
			bool bAuto[NumAuto] = {};
		};
		TMap<FString, FState> Characters;
		FString Current;
		static uint64 NextProtectionRevision();
		uint64 ProtectionRevision = NextProtectionRevision();
		void TouchProtection() { ProtectionRevision = NextProtectionRevision(); }
	};

	// --- What changed --------------------------------------------------------------------------------------------------------
	/** What differs between two snapshots, so the page updates only that. */
	struct FChange
	{
		/** The packs column: a pack added, removed or moved, its icon, how full it is, or the number of places. */
		bool bColumn = false;
		bool bBurden = false;
		bool bModel = false;
		/** Equipment places whose item changed. */
		TArray<int32> Worn;
		/** Packs whose slots or items changed (by id), with the slots that differ; every slot when their number changed. */
		TMap<int32, TArray<int32>> Slots;
		/** Packs whose name changed. */
		TArray<int32> Names;

		bool Any() const { return bColumn || bBurden || bModel || Worn.Num() || Slots.Num() || Names.Num(); }
	};
	FChange Diff(const FPersonalUIBackpackSnapshot& Old, const FPersonalUIBackpackSnapshot& New);

	/** Stage D4: an object as the page draws an item (retail's drag of an item that is not the character's). */
	FPersonalUIBackpackItem ItemFromObject(const FACEWorldObject& Obj);
	/** Server windows run 2: what tells whether an item is offered (retail's state in the game; unset: none is). */
	void SetOfferedSource(TFunction<bool(int32 Guid)> Source);
	/** The snapshot of the character in the world; false (and an empty snapshot) when there is none. */
	bool ReadLive(const UACEClientSubsystem* Client, FPersonalUIBackpackSnapshot& Out);

	// --- Taller window (stage D3) -------------------------------------------------------------------------------------------
	/** One slot row of the pack list (a slot and space-1), in pixels at a step. */
	int32 RowStepPx(int32 Step);
}
