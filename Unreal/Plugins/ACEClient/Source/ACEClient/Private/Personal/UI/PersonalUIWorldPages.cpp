#include "Personal/UI/PersonalUIWorld.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAtlasPage.h"
#include "Personal/UI/PersonalUIHousePage.h"
#include "Personal/UI/PersonalUIMapPage.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Widgets/Layout/SBox.h"

// New interface, map build 2: the World section's pages in the main menu window, retail's World panel taken over, and the console's
// where verb.

namespace PersonalUIWorldPagesData
{
	struct FState
	{
		TWeakPtr<SPersonalUIMapPage> Map;
		TWeakPtr<SPersonalUIAtlasPage> Atlas;
		TWeakPtr<SPersonalUIHousePage> House;
		TArray<int32> TakeoverIds;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	int32 WorldSection()
	{
		return PersonalUIMenu::FindSection(TEXT("World"));
	}

	/** Retail's tab of the World panel as a page of the section; INDEX_NONE for none (the section's key page, Map). */
	int32 PageForRetailTab(const FString& Tab)
	{
		return Tab == TEXT("HousePage") ? int32(EPersonalUIWorldPage::House) : Tab == TEXT("MapPage") ? int32(EPersonalUIWorldPage::Map) : INDEX_NONE;
	}
}

namespace PersonalUIWorld
{
using namespace PersonalUIWorldPagesData;

TSharedRef<SWidget> MakePage(const FString& WindowId, EPersonalUIWorldPage Page)
{
	PersonalUIWorldPagesData::FState& S = PersonalUIWorldPagesData::State();
	switch (Page)
	{
	case EPersonalUIWorldPage::Map:
	{
		TSharedRef<SPersonalUIMapPage> NewPage = SNew(SPersonalUIMapPage).WindowId(WindowId);
		S.Map = NewPage;
		return NewPage;
	}
	case EPersonalUIWorldPage::Atlas:
	{
		TSharedRef<SPersonalUIAtlasPage> NewPage = SNew(SPersonalUIAtlasPage).WindowId(WindowId);
		S.Atlas = NewPage;
		return NewPage;
	}
	case EPersonalUIWorldPage::House:
	{
		// Housing windows (plan 45): the House page (it asks the server when it opens, as retail's).
		TSharedRef<SPersonalUIHousePage> NewPage = SNew(SPersonalUIHousePage).WindowId(WindowId);
		S.House = NewPage;
		return NewPage;
	}
	default:
		return SNew(SBox);
	}
}

TSharedPtr<SWidget> PageForTests(EPersonalUIWorldPage Page)
{
	const PersonalUIWorldPagesData::FState& S = PersonalUIWorldPagesData::State();
	return Page == EPersonalUIWorldPage::Map ? TSharedPtr<SWidget>(S.Map.Pin()) : Page == EPersonalUIWorldPage::Atlas ? TSharedPtr<SWidget>(S.Atlas.Pin())
		: Page == EPersonalUIWorldPage::House ? TSharedPtr<SWidget>(S.House.Pin()) : nullptr;
}

void RegisterTakeover()
{
	UnregisterTakeover();
	// Retail's World panel: the World key and the toolbar's World button (no tab), Toggle House Panel (its tab), the target window's
	// gem. A window that shows the section comes to the front; else the section opens on the page (Map without a tab).
	FPersonalNewInterface::FPageTakeover Panel;
	Panel.Page = TEXT("WorldPanel_Field");
	Panel.Open = [](const FString& Tab)
	{
		const int32 Section = WorldSection();
		const int32 Page = PageForRetailTab(Tab);
		if (Page == INDEX_NONE)
		{
			for (const FString& Id : PersonalUIMenu::OpenWindows())
			{
				if (PersonalUIMenu::SectionOf(Id) == Section)
				{
					PersonalUIWindows::Raise(Id);
					Log(FString::Printf(TEXT("retail world panel: '%s' comes to the front"), *Id));
					return;
				}
			}
		}
		const FString Showing = PersonalUIMenu::FindShowing(Section, Page == INDEX_NONE ? PersonalUIMenu::KeyPage(Section) : Page);
		if (!Showing.IsEmpty())
		{
			PersonalUIWindows::Raise(Showing);
		}
		else
		{
			PersonalUIMenu::SectionKey(Section, Page, TEXT("retail world panel"));
		}
		Log(FString::Printf(TEXT("retail world panel (tab '%s'): the new page shows in '%s'"), *Tab, *PersonalUIMenu::FrontWindow()));
	};
	Panel.IsOpen = [](const FString& Tab)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		const int32 Page = PageForRetailTab(Tab);
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == WorldSection() && (Page == INDEX_NONE || PersonalUIMenu::PageOf(Front) == Page);
	};
	Panel.Close = []
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (!Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == WorldSection())
		{
			PersonalUIMenu::Close(Front, TEXT("retail world panel"));
		}
	};
	PersonalUIWorldPagesData::State().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Panel)));
}

