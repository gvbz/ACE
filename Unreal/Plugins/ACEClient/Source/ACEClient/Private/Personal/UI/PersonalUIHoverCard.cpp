// New interface, Hover Descriptions: the card's content (PersonalUIHoverCard.h). The layout is in PersonalUIHoverCardLayout.cpp.
#include "Personal/UI/PersonalUIHoverCard.h"

// Inside the card's namespace: its names are seen with no using directive, which a unity build would carry into the next file.
namespace PersonalUIHoverCard::CardData
{
	using PersonalUIItemDb::FDetails;

	// Decal's ObjectClass numbers (PersonalObjectClass.h).
	constexpr int32 ClassMelee = 1, ClassArmor = 2, ClassClothing = 3, ClassJewelry = 4, ClassFood = 6, ClassMoney = 7, ClassMissile = 9,
		ClassContainer = 10, ClassGem = 11, ClassComponent = 12, ClassKey = 13, ClassTradeNote = 15, ClassManaStone = 16, ClassPlant = 17,
		ClassKit = 29, ClassLockpick = 30, ClassCaster = 31, ClassBundle = 32, ClassBook = 33, ClassJournal = 34, ClassFoci = 38,
		ClassSalvage = 39, ClassUst = 40, ClassScroll = 42;
	// The item types and the equip place the rules read (ACEItemType, ACEEquipMask).
	constexpr int32 TypeMelee = 0x1, TypeArmor = 0x2, TypeClothing = 0x4, TypeMissile = 0x100;
	constexpr int64 SlotShield = 0x00200000;
	// The weapon profile and the protections under Decal's keys (PersonalUIItemDb::DetailsOf).
	constexpr uint32 KeyWeaponTime = 218103839u, KeyDamageType = 218103841u, KeyDamage = 218103842u;
	constexpr uint32 KeyVariance = 167772171u, KeyOffense = 167772172u, KeyVelocity = 167772173u, KeyDamageMod = 167772174u, KeyProtection = 167772160u;
	constexpr int32 SkillArcaneLore = 14, SkillSummoning = 54;

	int32 Int(const FDetails& D, uint32 Key)
	{
		return D.Ints.FindRef(Key);
	}

	FString Str(const FDetails& D, uint32 Key)
	{
		return D.Strings.FindRef(Key);
	}

	/** An enchantment word's ink for a value: green when raised, red when lowered, else the usual ink. */
	EInk Raised(uint32 Word, uint32 Bit, EInk Usual = EInk::White)
	{
		if (!(Word & Bit))
		{
			return Usual;
		}
		return (Word & (Bit << 16)) ? EInk::Green : EInk::Red;
	}

	FRow& Add(FSection& S, ERow Kind, const FString& Label, const FString& Value = FString(), EInk ValueInk = EInk::White, EInk LabelInk = EInk::Muted)
	{
		FRow& R = S.Rows.AddDefaulted_GetRef();
		R.Kind = Kind;
		R.Label = Label;
		R.Value = Value;
		R.ValueInk = ValueInk;
		R.LabelInk = LabelInk;
		return R;
	}

	void Title(FSection& S, const FString& Text, const FString& Right = FString())
	{
		Add(S, ERow::Title, Text, Right, EInk::Muted, EInk::Gold);
	}

	void Commit(FCard& Card, FSection&& S)
	{
		// A section with nothing is not in the card (a title alone is nothing).
		const bool bOnlyTitle = S.Rows.Num() == 1 && S.Rows[0].Kind == ERow::Title;
		if (!S.Rows.IsEmpty() && !bOnlyTitle)
		{
			Card.Sections.Add(MoveTemp(S));
		}
	}

	FString DamageTypes(int32 Mask, const TCHAR* Electric = TEXT("Electric"))
	{
		static const TPair<int32, const TCHAR*> Names[] = {{1, TEXT("Slashing")}, {2, TEXT("Piercing")}, {4, TEXT("Bludgeoning")}, {8, TEXT("Cold")},
			{16, TEXT("Fire")}, {32, TEXT("Acid")}, {64, nullptr}, {128, TEXT("Health")}, {256, TEXT("Stamina")}, {512, TEXT("Mana")}, {1024, TEXT("Nether")}};
		FString Out;
		for (const TPair<int32, const TCHAR*>& E : Names)
		{
			if (Mask & E.Key)
			{
				Out += Out.IsEmpty() ? TEXT("") : TEXT("/");
				Out += E.Value ? E.Value : Electric;
			}
		}
		return Out;
	}

	const TCHAR* WorkmanshipWord(int32 Level)
	{
		static const TCHAR* Quality[] = {TEXT("Unknown"), TEXT("Poorly crafted"), TEXT("Well-crafted"), TEXT("Finely crafted"), TEXT("Exquisitely crafted"),
			TEXT("Magnificent"), TEXT("Nearly flawless"), TEXT("Flawless"), TEXT("Utterly flawless"), TEXT("Incomparable"), TEXT("Priceless")};
		return Quality[FMath::Clamp(Level, 0, 10)];
	}

	const TCHAR* WeaponType(int32 Type)
	{
		static const TCHAR* Types[] = {TEXT(""), TEXT("Unarmed Weapon"), TEXT("Sword"), TEXT("Axe"), TEXT("Mace"), TEXT("Spear"), TEXT("Dagger"), TEXT("Staff"),
			TEXT("Bow"), TEXT("Crossbow"), TEXT("Thrown Weapon")};
		return Type > 0 && Type < UE_ARRAY_COUNT(Types) ? Types[Type] : TEXT("");
	}

	FString Covers(uint32 Coverage)
	{
		static const TPair<uint32, const TCHAR*> Parts[] = {{0x4000, TEXT("Head")}, {0x408, TEXT("Chest")}, {0x810, TEXT("Abdomen")}, {0x1020, TEXT("Upper Arms")},
			{0x2040, TEXT("Lower Arms")}, {0x8000, TEXT("Hands")}, {0x102, TEXT("Upper Legs")}, {0x204, TEXT("Lower Legs")}, {0x10000, TEXT("Feet")}};
		TArray<FString> Out;
		for (const TPair<uint32, const TCHAR*>& P : Parts)
		{
			if (Coverage & P.Key)
			{
				Out.Add(P.Value);
			}
		}
		return Out.IsEmpty() ? FString() : TEXT("Covers ") + FString::Join(Out, TEXT(", "));
	}

	bool IsEssence(const FDetails* D)
	{
		return D && (Int(*D, 366) == SkillSummoning || Int(*D, 368) == SkillSummoning);
	}

	bool IsLauncher(const FItem& Item)
	{
		return Item.Class == ClassMissile || (Item.Icon.ItemType & TypeMissile) != 0;
	}

	FString NameOf(const TFunction<FString(int32)>& Fn, int32 Id, const TCHAR* Word)
	{
		FString Name = Fn ? Fn(Id) : FString();
		return Name.IsEmpty() ? FString::Printf(TEXT("%s %d"), Word, Id) : Name;
	}

	/** A number with at most Digits decimals and no trailing zeros (3.25, 2.2, 3). */
	FString Short(double Value, int32 Digits = 2)
	{
		FString Out = FString::Printf(TEXT("%.*f"), Digits, Value);
		if (Out.Contains(TEXT(".")))
		{
			while (Out.EndsWith(TEXT("0")))
			{
				Out.LeftChopInline(1);
			}
			if (Out.EndsWith(TEXT(".")))
			{
				Out.LeftChopInline(1);
			}
		}
		return Out;
	}

	/** A gem count's name: Rubies, Fire Opals, White Jade (the materials retail counts in pieces keep their name). */
	FString GemName(const FString& Material, int32 Type, int32 Count)
	{
		if (Count == 1)
		{
			return Material;
		}
		switch (Type)
		{
		case 38: return TEXT("Rubies");
		case 11: case 24: case 27: case 28: case 29: case 32: case 36: case 37: case 40: case 45: case 46: return Material;
		case 26: case 49: return Material + TEXT("es");
		default: return Material + TEXT("s");
		}
	}

	// --- Requires ---------------------------------------------------------------------------------------------------------------

	/** Met, not met, or not judged (no character). */
	EInk Met(const FViewer& V, TOptional<bool> bMet)
	{
		return !V.bValid || !bMet.IsSet() ? EInk::White : (*bMet ? EInk::Green : EInk::Red);
	}

	void Need(FSection& S, const FViewer& V, const FString& Label, int32 Value, TOptional<bool> bMet)
	{
		Add(S, ERow::Row, Label, Number(Value), Met(V, bMet), EInk::White);
	}

	/** A need with no number (Specialized Summoning, Throne of Destiny to use): the label takes the ink. */
	void NeedWord(FSection& S, const FViewer& V, const FString& Label, TOptional<bool> bMet)
	{
		Add(S, ERow::Row, Label, FString(), EInk::White, Met(V, bMet));
	}

