#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"

/**
 * New interface, plan 55 (gvbz, 2026-12-14): the Nearby tab of the Find Target window, after Oracle of Dereth's Nearby page. This file
 * holds its rules and its state, with no Slate: the objects listed, their kinds, the groups, the four orders and the rows shown.
 *
 * - Listed: every named object the client knows on the landscape in the character's area (the Find Target set's rule: a selectable world
 *   object, not in a container, not the character), within Detection Range (Find Target's option), the nearest 512.
 * - Kinds, as far as FACEWorldObject tells them: player, fellowship member (the fellowship's list), attackable creature (monster), vendor
 *   (the vendor flag), portal (the portal item type or flag), corpse, lifestone, door, sign (the sign icons Oracle of Dereth uses,
 *   0x060012D3 and 0x06002356); a creature (the creature item type, or the client's give-target rule for town NPCs) that is not attackable,
 *   not a player and not a vendor is an NPC. Everything else is Other.
 * - Groups: Players; Fellow: <name> for each fellowship member; Portals, NPCs, Vendors, Corpses, Lifestones, Signs; everything else by its
 *   name (without case). A group of one is a plain row. Expand All: one row per object, no group rows.
 * - Built about once a second (BuildSeconds), only while the window is open with Nearby in front; the window asks for it (Due, Scan).
 *   First-seen times are kept here while the window is open (Forget when it closes).
 */
namespace PersonalUINearby
{
	inline constexpr double BuildSeconds = 1.0;
	inline constexpr int32 Cap = 512;
	/** An object no longer seen is forgotten after this many builds. */
	inline constexpr int32 MissedBuilds = 3;

	enum class EKind : uint8
	{
		Player,
		Fellow,
		Monster,
		Npc,
		Vendor,
		Portal,
		Lifestone,
		Corpse,
		Sign,
		Door,
		Other,
	};
	const TCHAR* KindName(EKind Kind);

	enum class ESort : uint8
	{
		Default,
		Distance,
		Name,
		Relevance,
	};
	inline constexpr int32 NumSorts = 4;
	/** "Sort by Default", ... */
	const TCHAR* SortName(ESort Sort);

	/** The kind boxes: 0 Players (players and fellows), 1 Monsters, 2 Other. */
	int32 BoxOf(EKind Kind);

	struct FObject
	{
		int32 Guid = 0;
		FString Name;
		EKind Kind = EKind::Other;
		double Meters = 0.0;
		FACEPosition Position;
		int32 IconId = 0;
		int32 OverlayId = 0;
		int32 UnderlayId = 0;
		int32 UiEffects = 0;
		int32 ItemType = 0;
		/** A summoned creature or pet (an owner is known). */
		bool bPet = false;
	};

	/** The kind of a world object; Fellows: the fellowship members' ids. */
	EKind KindOf(const FACEWorldObject& O, const TSet<int32>& Fellows);
	/** The group an object goes in: "Players", "Fellow: <name>", "Portals", ..., or its name. */
	FString GroupKey(const FObject& O);

	/**
	 * Oracle of Dereth's NearbyItem::Relevance, built with what the client knows. Age: seconds since it was first seen (a very large number
	 * when not known). Unique: no other object listed has its name (without case).
	 */
	double Relevance(const FObject& O, bool bUnique, double AgeSeconds);
	/** The objects in an order; Ages by id (missing: not known). Ties go to the next key, then to the id. */
	void SortObjects(TArray<FObject>& Objects, ESort Sort, const TMap<int32, double>& Ages);

	struct FFilter
	{
		ESort Sort = ESort::Relevance;
		bool bExpandAll = false;
		bool bShow[3] = {true, true, true};
		FString Name;
	};

	struct FRow
	{
		bool bGroup = false;
		/** A member row of an open group. */
		bool bMember = false;
		bool bOpen = false;
		/** The group's key (object rows too: their group's). */
		FString Key;
		/** As shown: "Drudge Skulker (3)", "Fellow: Borelean", "Drudge Skulker". */
		FString Text;
		int32 Count = 1;
		/** The object, or a group's nearest member. */
		int32 Guid = 0;
		double Meters = 0.0;
	};
	/**
	 * The rows for objects in their order: the kind boxes and the name filter applied, then grouped (or not, with Expand All). A group
	 * comes where its first member comes; its members follow it in the list's order while it is open.
	 */
	TArray<FRow> Rows(const TArray<FObject>& Sorted, const FFilter& Filter, const TSet<FString>& Open);

	// --- The hub: the objects of the last build and the first-seen times --------------------------------------------------------------
	/** A build is due (a second since the last, or none yet). */
	bool Due();
	/** Builds now: reads the client's objects, notes first-seen times, sorts by the option. */
	void Build(const TCHAR* Why);
	/** The last build's objects, in the option's order. */
	const TArray<FObject>& Objects();
	const FObject* Find(int32 Guid);
	/** Seconds since an object was first seen (TNumericLimits max when not known). */
	double AgeOf(int32 Guid);
	/** The window closed: the objects and the first-seen times are dropped. */
	void Forget();
	/** Builds since the start (tests and the run). */
	int32 BuildCount();
	/** The last build's cost in seconds. */
	double LastBuildSeconds();
	/** Sorts the last build's objects again by the option (an order change, no new build). */
	void Resort();
	/** A row's click: the object selected in the world and set as the destination (where it is then), as a Detected row. */
	void SelectAndSetDestination(int32 Guid, const TCHAR* Why);

	// --- Tests ------------------------------------------------------------------------------------------------------------------------
	/** The objects a build reads (unset: the client's); their Meters as given. */
	void SetObjectsForTests(TOptional<TArray<FObject>> Objects);
	/** The clock (unset: the computer's). */
	void SetNowForTests(TOptional<double> Now);
	void ResetForTests();
}
