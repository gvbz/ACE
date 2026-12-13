// New interface, after-merge build 4b: what the Shortcut Menu does by itself (PersonalUIShortcutAuto.h).
#include "Personal/UI/PersonalUIShortcutAuto.h"
#include "Personal/UI/PersonalUISummon.h"
#include "Personal/UI/PersonalUIRecovery.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalSwapTrace.h"

namespace PersonalUIShortcutAutoData
{
	/** A missile weapon waiting for its swap, and the ammunition to wield after it. */
	struct FPendingAmmo
	{
		int32 Weapon = 0;
		int32 Ammo = 0;
		double Since = 0.0;
		/** The world's read count at the press: only a later read tells whether the weapon was wielded. */
		int64 AfterSerial = 0;
	};

	/** Fix round B: the swap between missile weapons in a combat mode, where it stands. */
	struct FSwap
	{
		PersonalUIShortcutAuto::ESwapStep Step = PersonalUIShortcutAuto::ESwapStep::None;
		int32 Weapon = 0;
		int64 WeaponPlace = 0;
		/** The fitting ammunition of the slot above (0: none). */
		int32 Ammo = 0;
		/** When the step's request went out, and the world's read count then (only a later read tells its outcome). */
		double Since = 0.0;
		int64 AfterSerial = 0;
		/** The research's test switch MissileWaitMs: when launcher and ammunition were first seen worn (0: not yet). */
		double WornSince = 0.0;
		/** The swap's fix: the ammunition's wield was sent (not when the worn ammunition stays). */
		bool bAmmoSent = false;
		/** The mode asked at the end (SwapModeOf): missile for a launcher, melee or magic for another weapon. */
		int32 Mode = int32(ACECombatMode::Missile);
		bool bLauncher = true;
		/** The weapon is brought in by his own item use, not by a wield at the launcher's place (a swap to or from another weapon). */
		bool bUse = false;
	};

	/** The swap's fix: a weapon slot's press kept while the sequence runs (the last one only). */
	struct FKept
	{
		int32 Page = INDEX_NONE;
		int32 Place = INDEX_NONE;
		int32 Item = 0;
	};

	struct FState
	{
		FPendingAmmo Ammo;
		FSwap Swap;
		FKept Kept;
		/** The marks' facts: uses left by page * Places + place; peace. */
		TMap<int32, int32> Uses;
		bool bPeace = true;
		/** Fixes after build 4b: the uses left shown on every item slot with a count of uses, and the slots holding an essence (same key). */
		TMap<int32, int32> Shown;
		TSet<int32> Essences;
		/** Autocast: no use before this (the hub's clock); the last use, its page and place. */
		double NextCast = 0.0;
		double CastAt = -1.0;
		int32 CastPage = INDEX_NONE;
		int32 CastPlace = INDEX_NONE;
		/** The session listened to, and the handle of its chat line. */
		TWeakPtr<FACESession> Heard;
		FDelegateHandle HeardHandle;
		/** Automation build 3: the selection the count is for, since when it counts, and the last spell through the held caster. */
		int32 EngSelected = 0;
		uint32 EngSerial = 0;
		double EngSince = 0.0;
		int32 WandTarget = 0;
		double WandAt = 0.0;
		FDelegateHandle SelectionHandle;
		FDelegateHandle UseHandle;
		/** Autofill Spirit: no refill before this; the slots whose notice of no spirit showed (page * Places + place). */
		double NextFill = 0.0;
		TSet<int32> NoSpiritShown;
	};

	int32 Key(int32 Page, int32 Place)
	{
		return Page * PersonalUIShortcuts::Places + Place;
	}

	bool IsCombatMode(int32 Mode)
	{
		return Mode == int32(ACECombatMode::Melee) || Mode == int32(ACECombatMode::Missile) || Mode == int32(ACECombatMode::Magic);
	}

	FState& State()
	{
		static FState S;
		return S;
	}

	// Research into the weapon swap (2026-12-04): a test switch for the scripted runs, off by default (nothing changes then). The
	// research's other switch, personal.SwapTrace.PeaceAlways, and the measurement's personal.SwapTrace.PeaceWeapons are the rule
	// since the swap's fix and are gone.
	TAutoConsoleVariable<int32> CVarSwapMissileWaitMs(TEXT("personal.SwapTrace.MissileWaitMs"), 0,
		TEXT("Research, a test switch: the peace-first sequence waits this many ms after launcher and ammunition are seen worn before it asks for missile mode. 0: no wait."));
}

