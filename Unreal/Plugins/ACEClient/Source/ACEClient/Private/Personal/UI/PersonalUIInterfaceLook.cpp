#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalUIInterfaceLook
{
namespace
{
	const TCHAR* LookSection = TEXT("Personal.UI");
	const TCHAR* BackgroundKey = TEXT("BackgroundColor");
	/** The values set by a dragged slider and not saved yet, per EOpacity. */
	TOptional<int32> Live[3];
	int32 Saves = 0;

	TOptional<int32>& LiveOf(EOpacity Which)
	{
		return Live[FMath::Clamp(int32(Which), 0, 2)];
	}
}

TConstArrayView<const TCHAR*> BackgroundNames()
{
	static const TCHAR* Names[] = {TEXT("Umber"), TEXT("Grey"), TEXT("Slate Blue"), TEXT("Oxblood"), TEXT("Moss"), TEXT("Violet Dusk")};
	return Names;
}

FColor BackgroundSrgb(int32 Index)
{
	// The palette's ground-* colors (README, stage E5).
	static const FColor Colors[] = {FColor(0x19, 0x14, 0x0E), FColor(0x15, 0x15, 0x17), FColor(0x0F, 0x14, 0x1B), FColor(0x1A, 0x0F, 0x0E),
		FColor(0x10, 0x16, 0x10), FColor(0x15, 0x11, 0x1B)};
	return Colors[FMath::Clamp(Index, 0, int32(UE_ARRAY_COUNT(Colors)) - 1)];
}

int32 GetBackground()
{
	FString Name;
	if (GConfig && GConfig->GetString(LookSection, BackgroundKey, Name, GGameUserSettingsIni))
	{
		const int32 Found = BackgroundNames().IndexOfByPredicate([&Name](const TCHAR* N) { return Name.Equals(N, ESearchCase::IgnoreCase); });
		if (Found != INDEX_NONE)
		{
			return Found;
		}
	}
	// Oxblood: gvbz's default (2026-12-16); before it Umber.
	return PersonalUIDefaultLayout::IsEnabled() ? 3 : 0;
}

void SetBackground(int32 Index)
{
	if (GConfig && BackgroundNames().IsValidIndex(Index))
	{
		GConfig->SetString(LookSection, BackgroundKey, BackgroundNames()[Index], GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
		++Saves;
	}
}

FLinearColor GroundColor()
{
	return FLinearColor(BackgroundSrgb(GetBackground()));
}

const TCHAR* OpacityKey(EOpacity Which)
{
	switch (Which)
	{
	case EOpacity::PackWindow: return TEXT("PackWindowOpacity");
	case EOpacity::TargetBar: return TEXT("TargetBarOpacity");
	default: return TEXT("MainWindowOpacity");
	}
}

int32 DefaultOpacity(EOpacity Which)
{
	// The pack windows 75: gvbz's default (2026-12-16).
	return Which == EOpacity::PackWindow ? (PersonalUIDefaultLayout::IsEnabled() ? 75 : 60) : 100;
}

namespace
{
	uint32 GOptionsRevision = 0;
}

uint32 OptionsRevision()
{
	return GOptionsRevision;
}

void BumpOptionsRevision()
{
	++GOptionsRevision;
}

int32 GetOpacity(EOpacity Which)
{
	// 2026-11-30 (gvbz, audit): Target Bar Opacity is removed; the target window is always drawn at 100% (a saved value is ignored).
	if (Which == EOpacity::TargetBar)
	{
		return 100;
	}
	if (const TOptional<int32>& L = LiveOf(Which); L.IsSet())
	{
		return L.GetValue();
	}
	int32 Value = DefaultOpacity(Which);
	if (GConfig)
	{
		GConfig->GetInt(LookSection, OpacityKey(Which), Value, GGameUserSettingsIni);
	}
	return FMath::Clamp(Value, MinOpacity, MaxOpacity);
}

void SetOpacity(EOpacity Which, int32 Percent)
{
	BumpOptionsRevision();
	LiveOf(Which).Reset();
	if (GConfig)
	{
		GConfig->SetInt(LookSection, OpacityKey(Which), FMath::Clamp(Percent, MinOpacity, MaxOpacity), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
		++Saves;
	}
}

void SetOpacityLive(EOpacity Which, int32 Percent)
{
	BumpOptionsRevision();
	LiveOf(Which) = FMath::Clamp(Percent, MinOpacity, MaxOpacity);
}

bool SaveOpacity(EOpacity Which)
{
	const TOptional<int32> L = LiveOf(Which);
	if (!L.IsSet())
	{
		return false;
	}
	SetOpacity(Which, L.GetValue());
	return true;
}

void SavePending()
{
	for (const EOpacity Which : {EOpacity::MainWindow, EOpacity::PackWindow, EOpacity::TargetBar})
	{
		SaveOpacity(Which);
	}
}

bool HasUnsaved(EOpacity Which)
{
	return LiveOf(Which).IsSet();
}

int32 SaveCountForTests()
{
	return Saves;
}

float Alpha(EOpacity Which)
{
	return float(GetOpacity(Which)) / 100.f;
}
}
