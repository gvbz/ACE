// New interface, item database: the Virindi Global Inventory import (PersonalUIItemDbImport.h).
#include "Personal/UI/PersonalUIItemDbImport.h"
#include "Personal/UI/PersonalUIItemDbCollect.h"
#include "Personal/UI/PersonalUIItemDbSqlite.h"

namespace PersonalUIItemDbImportData
{
	struct FCursor
	{
		const uint8* B;
		int64 N;
		int64 P = 0;
		bool bOk = true;

		bool Need(int64 Count)
		{
			bOk = bOk && Count >= 0 && P + Count <= N;
			return bOk;
		}
		int32 I32()
		{
			if (!Need(4)) return 0;
			const int32 X = int32(uint32(B[P]) | (uint32(B[P + 1]) << 8) | (uint32(B[P + 2]) << 16) | (uint32(B[P + 3]) << 24));
			P += 4;
			return X;
		}
		int64 I64()
		{
			if (!Need(8)) return 0;
			uint64 X = 0;
			for (int32 I = 7; I >= 0; --I) X = (X << 8) | B[P + I];
			P += 8;
			return int64(X);
		}
		double F64()
		{
			const int64 X = I64();
			double D = 0.0;
			FMemory::Memcpy(&D, &X, 8);
			return D;
		}
		uint8 U8()
		{
			return Need(1) ? B[P++] : 0;
		}
		/** A .NET string: its length in 7-bit groups (low first), then UTF-8. */
		FString Str()
		{
			int64 Len = 0;
			int32 Shift = 0;
			uint8 C = 0;
			do
			{
				C = U8();
				Len |= int64(C & 0x7F) << Shift;
				Shift += 7;
			} while (bOk && (C & 0x80) && Shift < 35);
			if (!Need(Len))
			{
				return FString();
			}
			const FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(B + P), int32(Len));
			P += Len;
			return FString(Conv.Length(), Conv.Get());
		}
		/** A count that fits in what is left (each entry at least MinBytes). */
		int32 Count(int64 MinBytes)
		{
			const int32 C = I32();
			if (C < 0 || (MinBytes > 0 && int64(C) * MinBytes > N - P))
			{
				bOk = false;
				return 0;
			}
			return C;
		}
	};

	int32 IconDid(int32 V)
	{
		return V ? int32(0x06000000u + uint32(V)) : 0;
	}
}