namespace PersonalUIShortcutAuto
{
using namespace PersonalUIShortcutAutoData;

bool IsMissileWeapon(const FACEWorldObject& Item)
{
	return (Item.ValidLocations & ACEEquipMask::MissileWeapon) != 0 && Item.AmmoType != 0;
}

bool IsAmmo(const FACEWorldObject& Item)
{
	return (Item.ValidLocations & ACEEquipMask::MissileAmmo) != 0;
}

bool IsWielded(const FACEWorldObject& Item, int32 Player)
{
	return (Player != 0 && Item.WielderId == Player) || Item.CurrentWieldedLocation != 0;
}

const FACEWorldObject* Find(const FWorld& W, int32 Guid)
{
	return Guid ? W.Inventory.FindByPredicate([Guid](const FACEWorldObject& O) { return O.Guid == Guid; }) : nullptr;
}

const FACEWorldObject* ItemOf(const FSlot& Slot, const FWorld& W)
{
	if (Slot.Kind != PersonalUIShortcuts::EKind::Item)
	{
		return nullptr;
	}
	const FACEWorldObject* Best = nullptr;
	for (const FACEWorldObject& Item : W.Inventory)
	{
		if (!PersonalUIShortcutBars::MatchesItem(Slot, Item))
		{
			continue;
		}
		if (Item.Guid == Slot.Guid)
		{
			return &Item;
		}
		if (!Best || uint32(Item.Guid) < uint32(Best->Guid))
		{
			Best = &Item;
		}
	}
	return Best;
}

bool IsEssence(const FACEWorldObject& Item)
{
	return Item.CooldownId == EssenceCooldown;
}

bool IsEssenceSlot(const FSlot& Slot, const FWorld& W)
{
	const FACEWorldObject* Item = ItemOf(Slot, W);
	return Item && IsEssence(*Item);
}

void ReadMarks(const FBook& Book, const FWorld& W)
{
	FState& S = State();
	S.Uses.Reset();
	S.Shown.Reset();
	S.Essences.Reset();
	for (int32 Page = 0; Page < PersonalUIShortcuts::Pages; ++Page)
	{
		for (int32 Place = 0; Place < PersonalUIShortcuts::Places; ++Place)
		{
			// Plan 51: a Summon slot as the item slot of its default essence.
			const FSlot& Own = Book.At(Page, Place);
			const FSlot Slot = Own.Kind == PersonalUIShortcuts::EKind::Summon ? PersonalUISummon::ItemSlotOf(Own) : Own;
			if (Slot.Kind != PersonalUIShortcuts::EKind::Item)
			{
				continue;
			}
			// Fixes after build 4b: the number at the bottom right and the essence's symbol (no overlay) of every item slot.
			const FACEWorldObject* Shown = UsesItemOf(Slot, W);
			if (Shown)
			{
				if (Shown->MaxStructure > 0)
				{
					S.Shown.Add(Key(Page, Place), FMath::Max(0, Shown->Structure));
				}
				if (IsEssence(*Shown))
				{
					S.Essences.Add(Key(Page, Place));
				}
			}
			// Plan 51: the uses map covers every essence slot and every Summon slot.
			if (Own.Kind != PersonalUIShortcuts::EKind::Summon && !(Shown && IsEssence(*Shown)))
			{
				continue;
			}
			const FACEWorldObject* Item = ItemOf(Slot, W);
			S.Uses.Add(Key(Page, Place), Item ? FMath::Max(0, Item->Structure) : -1);
		}
	}
	// Automation build 3: the color of a Buff Sequence's Autocast mark, from the same read.
	PersonalUIBuffSequence::NoteWorld(Book, W);
	if (!W.bInWorld)
	{
		S.bPeace = true;
	}
	else if (W.ConfirmedMode != 0)
	{
		S.bPeace = !IsCombatMode(W.ConfirmedMode);
	}
}

int32 UsesLeft(int32 Page, int32 Place)
{
	const int32* Uses = State().Uses.Find(Key(Page, Place));
	return Uses ? *Uses : -1;
}

bool IsPeace()
{
	return State().bPeace;
}

const FACEWorldObject* UsesItemOf(const FSlot& Slot, const FWorld& W)
{
	if (Slot.Kind != PersonalUIShortcuts::EKind::Item)
	{
		return nullptr;
	}
	// As PersonalUIShortcutBars::ReadyIn picks the item a use takes.
	const FACEWorldObject* Best = nullptr;
	for (const FACEWorldObject& Item : W.Inventory)
	{
		if (!PersonalUIShortcutBars::MatchesItem(Slot, Item))
		{
			continue;
		}
		const bool bKit = (Item.ObjectDescriptionFlags & 0x10000) != 0;
		if ((bKit || Item.MaxStructure > 0) && Item.Structure <= 0)
		{
			continue;
		}
		if (!Best || Item.Guid == Slot.Guid || (Best->Guid != Slot.Guid && uint32(Item.Guid) < uint32(Best->Guid)))
		{
			Best = &Item;
		}
	}
	return Best ? Best : ItemOf(Slot, W);
}

int32 UsesShown(int32 Page, int32 Place)
{
	const int32* Uses = State().Shown.Find(Key(Page, Place));
	return Uses ? *Uses : -1;
}

bool IsEssenceShown(int32 Page, int32 Place)
{
	return State().Essences.Contains(Key(Page, Place));
}

int32 AmmoAbove(const FBook& Book, int32 Page, int32 Place, int32 Rows, int32 AmmoType, const FWorld& W)
{
	if (!FBook::IsValid(Page, Place) || AmmoType == 0)
	{
		return 0;
	}
	const int32 Column = PersonalUIShortcuts::ColumnOf(Place);
	// Row 0 is the bottom row; the rows shown are the lowest ones (hidden rows above them do not count).
	for (int32 Row = PersonalUIShortcuts::RowOf(Place) + 1; Row < PersonalUIShortcuts::ClampRows(Rows); ++Row)
	{
		const FACEWorldObject* Item = ItemOf(Book.At(Page, PersonalUIShortcuts::PlaceOf(Row, Column)), W);
		if (Item && IsAmmo(*Item) && Item->AmmoType == AmmoType)
		{
			return Item->Guid;
		}
	}
	return 0;
}

void ItemUsed(const FBook& Book, int32 Page, int32 Place, int32 Rows, const FACEWorldObject& Item, const FWorld& W, int64 Serial, double Now)
{
	// Only a slot that wields the weapon: a weapon already held goes back in the pack (retail's double click), nothing more.
	if (!IsMissileWeapon(Item) || IsWielded(Item, W.Player))
	{
		return;
	}
	const int32 Ammo = AmmoAbove(Book, Page, Place, Rows, Item.AmmoType, W);
	if (!Ammo)
	{
		// No fitting ammunition above: the weapon alone, no message.
		return;
	}
	FPendingAmmo& P = State().Ammo;
	P.Weapon = Item.Guid;
	P.Ammo = Ammo;
	P.Since = Now;
	P.AfterSerial = Serial;
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("ammunition 0x%08X waits for weapon 0x%08X (kind %d)"), uint32(Ammo), uint32(Item.Guid), Item.AmmoType));
}

