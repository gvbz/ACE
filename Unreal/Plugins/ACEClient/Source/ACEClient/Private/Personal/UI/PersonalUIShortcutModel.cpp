// New interface, the Shortcut Bars: the slot model and its file (PersonalUIShortcutModel.h).
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Personal/UI/PersonalUIShortcutElements.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace PersonalUIShortcuts
{
const TCHAR* KindName(EKind Kind)
{
	switch (Kind)
	{
	case EKind::Item: return TEXT("item");
	case EKind::Spell: return TEXT("spell");
	case EKind::Melee: return TEXT("melee");
	case EKind::Missile: return TEXT("missile");
	case EKind::Self: return TEXT("self");
	case EKind::Macro: return TEXT("macro");
	case EKind::Wand: return TEXT("wand");
	case EKind::Changer: return TEXT("changer");
	case EKind::Buffs: return TEXT("buffs");
	case EKind::HealthRecovery: return TEXT("health_recovery");
	case EKind::StaminaRecovery: return TEXT("stamina_recovery");
	case EKind::ManaRecovery: return TEXT("mana_recovery");
	case EKind::Summon: return TEXT("summon");
	default: return TEXT("empty");
	}
}

bool IsRecovery(EKind Kind)
{
	return Kind == EKind::HealthRecovery || Kind == EKind::StaminaRecovery || Kind == EKind::ManaRecovery;
}

TOptional<PersonalUIRecovery::EVital> VitalOf(EKind Kind)
{
	using PersonalUIRecovery::EVital;
	return Kind == EKind::HealthRecovery ? EVital::Health : Kind == EKind::StaminaRecovery ? EVital::Stamina : Kind == EKind::ManaRecovery ? EVital::Mana : TOptional<EVital>();
}

EKind RecoveryKind(PersonalUIRecovery::EVital Vital)
{
	using PersonalUIRecovery::EVital;
	return Vital == EVital::Stamina ? EKind::StaminaRecovery : Vital == EVital::Mana ? EKind::ManaRecovery : EKind::HealthRecovery;
}

EKind KindFromName(const FString& Name)
{
	for (const EKind K : {EKind::Item, EKind::Spell, EKind::Melee, EKind::Missile, EKind::Self, EKind::Macro, EKind::Wand, EKind::Changer, EKind::Buffs,
		EKind::HealthRecovery, EKind::StaminaRecovery, EKind::ManaRecovery, EKind::Summon})
	{
		if (Name.Equals(KindName(K), ESearchCase::IgnoreCase))
		{
			return K;
		}
	}
	return EKind::Empty;
}

const TCHAR* HeightWord(int32 Height)
{
	return Height == HeightHigh ? TEXT("High") : Height == HeightLow ? TEXT("Low") : TEXT("Medium");
}

bool FListItem::operator==(const FListItem& O) const
{
	return Guid == O.Guid && ClassId == O.ClassId && Name == O.Name && Icon == O.Icon && Overlay == O.Overlay && Underlay == O.Underlay && Effects == O.Effects
		&& ItemType == O.ItemType && Role == O.Role && Vital == O.Vital && Spell == O.Spell;
}

bool FSlot::operator==(const FSlot& O) const
{
	return Kind == O.Kind && Guid == O.Guid && Spell == O.Spell && Height == O.Height && ClassId == O.ClassId && Name == O.Name && Icon == O.Icon
		&& Overlay == O.Overlay && Underlay == O.Underlay && Effects == O.Effects && ItemType == O.ItemType && MaxStack == O.MaxStack && MacroText == O.MacroText
		&& MacroDelayMs == O.MacroDelayMs && Element == O.Element && bAutocast == O.bAutocast && bAutofill == O.bAutofill && bIdle == O.bIdle
		&& CastingItems == O.CastingItems && Recovery == O.Recovery && RecoveryItems == O.RecoveryItems && Added == O.Added && Essences == O.Essences
		&& FillBelow == O.FillBelow;
}

bool FSlot::Stacks() const
{
	// Melee weapon 0x1, armor 0x2, clothing 0x4, jewelry 0x8, caster 0x8000.
	return Kind == EKind::Item && (MaxStack > 0 ? MaxStack > 1 : (uint32(ItemType) & 0x800Fu) == 0);
}

FString FSlot::Title() const
{
	switch (Kind)
	{
	case EKind::Melee: return FString::Printf(TEXT("Melee %s"), HeightWord(Height));
	case EKind::Missile: return FString::Printf(TEXT("Missile %s"), HeightWord(Height));
	case EKind::Self: return TEXT("Target Self");
	case EKind::Wand: return Name.IsEmpty() ? FString(TEXT("Wand Spell")) : Name;
	case EKind::Changer: return FString::Printf(TEXT("Element Changer: %s"), PersonalUIShortcutElements::Name(Element));
	case EKind::Buffs: return TEXT("Auto Buff");
	case EKind::Summon: return TEXT("Summon");
	case EKind::HealthRecovery:
	case EKind::StaminaRecovery:
	case EKind::ManaRecovery: return PersonalUIRecovery::FunctionName(VitalOf(Kind).GetValue());
	case EKind::Empty: return TEXT("Empty Slot");
	default: return Name;
	}
}

FSlot FSlot::MakeSpell(int32 SpellId, const FString& InName, int32 InIcon)
{
	FSlot S;
	S.Kind = EKind::Spell;
	S.Spell = SpellId;
	S.Name = InName;
	S.Icon = InIcon;
	return S;
}

FSlot FSlot::MakeAttack(bool bMissile, int32 InHeight)
{
	FSlot S;
	S.Kind = bMissile ? EKind::Missile : EKind::Melee;
	S.Height = FMath::Clamp(InHeight, HeightHigh, HeightLow);
	return S;
}

FSlot FSlot::MakeSelf()
{
	FSlot S;
	S.Kind = EKind::Self;
	S.Icon = MainPackIcon;
	// The container ground, as the Action Deck draws the main pack (ACEItemType::Container).
	S.ItemType = 0x200;
	return S;
}

FSlot FSlot::MakeWand(int32 SpellId, const FString& SpellName, int32 SpellIcon)
{
	FSlot S;
	S.Kind = EKind::Wand;
	S.Spell = FMath::Max(0, SpellId);
	S.Name = S.Spell ? SpellName : FString();
	S.Icon = S.Spell ? SpellIcon : 0;
	return S;
}

FSlot FSlot::MakeChanger(int32 InElement)
{
	FSlot S;
	S.Kind = EKind::Changer;
	S.Element = FMath::Clamp(InElement, 0, PersonalUIShortcutElements::Count - 1);
	return S;
}

FSlot FSlot::MakeBuffs()
{
	FSlot S;
	S.Kind = EKind::Buffs;
	return S;
}

FSlot FSlot::MakeRecovery(PersonalUIRecovery::EVital Vital)
{
	FSlot S;
	S.Kind = RecoveryKind(Vital);
	S.Recovery = PersonalUIRecovery::Defaults(Vital);
	return S;
}

FSlot FSlot::MakeSummon()
{
	FSlot S;
	S.Kind = EKind::Summon;
	S.FillBelow = StartFillBelow();
	return S;
}

namespace
{
	int32 GStartFillBelow = 10;
}

int32 StartFillBelow()
{
	return GStartFillBelow;
}

void SetStartFillBelow(int32 Uses)
{
	GStartFillBelow = FMath::Clamp(Uses, MinFillBelow, MaxFillBelow);
}

FSlot FSlot::MakeMacro(const FString& InName, int32 InIcon, const FString& Commands, int32 DelayMs, int32 InItemType)
{
	FSlot S;
	S.Kind = EKind::Macro;
	S.Name = InName.TrimStartAndEnd();
	S.Icon = InIcon;
	S.ItemType = InItemType;
	S.MacroText = Commands;
	S.MacroDelayMs = FMath::Clamp(DelayMs, 0, MaxMacroDelayMs);
	return S;
}

int32 WrapPage(int32 Page, int32 Delta)
{
	return ((Page + Delta) % Pages + Pages) % Pages;
}

FString PlaceLabel(int32 Place)
{
	// HUD sizes side item (2026-11-29): "Row 1, Slot 1" to "Row 4, Slot 12": the slot counted within its row, row 1 the bottom row.
	return FString::Printf(TEXT("Row %d, Slot %d"), RowOf(Place) + 1, ColumnOf(Place) + 1);
}

FInputChord DefaultChord(int32 Place)
{
	if (Place < 0 || Place >= Places)
	{
		return FInputChord();
	}
	static const FKey Keys[Columns] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight,
		EKeys::Nine, EKeys::Zero, EKeys::Hyphen, EKeys::Equals};
	const int32 Row = RowOf(Place);
	// The Action Deck's rows: the bottom row plain, then Ctrl, then Shift, then Alt for the fourth row.
	return FInputChord(Keys[ColumnOf(Place)], Row == 2, Row == 1, Row == 3, false);
}