	const TCHAR* AttributeName(int32 Id)
	{
		static const TCHAR* Names[] = {TEXT(""), TEXT("Strength"), TEXT("Endurance"), TEXT("Quickness"), TEXT("Coordination"), TEXT("Focus"), TEXT("Self")};
		return Id > 0 && Id < 7 ? Names[Id] : TEXT("");
	}

	/** The vital of a vital number (1, 2 health; 3, 4 stamina; 5, 6 mana): its name and its place in FViewer. */
	const TCHAR* VitalName(int32 Id, int32& OutIndex)
	{
		OutIndex = Id <= 2 ? 0 : Id <= 4 ? 1 : 2;
		return OutIndex == 0 ? TEXT("Health") : OutIndex == 1 ? TEXT("Stamina") : TEXT("Mana");
	}

	TOptional<bool> SkillMet(const FViewer& V, int32 Skill, int32 Value, bool bBase)
	{
		const FViewerSkill* S = V.Skills.Find(Skill);
		return S ? TOptional<bool>((bBase ? S->Base : S->Current) >= Value) : TOptional<bool>();
	}

	void BuildRequires(FCard& Card, const FDetails& D, const FViewer& V, const FNames& Names)
	{
		FSection S;
		S.Id = ESection::Requires;
		Title(S, TEXT("Requires"));
		// A need that names a skill the client has no name for is not shown (skills 11 and 2 on ace-test: retired skills).
		auto SkillName = [&Names](int32 Skill) { return Skill > 0 && Names.Skill ? Names.Skill(Skill) : FString(); };
		// To wield. A level limit and a level wield requirement give one row with the higher level.
		int32 MinLevel = Int(D, 86);
		const int32 MaxLevel = Int(D, 87);
		for (const uint32 Base : {158u, 270u, 273u, 276u})
		{
			if (Int(D, Base) == 7)
			{
				MinLevel = FMath::Max(MinLevel, Int(D, Base + 2));
			}
		}
		if (MinLevel > 0 || MaxLevel > 0)
		{
			const FString Text = MinLevel > 0 && MaxLevel > 0 ? (MinLevel == MaxLevel ? Number(MinLevel) : FString::Printf(TEXT("%d to %d"), MinLevel, MaxLevel))
				: MinLevel > 0 ? Number(MinLevel) : FString::Printf(TEXT("up to %d"), MaxLevel);
			const bool bMet = (MinLevel <= 0 || V.Level >= MinLevel) && (MaxLevel <= 0 || V.Level <= MaxLevel);
			Add(S, ERow::Row, TEXT("Level to wield"), Text, Met(V, bMet), EInk::White);
		}
		if (D.Bools.FindRef(85))
		{
			const FString Owner = Str(D, 25);
			NeedWord(S, V, (Owner.IsEmpty() ? FString(TEXT("The original owner")) : Owner) + TEXT(" to wield"),
				Owner.IsEmpty() ? TOptional<bool>() : TOptional<bool>(Owner == V.Name));
		}
		if (Int(D, 26) == 1)
		{
			NeedWord(S, V, TEXT("Throne of Destiny to use"), TOptional<bool>());
		}
		if (const int32 Heritage = Int(D, 324))
		{
			NeedWord(S, V, NameOf(Names.Heritage, Heritage, TEXT("Heritage")) + TEXT(" to wield"), V.Heritage ? TOptional<bool>(V.Heritage == Heritage) : TOptional<bool>());
		}
		for (const uint32 Base : {158u, 270u, 273u, 276u})
		{
			const int32 Type = Int(D, Base), Stat = Int(D, Base + 1), Value = Int(D, Base + 2);
			if (!Type)
			{
				continue;
			}
			if (Type == 7)
			{
				// In the one Level to wield row above.
			}
			else if (Type == 1 || Type == 2)
			{
				if (const FString Skill = SkillName(Stat); !Skill.IsEmpty())
				{
					Need(S, V, FString(Type == 2 ? TEXT("Base ") : TEXT("")) + Skill + TEXT(" to wield"), Value, SkillMet(V, Stat, Value, Type == 2));
				}
			}
			else if (Type == 8)
			{
				if (const FString Skill = SkillName(Stat); !Skill.IsEmpty())
				{
					const FViewerSkill* Sk = V.Skills.Find(Stat);
					NeedWord(S, V, FString(Value >= 3 ? TEXT("Specialized ") : TEXT("Trained ")) + Skill,
						Sk ? TOptional<bool>(Sk->Training >= (Value >= 3 ? 3 : 2)) : TOptional<bool>());
				}
			}
			else if ((Type == 3 || Type == 4) && Stat > 0 && Stat < 7)
			{
				Need(S, V, FString(Type == 4 ? TEXT("Base ") : TEXT("")) + AttributeName(Stat) + TEXT(" to wield"), Value,
					(Type == 4 ? V.AttributeBase[Stat] : V.Attribute[Stat]) >= Value);
			}
			else if ((Type == 5 || Type == 6) && Stat > 0 && Stat < 7)
			{
				int32 Index = 0;
				const TCHAR* Name = VitalName(Stat, Index);
				Need(S, V, FString(Type == 6 ? TEXT("Base ") : TEXT("")) + Name + TEXT(" to wield"), Value, (Type == 6 ? V.VitalBase[Index] : V.Vital[Index]) >= Value);
			}
			else if (Type == 9 || Type == 10)
			{
				const TCHAR* Standing = Stat == 287 ? TEXT("Celestial Hand") : Stat == 288 ? TEXT("Eldrytch Web") : Stat == 289 ? TEXT("Radiant Blood") : TEXT("Standing");
				Need(S, V, FString(Standing) + TEXT(" standing to wield"), Value, TOptional<bool>());
			}
			else if (Type == 12)
			{
				NeedWord(S, V, NameOf(Names.Heritage, Value, TEXT("Heritage")) + TEXT(" to wield"), V.Heritage ? TOptional<bool>(V.Heritage == Value) : TOptional<bool>());
			}
		}
		// To use.
		if (const int32 Level = Int(D, 369); Level > 0)
		{
			Need(S, V, TEXT("Level to use"), Level, V.Level >= Level);
		}
		if (const int32 Skill = Int(D, 366), Minimum = Int(D, 367); Skill && Minimum && !SkillName(Skill).IsEmpty())
		{
			Need(S, V, SkillName(Skill) + TEXT(" to use"), Minimum, SkillMet(V, Skill, Minimum, false));
		}
		if (const int32 Skill = Int(D, 368); Skill && !SkillName(Skill).IsEmpty())
		{
			const FViewerSkill* Sk = V.Skills.Find(Skill);
			NeedWord(S, V, TEXT("Specialized ") + SkillName(Skill), Sk ? TOptional<bool>(Sk->Training >= 3) : TOptional<bool>());
		}
		// To activate.
		if (const int32 Lore = Int(D, 109); Lore > 0)
		{
			Need(S, V, TEXT("Arcane Lore to activate"), Lore, SkillMet(V, SkillArcaneLore, Lore, false));
		}
		// A rank of 0 asks for nothing (the examine window prints it all the same).
		if (Int(D, 110) > 0)
		{
			Need(S, V, TEXT("Allegiance Rank to activate"), Int(D, 110), V.AllegianceRank >= 0 ? TOptional<bool>(V.AllegianceRank >= Int(D, 110)) : TOptional<bool>());
		}
		if (const int32 Heritage = Int(D, 188))
		{
			NeedWord(S, V, NameOf(Names.Heritage, Heritage, TEXT("Heritage")) + TEXT(" to activate"), V.Heritage ? TOptional<bool>(V.Heritage == Heritage) : TOptional<bool>());
		}
		// A skill limit with no skill, or with a skill that has no name, is not shown.
		if (const int32 Limit = Int(D, 115), Skill = Int(D, 176); Limit > 0 && !SkillName(Skill).IsEmpty())
		{
			Need(S, V, SkillName(Skill) + TEXT(" to activate"), Limit, SkillMet(V, Skill, Limit, false));
		}
		if (const int32 Stat = Int(D, 257), Limit = Int(D, 258); Limit > 0 && Stat > 0 && Stat < 7)
		{
			Need(S, V, FString(AttributeName(Stat)) + TEXT(" to activate"), Limit, V.Attribute[Stat] >= Limit);
		}
		if (const int32 Stat = Int(D, 259), Limit = Int(D, 260); Limit > 0 && Stat > 0 && Stat < 7)
		{
			int32 Index = 0;
			const TCHAR* Name = VitalName(Stat, Index);
			Need(S, V, FString(Name) + TEXT(" to activate"), Limit, V.Vital[Index] >= Limit);
		}
		if (D.Bools.FindRef(94))
		{
			const FString Owner = Str(D, 25);
			NeedWord(S, V, (Owner.IsEmpty() ? FString(TEXT("The original owner")) : Owner) + TEXT(" to activate"),
				Owner.IsEmpty() ? TOptional<bool>() : TOptional<bool>(Owner == V.Name));
		}
		Commit(Card, MoveTemp(S));
	}

	// --- Main figures -----------------------------------------------------------------------------------------------------------