int32 PendingAmmo()
{
	return State().Ammo.Ammo;
}

bool SameClass(const FACEWorldObject& A, const FACEWorldObject& B)
{
	if (A.WeenieClassId != 0 && B.WeenieClassId != 0)
	{
		return A.WeenieClassId == B.WeenieClassId;
	}
	return A.IconId == B.IconId && A.ItemType == B.ItemType && A.Name.Equals(B.Name, ESearchCase::IgnoreCase);
}

bool InPeace(const FWorld& W)
{
	const int32 Peace = int32(ACECombatMode::NonCombat);
	return W.bInWorld && (W.ConfirmedMode == Peace || (W.ConfirmedMode == 0 && W.Mode == Peace && W.ServerMode == 0));
}

// --- Fix round B: the swap between missile weapons in a combat mode ----------------------------------------------------------------

const FACEWorldObject* WornAmmo(const FWorld& W)
{
	return W.Inventory.FindByPredicate([&W](const FACEWorldObject& O)
	{
		return (O.CurrentWieldedLocation & ACEEquipMask::MissileAmmo) != 0 && (W.Player == 0 || O.WielderId == 0 || O.WielderId == W.Player);
	});
}

const FACEWorldObject* WornLauncher(const FWorld& W)
{
	return W.Inventory.FindByPredicate([&W](const FACEWorldObject& O)
	{
		return (O.CurrentWieldedLocation & ACEEquipMask::MissileWeapon) != 0 && O.AmmoType != 0 && (W.Player == 0 || O.WielderId == 0 || O.WielderId == W.Player);
	});
}

const FACEWorldObject* WornWeapon(const FWorld& W)
{
	return W.Inventory.FindByPredicate([&W](const FACEWorldObject& O)
	{
		return (O.CurrentWieldedLocation & (ACEEquipMask::MeleeWeapon | ACEEquipMask::MissileWeapon | ACEEquipMask::TwoHanded | ACEEquipMask::Held)) != 0
			&& (W.Player == 0 || O.WielderId == 0 || O.WielderId == W.Player);
	});
}

int32 SwapModeOf(const FACEWorldObject& Item)
{
	if ((Item.ValidLocations & ACEEquipMask::MissileWeapon) != 0)
	{
		return int32(ACECombatMode::Missile);
	}
	if ((Item.ItemType & ACEItemType::Caster) != 0 && (Item.ValidLocations & ACEEquipMask::Held) != 0)
	{
		return int32(ACECombatMode::Magic);
	}
	return (Item.ValidLocations & (ACEEquipMask::MeleeWeapon | ACEEquipMask::TwoHanded)) != 0 ? int32(ACECombatMode::Melee) : 0;
}