FString KeyLabel(const FInputChord& Chord, const TArray<FKey>& HeldKeys)
{
	if (!Chord.Key.IsValid())
	{
		return FString();
	}
	auto Short = [](const FKey& Key)
	{
		if (Key == EKeys::Hyphen) return FString(TEXT("-"));
		if (Key == EKeys::Equals) return FString(TEXT("="));
		return Key.GetDisplayName().ToString();
	};
	FString Out = FString(Chord.bCtrl ? TEXT("C+") : TEXT("")) + (Chord.bShift ? TEXT("S+") : TEXT("")) + (Chord.bAlt ? TEXT("A+") : TEXT(""))
		+ (Chord.bCmd ? TEXT("M+") : TEXT(""));
	for (const FKey& Held : HeldKeys)
	{
		Out += Short(Held) + TEXT("+");
	}
	return Out + Short(Chord.Key);
}

const FSlot& FBook::At(int32 InPage, int32 Place) const
{
	static const FSlot Empty;
	return IsValid(InPage, Place) ? Slots[InPage * Places + Place] : Empty;
}

FSlot& FBook::At(int32 InPage, int32 Place)
{
	static FSlot Scratch;
	Scratch = FSlot();
	return IsValid(InPage, Place) ? Slots[InPage * Places + Place] : Scratch;
}