	FString SpeedText(int32 Time)
	{
		const TCHAR* Word = Time < 11 ? TEXT("Very Fast") : Time < 31 ? TEXT("Fast") : Time < 50 ? TEXT("Average") : Time < 80 ? TEXT("Slow") : TEXT("Very Slow");
		return FString::Printf(TEXT("%s (%d)"), Word, Time);
	}

	FString DamageText(int32 Damage, double Variance)
	{
		const double Low = Damage * (1.0 - FMath::Clamp(Variance, 0.0, 1.0));
		if (Damage - Low > .0002)
		{
			return Low >= 10.0 ? FString::Printf(TEXT("%.4g - %d"), Low, Damage) : FString::Printf(TEXT("%.3g - %d"), Low, Damage);
		}
		return FString::FromInt(Damage);
	}

	void DefenseRows(FSection& S, const FDetails& D)
	{
		if (const double* V = D.Floats.Find(29))
		{
			Add(S, ERow::Row, TEXT("Melee Defense"), FString::Printf(TEXT("%+.1f%%"), (*V - 1.0) * 100.0), Raised(D.Raised[1], 2));
		}
		for (const TPair<uint32, const TCHAR*>& E : {TPair<uint32, const TCHAR*>(149, TEXT("Missile Defense")), TPair<uint32, const TCHAR*>(150, TEXT("Magic Defense"))})
		{
			if (const double* V = D.Floats.Find(E.Key))
			{
				Add(S, ERow::Row, E.Value, FString::Printf(TEXT("%+.1f%%"), (*V - 1.0) * 100.0));
			}
		}
	}

	void UsesBar(FSection& S, int32 Now, int32 Most)
	{
		FRow& R = Add(S, ERow::Bar, TEXT("Uses"), FString::Printf(TEXT("%s / %s"), *Number(Now), *Number(Most)));
		R.Share = Most > 0 ? FMath::Clamp(float(Now) / float(Most), 0.f, 1.f) : 0.f;
	}

	void BuildMain(FCard& Card, const FItem& Item, const FDetails& D)
	{
		FSection S;
		S.Id = ESection::Main;
		const bool bHasProtections = D.Floats.Contains(KeyProtection);
		const int32 ArmorLevel = Int(D, 28);
		const bool bShield = (Item.ValidSlots & SlotShield) != 0;
		if (ArmorLevel > 0 && (bHasProtections || bShield || Item.Class == ClassArmor || Item.Class == ClassClothing))
		{
			Add(S, ERow::Big, TEXT("Armor Level"), Number(ArmorLevel), Raised(D.Raised[0], 1));
		}
		// A weapon: the profile.
		if (D.bWeapon && D.Ints.Contains(KeyDamage))
		{
			const int32 Damage = Int(D, KeyDamage), Time = Int(D, KeyWeaponTime);
			const double Variance = D.Floats.FindRef(KeyVariance), Offense = D.Floats.FindRef(KeyOffense), Velocity = D.Floats.FindRef(KeyVelocity);
			const bool bLauncher = IsLauncher(Item);
			const bool bUsesAmmo = bLauncher && Int(D, 50) != 0;
			const EInk DamageInk = Raised(D.Raised[1], 8);
			if (bUsesAmmo)
			{
				const double Mod = D.Floats.FindRef(KeyDamageMod);
				if (FMath::IsFinite(Mod) && Mod > 0.0)
				{
					Add(S, ERow::Big, TEXT("Damage Modifier"), FString::Printf(TEXT("%s%d%%"), Mod < 1.0 ? TEXT("-") : TEXT("+"), FMath::RoundToInt32(FMath::Abs(Mod - 1.0) * 100.0)),
						Raised(D.Raised[1], 32));
				}
				Add(S, ERow::Row, TEXT("Damage Bonus"), DamageText(Damage, Variance), DamageInk);
			}
			else if (Damage >= 0)
			{
				Add(S, ERow::Big, TEXT("Damage"), DamageText(Damage, Variance), DamageInk);
			}
			if (const int32 Bonus = Int(D, 204); Bonus > 0)
			{
				Add(S, ERow::Row, TEXT("Elemental Damage Bonus"), FString::Printf(TEXT("%d, %s"), Bonus, *DamageTypes(Int(D, KeyDamageType))), Raised(D.Raised[2], 0x2000));
			}
			if (Time >= 0)
			{
				Add(S, ERow::Row, TEXT("Speed"), SpeedText(Time), Raised(D.Raised[1], 4));
			}
			if (bLauncher && FMath::IsFinite(Velocity) && Velocity > 0.0)
			{
				const double Range = FMath::Min(85.0, FMath::Square(Velocity) * 1.094 / 9.8);
				Add(S, ERow::Row, TEXT("Range"), FString::Printf(TEXT("%d yds."), Range >= 10.0 ? FMath::FloorToInt32(Range / 5.0) * 5 : FMath::CeilToInt32(Range)));
			}
			if (bLauncher)
			{
				const int32 Ammo = Int(D, 50);
				if (const TCHAR* Kind = Ammo == 1 ? TEXT("Arrows") : Ammo == 2 ? TEXT("Quarrels") : Ammo == 4 ? TEXT("Atlatl Darts") : nullptr)
				{
					Add(S, ERow::Row, TEXT("Ammunition"), Kind);
				}
			}
			if (!bUsesAmmo && FMath::IsFinite(Offense) && !FMath::IsNearlyEqual(Offense, 1.0))
			{
				Add(S, ERow::Row, TEXT("Attack Skill"), FString::Printf(TEXT("%+.0f%%"), (Offense - 1.0) * 100.0), Raised(D.Raised[1], 1));
			}
			DefenseRows(S, D);
		}
		else if (const double* Mod = D.Floats.Find(152); Mod && !DamageTypes(Int(D, 45)).IsEmpty())
		{
			// A caster: its spell damage as two cells, then its bonuses.
			Title(S, DamageTypes(Int(D, 45)) + TEXT(" Spell Damage"));
			FRow& Cells = Add(S, ERow::Cells, FString());
			Cells.Items = {FString::Printf(TEXT("%+.1f%%"), (*Mod - 1.0) * 100.0), FString::Printf(TEXT("%+.1f%%"), (*Mod - 1.0) * 50.0)};
			Cells.Items2 = {TEXT("vs. Monsters"), TEXT("vs. Players")};
			const EInk Ink = Raised(D.Raised[2], 0x2000);
			Cells.ItemInks = {Ink, Ink};
			DefenseRows(S, D);
		}
		else
		{
			DefenseRows(S, D);
		}
		if (const double* Conversion = D.Floats.Find(144))
		{
			Add(S, ERow::Row, TEXT("Mana Conversion"), FString::Printf(TEXT("%+.0f%%"), *Conversion * 100.0), Raised(D.Raised[2], 0x1000));
		}
		// A mana stone (no spells of its own).
		if (D.Spells.IsEmpty())
		{
			if (const double* V = D.Floats.Find(0x57); V && FMath::IsFinite(*V))
			{
				Add(S, ERow::Row, TEXT("Efficiency"), FString::Printf(TEXT("%d%%"), FMath::TruncToInt32(*V * 100.0)));
			}
			if (const double* V = D.Floats.Find(0x89); V && FMath::IsFinite(*V))
			{
				Add(S, ERow::Row, TEXT("Chance of Destruction"), FString::Printf(TEXT("%d%%"), FMath::TruncToInt32(*V * 100.0)));
			}
			if (Item.Class == ClassManaStone && D.Ints.Contains(0x6B))
			{
				Add(S, ERow::Row, TEXT("Stored Mana"), Number(Int(D, 0x6B)));
			}
		}
		// A kit, or something eaten or drunk.
		if (Item.Class == ClassKit)
		{
			if (D.Ints.Contains(90))
			{
				Add(S, ERow::Row, TEXT("Bonus to Healing Skill"), Number(Int(D, 90)));
			}
			if (const double* V = D.Floats.Find(100); V && FMath::IsFinite(*V))
			{
				Add(S, ERow::Row, TEXT("Restoration Bonus"), FString::Printf(TEXT("%d%%"), FMath::TruncToInt32(*V * 100.0)));
			}
		}
		else if (D.Ints.Contains(90))
		{
			const int32 Vital = Int(D, 89), Boost = Int(D, 90);
			if (const TCHAR* Name = Vital == 2 ? TEXT("Health") : Vital == 4 ? TEXT("Stamina") : Vital == 6 ? TEXT("Mana") : nullptr)
			{
				Add(S, ERow::Row, FString(Boost < 0 ? TEXT("Depletes ") : TEXT("Restores ")) + Name, Number(FMath::Abs(Boost)));
			}
		}
		if (Item.Class == ClassSalvage)
		{
			if (const int32 Count = Int(D, 170); Count > 0)
			{
				Add(S, ERow::Row, TEXT("Salvaged From"), FString::Printf(TEXT("%d %s"), Count, Count == 1 ? TEXT("item") : TEXT("items")));
			}
		}
		else
		{
			// What is used up: the description's uses, or the appraisal's.
			const int32 Most = Item.MaxStructure > 0 ? Item.MaxStructure : Int(D, 91);
			const int32 Now = Item.MaxStructure > 0 ? Item.Structure : Int(D, 92);
			if (Most > 0)
			{
				UsesBar(S, Now, Most);
			}
		}
		// The cooldown is with the spells when the item has some.
		if (D.Spells.IsEmpty())
		{
			if (const double* Cooldown = D.Floats.Find(167))
			{
				Add(S, ERow::Row, TEXT("Cooldown"), FString::Printf(TEXT("%.1f seconds"), *Cooldown));
			}
		}
		// An item that gains levels with experience: its level and maximum, as the last of the main figures.
		if (const FString Level = ItemLevelText(D); !Level.IsEmpty())
		{
			Add(S, ERow::Row, TEXT("Item Level"), Level);
		}
		Commit(Card, MoveTemp(S));
	}

