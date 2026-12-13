// New interface, own chat windows, build 2: the copy menu on a chat line (PersonalUIChat.h).
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatScroll.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Input/Events.h"
#include "UI/ACERetailTextBlock.h"
#include "Widgets/Text/STextBlock.h"

/**
 * Thwargle's row opens an engine menu on a right press (SACERetailTextBlock::OnMouseButtonDown): Copy selection (only when the window's
 * rows hold a selection), Copy message, Copy chat window. The own log takes the right press on its way down to the row
 * (SPersonalUIChatLog::OnPreviewMouseButtonDown), so his menu does not open, and shows the same rows in the own menu look, doing the same:
 * each copies its text, as it was when the menu opened, to the clipboard. The own captions are in title case (map build 2): Copy
 * Selection, Copy Message, Copy Chat Window.
 * The selection: his row keeps it to itself and gives it out only through its own copy key (Ctrl+C in a row: the selection over the
 * window's rows, or that row's text when nothing is selected). So the menu asks two rows with different texts for a copy: the same
 * answer from both is the selection, different answers mean there is none. The clipboard's text from before is put back. It asks only
 * after a left press on a row of that window (nothing can be selected before one), and not again once it found no selection.
 * Automation build B: another program may hold the clipboard for a moment right after it changes (it reads the new text), and the
 * engine's clipboard calls give up at once then (OpenClipboard error 5, no retry). Each copy key is checked through a mark put on the
 * clipboard first and tried again a few times, a few milliseconds apart; when the clipboard stays held, the answer is unknown: the
 * menu shows no Copy Selection this time, and asks again next time (it remembers "no selection" only from a real answer).
 */
namespace PersonalUIChatMenuData
{
	struct FState
	{
		bool bMaybeSelection[PersonalUIChat::NumWindows] = {false, false, false, false, false};
		TWeakPtr<SPersonalUIMenu> Menu;
		int32 MenuWindow = INDEX_NONE;
		TArray<FPersonalUIMenuItem> Items;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	/** Automation build B: tries of a clipboard step while another program holds the clipboard, and the wait between them. */
	constexpr int32 ClipboardTries = 5;
	constexpr float ClipboardRetrySeconds = .003f;

	/** Puts a text on the clipboard and reads it back; false when the clipboard stayed held. */
	bool ClipboardWrite(const FString& Text)
	{
		for (int32 Try = 0; Try < ClipboardTries; ++Try)
		{
			if (Try)
			{
				FPlatformProcess::Sleep(ClipboardRetrySeconds);
			}
			FPlatformApplicationMisc::ClipboardCopy(*Text);
			FString Back;
			FPlatformApplicationMisc::ClipboardPaste(Back);
			if (Back == Text)
			{
				return true;
			}
		}
		return false;
	}

	/** What his row puts on the clipboard for its copy key; false when it could not be read (the clipboard stayed held). */
	bool CopyKeyText(UACERetailTextBlock* Block, FString& Out)
	{
		Out.Empty();
		const TSharedPtr<STextBlock> Widget = Block ? Block->GetSelectionWidget() : nullptr;
		if (!Widget)
		{
			return true;
		}
		const FKeyEvent Copy(EKeys::C, FModifierKeysState(false, false, true, false, false, false, false, false, false), 0, false, 'C', 'C');
		// A mark first, so a copy that did not reach the clipboard is told from a real answer.
		const FString Mark = TEXT("[personal: chat copy probe]");
		for (int32 Try = 0; Try < ClipboardTries; ++Try)
		{
			if (Try)
			{
				FPlatformProcess::Sleep(ClipboardRetrySeconds);
			}
			if (!ClipboardWrite(Mark))
			{
				continue;
			}
			Widget->OnKeyDown(Widget->GetCachedGeometry(), Copy);
			FString Text;
			FPlatformApplicationMisc::ClipboardPaste(Text);
			if (Text != Mark && !Text.IsEmpty())
			{
				Out = Text;
				return true;
			}
		}
		return false;
	}

