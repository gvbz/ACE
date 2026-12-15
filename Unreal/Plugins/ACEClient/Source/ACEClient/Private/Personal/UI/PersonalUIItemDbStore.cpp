// New interface, item database: the store (PersonalUIItemDbStore.h).
#include "Personal/UI/PersonalUIItemDbStore.h"
#include "ACETypes.h"
#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Tasks/Task.h"

namespace PersonalUIItemDbStoreData
{
	using namespace PersonalUIItemDb;

	struct FState
	{
		FString TestRoot;
		TOptional<int64> TestNow;
		/** The last save of each file: the next one waits for it. Game thread only. */
		TMap<FString, UE::Tasks::FTask> Saves;
		std::atomic<int32> Finished{0};
	};

	FState& S()
	{
		static FState St;
		return St;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: ItemDb store %s"), *Text);
	}

	using FWriter = TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>;

	template <typename V, typename F>
	void WriteMap(FWriter& W, const TCHAR* Key, const TMap<uint32, V>& Map, F WriteValue)
	{
		if (Map.IsEmpty())
		{
			return;
		}
		// In key order, so a file changes only where its values do.
		TArray<uint32> Keys;
		Map.GetKeys(Keys);
		Keys.Sort();
		W.WriteObjectStart(Key);
		for (const uint32 K : Keys)
		{
			WriteValue(LexToString(K), Map[K]);
		}
		W.WriteObjectEnd();
	}

	void WriteDetails(FWriter& W, const FDetails& D)
	{
		W.WriteObjectStart(TEXT("details"));
		WriteMap(W, TEXT("int"), D.Ints, [&W](const FString& K, int32 V) { W.WriteValue(K, V); });
		// As text: a JSON number holds 53 bits.
		WriteMap(W, TEXT("int64"), D.Int64s, [&W](const FString& K, int64 V) { W.WriteValue(K, LexToString(V)); });
		WriteMap(W, TEXT("bool"), D.Bools, [&W](const FString& K, bool V) { W.WriteValue(K, V); });
		WriteMap(W, TEXT("float"), D.Floats, [&W](const FString& K, double V) { W.WriteValue(K, V); });
		WriteMap(W, TEXT("string"), D.Strings, [&W](const FString& K, const FString& V) { W.WriteValue(K, V); });
		if (!D.Spells.IsEmpty())
		{
			W.WriteArrayStart(TEXT("spells"));
			for (const int32 Id : D.Spells) W.WriteValue(Id);
			W.WriteArrayEnd();
			W.WriteArrayStart(TEXT("spellNames"));
			for (const FString& Name : D.SpellNames) W.WriteValue(Name);
			W.WriteArrayEnd();
		}
		if (!D.ArmorLevels.IsEmpty())
		{
			W.WriteArrayStart(TEXT("armor"));
			for (const int32 A : D.ArmorLevels) W.WriteValue(A);
			W.WriteArrayEnd();
		}
		bool bRatings = false;
		for (const int32 R : D.Ratings) bRatings |= R != 0;
		if (bRatings)
		{
			W.WriteArrayStart(TEXT("ratings"));
			for (const int32 R : D.Ratings) W.WriteValue(R);
			W.WriteArrayEnd();
		}
		if (D.bWeapon)
		{
			W.WriteObjectStart(TEXT("weapon"));
			W.WriteValue(TEXT("skill"), D.WeaponSkill);
			W.WriteValue(TEXT("damageMod"), D.WeaponDamageMod);
			W.WriteValue(TEXT("length"), D.WeaponLength);
			W.WriteValue(TEXT("maxVelocity"), D.WeaponMaxVelocity);
			W.WriteObjectEnd();
		}
		if (!D.Inscription.IsEmpty())
		{
			W.WriteValue(TEXT("inscription"), D.Inscription);
		}
		// Plan 56: written only when set, so details from before stay as they were until appraised again.
		if (D.Format != 0)
		{
			W.WriteValue(TEXT("format"), D.Format);
		}
		if (D.Nether >= 0.0)
		{
			W.WriteValue(TEXT("nether"), D.Nether);
		}
		if (D.Raised[0] || D.Raised[1] || D.Raised[2])
		{
			W.WriteArrayStart(TEXT("raised"));
			for (const uint32 R : D.Raised) W.WriteValue(int64(R));
			W.WriteArrayEnd();
		}
		if (!D.EnchantSpells.IsEmpty())
		{
			W.WriteArrayStart(TEXT("enchantSpells"));
			for (const int32 Id : D.EnchantSpells) W.WriteValue(Id);
			W.WriteArrayEnd();
		}
		W.WriteObjectEnd();
	}