void UnregisterTakeover()
{
	for (const int32 Id : PersonalUIWorldPagesData::State().TakeoverIds)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	PersonalUIWorldPagesData::State().TakeoverIds.Reset();
}

void Where(const FString& What)
{
	TArray<FString> Words;
	What.ParseIntoArrayWS(Words);
	const FString First = Words.Num() ? Words[0].ToLower() : FString();
	const TSharedPtr<SPersonalUIMapPage> Map = PersonalUIWorldPagesData::State().Map.Pin();
	const TSharedPtr<SPersonalUIAtlasPage> Atlas = PersonalUIWorldPagesData::State().Atlas.Pin();
	TSharedPtr<SWidget> Piece;
	TOptional<FVector2D> At;
	if (First == TEXT("house"))
	{
		// Housing windows: house recall, house location.
		const TSharedPtr<SPersonalUIHousePage> House = PersonalUIWorldPagesData::State().House.Pin();
		Piece = House && Words.IsValidIndex(1) ? House->Piece(Words[1]) : nullptr;
	}
	else if (First == TEXT("atlas"))
	{
		const FString Kind = Words.IsValidIndex(1) ? Words[1].ToLower() : FString();
		Piece = Atlas ? Atlas->Piece(Kind, Words.IsValidIndex(2) ? FCString::Atoi(*Words[2]) : 0) : nullptr;
	}
	else if (First == TEXT("map") && Words.Num() > 1 && Map)
	{
		// A place on the map: its pixel in the map piece.
		FVector2D Coordinates;
		const TSharedPtr<SPersonalUIMapSurface> Surface = Map->GetSurface();
		if (ACEWaypoint::Parse(FString::Join(TArrayView<const FString>(Words).RightChop(1), TEXT(" ")), Coordinates) && Surface)
		{
			const FGeometry& G = Surface->GetPaintSpaceGeometry();
			const FVector2D Px = Surface->PixelOf(Coordinates);
			const FIntRect Area = Surface->MapRectPx();
			if (Px.X >= Area.Min.X && Px.Y >= Area.Min.Y && Px.X <= Area.Max.X && Px.Y <= Area.Max.Y)
			{
				At = FVector2D(G.LocalToAbsolute(FVector2f(Px) / (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f)));
			}
		}
	}
	else if (Map)
	{
		int32 N = Words.IsValidIndex(1) ? FCString::Atoi(*Words[1]) : 0;
		if (First == TEXT("gem") && Words.IsValidIndex(1))
		{
			static const TCHAR* Gems[] = {TEXT("compass"), TEXT("in"), TEXT("out"), TEXT("center"), TEXT("clear")};
			N = INDEX_NONE;
			for (int32 I = 0; I < 5; ++I)
			{
				if (Words[1].Equals(Gems[I], ESearchCase::IgnoreCase))
				{
					N = I;
				}
			}
		}
		Piece = Map->Piece(First, N);
	}
	if (Piece)
	{
		At = FVector2D(Piece->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
	}
	if (At.IsSet())
	{
		Log(FString::Printf(TEXT("(console): where %s: %.0f %.0f"), *What, At->X, At->Y));
	}
	else
	{
		Log(FString::Printf(TEXT("(console): where %s: not shown"), *What));
	}
}
}
