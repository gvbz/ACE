#pragma once

#include "CoreMinimal.h"

struct FACEAppraisalInfo;

/**
 * New interface, item database (2026-12-08): the store, with no Slate and no client.
 * One file per character and server: Saved/Personal/Inventory/<server>/<character>.json, a version number at the top. A name is
 * written as it is, except the characters a file name cannot hold (and %), which are written as %XX, so the name reads back.
 *
 * Per character: the server, the name, the time of the last update, whether it came from an import and has not logged in since,
 * its items (main pack, side packs, worn) and each storage it opened (a chest or house storage), under the storage's name and id.
 * Per item: the object id, the name with its material (as the Global Inventory plugin shows it), the object class (Decal's), the
 * weenie class, the icon, overlay and underlay, the stack size, the place (pack and its id, worn and its slot, or storage), the
 * time it was last seen, and, once appraised, the appraisal (int, int64, bool, float and string properties, spells in order with
 * their names, armor levels, ratings, the weapon profile, inscription) and the time of it.
 */
namespace PersonalUIItemDb
{
	/**
	 * 2 since the Hover Descriptions build (2026-12-14): an item's details also hold the nether protection, the three bit words that say
	 * which values an enchantment changed, and which of its spells are enchantments cast on it. A file of version 1 is still read (another
	 * character's file is not refused); its details are appraised once more (FDetails::Format).
	 */
	inline constexpr int32 FileVersion = 2;
	inline constexpr int32 OldestFileVersion = 1;
	/** FDetails::Format of details made now. */
	inline constexpr int32 DetailsFormat = 2;

	/** The appraisal of an item, as the client had it (FACEAppraisalInfo) or as Virindi saved it (the import). Kept shared: an
	 *  item's copy for saving costs a pointer. */
	struct FDetails
	{
		TMap<uint32, int32> Ints;
		TMap<uint32, int64> Int64s;
		TMap<uint32, bool> Bools;
		TMap<uint32, double> Floats;
		TMap<uint32, FString> Strings;
		/** In order; the names from the client's spell table. */
		TArray<int32> Spells;
		TArray<FString> SpellNames;
		/** Head, Chest, Abdomen, UpperArm, LowerArm, Hand, UpperLeg, LowerLeg, Foot; empty: none sent. */
		TArray<int32> ArmorLevels;
		/** Damage, Damage Resist, Crit, Crit Damage, Crit Resist, Crit Damage Resist. */
		int32 Ratings[6] = {0, 0, 0, 0, 0, 0};
		bool bWeapon = false;
		int32 WeaponSkill = 0;
		double WeaponDamageMod = 0.0;
		double WeaponLength = 0.0;
		double WeaponMaxVelocity = 0.0;
		FString Inscription;
		/**
		 * The Hover Descriptions build. Format: DetailsFormat when the three things below were kept (0: details from before, or from the Virindi import).
		 * Nether: the armor's nether protection (below 0: none sent). Raised: the appraisal's armor, weapon and resistance enchantment
		 * words (low word: the value was changed; high word: for the better; the bits in ACEAppraisalFormatting::ItemTextColors).
		 * EnchantSpells: the ids among Spells that are enchantments cast on the item (the spell book's high bit).
		 */
		int32 Format = 0;
		double Nether = -1.0;
		uint32 Raised[3] = {0, 0, 0};
		TArray<int32> EnchantSpells;

		bool HasHoverData() const { return Format >= DetailsFormat; }
		bool operator==(const FDetails& Other) const;
	};

	/** The details of an appraisal; SpellName gives each spell's name. */
	TSharedRef<const FDetails> DetailsOf(const FACEAppraisalInfo& Info, TFunctionRef<FString(int32 SpellId)> SpellName);

	enum class EPlace : uint8
	{
		/** In the main pack (Container: the character) or a side pack (Container: the pack). */
		Pack,
		/** Worn; WornSlot: the equipment location. */
		Worn,
		/** In a storage (the item is in its storage's list). */
		Storage,
	};
	const TCHAR* PlaceName(EPlace Place);