	void WriteItem(FWriter& W, const FItem& It)
	{
		W.WriteObjectStart();
		W.WriteValue(TEXT("id"), uint32(It.Guid));
		W.WriteValue(TEXT("name"), It.Name);
		W.WriteValue(TEXT("class"), It.Class);
		W.WriteValue(TEXT("wcid"), It.Wcid);
		W.WriteValue(TEXT("icon"), uint32(It.Icon));
		if (It.Overlay) W.WriteValue(TEXT("overlay"), uint32(It.Overlay));
		if (It.Underlay) W.WriteValue(TEXT("underlay"), uint32(It.Underlay));
		if (It.Material) W.WriteValue(TEXT("material"), It.Material);
		W.WriteValue(TEXT("stack"), It.Stack);
		if (It.MaxStack) W.WriteValue(TEXT("maxStack"), It.MaxStack);
		if (It.ValidSlots) W.WriteValue(TEXT("validSlots"), It.ValidSlots);
		if (It.Coverage) W.WriteValue(TEXT("coverage"), It.Coverage);
		if (It.Effects) W.WriteValue(TEXT("effects"), It.Effects);
		if (It.ItemType) W.WriteValue(TEXT("itemType"), It.ItemType);
		if (It.Structure) W.WriteValue(TEXT("structure"), It.Structure);
		if (It.MaxStructure) W.WriteValue(TEXT("maxStructure"), It.MaxStructure);
		if (It.Workmanship >= 0.0) W.WriteValue(TEXT("workmanship"), It.Workmanship);
		W.WriteValue(TEXT("place"), PlaceName(It.Place));
		if (It.Place == EPlace::Pack) W.WriteValue(TEXT("container"), uint32(It.Container));
		if (It.Place == EPlace::Worn) W.WriteValue(TEXT("slot"), It.WornSlot);
		W.WriteValue(TEXT("seen"), It.Seen);
		if (It.bWantsDetails) W.WriteValue(TEXT("wantsDetails"), true);
		if (It.bStale) W.WriteValue(TEXT("stale"), true);
		if (It.Details.IsValid())
		{
			W.WriteValue(TEXT("appraised"), It.Appraised);
			WriteDetails(W, *It.Details);
		}
		W.WriteObjectEnd();
	}

	int64 Int64Of(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, int64 Default = 0)
	{
		double D = 0.0;
		return O->TryGetNumberField(Key, D) ? int64(D) : Default;
	}

