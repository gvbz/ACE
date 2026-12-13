// New interface, item database: the read-only SQLite reader (PersonalUIItemDbSqlite.h).
#include "Personal/UI/PersonalUIItemDbSqlite.h"

namespace PersonalUIItemDbSqliteData
{
	uint32 U16(const TArray<uint8>& B, int64 At)
	{
		return At >= 0 && At + 2 <= B.Num() ? (uint32(B[At]) << 8) | B[At + 1] : 0;
	}

	uint32 U32(const TArray<uint8>& B, int64 At)
	{
		return At >= 0 && At + 4 <= B.Num() ? (uint32(B[At]) << 24) | (uint32(B[At + 1]) << 16) | (uint32(B[At + 2]) << 8) | B[At + 3] : 0;
	}

	/** A SQLite varint at At (big-endian, 7 bits a byte, the ninth byte whole); false past End. */
	bool Varint(const uint8* B, int64 End, int64& At, int64& Out)
	{
		uint64 V = 0;
		for (int32 I = 0; I < 9; ++I)
		{
			if (At >= End)
			{
				return false;
			}
			const uint8 C = B[At++];
			if (I == 8)
			{
				V = (V << 8) | C;
				Out = int64(V);
				return true;
			}
			V = (V << 7) | (C & 0x7F);
			if (C < 0x80)
			{
				Out = int64(V);
				return true;
			}
		}
		return false;
	}

	FString TextOf(const uint8* P, int64 N, int32 Encoding)
	{
		if (N <= 0)
		{
			return FString();
		}
		if (Encoding == 1)
		{
			const FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(P), int32(N));
			return FString(Conv.Length(), Conv.Get());
		}
		FString Out;
		Out.Reserve(int32(N / 2));
		for (int64 I = 0; I + 1 < N; I += 2)
		{
			Out.AppendChar(TCHAR(Encoding == 2 ? (P[I] | (P[I + 1] << 8)) : ((P[I] << 8) | P[I + 1])));
		}
		return Out;
	}
}