int32 FBook::NumFilled() const
{
	int32 N = 0;
	for (const FSlot& S : Slots)
	{
		N += S.IsEmpty() ? 0 : 1;
	}
	return N;
}

bool FBook::operator==(const FBook& Other) const
{
	return Page == Other.Page && Slots == Other.Slots && ItemEnds.OrderIndependentCompareEqual(Other.ItemEnds);
}

bool Set(FBook& Book, int32 Page, int32 Place, const FSlot& Slot)
{
	if (!FBook::IsValid(Page, Place) || Book.At(Page, Place) == Slot)
	{
		return false;
	}
	Book.At(Page, Place) = Slot;
	return true;
}

bool Clear(FBook& Book, int32 Page, int32 Place)
{
	return Set(Book, Page, Place, FSlot());
}

bool Swap(FBook& Book, int32 Page, int32 From, int32 To)
{
	if (!FBook::IsValid(Page, From) || !FBook::IsValid(Page, To) || From == To || Book.At(Page, From) == Book.At(Page, To))
	{
		return false;
	}
	::Swap(Book.Slots[Page * Places + From], Book.Slots[Page * Places + To]);
	return true;
}

bool TurnPage(FBook& Book, int32 Delta)
{
	return SetPage(Book, WrapPage(Book.Page, Delta));
}

bool SetPage(FBook& Book, int32 Page)
{
	const int32 P = FMath::Clamp(Page, 0, Pages - 1);
	if (P == Book.Page)
	{
		return false;
	}
	Book.Page = P;
	return true;
}

int32 FirstEmpty(const FBook& Book, int32 Page, int32 Rows)
{
	for (int32 Row = 0; Row < ClampRows(Rows); ++Row)
	{
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			if (Book.At(Page, PlaceOf(Row, Column)).IsEmpty())
			{
				return PlaceOf(Row, Column);
			}
		}
	}
	return INDEX_NONE;
}

namespace
{
	/** Automation build C: a Recovery Items list ("recovery_items"), each entry with its role and vital. */
	TArray<TSharedPtr<FJsonValue>> ListToJson(const TArray<FListItem>& Items)
	{
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FListItem& I : Items)
		{
			TSharedRef<FJsonObject> IO = MakeShared<FJsonObject>();
			IO->SetNumberField(TEXT("guid"), I.Guid);
			IO->SetNumberField(TEXT("class"), I.ClassId);
			IO->SetStringField(TEXT("name"), I.Name);
			IO->SetNumberField(TEXT("icon"), I.Icon);
			IO->SetNumberField(TEXT("overlay"), I.Overlay);
			IO->SetNumberField(TEXT("underlay"), I.Underlay);
			IO->SetNumberField(TEXT("effects"), I.Effects);
			IO->SetNumberField(TEXT("item_type"), I.ItemType);
			if (I.Role)
			{
				IO->SetNumberField(TEXT("role"), I.Role);
			}
			if (I.Vital)
			{
				IO->SetNumberField(TEXT("vital"), I.Vital);
			}
			// Plan 51: a spell row (Additional Spells and Items).
			if (I.Spell)
			{
				IO->SetNumberField(TEXT("spell"), I.Spell);
			}
			List.Add(MakeShared<FJsonValueObject>(IO));
		}
		return List;
	}

	/** Its entries; an entry without an id, or listed twice, is skipped with a line. */
	void ListFromJson(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, TArray<FListItem>& Out, TFunctionRef<void(const FString&)> Problem)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!O->TryGetArrayField(Field, List))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& IV : *List)
		{
			const TSharedPtr<FJsonObject> IO = IV.IsValid() ? IV->AsObject() : nullptr;
			FListItem I;
			// Plan 51: a spell row has a spell and no item id; it is listed once too.
			if (IO)
			{
				IO->TryGetNumberField(TEXT("guid"), I.Guid);
				IO->TryGetNumberField(TEXT("spell"), I.Spell);
			}
			const bool bSpell = I.Guid == 0 && I.Spell > 0;
			if (!IO || (I.Guid == 0 && !bSpell)
				|| Out.ContainsByPredicate([&I, bSpell](const FListItem& E) { return bSpell ? E.IsSpell() && E.Spell == I.Spell : E.Guid == I.Guid; }))
			{
				Problem(FString::Printf(TEXT("%s: an entry without an id, or listed twice, skipped"), Field));
				continue;
			}
			if (!bSpell)
			{
				I.Spell = 0;
			}
			IO->TryGetNumberField(TEXT("class"), I.ClassId);
			IO->TryGetStringField(TEXT("name"), I.Name);
			IO->TryGetNumberField(TEXT("icon"), I.Icon);
			IO->TryGetNumberField(TEXT("overlay"), I.Overlay);
			IO->TryGetNumberField(TEXT("underlay"), I.Underlay);
			IO->TryGetNumberField(TEXT("effects"), I.Effects);
			IO->TryGetNumberField(TEXT("item_type"), I.ItemType);
			IO->TryGetNumberField(TEXT("role"), I.Role);
			IO->TryGetNumberField(TEXT("vital"), I.Vital);
			Out.Add(I);
		}
	}
}