	void BuildProtections(FCard& Card, const FDetails& D)
	{
		const int32 ArmorLevel = Int(D, 28);
		if (!D.Floats.Contains(KeyProtection) || ArmorLevel <= 0)
		{
			return;
		}
		FSection S;
		S.Id = ESection::Protections;
		// Slashing, piercing, bludgeoning, fire, cold, acid, electric, nether: the store's key and the enchantment word's bit of each.
		static const int32 KeyOf[] = {0, 1, 2, 5, 6, 3, 4, -1};
		static const int32 BitOf[] = {0, 1, 2, 4, 3, 5, 6, 7};
		for (int32 I = 0; I < 8; ++I)
		{
			// As floats, as the wire sends them and the examine window works them out (the same word and the same number).
			float R = 0.f;
			if (KeyOf[I] >= 0)
			{
				const double* Found = D.Floats.Find(KeyProtection + uint32(KeyOf[I]));
				if (!Found)
				{
					continue;
				}
				R = float(*Found);
			}
			else if (D.Nether >= 0.0)
			{
				R = float(D.Nether);
			}
			else
			{
				// Details from before the nether protection was kept: the cell comes with the next appraisal.
				continue;
			}
			const TCHAR* Word = R >= 2.f ? TEXT("Unparalleled") : R >= 1.6f ? TEXT("Excellent") : R >= 1.2f ? TEXT("Above Average") : R > .8f ? TEXT("Average")
				: R > .4f ? TEXT("Below Average") : R > 0.f ? TEXT("Poor") : TEXT("None");
			const EInk WordInk = R >= 1.2f ? EInk::Green : R > .8f ? EInk::White : EInk::Red;
			// The word's color is by its rating. The number is green only when an enchantment raised this protection (the stored
			// bit word), else white. (Before 2026-12-14 a green word made its number green: the Nexus Celdon Breastplate's 338.)
			const EInk NumberInk = Raised(D.Raised[0], 2u << BitOf[I]) == EInk::Green ? EInk::Green : EInk::White;
			FRow& Row = Add(S, ERow::Protection, Word, Number(FMath::TruncToInt(float(ArmorLevel) * FMath::Clamp(R, 0.f, 2.f))), NumberInk, WordInk);
			Row.Icon = I;
		}
		Commit(Card, MoveTemp(S));
	}

	/** The ratings' cell labels in the order they show. */
	const TCHAR* const RatingOrder[] = {TEXT("Dmg"), TEXT("Dmg Res"), TEXT("Crit"), TEXT("Crit Dmg"), TEXT("Crit Resist"), TEXT("CDR"), TEXT("Heal Boost"),
		TEXT("Nether Res"), TEXT("Life Resist")};

	int32 RatingPlace(const FString& Label)
	{
		for (int32 I = 0; I < UE_ARRAY_COUNT(RatingOrder); ++I)
		{
			if (Label == RatingOrder[I])
			{
				return I;
			}
		}
		return UE_ARRAY_COUNT(RatingOrder);
	}

	void BuildRatings(FCard& Card, const FDetails& D, const FTextExtras& Extras)
	{
		FSection S;
		S.Id = ESection::Ratings;
		Title(S, TEXT("Ratings"));
		static const TPair<uint32, const TCHAR*> Kinds[] = {{370, TEXT("Dmg")}, {371, TEXT("Dmg Res")}, {372, TEXT("Crit")}, {374, TEXT("Crit Dmg")},
			{373, TEXT("Crit Resist")}, {375, TEXT("CDR")}, {376, TEXT("Heal Boost")}, {377, TEXT("Nether Res")}, {378, TEXT("Life Resist")}};
		TArray<FString> Values, Labels;
		for (const TPair<uint32, const TCHAR*>& K : Kinds)
		{
			if (const int32 V = Int(D, K.Key); V > 0)
			{
				Values.Add(Number(V));
				Labels.Add(K.Value);
			}
		}
		if (Values.IsEmpty())
		{
			// An essence's or a creature item's ratings come as the appraisal's own six.
			static const TCHAR* Six[] = {TEXT("Dmg"), TEXT("Dmg Res"), TEXT("Crit"), TEXT("Crit Dmg"), TEXT("Crit Resist"), TEXT("CDR")};
			for (int32 I = 0; I < 6; ++I)
			{
				if (D.Ratings[I] > 0)
				{
					Values.Add(Number(D.Ratings[I]));
					Labels.Add(Six[I]);
				}
			}
		}
		// The ratings the item carries only in its text, each at its place in the order, unless the data has it already.
		for (const TPair<FString, FString>& Rating : Extras.Ratings)
		{
			if (Labels.Contains(Rating.Key))
			{
				continue;
			}
			int32 At = 0;
			while (At < Labels.Num() && RatingPlace(Labels[At]) <= RatingPlace(Rating.Key))
			{
				++At;
			}
			Labels.Insert(Rating.Key, At);
			Values.Insert(Rating.Value, At);
		}
		// (gvbz, 2026-12-15) Vitality is a cell after the other ratings (it was a row under them).
		if (const int32 Vitality = Int(D, 379); Vitality > 0 && !Labels.Contains(TEXT("Vitality")))
		{
			Values.Add(Number(Vitality));
			Labels.Add(TEXT("Vitality"));
		}
		// Four in a row, each cell a quarter of the row however few there are; more go on a further row.
		for (int32 At = 0; At < Values.Num(); At += RatingsAcross)
		{
			FRow& Cells = Add(S, ERow::Cells, FString());
			Cells.Across = RatingsAcross;
			for (int32 I = At; I < FMath::Min(At + RatingsAcross, Values.Num()); ++I)
			{
				Cells.Items.Add(Values[I]);
				Cells.Items2.Add(Labels[I]);
			}
		}
		Commit(Card, MoveTemp(S));
	}

	uint32 ImbueBits(const FDetails& D)
	{
		uint32 Bits = 0;
		for (const uint32 Id : {179u, 303u, 304u, 305u, 306u})
		{
			Bits |= uint32(Int(D, Id));
		}
		return Bits;
	}

	/** A property's name for telling two alike: without case and a note in brackets; Void Rending is Nether Rending. */
	FString PropertyKey(const FString& Name)
	{
		FString Key = Name;
		if (int32 At = INDEX_NONE; Key.FindChar(TEXT('('), At))
		{
			Key.LeftInline(At);
		}
		Key = Key.TrimStartAndEnd().ToLower();
		return Key == TEXT("void rending") ? FString(TEXT("nether rending")) : Key;
	}

