#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Personal/UI/PersonalUITextCenter.h"

/**
 * New interface, own chat windows, build 2 (2026-12-04), with build 1's chat test setup: chat windows 1 to 4 (a line routed by a
 * window's filter, a window opened later filled from the store, the cap, the title bar, Close, nothing made on a frame without a change
 * with all five open); a send and a command through a chat window's input (the action as sent, the source window, @clear, @title,
 * history per window); the right-click list and the four window keys with real Slate key events; Hide Chat Window Inputs; Minimize (the
 * small frame, the lit sign, every way back, the states kept across a save and a load); the key-only move on a chat window; the copy
 * menu; and the pictures at every step.
 */
namespace PersonalUIChatWindowsTests
{
	using namespace PersonalUIChatTests;

	const uint64 AllTypes = ~0ull;

	uint64 TypeBit(int32 Type)
	{
		return 1ull << (uint32(Type) & 63);
	}

	FColor PixelOf(const FLinearColor& Color)
	{
		return Color.ToFColor(true);
	}

	bool Near(const FColor& A, const FColor& B, int32 Within = 3)
	{
		return FMath::Abs(int32(A.R) - B.R) <= Within && FMath::Abs(int32(A.G) - B.G) <= Within && FMath::Abs(int32(A.B) - B.B) <= Within;
	}

	/** His four chat window keys bound to F5 to F8 (they have no key of their own by default). */
	void BindWindowKeys()
	{
		const FKey Keys[4] = {EKeys::F5, EKeys::F6, EKeys::F7, EKeys::F8};
		ACEInputBindings::BeginEdit();
		for (int32 N = 1; N <= 4; ++N)
		{
			ACEInputBindings::Set(ACEInputBindings::Action(*FString::Printf(TEXT("ToggleFloatingChatWindow%d"), N)), 0, FInputChord(Keys[N - 1]));
		}
		ACEInputBindings::Commit();
	}

	FKey WindowKey(int32 N)
	{
		const FKey Keys[4] = {EKeys::F5, EKeys::F6, EKeys::F7, EKeys::F8};
		return Keys[FMath::Clamp(N, 1, 4) - 1];
	}

	/** A row's top left on the desk as last painted. */
	FIntPoint RowAt(const Chat::FRow& Row)
	{
		const FGeometry G = Row.Slate->GetPaintSpaceGeometry();
		return FIntPoint(FMath::RoundToInt(G.GetAbsolutePosition().X), FMath::RoundToInt(G.GetAbsolutePosition().Y));
	}

	/** A widget's top left and middle where it was last painted (a real window draws its content under its own title bar). */
	FIntPoint PlaceOf(const TSharedPtr<SWidget>& Widget)
	{
		const FGeometry G = Widget->GetPaintSpaceGeometry();
		return FIntPoint(FMath::RoundToInt(G.GetAbsolutePosition().X), FMath::RoundToInt(G.GetAbsolutePosition().Y));
	}

	FIntPoint MiddleOf(const TSharedPtr<SWidget>& Widget)
	{
		const FGeometry G = Widget->GetPaintSpaceGeometry();
		return PlaceOf(Widget) + FIntPoint(FMath::RoundToInt(G.GetAbsoluteSize().X / 2.0), FMath::RoundToInt(G.GetAbsoluteSize().Y / 2.0));
	}

	FString Text(const FIntRect& R)
	{
		return FString::Printf(TEXT("%d,%d to %d,%d"), R.Min.X, R.Min.Y, R.Max.X, R.Max.Y);
	}

	/**
	 * Automation build B: another program may hold the clipboard for a moment right after it changes, and the engine's clipboard calls
	 * give up at once then (OpenClipboard error 5). A read that found nothing is tried again a few times, a few milliseconds apart (no
	 * text this test expects is empty).
	 */
	FString Clipboard()
	{
		FString Text;
		for (int32 Try = 0; Try < 20 && Text.IsEmpty(); ++Try)
		{
			if (Try)
			{
				FPlatformProcess::Sleep(.005f);
			}
			FPlatformApplicationMisc::ClipboardPaste(Text);
		}
		return Text;
	}