	/** The selection over a window's rows (empty: none), asked through the row under the pointer. */
	FString Selection(int32 Window, int32 Row)
	{
		FState& S = State();
		const TArray<PersonalUIChat::FRow>& Rows = PersonalUIChat::Rows(Window);
		if (!S.bMaybeSelection[Window] || !Rows.IsValidIndex(Row) || !Rows[Row].Block.IsValid())
		{
			return FString();
		}
		// A second row whose text differs from the first one's: with nothing selected the two give their own, different texts.
		UACERetailTextBlock* First = Rows[Row].Block.Get();
		const FString FirstText = First->GetText().ToString();
		UACERetailTextBlock* Second = nullptr;
		for (const PersonalUIChat::FRow& Each : Rows)
		{
			if (Each.Block.IsValid() && Each.Block.Get() != First && Each.Block->GetText().ToString() != FirstText)
			{
				Second = Each.Block.Get();
				break;
			}
		}
		// The text to put back: a read that found nothing is tried again (a held clipboard reads as empty).
		FString Before;
		for (int32 Try = 0; Try < ClipboardTries && Before.IsEmpty(); ++Try)
		{
			if (Try)
			{
				FPlatformProcess::Sleep(ClipboardRetrySeconds);
			}
			FPlatformApplicationMisc::ClipboardPaste(Before);
		}
		FString A, B;
		const bool bReadA = CopyKeyText(First, A);
		// One row, or every row the same text: a selection shows only as a part of the text.
		const bool bReadB = Second ? CopyKeyText(Second, B) : (B = A, bReadA);
		if (!ClipboardWrite(Before))
		{
			FPlatformApplicationMisc::ClipboardCopy(*Before);
		}
		if (!bReadA || !bReadB)
		{
			// Automation build B: the clipboard stayed held: unknown, asked again next time.
			PersonalUIChat::Log(FString::Printf(TEXT("chat copy menu: the clipboard was held by another program, the selection not known (window %d)"), Window));
			return FString();
		}
		const bool bSelected = Second ? A == B : A != FirstText;
		if (!bSelected)
		{
			S.bMaybeSelection[Window] = false;
			return FString();
		}
		return A;
	}

	TArray<FPersonalUIMenuItem> Items(int32 Window, int32 Row)
	{
		TArray<FPersonalUIMenuItem> Out;
		const TArray<PersonalUIChat::FRow>& Rows = PersonalUIChat::Rows(Window);
		if (!Rows.IsValidIndex(Row) || !Rows[Row].Block.IsValid())
		{
			return Out;
		}
		auto AddCopy = [&Out](const TCHAR* Caption, const FString& Text)
		{
			FPersonalUIMenuItem& Item = Out.AddDefaulted_GetRef();
			Item.Text = Caption;
			Item.OnPicked = FSimpleDelegate::CreateLambda([Text] { FPlatformApplicationMisc::ClipboardCopy(*Text); });
		};
		// His rows, in his order; the captions in title case (map build 2; his are Copy selection, Copy message, Copy chat window).
		UACERetailTextBlock* Block = Rows[Row].Block.Get();
		const FString Selected = Selection(Window, Row);
		if (!Selected.IsEmpty())
		{
			AddCopy(TEXT("Copy Selection"), Selected);
		}
		AddCopy(TEXT("Copy Message"), Block->GetText().ToString());
		if (Block->GetCopyAllText)
		{
			AddCopy(TEXT("Copy Chat Window"), Block->GetCopyAllText());
		}
		return Out;
	}
}

namespace PersonalUIChat
{
void NoteSelectionPress(int32 Window)
{
	if (Window >= 0 && Window < NumWindows)
	{
		PersonalUIChatMenuData::State().bMaybeSelection[Window] = true;
	}
}

TArray<FString> RowMenuCaptions(int32 Window, int32 Row)
{
	TArray<FString> Out;
	for (const FPersonalUIMenuItem& Item : PersonalUIChatMenuData::Items(Window, Row))
	{
		Out.Add(Item.Text);
	}
	return Out;
}

bool OpenRowMenu(int32 Window, FIntPoint LogPx, FVector2D Absolute)
{
	using namespace PersonalUIChatMenuData;
	const int32 Row = RowAt(Window, LogPx);
	if (Row == INDEX_NONE)
	{
		return false;
	}
	FState& S = State();
	const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor(Window);
	S.Items = Items(Window, Row);
	if (!A || S.Items.Num() == 0)
	{
		// On a row all the same: his menu stays shut.
		return true;
	}
	const TWeakPtr<SPersonalUIPopupAnchor> Weak = A;
	const TSharedRef<SPersonalUIMenu> Menu = SNew(SPersonalUIMenu).Items(S.Items).OnClose(FSimpleDelegate::CreateLambda([Weak]
	{
		if (const TSharedPtr<SPersonalUIPopupAnchor> Pinned = Weak.Pin())
		{
			Pinned->Close();
		}
	}));
	A->Open(Menu, Absolute, true);
	S.Menu = Menu;
	S.MenuWindow = Window;
	Log(FString::Printf(TEXT("copy menu opened on window %d, row %d: %d rows"), Window, Row, S.Items.Num()));
	return true;
}

bool IsRowMenuOpen()
{
	using namespace PersonalUIChatMenuData;
	const FState& S = State();
	const TSharedPtr<SPersonalUIMenu> Menu = S.Menu.Pin();
	const TSharedPtr<SPersonalUIPopupAnchor> A = S.MenuWindow != INDEX_NONE ? Anchor(S.MenuWindow) : nullptr;
	return Menu && A && A->IsMenuOpen() && A->GetPopup() == Menu;
}

bool PickRowMenuForTests(const FString& Caption)
{
	using namespace PersonalUIChatMenuData;
	if (!IsRowMenuOpen())
	{
		return false;
	}
	const TSharedPtr<SPersonalUIMenu> Menu = State().Menu.Pin();
	const int32 Index = Menu->GetItems().IndexOfByPredicate([&Caption](const FPersonalUIMenuItem& Item) { return Item.Text == Caption; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Menu->Pick(Index);
	return true;
}
}