	void BuildProperties(FCard& Card, const FDetails& D, const FNames& Names, const FTextExtras& Extras)
	{
		FSection S;
		S.Id = ESection::Properties;
		Title(S, TEXT("Properties"));
		auto Property = [&S](const FString& Name, const FString& Effect) { Add(S, ERow::Row, Name, Effect, EInk::White, EInk::White).Kind = ERow::Row; };
		if (const int32* Slayer = D.Ints.Find(166))
		{
			const FString Name = Names.Slayer ? Names.Slayer(*Slayer) : FString();
			if (!Name.IsEmpty())
			{
				const double* Bonus = D.Floats.Find(138);
				Property(Name, Bonus ? Short(*Bonus) + TEXT("x Damage") : FString());
			}
		}
		const uint32 Imbued = ImbueBits(D);
		// The effects as the server works them out (ACE WorldObject_Weapon.cs, checked 2026-12-14): the rendings reach 2.5 times the damage.
		struct FImbue
		{
			uint32 Bit;
			const TCHAR* Name;
			const TCHAR* Effect;
		};
		static const FImbue Imbues[] = {
			{1, TEXT("Critical Strike"), TEXT("Critical Chance by Skill")}, {2, TEXT("Crippling Blow"), TEXT("Critical Damage by Skill")},
			{4, TEXT("Armor Rending"), TEXT("Ignores Armor by Skill")}, {8, TEXT("Slash Rending"), TEXT("up to +150% Slashing Damage")},
			{16, TEXT("Pierce Rending"), TEXT("up to +150% Piercing Damage")}, {32, TEXT("Bludgeon Rending"), TEXT("up to +150% Bludgeoning Damage")},
			{64, TEXT("Acid Rending"), TEXT("up to +150% Acid Damage")}, {128, TEXT("Cold Rending"), TEXT("up to +150% Cold Damage")},
			{256, TEXT("Lightning Rending"), TEXT("up to +150% Electric Damage")}, {512, TEXT("Fire Rending"), TEXT("up to +150% Fire Damage")},
			{16384, TEXT("Nether Rending"), TEXT("up to +150% Void Damage")}, {1024, TEXT("Melee Defense"), TEXT("+1")},
			{2048, TEXT("Missile Defense"), TEXT("+1")}, {4096, TEXT("Magic Defense"), TEXT("+1")}, {0x80000000u, TEXT("Phantasmal"), TEXT("")}};
		for (const FImbue& E : Imbues)
		{
			if (Imbued & E.Bit)
			{
				Property(E.Name, E.Effect);
			}
		}
		// The stored critical multiplier is what a critical hit adds: 2.25 is 3.25 times the damage.
		if (const double* V = D.Floats.Find(136))
		{
			Property(TEXT("Crushing Blow"), Short(1.0 + *V) + TEXT("x Critical Damage"));
		}
		if (const double* V = D.Floats.Find(147))
		{
			Property(TEXT("Biting Strike"), FString::Printf(TEXT("%d%% Critical Chance"), FMath::RoundToInt32(*V * 100.0)));
		}
		if (D.Floats.Contains(155))
		{
			Property(TEXT("Armor Cleaving"), FString());
		}
		if (const double* V = D.Floats.Find(157); V && D.Ints.Contains(263))
		{
			Property(TEXT("Resistance Cleaving"), Short(1.0 + *V) + TEXT("x ") + DamageTypes(Int(D, 263)) + TEXT(" Damage"));
		}
		// The properties the item carries only in its text: a row each with its value at the right, unless the data gave the row
		// already; a row the data gave without a value (a custom slayer) takes the text's.
		for (const TPair<FString, FString>& Extra : Extras.Properties)
		{
			const FString Key = PropertyKey(Extra.Key);
			FRow* Same = S.Rows.FindByPredicate([&Key](const FRow& R) { return R.Kind == ERow::Row && PropertyKey(R.Label) == Key; });
			if (!Same)
			{
				Property(Extra.Key, Extra.Value);
			}
			else if (Same->Value.IsEmpty())
			{
				Same->Value = Extra.Value;
			}
		}
		Commit(Card, MoveTemp(S));
	}

	void BuildTags(FCard& Card, const FDetails& D, const FNames& Names)
	{
		TArray<FString> Tags;
		if (Int(D, 114)) Tags.Add(TEXT("Attuned"));
		if (Int(D, 33)) Tags.Add(TEXT("Bonded"));
		if (D.Bools.FindRef(99)) Tags.Add(TEXT("Ivoryable"));
		if (D.Bools.FindRef(100)) Tags.Add(TEXT("Dyeable"));
		if (D.Bools.FindRef(91)) Tags.Add(TEXT("Retained"));
		if (Int(D, 36) >= 9999) Tags.Add(TEXT("Unenchantable"));
		if (ImbueBits(D)) Tags.Add(TEXT("Imbued"));
		if (const int32* Times = D.Ints.Find(171)) Tags.Add(FString::Printf(TEXT("Tinkered: %d"), *Times));
		if (const FString Crafter = Str(D, 25); !Crafter.IsEmpty()) Tags.Add(TEXT("Crafted by ") + Crafter);
		if (const int32 Gems = Int(D, 177), Type = Int(D, 178); Gems > 0 && Type > 0)
		{
			const FString Material = Names.Material ? Names.Material(Type) : FString();
			if (!Material.IsEmpty())
			{
				Tags.Add(FString::Printf(TEXT("%s: %d"), *GemName(Material, Type, Gems), Gems));
			}
		}
		if (const int32 Set = Int(D, 265))
		{
			const FString Name = Names.Set ? Names.Set(Set) : FString();
			if (!Name.IsEmpty())
			{
				Tags.Add(TEXT("Set: ") + Name);
			}
		}
		if (const bool* Sellable = D.Bools.Find(69); Sellable && !*Sellable) Tags.Add(TEXT("Cannot Be Sold"));
		if (Tags.IsEmpty())
		{
			return;
		}
		FSection S;
		S.Id = ESection::Tags;
		Add(S, ERow::Chips, FString()).Items = MoveTemp(Tags);
		Card.Sections.Add(MoveTemp(S));
	}

	FString SpellNameOf(const FDetails& D, int32 Id)
	{
		const int32 At = D.Spells.IndexOfByKey(Id);
		return D.SpellNames.IsValidIndex(At) && !D.SpellNames[At].IsEmpty() ? D.SpellNames[At] : FString::Printf(TEXT("Spell %d"), Id);
	}

	void BuildSpells(FCard& Card, const FItem& Item, const FDetails& D, const TArray<int32>& Own)
	{
		if (Own.IsEmpty())
		{
			return;
		}
		FSection S;
		S.Id = ESection::Spells;
		Title(S, TEXT("Spells"), D.Ints.Contains(106) ? FString::Printf(TEXT("Spellcraft %d"), Int(D, 106)) : FString());
		for (const int32 Id : Own)
		{
			// No note for a spell that is also an enchantment: the Enchantments section says it (gvbz, 2026-12-14).
			const TCHAR* Note = Id == Item.UseSpell ? TEXT("cast on use") : TEXT("");
			Add(S, ERow::Spell, SpellNameOf(D, Id), Note, EInk::Muted, EInk::Spell).Icon = Id;
		}
		if (D.Ints.Contains(107) && D.Ints.Contains(108))
		{
			const int32 Now = Int(D, 107), Most = Int(D, 108);
			FRow& Bar = Add(S, ERow::Bar, TEXT("Mana"), FString::Printf(TEXT("%s / %s"), *Number(Now), *Number(Most)));
			Bar.bBlue = true;
			Bar.Share = Most > 0 ? FMath::Clamp(float(Now) / float(Most), 0.f, 1.f) : 0.f;
			if (const double* Rate = D.Floats.Find(5); Rate && FMath::IsFinite(*Rate) && FMath::Abs(*Rate) > SMALL_NUMBER)
			{
				const int32 Seconds = FMath::RoundToInt(FMath::Abs(1.0 / *Rate));
				Bar.Note = FString::Printf(TEXT("1 point per %d %s"), Seconds, Seconds == 1 ? TEXT("second") : TEXT("seconds"));
			}
		}
		if (const double* Cooldown = D.Floats.Find(167))
		{
			Add(S, ERow::Row, TEXT("Cooldown"), FString::Printf(TEXT("%.1f seconds"), *Cooldown));
		}
		Card.Sections.Add(MoveTemp(S));
	}

	void BuildEnchantments(FCard& Card, const FItem& Item, const FDetails& D, const TArray<int32>& CastOn, const FViewer& Viewer)
	{
		TArray<FString> NamesOn, Short;
		TArray<int32> Ids;
		auto AddOnce = [&](int32 Id, const FString& Name)
		{
			// Each once: by its spell, and by its short name (the same aura marked on the item and active on the character).
			const FString Brief = ShortEnchantment(Name);
			if ((Id != 0 && Ids.Contains(Id)) || Short.Contains(Brief))
			{
				return;
			}
			Ids.Add(Id);
			NamesOn.Add(Name);
			Short.Add(Brief);
		};
		for (const int32 Id : CastOn)
		{
			AddOnce(Id, SpellNameOf(D, Id));
		}
		// A wielded weapon or caster: the spells marked on it and the character's active beneficial auras (the end-of-retail weapon
		// spells are cast on the wielder; a server may mark them on the weapon, or not). Before 2026-12-14 the auras were named only
		// when nothing was marked, so an item with an own active spell lost them.
		const bool bWeapon = Item.Class == ClassMelee || Item.Class == ClassMissile || Item.Class == ClassCaster || D.bWeapon || D.Floats.Contains(152);
		if (Item.bWielded && bWeapon)
		{
			for (int32 I = 0; I < Viewer.WeaponAuras.Num(); ++I)
			{
				AddOnce(Viewer.WeaponAuraIds.IsValidIndex(I) ? Viewer.WeaponAuraIds[I] : 0, Viewer.WeaponAuras[I]);
			}
		}
		if (NamesOn.IsEmpty())
		{
			return;
		}
		FSection S;
		S.Id = ESection::Enchantments;
		Title(S, TEXT("Enchantments"), FString::Printf(TEXT("%d active"), NamesOn.Num()));
		Add(S, ERow::Note, EnchantmentLine(NamesOn), FString(), EInk::White, EInk::Green);
		Card.Sections.Add(MoveTemp(S));
		Card.EnchantIds = MoveTemp(Ids);
		Card.EnchantNames = MoveTemp(NamesOn);
	}