	/** A text put on the clipboard, read back and tried again while the clipboard is held. */
	void SetClipboard(const TCHAR* Text)
	{
		for (int32 Try = 0; Try < 20; ++Try)
		{
			if (Try)
			{
				FPlatformProcess::Sleep(.005f);
			}
			FPlatformApplicationMisc::ClipboardCopy(Text);
			FString Back;
			FPlatformApplicationMisc::ClipboardPaste(Back);
			if (Back == Text)
			{
				return;
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Chat windows 1 to 4: the lines by filter, the fill on opening, the cap, the title bar, Close, an idle frame

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatWindowsTest, "ACE.Personal.UI.Chat.Windows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatWindowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	FChatWorld W(TEXT("PersonalUIChatWindows"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	W.Show(100, Screen, FIntRect(40, 640, 700, 900));
	// His filters: the main window everything, chat window 2 only Magic, chat window 3 only Tell, 1 and 4 nothing.
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {AllTypes, 0, TypeBit(ACEChatMessageType::Magic), TypeBit(ACEChatMessageType::Tell), 0});
	// A line for window 2 while it is closed: his store keeps it; the own window makes nothing.
	W.Line(TEXT("You cast Strength Self VI on yourself"), ACEChatMessageType::Magic);
	Chat::SyncForTests();
	TestEqual(TEXT("his store of window 2 has the line while the own window is closed"), W.Store(2).Num(), 1);
	TestTrue(TEXT("no chat window is open at the start"), !Chat::IsWindowOpen(1) && !Chat::IsWindowOpen(2) && !Chat::IsWindowOpen(3) && !Chat::IsWindowOpen(4));
	TestEqual(TEXT("a closed window has no rows"), Chat::Rows(2).Num(), 0);
	TestTrue(TEXT("the main window is always open"), Chat::IsWindowOpen(0) && Chat::IsWindowShown(0));
	// Opened later: it fills itself from the store, and takes its first place and size from his window 2's rectangle.
	const FIntRect His2(820, 80, 1300, 360);
	W.ShowWindow(2, His2);
	TestTrue(TEXT("window 2 opens on the desk"), Chat::IsWindowOpen(2) && Chat::IsWindowShown(2) && PersonalUIWindows::IsOpen(TEXT("Chat2")));
	TestTrue(TEXT("a window opened later fills from the store"), Chat::Rows(2).Num() == 1 && RowsMatchStore(W, 2));
	TestEqual(TEXT("its first place and size are his window 2's rectangle"), Desk.Rect(Chat::WindowIdOf(2)), His2);
	W.ShowWindow(1, FIntRect(820, 380, 1300, 600));
	W.ShowWindow(3, FIntRect(1310, 80, 1590, 360));
	W.ShowWindow(4, FIntRect(1310, 380, 1590, 600));
	// A line goes to the windows whose filter has its type, and to no other.
	W.Line(TEXT("Meet me at the lifestone."), ACEChatMessageType::Tell, TEXT("Old Friend"));
	W.Line(TEXT("You cast Strength Self VI on yourself again"), ACEChatMessageType::Magic);
	Chat::SyncForTests();
	auto Has = [](int32 Window, const TCHAR* Part)
	{
		return Chat::Feed(Window).Lines.ContainsByPredicate([Part](const PersonalUIChatFeed::FLine& L) { return L.Text.Contains(Part); });
	};
	TestTrue(TEXT("window 2 shows the two Magic lines"), Chat::Rows(2).Num() == 2 && RowsMatchStore(W, 2) && Has(2, TEXT("again")));
	TestFalse(TEXT("window 2 does not show the tell"), Has(2, TEXT("lifestone")));
	TestTrue(TEXT("window 3 shows the tell only"), Chat::Rows(3).Num() == 1 && RowsMatchStore(W, 3) && Has(3, TEXT("lifestone")));
	TestTrue(TEXT("windows 1 and 4 show nothing"), Chat::Rows(1).Num() == 0 && Chat::Rows(4).Num() == 0);
	TestTrue(TEXT("the main window shows all three"), Chat::Rows(0).Num() == 3 && RowsMatchStore(W, 0));
	TestTrue(TEXT("the tell's row in window 3 has the sender's click"), Chat::Rows(3)[0].Block.IsValid() && Chat::Rows(3)[0].Block->OnTextClicked.IsBound());
	// The cap of 120, per window.
	for (int32 I = 0; I < 130; ++I)
	{
		W.Line(FString::Printf(TEXT("You cast spell %d"), I), ACEChatMessageType::Magic);
	}
	Chat::SyncForTests();
	TestEqual(TEXT("window 2 holds his cap of lines"), Chat::Rows(2).Num(), FPersonalNewInterface::ChatLineCap());
	TestTrue(TEXT("window 2's rows are the store's after the cap"), RowsMatchStore(W, 2) && Has(2, TEXT("spell 129")) && !Has(2, TEXT("on yourself again")));
	TestEqual(TEXT("window 3 still has its one line"), Chat::Rows(3).Num(), 1);

	// The pieces of a chat window, at each step.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		Desk.SetScreen(Screen, Step);
		FChatScene Scene(DeskRoot(), Screen, false);
		Scene.Paint();
		const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(2);
		if (!TestTrue(At + TEXT("window 2's body"), Body.IsValid() && Body->GetWindow() == 2))
		{
			return false;
		}
		const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(2);
		const int32 F = PersonalUIChatWidgets::FramePx(Step);
		const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
		const int32 Gap = Css(2.f, Step);
		TestEqual(At + TEXT("the title bar is across the top inside the frame, 24 css px high"), L.TitleBar, FIntRect(F, F, L.Size.X - F, F + Css(24.f, Step)));
		TestEqual(At + TEXT("the line under it is the frame's line, from frame to frame"), L.TitleLine, FIntRect(F, L.TitleBar.Max.Y, L.Size.X - F, L.TitleBar.Max.Y + FMath::Max(1, Css(1.f, Step))));
		TestEqual(At + TEXT("Close is the 24 css px window button, flush in the top right corner against the frame"), L.Close, FIntRect(L.Size.X - F - Button, F, L.Size.X - F, F + Button));
		TestEqual(At + TEXT("the log starts under the line"), L.Log.Min.Y, L.TitleLine.Max.Y);
		TestTrue(At + TEXT("no Chat box, no expand button, no Minimize"), !Body->GetTarget().IsValid() && !Body->GetExpand().IsValid() && !Body->GetMinimize().IsValid()
			&& L.Target.Area() == 0 && L.Expand.Area() == 0 && L.Minimize.Area() == 0);
		TestTrue(At + TEXT("the input row: the input box and Send, 32 css px high, 2 css px between them and to the frame"),
			L.Input.Height() == PersonalUISizes::Px(PersonalUISizes::ESize::ControlHeight, Step) && L.Send.Height() == L.Input.Height() && L.Input.Min.X == F + Gap
			&& L.Send.Min.X - L.Input.Max.X == Gap && L.Send.Max.X == L.Size.X - F - Gap && L.Input.Max.Y == L.Size.Y - F - Gap && L.Log.Max.Y == L.Input.Min.Y - Gap);
		if (TestTrue(At + TEXT("the title's text"), Body->GetTitle().IsValid()))
		{
			TestEqual(At + TEXT("the title is always Chat Window: <n>"), Body->GetTitle()->GetText().ToString(), FString(TEXT("Chat Window: 2")));
			const FSlateFontInfo Font = Body->GetTitle()->GetFont();
			TestTrue(At + TEXT("the title is in the pack window name's text (bold 16)"), FMath::IsNearlyEqual(float(Font.Size), 16.f * .75f, .01f) && Font == PersonalUIChatWidgets::TitleFont()
				&& Font.TypefaceFontName == FPersonalUIStyle::Get().Font(PersonalUISizes::EText::Title).TypefaceFontName);
			// Centered both ways: across on the bar's middle, the capitals on the bar's height.
			const FGeometry G = Body->GetTitle()->GetPaintSpaceGeometry();
			const FIntRect Win = Desk.Rect(Chat::WindowIdOf(2));
			const double Middle = G.GetAbsolutePosition().X + G.GetAbsoluteSize().X / 2.0;
			TestTrue(At + FString::Printf(TEXT("the title is centered across the bar (%.1f against %.1f)"), Middle, Win.Min.X + (L.TitleBar.Min.X + L.TitleBar.Max.X) / 2.0),
				FMath::Abs(Middle - (Win.Min.X + (L.TitleBar.Min.X + L.TitleBar.Max.X) / 2.0)) <= 1.0);
			const float Caps = PersonalUITextCenter::CapMiddlePx(L.Title.Min.Y - L.TitleBar.Min.Y, Font, Step, 1.f);
			TestTrue(At + FString::Printf(TEXT("the title's capitals are centered on the bar's height (%.2f against %.2f)"), Caps, L.TitleBar.Height() / 2.f),
				FMath::Abs(Caps - L.TitleBar.Height() / 2.f) <= 1.f);
		}
		TestTrue(At + TEXT("the scrollbar shows (120 lines) and the log is at the bottom"), L.Bar.Area() > 0 && Chat::Scroll(2).IsNeeded() && Chat::Scroll(2).bStick);
		const FPersonalUIWindowSpec* Spec = Desk.FindSpec(Chat::WindowIdOf(2));
		TestTrue(At + TEXT("an on-screen piece: behind other windows, not closed by Escape, moved only with the key, sized on all sides, snapping"),
			Spec && Spec->bHud && Spec->bNoEscape && Spec->bKeyOnly && Spec->Resize == EPersonalUIResize::All && Spec->bSnaps && !Spec->bClose && !Spec->bPin);
		TestTrue(At + TEXT("the smallest size follows the main window's rule, with the title bar on top"), Spec && Spec->MinInsideCss == FVector2D(260.0, 96.0 + 25.0));
	}
	PersonalUIScale::SetTestStep(100);
	Desk.SetScreen(Screen, 100);

	// Nothing is made on a frame without a change, with all five windows open.
	{
		FChatScene Scene(DeskRoot(), Screen, false);
		Scene.Paint();
		Chat::SyncForTests();
		Scene.Paint();
		TestTrue(TEXT("all five windows are open"), Chat::IsWindowShown(0) && Chat::IsWindowShown(1) && Chat::IsWindowShown(2) && Chat::IsWindowShown(3) && Chat::IsWindowShown(4));
		const int32 Rows = Chat::RowsMadeForTests(), Reflows = Chat::ReflowsForTests(), Layouts = Chat::LayoutsForTests();
		PersonalUIChatFeed::ResetCountsForTests();
		for (int32 I = 0; I < 50; ++I)
		{
			Chat::SyncForTests();
			Scene.Paint();
		}
		TestEqual(TEXT("idle frames: no row made"), Chat::RowsMadeForTests(), Rows);
		TestEqual(TEXT("idle frames: no rows wrapped again"), Chat::ReflowsForTests(), Reflows);
		TestEqual(TEXT("idle frames: no places worked out again"), Chat::LayoutsForTests(), Layouts);
		TestEqual(TEXT("idle frames: his store is not read"), PersonalUIChatFeed::ReadsForTests(), 0);
		TestEqual(TEXT("idle frames: one comparison a window a frame"), PersonalUIChatFeed::AsksForTests(), 50 * Chat::NumWindows);
	}

	// Close: the window is closed at once and its state follows; opened again it fills from the store where it was.
	{
		FChatScene Scene(DeskRoot(), Screen, false);
		Scene.Paint();
		const FIntRect Win = Desk.Rect(Chat::WindowIdOf(2));
		const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(2);
		const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(2);
		TestTrue(TEXT("a press on Close is Close's"), Body && Scene.Press(Win.Min + Middle(L.Close)) == Body->GetClose());
		Scene.Release(Win.Min + Middle(L.Close));
		TestTrue(TEXT("Close closes the window at once"), !Chat::IsWindowOpen(2) && !Chat::IsWindowShown(2));
		TestEqual(TEXT("its rows are let go"), Chat::Rows(2).Num(), 0);
		W.Line(TEXT("You cast while window 2 is closed"), ACEChatMessageType::Magic);
		Chat::SyncForTests();
		TestEqual(TEXT("a closed window makes no rows"), Chat::Rows(2).Num(), 0);
		Chat::SetWindowOpen(2, true, TEXT("test"));
		Chat::SyncForTests();
		TestTrue(TEXT("opened again: it fills from the store, the line that came while closed included"), RowsMatchStore(W, 2) && Has(2, TEXT("while window 2 is closed")));
		TestEqual(TEXT("opened again: where it was"), Desk.Rect(Chat::WindowIdOf(2)), Win);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// A chat window's input: the send with its window as the source, @clear, @title, history per window

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatWindowSendTest, "ACE.Personal.UI.Chat.WindowSend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatWindowSendTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	FChatWorld W(TEXT("PersonalUIChatWindowSend"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const FIntPoint Screen(1600, 1000);
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {AllTypes, AllTypes, AllTypes, AllTypes, AllTypes});
	W.Show(100, Screen, FIntRect(40, 640, 700, 900));
	W.ShowWindow(2, FIntRect(820, 80, 1300, 360));
	W.ShowWindow(3, FIntRect(820, 380, 1300, 660));
	FChatScene Scene(DeskRoot(), Screen, true);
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
	UPersonalChatEntry* Entry2 = Chat::Input(2);
	if (!TestTrue(TEXT("window 2's own input: the own entry class, apart from the main window's"), Entry2 && Entry2->IsA(UPersonalChatEntry::StaticClass()) && Entry2 != Chat::Input(0)
		&& Entry2 != Chat::Input(3) && Entry2->GetWindow() == 2))
	{
		return false;
	}
	// Typed text and Enter in window 2: his Talk action with the text, his send's source window 2.
	Chat::FocusInput(TEXT("test"), 2);
	TestTrue(TEXT("window 2's input takes the keyboard, the others do not"), Chat::IsInputFocused(2) && !Chat::IsInputFocused(0) && !Chat::IsInputFocused(3));
	Type(TEXT("hello from two"));
	TestTrue(TEXT("typing lands in window 2's input only"), Chat::InputText(2) == TEXT("hello from two") && Chat::InputText(0).IsEmpty() && Chat::InputText(3).IsEmpty());
	Key(EKeys::Enter);
	{
		const TArray<TPair<uint32, TArray<uint8>>> Talk = W.SentOf(ACEGameAction::Talk);
		if (TestEqual(TEXT("Enter in window 2 sends one Talk action"), Talk.Num(), 1))
		{
			FACEBinaryReader R(Talk[0].Value);
			TestEqual(TEXT("the Talk action carries the typed text"), R.ReadString16L(), FString(TEXT("hello from two")));
		}
	}
	TestEqual(TEXT("his send's source window is 2"), FPersonalNewInterface::ChatSourceWindowForTests(W.Binder), 2);
	TestTrue(TEXT("after the send: the input cleared, the keyboard back to the game (stay in chat off), as the main input"), Chat::InputText(2).IsEmpty() && !Chat::IsInputFocused(2));
	// A command through window 3's input: his dispatcher sends the tell, source window 3.
	W.Sent.Reset();
	Chat::FocusInput(TEXT("test"), 3);
	Type(TEXT("@tell Old Friend, how are you"));
	Key(EKeys::Enter);
	{
		const TArray<TPair<uint32, TArray<uint8>>> Tell = W.SentOf(ACEGameAction::Tell);
		if (TestEqual(TEXT("@tell in window 3 sends one Tell action"), Tell.Num(), 1))
		{
			FACEBinaryReader R(Tell[0].Value);
			TestEqual(TEXT("the Tell action carries the message"), R.ReadString16L(), FString(TEXT("how are you")));
			TestEqual(TEXT("and the recipient"), R.ReadString16L(), FString(TEXT("Old Friend")));
		}
	}
	TestEqual(TEXT("his send's source window is 3"), FPersonalNewInterface::ChatSourceWindowForTests(W.Binder), 3);
	// The Send button of window 2: the same path.
	W.Sent.Reset();
	Chat::SetInputText(TEXT("by the button"), 2);
	Scene.Paint();
	const TSharedPtr<SPersonalUIChatBody> Body2 = Chat::Body(2);
	if (TestTrue(TEXT("window 2's Send button"), Body2 && Body2->GetSend()))
	{
		Body2->GetSend()->Click();
	}
	TestTrue(TEXT("Send sends window 2's text with source window 2"), W.SentOf(ACEGameAction::Talk).Num() == 1 && Chat::InputText(2).IsEmpty()
		&& FPersonalNewInterface::ChatSourceWindowForTests(W.Binder) == 2);
	// @clear in window 2 empties only window 2.
	W.Line(TEXT("A line for every window"));
	Chat::SyncForTests();
	TestTrue(TEXT("the three open windows have lines"), Chat::Rows(0).Num() > 0 && Chat::Rows(2).Num() > 0 && Chat::Rows(3).Num() > 0);
	const int32 MainBefore = Chat::Rows(0).Num(), ThreeBefore = Chat::Rows(3).Num();
	Chat::FocusInput(TEXT("test"), 2);
	Type(TEXT("@clear"));
	Key(EKeys::Enter);
	Chat::SyncForTests();
	TestTrue(TEXT("@clear in window 2 empties window 2"), Chat::Rows(2).Num() == 0 && W.Store(2).Num() == 0);
	TestTrue(TEXT("@clear in window 2 leaves the main window and window 3"), Chat::Rows(0).Num() == MainBefore && Chat::Rows(3).Num() == ThreeBefore && RowsMatchStore(W, 0) && RowsMatchStore(W, 3));
	// @title in window 2: stored by him as before, not shown.
	Chat::FocusInput(TEXT("test"), 2);
	Type(TEXT("@title My Hunt"));
	Key(EKeys::Enter);
	Scene.Paint();
	TestEqual(TEXT("@title in window 2 is stored for window 2"), FPersonalNewInterface::ChatWindowTitle(W.Binder, 2), FString(TEXT("My Hunt")));
	TestNotEqual(TEXT("and not for window 3"), FPersonalNewInterface::ChatWindowTitle(W.Binder, 3), FString(TEXT("My Hunt")));
	TestTrue(TEXT("the title shown stays Chat Window: 2"), Body2 && Body2->GetTitle() && Body2->GetTitle()->GetText().ToString() == TEXT("Chat Window: 2"));
	// History per window.
	Chat::FocusInput(TEXT("test"), 2);
	Key(EKeys::Up);
	TestEqual(TEXT("Up in window 2 recalls window 2's last line"), Chat::InputText(2), FString(TEXT("@title My Hunt")));
	Key(EKeys::Up);
	TestEqual(TEXT("Up again: window 2's line before"), Chat::InputText(2), FString(TEXT("@clear")));
	Chat::SetInputText(FString(), 2);
	Chat::FocusInput(TEXT("test"), 3);
	Key(EKeys::Up);
	TestEqual(TEXT("Up in window 3 recalls window 3's own line"), Chat::InputText(3), FString(TEXT("@tell Old Friend, how are you")));
	Chat::SetInputText(FString(), 3);
	Chat::FocusInput(TEXT("test"), 0);
	Key(EKeys::Up);
	TestEqual(TEXT("the main window's history has none of them"), Chat::InputText(0), FString());
	// Escape leaves the input and keeps the text.
	Chat::FocusInput(TEXT("test"), 2);
	Type(TEXT("a draft"));
	Key(EKeys::Escape);
	TestTrue(TEXT("Escape in window 2's input leaves it and keeps the text"), !Chat::IsInputFocused(2) && Chat::InputText(2) == TEXT("a draft"));
	Chat::SetInputText(FString(), 2);
	// A bare /r in window 2: his prefill goes from his entry of window 2 into window 2's own input, which keeps the keyboard.
	FPersonalNewInterface::SetLastTellSenderForTests(*W.Session, 0x50000002, TEXT("Old Friend"));
	W.Sent.Reset();
	Chat::FocusInput(TEXT("test"), 2);
	Type(TEXT("/r"));
	Key(EKeys::Enter);
	TestTrue(TEXT("a bare /r in window 2: nothing sent, the prefill in window 2's input, the keyboard kept"), W.Sent.Num() == 0 && Chat::InputText(2) == TEXT("@tell Old Friend, ")
		&& Chat::IsInputFocused(2) && Chat::InputText(0).IsEmpty());
	Chat::SetInputText(FString(), 2);
	// Stay in chat on: after a send window 2's input keeps the keyboard.
	FPersonalNewInterface::SetCharacterOptions1ForTests(*W.Session, 0x00000800u);
	Chat::FocusInput(TEXT("test"), 2);
	Type(TEXT("staying"));
	Key(EKeys::Enter);
	TestTrue(TEXT("stay in chat on: window 2's input is cleared and keeps the keyboard"), Chat::InputText(2).IsEmpty() && Chat::IsInputFocused(2));
	FPersonalNewInterface::SetCharacterOptions1ForTests(*W.Session, 0);
	// A press outside the window takes the keyboard from its input.
	PersonalUIControls::HandlePressAt(FVector2D(1500.0, 950.0));
	TestFalse(TEXT("a press outside window 2 takes the keyboard from its input"), Chat::IsInputFocused(2));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The right-click list on Chat, Close, the four keys

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatListTest, "ACE.Personal.UI.Chat.List",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatListTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	FChatWorld W(TEXT("PersonalUIChatList"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	W.Show(100, Screen, FIntRect(40, 640, 700, 900));
	for (int32 N = 1; N <= 4; ++N)
	{
		W.HisNumbered[N] = FIntRect(760 + 150 * (N - 1), 80, 760 + 150 * (N - 1) + 300, 300);
	}
	// The mouse parts on a drawn desk (a real window draws its content under its own title bar, on a smaller screen); the keys below in
	// a real window.
	TUniquePtr<FChatScene> Drawn = MakeUnique<FChatScene>(DeskRoot(), Screen, false);
	FChatScene& Scene = *Drawn;
	Scene.Paint();
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(0);
	const TSharedPtr<SPersonalUIPopupAnchor> Anchor = Chat::Anchor(0);
	if (!TestTrue(TEXT("the main window's body, its Chat box and its anchor"), Body && Body->GetTarget() && Anchor))
	{
		return false;
	}
	const FIntPoint OnBox = MiddleOf(Body->GetTarget());
	// A right click on the Chat box (pressed and released on it) opens the list.
	TestTrue(TEXT("a right press on the Chat box is the box's"), Scene.Press(OnBox, EKeys::RightMouseButton) == Body->GetTarget());
	TestFalse(TEXT("the press alone opens nothing"), PersonalUIChatList::IsOpen());
	Scene.Release(OnBox, EKeys::RightMouseButton);
	Scene.Paint();
	TestTrue(TEXT("the right click opens the chat windows' list"), PersonalUIChatList::IsOpen() && !PersonalUIChatTarget::IsOpen());
	const TSharedPtr<SPersonalUIChatWindowsList> List = PersonalUIChatList::IsOpen() ? StaticCastSharedPtr<SPersonalUIChatWindowsList>(Anchor->GetPopup()) : nullptr;
	if (!TestTrue(TEXT("the list's widget"), List.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("the list is above the Chat box, 2 css px over it, its left edge on the box's"), PlaceOf(List), PlaceOf(Body->GetTarget()) - FIntPoint(0, 2 + List->GetSizePx().Y));
	const TCHAR* Captions[5] = {TEXT("Chat Window 1"), TEXT("Chat Window 2"), TEXT("Chat Window 3"), TEXT("Chat Window 4"), TEXT("Hide Chat Window Inputs")};
	for (int32 Row = 0; Row < PersonalUIChatList::NumRows; ++Row)
	{
		const TSharedPtr<SPersonalUICheck> Check = List->GetCheck(Row);
		TestTrue(FString::Printf(TEXT("row %d is the check box '%s', not checked"), Row, Captions[Row]), Check && Check->GetLabel() && Check->GetLabel()->GetText().ToString() == Captions[Row]
			&& !Check->IsChecked() && FString(PersonalUIChatList::CaptionOf(Row)) == Captions[Row]);
	}
	{
		// Where the left-click list opens: above the Chat box, 2 css px over it, its left edge on the box's; the divider between the
		// fourth window's row and the last row.
		const TArray<FIntRect> Rows = SPersonalUIChatWindowsList::RowsPx(100);
		const FIntRect Divider = SPersonalUIChatWindowsList::DividerPx(100);
		TestTrue(TEXT("the window rows are 22 css px apart; the divider is between the fourth and the last row, across the list's inside"),
			Rows.Num() == 5 && Rows[1].Min.Y - Rows[0].Min.Y == 22 && Rows[3].Min.Y - Rows[2].Min.Y == 22 && Divider.Min.Y >= Rows[3].Max.Y && Divider.Max.Y <= Rows[4].Min.Y
			&& Divider.Min.X == Rows[0].Min.X && Divider.Max.X == List->GetSizePx().X - Rows[0].Min.X && Divider.Height() == 2);
	}
	// Each window's row opens its window at once and closes it again; the check follows; the list stays open.
	for (int32 N = 1; N <= 4; ++N)
	{
		const FString At = FString::Printf(TEXT("row Chat Window %d: "), N);
		const TSharedPtr<SPersonalUICheck> Check = List->GetCheck(N - 1);
		// A click with the mouse on the check box.
		const FGeometry G = Check->GetPaintSpaceGeometry();
		const FIntPoint P(FMath::RoundToInt(G.GetAbsolutePosition().X) + 8, FMath::RoundToInt(G.GetAbsolutePosition().Y) + 8);
		TestTrue(At + TEXT("a press on the row is the check box's"), Scene.Press(P) == Check);
		Scene.Release(P);
		Scene.Paint();
		TestTrue(At + TEXT("a click opens the window at once"), Chat::IsWindowOpen(N) && Chat::IsWindowShown(N));
		TestTrue(At + TEXT("the row is checked while the window is open"), Check->IsChecked());
		TestTrue(At + TEXT("the list stays open"), PersonalUIChatList::IsOpen() && Anchor->GetPopup() == List);
		TestTrue(At + FString::Printf(TEXT("the window opens at his window's rectangle (%s; his %s; screen %d x %d)"), *Text(Desk.Rect(Chat::WindowIdOf(N))), *Text(W.HisNumbered[N].GetValue()),
			Desk.GetScreen().X, Desk.GetScreen().Y), Desk.Rect(Chat::WindowIdOf(N)) == W.HisNumbered[N].GetValue());
		for (int32 Other = 1; Other <= 4; ++Other)
		{
			TestEqual(At + FString::Printf(TEXT("window %d's state"), Other), Chat::IsWindowOpen(Other), Other == N);
		}
		Scene.Press(P);
		Scene.Release(P);
		Scene.Paint();
		TestTrue(At + TEXT("a second click closes it at once and the check follows"), !Chat::IsWindowOpen(N) && !Chat::IsWindowShown(N) && !Check->IsChecked());
		TestTrue(At + TEXT("the list still stays open"), PersonalUIChatList::IsOpen());
	}
	// The last row is the setting.
	{
		const TSharedPtr<SPersonalUICheck> Check = List->GetCheck(PersonalUIChatList::HideRow);
		Check->Click();
		TestTrue(TEXT("the last row switches Hide Chat Window Inputs on, is checked, and the list stays open"), Chat::HideInputs() && Check->IsChecked() && PersonalUIChatList::IsOpen());
		Check->Click();
		TestTrue(TEXT("and off again"), !Chat::HideInputs() && !Check->IsChecked() && PersonalUIChatList::IsOpen());
	}
	// The check follows the window whatever opens or closes it: Close on the window.
	List->GetCheck(1)->Click();
	Scene.Paint();
	TestTrue(TEXT("window 2 open by the list"), Chat::IsWindowShown(2) && List->GetCheck(1)->IsChecked());
	{
		const FIntPoint OnClose = MiddleOf(Chat::Body(2)->GetClose());
		// The press outside the list closes the list (the anchor's rule), then the click is Close's.
		PersonalUIControls::HandlePressAt(FVector2D(OnClose) + FVector2D(.5, .5));
		TestFalse(TEXT("a press outside the list closes it"), PersonalUIChatList::IsOpen());
		Scene.Paint();
		TestTrue(TEXT("the press is Close's"), Scene.Press(OnClose) == Chat::Body(2)->GetClose());
		Scene.Release(OnClose);
		Scene.Paint();
		TestTrue(TEXT("Close closes window 2"), !Chat::IsWindowOpen(2) && !Chat::IsWindowShown(2));
		TestFalse(TEXT("the list's row for window 2 is not checked any more"), PersonalUIChatList::IsChecked(1));
	}
	// A right click on the box while the list is open only closes it; Escape closes it; the left-click list is unchanged.
	PersonalUIChatList::Open();
	Scene.Paint();
	TestTrue(TEXT("the list opens again"), PersonalUIChatList::IsOpen());
	PersonalUIControls::HandlePressAt(FVector2D(OnBox) + FVector2D(.5, .5));
	Scene.Press(OnBox, EKeys::RightMouseButton);
	Scene.Release(OnBox, EKeys::RightMouseButton);
	TestFalse(TEXT("a right click on the Chat box while the list is open only closes it"), PersonalUIChatList::IsOpen());
	PersonalUIChatList::Open();
	Scene.Paint();
	TestTrue(TEXT("Escape closes the list"), PersonalUIChatList::IsOpen() && FPersonalNewInterface::HandleEscape(false) && !PersonalUIChatList::IsOpen());
	Body->GetTarget()->Click();
	Scene.Paint();
	TestTrue(TEXT("a left click still opens the destinations' list, with its 14 rows"), PersonalUIChatTarget::IsOpen() && !PersonalUIChatList::IsOpen() && PersonalUIChatTarget::Rows().Num() == 14);
	PersonalUIChatTarget::Close();

	// His four keys, with real Slate key events: each opens and closes its own window.
	Drawn.Reset();
	FChatScene Real(DeskRoot(), Screen, true);
	Real.Paint();
	BindWindowKeys();
	FSlateApplication& Slate = FSlateApplication::Get();
	auto Down = [&](FKey K) { return Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0)); };
	auto Up = [&](FKey K) { Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0)); };
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	for (int32 N = 1; N <= 4; ++N)
	{
		const FString At = FString::Printf(TEXT("the key of chat window %d: "), N);
		TestTrue(At + TEXT("bound"), ACEInputBindings::Matches(ACEInputBindings::Action(*FString::Printf(TEXT("ToggleFloatingChatWindow%d"), N)), FInputChord(WindowKey(N))));
		TestTrue(At + TEXT("taken before any widget or the game sees it"), Down(WindowKey(N)));
		Up(WindowKey(N));
		TestTrue(At + TEXT("opens the own window"), Chat::IsWindowOpen(N) && Chat::IsWindowShown(N));
		const TSharedPtr<FACEUIElement> His = W.Manager->FindElementByName(Chat::HisWindowOf(N));
		TestTrue(At + TEXT("his window stays hidden"), !His.IsValid() || !His->bVisible || FPersonalNewInterface::IsWindowReplaced(Chat::HisWindowOf(N)));
		TestTrue(At + TEXT("pressed again it is taken"), Down(WindowKey(N)));
		Up(WindowKey(N));
		TestTrue(At + TEXT("and closes the own window"), !Chat::IsWindowOpen(N) && !Chat::IsWindowShown(N));
	}
	// With the keyboard in a text the key is left alone; with the new interface off too.
	Chat::FocusInput(TEXT("test"));
	TestTrue(TEXT("the chat input has the keyboard"), Chat::IsInputFocused());
	Down(WindowKey(1));
	Up(WindowKey(1));
	TestFalse(TEXT("with the keyboard in the chat input the window key opens nothing"), Chat::IsWindowOpen(1));
	Chat::LeaveInput(TEXT("test"));
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	FPersonalNewInterface::SetActive(false);
	Down(WindowKey(1));
	Up(WindowKey(1));
	TestFalse(TEXT("the new interface off: the window key opens no own window"), Chat::IsWindowOpen(1));
	FPersonalNewInterface::SetActive(true);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Hide Chat Window Inputs

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatHideInputsTest, "ACE.Personal.UI.Chat.HideInputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatHideInputsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	FChatWorld W(TEXT("PersonalUIChatHideInputs"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {AllTypes, AllTypes, AllTypes, AllTypes, AllTypes});
	TestFalse(TEXT("off by default"), Chat::HideInputs());
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		Chat::SetHideInputs(false, TEXT("test"));
		W.Show(Step, Screen, FIntRect(40, 640, 700, 900));
		W.ShowWindow(2, FIntRect(820, 80, 1300, 360));
		for (int32 I = 0; I < 40; ++I)
		{
			W.Line(FString::Printf(TEXT("Line %d of the log"), I));
		}
		Chat::SyncForTests();
		FChatScene Scene(DeskRoot(), Screen, false);
		Scene.Paint();
		const int32 F = PersonalUIChatWidgets::FramePx(Step);
		const int32 Gap = Css(2.f, Step);
		const PersonalUIChatWidgets::FLayoutPx Shown = Chat::LastLayout(2);
		const FPersonalUIChatScroll& Scroll = Chat::Scroll(2);
		TestTrue(At + TEXT("shown: the input row is there and the log ends above it"), Chat::HasInput(2) && Shown.Input.Area() > 0 && Shown.Send.Area() > 0 && Shown.Log.Max.Y == Shown.Input.Min.Y - Gap);
		TestTrue(At + TEXT("the log is at the bottom"), Scroll.IsNeeded() && Scroll.bStick && FMath::IsNearlyEqual(Scroll.OffsetPx, float(Scroll.MaxOffset())));
		const int32 ViewShown = Scroll.ViewPx;
		const FIntRect Win = Desk.Rect(Chat::WindowIdOf(2));
		// The foot of the input's box (its text, in the middle, takes a press itself).
		const FIntPoint WhereInputWas = Win.Min + FIntPoint(Middle(Shown.Input).X, Shown.Input.Max.Y - 2);
		TestTrue(At + TEXT("shown: a press on the input row is the input's"), Scene.Press(WhereInputWas) == Chat::Body(2)->GetInputBox());
		Scene.Release(WhereInputWas);
		// On: the input row is not drawn and takes no room; the log and the scrollbar run down to the window's bottom line.
		Chat::SetHideInputs(true, TEXT("test"));
		Scene.Paint();
		const PersonalUIChatWidgets::FLayoutPx Hidden = Chat::LastLayout(2);
		TestTrue(At + TEXT("on at once: no input row"), !Chat::HasInput(2) && Hidden.Input.Area() == 0 && Hidden.Send.Area() == 0);
		TestEqual(At + TEXT("the log's bottom is at the frame's line"), Hidden.Log.Max.Y, Hidden.Size.Y - F);
		TestEqual(At + TEXT("the scrollbar runs down to the frame's line"), Hidden.Bar.Max.Y, Hidden.Size.Y - F);
		TestEqual(At + TEXT("the rows end 2 css px above it, as above the input row before"), Hidden.Text.Max.Y, Hidden.Size.Y - F - Gap);
		TestEqual(At + TEXT("the window's size did not change"), Desk.Rect(Chat::WindowIdOf(2)), Win);
		TestTrue(At + TEXT("the view grew by the input row's room"), Scroll.ViewPx == ViewShown + (Hidden.Log.Max.Y - Shown.Log.Max.Y));
		TestTrue(At + TEXT("a log that was at the bottom stays at the bottom"), Scroll.bStick && FMath::IsNearlyEqual(Scroll.OffsetPx, float(Scroll.MaxOffset())));
		const TSharedPtr<SWidget> Took = Scene.Press(WhereInputWas);
		TestTrue(At + TEXT("where the input was is the log now (a press there is not the input's or Send's)"), Took != Chat::Body(2)->GetInputBox() && Took != Chat::Body(2)->GetSend());
		Scene.Release(WhereInputWas);
		// The main window always keeps its input.
		const PersonalUIChatWidgets::FLayoutPx Main = Chat::LastLayout(0);
		TestTrue(At + TEXT("the main window keeps its input row"), Chat::HasInput(0) && Main.Input.Area() > 0 && Main.Send.Area() > 0 && Main.Target.Area() > 0);
		// Off again: the row is back and the log still at the bottom.
		Chat::SetHideInputs(false, TEXT("test"));
		Scene.Paint();
		TestTrue(At + TEXT("off again: the input row is back, the log still at the bottom"), Chat::LastLayout(2).Input == Shown.Input && Chat::LastLayout(2).Log == Shown.Log && Scroll.bStick
			&& FMath::IsNearlyEqual(Scroll.OffsetPx, float(Scroll.MaxOffset())));
	}
	// The sender's name: in a window with its input, the tell starts there; with the inputs hidden, in the main window's input.
	W.Show(100, Screen, FIntRect(40, 640, 700, 900));
	W.ShowWindow(2, FIntRect(820, 80, 1300, 360));
	Chat::SetInputText(TEXT("@clear"), 2);
	Chat::SendFromInput(TEXT("test"), 2);
	W.Line(TEXT("Hello"), ACEChatMessageType::Speech, TEXT("A Friend"));
	Chat::SyncForTests();
	FChatScene Scene(DeskRoot(), Screen, true);
	Scene.Paint();
	auto ClickName = [&]
	{
		Scene.Paint();
		const Chat::FRow& Row = Chat::Rows(2).Last();
		const TSharedPtr<SWidget> Took = Scene.Press(RowAt(Row) + FIntPoint(3, 3));
		const int32 Char = Chat::PressCharForTests(2);
		if (Took == Row.Slate)
		{
			// His click (his release with no drag; the test's scene holds no mouse capture).
			Row.Block->OnTextClicked.ExecuteIfBound();
		}
		return Took == Row.Slate ? Char : -2;
	};
	TestEqual(TEXT("inputs shown: a press on the name's first character in window 2"), ClickName(), 0);
	TestTrue(TEXT("inputs shown: the tell starts in window 2's own input, which gets the keyboard"), Chat::InputText(2) == TEXT("@tell A Friend, ") && Chat::IsInputFocused(2) && Chat::InputText(0).IsEmpty());
	Chat::SetInputText(FString(), 2);
	Chat::SetHideInputs(true, TEXT("test"));
	TestFalse(TEXT("hiding the inputs takes the keyboard from window 2's input"), Chat::IsInputFocused(2));
	TestEqual(TEXT("inputs hidden: a press on the name's first character in window 2"), ClickName(), 0);
	TestTrue(TEXT("inputs hidden: the tell is written into the main window's input, which gets the keyboard"), Chat::InputText(0) == TEXT("@tell A Friend, ") && Chat::IsInputFocused(0)
		&& Chat::InputText(2).IsEmpty() && !Chat::IsInputFocused(2));
	Chat::FocusInput(TEXT("test"), 2);
	TestFalse(TEXT("a hidden input cannot take the keyboard"), Chat::IsInputFocused(2));
	Chat::LeaveInput(TEXT("test"), 0);
	// Saved per computer with the other interface options, and read again at a start.
	bool bStored = false;
	TestTrue(TEXT("saved in [Personal.UI] HideChatWindowInputs"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("HideChatWindowInputs"), bStored, GGameUserSettingsIni) && bStored);
	Chat::ResetForTests();
	TestTrue(TEXT("read again after a start"), Chat::HideInputs());
	Chat::SetHideInputs(false, TEXT("test"));
	TestTrue(TEXT("off is saved too"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("HideChatWindowInputs"), bStored, GGameUserSettingsIni) && !bStored);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Minimize

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatMinimizeTest, "ACE.Personal.UI.Chat.Minimize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatMinimizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	FChatWorld W(TEXT("PersonalUIChatMinimize"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	PersonalUIWindows::SetOptionsSource(nullptr);
	Desk.Options = FPersonalUIDeskOptions();
	const FIntPoint Screen(1600, 1000);
	// The main window and chat window 2 get everything; chat window 3 (closed) is the only one that gets Magic.
	const uint64 NoMagic = AllTypes & ~TypeBit(ACEChatMessageType::Magic);
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {NoMagic, 0, NoMagic, TypeBit(ACEChatMessageType::Magic), 0});
	BindWindowKeys();

	// The Minimize button and the small frame's place and size, at each step.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		const FIntRect Start(40, 600, 700, 860);
		W.Show(Step, Screen, Start);
		FChatScene Scene(DeskRoot(), Screen, false);
		Scene.Paint();
		const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(0);
		const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(0);
		const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
		const int32 Between = PersonalUISizes::Px(PersonalUISizes::ESize::Space2, Step);
		if (!TestTrue(At + TEXT("the main window's Minimize button"), Body && Body->GetMinimize() && Body->GetExpand()))
		{
			return false;
		}
		TestEqual(At + TEXT("Minimize is the 24 css px window button at the left of the expand button, with the window buttons' gap"), L.Minimize,
			FIntRect(L.Expand.Min.X - Between - Button, L.Expand.Min.Y, L.Expand.Min.X - Between, L.Expand.Max.Y));
		TestTrue(At + TEXT("its sign is the minimize sign's bar"), Body->GetMinimize()->GetPieceName() == FName(TEXT("winbtn_minimize")));
		TestTrue(At + TEXT("a press on it is the button's"), Scene.Press(Start.Min + Middle(L.Minimize)) == Body->GetMinimize());
		Scene.Release(Start.Min + Middle(L.Minimize));
		Scene.Paint();
		TestTrue(At + TEXT("a click on Minimize hides the main window and shows the small frame"), Chat::IsMinimized() && !Chat::IsWindowShown(0) && PersonalUIWindows::IsOpen(Chat::MinimizedId));
		const int32 Side = 2 * Css(4.f, Step) + Button;
		TestEqual(At + TEXT("the small frame's side: the window button with 4 css px around it"), Chat::MinimizedSidePx(Step), Side);
		TestEqual(At + TEXT("the small frame is at the bottom left corner of the main window's rectangle"), Desk.Rect(Chat::MinimizedId), FIntRect(Start.Min.X, Start.Max.Y - Side, Start.Min.X + Side, Start.Max.Y));
		TestEqual(At + TEXT("its button is 4 css px in"), SPersonalUIChatMinimized::ButtonPx(Step), FIntRect(Css(4.f, Step), Css(4.f, Step), Css(4.f, Step) + Button, Css(4.f, Step) + Button));
		if (Step == 100)
		{
			TestEqual(TEXT("100%: 32 by 32 px"), Desk.Rect(Chat::MinimizedId).Size(), FIntPoint(32, 32));
		}
		Chat::SetMinimized(false, TEXT("test"));
	}

	// At 100%, with chat window 2 open, in a real window (the keyboard). Its desk is a little smaller than the screen asked for (the
	// window's own title bar and border), so the places are taken from the desk as it is there.
	W.Show(100, Screen, FIntRect(40, 600, 700, 860));
	W.ShowWindow(2, FIntRect(820, 80, 1300, 360));
	FChatScene Scene(DeskRoot(), Screen, true);
	Scene.Paint();
	const FIntRect Start = Desk.Rect(Chat::WindowId);
	const FIntRect SmallFrame(Start.Min.X, Start.Max.Y - 32, Start.Min.X + 32, Start.Max.Y);
	FSlateApplication& Slate = FSlateApplication::Get();
	auto Down = [&](FKey K) { return Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0)); };
	auto Up = [&](FKey K) { Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0)); };
	auto Char = [&](TCHAR C) { Slate.ProcessKeyCharEvent(FCharacterEvent(C, FModifierKeysState(), 0, false)); };
	auto Minimize = [&]
	{
		Chat::SetInputText(FString(), 0);
		Chat::LeaveInput(TEXT("test"), 0);
		Slate.ClearKeyboardFocus(EFocusCause::Cleared);
		Scene.Paint();
		// The chat body can be hidden (a key that did not bring the windows back): the step fails, the test goes on.
		const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(0);
		if (Chat::IsMinimized() || !Chat::IsWindowShown(0) || !Body || !Body->GetMinimize())
		{
			return false;
		}
		const FIntPoint On = MiddleOf(Body->GetMinimize());
		Scene.Press(On);
		Scene.Release(On);
		Scene.Paint();
		return Chat::IsMinimized();
	};
	auto Button = []() -> TSharedPtr<SPersonalUIChatPieceButton>
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Chat::MinimizedId);
		const TSharedPtr<SWidget> Content = Frame ? Frame->GetContent() : nullptr;
		return Content && Content->GetType() == FName(TEXT("SPersonalUIChatMinimized")) ? StaticCastSharedPtr<SPersonalUIChatMinimized>(Content)->GetButton() : nullptr;
	};
	Chat::FocusInput(TEXT("test"), 0);
	TestTrue(TEXT("the main input has the keyboard before the press"), Chat::IsInputFocused(0));
	Scene.Paint();
	{
		const FIntPoint On = MiddleOf(Chat::Body(0)->GetMinimize());
		Scene.Press(On);
		Scene.Release(On);
		Scene.Paint();
	}
	TestTrue(TEXT("a press on Minimize hides every chat window: the main one and the open chat window 2"), Chat::IsMinimized() && !Chat::IsWindowShown(0) && !Chat::IsWindowShown(2));
	TestTrue(TEXT("window 2 is still open by its state"), Chat::IsWindowOpen(2));
	TestFalse(TEXT("the hidden main input does not keep the keyboard"), Chat::IsInputFocused(0));
	TestTrue(TEXT("the own chat is still in place (the chat keys are its own)"), Chat::IsShown());
	if (!TestTrue(TEXT("the small frame's button"), Button().IsValid()))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("the small frame at the main window's bottom left: 32 by 32 px (%s; the main window's place %s)"), *Text(Desk.Rect(Chat::MinimizedId)), *Text(Start)),
		Desk.Rect(Chat::MinimizedId) == SmallFrame);
	TestTrue(TEXT("unlit: the sign is the window buttons' sign color"), !Chat::IsMinimizedLit() && Button()->GetSignColor() == PersonalUIChatWidgets::ArrowColor());
	// It does not move or size by itself, with the key or without.
	{
		const FPersonalUIWindowSpec* Spec = Desk.FindSpec(Chat::MinimizedId);
		TestTrue(TEXT("the small frame is an on-screen piece its owner places, not saved, not sized"), Spec && Spec->bFixed && Spec->bHud && Spec->bNoEscape && Spec->bOwnSave
			&& Spec->Resize == EPersonalUIResize::None && !Spec->bSnaps);
		for (const bool bKey : {false, true})
		{
			Desk.Options.bQuickShow = bKey;
			Desk.Options.bUiLocked = !bKey;
			Scene.Paint();
			TestFalse(TEXT("the small frame cannot be moved or sized"), Desk.CanManipulate(Chat::MinimizedId));
			const FIntPoint OnFrame = PlaceOf(Button()) - FIntPoint(3, 3);
			Scene.Press(OnFrame);
			TestFalse(TEXT("a press on its frame starts no drag"), Desk.IsDragging());
			Scene.Release(OnFrame);
		}
		Desk.Options = FPersonalUIDeskOptions();
		TestEqual(TEXT("it is where it was"), Desk.Rect(Chat::MinimizedId), SmallFrame);
	}
	// Lines keep arriving while minimized. A line for a closed window does not light the sign; one for a window that was showing does.
	const int32 MainBefore = Chat::Feed(0).Lines.Num(), TwoBefore = Chat::Feed(2).Lines.Num();
	W.Line(TEXT("You cast a spell only window 3 would show"), ACEChatMessageType::Magic);
	Chat::SyncForTests();
	Scene.Paint();
	TestFalse(TEXT("a line for a window that was not showing leaves the sign unlit"), Chat::IsMinimizedLit());
	W.Line(TEXT("A line while minimized"));
	Chat::SyncForTests();
	Scene.Paint();
	TestTrue(TEXT("a line for a window that was showing lights the sign"), Chat::IsMinimizedLit());
	TestTrue(TEXT("lit: the sign is #3CC850"), Button()->GetSignColor() == FLinearColor::FromSRGBColor(FColor(0x3C, 0xC8, 0x50)));
	TestTrue(TEXT("nothing is lost: the line is in the main window's and window 2's lines"), Chat::Feed(0).Lines.Num() == MainBefore + 1 && Chat::Feed(2).Lines.Num() == TwoBefore + 1
		&& RowsMatchStore(W, 0) && RowsMatchStore(W, 2));
	// The button brings back every window that was showing.
	const FIntPoint OnButton = MiddleOf(Button());
	TestTrue(TEXT("a press on the small frame's button is the button's"), Scene.Press(OnButton) == Button());
	Scene.Release(OnButton);
	Scene.Paint();
	TestTrue(TEXT("the button brings back the main window and chat window 2"), !Chat::IsMinimized() && Chat::IsWindowShown(0) && Chat::IsWindowShown(2) && !PersonalUIWindows::IsOpen(Chat::MinimizedId));
	TestTrue(TEXT("no closed window is opened by it"), !Chat::IsWindowOpen(1) && !Chat::IsWindowOpen(3) && !Chat::IsWindowOpen(4));
	TestFalse(TEXT("the sign is unlit after the return"), Chat::IsMinimizedLit());
	TestEqual(TEXT("the main window is where it was"), Desk.Rect(Chat::WindowId), Start);
	TestFalse(TEXT("the button alone does not put the cursor in the input"), Chat::IsInputFocused(0));
	TestTrue(TEXT("the line that came while minimized shows"), Chat::Rows(0).Num() == MainBefore + 1 && Chat::Rows(0).Last().Block->GetText().ToString().Contains(TEXT("while minimized")));
	// Unlit again at the next minimize.
	TestTrue(TEXT("minimized again"), Minimize());
	TestTrue(TEXT("the sign starts unlit"), !Chat::IsMinimizedLit() && Button() && Button()->GetSignColor() == PersonalUIChatWidgets::ArrowColor());
	// The Begin chat key (Enter only since his v168; / is Closest player): the windows come back, the cursor in the main input.
	TestTrue(TEXT("Enter (Begin chat) is taken while minimized"), Down(EKeys::Enter));
	Up(EKeys::Enter);
	TestTrue(TEXT("Enter brings the windows back with the cursor in the main input; nothing is sent"), !Chat::IsMinimized() && Chat::IsWindowShown(0) && Chat::IsWindowShown(2)
		&& Chat::IsInputFocused(0) && W.Sent.Num() == 0);
	Char(TEXT('/'));
	TestEqual(TEXT("a character typed next lands in the main input"), Chat::InputText(0), FString(TEXT("/")));
	// Toggle Chat Entry.
	TestTrue(TEXT("minimized again"), Minimize());
	TestTrue(TEXT("Toggle Chat Entry is taken while minimized"), Down(EKeys::Tab));
	Up(EKeys::Tab);
	TestTrue(TEXT("Toggle Chat Entry brings the windows back with the cursor in the main input"), !Chat::IsMinimized() && Chat::IsWindowShown(0) && Chat::IsInputFocused(0));
	// Send Tell from the Friends page (a call that focuses the own main input).
	TestTrue(TEXT("minimized again"), Minimize());
	TestTrue(TEXT("Send Tell is taken while minimized"), FPersonalNewInterface::StartTell(W.Binder, TEXT("@tell Bob, ")));
	TestTrue(TEXT("Send Tell brings the windows back, fills the main input and gives it the keyboard"), !Chat::IsMinimized() && Chat::IsWindowShown(0) && Chat::InputText(0) == TEXT("@tell Bob, ")
		&& Chat::IsInputFocused(0) && FPersonalNewInterface::ChatInputForTests(W.Binder).IsEmpty());
	// A chat window key while minimized: the windows come back and that window opens.
	TestTrue(TEXT("minimized again"), Minimize());
	TestTrue(TEXT("the key of chat window 3 is taken while minimized"), Down(WindowKey(3)));
	Up(WindowKey(3));
	TestTrue(TEXT("it brings the windows back and opens window 3"), !Chat::IsMinimized() && Chat::IsWindowShown(0) && Chat::IsWindowShown(2) && Chat::IsWindowOpen(3) && Chat::IsWindowShown(3));
	TestFalse(TEXT("a window key does not put the cursor in the input"), Chat::IsInputFocused(0));
	// The key of a window that is open already: the windows come back and it stays open.
	TestTrue(TEXT("minimized again"), Minimize());
	Down(WindowKey(2));
	Up(WindowKey(2));
	TestTrue(TEXT("the key of an open window while minimized brings the windows back and leaves it open"), !Chat::IsMinimized() && Chat::IsWindowOpen(2) && Chat::IsWindowShown(2));
	// The expand button and the expanded state work as before.
	Scene.Paint();
	Chat::ToggleExpanded(TEXT("test"));
	const FIntRect Expanded = Desk.Rect(Chat::WindowId);
	TestTrue(TEXT("the expand button still expands"), Chat::IsExpanded() && Expanded.Height() > Start.Height());
	TestTrue(TEXT("minimized while expanded"), Minimize());
	TestEqual(TEXT("the small frame follows the main window's place as it is"), Desk.Rect(Chat::MinimizedId), FIntRect(Expanded.Min.X, Expanded.Max.Y - 32, Expanded.Min.X + 32, Expanded.Max.Y));
	Chat::SetMinimized(false, TEXT("test"));
	Scene.Paint();
	TestTrue(TEXT("back: still expanded, in the same place"), Chat::IsExpanded() && Desk.Rect(Chat::WindowId) == Expanded);
	Chat::ToggleExpanded(TEXT("test"));
	TestTrue(FString::Printf(TEXT("the second press restores as before (%s)"), *Text(Desk.Rect(Chat::WindowId))), !Chat::IsExpanded() && Desk.Rect(Chat::WindowId) == Start);

	// The states are kept per character, across a save and a load.
	PersonalUIHud::SetCharacterForTests(TEXT("testserver/one"));
	Chat::SyncForTests();
	TestTrue(TEXT("a character with nothing kept: no chat window open, not minimized"), !Chat::IsMinimized() && !Chat::IsWindowOpen(2) && !Chat::IsWindowOpen(3) && !Chat::IsWindowShown(2));
	Chat::SetWindowOpen(2, true, TEXT("test"));
	Chat::SetWindowOpen(4, true, TEXT("test"));
	Chat::SetMinimized(true, TEXT("test"));
	Chat::SyncForTests();
	FString File;
	TestTrue(TEXT("UIHud.json holds the character's open chat windows and minimized"), FFileHelper::LoadFileToString(File, *W.HudPath) && File.Contains(TEXT("testserver/one"))
		&& File.Contains(TEXT("ChatWindows")) && File.Contains(TEXT("ChatMinimized")));
	PersonalUIHud::SetCharacterForTests(TEXT("testserver/two"));
	Chat::SyncForTests();
	TestTrue(TEXT("another character has its own state: nothing open, not minimized"), !Chat::IsMinimized() && !Chat::IsWindowOpen(2) && !Chat::IsWindowOpen(4) && Chat::IsWindowShown(0)
		&& !Chat::IsWindowShown(2));
	Chat::SetWindowOpen(1, true, TEXT("test"));
	// A start: everything forgotten, the file read again.
	Chat::ResetForTests();
	PersonalUIHud::ReloadForTests();
	Chat::SyncForTests();
	TestTrue(TEXT("after a start, before the character is known: nothing open, not minimized"), !Chat::IsMinimized() && !Chat::IsWindowOpen(1) && !Chat::IsWindowOpen(2));
	PersonalUIHud::SetCharacterForTests(TEXT("testserver/one"));
	Chat::SyncForTests();
	TestTrue(TEXT("loaded: the first character is minimized, with chat windows 2 and 4 open by their state"), Chat::IsMinimized() && Chat::IsWindowOpen(2) && Chat::IsWindowOpen(4)
		&& !Chat::IsWindowOpen(1) && !Chat::IsWindowOpen(3));
	TestTrue(TEXT("loaded: no chat window shows, the small frame does"), !Chat::IsWindowShown(0) && !Chat::IsWindowShown(2) && !Chat::IsWindowShown(4) && PersonalUIWindows::IsOpen(Chat::MinimizedId));
	Chat::SetMinimized(false, TEXT("test"));
	Chat::SyncForTests();
	TestTrue(TEXT("back: the main window and chat windows 2 and 4 show"), Chat::IsWindowShown(0) && Chat::IsWindowShown(2) && Chat::IsWindowShown(4) && !Chat::IsWindowShown(1));
	PersonalUIHud::SetCharacterForTests(TEXT("testserver/two"));
	Chat::SyncForTests();
	TestTrue(TEXT("loaded: the second character has chat window 1 open only"), !Chat::IsMinimized() && Chat::IsWindowOpen(1) && Chat::IsWindowShown(1) && !Chat::IsWindowOpen(2)
		&& !Chat::IsWindowShown(2) && !Chat::IsWindowShown(4));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The key-only move on a chat window

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatWindowMoveSizeTest, "ACE.Personal.UI.Chat.WindowMoveSize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatWindowMoveSizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	FChatWorld W(TEXT("PersonalUIChatWindowMoveSize"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	PersonalUIWindows::SetOptionsSource(nullptr);
	const FIntPoint Screen(1600, 1000);
	const TCHAR* Id = Chat::WindowIdOf(2);
	// Plan 48: 120 is the largest step (it was 140).
	for (const int32 Step : {100, 120})
	{
		const FString S = FString::Printf(TEXT("%d%%: "), Step);
		Desk.Options = FPersonalUIDeskOptions();
		W.Show(Step, Screen, FIntRect(40, 640, 700, 900));
		W.ShowWindow(2, FIntRect(700, 150, 1300, 520));
		FChatScene Scene(DeskRoot(), Screen, false);
		Scene.Paint();
		const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(2);
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id);
		const FPersonalUIWindowSpec* Spec = Desk.FindSpec(Id);
		if (!TestTrue(S + TEXT("chat window 2, its body and its catcher"), Body.IsValid() && Frame.IsValid() && Frame->GetKeyCatcher().IsValid() && Spec))
		{
			return false;
		}
		TestTrue(S + TEXT("a chat window is one moved only with the key"), Spec->bKeyOnly);
		const FIntRect Win = Desk.Rect(Id);
		const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(2);
		const int32 Band = Desk.KeyBandPx();
		TestEqual(S + TEXT("the edge band is 16 css px"), Band, Css(16.f, Step));
		// On the title bar: under the top band (the bar is 24 css px high, the band 16 from the window's top edge), and inside the band.
		const FIntPoint OnTitle(Win.Width() / 2, L.TitleBar.Max.Y - 3);
		const FIntPoint OnTitleBand(Win.Width() / 2, L.TitleBar.Min.Y + 2);
		const FIntPoint OnClose = Middle(L.Close);
		const FIntPoint OnInput(Middle(L.Input).X, L.Input.Max.Y - 2);
		TestTrue(S + TEXT("the places: on the title bar under the band, and on it inside the band"), OnTitle.Y >= Band && OnTitle.Y < L.TitleBar.Max.Y && OnTitleBand.Y < Band);
		// Without the key, the UI locked and unlocked: a plain drag on the title bar does not move it.
		for (const bool bLocked : {true, false})
		{
			const FString At = S + (bLocked ? TEXT("UI locked, no key: ") : TEXT("UI unlocked, no key: "));
			Desk.Options.bUiLocked = bLocked;
			Desk.Options.bQuickShow = false;
			Scene.Paint();
			TestFalse(At + TEXT("the window cannot be moved or sized"), Desk.CanManipulate(Id));
			TestTrue(At + TEXT("the catcher is away"), Frame->GetKeyCatcher()->GetVisibility() == EVisibility::Collapsed);
			Scene.Press(Win.Min + OnTitle);
			TestFalse(At + TEXT("a press on the title bar starts no move"), Desk.IsDragging());
			Desk.DragTo(FIntPoint(40, 30), true);
			Scene.Release(Win.Min + OnTitle + FIntPoint(40, 30));
			TestEqual(At + TEXT("a plain drag on the title bar does not move the window"), Desk.Rect(Id), Win);
			Scene.Press(Win.Min + FIntPoint(1, Win.Height() / 2));
			TestFalse(At + TEXT("a press on the frame's edge sizes nothing"), Desk.IsDragging());
			Scene.Release(Win.Min + FIntPoint(1, Win.Height() / 2));
			TestTrue(At + TEXT("a press on Close is Close's"), Scene.Press(Win.Min + OnClose) == Body->GetClose() && !Desk.IsDragging());
			Scene.Release(Win.Min + FIntPoint(-50, -50));
			TestTrue(At + TEXT("a press on the input is the input's"), Scene.Press(Win.Min + OnInput) == Body->GetInputBox() && !Desk.IsDragging());
			Scene.Release(Win.Min + OnInput);
			TestTrue(At + TEXT("the window is still open and where it was"), Chat::IsWindowShown(2) && Desk.Rect(Id) == Win);
		}
		// With the key held: the title bar moves the window like any other part; within 16 css px of an edge it sizes.
		Desk.Options.bUiLocked = true;
		Desk.Options.bQuickShow = true;
		Scene.Paint();
		TestTrue(S + TEXT("key held: the window can be moved and sized, the catcher lies over the content"), Desk.CanManipulate(Id) && Frame->GetKeyCatcher()->GetVisibility() == EVisibility::Visible);
		TestEqual(S + TEXT("key held: the title bar under the band is the move zone"), int32(Desk.ZoneAt(Id, OnTitle)), int32(EPersonalUIZone::Move));
		TestEqual(S + TEXT("key held: the title bar inside the band sizes from the top"), int32(Desk.ZoneAt(Id, OnTitleBand)), int32(EPersonalUIZone::Top));
		TestEqual(S + TEXT("key held: Close's place within the corner's bands sizes from the corner"), int32(Desk.ZoneAt(Id, FIntPoint(Win.Width() - 3, 3))), int32(EPersonalUIZone::TopRight));
		TestTrue(S + TEXT("key held: a press on the title bar is the frame window's"), Scene.Press(Win.Min + OnTitle) == Frame);
		TestTrue(S + TEXT("key held: it starts a move"), Desk.IsDragging() && Desk.GetDragZone() == EPersonalUIZone::Move);
		Desk.DragTo(FIntPoint(40, 30), true);
		Scene.Release(Win.Min + OnTitle + FIntPoint(40, 30));
		TestEqual(S + TEXT("key held: a drag on the title bar moves the window"), Desk.Rect(Id), FIntRect(Win.Min + FIntPoint(40, 30), Win.Max + FIntPoint(40, 30)));
		const FIntRect Moved = Desk.Rect(Id);
		Scene.Paint();
		TestTrue(S + TEXT("key held: a press on Close is the frame window's (Close does not act)"), Scene.Press(Moved.Min + FIntPoint(Moved.Width() - Band - 4, Band + 2)) == Frame);
		Scene.Release(Moved.Min + FIntPoint(Moved.Width() - Band - 4, Band + 2));
		TestTrue(S + TEXT("key held: the window is still open"), Chat::IsWindowShown(2));
		// A drag within 16 css px of an edge sizes it from that edge; of the bottom edge too, the input row included.
		Scene.Paint();
		Scene.Press(Moved.Min + FIntPoint(Band - 1, Moved.Height() / 2));
		TestTrue(S + TEXT("key held: within 16 css px of the left edge it sizes from the left"), Desk.IsDragging() && Desk.GetDragZone() == EPersonalUIZone::Left);
		Desk.DragTo(FIntPoint(-50, 0), true);
		Scene.Release(Moved.Min + FIntPoint(Band - 51, Moved.Height() / 2));
		TestEqual(S + TEXT("key held: the drag sizes the window from its left edge"), Desk.Rect(Id), FIntRect(Moved.Min.X - 50, Moved.Min.Y, Moved.Max.X, Moved.Max.Y));
		const FIntRect Sized = Desk.Rect(Id);
		Scene.Paint();
		Scene.Press(Sized.Min + FIntPoint(Sized.Width() / 2, Sized.Height() - Band));
		TestTrue(S + TEXT("key held: within 16 css px of the bottom edge it sizes from the bottom"), Desk.IsDragging() && Desk.GetDragZone() == EPersonalUIZone::Bottom);
		Desk.DragTo(FIntPoint(0, 60), true);
		Scene.Release(Sized.Min + FIntPoint(Sized.Width() / 2, Sized.Height() - Band + 60));
		TestEqual(S + TEXT("key held: the drag sizes the window from its bottom edge"), Desk.Rect(Id), FIntRect(Sized.Min.X, Sized.Min.Y, Sized.Max.X, Sized.Max.Y + 60));
		Scene.Paint();
		Scene.Press(Desk.Rect(Id).Min + FIntPoint(Band, Band));
		TestTrue(S + TEXT("key held: just inside both bands it moves"), Desk.IsDragging() && Desk.GetDragZone() == EPersonalUIZone::Move);
		Scene.Release(Desk.Rect(Id).Min + FIntPoint(Band, Band));
		// The smallest size, and the place saved in the windows' file.
		const FIntRect Before = Desk.Rect(Id);
		Scene.Paint();
		Scene.Press(Before.Min + FIntPoint(Before.Width() - 2, Before.Height() - 2));
		Desk.DragTo(FIntPoint(-3000, -3000), true);
		Scene.Release(Before.Min);
		const int32 F2 = 2 * PersonalUIChatWidgets::FramePx(Step);
		TestEqual(S + TEXT("sized past its smallest size: the smallest size holds (the main window's, with the title bar and its line)"), Desk.Rect(Id).Size(),
			FIntPoint(Css(260.f, Step) + F2, Css(96.f + 25.f, Step) + F2));
		const FPersonalUIWindowSaved* Saved = Desk.FindSaved(Id);
		TestTrue(S + TEXT("the place and the size are saved"), Saved && Saved->bHasPlace && Saved->bHasSize);
		PersonalUIWindows::Save();
		FString File;
		TestTrue(S + TEXT("in UIWindows.json, under the window's id"), FFileHelper::LoadFileToString(File, *W.WindowsPath) && File.Contains(TEXT("\"Chat2\"")) && File.Contains(TEXT("\"Chat\"")));
		TestFalse(S + TEXT("the minimized frame is not in the file"), File.Contains(TEXT("ChatMin")));
		Desk.Options.bQuickShow = false;
		Scene.Paint();
		TestTrue(S + TEXT("the key let go: the catcher is away again"), Frame->GetKeyCatcher()->GetVisibility() == EVisibility::Collapsed);
		// Closed and opened again: where it was left (the saved place, not his rectangle again).
		const FIntRect Left = Desk.Rect(Id);
		Chat::SetWindowOpen(2, false, TEXT("test"));
		Chat::SetWindowOpen(2, true, TEXT("test"));
		Chat::SyncForTests();
		TestEqual(S + TEXT("closed and opened again: where it was left"), Desk.Rect(Id), Left);
	}
	Desk.Options = FPersonalUIDeskOptions();
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The copy menu on a line

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatCopyMenuTest, "ACE.Personal.UI.Chat.CopyMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatCopyMenuTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	FChatWorld W(TEXT("PersonalUIChatCopyMenu"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	// Chat window 2 shows the tells only.
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {AllTypes, 0, TypeBit(ACEChatMessageType::Tell), 0, 0});
	W.Show(100, Screen, FIntRect(40, 600, 700, 900));
	W.ShowWindow(2, FIntRect(820, 80, 1300, 360));
	W.Line(TEXT("First line of the log"));
	W.Line(TEXT("Second line of the log"));
	W.Line(TEXT("Meet me at the lifestone."), ACEChatMessageType::Tell, TEXT("Old Friend"));
	Chat::SyncForTests();
	FChatScene Scene(DeskRoot(), Screen, false);
	Scene.Paint();
	const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(0);
	const TSharedPtr<SPersonalUIPopupAnchor> Anchor = Chat::Anchor(0);
	if (!TestTrue(TEXT("the main window's log with three rows, window 2's with one"), Body && Body->GetLog() && Anchor && Chat::Rows(0).Num() == 3 && Chat::Rows(2).Num() == 1))
	{
		return false;
	}
	const FString First = Chat::Feed(0).Lines[0].Text, Second = Chat::Feed(0).Lines[1].Text, Third = Chat::Feed(0).Lines[2].Text;
	const FString All = First + TEXT("\r\n") + Second + TEXT("\r\n") + Third;
	TestEqual(TEXT("his copy-all text of the main window is its three lines"), Chat::Rows(0)[0].Block->GetCopyAllText(), All);
	auto MenuCaptions = [&](const TSharedPtr<SPersonalUIPopupAnchor>& A)
	{
		TArray<FString> Out;
		if (A && A->IsMenuOpen() && A->GetPopup() && A->GetPopup()->GetType() == FName(TEXT("SPersonalUIMenu")))
		{
			for (const FPersonalUIMenuItem& Item : StaticCastSharedPtr<SPersonalUIMenu>(A->GetPopup())->GetItems())
			{
				Out.Add(Item.Text);
			}
		}
		return Out;
	};
	// A right press on the second row, with nothing selected: his two rows, in his order, in the own menu; his engine menu stays shut.
	SetClipboard(TEXT("kept from before"));
	const FIntPoint OnSecond = RowAt(Chat::Rows(0)[1]) + FIntPoint(20, 3);
	TestTrue(TEXT("a right press on a row is taken by the own log on its way down (his row does not get it)"), Scene.Press(OnSecond, EKeys::RightMouseButton) == Body->GetLog());
	Scene.Paint();
	TestTrue(TEXT("the copy menu is open, in the own menu"), Chat::IsRowMenuOpen() && Anchor->GetPopup() && Anchor->GetPopup()->GetType() == FName(TEXT("SPersonalUIMenu")));
	TestFalse(TEXT("no engine menu opened"), FSlateApplication::Get().AnyMenusVisible());
	TestTrue(TEXT("nothing selected: his rows are Copy message and Copy chat window"), MenuCaptions(Anchor) == TArray<FString>({TEXT("Copy Message"), TEXT("Copy Chat Window")}));
	TestEqual(TEXT("opening the menu leaves the clipboard alone"), Clipboard(), FString(TEXT("kept from before")));
	{
		// The menu's top left is at the pointer.
		const FGeometry G = Anchor->GetPopup()->GetPaintSpaceGeometry();
		TestTrue(TEXT("the menu opens at the pointer"), FMath::Abs(G.GetAbsolutePosition().X - (OnSecond.X + .5)) <= 1.5 && FMath::Abs(G.GetAbsolutePosition().Y - (OnSecond.Y + .5)) <= 1.5);
	}
	TestTrue(TEXT("Copy message is picked"), Chat::PickRowMenuForTests(TEXT("Copy Message")));
	TestEqual(TEXT("Copy message puts the row's line on the clipboard"), Clipboard(), Second);
	TestFalse(TEXT("a pick closes the menu"), Chat::IsRowMenuOpen());
	Scene.Paint();
	Scene.Press(OnSecond, EKeys::RightMouseButton);
	TestTrue(TEXT("Copy chat window is picked"), Chat::PickRowMenuForTests(TEXT("Copy Chat Window")));
	TestEqual(TEXT("Copy chat window puts all lines of that window on the clipboard (his GetCopyAllText)"), Clipboard(), All);
	// With a selection (his double click selects a word): Copy selection is first and copies it; the clipboard's text is kept until a pick.
	Scene.Paint();
	const Chat::FRow& Row0 = Chat::Rows(0)[0];
	const FIntPoint OnFirst = RowAt(Row0) + FIntPoint(3, 3);
	TestTrue(TEXT("a left press on the first row is his row's"), Scene.Press(OnFirst) == Row0.Slate);
	Scene.Release(OnFirst);
	Row0.Slate->OnMouseButtonDoubleClick(Row0.Slate->GetPaintSpaceGeometry(), FChatScene::Event(OnFirst, EKeys::LeftMouseButton, true));
	FString Word;
	First.Split(TEXT(" "), &Word, nullptr);
	SetClipboard(TEXT("kept from before"));
	Scene.Paint();
	Scene.Press(OnSecond, EKeys::RightMouseButton);
	Scene.Paint();
	TestTrue(TEXT("with a selection: his three rows, Copy selection first"), MenuCaptions(Anchor) == TArray<FString>({TEXT("Copy Selection"), TEXT("Copy Message"), TEXT("Copy Chat Window")}));
	TestEqual(TEXT("asking for the selection puts the clipboard's text back"), Clipboard(), FString(TEXT("kept from before")));
	TestTrue(TEXT("Copy selection is picked"), Chat::PickRowMenuForTests(TEXT("Copy Selection")));
	TestEqual(TEXT("Copy selection puts the selected word on the clipboard"), Clipboard(), Word);
	// The selection cleared (a plain left press): two rows again.
	Scene.Paint();
	Scene.Press(OnFirst);
	Scene.Release(OnFirst);
	Scene.Paint();
	Scene.Press(OnSecond, EKeys::RightMouseButton);
	Scene.Paint();
	TestTrue(TEXT("the selection cleared: two rows again"), MenuCaptions(Anchor) == TArray<FString>({TEXT("Copy Message"), TEXT("Copy Chat Window")}));
	// A press outside closes the menu.
	PersonalUIControls::HandlePressAt(FVector2D(1500.0, 950.0));
	TestFalse(TEXT("a press outside closes the menu"), Chat::IsRowMenuOpen());
	// Off the rows (the log's empty part) no menu opens.
	Scene.Paint();
	const FIntRect Win = Desk.Rect(Chat::WindowId);
	const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(0);
	Scene.Press(Win.Min + FIntPoint(L.Text.Min.X + 20, L.Text.Max.Y - 4), EKeys::RightMouseButton);
	TestFalse(TEXT("a right press on the log's empty part opens no menu"), Chat::IsRowMenuOpen() || FSlateApplication::Get().AnyMenusVisible());
	// A chat window's own menu: all lines of that window.
	Scene.Paint();
	const TSharedPtr<SPersonalUIPopupAnchor> Anchor2 = Chat::Anchor(2);
	const FIntPoint OnTell = RowAt(Chat::Rows(2)[0]) + FIntPoint(20, 3);
	TestTrue(TEXT("a right press on window 2's row is taken by window 2's log"), Chat::Body(2) && Scene.Press(OnTell, EKeys::RightMouseButton) == Chat::Body(2)->GetLog());
	Scene.Paint();
	TestTrue(TEXT("window 2's copy menu is open on window 2"), Chat::IsRowMenuOpen() && Anchor2 && Anchor2->IsMenuOpen() && !Anchor->IsMenuOpen());
	TestTrue(TEXT("window 2's rows: Copy message and Copy chat window"), MenuCaptions(Anchor2) == TArray<FString>({TEXT("Copy Message"), TEXT("Copy Chat Window")}));
	TestTrue(TEXT("Copy chat window is picked in window 2"), Chat::PickRowMenuForTests(TEXT("Copy Chat Window")));
	TestEqual(TEXT("it puts window 2's lines only on the clipboard"), Clipboard(), Third);
	TestTrue(TEXT("the captions asked for a row are the menu's"), Chat::RowMenuCaptions(2, 0) == TArray<FString>({TEXT("Copy Message"), TEXT("Copy Chat Window")}));
	// Closing the window closes its menu.
	Scene.Paint();
	Scene.Press(OnTell, EKeys::RightMouseButton);
	TestTrue(TEXT("the menu is open again"), Chat::IsRowMenuOpen());
	Chat::SetWindowOpen(2, false, TEXT("test"));
	TestFalse(TEXT("closing the window closes its menu"), Chat::IsRowMenuOpen() || Anchor2->IsMenuOpen());
	FPlatformApplicationMisc::ClipboardCopy(TEXT(""));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The pictures at every step

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatWindowPicturesTest, "ACE.Personal.UI.Chat.WindowPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatWindowPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatWindowsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FChatWorld W(TEXT("PersonalUIChatWindowPictures"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const FString Out = PictureDir() / TEXT("Chat");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Chat::SetActiveForTests(true);
	FPersonalNewInterface::SetRetailChatOpacity(W.Binder, .5f, 1.f);
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {AllTypes, 0, AllTypes, 0, 0});
	auto Fill = [&]
	{
		Chat::SetInputText(TEXT("@clear all"), 0);
		Chat::SendFromInput(TEXT("test"), 0);
		Chat::SetInputText(FString(), 0);
		W.Line(TEXT("Welcome to Asheron's Call"), ACEChatMessageType::Broadcast);
		W.Line(TEXT("You have entered the General channel."), ACEChatMessageType::System);
		W.Line(TEXT("You have entered the Trade channel."), ACEChatMessageType::System);
		W.Line(TEXT("Hello there, how is the hunting in the Direlands today? I heard the Olthoi are out in numbers again."), ACEChatMessageType::Speech, TEXT("A Friend"));
		W.Line(TEXT("Meet me at the lifestone."), ACEChatMessageType::Tell, TEXT("Old Friend"));
		W.Line(TEXT("You cast Strength Self VI on yourself"), ACEChatMessageType::Magic);
		W.Line(TEXT("You hit Drudge Ravener for 42 points of slashing damage!"), ACEChatMessageType::CombatSelf);
		W.Line(TEXT("Connected to the server."), ACEChatMessageType::System);
		W.Line(TEXT("Unable to connect!"), ACEChatMessageType::ChatError);
		Chat::SyncForTests();
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const FIntPoint Screen(Css(760.f, Step), Css(620.f, Step));
		const FIntRect Start(Css(30.f, Step), Css(380.f, Step), Css(30.f, Step) + Css(660.f, Step), Css(380.f, Step) + Css(210.f, Step));
		const FIntRect Start2(Css(40.f, Step), Css(60.f, Step), Css(40.f, Step) + Css(510.f, Step), Css(60.f, Step) + Css(150.f, Step));
		const int32 M = Css(8.f, Step);
		auto Whole = [&]() -> FPicture
		{
			const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBackdrop)] + SOverlay::Slot()[DeskRoot()];
			Render(Scene, Screen);
			return Render(Scene, Screen);
		};
		auto Save = [&](const TCHAR* Name, const FPicture& Picture, const FIntRect& Around)
		{
			SavePng(Out / FString::Printf(TEXT("%d/Chat_%s.png"), Step, Name), Crop(Picture, FIntRect(Around.Min - FIntPoint(M, M), Around.Max + FIntPoint(M, M))));
		};
		Chat::SetHideInputs(false, TEXT("test"));
		W.Show(Step, Screen, Start);
		if (Chat::IsExpanded())
		{
			Chat::ToggleExpanded(TEXT("test"));
			W.Show(Step, Screen, Start);
		}
		W.ShowWindow(2, Start2);
		Fill();
		const FColor Thin = PixelOf(PersonalUIPaint::ThinLine());
		// 1. Chat window 2 with its input.
		{
			const FPicture Picture = Whole();
			const FIntRect Win = Desk.Rect(Chat::WindowIdOf(2));
			const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(2);
			TestEqual(At + TEXT(": window 2 is where it was placed"), Win, Start2);
			Save(TEXT("Window2"), Picture, Win);
			const FColor Line = Picture.At(Win.Min.X + L.TitleLine.Min.X + Css(40.f, Step), Win.Min.Y + L.TitleLine.Min.Y);
			TestTrue(At + FString::Printf(TEXT(": the line under the title bar is the thin line (%d,%d,%d)"), Line.R, Line.G, Line.B), Near(Line, Thin));
			const FColor LineEnd = Picture.At(Win.Min.X + L.TitleLine.Max.X - 1, Win.Min.Y + L.TitleLine.Min.Y);
			const FColor FrameLine = Picture.At(Win.Min.X + L.TitleLine.Max.X, Win.Min.Y + L.TitleLine.Min.Y);
			TestTrue(At + TEXT(": the line runs to the frame's line at the right, under Close"), Near(LineEnd, Thin) && Near(FrameLine, Thin));
			const FColor Bar = Picture.At(Win.Min.X + L.TitleBar.Min.X + Css(40.f, Step), Win.Min.Y + L.TitleBar.Min.Y + Css(6.f, Step));
			TestTrue(At + FString::Printf(TEXT(": no band behind the title: the plain dark ground (%d,%d,%d)"), Bar.R, Bar.G, Bar.B), Bar.R < 40 && Bar.G < 40 && Bar.B < 40);
		}
		// 2. The same with the inputs hidden.
		Chat::SetHideInputs(true, TEXT("test"));
		{
			const FPicture Picture = Whole();
			const FIntRect Win = Desk.Rect(Chat::WindowIdOf(2));
			Save(TEXT("Window2_NoInput"), Picture, Win);
			TestEqual(At + TEXT(": inputs hidden: the log runs down to the frame"), Chat::LastLayout(2).Log.Max.Y, Win.Height() - PersonalUIChatWidgets::FramePx(Step));
		}
		Chat::SetHideInputs(false, TEXT("test"));
		// 3. The right-click list open, Chat Window 2 checked.
		{
			Whole();
			PersonalUIChatList::Open();
			TestTrue(At + TEXT(": the chat windows' list is open with Chat Window 2 checked"), PersonalUIChatList::IsOpen() && PersonalUIChatList::IsChecked(1) && !PersonalUIChatList::IsChecked(0));
			const FPicture Picture = Whole();
			const FIntRect Win = Desk.Rect(Chat::WindowId);
			const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(0);
			const FIntPoint ListSize = SPersonalUIChatWindowsList::SizePx(Step);
			const FIntPoint ListAt(Win.Min.X + L.Target.Min.X, Win.Min.Y + L.Target.Min.Y - Css(2.f, Step) - ListSize.Y);
			Save(TEXT("WindowsList"), Picture, FIntRect(Win.Min.X, ListAt.Y, FMath::Max(Win.Max.X, ListAt.X + ListSize.X), Win.Max.Y));
			// Where the left-click list opens: above the Chat box, 2 css px over it, its left edge on the box's.
			const TSharedPtr<SPersonalUIPopupAnchor> A = Chat::Anchor(0);
			TestTrue(At + TEXT(": the list is above the Chat box, 2 css px over it, its left edge on the box's"), A && A->GetPopup() && PlaceOf(A->GetPopup()) == ListAt);
			const FColor InList = Picture.At(ListAt.X + ListSize.X - Css(6.f, Step), ListAt.Y + ListSize.Y / 2);
			TestTrue(At + FString::Printf(TEXT(": the list is drawn over the window (%d,%d,%d)"), InList.R, InList.G, InList.B), InList.R + InList.G + InList.B > 0);
			PersonalUIChatList::Close();
		}
		// 4. The main window with Minimize and the expand button.
		{
			const FPicture Picture = Whole();
			const FIntRect Win = Desk.Rect(Chat::WindowId);
			const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(0);
			Save(TEXT("Minimize"), Picture, Win);
			// The minimize sign's bar, in the button's lower half, in the window buttons' sign color.
			bool bSign = false;
			for (int32 Y = L.Minimize.Min.Y + L.Minimize.Height() / 2 - 1; Y < L.Minimize.Max.Y && !bSign; ++Y)
			{
				bSign = Near(Picture.At(Win.Min.X + L.Minimize.Min.X + L.Minimize.Width() / 2, Win.Min.Y + Y), PixelOf(PersonalUIChatWidgets::ArrowColor()), 70);
			}
			TestTrue(At + TEXT(": the Minimize button shows its bar"), bSign);
		}
		// 5. The copy menu on a line.
		{
			Whole();
			const FIntRect Win = Desk.Rect(Chat::WindowId);
			const PersonalUIChatWidgets::FLayoutPx L = Chat::LastLayout(0);
			const FIntPoint LogPx(Css(120.f, Step), FMath::Min(40, L.Text.Height() - 2));
			TestTrue(At + TEXT(": the copy menu opens on a row"), Chat::OpenRowMenu(0, LogPx, FVector2D(Win.Min + L.Text.Min + LogPx)) && Chat::IsRowMenuOpen());
			const FPicture Picture = Whole();
			Save(TEXT("CopyMenu"), Picture, Win);
			if (const TSharedPtr<SPersonalUIPopupAnchor> A = Chat::Anchor(0))
			{
				A->Close();
			}
		}
		// 6. Minimized: the small frame at the main window's bottom left, unlit and lit.
		Chat::SetMinimized(true, TEXT("test"));
		Chat::SyncForTests();
		{
			const int32 Side = Chat::MinimizedSidePx(Step);
			const FIntRect Frame = Desk.Rect(Chat::MinimizedId);
			TestEqual(At + TEXT(": the small frame is at the main window's bottom left"), Frame, FIntRect(Start.Min.X, Start.Max.Y - Side, Start.Min.X + Side, Start.Max.Y));
			const FIntRect ButtonAt = SPersonalUIChatMinimized::ButtonPx(Step);
			const FIntRect Bar = SPersonalUIChatPieceButton::TopBarPx(Step, ButtonAt.Size());
			const FIntPoint OnSign = Frame.Min + ButtonAt.Min + Bar.Min + Bar.Size() / 2;
			const FPicture Unlit = Whole();
			Save(TEXT("Minimized"), Unlit, Start);
			const FColor Sign = Unlit.At(OnSign.X, OnSign.Y);
			TestTrue(At + FString::Printf(TEXT(": unlit, the sign is the window buttons' sign color (%d,%d,%d)"), Sign.R, Sign.G, Sign.B), Near(Sign, PixelOf(PersonalUIChatWidgets::ArrowColor())));
			const FColor Line = Unlit.At(Frame.Min.X + PersonalUIChatWidgets::FramePx(Step) / 2, Frame.Min.Y + Side / 2);
			TestTrue(At + FString::Printf(TEXT(": the small frame has the thin line (%d,%d,%d)"), Line.R, Line.G, Line.B), Near(Line, Thin));
			const FColor Ground = Unlit.At(Frame.Min.X + PersonalUIChatWidgets::FramePx(Step), Frame.Min.Y + PersonalUIChatWidgets::FramePx(Step));
			TestTrue(At + FString::Printf(TEXT(": its ground is the plain ground at full opacity (%d,%d,%d)"), Ground.R, Ground.G, Ground.B), Near(Ground, PixelOf(PersonalUIChatWidgets::GroundColor())));
			const FColor World = Unlit.At(Start.Min.X + Start.Width() / 2, Start.Min.Y + Start.Height() / 2);
			TestTrue(At + TEXT(": the main window is not drawn (the world shows where it was)"), World.R > 60 || World.G > 60 || World.B > 60);
			W.Line(TEXT("New text while minimized"), ACEChatMessageType::System);
			Chat::SyncForTests();
			const FPicture Lit = Whole();
			Save(TEXT("MinimizedLit"), Lit, Start);
			const FColor LitSign = Lit.At(OnSign.X, OnSign.Y);
			TestTrue(At + FString::Printf(TEXT(": lit, the sign is #3CC850 (%d,%d,%d)"), LitSign.R, LitSign.G, LitSign.B), Near(LitSign, FColor(0x3C, 0xC8, 0x50)));
		}
		Chat::SetMinimized(false, TEXT("test"));
		Chat::SyncForTests();
	}
	Chat::SetActiveForTests(TOptional<bool>());
	return true;
}
#endif
