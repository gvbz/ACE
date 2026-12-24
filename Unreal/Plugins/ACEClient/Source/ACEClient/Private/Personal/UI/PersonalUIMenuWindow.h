#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
class SPersonalUITabs;
class SPersonalUIWindowButton;

/**
 * New interface, stage D1: the inside of a main menu window (in its frame window, SPersonalUIFrameWindow, full frame, no title
 * bar). The section row (.ac-tabs--sections) with Close at its right end, the page tab row (.ac-tabs--sub) for a section
 * with pages, then the page (.ac-panel__body), whose clouding and fade the window draws under it.
 * It has no Pin (gvbz, 2026-12-22): the rows always show. The state is in PersonalUIMenu.
 */
class SPersonalUIMenuWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIMenuWindow)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(FString, Id)
		/** Tests: labels for every tab instead of the real ones (HHHH, to measure the capitals). */
		SLATE_ARGUMENT(FString, TestLabel)
	SLATE_END_ARGS()

	virtual ~SPersonalUIMenuWindow() override;
	void Construct(const FArguments& InArgs);

	/** Follows the window's section and page (called by PersonalUIMenu after a change). */
	void Refresh();

	const FString& GetId() const { return Id; }
	TSharedPtr<SPersonalUITabs> GetSectionTabs() const { return SectionTabs; }
	/** Null for Backpack. */
	TSharedPtr<SPersonalUITabs> GetPageTabs() const { return PageTabs; }
	TSharedPtr<SWidget> GetSectionRow() const { return SectionRow; }
	TSharedPtr<SWidget> GetPageRow() const { return PageRowBox; }
	TSharedPtr<SWidget> GetPage() const { return Page; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	/** The tab rows' band share: Main Window Opacity (settings fixes). */
	static float BandAlpha();

private:
	void Build();
	void BuildPageRow();
	TArray<FString> Labels(TConstArrayView<const TCHAR*> Names) const;

	FString Id;
	FString TestLabel;
	FDelegateHandle ScaleChanged;
	int32 Step = 100;
	int32 BuiltSection = INDEX_NONE;
	int32 BuiltPageSection = INDEX_NONE;
	int32 BuiltPage = INDEX_NONE;
	TSharedPtr<SPersonalUITabs> SectionTabs;
	TSharedPtr<SPersonalUITabs> PageTabs;
	TSharedPtr<SWidget> SectionRow;
	TSharedPtr<SBox> PageRowBox;
	TSharedPtr<SBox> PageBox;
	TSharedPtr<SWidget> Page;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
};