bool NeedsPeaceFirst(const FACEWorldObject& Item, const FWorld& W)
{
	// Only from a combat mode the server confirmed. No confirmed mode (ConfirmedMode 0) is not one: a mode change is pending, or the
	// character has been in peace mode since login (the server sends the mode only when it changes); the press is as before then.
	if (!W.bInWorld || !IsCombatMode(W.ConfirmedMode) || IsWielded(Item, W.Player))
	{
		return false;
	}
	// The swap's fix, by its measurement (30 swaps a run: 0 out of combat mode through peace mode against 6 to 15 through his session,
	// and faster): from a launcher to another weapon.
	if (!IsMissileWeapon(Item))
	{
		return SwapModeOf(Item) != 0 && WornLauncher(W) != nullptr;
	}
	// The swap's fix: another launcher is held, the same kind included (through his session such a swap leaves the server's stance queue
	// behind, and the character out of combat mode; the research's causes A and B); or another weapon is held (the same measurement).
	if (WornWeapon(W))
	{
		return true;
	}
	// Fix round B, with nothing held: ammunition of another kind is worn (no shared bit: the session's own test before it stows, and
	// the server's before it refuses the launcher).
	const FACEWorldObject* Worn = WornAmmo(W);
	return Worn && (Worn->AmmoType & Item.AmmoType) == 0;
}

ESwapStep SwapStep()
{
	return State().Swap.Step;
}

bool IsWeapon(const FACEWorldObject& Item)
{
	return (Item.ValidLocations & (ACEEquipMask::MeleeWeapon | ACEEquipMask::MissileWeapon | ACEEquipMask::TwoHanded | ACEEquipMask::Held)) != 0;
}

namespace
{
	/** A line of the kept press: the log, and the swap trace while it is on. */
	void SayKept(const FString& Text)
	{
		PersonalUIShortcutBars::Log(Text);
		PersonalSwapTrace::Line(TEXT("own: ") + Text);
	}
}

bool KeepPress(int32 Page, int32 Place, const FACEWorldObject& Item)
{
	FState& S = State();
	if (S.Swap.Step == ESwapStep::None || !IsWeapon(Item))
	{
		return false;
	}
	if (Item.Guid == S.Swap.Weapon)
	{
		// The launcher the sequence brings in: nothing to do for it; a press kept before is no longer the last one.
		SayKept(FString::Printf(TEXT("missile swap: press dropped, launcher 0x%08X is coming in (step %d)%s"), uint32(Item.Guid), int32(S.Swap.Step),
			S.Kept.Item ? *FString::Printf(TEXT("; the press kept for 0x%08X dropped too"), uint32(S.Kept.Item)) : TEXT("")));
		S.Kept = FKept();
		return true;
	}
	SayKept(FString::Printf(TEXT("missile swap: press kept for 0x%08X '%s' (step %d)%s"), uint32(Item.Guid), *Item.Name, int32(S.Swap.Step),
		S.Kept.Item ? *FString::Printf(TEXT("; it replaces the press kept for 0x%08X"), uint32(S.Kept.Item)) : TEXT("")));
	S.Kept.Page = Page;
	S.Kept.Place = Place;
	S.Kept.Item = Item.Guid;
	return true;
}

int32 KeptPress()
{
	return State().Kept.Item;
}

bool TakeItemUse(const FBook& Book, int32 Page, int32 Place, int32 Rows, const FACEWorldObject& Item, const FWorld& W, int64 Serial, double Now)
{
	FState& S = State();
	if (S.Swap.Step != ESwapStep::None)
	{
		// The swap's fix: the sequence is ended by nothing but itself. A weapon slot's press is kept or dropped; any other item is used as always.
		return KeepPress(Page, Place, Item);
	}
	const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
	if (!E.SetCombatMode || !E.Wield || !NeedsPeaceFirst(Item, W))
	{
		return false;
	}
	FSwap& X = S.Swap;
	X.Step = ESwapStep::Peace;
	X.Weapon = Item.Guid;
	X.WeaponPlace = ACEEquipMask::MissileWeapon;
	X.bLauncher = IsMissileWeapon(Item);
	X.Mode = SwapModeOf(Item);
	// Between launchers, and with ammunition of another kind worn, the launcher is wielded at its place. A swap to or from a weapon
	// that is no launcher goes through his own item use, which picks the place and stows the weapon held (as measured).
	const FACEWorldObject* WornNow = WornAmmo(W);
	X.bUse = !(X.bLauncher && (WornLauncher(W) || (WornNow && (WornNow->AmmoType & Item.AmmoType) == 0))) && E.UseItem;
	X.Ammo = X.bLauncher ? AmmoAbove(Book, Page, Place, Rows, Item.AmmoType, W) : 0;
	X.Since = Now;
	X.AfterSerial = Serial;
	// The ammunition is this sequence's now, not the wait of an earlier press.
	S.Ammo = FPendingAmmo();
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: peace mode asked first for %s 0x%08X (kind %d), ammunition above 0x%08X"),
		X.bLauncher ? TEXT("launcher") : TEXT("weapon"), uint32(X.Weapon), Item.AmmoType, uint32(X.Ammo)));
	E.SetCombatMode(int32(ACECombatMode::NonCombat));
	return true;
}