	struct FItem
	{
		int32 Guid = 0;
		/** With its material in front, as the plugin shows it ("Gold Ring"); as the server names it when the name has it already. */
		FString Name;
		/** Decal's ObjectClass (PersonalObjectClass). */
		int32 Class = 0;
		int32 Wcid = 0;
		int32 Icon = 0;
		int32 Overlay = 0;
		int32 Underlay = 0;
		int32 Material = 0;
		int32 Stack = 1;
		/**
		 * What the client has of the item without an appraisal and the Global Inventory plugin's rules read (Decal's keys
		 * 218103822, 218103821, 218103824, 218103834, the properties 91 and 92, and the float 167772169): the equip slots it can go
		 * in, its coverage, its icon effects, its item type, its structure (uses) and the most, salvage's workmanship (-1: none),
		 * and the largest stack (218103815: stackable ammunition is not listed).
		 */
		int32 MaxStack = 0;
		int64 ValidSlots = 0;
		int32 Coverage = 0;
		int32 Effects = 0;
		int32 ItemType = 0;
		int32 Structure = 0;
		int32 MaxStructure = 0;
		double Workmanship = -1.0;
		EPlace Place = EPlace::Pack;
		int32 Container = 0;
		int64 WornSlot = 0;
		/** Unix seconds. */
		int64 Seen = 0;
		/** Unix seconds of the appraisal kept in Details; 0: none. */
		int64 Appraised = 0;
		/** The plugin's rules: this item is listed with its details only once appraised (PersonalUIItemDbCollect::NeedsDetails). */
		bool bWantsDetails = false;
		/** Its name or look changed since its appraisal: appraised again (the old details stay until then). */
		bool bStale = false;
		TSharedPtr<const FDetails> Details;

		bool HasDetails() const { return Details.IsValid(); }
		/** Wants details and has none, or they are old. */
		bool NeedsAppraisal() const { return bWantsDetails && (!Details.IsValid() || bStale); }
		/** Name, icon, overlay, underlay and material: a change means another item, or the same one changed (the plugin's base_sig
		 *  without the stack size). */
		FString Look() const;
	};

	struct FStorage
	{
		int32 Guid = 0;
		FString Name;
		/** Unix seconds of the last opening. */
		int64 Saved = 0;
		TArray<FItem> Items;
	};

	struct FCharacter
	{
		FString Server;
		FString Name;
		/** Unix seconds of the last change. */
		int64 Updated = 0;
		/** Came from the Virindi import and has not logged in since. */
		bool bImported = false;
		TArray<FItem> Items;
		TArray<FStorage> Storages;

		const FItem* FindItem(int32 Guid) const;
		FItem* FindItem(int32 Guid);
		FStorage* FindStorage(int32 Guid);
		/** Items in packs and worn, and in every storage. */
		int32 ItemCount() const;
	};

	namespace Store
	{
		/** Saved/Personal/Inventory, or the test's folder. */
		FString Root();
		void SetRootForTests(const FString& Folder);

		/** The file of a character: Root/<server>/<character>.json. */
		FString PathOf(const FString& Server, const FString& Character);
		/** A name as a file or folder name, and back. */
		FString Encode(const FString& Name);
		FString Decode(const FString& FileName);

		FString ToJson(const FCharacter& Character);
		/** False with a reason: not JSON, another version, no server or name. */
		bool FromJson(const FString& Text, FCharacter& Out, FString& OutError);

		/** Written at once (the tests, the client's quit). */
		bool Save(const FCharacter& Character);
		/** Written on a worker thread from a copy: the game thread only copies the item list (details are shared). Saves of one
		 *  file never overlap: a newer one waits for the one before. */
		void SaveInBackground(const FCharacter& Character);
		/** Waits for the saves in progress (the client's quit, the tests). */
		void WaitForSaves();
		/** Saves started and finished (the log, the tests). */
		int32 NumSavesFinished();

		bool Load(const FString& Server, const FString& Character, FCharacter& Out, FString& OutError);
		/** Read on a worker thread; Done runs on the game thread with the result (false: no file or not readable). */
		void LoadInBackground(const FString& Server, const FString& Character, TFunction<void(bool bLoaded, FCharacter&& Loaded)> Done);

		/** The saved characters of a server, by name (from the file names: nothing is read). */
		TArray<FString> Characters(const FString& Server);
		bool Exists(const FString& Server, const FString& Character);
		bool Remove(const FString& Server, const FString& Character);
		/** The file's size in bytes; -1: none. */
		int64 FileSize(const FString& Server, const FString& Character);
	}

	/** Unix seconds now (the tests set their own). */
	int64 UnixNow();
	void SetUnixNowForTests(TOptional<int64> Now);
}
