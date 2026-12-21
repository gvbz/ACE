#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUICornerCheck.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Layout/WidgetPath.h"
#include "Dat/ACEDatTextLayout.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInputBindings.h"
#include "ACEKeyboardRouter.h"
#include "ACEOlthoi.h"
#include "ACEOpcodes.h"
#include "ACERuntimeOptions.h"
#include "ACESession.h"
#include "Protocol/ACEBinaryReader.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACERetailTextBlock.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatEntry.h"
#include "Personal/UI/PersonalUIChatFeed.h"
#include "Personal/UI/PersonalUIChatScroll.h"
#include "Personal/UI/PersonalUIChatTarget.h"
#include "Personal/UI/PersonalUIChatWidgets.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

#include "Tests/Personal/PersonalUIChatTestSetup.h"

// ---------------------------------------------------------------------------------------------------------------------------
// The feed's and the scroll's rules, with no window

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatRulesTest, "ACE.Personal.UI.Chat.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	using PersonalUIChatFeed::FChange;
	// The feed: the store's lines above the last serial taken; the lines older than the first stored one dropped.
	PersonalUIChatFeed::FFeed Feed;
	TArray<FACEChatDisplayLine> Store = {StoreLine(1), StoreLine(2), StoreLine(3)};
	TestFalse(TEXT("nothing read yet: not current"), Feed.IsCurrent(3));
	FChange C = Feed.Take(3, Store);
	TestTrue(TEXT("the first read takes every stored line"), C.Added == 3 && C.Dropped == 0 && Feed.Lines.Num() == 3);
	TestTrue(TEXT("the same revision is current"), Feed.IsCurrent(3));
	Store.Add(StoreLine(4));
	C = Feed.Take(4, Store);
	TestTrue(TEXT("a new line: one added, by its serial"), C.Added == 1 && C.Dropped == 0 && Feed.Lines.Last().Serial == 4);
	// The cap: the store dropped its two oldest and got two new ones.
	Store.RemoveAt(0, 2);
	Store.Add(StoreLine(5));
	Store.Add(StoreLine(6));
	C = Feed.Take(6, Store);
	TestTrue(TEXT("at the cap: the lines older than the first stored serial are dropped, the new ones added"), C.Dropped == 2 && C.Added == 2 && !C.bCleared
		&& Feed.Lines.Num() == 4 && Feed.Lines[0].Serial == 3 && Feed.Lines.Last().Serial == 6);
	// A revision for another window: nothing for this one.
	C = Feed.Take(7, Store);
	TestTrue(TEXT("another window's line: no change here"), !C.Any() && Feed.Lines.Num() == 4);
	// @clear: the store empty.
	Store.Reset();
	C = Feed.Take(8, Store);
	TestTrue(TEXT("an empty store empties the own log"), C.bCleared && C.Dropped == 4 && Feed.Lines.Num() == 0);
	// A clear with a line right after it (one read sees both).
	Store = {StoreLine(9), StoreLine(10), StoreLine(11)};
	Feed.Take(11, Store);
	Store = {StoreLine(12)};
	C = Feed.Take(13, Store);
	TestTrue(TEXT("a clear and a new line in one read: the old lines go, the new one stays"), C.bCleared && C.Dropped == 3 && C.Added == 1 && Feed.Lines.Num() == 1 && Feed.Lines[0].Serial == 12);
	Feed.Reset();
	TestTrue(TEXT("forgotten: the next read fills from the store"), !Feed.IsCurrent(13) && Feed.Take(13, Store).Added == 1);

	// The scroll rules.
	FPersonalUIChatScroll S;
	S.SetView(100);
	for (int32 I = 0; I < 3; ++I)
	{
		S.Add(20);
	}
	TestTrue(TEXT("a log that fits: at the bottom, nothing to scroll"), S.bStick && !S.IsNeeded() && S.OffsetPx == 0.f && !S.bUnread);
	for (int32 I = 0; I < 7; ++I)
	{
		S.Add(20);
	}
	TestTrue(TEXT("at the bottom it stays at the bottom while lines arrive"), S.bStick && S.IsNeeded() && S.OffsetPx == 100.f && !S.bUnread);
	S.ScrollBy(-PersonalUIChatWidgets::WheelPx);
	TestTrue(TEXT("one wheel notch up: 28 px, off the bottom"), !S.bStick && S.OffsetPx == 72.f);
	S.Add(20);
	TestTrue(TEXT("a line arriving off the bottom: the offset stays, the unread mark is set"), S.OffsetPx == 72.f && S.bUnread && S.ContentPx == 220);
	S.DropFirst(2);
	TestTrue(TEXT("the two oldest rows dropped: the offset goes up by their height (the same lines stay in view)"), S.OffsetPx == 32.f && S.ContentPx == 180);
	// Wrapped again at another width: the row at the view's top stays there.
	TArray<int32> Taller;
	Taller.Init(40, S.Heights.Num());
	S.SetHeights(Taller);
	TestTrue(TEXT("rows wrapped again: the row at the view's top stays at the top"), S.OffsetPx == 52.f && !S.bStick);
	S.ScrollBy(100000.f);
	TestTrue(TEXT("scrolled to the end: at the bottom again, the unread mark gone"), S.bStick && !S.bUnread && S.OffsetPx == float(S.MaxOffset()));
	S.ScrollBy(-56.f);
	S.Add(40);
	TestTrue(TEXT("unread again off the bottom"), S.bUnread);
	S.ToEnd();
	TestTrue(TEXT("the jump button: to the end"), S.bStick && !S.bUnread && S.OffsetPx == float(S.MaxOffset()));
	S.Clear();
	TestTrue(TEXT("cleared: empty and at the bottom"), S.Heights.Num() == 0 && S.ContentPx == 0 && S.bStick && S.OffsetPx == 0.f);

	// The expand rule (his ToggleMainChatExpanded): half the screen more; the top half grows down, else up; kept on screen.
	TestEqual(TEXT("a window at the screen's foot grows up by half the screen"), Chat::ExpandedPlace(700, 200, 900, 100), FIntPoint(250, 650));
	TestEqual(TEXT("a window in the top half grows down"), Chat::ExpandedPlace(100, 200, 900, 100), FIntPoint(100, 650));
	TestEqual(TEXT("a window in the top half that reaches the foot grows up, kept on screen"), Chat::ExpandedPlace(300, 600, 900, 100), FIntPoint(0, 900));
	TestEqual(TEXT("a window that would leave the screen is cut at the foot"), Chat::ExpandedPlace(400, 300, 900, 100), FIntPoint(400, 500));

	// The destination list's order: his 14 rows, two columns of seven filled row by row.
	const TCHAR* Left[7] = {TEXT("Squelch (ignore) Selected"), TEXT("Tell to Selected"), TEXT("Chat to All"), TEXT("Tell to Fellows"), TEXT("Tell to General Chat"),
		TEXT("Tell to LFG Chat"), TEXT("Tell to Society Chat")};
	const TCHAR* Right[7] = {TEXT("Tell to Monarch"), TEXT("Tell to Patron"), TEXT("Tell to Vassals"), TEXT("Tell to Allegiance"), TEXT("Tell to Trade Chat"),
		TEXT("Tell to Roleplay Chat"), TEXT("Tell to Olthoi Chat")};
	bool bOrder = true;
	for (int32 R = 0; R < 7; ++R)
	{
		bOrder &= FString(PersonalUIChatTarget::CaptionOf(2 * R)) == Left[R] && FString(PersonalUIChatTarget::CaptionOf(2 * R + 1)) == Right[R];
	}
	TestTrue(TEXT("the list's captions in two columns of seven, in his order"), bOrder);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The layout at the five steps

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatLayoutTest, "ACE.Personal.UI.Chat.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatLayoutTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	using PersonalUIChatWidgets::FLayoutPx;
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	FPersonalUIStyle::SetDataDirForTests(FString());
	TArray<FString> Summary;
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const int32 F = PersonalUIChatWidgets::FramePx(Step), G = Css(2.f, Step);
		const int32 RowH = PersonalUISizes::Px(PersonalUISizes::ESize::ControlHeight, Step);
		const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
		const int32 TargetW = SPersonalUIChatTarget::WidthPx(TEXT("Chat"), Step);
		const int32 SendW = SPersonalUIButton::WidthPx(FText::FromString(TEXT("Send")), false);
		const FIntPoint Size(Css(600.f, Step), Css(240.f, Step));
		const FLayoutPx L = PersonalUIChatWidgets::Layout(Step, Size, TargetW, SendW, false);
		TestEqual(At + TEXT(": the frame is the thin line and the dark edge, 1 css px each"), F, 2 * Css(1.f, Step));
		TestEqual(At + TEXT(": the input row's pieces are 32 css px high"), RowH, Css(32.f, Step));
		TestTrue(At + TEXT(": Chat, the input and Send are the row's height, on one line"), L.Target.Height() == RowH && L.Input.Height() == RowH && L.Send.Height() == RowH
			&& L.Target.Min.Y == L.Input.Min.Y && L.Input.Min.Y == L.Send.Min.Y);
		TestTrue(At + TEXT(": 2 css px between the three and to the frame"), L.Target.Min.X == F + G && L.Input.Min.X == L.Target.Max.X + G && L.Send.Min.X == L.Input.Max.X + G
			&& L.Send.Max.X == Size.X - F - G && L.Send.Max.Y == Size.Y - F - G);
		TestTrue(At + TEXT(": the input fills the row between Chat and Send"), L.Input.Width() == Size.X - 2 * F - 4 * G - TargetW - SendW);
		TestTrue(At + TEXT(": the log is above the row, 2 css px over it"), L.Log.Min == FIntPoint(F, F) && L.Log.Max == FIntPoint(Size.X - F, L.Input.Min.Y - G));
		TestTrue(At + TEXT(": the window button is 24 css px, at the log's top right"), Button == Css(24.f, Step) && L.Expand.Size() == FIntPoint(Button, Button)
			&& L.Expand.Max.X == L.Log.Max.X - G && L.Expand.Min.Y == L.Log.Min.Y + G);
		TestTrue(At + TEXT(": the jump button at the log's bottom right"), L.Jump.Size() == FIntPoint(Button, Button) && L.Jump.Max == FIntPoint(L.Log.Max.X - G, L.Log.Max.Y - G));
		TestTrue(At + TEXT(": without a scrollbar no part of it has a place and the rows use the log's width"), L.Bar.Area() == 0 && L.BarLine.Area() == 0
			&& L.Text.Min.X == L.Log.Min.X + Css(4.f, Step) && L.Text.Max.X == L.Log.Max.X - Css(4.f, Step));
		const FLayoutPx B = PersonalUIChatWidgets::Layout(Step, Size, TargetW, SendW, true);
		const int32 Thick = SPersonalUIScrollbar::ThicknessPx();
		TestTrue(At + TEXT(": the scrollbar at the log's right over its whole height, the thin line beside it"), B.Bar.Width() == Thick && B.Bar.Max.X == B.Log.Max.X
			&& B.Bar.Min.Y == B.Log.Min.Y && B.Bar.Max.Y == B.Log.Max.Y && B.BarLine.Max.X == B.Bar.Min.X && B.BarLine.Width() == FMath::Max(1, Css(1.f, Step)));
		TestTrue(At + TEXT(": with the scrollbar the rows end before it and the buttons are left of it"), B.Text.Max.X == B.BarLine.Min.X - Css(4.f, Step)
			&& B.Expand.Max.X == B.BarLine.Min.X - G && B.Jump.Max.X == B.BarLine.Min.X - G);
		// The smallest window with the longest caption.
		const FIntPoint Min(Css(PersonalUIChatWidgets::MinInsideWCss, Step) + 2 * F, Css(PersonalUIChatWidgets::MinInsideHCss, Step) + 2 * F);
		const FLayoutPx S = PersonalUIChatWidgets::Layout(Step, Min, SPersonalUIChatTarget::WidthPx(TEXT("Co-Vassals"), Step), SendW, true);
		TestTrue(At + FString::Printf(TEXT(": the smallest window keeps an input (%d px) and a log (%d px high)"), S.Input.Width(), S.Text.Height()),
			S.Input.Width() >= Css(24.f, Step) && S.Text.Height() >= Css(48.f, Step) && S.Text.Width() > 0);
		// The Chat box: its caption, 8 css px, the arrow; 10 css px at both ends.
		const FIntPoint Arrow = SPersonalUIChatTarget::ArrowPx(Step);
		TestTrue(At + TEXT(": the arrow's point is one pixel (an odd height)"), Arrow.Y == 2 * Arrow.X - 1 && Arrow.X == FMath::Max(3, Css(6.f, Step)));
		Summary.Add(FString::Printf(TEXT("%d%%: frame %d, row %d, Chat %d, Send %d, button %d, bar %d; smallest %d x %d"), Step, F, RowH, TargetW, SendW, Button, Thick, Min.X, Min.Y));
	}
	AddInfo(FString::Join(Summary, TEXT(" | ")));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Lines to the own log: by serial, the cap, @clear, the fill on opening, nothing made on a frame without a change, sharp rows

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatFeedTest, "ACE.Personal.UI.Chat.Feed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatFeedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatFeed"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const int32 Cap = FPersonalNewInterface::ChatLineCap();
	TestEqual(TEXT("his cap is 120 lines a window"), Cap, 120);
	// Lines stored before the own window exists: it fills from the store when it opens.
	W.Line(TEXT("Welcome to Asheron's Call"), ACEChatMessageType::Broadcast);
	W.Line(TEXT("You have entered the General channel."));
	const int32 Before = W.Store().Num();
	TestTrue(TEXT("his store has the early lines"), Before >= 2);
	W.Show(100, FIntPoint(1200, 800), FIntRect(20, 500, 640, 760));
	TestTrue(TEXT("the own window shows"), Chat::IsShown());
	FChatScene Scene(DeskRoot(), FIntPoint(1200, 800), false);
	Scene.Paint();
	TestTrue(TEXT("on opening the log is filled from the store, row for row by serial"), RowsMatchStore(W));
	TestEqual(TEXT("the first place and size come from his main chat window's rectangle"), PersonalUIWindows::Desk().Rect(Chat::WindowId), FIntRect(20, 500, 640, 760));
	// New lines: one row each, by serial; a line for another window only changes the revision.
	W.Line(TEXT("A system line"));
	W.Line(TEXT("Hello there"), ACEChatMessageType::Speech, TEXT("A Friend"));
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("new lines become rows in order, by serial"), RowsMatchStore(W) && Chat::Rows().Num() == Before + 2);
	TestEqual(TEXT("a line with a sender keeps its click sender"), Chat::Feed().Lines.Last().Sender, FString(TEXT("A Friend")));
	TestTrue(TEXT("his line's color is the row's"), Chat::Rows().Last().Block->GetColorAndOpacity().GetSpecifiedColor() == W.Store().Last().Color);
	// Sharp rows: one font pixel is one screen pixel, the wrap width is the rows' place in pixels.
	const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout();
	bool bSharp = true;
	for (const Chat::FRow& Row : Chat::Rows())
	{
		bSharp &= FMath::IsNearlyEqual(Row.Block->GetBitmapScale().X, 1.0, 1.e-6) && FMath::IsNearlyEqual(Row.Block->GetNativeWidth(), float(L.Text.Width())) && Row.Block->IsSelectable();
	}
	TestTrue(TEXT("100%: every row at bitmap scale 1 and wrapped at the rows' width"), bSharp);
	TestTrue(TEXT("the rows have heights from his line layout"), Chat::Scroll().Heights.Num() == Chat::Rows().Num() && Chat::Scroll().ContentPx > 0);
	// Nothing on a frame without a change: no read, no row, no wrap, no places worked out.
	PersonalUIChatFeed::ResetCountsForTests();
	const int32 Made = Chat::RowsMadeForTests(), Reflows = Chat::ReflowsForTests(), Layouts = Chat::LayoutsForTests();
	const int32 Lookups = FPersonalUIStyle::LookupsForTests();
	for (int32 Frame = 0; Frame < 20; ++Frame)
	{
		Chat::SyncForTests();
	}
	TestTrue(TEXT("20 idle ticks: the revision asked 20 times, nothing read"), PersonalUIChatFeed::AsksForTests() == 20 && PersonalUIChatFeed::ReadsForTests() == 0);
	TestTrue(TEXT("20 idle ticks: no row made, no wrap, no layout, no texture looked up"), Chat::RowsMadeForTests() == Made && Chat::ReflowsForTests() == Reflows
		&& Chat::LayoutsForTests() == Layouts && FPersonalUIStyle::LookupsForTests() == Lookups);
	for (int32 Frame = 0; Frame < 10; ++Frame)
	{
		Chat::SyncForTests();
		Scene.Paint();
	}
	TestTrue(TEXT("10 idle frames painted: no row made, no wrap, no layout"), Chat::RowsMadeForTests() == Made && Chat::ReflowsForTests() == Reflows && Chat::LayoutsForTests() == Layouts);
	// A line for window 1 only (a type the main window's filter leaves out is not at hand: the revision alone is bumped by a floaty line).
	// The cap of 120: the oldest rows go, the rows are never more than his cap.
	for (int32 I = 0; I < Cap + 15; ++I)
	{
		W.Line(FString::Printf(TEXT("Filler line %d with enough words to wrap in a narrow window and take a second line of the log"), I));
		if (I % 40 == 0)
		{
			Chat::SyncForTests();
		}
	}
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("at the cap: 120 rows, the same serials as his store"), W.Store().Num() == Cap && Chat::Rows().Num() == Cap && RowsMatchStore(W));
	TestEqual(TEXT("one row made per line, none twice"), Chat::RowsMadeForTests() - Made, Cap + 15);
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
	TestTrue(TEXT("the log widget holds the 120 rows"), Body && Body->GetLog() && Body->GetLog()->NumRows() == Cap);
	// The rows are wrapped again when the width changes, not otherwise.
	const int32 ReflowsAtCap = Chat::ReflowsForTests();
	Scene.Paint();
	TestEqual(TEXT("the same width: no wrap"), Chat::ReflowsForTests(), ReflowsAtCap);
	const int32 ContentWide = Chat::Scroll().ContentPx;
	{
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		FPersonalUIWindowSaved Saved = *Desk.FindSaved(Chat::WindowId);
		Saved.InsideCss.X = 300.0;
		Desk.SetSaved(Chat::WindowId, &Saved);
	}
	Scene.Paint();
	TestTrue(TEXT("a narrower window: the rows wrapped again, once"), Chat::ReflowsForTests() == ReflowsAtCap + 1 && Chat::Scroll().ContentPx > ContentWide);
	Scene.Paint();
	TestEqual(TEXT("and not again while the width stays"), Chat::ReflowsForTests(), ReflowsAtCap + 1);
	// The chat font: another size wraps the rows again and changes their height.
	const float OldSize = ACERuntimeOptions::Get(TEXT("ChatFontSize"));
	const int32 ContentBefore = Chat::Scroll().ContentPx;
	ACERuntimeOptions::Set(TEXT("ChatFontSize"), OldSize >= 3.5f ? 0.f : 4.f);
	Scene.Paint();
	TestTrue(TEXT("another Chat Font Size: the rows wrapped again, their heights changed"), Chat::ReflowsForTests() == ReflowsAtCap + 2 && Chat::Scroll().ContentPx != ContentBefore);
	ACERuntimeOptions::Set(TEXT("ChatFontSize"), OldSize);
	Scene.Paint();
	// @clear through the own input: his store is emptied, and the own log with it.
	Chat::SetInputText(TEXT("@clear"));
	TestTrue(TEXT("@clear is taken by his send"), Chat::SendFromInput(TEXT("test")));
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("@clear: the own log is his store again (emptied)"), W.Store().Num() <= 1 && RowsMatchStore(W));
	TestTrue(TEXT("a cleared log is at the bottom with no unread mark"), Chat::Scroll().bStick && !Chat::Scroll().bUnread);
	// Off and on again: the log is forgotten and filled from the store.
	W.Line(TEXT("Before the switch"));
	Chat::SyncForTests();
	FPersonalNewInterface::SetActive(false);
	Chat::Tick(0.f);
	TestTrue(TEXT("the new interface off: no rows are kept"), Chat::Rows().Num() == 0 && Chat::Feed().Lines.Num() == 0);
	W.Line(TEXT("While it was off"));
	FPersonalNewInterface::SetActive(true);
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("on again: filled from the store, the line that came while off included"), RowsMatchStore(W) && Chat::Feed().Lines.Last().Text == TEXT("While it was off"));
	// The steps: at every step the rows are one font pixel to one screen pixel.
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		W.Show(Step, FIntPoint(1600, 1000), FIntRect(20, 400, 20 + Css(620.f, Step), 400 + Css(260.f, Step)));
		Scene.Paint();
		bool bOne = Chat::Rows().Num() > 0;
		for (const Chat::FRow& Row : Chat::Rows())
		{
			bOne &= FMath::IsNearlyEqual(Row.Block->GetBitmapScale().X * Step / 100.0, 1.0, 1.e-5) && FMath::IsNearlyEqual(Row.Block->GetNativeWidth(), float(Chat::LastLayout().Text.Width()));
		}
		TestTrue(FString::Printf(TEXT("%d%%: the rows' bitmap scale times the step is 1 (one font pixel is one screen pixel)"), Step), bOne);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Scrolling in the window: the position kept, the wheel, the scrollbar only when needed, the jump button

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatScrollTest, "ACE.Personal.UI.Chat.Scroll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatScrollTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatScroll"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const FIntRect Win(40, 400, 700, 660);
	W.Show(100, FIntPoint(1200, 800), Win);
	FChatScene Scene(DeskRoot(), FIntPoint(1200, 800), false);
	W.Line(TEXT("One line"));
	W.Line(TEXT("Two lines"));
	Chat::SyncForTests();
	Scene.Paint();
	FPersonalUIChatScroll& S = Chat::Scroll();
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
	if (!TestTrue(TEXT("the window's body"), Body.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("a log that fits: no scrollbar has a place, the bar is not drawn"), !S.IsNeeded() && Chat::LastLayout().Bar.Area() == 0 && !Body->GetBar()->IsDrawn());
	const int32 WideText = Chat::LastLayout().Text.Width();
	TestEqual(TEXT("the jump button is not shown"), Body->GetJump()->GetVisibility(), EVisibility::Collapsed);
	for (int32 I = 0; I < 60; ++I)
	{
		W.Line(FString::Printf(TEXT("Line %d"), I));
	}
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("more lines than fit: the chain scrollbar has its place and is drawn"), S.IsNeeded() && Chat::LastLayout().Bar.Area() > 0 && Body->GetBar()->IsDrawn() && Body->GetBar()->IsChain());
	TestTrue(TEXT("with the scrollbar the rows are narrower"), Chat::LastLayout().Text.Width() < WideText);
	TestTrue(TEXT("at the bottom while lines arrive"), S.bStick && S.OffsetPx == float(S.MaxOffset()));
	// The wheel over the log: 28 px a notch; over the log's empty part too.
	const FIntPoint OverLog = Win.Min + Middle(Chat::LastLayout().Text);
	const float AtEnd = S.OffsetPx;
	TestTrue(TEXT("the wheel over the log is taken by the log"), Scene.Wheel(OverLog, 1.f));
	TestTrue(TEXT("one notch up moves 28 px"), FMath::IsNearlyEqual(S.OffsetPx, AtEnd - 28.f) && !S.bStick);
	Scene.Wheel(OverLog, 2.f);
	TestTrue(TEXT("two more notches: 56 px"), FMath::IsNearlyEqual(S.OffsetPx, AtEnd - 84.f));
	// The reading position is kept while lines arrive, and the unread mark shows the jump button.
	const float Reading = S.OffsetPx;
	W.Line(TEXT("Arrived while reading"));
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("a line arriving off the bottom leaves the reading position"), FMath::IsNearlyEqual(S.OffsetPx, Reading) && !S.bStick && S.bUnread);
	TestEqual(TEXT("the jump button shows"), Body->GetJump()->GetVisibility(), EVisibility::Visible);
	// At the cap the oldest rows are dropped: the same line stays at the view's top.
	auto TopSerial = [&]
	{
		int32 Top = 0;
		for (int32 I = 0; I < S.Heights.Num(); ++I)
		{
			if (Top + S.Heights[I] > S.OffsetPx)
			{
				return Chat::Rows()[I].Serial;
			}
			Top += S.Heights[I];
		}
		return uint64(0);
	};
	const uint64 TopBefore = TopSerial();
	for (int32 I = 0; I < 70; ++I)
	{
		W.Line(FString::Printf(TEXT("Past the cap %d"), I));
	}
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("rows were dropped at the cap"), Chat::Rows().Num() == FPersonalNewInterface::ChatLineCap() && Chat::Rows()[0].Serial > 1);
	TestEqual(TEXT("the reading position is kept when old rows are dropped (the same line at the view's top)"), TopSerial(), TopBefore);
	// A click on the jump button goes to the end.
	const TSharedPtr<SWidget> Took = Scene.Click(Win.Min + Middle(Chat::LastLayout().Jump));
	TestTrue(TEXT("the jump button takes the click"), Took == Body->GetJump());
	TestTrue(TEXT("and the log is at the end, the mark gone, the button hidden"), S.bStick && !S.bUnread && S.OffsetPx == float(S.MaxOffset())
		&& Body->GetJump()->GetVisibility() == EVisibility::Collapsed);
	// The scrollbar reports to the same state.
	Body->GetBar()->ScrollTo(0.f);
	TestTrue(TEXT("the scrollbar scrolls the log"), S.OffsetPx == 0.f && !S.bStick);
	Body->GetBar()->ScrollTo(float(S.MaxOffset()));
	TestTrue(TEXT("at its end the log sticks to the bottom again"), S.bStick);
	// The presses: a row keeps its press (selection), the log's empty part and the frame go to the window, the world gets none.
	W.Show(100, FIntPoint(1200, 800), Win);
	Chat::SetInputText(TEXT("@clear"));
	Chat::SendFromInput(TEXT("test"));
	W.Line(TEXT("Only line"));
	Chat::SyncForTests();
	Scene.Paint();
	const FIntRect Text = Chat::LastLayout().Text;
	const TSharedPtr<SWidget> OnRow = Scene.Press(Win.Min + Text.Min + FIntPoint(6, 4));
	Scene.Release(Win.Min + Text.Min + FIntPoint(6, 4));
	TestTrue(TEXT("a press on a row is the row's (his selectable text)"), OnRow.IsValid() && OnRow->GetTypeAsString().Contains(TEXT("RetailTextBlock")));
	// With Quick-show held the window is moved from anywhere in it (fixes A; the MoveSize test has the whole rule): the log's empty part
	// and a row both go to the window's frame.
	PersonalUIWindows::SetQuickShowForTests(true);
	PersonalUIWindows::UpdateOptions();
	const TSharedPtr<SWidget> OnEmpty = Scene.Press(Win.Min + FIntPoint(Text.Min.X + 6, Text.Max.Y - 6));
	Scene.Release(Win.Min + FIntPoint(Text.Min.X + 6, Text.Max.Y - 6));
	TestTrue(TEXT("with Quick-show held, a press on the log's empty part goes to the window's frame (it moves the window)"), OnEmpty.IsValid()
		&& OnEmpty->GetType() == FName(TEXT("SPersonalUIFrameWindow")));
	const TSharedPtr<SWidget> OnRowHeld = Scene.Press(Win.Min + Text.Min + FIntPoint(3 * PersonalUIWindows::Desk().KeyBandPx(), 4 + PersonalUIWindows::Desk().KeyBandPx()));
	Scene.Release(Win.Min + Text.Min + FIntPoint(3 * PersonalUIWindows::Desk().KeyBandPx(), 4 + PersonalUIWindows::Desk().KeyBandPx()));
	TestTrue(TEXT("and a press on the log's text goes to the window's frame too (the text takes no mouse then)"), OnRowHeld.IsValid()
		&& OnRowHeld->GetType() == FName(TEXT("SPersonalUIFrameWindow")));
	PersonalUIWindows::SetQuickShowForTests(false);
	PersonalUIWindows::UpdateOptions();
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The input: a send and a command (the game action as sent), history, a bare /r moved over, stay in chat, the sender click

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatSendTest, "ACE.Personal.UI.Chat.Send",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatSendTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatSend"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	W.Show(100, FIntPoint(1200, 800), FIntRect(40, 400, 700, 660));
	FChatScene Scene(DeskRoot(), FIntPoint(1200, 800), true);
	Scene.Paint();
	FSlateApplication& Slate = FSlateApplication::Get();
	auto Key = [&](FKey K)
	{
		Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
		Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
	};
	auto Type = [&](const FString& Text)
	{
		for (const TCHAR C : Text)
		{
			Slate.ProcessKeyCharEvent(FCharacterEvent(C, FModifierKeysState(), 0, false));
		}
	};
	UPersonalChatEntry* Entry = Chat::Input();
	if (!TestNotNull(TEXT("the own input"), Entry))
	{
		return false;
	}
	TestTrue(TEXT("the own input is a subclass of his chat entry"), Entry->IsA(UACEChatEntry::StaticClass()));
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
	// Typed text and Enter: his Talk action with the text; the input cleared; the keyboard back to the game (stay in chat off).
	Chat::FocusInput(TEXT("test"));
	TestTrue(TEXT("the input takes the keyboard"), Chat::IsInputFocused());
	Type(TEXT("hello there"));
	TestEqual(TEXT("typing lands in the own input"), Chat::InputText(), FString(TEXT("hello there")));
	Key(EKeys::Enter);
	{
		const TArray<TPair<uint32, TArray<uint8>>> Talk = W.SentOf(ACEGameAction::Talk);
		if (TestEqual(TEXT("Enter sends one Talk action"), Talk.Num(), 1))
		{
			FACEBinaryReader R(Talk[0].Value);
			TestEqual(TEXT("the Talk action carries the typed text"), R.ReadString16L(), FString(TEXT("hello there")));
		}
	}
	TestEqual(TEXT("the input is cleared after the send"), Chat::InputText(), FString());
	TestFalse(TEXT("stay in chat off: the keyboard leaves the input"), Chat::IsInputFocused());
	TestEqual(TEXT("his own hidden entry is left empty"), FPersonalNewInterface::ChatInputForTests(W.Binder), FString());
	Chat::SyncForTests();
	TestTrue(TEXT("his local line of the send reaches the own log"), Chat::Feed().Lines.ContainsByPredicate([](const PersonalUIChatFeed::FLine& L) { return L.Text.Contains(TEXT("hello there")); }));
	// A command through the own input: his dispatcher sends the tell.
	W.Sent.Reset();
	Chat::FocusInput(TEXT("test"));
	Type(TEXT("@tell Old Friend, how are you"));
	Key(EKeys::Enter);
	{
		const TArray<TPair<uint32, TArray<uint8>>> Tell = W.SentOf(ACEGameAction::Tell);
		if (TestEqual(TEXT("@tell sends one Tell action"), Tell.Num(), 1))
		{
			FACEBinaryReader R(Tell[0].Value);
			TestEqual(TEXT("the Tell action carries the message"), R.ReadString16L(), FString(TEXT("how are you")));
			TestEqual(TEXT("and the recipient"), R.ReadString16L(), FString(TEXT("Old Friend")));
		}
		TestEqual(TEXT("a tell is not also said aloud"), W.SentOf(ACEGameAction::Talk).Num(), 0);
	}
	// The Send button: the same path.
	W.Sent.Reset();
	Chat::SetInputText(TEXT("by the button"));
	Scene.Paint();
	if (TestTrue(TEXT("the Send button"), Body && Body->GetSend()))
	{
		Body->GetSend()->Click();
	}
	TestTrue(TEXT("Send sends the input's text"), W.SentOf(ACEGameAction::Talk).Num() == 1 && Chat::InputText().IsEmpty());
	// A blank Enter sends nothing.
	W.Sent.Reset();
	Chat::FocusInput(TEXT("test"));
	Type(TEXT("   "));
	Key(EKeys::Enter);
	TestTrue(TEXT("a blank Enter sends nothing and leaves the input"), W.Sent.Num() == 0 && !Chat::IsInputFocused());
	// History: his, in the own input (Up the lines sent, Down past the newest clears).
	Chat::FocusInput(TEXT("test"));
	Key(EKeys::Up);
	TestEqual(TEXT("Up recalls the last line sent"), Chat::InputText(), FString(TEXT("by the button")));
	Key(EKeys::Up);
	TestEqual(TEXT("Up again: the line before"), Chat::InputText(), FString(TEXT("@tell Old Friend, how are you")));
	Key(EKeys::Up);
	TestEqual(TEXT("and the first"), Chat::InputText(), FString(TEXT("hello there")));
	Key(EKeys::Down);
	Key(EKeys::Down);
	Key(EKeys::Down);
	TestEqual(TEXT("Down past the newest clears"), Chat::InputText(), FString());
	// The reply expansion while typing, as his entry.
	FPersonalNewInterface::SetLastTellSenderForTests(*W.Session, 0x50000002, TEXT("Old Friend"));
	Type(TEXT("/r "));
	TestEqual(TEXT("/r and a space expand while typing"), Chat::InputText(), FString(TEXT("@tell Old Friend, ")));
	Chat::SetInputText(FString());
	// A bare /r and Enter: nothing is sent; his prefill is moved from his entry into the own input, which keeps the keyboard.
	W.Sent.Reset();
	Type(TEXT("/r"));
	Key(EKeys::Enter);
	TestEqual(TEXT("a bare /r sends nothing"), W.Sent.Num(), 0);
	TestEqual(TEXT("the prefill is in the own input"), Chat::InputText(), FString(TEXT("@tell Old Friend, ")));
	TestEqual(TEXT("and no longer in his hidden entry"), FPersonalNewInterface::ChatInputForTests(W.Binder), FString());
	TestTrue(TEXT("the own input keeps the keyboard for the reply"), Chat::IsInputFocused());
	Type(TEXT("fine"));
	TestEqual(TEXT("typing goes on after the prefill"), Chat::InputText(), FString(TEXT("@tell Old Friend, fine")));
	Key(EKeys::Enter);
	TestEqual(TEXT("the reply is sent as a tell"), W.SentOf(ACEGameAction::Tell).Num(), 1);
	// Stay in chat on: after a send the input keeps the keyboard.
	FPersonalNewInterface::SetCharacterOptions1ForTests(*W.Session, 0x00000800u);
	Chat::FocusInput(TEXT("test"));
	Type(TEXT("staying"));
	Key(EKeys::Enter);
	TestTrue(TEXT("stay in chat on: the input is cleared and keeps the keyboard"), Chat::InputText().IsEmpty() && Chat::IsInputFocused());
	Type(TEXT("x"));
	TestEqual(TEXT("and typing goes on"), Chat::InputText(), FString(TEXT("x")));
	FPersonalNewInterface::SetCharacterOptions1ForTests(*W.Session, 0);
	Chat::SetInputText(FString());
	Chat::LeaveInput(TEXT("test"));
	// A click on a sender: @tell Name, in the own input, which gets the keyboard. Fixes A: only a click on the sender's name itself.
	W.Sent.Reset();
	W.Line(TEXT("Hello"), ACEChatMessageType::Speech, TEXT("A Friend"));
	Chat::SyncForTests();
	Scene.Paint();
	const Chat::FRow& Row = Chat::Rows().Last();
	TestTrue(TEXT("the sender's row has his click bound"), Row.Block.IsValid() && Row.Block->OnTextClicked.IsBound());
	TestEqual(TEXT("the line as his routing writes it"), Chat::Feed().Lines.Last().Text, FString(TEXT("A Friend says, \"Hello\"")));
	TestEqual(TEXT("the name's extent on the line"), Chat::SenderExtent(Chat::Feed().Lines.Last().Text, TEXT("A Friend")), FIntPoint(0, 8));
	TestEqual(TEXT("the name's extent after a channel and a timestamp"), Chat::SenderExtent(TEXT("12:01:09 [General] A Friend says, \"A Friend?\""), TEXT("A Friend")), FIntPoint(19, 27));
	TestEqual(TEXT("a name that is not in the text: no extent"), Chat::SenderExtent(TEXT("Someone says, \"Hello\""), TEXT("A Friend")), FIntPoint(0, 0));
	{
		const FGeometry RowG = Row.Slate->GetPaintSpaceGeometry();
		const FIntPoint RowAt(FMath::RoundToInt(RowG.GetAbsolutePosition().X), FMath::RoundToInt(RowG.GetAbsolutePosition().Y));
		const FIntPoint RowSize(FMath::RoundToInt(RowG.GetAbsoluteSize().X), FMath::RoundToInt(RowG.GetAbsoluteSize().Y));
		// A left press through Slate's path (the log's preview keeps its place, his row takes it), then his row's click (his release with
		// no drag; the test's scene holds no mouse capture, so his click is called as his release would).
		auto ClickRowAt = [&](FIntPoint P)
		{
			const TSharedPtr<SWidget> Took = Scene.Press(P);
			const int32 Char = Chat::PressCharForTests();
			if (Took == Row.Slate)
			{
				Row.Block->OnTextClicked.ExecuteIfBound();
			}
			return Took == Row.Slate ? Char : -2;
		};
		// Far to the right of the name on its line (gvbz's check C4): the row takes the press, no tell.
		TestEqual(TEXT("a press far right of the text is on no character"), ClickRowAt(RowAt + FIntPoint(RowSize.X - 4, 3)), int32(INDEX_NONE));
		TestEqual(TEXT("a click far to the right of the name on its line starts no tell"), Chat::InputText(), FString());
		// On the message's text, past the name: no tell.
		int32 OnMessage = INDEX_NONE;
		for (int32 X = 3; X < RowSize.X && OnMessage == INDEX_NONE; X += 4)
		{
			Scene.Press(RowAt + FIntPoint(X, 3));
			if (Chat::PressCharForTests() >= 8)
			{
				OnMessage = X;
			}
		}
		TestTrue(TEXT("a place on the line past the name"), OnMessage != INDEX_NONE);
		TestTrue(TEXT("a press there is on a character after the name"), ClickRowAt(RowAt + FIntPoint(OnMessage, 3)) >= 8);
		TestEqual(TEXT("a click on the line's text past the name starts no tell"), Chat::InputText(), FString());
		TestFalse(TEXT("and the input does not get the keyboard"), Chat::IsInputFocused());
		// His click with no press before it (nothing kept): no tell.
		Row.Block->OnTextClicked.ExecuteIfBound();
		TestEqual(TEXT("a click with no press kept starts no tell"), Chat::InputText(), FString());
		// On the name itself: the tell.
		TestEqual(TEXT("a press at the line's start is on the name's first character"), ClickRowAt(RowAt + FIntPoint(3, 3)), 0);
	}
	TestEqual(TEXT("a click on a sender puts the tell in the own input"), Chat::InputText(), FString(TEXT("@tell A Friend, ")));
	TestTrue(TEXT("and the input has the keyboard"), Chat::IsInputFocused());
	Type(TEXT("hi"));
	TestEqual(TEXT("typing goes on after the recipient"), Chat::InputText(), FString(TEXT("@tell A Friend, hi")));
	TestEqual(TEXT("a click on a sender sends nothing"), W.Sent.Num(), 0);
	// A row without a sender has no click.
	W.Line(TEXT("No sender here"));
	Chat::SyncForTests();
	TestFalse(TEXT("a line without a sender has no click"), Chat::Rows().Last().Block->OnTextClicked.IsBound());
	// The selection peers and copy-all are the own rows.
	const TArray<UACERetailTextBlock*> Peers = Chat::Rows().Last().Block->GetSelectionPeers();
	TestTrue(TEXT("the selection runs over the own rows"), Peers.Num() == Chat::Rows().Num() && Peers.Last() == Chat::Rows().Last().Block.Get());
	TestTrue(TEXT("Copy chat window gives the own log's lines"), Chat::Rows().Last().Block->GetCopyAllText().EndsWith(TEXT("No sender here"))
		&& Chat::Rows().Last().Block->GetCopyAllText().Contains(TEXT("\r\n")));
	TestTrue(TEXT("a line without coordinates has no link (map build 2: coordinates in a line are links)"), Chat::Rows().Last().Block->TextLinks.Num() == 0);
	// Send Tell from the Friends page goes to the own input while the own window shows.
	Chat::SetInputText(FString());
	Chat::LeaveInput(TEXT("test"));
	TestTrue(TEXT("Send Tell is taken"), FPersonalNewInterface::StartTell(W.Binder, TEXT("@tell Bob, ")));
	TestTrue(TEXT("Send Tell fills the own input and gives it the keyboard"), Chat::InputText() == TEXT("@tell Bob, ") && Chat::IsInputFocused()
		&& FPersonalNewInterface::ChatInputForTests(W.Binder).IsEmpty());
	// A press on the input's box gives it the keyboard; a press outside the window takes it away.
	Chat::LeaveInput(TEXT("test"));
	Scene.Paint();
	if (Body && Body->GetInputBox())
	{
		const FGeometry G = Body->GetInputBox()->GetPaintSpaceGeometry();
		const FVector2D At = G.GetAbsolutePosition() + FVector2D(4.0, 4.0);
		Body->GetInputBox()->OnMouseButtonDown(G, FPointerEvent(0, At, At, {EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
	}
	TestTrue(TEXT("a press on the input's box gives it the keyboard"), Chat::IsInputFocused());
	PersonalUIControls::HandlePressAt(FVector2D(1100.0, 60.0));
	TestFalse(TEXT("a press outside the window takes the keyboard from the input"), Chat::IsInputFocused());
	TestEqual(TEXT("the draft stays"), Chat::InputText(), FString(TEXT("@tell Bob, ")));
	// Fixes A: Escape in the input leaves it and keeps what was typed, as the other own inputs; nothing is sent.
	W.Sent.Reset();
	Chat::SetInputText(FString());
	Chat::FocusInput(TEXT("test"));
	Type(TEXT("a draft"));
	TestTrue(TEXT("typing with the keyboard in the input"), Chat::IsInputFocused() && Chat::InputText() == TEXT("a draft"));
	Key(EKeys::Escape);
	TestFalse(TEXT("Escape leaves the input"), Chat::IsInputFocused());
	TestEqual(TEXT("Escape keeps what was typed"), Chat::InputText(), FString(TEXT("a draft")));
	TestEqual(TEXT("Escape sends nothing"), W.Sent.Num(), 0);
	Key(EKeys::Escape);
	TestEqual(TEXT("a second Escape, the keyboard elsewhere, leaves the draft alone"), Chat::InputText(), FString(TEXT("a draft")));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The focus keys: real Slate key events, the order against his keyboard router, the / landing in the input

namespace PersonalUIChatTests
{
	class FProbe final : public IInputProcessor
	{
	public:
		TArray<FKey> Keys;
		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			Keys.Add(Event.GetKey());
			return false;
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("PersonalUIChatTestsProbe"); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatKeysTest, "ACE.Personal.UI.Chat.Keys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatKeys"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	W.Show(100, FIntPoint(1200, 800), FIntRect(40, 400, 700, 660));
	FChatScene Scene(DeskRoot(), FIntPoint(1200, 800), true);
	Scene.Paint();
	FSlateApplication& Slate = FSlateApplication::Get();
	auto Down = [&](FKey K) { return Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0)); };
	auto Up = [&](FKey K) { Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0)); };
	auto Char = [&](TCHAR C) { Slate.ProcessKeyCharEvent(FCharacterEvent(C, FModifierKeysState(), 0, false)); };
	auto Type = [&](const FString& Text)
	{
		for (const TCHAR C : Text)
		{
			Char(C);
		}
	};
	const FKey ChatAction = ACEInputBindings::Action(TEXT("Chat")), ToggleAction = ACEInputBindings::Action(TEXT("ToggleChat"));
	TestTrue(TEXT("his keys (v168): Enter begins chat, / does not, Tab toggles the chat entry"), ACEInputBindings::Matches(ChatAction, FInputChord(EKeys::Enter))
		&& !ACEInputBindings::Matches(ChatAction, FInputChord(EKeys::Slash)) && ACEInputBindings::Matches(ToggleAction, FInputChord(EKeys::Tab)));
	// The own pre-processor is the new interface's subsystem's, registered with the game instance.
	UPersonalNewInterfaceSubsystem* Subsystem = W.GI->GetSubsystem<UPersonalNewInterfaceSubsystem>();
	const TSharedPtr<IInputProcessor> Own = Subsystem ? Subsystem->GetInputProcessor() : nullptr;
	if (!TestTrue(TEXT("the new interface's key pre-processor"), Own.IsValid()))
	{
		return false;
	}
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	TestFalse(TEXT("no text has the keyboard"), ACEInputBindings::IsTextEntryFocused());
	// Enter: the own input gets the keyboard; the key goes no further (his entry is not focused, nothing is sent).
	TestTrue(TEXT("Enter is taken before any widget or the game sees it"), Down(EKeys::Enter));
	Up(EKeys::Enter);
	TestTrue(TEXT("Enter (Begin chat) gives the keyboard to the own input"), Chat::IsInputFocused());
	TestFalse(TEXT("his hidden entries do not have it"), W.Binder->IsChatTextEntryFocused());
	TestEqual(TEXT("the Enter that began the chat sends nothing"), W.Sent.Num(), 0);
	Type(TEXT("hello"));
	TestEqual(TEXT("typing goes to the own input"), Chat::InputText(), FString(TEXT("hello")));
	// Toggle Chat Entry in the input: back to the game, the draft kept; again: back in, the caret where it was.
	Down(EKeys::Tab);
	Up(EKeys::Tab);
	TestFalse(TEXT("Toggle Chat Entry in the input gives the keyboard back to the game"), Chat::IsInputFocused());
	TestEqual(TEXT("the draft is kept"), Chat::InputText(), FString(TEXT("hello")));
	TestTrue(TEXT("Toggle Chat Entry outside the input is taken by the pre-processor"), Down(EKeys::Tab));
	Up(EKeys::Tab);
	TestTrue(TEXT("and gives the keyboard to the own input"), Chat::IsInputFocused());
	Type(TEXT(" again"));
	TestEqual(TEXT("typing goes on at the draft's end"), Chat::InputText(), FString(TEXT("hello again")));
	Chat::SetInputText(FString());
	Chat::LeaveInput(TEXT("test"));
	// Enter (Begin chat) again, then a command typed in the input.
	TestTrue(TEXT("Enter is taken as Begin chat"), Down(EKeys::Enter));
	Up(EKeys::Enter);
	TestTrue(TEXT("Enter gives the keyboard to the own input"), Chat::IsInputFocused());
	Type(TEXT("/"));
	TestEqual(TEXT("a / typed lands in it"), Chat::InputText(), FString(TEXT("/")));
	// With the keyboard in the input the pre-processor lets Enter through: it sends.
	Type(TEXT("e waves"));
	Down(EKeys::Enter);
	Up(EKeys::Enter);
	TestTrue(TEXT("Enter in the input sends (the emote command is his)"), Chat::InputText().IsEmpty() && !Chat::IsInputFocused());
	// While a key is being bound the chords are left alone.
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	ACEInputBindings::BeginEdit();
	TestFalse(TEXT("while keys are being bound Enter is not taken"), Down(EKeys::Enter));
	Up(EKeys::Enter);
	TestFalse(TEXT("and the input does not get the keyboard"), Chat::IsInputFocused());
	ACEInputBindings::Cancel();
	// With the new interface off the pre-processor takes nothing: the key goes to his paths as before.
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("the new interface off: Enter is not taken"), Down(EKeys::Enter));
	Up(EKeys::Enter);
	TestFalse(TEXT("and the own input stays without the keyboard"), Chat::IsInputFocused());
	FPersonalNewInterface::SetActive(true);

	// The order against his keyboard router. He registers at index 0 of Slate's Game bucket (ACEKeyboardRouter.cpp); the own
	// pre-processor is added at that bucket's end. So he sees a key first: a numpad Enter is taken by him and sent again as its own
	// key, which the own pre-processor then sees as that key, not as Enter.
	const TSharedPtr<FACEKeyboardRouter> Router = FACEKeyboardRouter::Create(nullptr, [] { return true; });
	const int32 OwnIndex = Slate.FindInputPreProcessor(Own, EInputPreProcessorType::Game);
	TestTrue(TEXT("the own pre-processor is in Slate's Game bucket"), OwnIndex != INDEX_NONE);
	if (Router.IsValid())
	{
		TestTrue(FString::Printf(TEXT("his router, registered at index 0, is before the own pre-processor (index %d)"), OwnIndex), OwnIndex >= 1);
	}
	else
	{
		AddInfo(TEXT("His keyboard router is not made in this run (offscreen rendering has no Windows message handler): the order is shown with a pre-processor registered as he registers his."));
	}
	// A pre-processor registered as he registers his (index 0) sees Enter before the own one takes it.
	const TSharedPtr<FProbe> ProbeObject = MakeShared<FProbe>();
	const TSharedPtr<IInputProcessor> Probe = ProbeObject;
	const int32 AtFront = 0;
	Slate.RegisterInputPreProcessor(Probe, AtFront);
	const int32 ProbeIndex = Slate.FindInputPreProcessor(Probe, EInputPreProcessorType::Game);
	const int32 OwnAfter = Slate.FindInputPreProcessor(Own, EInputPreProcessorType::Game);
	TestTrue(FString::Printf(TEXT("a pre-processor registered at index 0 (%d) is before the own one (%d)"), ProbeIndex, OwnAfter), ProbeIndex == 0 && OwnAfter > ProbeIndex);
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	TestTrue(TEXT("Enter with his router and the probe registered is still taken"), Down(EKeys::Enter));
	Up(EKeys::Enter);
	TestTrue(TEXT("the pre-processor at index 0 saw Enter first, then the own one gave the keyboard to the input"), ProbeObject->Keys.Contains(EKeys::Enter) && Chat::IsInputFocused());
	Chat::LeaveInput(TEXT("test"));
	// The key his router hands on for a numpad Enter is its own key: Begin chat only if it is bound to it.
	const FKey Numpad = ACEInputBindings::NumpadEnterKey();
	const bool bNumpadBound = ACEInputBindings::Matches(ChatAction, FInputChord(Numpad));
	const bool bTaken = Down(Numpad);
	Up(Numpad);
	TestEqual(TEXT("the numpad Enter his router hands on begins chat only when Begin chat is bound to it"), Chat::IsInputFocused(), bNumpadBound);
	AddInfo(FString::Printf(TEXT("Own pre-processor index %d of the Game bucket%s; numpad Enter %s to Begin chat, %s."), OwnIndex,
		Router.IsValid() ? TEXT(" with his router at 0") : TEXT(""), bNumpadBound ? TEXT("bound") : TEXT("not bound"), bTaken ? TEXT("taken") : TEXT("not taken")));
	Slate.UnregisterInputPreProcessor(Probe);
	Chat::LeaveInput(TEXT("test"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Fix round B: selecting log text with the mouse, in one row and across rows

namespace PersonalUIChatTests
{
	/** A point (window pixels) on character Index of a one-line row, a quarter into the character, at half the line's height. */
	bool PointOnCharacter(const Chat::FRow& Row, int32 Index, FIntPoint& Out)
	{
		const UACERetailTextBlock* Block = Row.Block.Get();
		const FACEDatFont* Font = Block ? Block->GetBitmapFont() : nullptr;
		if (!Font || !Row.Slate)
		{
			return false;
		}
		const FString Text = Block->GetText().ToString();
		const FVector2D Scale = Block->GetBitmapScale();
		double X = 0.0;
		for (int32 I = 0; I < Index && I < Text.Len(); ++I)
		{
			X += double(ACEDatText::Advance(*Font, uint16(Text[I]))) * Scale.X;
		}
		X += 0.25 * double(ACEDatText::Advance(*Font, uint16(Text[FMath::Min(Index, Text.Len() - 1)]))) * Scale.X;
		const FVector2D At = FVector2D(Row.Slate->GetPaintSpaceGeometry().LocalToAbsolute(FVector2D(X, 0.5 * double(Font->MaxCharHeight) * Scale.Y)));
		Out = FIntPoint(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y));
		return true;
	}

	/**
	 * False while another program holds the Windows clipboard, for a tenth of a second at least; Error is what Windows says then. The
	 * engine's own clipboard calls give up at once and only log it.
	 */
	bool CanOpenClipboard(uint32& Error)
	{
#if PLATFORM_WINDOWS
		for (int32 Try = 0; Try < 20; ++Try)
		{
			if (Try)
			{
				FPlatformProcess::Sleep(.005f);
			}
			if (::OpenClipboard(nullptr))
			{
				::CloseClipboard();
				return true;
			}
			Error = FPlatformMisc::GetLastError();
		}
		return false;
#else
		return true;
#endif
	}

	/** Set when the clipboard could not be opened in a test: Windows' error. */
	uint32 ClipboardHeld = 0;

	/**
	 * A drag with the left button from one point to another over his rows, then his Ctrl+C: what the clipboard holds. His row takes the
	 * mouse (the capture his press asks for is given to it, as Slate does with its reply). Nothing copied is tried again a few times;
	 * when the clipboard cannot be opened, ClipboardHeld is set.
	 */
	FString DragAndCopy(FChatScene& Scene, FIntPoint From, FIntPoint To)
	{
		const TSharedPtr<SWidget> Row = Scene.Press(From);
		if (!Row.IsValid() || !Scene.Handler.IsSet() || !Row->GetTypeAsString().Contains(TEXT("RetailTextBlock")))
		{
			Scene.Release(From);
			return TEXT("<the press was not a row's>");
		}
		const FWidgetAndPointer Handler = Scene.Handler.GetValue();
		const TSharedPtr<FSlateUser> User = FSlateApplication::Get().GetCursorUser();
		const FWidgetPath Path(Scene.Grid.GetBubblePath(FVector2D(From) + FVector2D(0.5, 0.5), 0.f, false));
		if (!User.IsValid() || !User->SetPointerCaptor(FSlateApplication::CursorPointerIndex, Row.ToSharedRef(), Path))
		{
			Scene.Release(From);
			return TEXT("<the row did not get the mouse>");
		}
		// In two moves, as a hand does.
		Row->OnMouseMove(Handler.Geometry, FChatScene::Event((From + To) / 2, EKeys::LeftMouseButton, true));
		Row->OnMouseMove(Handler.Geometry, FChatScene::Event(To, EKeys::LeftMouseButton, true));
		Row->OnMouseButtonUp(Handler.Geometry, FChatScene::Event(To, EKeys::LeftMouseButton, false));
		Scene.Handler.Reset();
		User->ReleaseCapture(FSlateApplication::CursorPointerIndex);
		const FString Nothing(TEXT("<nothing copied>"));
		FString Copied;
		for (int32 Try = 0; Try < 5; ++Try)
		{
			if (!CanOpenClipboard(ClipboardHeld))
			{
				return TEXT("<the clipboard is held>");
			}
			ClipboardHeld = 0;
			FPlatformApplicationMisc::ClipboardCopy(*Nothing);
			Row->OnKeyDown(Handler.Geometry, FKeyEvent(EKeys::C, FModifierKeysState(false, false, true, false, false, false, false, false, false), 0, false, 0, 0));
			Copied.Reset();
			FPlatformApplicationMisc::ClipboardPaste(Copied);
			if (!Copied.IsEmpty() && Copied != Nothing)
			{
				break;
			}
		}
		return Copied;
	}
}

// OneRow: a drag inside the last row selects exactly the characters between the two points. AcrossRows: after the log was scrolled up
// and back, a drag from the third row from the bottom into the row below it selects the parts of those two rows; with the paint of
// every row off (the log before fix round B) it selects from an old row on. At 100% and at 140%. Then the paint's cost with 120 rows.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatSelectTest, "ACE.Personal.UI.Chat.Select",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatSelectTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatSelect"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	// Another program can hold the clipboard: then there is nothing to compare, and the test is skipped. A wrong copy still fails.
	auto Skipped = [this]()
	{
		if (ClipboardHeld == 0)
		{
			return false;
		}
		const FString Text = FString::Printf(TEXT("ACE.Personal.UI.Chat.Select skipped: another program holds the Windows clipboard (OpenClipboard error %u)"), ClipboardHeld);
		AddInfo(Text);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Text);
		return true;
	};
	ClipboardHeld = 0;
	if (!CanOpenClipboard(ClipboardHeld) && Skipped())
	{
		return true;
	}
	ClipboardHeld = 0;
	FString ClipboardBefore;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardBefore);
	ON_SCOPE_EXIT
	{
		SPersonalUIChatLog::SetPaintAllRowsForTests(true);
		FPlatformApplicationMisc::ClipboardCopy(*ClipboardBefore);
	};
	const FIntPoint Screen(1600, 1000);
	auto Fill = [&W](int32 Lines)
	{
		Chat::SetInputText(TEXT("@clear"));
		Chat::SendFromInput(TEXT("test"));
		for (int32 I = 0; I < Lines; ++I)
		{
			// One line each; every character from the fourth on is a wide one (the points land on them).
			W.Line(FString::Printf(TEXT("%02d WMWMWMWMWMWMWMWMWMWMWMWM"), I % 100));
		}
		Chat::SyncForTests();
	};
	// 120 is the largest step (it was 140).
	for (const int32 Step : {100, 120})
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		const FIntRect Win(40, 400, 700, 660);
		// What a drag across rows copies after the log was scrolled up and back.
		auto AcrossRows = [&](bool bPaintAll, FString& OutExpected) -> FString
		{
			SPersonalUIChatLog::SetPaintAllRowsForTests(bPaintAll);
			W.Show(Step, Screen, Win);
			FChatScene Scene(DeskRoot(), Screen, false);
			Fill(40);
			Scene.Paint();
			FPersonalUIChatScroll& S = Chat::Scroll();
			const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
			if (!Body.IsValid() || Chat::Rows().Num() != 40)
			{
				return TEXT("<no log>");
			}
			const FIntPoint OverLog = Win.Min + Middle(Chat::LastLayout().Text);
			for (int32 Notch = 0; Notch < 10; ++Notch)
			{
				Scene.Wheel(OverLog, 1.f);
			}
			Scene.Paint();
			Body->GetBar()->ScrollTo(float(S.MaxOffset()));
			Scene.Paint();
			const TArray<Chat::FRow>& Rows = Chat::Rows();
			const Chat::FRow& From = Rows[Rows.Num() - 3];
			const Chat::FRow& To = Rows[Rows.Num() - 2];
			FIntPoint A, B;
			if (!PointOnCharacter(From, 3, A) || !PointOnCharacter(To, 6, B))
			{
				return TEXT("<no font>");
			}
			OutExpected = From.Block->GetText().ToString().Mid(3) + TEXT("\r\n") + To.Block->GetText().ToString().Left(6);
			return DragAndCopy(Scene, A, B);
		};
		// The font the rows are drawn with (none without the DAT fonts' pictures: the points cannot be found).
		{
			W.Show(Step, Screen, Win);
			FChatScene Scene(DeskRoot(), Screen, false);
			Fill(40);
			Scene.Paint();
			FIntPoint A, B;
			const TArray<Chat::FRow>& Rows = Chat::Rows();
			if (Rows.Num() != 40 || !PointOnCharacter(Rows.Last(), 5, A) || !PointOnCharacter(Rows.Last(), 15, B))
			{
				AddInfo(At + TEXT("the rows have no bitmap font here: the selection is tested in the -RenderOffscreen group."));
				continue;
			}
			// OneRow.
			const FString Line = Rows.Last().Block->GetText().ToString();
			const FString Copied = DragAndCopy(Scene, A, B);
			if (Skipped()) return true;
			TestEqual(At + TEXT("OneRow: a drag from character 5 to character 15 of the last row copies those 10 characters"), Copied, Line.Mid(5, 10));
		}
		FString Expected, ExpectedOff;
		const FString Off = AcrossRows(false, ExpectedOff);
		if (Skipped()) return true;
		const FString On = AcrossRows(true, Expected);
		if (Skipped()) return true;
		const int32 OffRows = 1 + Off.Len() - Off.Replace(TEXT("\n"), TEXT("")).Len();
		AddInfo(FString::Printf(TEXT("%sAcrossRows with the paint of every row off (the log before the fix): %d rows copied, %s"), *At, OffRows,
			Off == ExpectedOff ? TEXT("right") : TEXT("wrong (the fault)")));
		TestEqual(At + TEXT("AcrossRows: after scrolling up and back, a drag into the row below copies the parts of the two rows"), On, Expected);
	}

	// The paint with 120 rows: a frame with no change paints the rows in view only; a frame with a change paints every row.
	SPersonalUIChatLog::SetPaintAllRowsForTests(true);
	const FIntRect Win(40, 400, 700, 660);
	W.Show(100, Screen, Win);
	FChatScene Scene(DeskRoot(), Screen, false);
	Fill(120);
	Scene.Paint();
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
	const TSharedPtr<SPersonalUIChatLog> LogWidget = Body ? Body->GetLog() : nullptr;
	if (!TestTrue(TEXT("the log with 120 rows"), LogWidget.IsValid() && LogWidget->NumRows() == 120))
	{
		return false;
	}
	FPersonalUIChatScroll& S = Chat::Scroll();
	const int32 Before = LogWidget->AllRowsPaintsForTests();
	Scene.Paint();
	Scene.Paint();
	TestEqual(TEXT("frames with no change: no paint of every row"), LogWidget->AllRowsPaintsForTests(), Before);
	S.ScrollBy(-28.f);
	Scene.Paint();
	TestEqual(TEXT("a frame with a change (the wheel): one paint of every row, the next frame none"), LogWidget->AllRowsPaintsForTests(), Before + 1);
	TestTrue(FString::Printf(TEXT("it painted the rows outside the view too (%d of 120)"), LogWidget->LastOutsideRowsForTests()), LogWidget->LastOutsideRowsForTests() >= 90);
	// Every row's stored place is current: row I's top is the sum of the heights above it less the offset.
	{
		const FGeometry LogGeometry = LogWidget->GetCachedGeometry();
		int32 Y = -FMath::RoundToInt(S.OffsetPx), Wrong = 0;
		for (int32 I = 0; I < Chat::Rows().Num(); ++I)
		{
			const double Top = Chat::Rows()[I].Slate->GetCachedGeometry().GetAbsolutePosition().Y - LogGeometry.GetAbsolutePosition().Y;
			Wrong += FMath::IsNearlyEqual(Top, double(Y), 0.01) ? 0 : 1;
			Y += S.Heights[I];
		}
		TestEqual(TEXT("after it, every row's stored place is its place in the log now"), Wrong, 0);
	}
	// The cost: whole-window paints with no change against paints with the offset moved by one notch each time.
	auto OnePaint = [&Scene]
	{
		++GFrameCounter;
		Scene.Window->SlatePrepass(1.f);
		const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(Scene.Size), FSlateLayoutTransform());
		Scene.Grid.SetHittestArea(FVector2D::ZeroVector, FVector2D(Scene.Size));
		Scene.Grid.Clear();
		FSlateWindowElementList Elements(Scene.Window);
		const FPaintArgs Args(nullptr, Scene.Grid, FVector2D::ZeroVector, FApp::GetCurrentTime(), 0.f);
		Scene.Window->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
	};
	constexpr int32 Runs = 200;
	double Still = 0.0, Changed = 0.0;
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		double T = FPlatformTime::Seconds();
		for (int32 I = 0; I < Runs; ++I)
		{
			OnePaint();
		}
		const double StillNow = (FPlatformTime::Seconds() - T) / Runs;
		const int32 PaintsBefore = LogWidget->AllRowsPaintsForTests();
		T = FPlatformTime::Seconds();
		for (int32 I = 0; I < Runs; ++I)
		{
			S.ScrollBy((I & 1) ? 28.f : -28.f);
			OnePaint();
		}
		const double ChangedNow = (FPlatformTime::Seconds() - T) / Runs;
		TestEqual(TEXT("every frame with a change painted every row"), LogWidget->AllRowsPaintsForTests() - PaintsBefore, Runs);
		Still = Pass == 0 ? StillNow : FMath::Min(Still, StillNow);
		Changed = Pass == 0 ? ChangedNow : FMath::Min(Changed, ChangedNow);
	}
	AddInfo(FString::Printf(TEXT("120 rows, %d outside the view: a window paint with no change %.1f us, with a change (every row painted) %.1f us: the pass costs %.1f us in a frame with a change, nothing in a frame without (best of 3 runs of %d paints)."),
		LogWidget->LastOutsideRowsForTests(), Still * 1.0e6, Changed * 1.0e6, (Changed - Still) * 1.0e6, Runs));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The Chat box and its list

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatTargetTest, "ACE.Personal.UI.Chat.Target",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatTargetTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	namespace Target = PersonalUIChatTarget;
	FChatWorld W(TEXT("PersonalUIChatTarget"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const FIntRect Win(40, 400, 700, 660);
	W.Show(100, FIntPoint(1200, 800), Win);
	FChatScene Scene(DeskRoot(), FIntPoint(1200, 800), false);
	Scene.Paint();
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
	if (!TestTrue(TEXT("the window's body"), Body.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("the Chat box's caption is the destination's short caption"), Chat::TargetCaption().ToString(), FString(TEXT("Chat")));
	TestEqual(TEXT("the caption's text is drawn from it"), Body->GetTarget()->GetCaption()->GetText().ToString(), FString(TEXT("Chat")));
	// A right click does nothing.
	const FIntPoint OnTarget = Win.Min + Middle(Chat::LastLayout().Target);
	Scene.Click(OnTarget, EKeys::RightMouseButton);
	TestFalse(TEXT("a right click on the Chat box opens nothing"), Target::IsOpen());
	// A left click opens the list.
	const TSharedPtr<SWidget> Took = Scene.Click(OnTarget);
	TestTrue(TEXT("the Chat box takes the left click"), Took == Body->GetTarget());
	TestTrue(TEXT("and the list is open"), Target::IsOpen());
	Scene.Paint();
	TArray<Target::FRow> Rows = Target::Rows();
	TestEqual(TEXT("14 rows"), Rows.Num(), 14);
	bool bCaptions = true, bOnlyChatChecked = true;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		bCaptions &= Rows[I].Caption == Target::CaptionOf(I) && Rows[I].Channel == Target::ChannelOf(I);
		bOnlyChatChecked &= Rows[I].bChecked == (Rows[I].Channel == 0);
	}
	TestTrue(TEXT("with nothing selected the captions are his plain ones"), bCaptions);
	TestTrue(TEXT("the destination in use (Chat to All) is the only checked row"), bOnlyChatChecked);
	TestTrue(TEXT("with nothing selected the squelch row and Tell to Selected are not available"), !Rows[0].bEnabled && !Rows[2].bEnabled);
	// Every other row by his Olthoi rule: Tell to Olthoi Chat is not available to this character, the rest are.
	const int32 Heritage = W.Client->GetPlayerVitals().HeritageGroup;
	bool bOthers = true;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		bOthers &= I == 0 || I == 2 || Rows[I].bEnabled == ACEOlthoi::CanUseChatDestination(Heritage, Rows[I].Channel);
	}
	TestTrue(TEXT("every other row is available as his Olthoi rule says"), bOthers);
	TestTrue(TEXT("Tell to Olthoi Chat is gray for a character that is not an Olthoi; Tell to General Chat is available"), !Rows[13].bEnabled && Rows[8].bEnabled);
	// The list's check boxes show it.
	const TSharedPtr<SPersonalUIPopupAnchor> Anchor = SPersonalUIChatWindow::FindIn(PersonalUIWindows::Find(Chat::WindowId)->GetContent())->GetAnchor();
	const TSharedPtr<SPersonalUIChatTargetList> List = StaticCastSharedPtr<SPersonalUIChatTargetList>(Anchor->GetPopup());
	if (TestTrue(TEXT("the list's widget"), List.IsValid()))
	{
		TestTrue(TEXT("the gray rows' check boxes are disabled, the checked row's is on"), !List->GetCheck(0)->IsEnabled() && !List->GetCheck(2)->IsEnabled()
			&& List->GetCheck(4)->IsEnabled() && List->GetCheck(4)->IsChecked() && !List->GetCheck(6)->IsChecked());
		// A gray row does nothing.
		List->GetCheck(0)->Click();
		TestTrue(TEXT("a click on a gray row does nothing; the list stays open"), Target::IsOpen() && FPersonalNewInterface::ChatChannel(W.Binder) == 0);
		// A click on a row: his SetChatSendChannel, and the list closes.
		List->GetCheck(6)->Click();
	}
	TestEqual(TEXT("a click on Tell to Fellows sets his send channel"), FPersonalNewInterface::ChatChannel(W.Binder), 1);
	TestEqual(TEXT("through his step"), Target::LastPickForTests(), FString(TEXT("channel 1")));
	TestFalse(TEXT("and the list is closed"), Target::IsOpen());
	Chat::SyncForTests();
	Scene.Paint();
	TestEqual(TEXT("the Chat box's caption follows"), Chat::TargetCaption().ToString(), FString(TEXT("Fell")));
	TestEqual(TEXT("the box is as wide as its caption asks"), Chat::LastLayout().Target.Width(), SPersonalUIChatTarget::WidthPx(TEXT("Fell"), 100));
	// A typed line now goes to the fellowship channel through his send (the destination is his).
	// A press on the Chat box while the list is open only closes it.
	Scene.Click(Win.Min + Middle(Chat::LastLayout().Target));
	TestTrue(TEXT("open again"), Target::IsOpen());
	Target::NotePress(FVector2D(Win.Min + Middle(Chat::LastLayout().Target)) + FVector2D(0.5, 0.5));
	Target::Close();
	Target::Clicked();
	TestFalse(TEXT("a click on the Chat box while the list is open closes it and does not open it again"), Target::IsOpen());
	// A press outside closes it (the anchor's rule).
	Target::Open();
	TestTrue(TEXT("open"), Target::IsOpen());
	PersonalUIControls::HandlePressAt(FVector2D(1100.0, 60.0));
	TestFalse(TEXT("a press outside closes the list"), Target::IsOpen());
	// A creature selected: his captions carry its name, both rows are available.
	FACEWorldObject Monster;
	Monster.Guid = 0x80001234;
	Monster.Name = TEXT("Drudge Ravener");
	Monster.ItemType = ACEItemType::Creature;
	FPersonalNewInterface::AddWorldObjectForTests(*W.Session, Monster);
	W.Client->SelectObject(Monster.Guid);
	Rows = Target::Rows();
	TestTrue(TEXT("with a creature selected his captions name it"), Rows[0].Caption == TEXT("Squelch (ignore) Drudge Ravener") && Rows[2].Caption == TEXT("Tell to Drudge Ravener"));
	TestTrue(TEXT("and both rows are available"), Rows[0].bEnabled && Rows[2].bEnabled && !Rows[0].bChecked);
	// The first row: his squelch call.
	W.Sent.Reset();
	Target::Open();
	TestTrue(TEXT("the squelch row acts"), Target::Pick(0, TEXT("test")));
	TestEqual(TEXT("through his squelch call for the selected creature"), Target::LastPickForTests(), FString(TEXT("squelch 1 Drudge Ravener")));
	TestTrue(TEXT("the send channel is left as it was and the list is closed"), FPersonalNewInterface::ChatChannel(W.Binder) == 1 && !Target::IsOpen());
	// Tell to Selected.
	TestTrue(TEXT("Tell to Selected acts"), Target::Pick(2, TEXT("test")));
	Chat::SyncForTests();
	TestTrue(TEXT("and is the destination: channel 12, caption Tell"), FPersonalNewInterface::ChatChannel(W.Binder) == 12 && Chat::TargetCaption().ToString() == TEXT("Tell"));
	Rows = Target::Rows();
	TestTrue(TEXT("its row is the checked one"), Rows[2].bChecked && !Rows[4].bChecked);
	// The list's size holds two columns of seven.
	const FIntPoint ListSize = SPersonalUIChatTargetList::SizePx(Rows, 100);
	const int32 RowH = FMath::Max(PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, 100), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, 100));
	TestTrue(FString::Printf(TEXT("the list is %d x %d px at 100%%: seven rows 22 apart, 10 from the edge"), ListSize.X, ListSize.Y), ListSize.X > 300 && ListSize.Y == 2 * 10 + 6 * 22 + RowH);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Fixes A: the chat window is moved and sized only while Quick-show is held, the UI locked or not

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatMoveSizeTest, "ACE.Personal.UI.Chat.MoveSize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatMoveSizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatMoveSize"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	// The desk's options are the test's here (the subsystem the game instance started would read the UI lock and Quick-show at every paint).
	PersonalUIWindows::SetOptionsSource(nullptr);
	const FIntPoint Screen(1600, 1000);
	// 120 is the largest step (it was 140).
	for (const int32 Step : {100, 120})
	{
		const FString S = FString::Printf(TEXT("%d%%: "), Step);
		Desk.Options = FPersonalUIDeskOptions();
		W.Show(Step, Screen, FIntRect(200, 300, 900, 620));
		for (int32 I = 0; I < 40; ++I)
		{
			W.Line(FString::Printf(TEXT("Line %d of the log, long enough to be pressed on"), I));
		}
		Chat::SyncForTests();
		FChatScene Scene(DeskRoot(), Screen, false);
		Scene.Paint();
		const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Chat::WindowId);
		const FPersonalUIWindowSpec* Spec = Desk.FindSpec(Chat::WindowId);
		if (!TestTrue(S + TEXT("the window, its body, its catcher and its scrollbar"), Body.IsValid() && Frame.IsValid() && Frame->GetKeyCatcher().IsValid() && Spec
			&& Chat::Scroll().IsNeeded()))
		{
			return false;
		}
		TestTrue(S + TEXT("the chat window is one moved only with the key"), Spec->bKeyOnly);
		const FIntRect Win = Desk.Rect(Chat::WindowId);
		const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout();
		const int32 Band = Desk.KeyBandPx();
		TestEqual(S + TEXT("the edge band is 16 css px"), Band, PersonalUISizes::CssPx(16.f, Step));
		// Places on the pieces, from the window's top left.
		const FIntPoint OnText(L.Text.Min.X + 3 * Band, L.Text.Max.Y - 6);
		const FIntPoint OnBar = Middle(L.Bar);
		const FIntPoint OnInputTop(Middle(L.Input).X, L.Input.Min.Y + 2);
		const FIntPoint OnInputFoot(Middle(L.Input).X, L.Input.Max.Y - 2);
		const FIntPoint OnSend(L.Send.Min.X + 2, L.Send.Min.Y + 2);
		const FIntPoint OnTarget(L.Target.Max.X - 2, L.Target.Min.Y + 2);
		const FIntPoint OnExpand = Middle(L.Expand);
		auto IsRow = [](const TSharedPtr<SWidget>& Widget)
		{
			return Widget.IsValid() && Chat::Rows().ContainsByPredicate([&Widget](const Chat::FRow& Row) { return Row.Slate == Widget; });
		};
		auto Cursor = [&](FIntPoint Local)
		{
			Scene.Paint();
			return Frame->OnCursorQuery(Frame->GetPaintSpaceGeometry(), FChatScene::Event(Win.Min + Local, EKeys::Invalid, false));
		};
		// The rule for the key held, worked out apart from the desk: within the band of an edge sizes from it, in a corner from both.
		auto Expect = [&](FIntPoint P)
		{
			const FIntPoint Size = Win.Size();
			const bool bL = P.X < Band, bR = P.X >= Size.X - Band, bT = P.Y < Band, bB = P.Y >= Size.Y - Band;
			return bT && bL ? EPersonalUIZone::TopLeft : bT && bR ? EPersonalUIZone::TopRight : bB && bL ? EPersonalUIZone::BottomLeft : bB && bR ? EPersonalUIZone::BottomRight
				: bT ? EPersonalUIZone::Top : bB ? EPersonalUIZone::Bottom : bL ? EPersonalUIZone::Left : bR ? EPersonalUIZone::Right : EPersonalUIZone::Move;
		};

		// Without the key, the UI locked and unlocked: never moved or sized; every press is chat's.
		for (const bool bLocked : {true, false})
		{
			const FString At = S + (bLocked ? TEXT("UI locked, no key: ") : TEXT("UI unlocked, no key: "));
			Desk.Options.bUiLocked = bLocked;
			Desk.Options.bQuickShow = false;
			Scene.Paint();
			TestFalse(At + TEXT("the window cannot be moved or sized"), Desk.CanManipulate(Chat::WindowId));
			TestTrue(At + TEXT("the catcher is away"), Frame->GetKeyCatcher()->GetVisibility() == EVisibility::Collapsed);
			TestTrue(At + TEXT("a press on a line is the text's"), IsRow(Scene.Press(Win.Min + OnText)) && !Desk.IsDragging());
			Scene.Release(Win.Min + OnText);
			TestTrue(At + TEXT("a press on the scrollbar is taken by chat, nothing moves"), Scene.Press(Win.Min + OnBar).IsValid() && !Desk.IsDragging());
			Scene.Release(Win.Min + OnBar);
			TestTrue(At + TEXT("a press on the input is the input's"), Scene.Press(Win.Min + OnInputFoot) == Body->GetInputBox() && !Desk.IsDragging());
			Scene.Release(Win.Min + OnInputFoot);
			TestTrue(At + TEXT("a press on Send is taken by chat, nothing moves"), Scene.Press(Win.Min + OnSend).IsValid() && !Desk.IsDragging());
			Scene.Release(Win.Min + FIntPoint(-50, -50));
			TestTrue(At + TEXT("a press on the window button is the button's"), Scene.Press(Win.Min + OnExpand) == Body->GetExpand() && !Desk.IsDragging());
			Scene.Release(Win.Min + FIntPoint(-50, -50));
			Scene.Press(Win.Min + FIntPoint(0, Win.Height() / 2));
			TestFalse(At + TEXT("a press on the frame's edge sizes nothing"), Desk.IsDragging());
			Scene.Release(Win.Min + FIntPoint(0, Win.Height() / 2));
			Scene.Press(Win.Min + FIntPoint(L.Text.Min.X + 3 * Band, L.Log.Max.Y + 1));
			TestFalse(At + TEXT("a press on the gap above the input moves nothing"), Desk.IsDragging());
			Scene.Release(Win.Min + FIntPoint(L.Text.Min.X + 3 * Band, L.Log.Max.Y + 1));
			TestFalse(At + TEXT("no size shape on the frame's edge"), Cursor(FIntPoint(0, Win.Height() / 2)).IsEventHandled());
			TestTrue(At + TEXT("the wheel over the log scrolls it"), Scene.Wheel(Win.Min + OnText, 1.f));
			Chat::Scroll().ToEnd();
			TestEqual(At + TEXT("the window is where it was"), Desk.Rect(Chat::WindowId), Win);
		}

		// With the key held, the UI locked and unlocked: the frame window takes every press and moves or sizes.
		for (const bool bLocked : {true, false})
		{
			const FString At = S + (bLocked ? TEXT("UI locked, key held: ") : TEXT("UI unlocked, key held: "));
			Desk.Options.bUiLocked = bLocked;
			Desk.Options.bQuickShow = true;
			Scene.Paint();
			TestTrue(At + TEXT("the window can be moved and sized"), Desk.CanManipulate(Chat::WindowId));
			TestTrue(At + TEXT("the catcher lies over the content"), Frame->GetKeyCatcher()->GetVisibility() == EVisibility::Visible);
			struct FPlace
			{
				const TCHAR* Name;
				FIntPoint P;
			};
			const FPlace Places[] = {
				{TEXT("a line of text"), OnText}, {TEXT("the scrollbar"), OnBar}, {TEXT("the input's top"), OnInputTop}, {TEXT("the input's foot"), OnInputFoot},
				{TEXT("Send"), OnSend}, {TEXT("the Chat box"), OnTarget}, {TEXT("the window button"), OnExpand},
				{TEXT("the top left corner"), FIntPoint(3, 3)}, {TEXT("the top right corner"), FIntPoint(Win.Width() - 4, Band - 1)},
				{TEXT("the bottom left corner"), FIntPoint(Band - 1, Win.Height() - 2)}, {TEXT("the bottom right corner"), FIntPoint(Win.Width() - 2, Win.Height() - 2)},
				{TEXT("the top edge"), FIntPoint(Win.Width() / 2, Band - 1)}, {TEXT("just under the top band"), FIntPoint(Win.Width() / 2, Band)},
				{TEXT("the left edge"), FIntPoint(Band - 1, Win.Height() / 2)}, {TEXT("just right of the left band"), FIntPoint(Band, Win.Height() / 2)},
				{TEXT("the right edge"), FIntPoint(Win.Width() - Band, Win.Height() / 2)}, {TEXT("the bottom edge"), FIntPoint(Win.Width() / 2, Win.Height() - Band)},
				{TEXT("the middle"), FIntPoint(Win.Width() / 2, Win.Height() / 2)}};
			for (const FPlace& Place : Places)
			{
				const EPersonalUIZone Want = Expect(Place.P);
				TestEqual(At + Place.Name + TEXT(": the desk's zone"), int32(Desk.ZoneAt(Chat::WindowId, Place.P)), int32(Want));
				const TSharedPtr<SWidget> Took = Scene.Press(Win.Min + Place.P);
				TestTrue(At + Place.Name + TEXT(": the frame window takes the press"), Took == Frame);
				TestTrue(At + Place.Name + TEXT(": the drag it starts"), Desk.IsDragging() && Desk.GetDragZone() == Want);
				Scene.Release(Win.Min + Place.P);
				TestFalse(At + Place.Name + TEXT(": the release ends it"), Desk.IsDragging());
				const FCursorReply Shape = Cursor(Place.P);
				TestTrue(At + Place.Name + TEXT(": the pointer shows the move or size shape"), Shape.IsEventHandled() && Shape.GetCursorType() == SPersonalUIFrameWindow::CursorFor(Want));
			}
			TestEqual(At + TEXT("presses alone leave the window where it was"), Desk.Rect(Chat::WindowId), Win);
			TestFalse(At + TEXT("the wheel over the log is not the log's"), Scene.Wheel(Win.Min + OnText, 1.f));
		}
		// The bands over the input row and the scrollbar, as the report gives them.
		AddInfo(FString::Printf(TEXT("%sthe window %d x %d px; the band %d px; the input row %d to %d px from the foot (so its lowest %d px size the window); the scrollbar %d to %d px from the right edge"),
			*S, Win.Width(), Win.Height(), Band, Win.Height() - L.Input.Max.Y, Win.Height() - L.Input.Min.Y, FMath::Max(0, Band - (Win.Height() - L.Input.Max.Y)),
			Win.Width() - L.Bar.Max.X, Win.Width() - L.Bar.Min.X));

		// A move and a size with the key held (Shift: no snapping), then saving and the smallest size.
		Desk.Options.bUiLocked = true;
		Desk.Options.bQuickShow = true;
		Scene.Paint();
		Scene.Press(Win.Min + OnText);
		Desk.DragTo(FIntPoint(30, -20), true);
		Scene.Release(Win.Min + OnText + FIntPoint(30, -20));
		TestEqual(S + TEXT("a drag on the text with the key held moves the window"), Desk.Rect(Chat::WindowId), FIntRect(Win.Min + FIntPoint(30, -20), Win.Max + FIntPoint(30, -20)));
		const FIntRect Moved = Desk.Rect(Chat::WindowId);
		Scene.Paint();
		Scene.Press(Moved.Min + FIntPoint(Moved.Width() - 3, Moved.Height() / 2));
		Desk.DragTo(FIntPoint(-40, 0), true);
		Scene.Release(Moved.Min + FIntPoint(Moved.Width() - 43, Moved.Height() / 2));
		TestEqual(S + TEXT("a drag from within the right band sizes it from that edge"), Desk.Rect(Chat::WindowId), FIntRect(Moved.Min, Moved.Max - FIntPoint(40, 0)));
		const FIntRect Sized = Desk.Rect(Chat::WindowId);
		const FPersonalUIWindowSaved* Saved = Desk.FindSaved(Chat::WindowId);
		TestTrue(S + TEXT("the place and the size are saved as before"), Saved && Saved->bHasPlace && Saved->bHasSize);
		Scene.Paint();
		Scene.Press(Sized.Min + FIntPoint(Sized.Width() - 2, Sized.Height() - 2));
		Desk.DragTo(FIntPoint(-3000, -3000), true);
		Scene.Release(Sized.Min);
		const int32 F2 = 2 * PersonalUIChatWidgets::FramePx(Step);
		TestEqual(S + TEXT("sized from the corner past its smallest size: the smallest size holds"), Desk.Rect(Chat::WindowId).Size(),
			FIntPoint(PersonalUISizes::CssPx(PersonalUIChatWidgets::MinInsideWCss, Step) + F2, PersonalUISizes::CssPx(PersonalUIChatWidgets::MinInsideHCss, Step) + F2));
		// The key let go: chat's again.
		Desk.Options.bQuickShow = false;
		Scene.Paint();
		TestTrue(S + TEXT("the key let go: the catcher is away again"), Frame->GetKeyCatcher()->GetVisibility() == EVisibility::Collapsed);
	}
	Desk.Options = FPersonalUIDeskOptions();
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The expand button on the desk, saved

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatExpandTest, "ACE.Personal.UI.Chat.Expand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatExpandTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatExpand"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	// At the screen's foot: it grows up by half the screen.
	W.Show(100, Screen, FIntRect(40, 680, 700, 880));
	FChatScene Scene(DeskRoot(), Screen, false);
	Scene.Paint();
	TestFalse(TEXT("not expanded at first"), Chat::IsExpanded());
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body();
	const FIntRect Win = Desk.Rect(Chat::WindowId);
	const TSharedPtr<SWidget> Took = Scene.Click(Win.Min + Middle(Chat::LastLayout().Expand));
	TestTrue(TEXT("the expand button takes the click"), Body && Took == Body->GetExpand());
	TestTrue(TEXT("expanded"), Chat::IsExpanded());
	TestEqual(TEXT("at the foot: half the screen higher, grown up"), Desk.Rect(Chat::WindowId), FIntRect(40, 230, 700, 880));
	Scene.Paint();
	// Wider while expanded: the second press restores the height and place and keeps the width.
	{
		FPersonalUIWindowSaved Saved = *Desk.FindSaved(Chat::WindowId);
		Saved.InsideCss.X += 100.0;
		Desk.SetSaved(Chat::WindowId, &Saved);
	}
	const int32 Wide = Desk.Rect(Chat::WindowId).Width();
	TestEqual(TEXT("made wider while expanded"), Wide, 760);
	Chat::ToggleExpanded(TEXT("test"));
	TestFalse(TEXT("restored"), Chat::IsExpanded());
	const FIntRect Back = Desk.Rect(Chat::WindowId);
	TestTrue(FString::Printf(TEXT("the height and top are back, the width kept (%d,%d %d x %d)"), Back.Min.X, Back.Min.Y, Back.Width(), Back.Height()),
		Back.Min.Y == 680 && Back.Height() == 200 && Back.Width() == Wide);
	// In the top half: it grows down.
	W.Show(100, Screen, FIntRect(40, 100, 700, 300));
	Chat::ToggleExpanded(TEXT("test"));
	TestEqual(TEXT("in the top half: grown down"), Desk.Rect(Chat::WindowId), FIntRect(40, 100, 700, 750));
	// Saved: the state and what a second press restores are read again from the settings file.
	FString Stored;
	TestTrue(TEXT("the expanded state is in the settings file"), GConfig->GetString(TEXT("Personal.UI"), TEXT("ChatExpandRestore"), Stored, GGameUserSettingsIni) && !Stored.IsEmpty());
	const FIntRect Expanded = Desk.Rect(Chat::WindowId);
	Chat::ResetForTests();
	Chat::SyncForTests();
	TestTrue(TEXT("after a restart: still expanded, the same rectangle from the windows' file"), Chat::IsExpanded() && Desk.Rect(Chat::WindowId) == Expanded);
	Chat::ToggleExpanded(TEXT("test"));
	TestEqual(TEXT("and the second press restores the saved height and place"), Desk.Rect(Chat::WindowId), FIntRect(40, 100, 700, 300));
	TestFalse(TEXT("the key is removed when restored"), GConfig->GetString(TEXT("Personal.UI"), TEXT("ChatExpandRestore"), Stored, GGameUserSettingsIni) && !Stored.IsEmpty());
	// The window: sized on all sides, snapping, no Pin, no Close, never closed by Escape, saved in the windows' file.
	const FPersonalUIWindowSpec* Spec = Desk.FindSpec(Chat::WindowId);
	if (TestNotNull(TEXT("the window's spec"), Spec))
	{
		TestTrue(TEXT("sized on all sides, snapping, no Pin, no Close, not in the Escape order, its own look"), Spec->Resize == EPersonalUIResize::All && Spec->Snaps() && !Spec->bPin
			&& !Spec->bClose && Spec->bNoEscape && Spec->bOwnLook && Spec->Title.IsEmpty());
	}
	PersonalUIWindows::Save();
	FString Json;
	TestTrue(TEXT("the window's place and size are in UIWindows.json"), FFileHelper::LoadFileToString(Json, *W.WindowsPath) && Json.Contains(TEXT("\"Chat\"")));
	// A saved place is kept: his rectangle is used only the first time.
	W.His = FIntRect(900, 50, 1300, 250);
	TestFalse(TEXT("with a saved place his rectangle is not taken again"), Chat::PlaceFromHisOnce());
	// The smallest size.
	{
		FPersonalUIWindowSaved Saved = *Desk.FindSaved(Chat::WindowId);
		Saved.InsideCss = FVector2D(10.0, 10.0);
		Desk.SetSaved(Chat::WindowId, &Saved);
	}
	const int32 F2 = 2 * PersonalUIChatWidgets::FramePx(100);
	TestEqual(TEXT("the smallest window: 260 x 96 css px inside the frame"), Desk.Rect(Chat::WindowId).Size(), FIntPoint(260 + F2, 96 + F2));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// His main window replaced: hidden and back at the switch; what his hidden log still does

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatReplacedTest, "ACE.Personal.UI.Chat.Replaced",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatReplacedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIChatReplaced"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalNewInterface::SetActive(false);
	const FString His = Chat::HisWindow;
	auto Visible = [&](const FString& Name)
	{
		const TSharedPtr<FACEUIElement> Element = W.Manager->FindElementByName(Name);
		return Element.IsValid() && Element->bVisible;
	};
	TestTrue(TEXT("the new interface's subsystem registered his main chat window as replaced"), Chat::IsReplacedRegistered() && FPersonalNewInterface::ReplacedWindows().Contains(His));
	// Build 2: his chat windows 1 to 4 are replaced windows too.
	const FString Chat1 = TEXT("RootGameplay_FloatyChat1_Field"), Chat2 = TEXT("RootGameplay_FloatyChat2_Field");
	for (int32 N = 1; N <= 4; ++N)
	{
		TestTrue(FString::Printf(TEXT("his chat window %d is registered as replaced"), N),
			FPersonalNewInterface::ReplacedWindows().Contains(FString::Printf(TEXT("RootGameplay_FloatyChat%d_Field"), N)) && FString(Chat::HisWindowOf(N)) == FString::Printf(TEXT("RootGameplay_FloatyChat%d_Field"), N));
	}
	TestTrue(TEXT("off: his main chat window shows"), Visible(His));
	TestFalse(TEXT("off: it is not replaced"), FPersonalNewInterface::IsWindowReplaced(His));
	// Before switch-on: his chat window 1 open, his chat window 2 closed (by his own step, as his key or button does it).
	W.Manager->SetElementVisibleByName(Chat1, false);
	W.Manager->SetElementVisibleByName(Chat2, false);
	FPersonalNewInterface::ToggleRetailChatWindowForTests(W.Binder, 1);
	TestTrue(TEXT("off: his chat window 1 opens by his own step, 2 stays closed"), Visible(Chat1) && !Visible(Chat2));
	// The switch, acting on his element manager.
	FPersonalNewInterfaceSwitch::FActions Actions;
	bool bLayer = false;
	Actions.SwapKeys = [](bool bNew) { return PersonalNewInterfaceKeys::Swap(bNew ? PersonalNewInterfaceKeys::ESet::NewInterface : PersonalNewInterfaceKeys::ESet::Retail); };
	Actions.IsWaypointEnabled = [] { return false; };
	Actions.SetWaypointEnabled = [](bool) {};
	Actions.IsElementVisible = Visible;
	Actions.SetElementVisible = [&](const FString& Name, bool bShown) { W.Manager->SetElementVisibleByName(Name, bShown); };
	Actions.SetLayer = [&](bool bShown) { bLayer = bShown; };
	Actions.Notice = [](const FString&) {};
	FPersonalNewInterfaceSwitch Switch(MoveTemp(Actions));
	W.Line(TEXT("Before the switch"));
	const int32 HisRowsBefore = FPersonalNewInterface::RetailChatLogRowsForTests(W.Binder);
	Switch.Update(true, true, FString());
	TestTrue(TEXT("on: the switch is applied in the world"), Switch.IsWorldApplied() && FPersonalNewInterface::IsActive() && bLayer);
	TestFalse(TEXT("on: his main chat window is hidden"), Visible(His));
	TestTrue(TEXT("on: it is a replaced window"), FPersonalNewInterface::IsWindowReplaced(His));
	W.Binder->TickRefresh(true);
	TestFalse(TEXT("his refresh leaves it hidden"), Visible(His));
	// Build 2: his four chat windows are hidden, and his own steps (his key, his numbered button) keep them shut.
	TestTrue(TEXT("on: his chat windows 1 and 2 are hidden"), !Visible(Chat1) && !Visible(Chat2));
	for (int32 N = 1; N <= 4; ++N)
	{
		const FString Name = Chat::HisWindowOf(N);
		TestTrue(FString::Printf(TEXT("on: his chat window %d is a replaced window"), N), FPersonalNewInterface::IsWindowReplaced(Name));
		FPersonalNewInterface::ToggleRetailChatWindowForTests(W.Binder, N);
		TestFalse(FString::Printf(TEXT("on: his own toggle leaves his chat window %d shut"), N), Visible(Name));
	}
	// The own window takes its place and shows the same lines.
	W.Show(100, FIntPoint(1200, 800), FIntRect(40, 400, 700, 660));
	W.Line(TEXT("While the own window shows"));
	Chat::SyncForTests();
	TestTrue(TEXT("the own window shows his lines"), Chat::IsShown() && RowsMatchStore(W));
	// What his hidden log still does: a row per line, as before.
	TestEqual(TEXT("his hidden log still gets a row for each line"), FPersonalNewInterface::RetailChatLogRowsForTests(W.Binder), HisRowsBefore + 1);
	// The cost, measured here (no client run): a line through his routing with the new interface on (his store, his hidden row), and
	// one layout prepass of his hidden log (his tick runs it every frame while his log is at the bottom).
	for (int32 I = 0; I < 130; ++I)
	{
		W.Line(FString::Printf(TEXT("Warm-up line %d for the hidden log, long enough to wrap in his window too"), I));
	}
	const int32 Lines = 200;
	const double LineStart = FPlatformTime::Seconds();
	for (int32 I = 0; I < Lines; ++I)
	{
		W.Line(FString::Printf(TEXT("Measured line %d for the hidden log, long enough to wrap in his window too"), I));
	}
	const double PerLine = (FPlatformTime::Seconds() - LineStart) / Lines;
	const double OwnStart = FPlatformTime::Seconds();
	Chat::SyncForTests();
	const double OwnRead = FPlatformTime::Seconds() - OwnStart;
	// His tick's prepass of the hidden log: after a new line (the new row is measured) and with nothing new (Slate keeps the result).
	double PrepassAfterLine = 0.0, PrepassIdle = 0.0;
	const int32 Passes = 100;
	for (int32 I = 0; I < Passes; ++I)
	{
		W.Line(FString::Printf(TEXT("Prepass line %d for the hidden log, long enough to wrap in his window too"), I));
		PrepassAfterLine += FPersonalNewInterface::RetailChatLogPrepassForTests(W.Binder);
		PrepassIdle += FPersonalNewInterface::RetailChatLogPrepassForTests(W.Binder);
	}
	PrepassAfterLine /= Passes;
	PrepassIdle /= Passes;
	Chat::SyncForTests();
	PersonalUIChatFeed::ResetCountsForTests();
	const double IdleStart = FPlatformTime::Seconds();
	const int32 IdleTicks = 10000;
	for (int32 I = 0; I < IdleTicks; ++I)
	{
		Chat::SyncForTests();
	}
	const double Idle = (FPlatformTime::Seconds() - IdleStart) / IdleTicks;
	TestEqual(TEXT("idle ticks read nothing"), PersonalUIChatFeed::ReadsForTests(), 0);
	AddInfo(FString::Printf(TEXT("His hidden main log holds %d rows. A line through his routing at the cap: %.1f us (his store, his row in the hidden log, the oldest row dropped). One layout prepass of his hidden log: %.1f us right after a new line, %.2f us with nothing new. The own window: %.1f us for a read that takes %d lines at the cap (%.1f us a row made), %.3f us for a tick without a change."),
		FPersonalNewInterface::RetailChatLogRowsForTests(W.Binder), PerLine * 1.e6, PrepassAfterLine * 1.e6, PrepassIdle * 1.e6, OwnRead * 1.e6, Lines, OwnRead * 1.e6 / FMath::Min(Lines, 120), Idle * 1.e6));
	// Off again: his main chat window is back, with every line (his log kept receiving them).
	Switch.Update(false, true, FString());
	Chat::Tick(0.f);
	TestTrue(TEXT("off: the switch is off"), !Switch.IsWorldApplied() && !FPersonalNewInterface::IsActive());
	TestTrue(TEXT("off: his main chat window shows again"), Visible(His));
	// Build 2: his chat windows are as they were before switch-on (1 open, 2 closed), and his own step works again.
	TestTrue(TEXT("off: his chat window 1 shows again, 2 is still closed"), Visible(Chat1) && !Visible(Chat2));
	FPersonalNewInterface::ToggleRetailChatWindowForTests(W.Binder, 2);
	TestTrue(TEXT("off: his own toggle opens his chat window 2 again"), Visible(Chat2));
	W.Manager->SetElementVisibleByName(Chat1, false);
	W.Manager->SetElementVisibleByName(Chat2, false);
	TestEqual(TEXT("off: his log has every line up to his cap"), FPersonalNewInterface::RetailChatLogRowsForTests(W.Binder), FPersonalNewInterface::ChatLineCap());
	TestTrue(TEXT("off: the own log is forgotten"), Chat::Rows().Num() == 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The pictures at every step

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatPicturesTest, "ACE.Personal.UI.Chat.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FChatWorld W(TEXT("PersonalUIChatPictures"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const FString Out = PictureDir() / TEXT("Chat");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Chat::SetActiveForTests(true);
	// His opacity: solid while active (so the text's pixels can be compared between the steps), half when not.
	FPersonalNewInterface::SetRetailChatOpacity(W.Binder, .5f, 1.f);
	// Lines of several colors, as a login leaves them, one long enough to wrap.
	auto Fill = [&]
	{
		Chat::SetInputText(TEXT("@clear"));
		Chat::SendFromInput(TEXT("test"));
		Chat::SetInputText(FString());
		W.Line(TEXT("Welcome to Asheron's Call"), ACEChatMessageType::Broadcast);
		W.Line(TEXT("You have entered the General channel."), ACEChatMessageType::System);
		W.Line(TEXT("Hello there, how is the hunting in the Direlands today? I heard the Olthoi are out in numbers again and nobody has seen the patrol since morning."), ACEChatMessageType::Speech, TEXT("A Friend"));
		W.Line(TEXT("Meet me at the lifestone."), ACEChatMessageType::Tell, TEXT("Old Friend"));
		W.Line(TEXT("You cast Strength Self VI on yourself"), ACEChatMessageType::Magic);
		W.Line(TEXT("You hit Drudge Ravener for 42 points of slashing damage!"), ACEChatMessageType::CombatSelf);
		W.Line(TEXT("Unable to connect!"), ACEChatMessageType::ChatError);
		Chat::SyncForTests();
	};
	TArray<FPicture> FirstRows;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const FIntPoint Screen(Css(760.f, Step), Css(620.f, Step));
		const FIntRect Start(Css(30.f, Step), Css(380.f, Step), Css(30.f, Step) + Css(660.f, Step), Css(380.f, Step) + Css(210.f, Step));
		const int32 M = Css(8.f, Step);
		auto Shot = [&](const TCHAR* Name) -> FPicture
		{
			const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBackdrop)] + SOverlay::Slot()[DeskRoot()];
			Render(Scene, Screen);
			const FPicture Picture = Render(Scene, Screen);
			const FIntRect Win = Desk.Rect(Chat::WindowId);
			SavePng(Out / FString::Printf(TEXT("%d/Chat_%s.png"), Step, Name), Crop(Picture, FIntRect(Win.Min - FIntPoint(M, M), Win.Max + FIntPoint(M, M))));
			return Picture;
		};
		// 1. The window with lines of several colors.
		W.Show(Step, Screen, Start);
		if (Chat::IsExpanded())
		{
			Chat::ToggleExpanded(TEXT("test"));
			W.Show(Step, Screen, Start);
		}
		Fill();
		const FPicture Lines = Shot(TEXT("Lines"));
		const FIntRect Win = Desk.Rect(Chat::WindowId);
		const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout();
		TestEqual(At + TEXT(": the window is where it was placed"), Win, Start);
		// The thin border's rounded corners, at the made steps.
		if (Step == 80 || Step == 100 || Step == 120)
		{
			TArray<FString> CornerLines;
			// Over a flat color (the backdrop picture varies from pixel to pixel, so what is behind a corner pixel cannot be read beside it).
			const TSharedRef<SWidget> Flat = SNew(SOverlay) + SOverlay::Slot()[SNew(SColorBlock).Color(FLinearColor(.1f, .14f, .18f))] + SOverlay::Slot()[DeskRoot()];
			Render(Flat, Screen);
			const FPicture OnFlat = Render(Flat, Screen);
			// The bottom right corner is left out: the input row's piece drawn over the frame there shades its line (before the Interface Scale build too).
			const bool bCorners = PersonalUICornerCheck::AllCorners(OnFlat, Win, CornerLines, 7);
			for (const FString& Line : CornerLines)
			{
				AddInfo(At + TEXT(": chat window corner ") + Line);
			}
			TestTrue(At + TEXT(": the chat window's four corners are the plan's 2 px rounding"), bCorners);
		}
		// The frame: the dark edge, then the thin line; the plain dark ground inside.
		const int32 One = PersonalUIChatWidgets::FramePx(Step) / 2;
		const FColor Line = Lines.At(Win.Min.X + One, Win.Min.Y + Win.Height() / 2);
		const FColor Thin = PersonalUIPaint::ThinLine().ToFColor(true);
		TestTrue(At + FString::Printf(TEXT(": the thin line on the frame (%d,%d,%d)"), Line.R, Line.G, Line.B), FMath::Abs(int32(Line.R) - Thin.R) <= 3 && FMath::Abs(int32(Line.G) - Thin.G) <= 3
			&& FMath::Abs(int32(Line.B) - Thin.B) <= 3);
		const FColor Ground = Lines.At(Win.Min.X + L.Text.Max.X - 2, Win.Min.Y + L.Text.Max.Y - 2);
		TestTrue(At + FString::Printf(TEXT(": the plain dark ground in the log (%d,%d,%d)"), Ground.R, Ground.G, Ground.B), Ground.R < 40 && Ground.G < 40 && Ground.B < 40);
		// The first row's pixels, to compare between the steps: the text is not scaled with the interface.
		if (Chat::Scroll().Heights.Num() > 0)
		{
			const FIntPoint RowAt = Win.Min + L.Text.Min;
			FirstRows.Add(Crop(Lines, FIntRect(RowAt, RowAt + FIntPoint(150, Chat::Scroll().Heights[0]))));
		}
		// 2. The list open.
		Chat::SetActiveForTests(true);
		PersonalUIChatTarget::Open();
		TestTrue(At + TEXT(": the list is open"), PersonalUIChatTarget::IsOpen());
		// The list is above the Chat box; save it whole.
		{
			const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBackdrop)] + SOverlay::Slot()[DeskRoot()];
			Render(Scene, Screen);
			const FPicture Whole = Render(Scene, Screen);
			const FIntPoint ListSize = SPersonalUIChatTargetList::SizePx(PersonalUIChatTarget::Rows(), Step);
			const FIntRect Around(Win.Min.X - M, Win.Min.Y + L.Target.Min.Y - ListSize.Y - Css(2.f, Step) - M, FMath::Max(Win.Max.X, Win.Min.X + L.Target.Min.X + ListSize.X) + M, Win.Max.Y + M);
			SavePng(Out / FString::Printf(TEXT("%d/Chat_ListOpen.png"), Step), Crop(Whole, Around));
			// The list's frame is over the log: a pixel inside the list is the menu's ground, not the log's.
			const FColor InList = Whole.At(Win.Min.X + L.Target.Min.X + ListSize.X - Css(6.f, Step), Win.Min.Y + L.Target.Min.Y - Css(2.f, Step) - ListSize.Y / 2);
			TestTrue(At + FString::Printf(TEXT(": the list is drawn over the window (%d,%d,%d)"), InList.R, InList.G, InList.B), InList.R + InList.G + InList.B > 0);
		}
		PersonalUIChatTarget::Close();
		// 3. Scrolled up, with the jump button.
		for (int32 I = 0; I < 40; ++I)
		{
			W.Line(FString::Printf(TEXT("You have entered the Trade channel. (%d)"), I), I % 3 == 0 ? ACEChatMessageType::System : I % 3 == 1 ? ACEChatMessageType::Magic : ACEChatMessageType::Speech,
				I % 3 == 2 ? FString(TEXT("A Friend")) : FString());
		}
		Chat::SyncForTests();
		Shot(TEXT("Bottom"));
		Chat::Scroll().ScrollBy(-5.f * PersonalUIChatWidgets::WheelPx);
		W.Line(TEXT("A new line while reading above"), ACEChatMessageType::Tell, TEXT("Old Friend"));
		Chat::SyncForTests();
		const FPicture Up = Shot(TEXT("ScrolledUp"));
		TestTrue(At + TEXT(": scrolled up with lines unread"), !Chat::Scroll().bStick && Chat::Scroll().bUnread);
		{
			const PersonalUIChatWidgets::FLayoutPx LU = Chat::LastLayout();
			// The jump button's gold arrow at its middle.
			const FIntPoint JumpMid = Win.Min + Middle(LU.Jump);
			const FColor Gold = Up.At(JumpMid.X, JumpMid.Y - 1);
			TestTrue(At + FString::Printf(TEXT(": the jump button's gold arrow (%d,%d,%d)"), Gold.R, Gold.G, Gold.B), FMath::Abs(int32(Gold.R) - 224) <= 14 && FMath::Abs(int32(Gold.G) - 199) <= 14
				&& FMath::Abs(int32(Gold.B) - 126) <= 16);
			TestTrue(At + TEXT(": the scrollbar has its place"), LU.Bar.Area() > 0);
		}
		Chat::Scroll().ToEnd();
		// 4. Expanded.
		Chat::ToggleExpanded(TEXT("test"));
		Shot(TEXT("Expanded"));
		TestTrue(At + TEXT(": expanded grows up by half the screen"), Desk.Rect(Chat::WindowId).Height() > Start.Height() && Desk.Rect(Chat::WindowId).Max.Y == Start.Max.Y);
		Chat::ToggleExpanded(TEXT("test"));
		// 5. Not active: the ground at his Inactive Opacity, the text and frame solid.
		Chat::SetActiveForTests(false);
		const FPicture Inactive = Shot(TEXT("Inactive"));
		Chat::SetActiveForTests(true);
		const FPicture Active = Shot(TEXT("Active"));
		const FVector2D Opacity = FPersonalNewInterface::RetailChatOpacity(W.Binder);
		const PersonalUIChatWidgets::FLayoutPx LA = Chat::LastLayout();
		// A point of the bare ground: the log's top left corner, beside and above the rows.
		const FIntPoint GroundAt(Win.Min.X + LA.Log.Min.X + 1, Win.Min.Y + LA.Log.Min.Y);
		if (Opacity.X < Opacity.Y - .05)
		{
			const FColor A = Active.At(GroundAt.X, GroundAt.Y), I = Inactive.At(GroundAt.X, GroundAt.Y);
			TestTrue(At + FString::Printf(TEXT(": not active, the world shows through the ground more (active %d,%d,%d; not active %d,%d,%d; his opacity %.2f and %.2f)"), A.R, A.G, A.B, I.R, I.G, I.B,
				Opacity.X, Opacity.Y), int32(I.R) + I.G + I.B > int32(A.R) + A.G + A.B);
		}
		const FColor LineA = Active.At(Win.Min.X + One, Win.Min.Y + Win.Height() / 2), LineI = Inactive.At(Win.Min.X + One, Win.Min.Y + Win.Height() / 2);
		TestTrue(At + TEXT(": the frame's line is as solid when not active"), LineA == LineI);
	}
	// The same first row at every step: its pixels are the same, so the chat text is one font pixel to one screen pixel at each.
	for (int32 I = 1; I < FirstRows.Num(); ++I)
	{
		int32 Differ = 0;
		if (FirstRows[I].W == FirstRows[0].W && FirstRows[I].H == FirstRows[0].H)
		{
			for (int32 P = 0; P < FirstRows[0].Pixels.Num(); ++P)
			{
				const FColor A = FirstRows[0].Pixels[P], B = FirstRows[I].Pixels[P];
				Differ += FMath::Abs(int32(A.R) - B.R) > 2 || FMath::Abs(int32(A.G) - B.G) > 2 || FMath::Abs(int32(A.B) - B.B) > 2 ? 1 : 0;
			}
		}
		else
		{
			Differ = -1;
		}
		TestEqual(FString::Printf(TEXT("the first row's pixels at step %d of the run are those at the first step (the text does not scale with Interface Scale)"), I), Differ, 0);
	}
	return true;
}

#endif
