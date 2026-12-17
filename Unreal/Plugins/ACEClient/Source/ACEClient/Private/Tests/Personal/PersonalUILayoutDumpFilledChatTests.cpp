#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Layout dump, filled chat: the main chat window with a line of every channel color the chat filters name (errors shown too), a long line
 * that wraps, lines with names in them; then chat windows 1 to 4, each with the lines of its own channels. A chat world of its own (the
 * client, its session, the DAT files), so the other chat scenes keep their lines.
 */
namespace PersonalUILayoutDumpFilledChat
{
	using namespace PersonalUIChatTests;

	/** gvbz's defaults (layout, keys, options) on top of the chat world's own files. */
	struct FDefaults
	{
		FDefaults()
		{
			PersonalUIDefaultLayout::SetEnabledForTests(true);
			PersonalNewInterfaceKeys::ApplyActive(PersonalUIKeybinds::DefaultSet());
		}
		~FDefaults()
		{
			PersonalUIKeybinds::ResetForTests();
			PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>());
			PersonalUIScale::SetTestStep(0);
		}
	};

	/** One line of each channel and color, as the server sends them (the sender apart where the client adds it). */
	void Lines(FChatWorld& W)
	{
		namespace T = ACEChatMessageType;
		W.Line(TEXT("Welcome to the test server."), T::Broadcast);
		W.Line(TEXT("You have entered the General channel."), T::System);
		W.Line(TEXT("Hello there, how is the hunting in the hills today? I heard the drudges are out in numbers again and nobody has seen the patrol since morning."), T::Speech, TEXT("Speaker Name"));
		W.Line(TEXT("Meet me at the lifestone."), T::Tell, TEXT("Friend Name"));
		W.Line(TEXT("On my way."), T::OutgoingTell, TEXT("You tell Friend Name"));
		W.Line(TEXT("waves happily."), T::Emote, TEXT("Emoting Name"));
		W.Line(TEXT("Your Melee Defense has increased to 671!"), T::Advancement);
		W.Line(TEXT("You cast Strength Self VII on yourself"), T::Magic);
		W.Line(TEXT("You hit Drudge Lurker for 42 points of slashing damage!"), T::CombatSelf);
		W.Line(TEXT("You evaded Drudge Lurker!"), T::Combat);
		W.Line(TEXT("You salvage 5 pieces of Iron."), T::Salvaging);
		W.Line(TEXT("Type @help for the list of commands."), T::Help);
		W.Line(TEXT("Unable to connect to the channel!"), T::ChatError);
		W.Line(TEXT("[Allegiance] Vassal Name says, \"Ready for the run.\""), T::Allegiance);
		W.Line(TEXT("[Fellowship] Fellow Name says, \"Pull the next group.\""), T::Fellowship);
		W.Line(TEXT("[General] Player Name says, \"Anyone selling scarabs?\""), T::General);
		W.Line(TEXT("[Trade] Trader Name says, \"Selling tapers, cheap.\""), T::Trade);
		W.Line(TEXT("[LFG] Hunter Name says, \"Looking for a fellowship.\""), T::LFG);
		W.Line(TEXT("[Roleplay] Bard Name says, \"A song for the road.\""), T::Roleplay);
		W.Line(TEXT("Hello to everyone on the social channel."), T::Social, TEXT("Social Name"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpFilledChatTest, "PersonalDump.UILayouts.FilledChat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpFilledChatTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpFilledChat;
	if (!CanDraw(*this))
	{
		return true;
	}
	FChatWorld W(TEXT("LayoutDumpFilledChat"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FDefaults Defaults;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	PersonalUIHud::SetCharacterForTests(TEXT("test/layoutdump"));
	// Errors are off in the main window by default: on here, so every color the filters name shows.
	TArray<uint64> Masks;
	for (int32 N = 0; N <= 4; ++N)
	{
		Masks.Add(FPersonalNewInterface::RetailChatFilter(W.Binder, N));
	}
	TArray<uint64> WithErrors = Masks;
	WithErrors[0] |= 1ull << ACEChatMessageType::ChatError;
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, WithErrors);
	ON_SCOPE_EXIT
	{
		FPersonalNewInterface::SetRetailChatFilters(W.Binder, Masks);
		PersonalUIWindows::CloseAll();
		D.SetSaved(Chat::WindowId, nullptr);
		Chat::SetActiveForTests(TOptional<bool>());
		PersonalUIHud::SetCharacterForTests(FString());
	};
	Chat::SetActiveForTests(true);
	// The lines once (the client drops a tell sent again within two seconds): every scale shows the same.
	Chat::SetInputText(TEXT("@clear all"));
	Chat::SendFromInput(TEXT("test"));
	Chat::SetInputText(FString());
	Lines(W);
	for (const int32 Scale : Scales())
	{
		auto Css = [Scale](float V) { return PersonalUISizes::CssPx(V, Scale); };
		const FIntPoint Screen = SetStep(Scale, FVector2D(1000.0, 1300.0));

		// The main window with the lines of every channel.
		PersonalUIWindows::CloseAll();
		const FIntRect Main(Css(30.f), Css(120.f), Css(30.f) + Css(660.f), Css(120.f) + Css(470.f));
		W.Show(Scale, Screen, Main);
		if (Chat::IsExpanded())
		{
			Chat::ToggleExpanded(TEXT("test"));
			W.Show(Scale, Screen, Main);
		}
		// Taller than the default layout makes it, so every line shows.
		PersonalUIWindows::Close(Chat::WindowId, TEXT("test"));
		FPersonalUIWindowSaved Tall;
		Tall.bHasSize = true;
		Tall.InsideCss = FVector2D(880.0, 600.0);
		D.SetSaved(Chat::WindowId, &Tall);
		Chat::SyncForTests();
		D.MoveTo(Chat::WindowId, FIntPoint(Css(30.f), Css(60.f)));
		Chat::SyncForTests();
		DumpDesk(*this, TEXT("chat"), TEXT("main_filled"), Scale, Chat::WindowId, Screen);

		// Chat windows 1 to 4, under the main one (which stays open): each shows the lines of its own channels.
		for (int32 N = 1; N <= 4; ++N)
		{
			PersonalUIWindows::CloseAll();
			W.ShowWindow(N, FIntRect(Css(40.f), Css(760.f), Css(40.f) + Css(510.f), Css(760.f) + Css(200.f)));
			D.MoveTo(Chat::WindowIdOf(N), FIntPoint(Css(40.f), Css(760.f)));
			DumpDesk(*this, TEXT("chat"), FString::Printf(TEXT("window_%d_filled"), N), Scale, Chat::WindowIdOf(N), Screen);
			Chat::SetWindowOpen(N, false, TEXT("test"));
		}
	}
	PersonalUIWindows::CloseAll();
	return true;
}
#endif