	FString SubLine(const FItem& Item)
	{
		const FDetails* D = Item.Details.Get();
		// Armor and clothing: what it covers.
		const uint32 Coverage = uint32(D && D->Ints.Contains(4) ? Int(*D, 4) : Item.Coverage);
		if ((Item.Class == ClassArmor || Item.Class == ClassClothing || (Item.Icon.ItemType & (TypeArmor | TypeClothing)) != 0) && !(Item.ValidSlots & SlotShield))
		{
			const FString Text = Covers(Coverage);
			if (!Text.IsEmpty())
			{
				return Text;
			}
		}
		return KindWord(Item);
	}
}

namespace PersonalUIHoverCard
{
const TCHAR* InkName(EInk Ink)
{
	switch (Ink)
	{
	case EInk::Muted: return TEXT("muted");
	case EInk::Gold: return TEXT("gold");
	case EInk::Green: return TEXT("green");
	case EInk::Red: return TEXT("red");
	case EInk::Spell: return TEXT("spell");
	default: return TEXT("white");
	}
}

const TCHAR* SectionName(ESection Section)
{
	switch (Section)
	{
	case ESection::Main: return TEXT("Main");
	case ESection::Protections: return TEXT("Protections");
	case ESection::Ratings: return TEXT("Ratings");
	case ESection::Properties: return TEXT("Properties");
	case ESection::Tags: return TEXT("Tags");
	case ESection::Spells: return TEXT("Spells");
	case ESection::Requires: return TEXT("Requires");
	case ESection::Enchantments: return TEXT("Enchantments");
	case ESection::Text: return TEXT("Text");
	default: return TEXT("Foot");
	}
}

const FSection* FCard::Find(ESection Id) const
{
	return Sections.FindByPredicate([Id](const FSection& S) { return S.Id == Id; });
}

FString FCard::Order() const
{
	TArray<FString> Out;
	for (const FSection& S : Sections)
	{
		Out.Add(SectionName(S.Id));
	}
	return FString::Join(Out, TEXT(","));
}

FString FCard::Describe() const
{
	FString Out = Name + TEXT("\n") + Sub + TEXT("\n");
	for (const FSection& S : Sections)
	{
		Out += FString::Printf(TEXT("[%s]\n"), SectionName(S.Id));
		for (const FRow& R : S.Rows)
		{
			auto Ink = [](EInk Is, EInk Usual) { return Is == Usual ? FString() : FString::Printf(TEXT(" {%s}"), InkName(Is)); };
			switch (R.Kind)
			{
			case ERow::Title:
				Out += R.Value.IsEmpty() ? R.Label + TEXT("\n") : FString::Printf(TEXT("%s | %s\n"), *R.Label, *R.Value);
				break;
			case ERow::Chips:
				Out += FString::Join(R.Items, TEXT(" | ")) + TEXT("\n");
				break;
			case ERow::Cells:
				for (int32 I = 0; I < R.Items.Num(); ++I)
				{
					Out += FString::Printf(TEXT("%s%s = %s%s"), I ? TEXT(" | ") : TEXT(""), R.Items2.IsValidIndex(I) ? *R.Items2[I] : TEXT(""), *R.Items[I],
						*Ink(R.ItemInks.IsValidIndex(I) ? R.ItemInks[I] : EInk::White, EInk::White));
				}
				Out += TEXT("\n");
				break;
			case ERow::Spell:
				Out += R.Value.IsEmpty() ? R.Label + TEXT("\n") : FString::Printf(TEXT("%s (%s)\n"), *R.Label, *R.Value);
				break;
			case ERow::Bar:
				Out += FString::Printf(TEXT("%s = %s%s\n"), *R.Label, *R.Value, R.Note.IsEmpty() ? TEXT("") : *(TEXT(" (") + R.Note + TEXT(")")));
				break;
			case ERow::Note:
			case ERow::Para:
				Out += R.Label + Ink(R.LabelInk, EInk::White) + TEXT("\n");
				break;
			case ERow::Foot:
				Out += FString::Printf(TEXT("Value = %s | Burden = %s\n"), *R.Label, *R.Value);
				break;
			case ERow::Protection:
				Out += FString::Printf(TEXT("%d %s%s = %s%s\n"), R.Icon, *R.Label, *Ink(R.LabelInk, EInk::White), *R.Value, *Ink(R.ValueInk, EInk::White));
				break;
			default:
				Out += R.Value.IsEmpty() ? R.Label + Ink(R.LabelInk, EInk::White) + TEXT("\n")
					: FString::Printf(TEXT("%s = %s%s\n"), *R.Label, *R.Value, *Ink(R.ValueInk, EInk::White));
				break;
			}
		}
	}
	return Out;
}

FString Number(int64 Value)
{
	const bool bNegative = Value < 0;
	FString Digits = FString::Printf(TEXT("%lld"), bNegative ? -Value : Value);
	for (int32 At = Digits.Len() - 3; At > 0; At -= 3)
	{
		Digits.InsertAt(At, TEXT(","));
	}
	return bNegative ? TEXT("-") + Digits : Digits;
}

FString DurationText(double Seconds)
{
	using namespace CardData;
	if (Seconds < 60.0)
	{
		const int32 Whole = FMath::RoundToInt(Seconds);
		return FString::Printf(TEXT("%d %s"), Whole, Whole == 1 ? TEXT("second") : TEXT("seconds"));
	}
	const double Minutes = Seconds / 60.0;
	const FString Text = Short(Minutes, 1);
	return Text + (Text == TEXT("1") ? TEXT(" minute") : TEXT(" minutes"));
}

FString KindWord(const FItem& Item)
{
	using namespace CardData;
	const FDetails* D = Item.Details.Get();
	FString Word;
	switch (Item.Class)
	{
	case ClassMelee:
	case ClassMissile:
		Word = D ? WeaponType(Int(*D, 353)) : TEXT("");
		if (Word.IsEmpty())
		{
			Word = Item.Class == ClassMelee ? TEXT("Melee Weapon") : TEXT("Missile Weapon");
		}
		break;
	case ClassArmor: Word = (Item.ValidSlots & SlotShield) ? TEXT("Shield") : TEXT("Armor"); break;
	case ClassClothing: Word = TEXT("Clothing"); break;
	case ClassJewelry: Word = TEXT("Jewelry"); break;
	case ClassFood: Word = TEXT("Food"); break;
	case ClassMoney: Word = TEXT("Money"); break;
	case ClassContainer: Word = TEXT("Container"); break;
	case ClassGem: Word = IsEssence(D) ? TEXT("Essence") : TEXT("Gem"); break;
	case ClassComponent: Word = TEXT("Spell Component"); break;
	case ClassKey: Word = TEXT("Key"); break;
	case ClassTradeNote: Word = TEXT("Trade Note"); break;
	case ClassManaStone: Word = TEXT("Mana Stone"); break;
	case ClassPlant: Word = TEXT("Plant"); break;
	case ClassKit:
	{
		const int32 Vital = D ? Int(*D, 89) : 0;
		Word = Vital == 6 || Item.Name.Contains(TEXT("Mana Kit")) ? TEXT("Mana Kit") : Vital == 4 || Item.Name.Contains(TEXT("Stamina Kit")) ? TEXT("Stamina Kit") : TEXT("Healing Kit");
		break;
	}
	case ClassLockpick: Word = TEXT("Lockpick"); break;
	case ClassCaster: Word = TEXT("Caster"); break;
	case ClassBundle: Word = TEXT("Bundle"); break;
	case ClassBook: case ClassJournal: Word = TEXT("Book"); break;
	case ClassFoci: Word = TEXT("Focus"); break;
	case ClassSalvage: Word = TEXT("Salvage"); break;
	case ClassUst: Word = TEXT("Ust"); break;
	case ClassScroll: Word = TEXT("Scroll"); break;
	case 18: case 21: Word = TEXT("Cooking"); break;
	case 19: case 22: Word = TEXT("Alchemy"); break;
	case 20: case 23: Word = TEXT("Fletching"); break;
	default: Word = IsEssence(D) ? TEXT("Essence") : TEXT("Item"); break;
	}
	return Word;
}

FString ShortEnchantment(const FString& SpellName)
{
	FString Name = SpellName.TrimStartAndEnd();
	// Both prefixes, in either order (Aura of Incantation of Spirit Drinker Self).
	for (bool bCut = true; bCut;)
	{
		bCut = false;
		for (const TCHAR* Prefix : {TEXT("Incantation of "), TEXT("Aura of ")})
		{
			if (Name.StartsWith(Prefix, ESearchCase::CaseSensitive))
			{
				Name.RightChopInline(FCString::Strlen(Prefix));
				bCut = true;
			}
		}
	}
	// The level, then whom it is cast on.
	for (const TCHAR* Level : {TEXT(" VIII"), TEXT(" VII"), TEXT(" VI"), TEXT(" IV"), TEXT(" V"), TEXT(" III"), TEXT(" II"), TEXT(" I")})
	{
		if (Name.EndsWith(Level, ESearchCase::CaseSensitive))
		{
			Name.LeftChopInline(FCString::Strlen(Level));
			break;
		}
	}
	for (const TCHAR* Whom : {TEXT(" Self"), TEXT(" Other")})
	{
		if (Name.EndsWith(Whom, ESearchCase::CaseSensitive))
		{
			Name.LeftChopInline(FCString::Strlen(Whom));
			break;
		}
	}
	return Name;
}

FString EnchantmentLine(const TArray<FString>& SpellNames)
{
	TArray<FString> Parts;
	int32 Banes = 0, BaneAt = INDEX_NONE;
	FString OneBane;
	for (const FString& Full : SpellNames)
	{
		const FString Name = ShortEnchantment(Full);
		if (Name.EndsWith(TEXT(" Bane"), ESearchCase::CaseSensitive))
		{
			if (Banes++ == 0)
			{
				BaneAt = Parts.Add(FString());
				OneBane = Name;
			}
			continue;
		}
		Parts.AddUnique(Name);
	}
	if (BaneAt != INDEX_NONE)
	{
		Parts[BaneAt] = Banes == 1 ? OneBane : FString::Printf(TEXT("Banes (%d)"), Banes);
	}
	return FString::Join(Parts, TEXT(", "));
}

void SplitSpells(const PersonalUIItemDb::FDetails& D, TArray<int32>& OutOwn, TArray<int32>& OutCastOn)
{
	OutOwn.Reset();
	OutCastOn.Reset();
	// The spell book lists a spell of the item's own plainly, and a spell that is active on it once more with the mark. So a marked
	// spell listed once is cast on the item by someone; listed twice it is the item's own, active on it now (it is in both lists).
	TMap<int32, int32> Times;
	for (const int32 Id : D.Spells)
	{
		++Times.FindOrAdd(Id);
	}
	for (const int32 Id : D.Spells)
	{
		const bool bMarked = D.EnchantSpells.Contains(Id);
		if (!bMarked || Times[Id] > 1)
		{
			OutOwn.AddUnique(Id);
		}
		if (bMarked)
		{
			OutCastOn.AddUnique(Id);
		}
	}
}

FString ItemLevelText(const PersonalUIItemDb::FDetails& D)
{
	// As the examine window works it out (ACEAppraisalFormatting::ItemLevelDetails, v179): the base experience, the experience so
	// far, the maximum level and the scheme (1 the same for every level, 2 doubling, 3 a level more each time).
	const uint64 Base = uint64(D.Int64s.FindRef(5)), Xp = uint64(D.Int64s.FindRef(4));
	const int32 Maximum = D.Ints.FindRef(319), Scheme = D.Ints.FindRef(320);
	if (Base == 0 || Maximum <= 0 || Scheme < 1 || Scheme > 3)
	{
		return FString();
	}
	auto Reached = [Base, Xp, Scheme](int32 Level)
	{
		uint64 Factor = uint64(Level);
		if (Scheme == 2)
		{
			if (Level > 64)
			{
				return false;
			}
			Factor = Level == 64 ? MAX_uint64 : (uint64(1) << Level) - 1;
		}
		else if (Scheme == 3)
		{
			Factor = uint64(Level) * (uint64(Level) + 1) / 2;
		}
		return !(Factor && Base > MAX_uint64 / Factor) && Xp >= Base * Factor;
	};
	int32 Low = 0, High = Maximum;
	while (Low < High)
	{
		const int32 Mid = Low + int32((int64(High) - Low + 1) / 2);
		if (Reached(Mid))
		{
			Low = Mid;
		}
		else
		{
			High = Mid - 1;
		}
	}
	return FString::Printf(TEXT("%d / %d"), Low, Maximum);
}

bool RepeatsName(const FString& Text, const FString& Name)
{
	auto Plain = [](const FString& In)
	{
		FString Out = In.TrimStartAndEnd().ToLower();
		while (Out.EndsWith(TEXT(".")))
		{
			Out.LeftChopInline(1);
		}
		for (const TCHAR* Article : {TEXT("the "), TEXT("a ")})
		{
			if (Out.StartsWith(Article))
			{
				Out.RightChopInline(FCString::Strlen(Article));
				break;
			}
		}
		return Out.TrimStartAndEnd();
	};
	const FString A = Plain(Text);
	return !A.IsEmpty() && A == Plain(Name);
}

FString RatingLabel(const FString& InName)
{
	FString Name = InName.TrimStartAndEnd();
	if (Name.StartsWith(TEXT("PvE "), ESearchCase::IgnoreCase))
	{
		Name.RightChopInline(4);
	}
	if (Name.EndsWith(TEXT(" Rating"), ESearchCase::IgnoreCase))
	{
		Name.LeftChopInline(7);
	}
	Name = Name.Replace(TEXT("Critical"), TEXT("Crit")).Replace(TEXT("Damage"), TEXT("Dmg")).Replace(TEXT("Resistance"), TEXT("Resist")).TrimStartAndEnd();
	const FString Lower = Name.ToLower();
	if (Lower == TEXT("dmg resist") || Lower == TEXT("dmg res"))
	{
		return TEXT("Dmg Res");
	}
	if (Lower == TEXT("crit dmg resist") || Lower == TEXT("crit dmg res"))
	{
		return TEXT("CDR");
	}
	if (Lower == TEXT("healing boost"))
	{
		return TEXT("Heal Boost");
	}
	if (Lower == TEXT("nether resist") || Lower == TEXT("nether dmg resist"))
	{
		// The Ratings cell's label (gvbz, 2026-12-14): Nether Resist does not fit a quarter of the row.
		return TEXT("Nether Res");
	}
	return Name;
}

FTextExtras ParseTextExtras(const FString& InText)
{
	FTextExtras Out;
	// One entry a piece: the lines, and on a line the pieces between " - " (a text run together on one line).
	TArray<FString> Lines, Pieces;
	InText.Replace(TEXT("\r"), TEXT("")).ParseIntoArray(Lines, TEXT("\n"), true);
	for (FString& Line : Lines)
	{
		Line.TrimStartAndEndInline();
		if (Line.StartsWith(TEXT("- ")))
		{
			Line = TEXT(" ") + Line;
		}
		int32 From = 0;
		for (int32 At = Line.Find(TEXT(" - ")); At != INDEX_NONE; At = Line.Find(TEXT(" - "), ESearchCase::CaseSensitive, ESearchDir::FromStart, From))
		{
			Pieces.Add(Line.Mid(From, At - From).TrimStartAndEnd());
			// The entry keeps its dash, so a head line is told from an entry.
			From = At + 1;
		}
		Pieces.Add(Line.Mid(From).TrimStartAndEnd());
	}
	// 0: outside a block, 1: ratings, 2: properties.
	int32 Block = 0;
	TArray<FString> Rest;
	auto Head = [](const FString& Piece)
	{
		return Piece.EndsWith(TEXT("Ratings:"), ESearchCase::IgnoreCase) ? 1 : Piece.EndsWith(TEXT("Property Details:"), ESearchCase::IgnoreCase) ? 2 : 0;
	};
	for (FString Piece : Pieces)
	{
		if (Piece.IsEmpty())
		{
			continue;
		}
		const bool bEntry = Piece.StartsWith(TEXT("- "));
		if (!bEntry)
		{
			if (const int32 Kind = Head(Piece))
			{
				Block = Kind;
				Out.bAny = true;
			}
			else
			{
				Block = 0;
				Rest.Add(Piece);
			}
			continue;
		}
		if (Block == 0)
		{
			Rest.Add(Piece);
			continue;
		}
		Piece.RightChopInline(2);
		// An entry run together with the next block's head line ("+1 Property Details:").
		int32 Next = 0;
		for (const TCHAR* Word : {TEXT("PVE Ratings:"), TEXT("PVP Ratings:"), TEXT("Ratings:"), TEXT("Property Details:")})
		{
			if (Piece.EndsWith(Word, ESearchCase::IgnoreCase))
			{
				Next = Head(Piece);
				Piece.LeftChopInline(FCString::Strlen(Word));
				Piece.TrimEndInline();
				break;
			}
		}
		FString Name, Value;
		if (Piece.Split(TEXT(":"), &Name, &Value))
		{
			Name.TrimStartAndEndInline();
			Value.TrimStartAndEndInline();
			if (Block == 1)
			{
				Value.RemoveFromStart(TEXT("+"));
				Out.Ratings.Emplace(RatingLabel(Name), Value);
			}
			else
			{
				// Dmg and Crit written out, as the card's own rows have them.
				TArray<FString> Words;
				Value.ParseIntoArray(Words, TEXT(" "), true);
				for (FString& Word : Words)
				{
					Word = Word == TEXT("Dmg") ? FString(TEXT("Damage")) : Word == TEXT("Crit") ? FString(TEXT("Critical")) : Word;
				}
				Out.Properties.Emplace(Name, FString::Join(Words, TEXT(" ")));
			}
		}
		else if (!Piece.IsEmpty())
		{
			Rest.Add(Piece);
		}
		if (Next)
		{
			Block = Next;
		}
	}
	Out.Rest = Out.bAny ? FString::Join(Rest, TEXT(" ")) : InText;
	return Out;
}

FCard BuildItem(const FItem& Item, const FViewer& Viewer, const FNames& Names)
{
	using namespace CardData;
	FCard Card;
	Card.Icon = Item.Icon;
	Card.Name = Item.Name;
	const FDetails* D = Item.Details.Get();
	// Salvage shows its units with its name.
	if (Item.Class == ClassSalvage && Item.Structure > 0)
	{
		Card.Name += FString::Printf(TEXT(" (%d)"), Item.Structure);
	}
	Card.Sub = SubLine(Item);
	if (D)
	{
		// The material and the workmanship after the kind; salvage's as its average.
		const bool bCovers = Card.Sub.StartsWith(TEXT("Covers "));
		const TCHAR* Dot = TEXT("  ·  ");
		if (Item.Class == ClassSalvage)
		{
			const int32 Count = Int(*D, 170);
			const double Average = Count > 0 && D->Ints.Contains(105) ? double(Int(*D, 105)) / Count : Item.Workmanship;
			if (Average >= 0.0)
			{
				Card.Sub += FString::Printf(TEXT("%s%s (%.2f)"), Dot, WorkmanshipWord(FMath::RoundToInt(Average)), Average);
			}
		}
		else if (!bCovers)
		{
			if ((Item.Class == ClassMelee || Item.Class == ClassMissile) && D->bWeapon && !(IsLauncher(Item) && Int(*D, 50) != 0))
			{
				const FString Types = DamageTypes(Int(*D, KeyDamageType));
				if (!Types.IsEmpty())
				{
					Card.Sub += Dot + Types;
				}
			}
			if (D->Ints.Contains(105))
			{
				const FString Material = Names.Material && Item.Material > 0 ? Names.Material(Item.Material) : FString();
				if (!Material.IsEmpty())
				{
					Card.Sub += Dot + Material;
				}
				Card.Sub += FString::Printf(TEXT("%s%s (%d)"), Dot, WorkmanshipWord(Int(*D, 105)), Int(*D, 105));
			}
		}
		TArray<int32> Own, CastOn;
		SplitSpells(*D, Own, CastOn);
		// The ratings and properties the item carries only in its texts (Conquest's custom items); what a text says beside them.
		static const uint32 TextKeys[] = {14u, 15u, 16u};
		FTextExtras Extras;
		FString Texts[3];
		for (int32 I = 0; I < 3; ++I)
		{
			Texts[I] = Str(*D, TextKeys[I]).TrimStartAndEnd();
			FTextExtras Each = ParseTextExtras(Texts[I]);
			if (Each.bAny)
			{
				Extras.bAny = true;
				Extras.Ratings.Append(Each.Ratings);
				Extras.Properties.Append(Each.Properties);
				Texts[I] = Each.Rest;
			}
		}
		BuildMain(Card, Item, *D);
		BuildProtections(Card, *D);
		BuildRatings(Card, *D, Extras);
		BuildProperties(Card, *D, Names, Extras);
		BuildTags(Card, *D, Names);
		BuildSpells(Card, Item, *D, Own);
		BuildRequires(Card, *D, Viewer, Names);
		BuildEnchantments(Card, Item, *D, CastOn, Viewer);
		// The item's own short text: how it is used, else its short description, else its long one. A treasure item's long
		// description is its name again with its decoration (the examine window writes it out): not on the card.
		// A text that says only what the card already shows, the item's name, is left out with its rule.
		FString Text;
		for (int32 I = 0; I < 3; ++I)
		{
			if (TextKeys[I] == 16u && D->Ints.Contains(172))
			{
				break;
			}
			Text = RepeatsName(Texts[I], Item.Name) ? FString() : Texts[I];
			if (!Text.IsEmpty())
			{
				break;
			}
		}
		if (!Text.IsEmpty())
		{
			FSection S;
			S.Id = ESection::Text;
			FRow& Para = Add(S, ERow::Para, Text.Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" ")), FString(), EInk::White, EInk::White);
			Para.MaxLines = Card.Has(ESection::Spells) || Card.Has(ESection::Protections) ? TextLinesLong : TextLinesShort;
			Card.Sections.Add(MoveTemp(S));
		}
	}
	else
	{
		Card.bSimple = true;
	}
	// The foot: the description's value and burden, else the appraisal's.
	const int32 Value = Item.Value >= 0 ? Item.Value : (D && D->Ints.Contains(19) ? Int(*D, 19) : -1);
	const int32 Burden = Item.Burden >= 0 ? Item.Burden : (D && D->Ints.Contains(5) ? Int(*D, 5) : -1);
	FSection Foot;
	Foot.Id = ESection::Foot;
	Add(Foot, ERow::Foot, Value >= 0 ? Number(Value) : FString(TEXT("?")), Burden >= 0 ? Number(Burden) : FString(TEXT("?")));
	Card.Sections.Add(MoveTemp(Foot));
	return Card;
}