namespace PersonalUIItemDbImport
{
using namespace PersonalUIItemDbImportData;
using namespace PersonalUIItemDbSqlite;

bool Decode(TConstArrayView<uint8> Data, FDecoded& Out)
{
	FCursor C{Data.GetData(), Data.Num()};
	for (int32 N = C.Count(8); N > 0 && C.bOk; --N)
	{
		const uint32 K = uint32(C.I32());
		Out.Ints.Add(K, C.I32());
	}
	for (int32 N = C.Count(5); N > 0 && C.bOk; --N)
	{
		const uint32 K = uint32(C.I32());
		Out.Strings.Add(K, C.Str());
	}
	for (int32 N = C.Count(5); N > 0 && C.bOk; --N)
	{
		const uint32 K = uint32(C.I32());
		Out.Bools.Add(K, C.U8() != 0);
	}
	for (int32 N = C.Count(12); N > 0 && C.bOk; --N)
	{
		const uint32 K = uint32(C.I32());
		Out.Floats.Add(K, C.F64());
	}
	for (int32 N = C.Count(12); N > 0 && C.bOk; --N)
	{
		const uint32 K = uint32(C.I32());
		Out.Int64s.Add(K, C.I64());
	}
	for (int32 N = C.Count(4); N > 0 && C.bOk; --N)
	{
		Out.Spells.Add(C.I32());
	}
	if (C.bOk && C.P + 4 <= C.N)
	{
		Out.UseSpell = C.I32();
	}
	return C.bOk;
}

FItem Convert(uint32 ObjectId, const FString& ObjectName, int32 ObjectClass, const FDecoded& D, TFunctionRef<FString(int32 Material)> MaterialName, int64 Now)
{
	TSharedRef<FDetails> Det = MakeShared<FDetails>();
	Det->Ints = D.Ints;
	// The client has these two the other way round.
	const int32* A = D.Ints.Find(KeySwapA);
	const int32* B = D.Ints.Find(KeySwapB);
	const TOptional<int32> AV = A ? TOptional<int32>(*A) : TOptional<int32>(), BV = B ? TOptional<int32>(*B) : TOptional<int32>();
	Det->Ints.Remove(KeySwapA);
	Det->Ints.Remove(KeySwapB);
	if (BV.IsSet()) Det->Ints.Add(KeySwapA, *BV);
	if (AV.IsSet()) Det->Ints.Add(KeySwapB, *AV);
	const int32 Container = Det->Ints.FindRef(KeyContainer);
	const int32 Wielded = Det->Ints.FindRef(10);

	FItem It;
	It.Guid = int32(ObjectId);
	It.Class = ObjectClass;
	if (Wielded != 0)
	{
		Det->Ints.Add(KeyWielder, Container);
		Det->Ints.Add(KeyWieldSlot, Wielded);
		Det->Ints.Add(KeyContainer, 0);
		It.Place = EPlace::Worn;
		It.WornSlot = int64(uint32(Wielded));
	}
	else
	{
		It.Place = EPlace::Pack;
		It.Container = Container;
	}
	It.Material = Det->Ints.FindRef(131);
	It.Name = Collect::FullName(ObjectName, It.Material > 0 ? MaterialName(It.Material) : FString());
	const int32 Stack = Det->Ints.FindRef(KeyStack);
	It.Stack = Stack ? Stack : 1;
	It.Icon = IconDid(Det->Ints.FindRef(KeyIcon));
	It.Overlay = IconDid(Det->Ints.FindRef(KeyOverlay));
	It.Underlay = IconDid(Det->Ints.FindRef(KeyUnderlay));
	// Plan 43: what the live client keeps of an item without an appraisal (FItem).
	It.MaxStack = Det->Ints.FindRef(KeyStackMax);
	It.ValidSlots = int64(uint32(Det->Ints.FindRef(KeyValidSlots)));
	It.Coverage = Det->Ints.FindRef(218103821u);
	It.Effects = Det->Ints.FindRef(KeyEffects);
	It.ItemType = Det->Ints.FindRef(KeyType);
	It.Structure = Det->Ints.FindRef(92);
	It.MaxStructure = Det->Ints.FindRef(91);
	if (const double* Work = D.Floats.Find(167772169u))
	{
		It.Workmanship = *Work;
	}
	Det->Strings = D.Strings;
	Det->Floats = D.Floats;
	Det->Bools = D.Bools;
	Det->Int64s = D.Int64s;
	// Spells: the use spell first, then the others in order, each once.
	TSet<int32> Seen;
	TArray<int32> Rest;
	for (const int32 S : D.Spells)
	{
		bool bAlready = false;
		Seen.Add(S, &bAlready);
		if (!bAlready && S != D.UseSpell)
		{
			Rest.Add(S);
		}
	}
	Rest.Sort();
	if (D.UseSpell >= 0 && Seen.Contains(D.UseSpell))
	{
		Det->Spells.Add(D.UseSpell);
	}
	Det->Spells.Append(Rest);
	Det->Inscription = D.Strings.FindRef(7);
	// Wanted as the collector's rule says; Virindi had it appraised.
	FLiveItem L;
	L.Name = It.Name;
	L.Class = It.Class;
	L.Underlay = It.Underlay;
	L.MaxStack = Det->Ints.FindRef(KeyStackMax);
	L.ValidSlots = int64(uint32(Det->Ints.FindRef(KeyValidSlots)));
	It.bWantsDetails = Collect::NeedsDetails(L);
	It.Details = Det;
	It.Appraised = Now;
	It.Seen = Now;
	return It;
}

FResult Read(TArray<uint8> Bytes, const FOptions& Options)
{
	FResult R;
	FReader Db;
	if (!Db.Open(MoveTemp(Bytes), R.Error))
	{
		return R;
	}
	if (!Db.HasTable(TEXT("ObjectData")))
	{
		R.Error = TEXT("This isn't a Virindi Global Inventory database (no ObjectData table).");
		return R;
	}
	const TArray<FString> Cols = Db.Columns(TEXT("ObjectData"));
	const int32 CId = Cols.IndexOfByKey(TEXT("ObjectID")), CName = Cols.IndexOfByKey(TEXT("ObjectName")), CClass = Cols.IndexOfByKey(TEXT("ObjectClass"));
	const int32 CServer = Cols.IndexOfByKey(TEXT("OwnerServer")), CChar = Cols.IndexOfByKey(TEXT("OwnerCharName")), CData = Cols.IndexOfByKey(TEXT("SerializedData"));
	if (CId == INDEX_NONE || CName == INDEX_NONE || CServer == INDEX_NONE || CChar == INDEX_NONE || CData == INDEX_NONE)
	{
		R.Error = TEXT("This isn't a Virindi Global Inventory database (ObjectData has other columns).");
		return R;
	}
	TMap<FString, TSet<FString>> ByServer;
	TMap<FString, int32> Index;
	TSet<FString> Skipped;
	auto IsSaved = [&Options](const FString& Name)
	{
		return Name.Equals(Options.LoggedIn, ESearchCase::IgnoreCase)
			|| Options.Saved.ContainsByPredicate([&Name](const FString& S) { return S.Equals(Name, ESearchCase::IgnoreCase); });
	};
	FString Error;
	const bool bRead = Db.ReadTable(TEXT("ObjectData"), [&](int64, const TArray<FValue>& V)
	{
		const int32 Need = FMath::Max(FMath::Max(CId, CName), FMath::Max(FMath::Max(CServer, CChar), CData));
		if (V.Num() <= Need || V[CServer].Type != FValue::EType::Text || V[CChar].Type != FValue::EType::Text || V[CData].Type != FValue::EType::Blob)
		{
			++R.Failed;
			return;
		}
		const FString& Server = V[CServer].Text;
		const FString& Char = V[CChar].Text;
		ByServer.FindOrAdd(Server).Add(Char);
		if (!Server.Equals(Options.Server, ESearchCase::IgnoreCase))
		{
			return;
		}
		if (IsSaved(Char))
		{
			Skipped.Add(Char);
			return;
		}
		FDecoded D;
		if (!Decode(V[CData].Blob, D))
		{
			++R.Failed;
			return;
		}
		const int32 Class = CClass != INDEX_NONE ? int32(V[CClass].AsInt()) : 0;
		if (!Collect::IsSaved(Class))
		{
			return;
		}
		int32* At = Index.Find(Char);
		if (!At)
		{
			FCharacter& New = R.Characters.AddDefaulted_GetRef();
			New.Server = Options.Server;
			New.Name = Char;
			New.Updated = Options.Now;
			New.bImported = true;
			At = &Index.Add(Char, R.Characters.Num() - 1);
		}
		const FString Name = V[CName].Type == FValue::EType::Text ? V[CName].Text : FString();
		R.Characters[*At].Items.Add(Convert(uint32(V[CId].AsInt()), Name, Class, D,
			[&Options](int32 M) { return Options.MaterialName ? Options.MaterialName(M) : FString(); }, Options.Now));
		++R.Items;
	}, Error);
	if (!bRead)
	{
		R.Error = FString::Printf(TEXT("This database cannot be read (%s)."), *Error);
		return R;
	}
	for (const TPair<FString, TSet<FString>>& P : ByServer)
	{
		R.ServerCharacters.Add(P.Key, P.Value.Num());
	}
	R.Skipped = Skipped.Array();
	R.Skipped.Sort();
	R.Characters.Sort([](const FCharacter& A, const FCharacter& B) { return A.Name < B.Name; });
	for (FCharacter& C : R.Characters)
	{
		C.Items.Sort([](const FItem& A, const FItem& B) { return uint32(A.Guid) < uint32(B.Guid); });
	}
	R.bOk = true;
	return R;
}

void NameSpells(FCharacter& Character, TFunctionRef<FString(int32 SpellId)> SpellName)
{
	TMap<int32, FString> Names;
	for (FItem& It : Character.Items)
	{
		if (!It.Details.IsValid() || It.Details->Spells.IsEmpty())
		{
			continue;
		}
		TSharedRef<FDetails> D = MakeShared<FDetails>(*It.Details);
		D->SpellNames.Reset();
		for (const int32 Id : D->Spells)
		{
			FString* Name = Names.Find(Id);
			if (!Name)
			{
				Name = &Names.Add(Id, SpellName(Id));
			}
			D->SpellNames.Add(*Name);
		}
		It.Details = D;
	}
}

FString ChatLine(int32 Characters, int32 Items, int32 Skipped)
{
	return FString::Printf(TEXT("Global Inventory: %d characters and %d items imported, %d characters skipped."), Characters, Items, Skipped);
}

FString FailedLine(const FString& Error)
{
	return FString::Printf(TEXT("Global Inventory: the import failed: %s"), *Error);
}
}