TSharedRef<FJsonObject> ToJson(const FBook& Book)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), FileVersion);
	Root->SetNumberField(TEXT("page"), Book.Page + 1);
	TArray<TSharedPtr<FJsonValue>> PageList;
	for (int32 P = 0; P < Pages; ++P)
	{
		TArray<TSharedPtr<FJsonValue>> SlotList;
		for (int32 Place = 0; Place < Places; ++Place)
		{
			const FSlot& S = Book.At(P, Place);
			if (S.IsEmpty())
			{
				continue;
			}
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("place"), Place + 1);
			O->SetStringField(TEXT("kind"), KindName(S.Kind));
			switch (S.Kind)
			{
			case EKind::Item:
				O->SetNumberField(TEXT("guid"), S.Guid);
				O->SetNumberField(TEXT("class"), S.ClassId);
				O->SetStringField(TEXT("name"), S.Name);
				O->SetNumberField(TEXT("icon"), S.Icon);
				O->SetNumberField(TEXT("overlay"), S.Overlay);
				O->SetNumberField(TEXT("underlay"), S.Underlay);
				O->SetNumberField(TEXT("effects"), S.Effects);
				O->SetNumberField(TEXT("item_type"), S.ItemType);
				if (S.MaxStack > 0)
				{
					O->SetNumberField(TEXT("max_stack"), S.MaxStack);
				}
				// After-merge build 4b: an essence's two rows, written only when on.
				if (S.bAutocast)
				{
					O->SetBoolField(TEXT("autocast"), true);
				}
				if (S.bAutofill)
				{
					O->SetBoolField(TEXT("autofill"), true);
				}
				break;
			case EKind::Spell:
			case EKind::Wand:
				// A wand slot: the last spell it had (0 and no name before it had one).
				O->SetNumberField(TEXT("spell"), S.Spell);
				O->SetStringField(TEXT("name"), S.Name);
				O->SetNumberField(TEXT("icon"), S.Icon);
				break;
			case EKind::Melee:
			case EKind::Missile:
				O->SetNumberField(TEXT("height"), S.Height);
				break;
			case EKind::Buffs:
				// Automation build 3: a Buff Sequence slot's Autocast row, written only when on.
				if (S.bAutocast)
				{
					O->SetBoolField(TEXT("autocast"), true);
				}
				// Automation build 3 changes: Buff While Idle, only with Autocast on.
				if (S.bAutocast && S.bIdle)
				{
					O->SetBoolField(TEXT("idle"), true);
				}
				// Automation build B: its Casting Items, the default first, written only when there are any.
				if (S.CastingItems.Num())
				{
					TArray<TSharedPtr<FJsonValue>> List;
					for (const FListItem& I : S.CastingItems)
					{
						TSharedRef<FJsonObject> IO = MakeShared<FJsonObject>();
						IO->SetNumberField(TEXT("guid"), I.Guid);
						IO->SetNumberField(TEXT("class"), I.ClassId);
						IO->SetStringField(TEXT("name"), I.Name);
						IO->SetNumberField(TEXT("icon"), I.Icon);
						IO->SetNumberField(TEXT("overlay"), I.Overlay);
						IO->SetNumberField(TEXT("underlay"), I.Underlay);
						IO->SetNumberField(TEXT("effects"), I.Effects);
						IO->SetNumberField(TEXT("item_type"), I.ItemType);
						List.Add(MakeShared<FJsonValueObject>(IO));
					}
					O->SetArrayField(TEXT("casting_items"), List);
				}
				// Plan 51: its Additional Spells and Items, written only when there are any.
				if (S.Added.Num())
				{
					O->SetArrayField(TEXT("added"), ListToJson(S.Added));
				}
				break;
			case EKind::Summon:
				// Plan 51: Autocast and Autofill Spirit written only when on; Autofill Spirit Below always; the essences when there are any.
				if (S.bAutocast)
				{
					O->SetBoolField(TEXT("autocast"), true);
				}
				if (S.bAutofill)
				{
					O->SetBoolField(TEXT("autofill"), true);
				}
				O->SetNumberField(TEXT("fill_below"), S.FillBelow);
				if (S.Essences.Num())
				{
					O->SetArrayField(TEXT("essences"), ListToJson(S.Essences));
				}
				break;
			case EKind::HealthRecovery:
			case EKind::StaminaRecovery:
			case EKind::ManaRecovery:
				// Automation build C: Autocast written only when on; the options always; the items only when there are any.
				if (S.bAutocast)
				{
					O->SetBoolField(TEXT("autocast"), true);
				}
				O->SetObjectField(TEXT("recovery"), PersonalUIRecovery::ToJson(S.Recovery, VitalOf(S.Kind).GetValue()));
				if (S.RecoveryItems.Num())
				{
					O->SetArrayField(TEXT("recovery_items"), ListToJson(S.RecoveryItems));
				}
				break;
			case EKind::Changer:
				O->SetStringField(TEXT("element"), FString(PersonalUIShortcutElements::Name(S.Element)).ToLower());
				break;
			case EKind::Macro:
				O->SetStringField(TEXT("name"), S.Name);
				O->SetNumberField(TEXT("icon"), S.Icon);
				O->SetNumberField(TEXT("item_type"), S.ItemType);
				O->SetStringField(TEXT("macro"), S.MacroText);
				O->SetNumberField(TEXT("delay_ms"), S.MacroDelayMs);
				break;
			default:
				break;
			}
			SlotList.Add(MakeShared<FJsonValueObject>(O));
		}
		if (SlotList.Num())
		{
			TSharedRef<FJsonObject> PO = MakeShared<FJsonObject>();
			PO->SetNumberField(TEXT("page"), P + 1);
			PO->SetArrayField(TEXT("slots"), SlotList);
			PageList.Add(MakeShared<FJsonValueObject>(PO));
		}
	}
	Root->SetArrayField(TEXT("pages"), PageList);
	// Automation build 3 changes: the item spells the sequences cast, each with the played second at which it ends, and the played
	// clock, written only while an item spell is tracked by it. Second changes: the character's, not a slot's.
	if (Book.ItemEnds.Num())
	{
		TArray<int32> Spells;
		Book.ItemEnds.GetKeys(Spells);
		Spells.Sort();
		TArray<TSharedPtr<FJsonValue>> Casts;
		for (const int32 Spell : Spells)
		{
			TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
			C->SetNumberField(TEXT("spell"), Spell);
			C->SetNumberField(TEXT("ends"), Book.ItemEnds[Spell]);
			Casts.Add(MakeShared<FJsonValueObject>(C));
		}
		Root->SetArrayField(TEXT("item_casts"), Casts);
		Root->SetNumberField(TEXT("played"), Book.Played);
	}
	return Root;
}