FItem FromRecord(const PersonalUIItemDb::FItem& Record)
{
	FItem Out;
	Out.Guid = Record.Guid;
	Out.Name = Record.Name;
	Out.Icon.Icon = Record.Icon;
	Out.Icon.Overlay = Record.Overlay;
	Out.Icon.Underlay = Record.Underlay;
	Out.Icon.Effects = Record.Effects;
	Out.Icon.ItemType = Record.ItemType;
	Out.Class = Record.Class;
	Out.Material = Record.Material;
	Out.Structure = Record.Structure;
	Out.MaxStructure = Record.MaxStructure;
	Out.Workmanship = Record.Workmanship;
	Out.Coverage = Record.Coverage;
	Out.ValidSlots = Record.ValidSlots;
	Out.Details = Record.Details;
	return Out;
}

FSpell SpellFromExamination(int32 Id, const FString& Name, const FString& Examination)
{
	FSpell Out;
	Out.Id = Id;
	Out.Name = Name;
	TArray<FString> Blocks;
	Examination.Replace(TEXT("\r"), TEXT("")).ParseIntoArray(Blocks, TEXT("\n\n"), true);
	if (Blocks.IsEmpty())
	{
		return Out;
	}
	TArray<FString> Head;
	Blocks[0].ParseIntoArrayLines(Head, true);
	for (int32 I = 0; I < Head.Num(); ++I)
	{
		const FString& Line = Head[I];
		FString Rest;
		if (I == 0)
		{
			Out.School = Line.TrimStartAndEnd();
		}
		else if (Line.Split(TEXT("Difficulty: "), nullptr, &Rest))
		{
			Out.Difficulty = FCString::Atoi(*Rest);
		}
		else if (Line.Split(TEXT("Base mana: "), nullptr, &Rest))
		{
			Out.BaseMana = FCString::Atoi(*Rest);
		}
		else if (Line.StartsWith(TEXT("Target: Self")))
		{
			Out.bSelf = true;
		}
		else if (Line.Split(TEXT("Range: "), nullptr, &Rest))
		{
			Out.Range = Rest.TrimStartAndEnd();
		}
		else if (Line.Split(TEXT("Base duration: "), nullptr, &Rest))
		{
			Out.Duration = FCString::Atod(*Rest);
		}
	}
	TArray<FString> Effect;
	for (int32 I = 1; I < Blocks.Num(); ++I)
	{
		const FString Block = Blocks[I].TrimStartAndEnd().Replace(TEXT("\n"), TEXT(" "));
		if (Block.StartsWith(TEXT("Ingredients: ")))
		{
			Out.Ingredients = Block;
		}
		else if (!Block.IsEmpty())
		{
			Effect.Add(Block);
		}
	}
	Out.Effect = FString::Join(Effect, TEXT(" "));
	return Out;
}

