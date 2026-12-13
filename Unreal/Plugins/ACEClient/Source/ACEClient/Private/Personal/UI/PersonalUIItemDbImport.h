#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIItemDbStore.h"

/**
 * New interface, item database: the Virindi Global Inventory import, with no client (the plugin's VGI_Import.html, convert and
 * convertItem, in own code). The database (VirindiPlugins\VirindiGlobalInventory\_<Server>.db) is read by the own SQLite reader;
 * its table ObjectData has a row per item: ObjectID, ObjectName, ObjectClass, OwnerServer, OwnerCharName and SerializedData.
 *
 * SerializedData (Decal's item data, little-endian): ints, strings, bools, doubles and int64s (each: a count, then key and value; a
 * string's length in 7-bit groups, then UTF-8), the spell ids (a count, then the ids), then one more spell id (the use spell) or -1.
 * convertItem's rules: the keys 218103826 and 218103843 swapped (the client has them the other way round); an item with a wielded
 * location (int 10) is worn in that slot; the material's name (int 131) in front of the name; the use spell first, then the others
 * in order, each once; the icons with 0x06000000 added. Bools and int64s are kept too (the HTML tool reads past them).
 */
namespace PersonalUIItemDbImport
{
	using namespace PersonalUIItemDb;

	/** Decal's keys used by the conversion. */
	inline constexpr uint32 KeyIcon = 218103809;
	inline constexpr uint32 KeyContainer = 218103810;
	inline constexpr uint32 KeyStack = 218103814;
	inline constexpr uint32 KeyStackMax = 218103815;
	inline constexpr uint32 KeyWielder = 218103818;
	inline constexpr uint32 KeyWieldSlot = 218103819;
	inline constexpr uint32 KeyEffects = 218103824;
	inline constexpr uint32 KeyType = 218103834;
	inline constexpr uint32 KeyOverlay = 218103849;
	inline constexpr uint32 KeyUnderlay = 218103850;
	inline constexpr uint32 KeySwapA = 218103826;
	inline constexpr uint32 KeySwapB = 218103843;
	inline constexpr uint32 KeyValidSlots = 218103822;

	struct FDecoded
	{
		TMap<uint32, int32> Ints;
		TMap<uint32, FString> Strings;
		TMap<uint32, bool> Bools;
		TMap<uint32, double> Floats;
		TMap<uint32, int64> Int64s;
		TArray<int32> Spells;
		int32 UseSpell = -1;
	};
	/** False when the data ends early. */
	bool Decode(TConstArrayView<uint8> Data, FDecoded& Out);

	/** One row as the store keeps an item; spell names are filled later (NameSpells). */
	FItem Convert(uint32 ObjectId, const FString& ObjectName, int32 ObjectClass, const FDecoded& D, TFunctionRef<FString(int32 Material)> MaterialName, int64 Now);

	struct FOptions
	{
		/** The server the client is on: only its characters are imported (compared without case). */
		FString Server;
		/** The character logged in, and the characters saved already: skipped. */
		FString LoggedIn;
		TArray<FString> Saved;
		/** Called on the worker: must be safe there (the client's material table is a fixed list). */
		TFunction<FString(int32 Material)> MaterialName;
		int64 Now = 0;
	};

	struct FResult
	{
		bool bOk = false;
		FString Error;
		TArray<FCharacter> Characters;
		TArray<FString> Skipped;
		int32 Items = 0;
		/** Rows that could not be read. */
		int32 Failed = 0;
		/** Every server in the file with its number of characters. */
		TMap<FString, int32> ServerCharacters;
	};
	/** The whole file read and converted (on a worker). */
	FResult Read(TArray<uint8> Bytes, const FOptions& Options);

	/** The spell names from the client's table (on the game thread). */
	void NameSpells(FCharacter& Character, TFunctionRef<FString(int32 SpellId)> SpellName);

	/** "Global Inventory: <n> characters and <m> items imported, <k> characters skipped." */
	FString ChatLine(int32 Characters, int32 Items, int32 Skipped);
	/** "Global Inventory: the import failed: <reason>" */
	FString FailedLine(const FString& Error);
}
