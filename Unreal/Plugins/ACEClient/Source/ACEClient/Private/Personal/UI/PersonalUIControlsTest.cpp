#include "Personal/UI/PersonalUIControlsTest.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"

namespace PersonalUIControlBoard
{
namespace
{
	const TCHAR* const RowNames[] = {
		TEXT("gem_off"), TEXT("gem_on"), TEXT("gem_sm_off"), TEXT("tab"), TEXT("drop"), TEXT("drop_green"),
		TEXT("check_off"), TEXT("check_on"), TEXT("radio_off"), TEXT("radio_on"), TEXT("toggle_off"), TEXT("toggle_on"),
		TEXT("row"), TEXT("slot"), TEXT("menu_row"), TEXT("menu_green_row"), TEXT("slider"),
	};
	const TCHAR* const ColumnNames[] = {TEXT("ready"), TEXT("hover"), TEXT("held")};
	const EPersonalUIPressLook Looks[] = {EPersonalUIPressLook::Ready, EPersonalUIPressLook::Hover, EPersonalUIPressLook::Held};

	// The palette's board: 220 css px per column, 52 per row.
	constexpr float ColumnCss = 220.f;
	constexpr float RowCss = 52.f;
}

TConstArrayView<const TCHAR*> Rows()
{
	return MakeArrayView(RowNames);
}

TConstArrayView<const TCHAR*> Columns()
{
	return MakeArrayView(ColumnNames);
}

bool IsBuilt(const FString& Row)
{
	// Every row since the lists, tabs, slots and menus.
	for (const TCHAR* Name : Rows())
	{
		if (Row == Name)
		{
			return true;
		}
	}
	return false;
}

FIntPoint SizePx(float MarginCss)
{
	const float K = PersonalUIScale::Step() / 100.f;
	return FIntPoint(FMath::RoundToInt((2.f * MarginCss + 3.f * ColumnCss) * K), FMath::RoundToInt((2.f * MarginCss + UE_ARRAY_COUNT(RowNames) * RowCss) * K));
}

TSharedRef<SWidget> Make(float MarginCss, bool bForce, TArray<FPiece>* OutPieces)
{
	const float K = PersonalUIScale::Step() / 100.f;
	const TSharedRef<SPersonalUIPixelCanvas> Canvas = SNew(SPersonalUIPixelCanvas, SizePx(MarginCss));
	for (int32 Column = 0; Column < 3; ++Column)
	{
		const TOptional<EPersonalUIPressLook> Look = bForce ? TOptional<EPersonalUIPressLook>(Looks[Column]) : TOptional<EPersonalUIPressLook>();
		// Live, each column's two radios are one group.
		const TSharedRef<int32> Radio = MakeShared<int32>(1);
		for (int32 Row = 0; Row < UE_ARRAY_COUNT(RowNames); ++Row)
		{
			const FString Name = RowNames[Row];
			TSharedPtr<SWidget> Piece;
			if (Name == TEXT("gem_off") || Name == TEXT("gem_on"))
			{
				Piece = SNew(SPersonalUIGem).Symbol(TEXT("sort_by_item_type")).bToggle(true).bOn(Name == TEXT("gem_on")).ForceLook(Look);
			}
			else if (Name == TEXT("gem_sm_off"))
			{
				Piece = SNew(SPersonalUIGem).Symbol(TEXT("zoom_in")).bSmall(true).ForceLook(Look);
			}
			else if (Name == TEXT("drop") || Name == TEXT("drop_green"))
			{
				const bool bGreen = Name == TEXT("drop_green");
				Piece = SNew(SPersonalUISelect).bGreen(bGreen).WidthCss(190).ForceLook(Look)
					.Options(bGreen ? TArray<FString>{TEXT("Weenies"), TEXT("Landblocks"), TEXT("Quests")} : TArray<FString>{TEXT("Sort by Type"), TEXT("Sort by Name"), TEXT("Sort by Burden")});
			}
			else if (Name.StartsWith(TEXT("check_")) || Name.StartsWith(TEXT("toggle_")))
			{
				const bool bToggle = Name.StartsWith(TEXT("toggle_"));
				Piece = SNew(SPersonalUICheck).Kind(bToggle ? EPersonalUICheckKind::Toggle : EPersonalUICheckKind::Checkbox)
					.Text(FText::FromString(bToggle ? TEXT("Auto Sort") : TEXT("Far Terrain"))).bChecked(Name.EndsWith(TEXT("_on"))).ForceLook(Look);
			}
			else if (Name.StartsWith(TEXT("radio_")))
			{
				const int32 Index = Name == TEXT("radio_on") ? 1 : 0;
				TAttribute<bool> Checked = bForce ? TAttribute<bool>(Index == 1)
					: TAttribute<bool>::CreateLambda([Radio, Index] { return *Radio == Index; });
				Piece = SNew(SPersonalUICheck).Kind(EPersonalUICheckKind::Radio).Text(FText::FromString(TEXT("Life"))).bChecked(Checked).ForceLook(Look)
					.OnChanged(FOnPersonalUIBool::CreateLambda([Radio, Index](bool bOn) { if (bOn) { *Radio = Index; } }));
			}
			else if (Name == TEXT("slider"))
			{
				Piece = SNew(SPersonalUISlider).WidthCss(170).MinValue(0.f).MaxValue(100.f).Value(40.f).ForceLook(Look);
			}
			else if (Name == TEXT("tab"))
			{
				// One page tab, not selected, on a 170 css px strip with 6 above it and 20 before it.
				Piece = SNew(SPersonalUITabs).Tabs({TEXT("Skills")}).Selected(INDEX_NONE).WidthCss(170).TopCss(6).LeftCss(20).ForceLook(Look);
			}
			else if (Name == TEXT("row"))
			{
				// One row in its list box.
				Piece = SNew(SPersonalUIScrollBox).WidthCss(200).HeightCss(32)
					[
						SNew(SPersonalUIList).Items({{TEXT("Caustic Boon"), TEXT("VII")}}).ForceLook(Look)
					];
			}
			else if (Name == TEXT("slot"))
			{
				Piece = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).ForceLook(Look);
			}
			else if (Name == TEXT("menu_row") || Name == TEXT("menu_green_row"))
			{
				FPersonalUIMenuItem Item;
				Item.Text = TEXT("Protect Items");
				Piece = SNew(SPersonalUIMenu).bGreen(Name == TEXT("menu_green_row")).Items({Item}).MinWidthCss(170).ForceLook(Look);
			}
			if (!Piece)
			{
				continue;
			}
			Canvas->Add(Piece.ToSharedRef(), FVector2D((MarginCss + ColumnCss * (Column + 0.5f)) * K, (MarginCss + RowCss * (Row + 0.5f)) * K));
			if (OutPieces)
			{
				OutPieces->Add({Name + TEXT(".") + ColumnNames[Column], Piece});
			}
		}
	}
	return Canvas;
}
}

namespace PersonalUIControlsTest
{
TSharedRef<SWidget> MakeWindow(FSimpleDelegate OnClose)
{
	// The board with space-6 around it instead of the palette's 48 css px, so it fits the screen at 140%.
	constexpr float Margin = 24.f;
	return SNew(SPersonalUIWindow)
		.Title(FText::FromString(TEXT("Controls")))
		.bClose(true)
		.InsideWidthPx(PersonalUIControlBoard::SizePx(Margin).X)
		.OnClose(OnClose)
		[
			PersonalUIControlBoard::Make(Margin, false)
		];
}
}
