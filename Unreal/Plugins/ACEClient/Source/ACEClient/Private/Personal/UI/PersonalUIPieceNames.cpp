#include "Personal/UI/PersonalUIPieceNames.h"
#include "Misc/StringBuilder.h"

namespace PersonalUIPieceNamesData
{
	constexpr int32 MaxParts = 7;

	struct FParts
	{
		const TCHAR* P[MaxParts] = {};

		bool operator==(const FParts& Other) const
		{
			for (int32 I = 0; I < MaxParts; ++I)
			{
				if (P[I] != Other.P[I])
				{
					return false;
				}
			}
			return true;
		}

		friend uint32 GetTypeHash(const FParts& Key)
		{
			uint32 Hash = 0;
			for (const TCHAR* Part : Key.P)
			{
				Hash = HashCombineFast(Hash, PointerHash(Part));
			}
			return Hash;
		}
	};

	TMap<FParts, FName>& Names()
	{
		static TMap<FParts, FName> Map;
		return Map;
	}

	int32 Made = 0;
}

namespace PersonalUIPieceNames
{
FName Join(const TCHAR* A, const TCHAR* B, const TCHAR* C, const TCHAR* D, const TCHAR* E, const TCHAR* F, const TCHAR* G)
{
	using namespace PersonalUIPieceNamesData;
	const FParts Key{{A, B, C, D, E, F, G}};
	if (const FName* Found = Names().Find(Key))
	{
		return *Found;
	}
	TStringBuilder<128> Text;
	for (const TCHAR* Part : Key.P)
	{
		if (Part)
		{
			Text.Append(Part);
		}
	}
	++Made;
	return Names().Add(Key, FName(Text.ToView()));
}

int32 MadeForTests()
{
	return PersonalUIPieceNamesData::Made;
}
}