namespace
{
	/** One run of the sequence on a read of the world made after its last request. */
	void DriveSwap(const FWorld& W, int64 Serial, double Now)
	{
		FSwap& X = State().Swap;
		if (X.Step == ESwapStep::None || Serial <= X.AfterSerial)
		{
			return;
		}
		auto Stop = [&X](const TCHAR* Why)
		{
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: stopped (%s), no further request"), Why));
			X = FSwap();
		};
		auto Next = [&X, Serial, Now](ESwapStep Step)
		{
			X.Step = Step;
			X.Since = Now;
			X.AfterSerial = Serial;
		};
		const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
		if (!W.bInWorld || W.bDead || !E.Wield || !E.SetCombatMode)
		{
			Stop(TEXT("not in the world, or dead"));
			return;
		}
		if (X.Step == ESwapStep::Mode)
		{
			// The swap's fix: nothing more is sent; the sequence ends with the server's answer (any confirmed mode), or without one.
			if (W.ConfirmedMode != 0)
			{
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: the mode request was answered (mode %d), the sequence has ended"), W.ConfirmedMode));
				X = FSwap();
			}
			else if (Now - X.Since > SwapModeWaitSeconds)
			{
				Stop(TEXT("the mode request was not answered in time"));
			}
			return;
		}
		if (Now - X.Since > (X.Step == ESwapStep::Peace ? SwapPeaceWaitSeconds : SwapWieldWaitSeconds))
		{
			Stop(X.Step == ESwapStep::Peace ? TEXT("peace mode was not confirmed in time") : X.Step == ESwapStep::Weapon ? TEXT("the launcher's wield did not end in time")
				: TEXT("the ammunition's wield did not end in time"));
			return;
		}
		const FACEWorldObject* Weapon = Find(W, X.Weapon);
		const FACEWorldObject* Ammo = Find(W, X.Ammo);
		// The last request: missile mode, once, with no wait before it, and only from the peace mode this sequence asked for (a mode
		// changed by hand meanwhile is left alone).
		auto AskMode = [&X, &W, &E, &Next, Now]
		{
			// The research's test switch: a wait between the wields seen and the request (the step is Ammo while it runs).
			if (const int32 WaitMs = CVarSwapMissileWaitMs.GetValueOnGameThread(); WaitMs > 0)
			{
				if (X.WornSince <= 0.0)
				{
					X.WornSince = Now;
				}
				if ((Now - X.WornSince) * 1000.0 < double(WaitMs))
				{
					if (X.Step != ESwapStep::Ammo)
					{
						Next(ESwapStep::Ammo);
					}
					return;
				}
			}
			if (W.ConfirmedMode == int32(ACECombatMode::NonCombat))
			{
				E.SetCombatMode(X.Mode);
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: the weapon is worn (a launcher with its ammunition), mode %d asked once"), X.Mode));
				// The swap's fix: the sequence runs until the server has answered (a weapon slot's press is kept meanwhile).
				Next(ESwapStep::Mode);
			}
			else
			{
				PersonalUIShortcutBars::Log(TEXT("missile swap: launcher and ammunition worn; the mode is no longer peace, nothing asked"));
				X = FSwap();
			}
		};
		switch (X.Step)
		{
		case ESwapStep::Peace:
			// The launcher only once the server is in peace mode: stowed in a combat mode it forces hand combat.
			if (W.ConfirmedMode != int32(ACECombatMode::NonCombat) || W.bSwapPending)
			{
				return;
			}
			if (!Weapon)
			{
				Stop(TEXT("the launcher is no longer carried"));
				return;
			}
			if (X.bUse)
			{
				E.UseItem(X.Weapon);
			}
			else
			{
				E.Wield(X.Weapon, X.WeaponPlace);
			}
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: peace mode confirmed, launcher 0x%08X wielded%s"), uint32(X.Weapon),
				X.bUse ? TEXT(" (his item use)") : TEXT("")));
			Next(ESwapStep::Weapon);
			return;
		case ESwapStep::Weapon:
			if (W.bSwapPending)
			{
				return;
			}
			if (!Weapon || !IsWielded(*Weapon, W.Player))
			{
				Stop(TEXT("the launcher was not wielded"));
				return;
			}
			if (X.bLauncher)
			{
				// The swap's fix: the ammunition above is wielded (here, in peace mode) only when it is of another class than the worn one,
				// or none is worn (the session stowed ammunition of another kind with the old launcher). Otherwise the worn stays.
				const FACEWorldObject* Worn = WornAmmo(W);
				if (Ammo && (!Worn || !SameClass(*Worn, *Ammo)))
				{
					E.Wield(X.Ammo, ACEEquipMask::MissileAmmo);
					X.bAmmoSent = true;
					PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: launcher worn, ammunition 0x%08X wielded (worn before: 0x%08X)"), uint32(X.Ammo),
						uint32(Worn ? Worn->Guid : 0)));
					Next(ESwapStep::Ammo);
					return;
				}
				if (!Worn || (Worn->AmmoType & Weapon->AmmoType) == 0)
				{
					// No fitting ammunition worn or in the slot above: the character stays in peace mode (gvbz, 2026-12-03: as retail).
					PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: launcher 0x%08X worn, no fitting ammunition worn or above: peace mode kept"), uint32(X.Weapon)));
					X = FSwap();
					PersonalUIShortcutBars::Notice(OutOfAmmoLine);
					return;
				}
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("missile swap: launcher worn, the worn ammunition 0x%08X stays"), uint32(Worn->Guid)));
			}
			AskMode();
			return;
		case ESwapStep::Ammo:
			if (W.bSwapPending)
			{
				return;
			}
			if (!Weapon || !IsWielded(*Weapon, W.Player))
			{
				Stop(TEXT("the launcher is no longer worn"));
				return;
			}
			if (X.bLauncher && (X.bAmmoSent ? !Ammo || !IsWielded(*Ammo, W.Player) : !WornAmmo(W)))
			{
				Stop(TEXT("the ammunition was not wielded"));
				return;
			}
			AskMode();
			return;
		default:
			return;
		}
	}
}

