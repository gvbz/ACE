#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUIPxCanvas;
class SPersonalUIQuestsRow;
class SPersonalUIScrollBox;
class SPersonalUISelect;
class SPersonalUITextInput;

/**
 * New interface, map build 2 (2026-12-04): the Atlas page of the World section, as AtlasPage_Window.png. One row at the top (Search
 * by Name, the type list, Import Atlas...), the count, the table of every place (Name, Type, Location), and the destination under
 * it. A click on a row makes the place the destination and centers the Map page's view on it; the Map page is not opened.
 *
 * The table holds 5,066 places and more. Rows are made only for what shows: a few more than fit in the box, moved to the places
 * that scrolled into view and given their texts then. While the page is still nothing is made and nothing is looked up: a frame
 * compares the scroll offset, the atlas's and the destination's serials.
 */
class SPersonalUIAtlasPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIAtlasPage) {}
		SLATE_ARGUMENT(FString, WindowId)
	SLATE_END_ARGS()

	static constexpr float RowCss = 29.f;
	static constexpr float TableTopCss = 84.f;
	/** The table's bottom: 40 css px above the content area's bottom line (the Destination line is under it). */
	static constexpr float TableBottomRoomCss = 40.f;

	void Construct(const FArguments& InArgs);

	// --- What is shown (also for the tests) -------------------------------------------------------------------------------------------
	/** The places that pass the search and the type, as indices into PersonalUIAtlas::Places(). */
	const TArray<int32>& GetFiltered() const { return Filtered; }
	FString CountText() const { return CountTextValue.ToString(); }
	FString DestinationName() const { return DestinationNameValue.ToString(); }
	FString DestinationCoordinates() const { return DestinationCoordinatesValue.ToString(); }
	/** The row widgets (as many as can show, and two more) and the first place they show. */
	const TArray<TSharedPtr<SPersonalUIQuestsRow>>& GetRows() const { return Rows; }
	int32 FirstShown() const { return First; }
	/** A row's three texts; Slot counts from the first row widget. */
	FString CellText(int32 Slot, int32 Column) const;
	/** The chosen row as a place of the filtered list; INDEX_NONE when the destination is not among them. */
	int32 SelectedFiltered() const { return Selected; }
	TSharedPtr<SPersonalUITextInput> GetSearch() const { return Search; }
	TSharedPtr<SPersonalUISelect> GetTypes() const { return Types; }
	TSharedPtr<SPersonalUIButton> GetImport() const { return Import; }
	TSharedPtr<SPersonalUIScrollBox> GetTable() const { return Table; }
	const TArray<FString>& TypeOptions() const { return TypeNames; }
	/** How often row widgets were made, and how often they were given new places (tests, the cost). */
	int32 RowsMade() const { return RowsMadeCount; }
	int32 RowUpdates() const { return RowUpdateCount; }

	// --- What the controls do ------------------------------------------------------------------------------------------------------
	void SetSearch(const FString& Text);
	/** 0: All Types; else the type at that place of TypeOptions. */
	void SetType(int32 Option);
	/** A click on a place of the filtered list. */
	void ClickPlace(int32 FilteredIndex);
	void PressImport();
	/** Scrolls so that a place of the filtered list is the first row. */
	void ScrollToPlace(int32 FilteredIndex);
	/** The page's frame work (Tick calls it; tests too). */
	void Refresh();
	/** The console's where verb. */
	TSharedPtr<SWidget> Piece(const FString& What, int32 N) const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	void BuildTypes();
	void BuildHead();
	void Filter();
	void PlaceRows(bool bForce);
	void UpdateDestination();
	FIntRect RectCss(float X, float Y, float W, float H) const;

	FString WindowId;
	int32 Step = 100;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUITextInput> Search;
	TSharedPtr<SPersonalUISelect> Types;
	TSharedPtr<SPersonalUIButton> Import;
	TSharedPtr<SPersonalUIScrollBox> Table;
	TSharedPtr<SPersonalUIPxCanvas> Content;
	TSharedPtr<SWidget> Ground;
	TSharedPtr<SWidget> Head;
	TArray<TSharedPtr<SWidget>> HeadTexts;
	TArray<TSharedPtr<SPersonalUIQuestsRow>> Rows;
	/** The texts of each row widget: name, type, location. */
	TArray<TStaticArray<FText, 3>> Cells;
	FIntRect TableRect;
	int32 ContentW = 0;
	bool bBar = false;
	bool bHeadRows = false;

	FString SearchText;
	FString TypeFilter;
	TArray<FString> TypeNames;
	int32 TypeOption = 0;
	TArray<int32> Filtered;
	int32 First = -1;
	int32 Selected = INDEX_NONE;
	int32 AtlasSeen = -1;
	int32 TypesOfAtlas = -1;
	int32 DestinationSeen = -1;
	float OffsetSeen = -1.f;
	FText CountTextValue;
	FText DestinationNameValue;
	FText DestinationCoordinatesValue;
	int32 RowsMadeCount = 0;
	int32 RowUpdateCount = 0;
};