	TSharedRef<const FDetails> ReadDetails(const TSharedPtr<FJsonObject>& O)
	{
		TSharedRef<FDetails> D = MakeShared<FDetails>();
		auto ReadMap = [&O](const TCHAR* Key, auto&& Each)
		{
			const TSharedPtr<FJsonObject>* Map = nullptr;
			if (O->TryGetObjectField(Key, Map) && Map && Map->IsValid())
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*Map)->Values)
				{
					uint32 K = 0;
					if (LexTryParseString(K, *P.Key) && P.Value.IsValid())
					{
						Each(K, *P.Value);
					}
				}
			}
		};
		ReadMap(TEXT("int"), [&D](uint32 K, const FJsonValue& V) { D->Ints.Add(K, int32(int64(V.AsNumber()))); });
		ReadMap(TEXT("int64"), [&D](uint32 K, const FJsonValue& V)
		{
			int64 X = 0;
			if (LexTryParseString(X, *V.AsString())) D->Int64s.Add(K, X);
		});
		ReadMap(TEXT("bool"), [&D](uint32 K, const FJsonValue& V) { D->Bools.Add(K, V.AsBool()); });
		ReadMap(TEXT("float"), [&D](uint32 K, const FJsonValue& V) { D->Floats.Add(K, V.AsNumber()); });
		ReadMap(TEXT("string"), [&D](uint32 K, const FJsonValue& V) { D->Strings.Add(K, V.AsString()); });
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (O->TryGetArrayField(TEXT("spells"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) D->Spells.Add(int32(V->AsNumber()));
		}
		if (O->TryGetArrayField(TEXT("spellNames"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) D->SpellNames.Add(V->AsString());
		}
		if (O->TryGetArrayField(TEXT("armor"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) D->ArmorLevels.Add(int32(V->AsNumber()));
		}
		if (O->TryGetArrayField(TEXT("ratings"), List))
		{
			for (int32 I = 0; I < 6 && I < List->Num(); ++I) D->Ratings[I] = int32((*List)[I]->AsNumber());
		}
		const TSharedPtr<FJsonObject>* Weapon = nullptr;
		if (O->TryGetObjectField(TEXT("weapon"), Weapon) && Weapon && Weapon->IsValid())
		{
			D->bWeapon = true;
			D->WeaponSkill = int32((*Weapon)->GetNumberField(TEXT("skill")));
			D->WeaponDamageMod = (*Weapon)->GetNumberField(TEXT("damageMod"));
			D->WeaponLength = (*Weapon)->GetNumberField(TEXT("length"));
			D->WeaponMaxVelocity = (*Weapon)->GetNumberField(TEXT("maxVelocity"));
		}
		O->TryGetStringField(TEXT("inscription"), D->Inscription);
		D->Format = int32(Int64Of(O, TEXT("format")));
		if (!O->TryGetNumberField(TEXT("nether"), D->Nether))
		{
			D->Nether = -1.0;
		}
		if (O->TryGetArrayField(TEXT("raised"), List))
		{
			for (int32 I = 0; I < 3 && I < List->Num(); ++I) D->Raised[I] = uint32(int64((*List)[I]->AsNumber()));
		}
		if (O->TryGetArrayField(TEXT("enchantSpells"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) D->EnchantSpells.Add(int32(V->AsNumber()));
		}
		return D;
	}

	bool ReadItem(const TSharedPtr<FJsonObject>& O, FItem& It)
	{
		if (!O.IsValid())
		{
			return false;
		}
		It.Guid = int32(uint32(Int64Of(O, TEXT("id"))));
		if (It.Guid == 0 || !O->TryGetStringField(TEXT("name"), It.Name))
		{
			return false;
		}
		It.Class = int32(Int64Of(O, TEXT("class")));
		It.Wcid = int32(Int64Of(O, TEXT("wcid")));
		It.Icon = int32(uint32(Int64Of(O, TEXT("icon"))));
		It.Overlay = int32(uint32(Int64Of(O, TEXT("overlay"))));
		It.Underlay = int32(uint32(Int64Of(O, TEXT("underlay"))));
		It.Material = int32(Int64Of(O, TEXT("material")));
		It.Stack = int32(Int64Of(O, TEXT("stack"), 1));
		It.MaxStack = int32(Int64Of(O, TEXT("maxStack")));
		It.ValidSlots = Int64Of(O, TEXT("validSlots"));
		It.Coverage = int32(Int64Of(O, TEXT("coverage")));
		It.Effects = int32(Int64Of(O, TEXT("effects")));
		It.ItemType = int32(Int64Of(O, TEXT("itemType")));
		It.Structure = int32(Int64Of(O, TEXT("structure")));
		It.MaxStructure = int32(Int64Of(O, TEXT("maxStructure")));
		if (!O->TryGetNumberField(TEXT("workmanship"), It.Workmanship))
		{
			It.Workmanship = -1.0;
		}
		const FString Place = O->GetStringField(TEXT("place"));
		It.Place = Place == TEXT("worn") ? EPlace::Worn : Place == TEXT("storage") ? EPlace::Storage : EPlace::Pack;
		It.Container = int32(uint32(Int64Of(O, TEXT("container"))));
		It.WornSlot = Int64Of(O, TEXT("slot"));
		It.Seen = Int64Of(O, TEXT("seen"));
		It.Appraised = Int64Of(O, TEXT("appraised"));
		O->TryGetBoolField(TEXT("wantsDetails"), It.bWantsDetails);
		O->TryGetBoolField(TEXT("stale"), It.bStale);
		const TSharedPtr<FJsonObject>* Details = nullptr;
		if (O->TryGetObjectField(TEXT("details"), Details) && Details && Details->IsValid())
		{
			It.Details = ReadDetails(*Details);
			// Plan 43: a weapon appraised before its profile was kept under Decal's keys (218103842 and the others) is appraised once more.
			if (It.Details && It.Details->bWeapon && !It.Details->Ints.Contains(218103842u))
			{
				It.bStale = true;
			}
			// Plan 56: details from before the nether protection, the enchantment words and the enchantment marks were kept are
			// appraised once more, at the queue's pace (the old details stay until then).
			if (It.Details && !It.Details->HasHoverData())
			{
				It.bStale = true;
			}
		}
		return true;
	}

	void ReadItems(const TSharedPtr<FJsonObject>& O, TArray<FItem>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (O->TryGetArrayField(TEXT("items"), List))
		{
			Out.Reserve(List->Num());
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				FItem It;
				if (V.IsValid() && ReadItem(V->AsObject(), It))
				{
					Out.Add(MoveTemp(It));
				}
			}
		}
	}

	bool WriteFile(const FString& Path, const FString& Text)
	{
		// Written beside it first, then moved over it: a quit during the write keeps the file before.
		const FString Temp = Path + TEXT(".tmp");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		if (!FFileHelper::SaveStringToFile(Text, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			return false;
		}
		return IFileManager::Get().Move(*Path, *Temp, true, true);
	}
}

namespace PersonalUIItemDb
{
using namespace PersonalUIItemDbStoreData;

bool FDetails::operator==(const FDetails& Other) const
{
	return Ints.OrderIndependentCompareEqual(Other.Ints) && Int64s.OrderIndependentCompareEqual(Other.Int64s)
		&& Bools.OrderIndependentCompareEqual(Other.Bools) && Floats.OrderIndependentCompareEqual(Other.Floats)
		&& Strings.OrderIndependentCompareEqual(Other.Strings) && Spells == Other.Spells && SpellNames == Other.SpellNames
		&& ArmorLevels == Other.ArmorLevels && FMemory::Memcmp(Ratings, Other.Ratings, sizeof(Ratings)) == 0 && bWeapon == Other.bWeapon
		&& WeaponSkill == Other.WeaponSkill && WeaponDamageMod == Other.WeaponDamageMod && WeaponLength == Other.WeaponLength
		&& WeaponMaxVelocity == Other.WeaponMaxVelocity && Inscription == Other.Inscription && Format == Other.Format && Nether == Other.Nether
		&& FMemory::Memcmp(Raised, Other.Raised, sizeof(Raised)) == 0 && EnchantSpells == Other.EnchantSpells;
}

TSharedRef<const FDetails> DetailsOf(const FACEAppraisalInfo& Info, TFunctionRef<FString(int32 SpellId)> SpellName)
{
	TSharedRef<FDetails> D = MakeShared<FDetails>();
	D->Ints = Info.IntProperties;
	for (const TPair<uint32, uint64>& P : Info.Int64Properties)
	{
		D->Int64s.Add(P.Key, int64(P.Value));
	}
	D->Bools = Info.BoolProperties;
	D->Floats = Info.FloatProperties;
	D->Strings = Info.StringProperties;
	D->Spells = Info.SpellIds;
	D->SpellNames.Reserve(D->Spells.Num());
	for (const int32 Id : D->Spells)
	{
		D->SpellNames.Add(SpellName(Id));
	}
	D->ArmorLevels = Info.ArmorLevels;
	D->Ratings[0] = Info.DamageRating;
	D->Ratings[1] = Info.DamageResistRating;
	D->Ratings[2] = Info.CritRating;
	D->Ratings[3] = Info.CritDamageRating;
	D->Ratings[4] = Info.CritResistRating;
	D->Ratings[5] = Info.CritDamageResistRating;
	D->bWeapon = Info.bHasWeaponProfile;
	D->WeaponSkill = Info.WeaponSkill;
	D->WeaponDamageMod = Info.WeaponDamageMod;
	D->WeaponLength = Info.WeaponLength;
	D->WeaponMaxVelocity = Info.WeaponMaxVelocity;
	D->Inscription = Info.Inscription;
	// Plan 56: the nether protection (the wire's seventh), the three enchantment words, and the spells cast on the item.
	D->Format = DetailsFormat;
	D->Nether = Info.ArmorResistances.IsValidIndex(6) ? double(Info.ArmorResistances[6]) : -1.0;
	D->Raised[0] = uint32(Info.ArmorEnchantments);
	D->Raised[1] = uint32(Info.WeaponEnchantments);
	D->Raised[2] = uint32(Info.ResistanceEnchantments);
	for (const int32 Entry : Info.SpellBookEntries)
	{
		if ((uint32(Entry) & 0x80000000u) != 0)
		{
			D->EnchantSpells.AddUnique(int32(uint32(Entry) & 0x7FFFFFFFu));
		}
	}
	// Plan 43: the weapon profile and the armor's protections also under Decal's keys, as the client gives them to plugins
	// (ACEPluginAutomation.cpp) and as Virindi saved them, so the Global Inventory rules read live and imported items alike.
	if (Info.bHasWeaponProfile)
	{
		D->Ints.Add(218103839u, Info.WeaponTime);
		D->Ints.Add(218103840u, Info.WeaponSkill);
		D->Ints.Add(218103841u, Info.DamageType);
		D->Ints.Add(218103842u, Info.Damage);
		D->Floats.Add(167772171u, Info.DamageVariance);
		D->Floats.Add(167772172u, Info.WeaponOffense);
		D->Floats.Add(167772173u, Info.WeaponMaxVelocity);
		D->Floats.Add(167772174u, Info.WeaponDamageMod);
	}
	// Decal's order Slash, Pierce, Bludgeon, Acid, Electric, Fire, Cold from the wire's.
	static const int32 ArmorOrder[] = {0, 1, 2, 5, 7, 4, 3};
	for (int32 I = 0; I < UE_ARRAY_COUNT(ArmorOrder); ++I)
	{
		if (Info.ArmorResistances.IsValidIndex(ArmorOrder[I]))
		{
			D->Floats.Add(167772160u + uint32(I), Info.ArmorResistances[ArmorOrder[I]]);
		}
	}
	return D;
}

const TCHAR* PlaceName(EPlace Place)
{
	switch (Place)
	{
	case EPlace::Worn: return TEXT("worn");
	case EPlace::Storage: return TEXT("storage");
	default: return TEXT("pack");
	}
}

FString FItem::Look() const
{
	return FString::Printf(TEXT("%s|%d|%d|%d|%d"), *Name, Icon, Overlay, Underlay, Material);
}

const FItem* FCharacter::FindItem(int32 Guid) const
{
	return Items.FindByPredicate([Guid](const FItem& It) { return It.Guid == Guid; });
}

FItem* FCharacter::FindItem(int32 Guid)
{
	return Items.FindByPredicate([Guid](const FItem& It) { return It.Guid == Guid; });
}

FStorage* FCharacter::FindStorage(int32 Guid)
{
	return Storages.FindByPredicate([Guid](const FStorage& St) { return St.Guid == Guid; });
}

int32 FCharacter::ItemCount() const
{
	int32 N = Items.Num();
	for (const FStorage& St : Storages)
	{
		N += St.Items.Num();
	}
	return N;
}

int64 UnixNow()
{
	return PersonalUIItemDbStoreData::S().TestNow.IsSet() ? *PersonalUIItemDbStoreData::S().TestNow : FDateTime::UtcNow().ToUnixTimestamp();
}

void SetUnixNowForTests(TOptional<int64> Now)
{
	PersonalUIItemDbStoreData::S().TestNow = Now;
}

namespace Store
{
FString Root()
{
	return PersonalUIItemDbStoreData::S().TestRoot.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("Personal/Inventory") : PersonalUIItemDbStoreData::S().TestRoot;
}

void SetRootForTests(const FString& Folder)
{
	WaitForSaves();
	PersonalUIItemDbStoreData::S().TestRoot = Folder;
}

FString Encode(const FString& Name)
{
	FString Out;
	Out.Reserve(Name.Len());
	for (int32 I = 0; I < Name.Len(); ++I)
	{
		const TCHAR C = Name[I];
		const bool bEnd = I == Name.Len() - 1 && (C == TEXT('.') || C == TEXT(' '));
		if (C < 32 || C == TEXT('%') || C == TEXT('<') || C == TEXT('>') || C == TEXT(':') || C == TEXT('"') || C == TEXT('/')
			|| C == TEXT('\\') || C == TEXT('|') || C == TEXT('?') || C == TEXT('*') || bEnd)
		{
			Out += FString::Printf(TEXT("%%%02X"), uint32(C) & 0xFF);
		}
		else
		{
			Out.AppendChar(C);
		}
	}
	return Out.IsEmpty() ? FString(TEXT("%00")) : Out;
}

FString Decode(const FString& FileName)
{
	FString Out;
	for (int32 I = 0; I < FileName.Len(); ++I)
	{
		if (FileName[I] == TEXT('%') && I + 2 < FileName.Len())
		{
			const FString Hex = FileName.Mid(I + 1, 2);
			const uint32 Code = FParse::HexNumber(*Hex);
			if (Code != 0)
			{
				Out.AppendChar(TCHAR(Code));
			}
			I += 2;
			continue;
		}
		Out.AppendChar(FileName[I]);
	}
	return Out;
}

FString PathOf(const FString& Server, const FString& Character)
{
	return Root() / Encode(Server) / (Encode(Character) + TEXT(".json"));
}

FString ToJson(const FCharacter& Character)
{
	FString Text;
	Text.Reserve(256 + Character.ItemCount() * 400);
	TSharedRef<FWriter> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
	W->WriteObjectStart();
	W->WriteValue(TEXT("version"), FileVersion);
	W->WriteValue(TEXT("server"), Character.Server);
	W->WriteValue(TEXT("character"), Character.Name);
	W->WriteValue(TEXT("updated"), Character.Updated);
	W->WriteValue(TEXT("imported"), Character.bImported);
	W->WriteValue(TEXT("count"), Character.ItemCount());
	W->WriteArrayStart(TEXT("items"));
	for (const FItem& It : Character.Items)
	{
		PersonalUIItemDbStoreData::WriteItem(*W, It);
	}
	W->WriteArrayEnd();
	W->WriteArrayStart(TEXT("storages"));
	for (const FStorage& St : Character.Storages)
	{
		W->WriteObjectStart();
		W->WriteValue(TEXT("id"), uint32(St.Guid));
		W->WriteValue(TEXT("name"), St.Name);
		W->WriteValue(TEXT("saved"), St.Saved);
		W->WriteArrayStart(TEXT("items"));
		for (const FItem& It : St.Items)
		{
			PersonalUIItemDbStoreData::WriteItem(*W, It);
		}
		W->WriteArrayEnd();
		W->WriteObjectEnd();
	}
	W->WriteArrayEnd();
	W->WriteObjectEnd();
	W->Close();
	return Text;
}

bool FromJson(const FString& Text, FCharacter& Out, FString& OutError)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		OutError = TEXT("not JSON");
		return false;
	}
	const int64 Version = PersonalUIItemDbStoreData::Int64Of(Root, TEXT("version"));
	if (Version < OldestFileVersion || Version > FileVersion)
	{
		OutError = FString::Printf(TEXT("version %lld, not %d to %d"), Version, OldestFileVersion, FileVersion);
		return false;
	}
	Out = FCharacter();
	if (!Root->TryGetStringField(TEXT("server"), Out.Server) || !Root->TryGetStringField(TEXT("character"), Out.Name) || Out.Name.IsEmpty())
	{
		OutError = TEXT("no server or character");
		return false;
	}
	Out.Updated = PersonalUIItemDbStoreData::Int64Of(Root, TEXT("updated"));
	Root->TryGetBoolField(TEXT("imported"), Out.bImported);
	PersonalUIItemDbStoreData::ReadItems(Root, Out.Items);
	const TArray<TSharedPtr<FJsonValue>>* Storages = nullptr;
	if (Root->TryGetArrayField(TEXT("storages"), Storages))
	{
		for (const TSharedPtr<FJsonValue>& V : *Storages)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
			if (!O.IsValid())
			{
				continue;
			}
			FStorage St;
			St.Guid = int32(uint32(PersonalUIItemDbStoreData::Int64Of(O, TEXT("id"))));
			O->TryGetStringField(TEXT("name"), St.Name);
			St.Saved = PersonalUIItemDbStoreData::Int64Of(O, TEXT("saved"));
			PersonalUIItemDbStoreData::ReadItems(O, St.Items);
			for (FItem& It : St.Items)
			{
				It.Place = EPlace::Storage;
			}
			if (St.Guid != 0)
			{
				Out.Storages.Add(MoveTemp(St));
			}
		}
	}
	return true;
}

bool Save(const FCharacter& Character)
{
	const FString Path = PathOf(Character.Server, Character.Name);
	if (UE::Tasks::FTask* Previous = PersonalUIItemDbStoreData::S().Saves.Find(Path))
	{
		Previous->Wait();
		PersonalUIItemDbStoreData::S().Saves.Remove(Path);
	}
	const bool bOk = PersonalUIItemDbStoreData::WriteFile(Path, ToJson(Character));
	if (!bOk)
	{
		PersonalUIItemDbStoreData::Log(FString::Printf(TEXT("could not write %s"), *Path));
	}
	++PersonalUIItemDbStoreData::S().Finished;
	return bOk;
}

void SaveInBackground(const FCharacter& Character)
{
	check(IsInGameThread());
	const FString Path = PathOf(Character.Server, Character.Name);
	// The item list is copied here (each item's details are a shared pointer); the text is made and written on the worker.
	TSharedRef<const FCharacter> Copy = MakeShared<FCharacter>(Character);
	UE::Tasks::FTask Previous;
	if (const UE::Tasks::FTask* Found = PersonalUIItemDbStoreData::S().Saves.Find(Path))
	{
		Previous = *Found;
	}
	PersonalUIItemDbStoreData::S().Saves.Add(Path, UE::Tasks::Launch(UE_SOURCE_LOCATION, [Copy, Path]
	{
		const double Start = FPlatformTime::Seconds();
		const FString Text = ToJson(*Copy);
		const bool bOk = PersonalUIItemDbStoreData::WriteFile(Path, Text);
		++PersonalUIItemDbStoreData::S().Finished;
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: ItemDb store saved %s (%d items, %d bytes, %.1f ms on a worker)%s"), *Copy->Name, Copy->ItemCount(),
			Text.Len(), (FPlatformTime::Seconds() - Start) * 1000.0, bOk ? TEXT("") : TEXT(", NOT WRITTEN"));
	}, UE::Tasks::Prerequisites(Previous)));
}