bool IsRequirementRefusal(const FString& Text)
{
	const FString T = Text.TrimStartAndEnd();
	auto Between = [&T](const TCHAR* Start, const TCHAR* End)
	{
		return T.StartsWith(Start, ESearchCase::CaseSensitive) && T.EndsWith(End, ESearchCase::CaseSensitive);
	};
	// Skill, attribute or vital too low; a skill to specialize; heritage (WeenieErrorWithString 0x04C9, 0x04CB, 0x04C6).
	return Between(TEXT("Your "), TEXT(" is too low to use that item's magic."))
		|| Between(TEXT("You must have "), TEXT(" specialized to use that item's magic."))
		|| Between(TEXT("You must be "), TEXT(" to use that item's magic."))
		// The level (a transient string).
		|| T == TEXT("You are not high enough level to use that!")
		// The essence's mastery (PetDevice.CheckUseRequirements: "You must be a <mastery> to use the <name>").
		|| (T.StartsWith(TEXT("You must be a"), ESearchCase::CaseSensitive) && T.Contains(TEXT(" to use the "), ESearchCase::CaseSensitive));
}

void Heard(const FString& Text, double Now)
{
	FState& S = State();
	if (S.CastAt < 0.0 || Now - S.CastAt > RefusalSeconds || !IsRequirementRefusal(Text))
	{
		return;
	}
	S.CastAt = -1.0;
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("Autocast refused by the server: '%s'"), *Text));
	PersonalUIShortcutBars::SetEssenceRow(S.CastPage, S.CastPlace, true, false, TEXT("a requirement refusal"));
}

void Listen(const TSharedPtr<FACESession>& Session)
{
	FState& S = State();
	if (S.Heard.Pin() == Session)
	{
		return;
	}
	if (const TSharedPtr<FACESession> Old = S.Heard.Pin(); Old && S.HeardHandle.IsValid())
	{
		Old->OnChatMessage.Remove(S.HeardHandle);
		Old->OnSelectionChanged.Remove(S.SelectionHandle);
		Old->OnItemUseRequested.Remove(S.UseHandle);
	}
	S.HeardHandle.Reset();
	S.SelectionHandle.Reset();
	S.UseHandle.Reset();
	S.Heard = Session;
	if (Session)
	{
		S.HeardHandle = Session->OnChatMessage.AddLambda([](const FString& Text, const FString&, int32)
		{
			Heard(Text, PersonalUIShortcutBars::ClockNow());
		});
		// Automation build 3: the selection's change at its own time (the event also comes with a health update: the serial tells), and
		// a spell cast through the held caster (a use of the caster on a target).
		S.SelectionHandle = Session->OnSelectionChanged.AddLambda([](const FACESelectedObject& Selected)
		{
			FState& St = State();
			if (Selected.SelectionSerial != St.EngSerial)
			{
				St.EngSerial = Selected.SelectionSerial;
				SelectionChanged(Selected.bValid ? Selected.Guid : 0, PersonalUIShortcutBars::ClockNow());
			}
		});
		S.UseHandle = Session->OnItemUseRequested.AddLambda([](int32 Source, int32 Target)
		{
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			FACEWorldObject Item, Creature;
			if (C && Target != 0 && C->GetWorldObject(Source, Item) && (Item.ItemType & ACEItemType::Caster) != 0 && C->GetWorldObject(Target, Creature)
				&& PersonalCreatureWatch::IsMonster(Creature, C->GetPlayerGuid()))
			{
				WandCast(Target, PersonalUIShortcutBars::ClockNow());
				// The same cast is a fight event for a Buff Sequence's Autocast.
				PersonalUIBuffSequence::NoteFight(PersonalUIShortcutBars::ClockNow());
			}
		});
	}
}