bool FromJson(const TSharedPtr<FJsonObject>& Json, FBook& Out, FString& Error, TArray<FString>* Problems)
{
	Out = FBook();
	Error.Empty();
	int32 Version = 0;
	if (!Json || !Json->TryGetNumberField(TEXT("version"), Version))
	{
		Error = TEXT("not a Shortcut Bars file");
		return false;
	}
	if (Version != FileVersion)
	{
		Error = FString::Printf(TEXT("version %d (this client reads version %d)"), Version, FileVersion);
		return false;
	}
	int32 Page = 1;
	Json->TryGetNumberField(TEXT("page"), Page);
	Out.Page = FMath::Clamp(Page - 1, 0, Pages - 1);
	Json->TryGetNumberField(TEXT("played"), Out.Played);
	Out.Played = FMath::Max(0.0, Out.Played);
	// Second changes: the item spells' record, the character's ("item_casts" of the file) or, in an older file, a slot's (taken over:
	// the later end of a spell kept twice).
	auto ReadCasts = [&Out](const TSharedPtr<FJsonObject>& From)
	{
		const TArray<TSharedPtr<FJsonValue>>* Casts = nullptr;
		if (!From->TryGetArrayField(TEXT("item_casts"), Casts))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& CV : *Casts)
		{
			const TSharedPtr<FJsonObject> C = CV.IsValid() ? CV->AsObject() : nullptr;
			int32 Spell = 0;
			double Ends = 0.0;
			if (C && C->TryGetNumberField(TEXT("spell"), Spell) && Spell > 0 && C->TryGetNumberField(TEXT("ends"), Ends))
			{
				double& Kept = Out.ItemEnds.FindOrAdd(Spell);
				Kept = FMath::Max(Kept, Ends);
			}
		}
	};
	ReadCasts(Json);
	const TArray<TSharedPtr<FJsonValue>>* PageList = nullptr;
	if (!Json->TryGetArrayField(TEXT("pages"), PageList))
	{
		return true;
	}
	auto Problem = [Problems](const FString& Text)
	{
		if (Problems)
		{
			Problems->Add(Text);
		}
	};
	for (const TSharedPtr<FJsonValue>& PV : *PageList)
	{
		const TSharedPtr<FJsonObject> PO = PV.IsValid() ? PV->AsObject() : nullptr;
		int32 P = 0;
		const TArray<TSharedPtr<FJsonValue>>* SlotList = nullptr;
		if (!PO || !PO->TryGetNumberField(TEXT("page"), P) || P < 1 || P > Pages || !PO->TryGetArrayField(TEXT("slots"), SlotList))
		{
			Problem(TEXT("a page entry without a page number from 1 to 8 skipped"));
			continue;
		}
		for (const TSharedPtr<FJsonValue>& SV : *SlotList)
		{
			const TSharedPtr<FJsonObject> O = SV.IsValid() ? SV->AsObject() : nullptr;
			int32 Place = 0;
			FString Kind;
			if (!O || !O->TryGetNumberField(TEXT("place"), Place) || Place < 1 || Place > Places || !O->TryGetStringField(TEXT("kind"), Kind))
			{
				Problem(FString::Printf(TEXT("page %d: a slot without a place from 1 to 48 or a kind skipped"), P));
				continue;
			}
			FSlot S;
			S.Kind = KindFromName(Kind);
			O->TryGetNumberField(TEXT("guid"), S.Guid);
			O->TryGetNumberField(TEXT("spell"), S.Spell);
			O->TryGetNumberField(TEXT("height"), S.Height);
			O->TryGetNumberField(TEXT("class"), S.ClassId);
			O->TryGetStringField(TEXT("name"), S.Name);
			O->TryGetNumberField(TEXT("icon"), S.Icon);
			O->TryGetNumberField(TEXT("overlay"), S.Overlay);
			O->TryGetNumberField(TEXT("underlay"), S.Underlay);
			O->TryGetNumberField(TEXT("effects"), S.Effects);
			O->TryGetNumberField(TEXT("item_type"), S.ItemType);
			O->TryGetNumberField(TEXT("max_stack"), S.MaxStack);
			O->TryGetStringField(TEXT("macro"), S.MacroText);
			O->TryGetNumberField(TEXT("delay_ms"), S.MacroDelayMs);
			// After-merge build 4b: missing (an older file) reads as off.
			O->TryGetBoolField(TEXT("autocast"), S.bAutocast);
			O->TryGetBoolField(TEXT("autofill"), S.bAutofill);
			O->TryGetBoolField(TEXT("idle"), S.bIdle);
			FString ElementName;
			O->TryGetStringField(TEXT("element"), ElementName);
			S.Element = PersonalUIShortcutElements::FromName(ElementName);
			const bool bBad = S.Kind == EKind::Empty || (S.Kind == EKind::Spell && S.Spell <= 0)
				|| ((S.Kind == EKind::Melee || S.Kind == EKind::Missile) && (S.Height < HeightHigh || S.Height > HeightLow))
				|| (S.Kind == EKind::Macro && (S.Name.IsEmpty() || S.MacroText.IsEmpty())) || (S.Kind == EKind::Item && S.Name.IsEmpty())
				|| (S.Kind == EKind::Changer && S.Element == INDEX_NONE);
			if (bBad)
			{
				Problem(FString::Printf(TEXT("page %d place %d: a slot of kind '%s' that cannot be used skipped"), P, Place, *Kind));
				continue;
			}
			if (S.Kind == EKind::Self)
			{
				S = FSlot::MakeSelf();
			}
			else if (S.Kind == EKind::Wand)
			{
				S = FSlot::MakeWand(S.Spell, S.Name, S.Icon);
			}
			else if (S.Kind == EKind::Changer)
			{
				S = FSlot::MakeChanger(S.Element);
			}
			else
			{
				S.Element = 0;
			}
			if (S.Kind == EKind::Buffs)
			{
				// Automation build 3: a Buff Sequence slot keeps only its Autocast row, and Buff While Idle with it.
				const bool bAuto = S.bAutocast, bIdle = S.bAutocast && S.bIdle;
				S = FSlot::MakeBuffs();
				S.bAutocast = bAuto;
				S.bIdle = bIdle;
				// Automation build B: its Casting Items, an item once (an entry without an id is skipped).
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if (O->TryGetArrayField(TEXT("casting_items"), List))
				{
					for (const TSharedPtr<FJsonValue>& IV : *List)
					{
						const TSharedPtr<FJsonObject> IO = IV.IsValid() ? IV->AsObject() : nullptr;
						FListItem I;
						if (!IO || !IO->TryGetNumberField(TEXT("guid"), I.Guid) || I.Guid == 0 || S.CastingItems.ContainsByPredicate([&I](const FListItem& E) { return E.Guid == I.Guid; }))
						{
							Problem(FString::Printf(TEXT("page %d place %d: a casting item without an id, or listed twice, skipped"), P, Place));
							continue;
						}
						IO->TryGetNumberField(TEXT("class"), I.ClassId);
						IO->TryGetStringField(TEXT("name"), I.Name);
						IO->TryGetNumberField(TEXT("icon"), I.Icon);
						IO->TryGetNumberField(TEXT("overlay"), I.Overlay);
						IO->TryGetNumberField(TEXT("underlay"), I.Underlay);
						IO->TryGetNumberField(TEXT("effects"), I.Effects);
						IO->TryGetNumberField(TEXT("item_type"), I.ItemType);
						S.CastingItems.Add(I);
					}
				}
				// Plan 51: its Additional Spells and Items.
				ListFromJson(O, TEXT("added"), S.Added, [&](const FString& Text) { Problem(FString::Printf(TEXT("page %d place %d: %s"), P, Place, *Text)); });
				// Automation build 3 changes: the item spells it cast, in a file from before the second changes: taken over.
				ReadCasts(O);
			}
			else if (S.Kind == EKind::Summon)
			{
				// Plan 51: Summon keeps Autocast, Autofill Spirit, Autofill Spirit Below (checked) and its essences (items only).
				const bool bAuto = S.bAutocast, bFill = S.bAutofill;
				int32 Below = StartFillBelow();
				O->TryGetNumberField(TEXT("fill_below"), Below);
				S = FSlot::MakeSummon();
				S.bAutocast = bAuto;
				S.bAutofill = bFill;
				S.FillBelow = FMath::Clamp(Below, MinFillBelow, MaxFillBelow);
				ListFromJson(O, TEXT("essences"), S.Essences, [&](const FString& Text) { Problem(FString::Printf(TEXT("page %d place %d: %s"), P, Place, *Text)); });
				S.Essences.RemoveAll([](const FListItem& E) { return E.Guid == 0; });
			}
			else if (S.Kind == EKind::Item && (S.bAutocast || S.bAutofill))
			{
				// Plan 51 (gvbz, 2026-12-13): an essence slot saved with Autocast or Autofill Spirit on (only an essence's slot had the rows)
				// becomes a Summon slot with that essence as the default and the same settings.
				FListItem Essence;
				Essence.Guid = S.Guid;
				Essence.ClassId = S.ClassId;
				Essence.Name = S.Name;
				Essence.Icon = S.Icon;
				Essence.Overlay = S.Overlay;
				Essence.Underlay = S.Underlay;
				Essence.Effects = S.Effects;
				Essence.ItemType = S.ItemType;
				const bool bAuto = S.bAutocast, bFill = S.bAutofill;
				S = FSlot::MakeSummon();
				S.bAutocast = bAuto;
				S.bAutofill = bFill;
				if (Essence.Guid != 0)
				{
					S.Essences.Add(Essence);
				}
				Problem(FString::Printf(TEXT("page %d place %d: an essence slot with Autocast or Autofill Spirit made a Summon slot"), P, Place));
			}
			else if (IsRecovery(S.Kind))
			{
				// Automation build C: a recovery slot keeps its Autocast row, its options (checked) and its Recovery Items.
				const bool bAuto = S.bAutocast;
				const PersonalUIRecovery::EVital Vital = VitalOf(S.Kind).GetValue();
				S = FSlot::MakeRecovery(Vital);
				S.bAutocast = bAuto;
				const TSharedPtr<FJsonObject>* Options = nullptr;
				TArray<FString> OptionProblems;
				S.Recovery = PersonalUIRecovery::FromJson(O->TryGetObjectField(TEXT("recovery"), Options) ? *Options : nullptr, Vital, &OptionProblems);
				for (const FString& Text : OptionProblems)
				{
					Problem(FString::Printf(TEXT("page %d place %d: %s"), P, Place, *Text));
				}
				ListFromJson(O, TEXT("recovery_items"), S.RecoveryItems, [&](const FString& Text) { Problem(FString::Printf(TEXT("page %d place %d: %s"), P, Place, *Text)); });
			}
			else
			{
				// Plan 51: a plain item slot has no automation rows.
				S.bAutocast = false;
				S.bAutofill = false;
			}
			if (S.Kind != EKind::Buffs)
			{
				S.bIdle = false;
			}
			S.MacroDelayMs = FMath::Clamp(S.MacroDelayMs, 0, MaxMacroDelayMs);
			Out.At(P - 1, Place - 1) = S;
		}
	}
	// Automation build 3 step A: a file with more than one Autocast of a kind keeps the first in page order.
	KeepOneAutocast(Out, Problems);
	return true;
}