FCard BuildSpell(const FSpell& Spell)
{
	using namespace CardData;
	FCard Card;
	Card.Icon.Spell = Spell.Id;
	Card.Name = Spell.Name;
	Card.Sub = Spell.School;
	FSection Main;
	Main.Id = ESection::Main;
	Add(Main, ERow::Row, TEXT("Difficulty"), Number(Spell.Difficulty));
	Add(Main, ERow::Row, TEXT("Base Mana"), Number(Spell.BaseMana));
	if (Spell.bSelf)
	{
		Add(Main, ERow::Row, TEXT("Target"), TEXT("Self"));
	}
	if (!Spell.bSelf && !Spell.Range.IsEmpty())
	{
		Add(Main, ERow::Row, TEXT("Range"), Spell.Range);
	}
	if (Spell.Duration > 0.0)
	{
		Add(Main, ERow::Row, TEXT("Base Duration"), DurationText(Spell.Duration));
	}
	Card.Sections.Add(MoveTemp(Main));
	FSection Text;
	Text.Id = ESection::Text;
	if (!Spell.Effect.IsEmpty())
	{
		Add(Text, ERow::Para, Spell.Effect, FString(), EInk::White, EInk::White).MaxLines = TextLinesShort;
	}
	if (!Spell.Ingredients.IsEmpty())
	{
		FRow& Row = Add(Text, ERow::Para, Spell.Ingredients, FString(), EInk::White, EInk::Muted);
		Row.MaxLines = 2;
		Row.bSmall = true;
	}
	if (!Text.Rows.IsEmpty())
	{
		Card.Sections.Add(MoveTemp(Text));
	}
	return Card;
}
}