void SelectionChanged(int32 Guid, double Now)
{
	FState& S = State();
	S.EngSelected = Guid;
	S.EngSince = Now;
}

void WandCast(int32 Target, double Now)
{
	FState& S = State();
	S.WandTarget = Target;
	S.WandAt = Now;
}

bool IsEngaged(const FWorld& W, double Now)
{
	FState& S = State();
	// Without the session's event (a test's world): a selection first seen in this read is counted from it. With the event the
	// selection's own time is kept (the world read here can be a moment older than the event).
	if (!S.SelectionHandle.IsValid() && W.Selected != S.EngSelected)
	{
		SelectionChanged(W.Selected, Now);
	}
	// No combat mode, nothing selected, or not a creature that can be attacked (a dead one too): the count starts again.
	if (!W.bInWorld || !IsCombatMode(W.ConfirmedMode) || W.Selected == 0 || !W.bSelectedEnemy)
	{
		S.EngSince = Now;
		return false;
	}
	const double ActionAt = FMath::Max(W.SelectedAttackAt, S.WandTarget == W.Selected ? S.WandAt : 0.0);
	return ActionAt > 0.0 && ActionAt >= S.EngSince;
}

int32 SpiritIn(const FWorld& W)
{
	int32 Best = 0;
	for (const FACEWorldObject& Item : W.Inventory)
	{
		if (Item.WeenieClassId == SpiritClass && (!Best || uint32(Item.Guid) < uint32(Best)))
		{
			Best = Item.Guid;
		}
	}
	return Best;
}

void RowSwitched(int32 Page, int32 Place)
{
	State().NoSpiritShown.Remove(Key(Page, Place));
}

namespace
{
	/** Autofill Spirit: every slot that has it, on any page; one refill a pass. */
	void DriveAutofill(const FBook& Book, const FWorld& W, double Now)
	{
		FState& S = State();
		// Peace mode only (the confirmed one), the client not busy.
		if (!W.bInWorld || W.bDead || W.ConfirmedMode != int32(ACECombatMode::NonCombat) || W.bBusy || Now < S.NextFill)
		{
			return;
		}
		for (int32 I = 0; I < Book.Slots.Num(); ++I)
		{
			// Plan 51: a Summon slot's Autofill Spirit, on its default essence, below its own Autofill Spirit Below.
			const FSlot& Own = Book.Slots[I];
			if (Own.Kind != PersonalUIShortcuts::EKind::Summon || !Own.bAutofill)
			{
				continue;
			}
			const int32 Below = Own.FillBelow;
			const FSlot Slot = PersonalUISummon::ItemSlotOf(Own);
			const FACEWorldObject* Item = ItemOf(Slot, W);
			// Fewer uses left than the option says, and not full (a full essence is refused and nothing is used).
			if (!Item || !IsEssence(*Item) || Item->MaxStructure <= 0 || Item->Structure >= Below || Item->Structure >= Item->MaxStructure)
			{
				continue;
			}
			const int32 Spirit = SpiritIn(W);
			if (!Spirit)
			{
				bool bShown = false;
				S.NoSpiritShown.Add(I, &bShown);
				if (!bShown)
				{
					PersonalUIShortcutBars::Notice(NoSpiritLine);
				}
				continue;
			}
			// A spirit was found: the notice may show again later.
			S.NoSpiritShown.Reset();
			const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
			if (!E.UseWithTarget)
			{
				return;
			}
			E.UseWithTarget(Spirit, Item->Guid);
			S.NextFill = Now + ActWaitSeconds;
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Autofill Spirit: spirit 0x%08X used on '%s' 0x%08X (%d of %d uses left, below %d)"), uint32(Spirit), *Item->Name,
				uint32(Item->Guid), Item->Structure, Item->MaxStructure, Below));
			return;
		}
	}

	/** Autocast: the one slot that has it, on any page. */
	void DriveAutocast(const FBook& Book, const FWorld& W, double Now)
	{
		FState& S = State();
		// Plan 51: the Summon slot's (an Auto Buff slot has an Autocast of its own); its default essence.
		const int32 Index = Book.Slots.IndexOfByPredicate([](const FSlot& Slot) { return Slot.bAutocast && Slot.Kind == PersonalUIShortcuts::EKind::Summon; });
		if (Index == INDEX_NONE)
		{
			return;
		}
		// Automation build 3: an enemy selected and one own action at it since (read with every pass, so that leaving the combat mode
		// or the selection starts the count again).
		const bool bEngaged = IsEngaged(W, Now);
		if (!W.bInWorld || W.bDead || !IsCombatMode(W.ConfirmedMode) || !bEngaged)
		{
			// In peace mode (or a mode change pending) it does nothing.
			return;
		}
		if (W.bBusy || W.bPetOut || Now < S.NextCast)
		{
			return;
		}
		const FSlot Slot = PersonalUISummon::ItemSlotOf(Book.Slots[Index]);
		const FACEWorldObject* Item = ItemOf(Slot, W);
		if (!Item || !IsEssence(*Item) || (Item->MaxStructure > 0 && Item->Structure <= 0))
		{
			// None carried, or 0 uses left: it waits (the blocked mark shows).
			return;
		}
		if (Item->CooldownId > 0)
		{
			if (const double* End = W.Cooldowns.Find(Item->CooldownId); End && *End > Now)
			{
				return;
			}
		}
		if (W.Usable && !W.Usable(*Item))
		{
			return;
		}
		const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
		if (!E.UseItem)
		{
			return;
		}
		E.UseItem(Item->Guid);
		S.NextCast = Now + ActWaitSeconds;
		S.CastAt = Now;
		S.CastPage = Index / PersonalUIShortcuts::Places;
		S.CastPlace = Index % PersonalUIShortcuts::Places;
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Autocast: '%s' 0x%08X used (%d uses left), page %d"), *Item->Name, uint32(Item->Guid), Item->Structure,
			S.CastPage + 1));
	}
}

