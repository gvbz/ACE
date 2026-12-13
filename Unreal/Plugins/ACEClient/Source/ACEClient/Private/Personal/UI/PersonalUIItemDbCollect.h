#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIItemDbStore.h"

/**
 * New interface, item database: the collector, with no client. The live part (PersonalUIItemDb.cpp) reads the packs, the worn items
 * or an open storage into FLiveItem rows and hands them to Reconcile, which brings the saved list in line.
 *
 * Which items need details (the Global Inventory plugin 1.6.2's needs_no_appraisal and listing, main.lua 310 to 315 and 1052 to 1059):
 * - Packs (Container) and foci are not saved at all.
 * - Salvage, spell components, food, money, trade notes, plants, Ust, bundles: saved from what the client has, no appraisal. Aetheria
 *   and rares are appraised whatever their class.
 * - Stackable ammunition (a missile weapon that stacks) and Misc items other than summoning essences, aetheria and Foolproof
 *   salvage are saved with no appraisal (the plugin does not list them until appraised, and never appraises them).
 * - Every other item is appraised once.
 */
namespace PersonalUIItemDb
{
	/** One item as the client has it now. */
	struct FLiveItem
	{
		int32 Guid = 0;
		/** With its material in front (FullName). */
		FString Name;
		int32 Class = 0;
		int32 Wcid = 0;
		int32 Icon = 0;
		int32 Overlay = 0;
		int32 Underlay = 0;
		int32 Material = 0;
		int32 Stack = 1;
		int32 MaxStack = 0;
		/** The equip slots it can go in (ValidLocations): the sigil slots tell aetheria. */
		int64 ValidSlots = 0;
		/** Plan 43 (FItem has them): coverage, icon effects, item type, structure and the most, salvage's workmanship (-1: none). */
		int32 Coverage = 0;
		int32 Effects = 0;
		int32 ItemType = 0;
		int32 Structure = 0;
		int32 MaxStructure = 0;
		double Workmanship = -1.0;
		EPlace Place = EPlace::Pack;
		int32 Container = 0;
		int64 WornSlot = 0;
	};

	namespace Collect
	{
		/** Not a pack and not a focus. */
		bool IsSaved(int32 Class);
		/** The plugin's rules above. */
		bool NeedsDetails(const FLiveItem& Item);
		/** The name with its material in front, unless it has it already (the plugin's full_name). */
		FString FullName(const FString& Name, const FString& MaterialName);

		struct FResult
		{
			int32 Added = 0;
			int32 Removed = 0;
			/** Stack size or place changed (no appraisal). */
			int32 Moved = 0;
			/** Name or look changed: appraised again. */
			int32 Stale = 0;
			/** A new stack of an item already appraised (a split): its details taken from that item, no appraisal. */
			int32 Copied = 0;
			bool Changed() const { return Added + Removed + Moved + Stale + Copied > 0; }
		};

		/**
		 * Items becomes Live (in Live's order, packs and foci left out): new items added, items gone removed, a changed stack size or
		 * place updated without an appraisal, a changed name or look marked stale. Every item's Seen is Now (not a change).
		 */
		FResult Reconcile(TArray<FItem>& Items, TConstArrayView<FLiveItem> Live, int64 Now);

		/**
		 * An outside container whose contents are saved: a chest or house storage (Decal's class Container; the server's Storage is a
		 * Chest, ACE.Server Storage.cs 13). Not a corpse (class Corpse, its description flag 0x2000) and not a vendor.
		 */
		bool IsStorage(int32 ContainerClass, bool bVendor);
		/**
		 * The class id of a house storage: ACE's weenie type 57 Storage (ACE.Server Storage.cs 13), which the client is not sent. The
		 * only Storage class in the world database (ace-test, 2026-12-09); the object's description carries it (PublicWeenieDesc
		 * WeenieClassId).
		 */
		constexpr int32 HouseStorageClassId = 9687;
		/**
		 * Plan 43, Search Containers While Open: a house storage of the character's own house, the only container saved and appraised
		 * while open. A storage takes its house's owner (House.cs 236, SetLinkProperties), which its description carries (weenie
		 * header flag HouseOwner 0x02000000) and PublicUpdateInstanceID 32 updates. Every other container (a chest in the world, a
		 * corpse, a vendor, another player's or an allegiance mansion's storage, an unowned house's storage) is not.
		 */
		bool IsOwnHouseStorage(int32 ContainerClass, bool bVendor, int32 WeenieClassId, int32 HouseOwnerId, int32 PlayerGuid);
		/**
		 * The contents of an open storage saved under its name and id for this character. bOpening: the first save of an opening,
		 * which replaces what was saved for it before (items no longer there go; an item still there keeps its details) and counts as
		 * a change. Items get the place Storage.
		 */
		FResult SaveStorage(FCharacter& Char, int32 Guid, const FString& Name, TConstArrayView<FLiveItem> Live, int64 Now, bool bOpening);
	}
}