EAutoKind AutoKindOf(const FSlot& Slot)
{
	// Plan 51: one Summon slot has Autocast; an item slot has none since.
	switch (Slot.Kind)
	{
	case EKind::Buffs: return EAutoKind::Buffs;
	case EKind::Summon: return EAutoKind::Essence;
	// Automation build C: one slot per recovery function.
	case EKind::HealthRecovery: return EAutoKind::HealthRecovery;
	case EKind::StaminaRecovery: return EAutoKind::StaminaRecovery;
	case EKind::ManaRecovery: return EAutoKind::ManaRecovery;
	default: return EAutoKind::None;
	}
}

int32 AutocastHolder(const FBook& Book, EAutoKind Kind, int32 Except)
{
	if (Kind == EAutoKind::None)
	{
		return INDEX_NONE;
	}
	for (int32 I = 0; I < Book.Slots.Num(); ++I)
	{
		if (I != Except && Book.Slots[I].bAutocast && AutoKindOf(Book.Slots[I]) == Kind)
		{
			return I;
		}
	}
	return INDEX_NONE;
}

int32 KeepOneAutocast(FBook& Book, TArray<FString>* Problems)
{
	int32 Off = 0;
	for (const EAutoKind Kind : {EAutoKind::Buffs, EAutoKind::Essence, EAutoKind::HealthRecovery, EAutoKind::StaminaRecovery, EAutoKind::ManaRecovery})
	{
		const int32 First = AutocastHolder(Book, Kind);
		for (int32 I = First + 1; First != INDEX_NONE && I < Book.Slots.Num(); ++I)
		{
			FSlot& S = Book.Slots[I];
			if (S.bAutocast && AutoKindOf(S) == Kind)
			{
				S.bAutocast = false;
				// Buff While Idle goes off with it (as SetBuffsAutocast turns it off).
				S.bIdle = false;
				++Off;
				if (Problems)
				{
					Problems->Add(FString::Printf(TEXT("page %d place %d: Autocast off (page %d place %d has it; one %s slot at a time)"), I / Places + 1, I % Places + 1,
						First / Places + 1, First % Places + 1, *S.Title()));
				}
			}
		}
	}
	return Off;
}

FString Folder()
{
	return FPaths::ProjectSavedDir() / TEXT("Personal/ShortcutBars");
}

FString FileName(const FString& Server, int32 PlayerGuid)
{
	// As the Action Deck names its files (MD5 of the server's name, the player's id), in the new interface's own folder.
	return FString::Printf(TEXT("%s.%08X.json"), *FMD5::HashAnsiString(*Server), uint32(PlayerGuid));
}

bool SaveFile(const FBook& Book, const FString& Path)
{
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	if (!FJsonSerializer::Serialize(ToJson(Book), Writer))
	{
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const FString Temp = Path + TEXT(".tmp");
	return FFileHelper::SaveStringToFile(Text, *Temp) && IFileManager::Get().Move(*Path, *Temp, true, true);
}

bool LoadFile(const FString& Path, FBook& Out, FString& Error)
{
	Error.Empty();
	Out = FBook();
	if (IFileManager::Get().FileSize(*Path) > 2 * 1024 * 1024)
	{
		Error = TEXT("over 2 MB");
		return false;
	}
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Json;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json)
	{
		Error = TEXT("not JSON");
		return false;
	}
	return FromJson(Json, Out, Error);
}
}