namespace PersonalUIItemDbSqlite
{
using namespace PersonalUIItemDbSqliteData;

TArray<FString> ParseColumns(const FString& Sql, int32& OutRowIdColumn)
{
	OutRowIdColumn = INDEX_NONE;
	TArray<FString> Out;
	const int32 Open = Sql.Find(TEXT("("));
	if (Open == INDEX_NONE)
	{
		return Out;
	}
	// The parts between top-level commas, up to the closing parenthesis.
	TArray<FString> Parts;
	FString Part;
	int32 Depth = 0;
	TCHAR Quote = 0;
	for (int32 I = Open + 1; I < Sql.Len(); ++I)
	{
		const TCHAR C = Sql[I];
		if (Quote)
		{
			Part.AppendChar(C);
			if (C == Quote)
			{
				Quote = 0;
			}
			continue;
		}
		if (C == TEXT('"') || C == TEXT('\'') || C == TEXT('`'))
		{
			Quote = C;
		}
		else if (C == TEXT('['))
		{
			Quote = TEXT(']');
		}
		else if (C == TEXT('('))
		{
			++Depth;
		}
		else if (C == TEXT(')'))
		{
			if (Depth == 0)
			{
				break;
			}
			--Depth;
		}
		else if (C == TEXT(',') && Depth == 0)
		{
			Parts.Add(Part);
			Part.Reset();
			continue;
		}
		Part.AppendChar(C);
	}
	Parts.Add(Part);
	for (const FString& Raw : Parts)
	{
		const FString P = Raw.TrimStartAndEnd();
		if (P.IsEmpty())
		{
			continue;
		}
		const FString Upper = P.ToUpper();
		if (Upper.StartsWith(TEXT("CONSTRAINT")) || Upper.StartsWith(TEXT("PRIMARY KEY")) || Upper.StartsWith(TEXT("UNIQUE"))
			|| Upper.StartsWith(TEXT("CHECK")) || Upper.StartsWith(TEXT("FOREIGN KEY")))
		{
			continue;
		}
		FString Name;
		int32 End = 0;
		const TCHAR First = P[0];
		if (First == TEXT('"') || First == TEXT('`') || First == TEXT('['))
		{
			const TCHAR Close = First == TEXT('[') ? TEXT(']') : First;
			End = 1;
			while (End < P.Len() && P[End] != Close)
			{
				Name.AppendChar(P[End++]);
			}
			++End;
		}
		else
		{
			while (End < P.Len() && !FChar::IsWhitespace(P[End]))
			{
				Name.AppendChar(P[End++]);
			}
		}
		// INTEGER PRIMARY KEY (the type exactly INTEGER): the rowid itself.
		const FString Rest = P.Mid(End).TrimStartAndEnd().ToUpper();
		if (Rest.StartsWith(TEXT("INTEGER")) && Rest.Contains(TEXT("PRIMARY KEY")) && !Rest.Contains(TEXT("DESC")))
		{
			OutRowIdColumn = Out.Num();
		}
		Out.Add(Name);
	}
	return Out;
}

bool FReader::Open(TArray<uint8> InBytes, FString& OutError)
{
	Bytes = MoveTemp(InBytes);
	Tables.Reset();
	static const char Magic[] = "SQLite format 3";
	if (Bytes.Num() < 100 || FMemory::Memcmp(Bytes.GetData(), Magic, 16) != 0)
	{
		OutError = TEXT("This isn't a SQLite database.");
		return false;
	}
	PageSizeBytes = int32(U16(Bytes, 16));
	if (PageSizeBytes == 1)
	{
		PageSizeBytes = 65536;
	}
	if (PageSizeBytes < 512 || (PageSizeBytes & (PageSizeBytes - 1)) != 0)
	{
		OutError = FString::Printf(TEXT("This SQLite database has a page size it cannot have (%d)."), PageSizeBytes);
		return false;
	}
	Usable = PageSizeBytes - Bytes[20];
	Encoding = int32(U32(Bytes, 56));
	if (Encoding == 0)
	{
		Encoding = 1;
	}
	if (Encoding < 1 || Encoding > 3)
	{
		OutError = TEXT("This SQLite database has an unknown text encoding.");
		return false;
	}
	// The schema: sqlite_master on page 1 (type, name, tbl_name, rootpage, sql).
	FString Error;
	const bool bOk = Walk(1, [this](int64, const TArray<FValue>& V)
	{
		if (V.Num() >= 5 && V[0].Type == FValue::EType::Text && V[0].Text == TEXT("table") && V[1].Type == FValue::EType::Text)
		{
			FTable T;
			T.Root = V[3].AsInt();
			T.Sql = V[4].Text;
			T.Columns = ParseColumns(T.Sql, T.RowIdColumn);
			Tables.Add(V[1].Text, MoveTemp(T));
		}
		return true;
	}, Error);
	if (!bOk)
	{
		OutError = FString::Printf(TEXT("This SQLite database's schema cannot be read (%s)."), *Error);
		return false;
	}
	return true;
}

bool FReader::HasTable(const FString& Table) const
{
	return Tables.Contains(Table);
}

TArray<FString> FReader::Columns(const FString& Table) const
{
	const FTable* T = Tables.Find(Table);
	return T ? T->Columns : TArray<FString>();
}

bool FReader::ReadTable(const FString& Table, TFunctionRef<void(int64 RowId, const TArray<FValue>& Values)> Each, FString& OutError) const
{
	const FTable* T = Tables.Find(Table);
	if (!T)
	{
		OutError = FString::Printf(TEXT("no table %s"), *Table);
		return false;
	}
	const int32 RowIdColumn = T->RowIdColumn;
	return Walk(T->Root, [&Each, RowIdColumn](int64 RowId, const TArray<FValue>& Values)
	{
		if (RowIdColumn != INDEX_NONE && Values.IsValidIndex(RowIdColumn) && Values[RowIdColumn].IsNull())
		{
			TArray<FValue> With = Values;
			With[RowIdColumn].Type = FValue::EType::Int;
			With[RowIdColumn].Int = RowId;
			Each(RowId, With);
		}
		else
		{
			Each(RowId, Values);
		}
		return true;
	}, OutError);
}

bool FReader::Walk(int64 Root, TFunctionRef<bool(int64 RowId, const TArray<FValue>& Values)> Each, FString& OutError) const
{
	const int64 Pages = NumPages();
	TArray<int64> Stack;
	Stack.Add(Root);
	TSet<int64> Seen;
	TArray<uint8> Data;
	TArray<FValue> Values;
	while (!Stack.IsEmpty())
	{
		const int64 Page = Stack.Pop(EAllowShrinking::No);
		if (Page < 1 || Page > Pages)
		{
			OutError = FString::Printf(TEXT("page %lld is outside the file"), Page);
			return false;
		}
		bool bAlready = false;
		Seen.Add(Page, &bAlready);
		if (bAlready)
		{
			OutError = FString::Printf(TEXT("page %lld is reached twice"), Page);
			return false;
		}
		const int64 Base = (Page - 1) * PageSizeBytes;
		const int64 H = Page == 1 ? Base + 100 : Base;
		const uint8 Type = Bytes[H];
		const int32 Cells = int32(U16(Bytes, H + 3));
		const int64 Pointers = H + (Type == 0x05 || Type == 0x02 ? 12 : 8);
		if (Pointers + 2 * int64(Cells) > Base + PageSizeBytes)
		{
			OutError = FString::Printf(TEXT("page %lld has too many cells"), Page);
			return false;
		}
		if (Type == 0x05)
		{
			// Interior: the right-most child last, so the children are read in order.
			Stack.Add(U32(Bytes, H + 8));
			for (int32 I = Cells - 1; I >= 0; --I)
			{
				Stack.Add(U32(Bytes, Base + U16(Bytes, Pointers + 2 * I)));
			}
		}
		else if (Type == 0x0D)
		{
			for (int32 I = 0; I < Cells; ++I)
			{
				int64 At = Base + U16(Bytes, Pointers + 2 * I);
				int64 Size = 0, RowId = 0;
				const int64 End = Base + PageSizeBytes;
				if (!Varint(Bytes.GetData(), End, At, Size) || !Varint(Bytes.GetData(), End, At, RowId) || Size < 0)
				{
					OutError = FString::Printf(TEXT("a cell on page %lld cannot be read"), Page);
					return false;
				}
				if (!Payload(At, Size, Data, OutError) || !Record(Data, Values))
				{
					if (OutError.IsEmpty())
					{
						OutError = FString::Printf(TEXT("a record on page %lld cannot be read"), Page);
					}
					return false;
				}
				if (!Each(RowId, Values))
				{
					return true;
				}
			}
		}
		else
		{
			OutError = FString::Printf(TEXT("page %lld has the type %d, not a table page"), Page, int32(Type));
			return false;
		}
	}
	return true;
}

bool FReader::Payload(int64 At, int64 Size, TArray<uint8>& Out, FString& OutError) const
{
	// The part on the page, then overflow pages (the format's rule for table leaf cells).
	const int64 X = Usable - 35;
	int64 Local = Size;
	if (Size > X)
	{
		const int64 M = ((int64(Usable) - 12) * 32 / 255) - 23;
		const int64 K = M + ((Size - M) % (int64(Usable) - 4));
		Local = K <= X ? K : M;
	}
	if (Size > int64(Bytes.Num()) || At + Local > Bytes.Num() || At < 0)
	{
		OutError = TEXT("a record goes past the end of the file");
		return false;
	}
	Out.SetNumUninitialized(int32(Size));
	FMemory::Memcpy(Out.GetData(), Bytes.GetData() + At, Local);
	int64 Got = Local;
	int64 Next = Local < Size ? U32(Bytes, At + Local) : 0;
	int32 Guard = 0;
	while (Got < Size)
	{
		if (Next < 1 || Next > NumPages() || ++Guard > NumPages())
		{
			OutError = TEXT("an overflow page is missing");
			return false;
		}
		const int64 Base = (Next - 1) * PageSizeBytes;
		const int64 N = FMath::Min(Size - Got, int64(Usable) - 4);
		FMemory::Memcpy(Out.GetData() + Got, Bytes.GetData() + Base + 4, N);
		Got += N;
		Next = U32(Bytes, Base);
	}
	return true;
}

bool FReader::Record(const TArray<uint8>& Data, TArray<FValue>& Out) const
{
	Out.Reset();
	const uint8* B = Data.GetData();
	const int64 End = Data.Num();
	int64 At = 0, HeaderSize = 0;
	if (!Varint(B, End, At, HeaderSize) || HeaderSize > End || HeaderSize < At)
	{
		return false;
	}
	TArray<int64, TInlineAllocator<16>> Types;
	while (At < HeaderSize)
	{
		int64 T = 0;
		if (!Varint(B, HeaderSize, At, T))
		{
			return false;
		}
		Types.Add(T);
	}
	int64 Q = HeaderSize;
	for (const int64 T : Types)
	{
		FValue& V = Out.AddDefaulted_GetRef();
		if (T == 0)
		{
			continue;
		}
		if (T >= 1 && T <= 6)
		{
			static const int32 Sizes[] = {0, 1, 2, 3, 4, 6, 8};
			const int32 N = Sizes[T];
			if (Q + N > End)
			{
				return false;
			}
			uint64 X = 0;
			for (int32 I = 0; I < N; ++I)
			{
				X = (X << 8) | B[Q + I];
			}
			// Signed: the top bit of the stored width.
			const int32 Shift = 64 - 8 * N;
			V.Type = FValue::EType::Int;
			V.Int = int64(X << Shift) >> Shift;
			Q += N;
		}
		else if (T == 7)
		{
			if (Q + 8 > End)
			{
				return false;
			}
			uint64 X = 0;
			for (int32 I = 0; I < 8; ++I)
			{
				X = (X << 8) | B[Q + I];
			}
			V.Type = FValue::EType::Float;
			FMemory::Memcpy(&V.Float, &X, 8);
			Q += 8;
		}
		else if (T == 8 || T == 9)
		{
			V.Type = FValue::EType::Int;
			V.Int = T == 9 ? 1 : 0;
		}
		else if (T >= 12)
		{
			const int64 N = (T - 12) / 2;
			if (Q + N > End)
			{
				return false;
			}
			if (T % 2 == 0)
			{
				V.Type = FValue::EType::Blob;
				V.Blob.Append(B + Q, int32(N));
			}
			else
			{
				V.Type = FValue::EType::Text;
				V.Text = TextOf(B + Q, N, Encoding);
			}
			Q += N;
		}
		else
		{
			// 10 and 11 are reserved.
			return false;
		}
	}
	return true;
}
}