void WaitForSaves()
{
	for (TPair<FString, UE::Tasks::FTask>& P : PersonalUIItemDbStoreData::S().Saves)
	{
		P.Value.Wait();
	}
	PersonalUIItemDbStoreData::S().Saves.Reset();
}

int32 NumSavesFinished()
{
	return PersonalUIItemDbStoreData::S().Finished.load();
}

bool Load(const FString& Server, const FString& Character, FCharacter& Out, FString& OutError)
{
	const FString Path = PathOf(Server, Character);
	if (const UE::Tasks::FTask* Pending = PersonalUIItemDbStoreData::S().Saves.Find(Path))
	{
		Pending->Wait();
	}
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = TEXT("no file");
		return false;
	}
	return FromJson(Text, Out, OutError);
}

void LoadInBackground(const FString& Server, const FString& Character, TFunction<void(bool bLoaded, FCharacter&& Loaded)> Done)
{
	check(IsInGameThread());
	const FString Path = PathOf(Server, Character);
	UE::Tasks::FTask Previous;
	if (const UE::Tasks::FTask* Found = PersonalUIItemDbStoreData::S().Saves.Find(Path))
	{
		Previous = *Found;
	}
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Path, Done = MoveTemp(Done)]() mutable
	{
		const double Start = FPlatformTime::Seconds();
		TSharedRef<FCharacter> Loaded = MakeShared<FCharacter>();
		FString Text, Error;
		bool bOk = FFileHelper::LoadFileToString(Text, *Path);
		bOk = bOk && FromJson(Text, *Loaded, Error);
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: ItemDb store read %s: %s (%d items, %.1f ms on a worker)"), *Path, bOk ? TEXT("ok") : *Error,
			bOk ? Loaded->ItemCount() : 0, (FPlatformTime::Seconds() - Start) * 1000.0);
		AsyncTask(ENamedThreads::GameThread, [bOk, Loaded, Done = MoveTemp(Done)]() mutable
		{
			Done(bOk, MoveTemp(*Loaded));
		});
	}, UE::Tasks::Prerequisites(Previous));
}

TArray<FString> Characters(const FString& Server)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Root() / Encode(Server) / TEXT("*.json")), true, false);
	TArray<FString> Out;
	for (const FString& File : Files)
	{
		Out.Add(Decode(FPaths::GetBaseFilename(File)));
	}
	Out.Sort();
	return Out;
}

bool Exists(const FString& Server, const FString& Character)
{
	return IFileManager::Get().FileExists(*PathOf(Server, Character));
}

bool Remove(const FString& Server, const FString& Character)
{
	const FString Path = PathOf(Server, Character);
	if (UE::Tasks::FTask* Pending = PersonalUIItemDbStoreData::S().Saves.Find(Path))
	{
		Pending->Wait();
		PersonalUIItemDbStoreData::S().Saves.Remove(Path);
	}
	return IFileManager::Get().Delete(*Path, false, true, true);
}

int64 FileSize(const FString& Server, const FString& Character)
{
	return IFileManager::Get().FileSize(*PathOf(Server, Character));
}
}
}