void Pass(const FBook& Book, const FWorld& W, int64 Serial, double Now)
{
	// Automation build 3: while a Buff Sequence runs nothing else is used from the Shortcut Menu (a use would break its cast). Automation
	// build B: nor on its way to and from the run (the modes, the casting item's wield, what was held put back).
	// Automation build C: nor while a recovery function acts or waits for its turn (it comes first in the one queue).
	if (!PersonalUIBuffSequence::IsRunning() && !PersonalUIBuffSequence::HasModeWork() && !PersonalUIRecovery::HoldsQueue())
	{
		DriveAutocast(Book, W, Now);
		DriveAutofill(Book, W, Now);
	}
	DriveSwap(W, Serial, Now);
	FPendingAmmo& P = State().Ammo;
	if (P.Ammo && Serial > P.AfterSerial)
	{
		if (Now - P.Since > AmmoWaitSeconds || !W.bInWorld)
		{
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("ammunition 0x%08X dropped: the weapon's swap did not end"), uint32(P.Ammo)));
			P = FPendingAmmo();
		}
		else if (!W.bSwapPending)
		{
			const FACEWorldObject* Weapon = Find(W, P.Weapon);
			const FACEWorldObject* Ammo = Find(W, P.Ammo);
			const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
			if (!Weapon || !IsWielded(*Weapon, W.Player))
			{
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("weapon 0x%08X was not wielded: no ammunition"), uint32(P.Weapon)));
			}
			else if (Ammo && !IsWielded(*Ammo, W.Player) && E.Wield)
			{
				// The swap's fix: worn ammunition is never changed in a combat mode, and never for another stack of its own class.
				const FACEWorldObject* Worn = WornAmmo(W);
				if (Worn && SameClass(*Worn, *Ammo))
				{
					PersonalUIShortcutBars::Log(FString::Printf(TEXT("ammunition 0x%08X not wielded: the worn 0x%08X is of its class"), uint32(P.Ammo), uint32(Worn->Guid)));
				}
				else if (Worn && !InPeace(W))
				{
					PersonalUIShortcutBars::Log(FString::Printf(TEXT("ammunition 0x%08X not wielded: other ammunition 0x%08X is worn in a combat mode"), uint32(P.Ammo),
						uint32(Worn->Guid)));
				}
				else
				{
					E.Wield(P.Ammo, ACEEquipMask::MissileAmmo);
					PersonalUIShortcutBars::Log(FString::Printf(TEXT("ammunition 0x%08X wielded after weapon 0x%08X"), uint32(P.Ammo), uint32(P.Weapon)));
				}
			}
			P = FPendingAmmo();
		}
	}
	// The swap's fix: the sequence has ended (however it ended): the kept press is run as a new press of its slot. Last in the pass:
	// the use reads the world again.
	if (FState& S = State(); S.Swap.Step == ESwapStep::None && S.Kept.Item != 0)
	{
		const FKept Kept = S.Kept;
		S.Kept = FKept();
		SayKept(FString::Printf(TEXT("missile swap: the sequence has ended, the kept press for 0x%08X is run (page %d, place %d)"), uint32(Kept.Item), Kept.Page + 1,
			Kept.Place + 1));
		if (!PersonalUIShortcutBars::UseAt(Kept.Page, Kept.Place, TEXT("kept press")))
		{
			SayKept(FString::Printf(TEXT("missile swap: the kept press did nothing ('%s')"), *PersonalUIShortcutBars::LastNotice()));
		}
	}
}

void Reset()
{
	FState& S = State();
	if (const TSharedPtr<FACESession> Old = S.Heard.Pin(); Old && S.HeardHandle.IsValid())
	{
		Old->OnChatMessage.Remove(S.HeardHandle);
		Old->OnSelectionChanged.Remove(S.SelectionHandle);
		Old->OnItemUseRequested.Remove(S.UseHandle);
	}
	S = FState();
}
}
