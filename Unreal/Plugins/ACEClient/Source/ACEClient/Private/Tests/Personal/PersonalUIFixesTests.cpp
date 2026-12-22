#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Protocol/ACEBinaryWriter.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIActionDeckHold.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUICommunityModel.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIRetailText.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Tests/ACETestDatDirectory.h"

/**
 * New interface, fixes from the in-game checks of 2026-11-27 and 2026-11-28: training (2, 3), recruiting (4), the squelch list (6), the
 * Swear and Kick questions' retail texts (8), the target bar's tooltips (12) and the Action Deck's window (13). Items 1 and 9 are in
 * PersonalUIQuestsTests.cpp, 5 in PersonalUIBackpackTests.cpp, 8's page in PersonalUICommunityTests.cpp, 10 and 11 in
 * PersonalUIMenuWindowTests.cpp.
 */
namespace PersonalUIFixesTests
{
	constexpr int32 Player = 0x50000001;

	/** Every game action a session sends while it lives. */
	struct FSentActions
	{
		TArray<TPair<uint32, TArray<uint8>>> Sent;
		FSentActions()
		{
			PersonalCreatureWatch::SetSentSinkForTests([this](uint32 Action, const TArray<uint8>& Payload) { Sent.Add({Action, Payload}); });
		}
		~FSentActions()
		{
			PersonalCreatureWatch::SetSentSinkForTests(nullptr);
		}
		int32 Count(uint32 Action) const
		{
			int32 N = 0;
			for (const auto& Each : Sent)
			{
				N += Each.Key == Action ? 1 : 0;
			}
			return N;
		}
		TArray<uint32> Words(int32 Index) const
		{
			TArray<uint32> Out;
			const TArray<uint8>& P = Sent[Index].Value;
			for (int32 I = 0; I + 4 <= P.Num(); I += 4)
			{
				Out.Add(uint32(P[I]) | (uint32(P[I + 1]) << 8) | (uint32(P[I + 2]) << 16) | (uint32(P[I + 3]) << 24));
			}
			return Out;
		}
	};

	FString JoinWords(const TArray<uint32>& Words)
	{
		TArray<FString> Out;
		for (const uint32 W : Words)
		{
			Out.Add(FString::Printf(TEXT("0x%X"), W));
		}
		return FString::Join(Out, TEXT(" "));
	}

	/** GameMessagePrivateUpdateSkill as the server writes it (opcode first). */
	TArray<uint8> SkillUpdate(uint8 Sequence, uint32 Skill, uint32 AdvancementClass)
	{
		FACEBinaryWriter W;
		W.WriteUInt32(ACEOpcode::PrivateUpdateSkill);
		W.WriteUInt8(Sequence);
		W.WriteUInt32(Skill);
		W.WriteUInt16(0);	// ranks
		W.WriteUInt16(1);	// adjustPP
		W.WriteUInt32(AdvancementClass);
		W.WriteUInt32(0);	// experience spent
		W.WriteUInt32(0);	// init level
		W.WriteUInt32(0);	// resistance at last check
		W.WriteDouble(0.0);	// last used
		return W.GetData();
	}

	/** GameMessagePrivateUpdatePropertyInt (opcode first). */
	TArray<uint8> IntUpdate(uint8 Sequence, uint32 Property, int32 Value)
	{
		FACEBinaryWriter W;
		W.WriteUInt32(ACEOpcode::PrivateUpdatePropertyInt);
		W.WriteUInt8(Sequence);
		W.WriteUInt32(Property);
		W.WriteInt32(Value);
		return W.GetData();
	}

	/** A game event (0xF7B0) as the server writes it. */
	TArray<uint8> GameEvent(uint32 Event, const TArray<uint8>& Body, uint32 Sequence = 1)
	{
		FACEBinaryWriter W;
		W.WriteUInt32(ACEOpcode::GameEvent);
		W.WriteUInt32(uint32(Player));
		W.WriteUInt32(Sequence);
		W.WriteUInt32(Event);
		W.WriteBytes(Body);
		return W.GetData();
	}

	FACESkillInfo Skill(int32 Id, int32 AdvancementClass)
	{
		FACESkillInfo S;
		S.SkillId = Id;
		S.AdvancementClass = AdvancementClass;
		return S;
	}
}

// 2, 3: Train sends the training request for an untrained skill and for one not usable untrained; the skill's state and the credits
// follow the server's reply (PrivateUpdateSkill, PrivateUpdatePropertyInt AvailableSkillCredits, read through the session's own
// handlers); no request without enough credits.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFixesTrainTest, "ACE.Personal.UI.Fixes.Train",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFixesTrainTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFixesTests;
	constexpr int32 Tinkering = 18, NeedsTraining = 34;
	FACESession Session;
	FPersonalNewInterface::SetInWorldForTests(Session, Player);
	FACEPlayerVitals& V = FPersonalNewInterface::MutablePlayerVitalsForTests(Session);
	V.AvailableSkillCredits = 10;
	V.Skills = {Skill(Tinkering, 1), Skill(NeedsTraining, 1)};
	PersonalUICharacterModel::FSource Source;
	Source.SkillInfo = [](int32 Id, FString& Name, int32& Icon) { Name = Id == Tinkering ? TEXT("Item Tinkering") : TEXT("Needs Training"); Icon = 0; return true; };
	Source.TrainedCost = [](int32 Id, int32& Cost) { Cost = Id == Tinkering ? 2 : 6; return true; };
	Source.MinLevel = [](int32 Id, int32& Level) { Level = Id == Tinkering ? 1 : 2; return true; };
	auto Read = [&]
	{
		FPersonalUICharacterSnapshot Out;
		PersonalUICharacterModel::Read(FPersonalNewInterface::PlayerVitalsForTests(Session), Source, Out);
		return Out;
	};
	FPersonalUICharacterSnapshot Snap = Read();
	const FPersonalUICharacterStat* A = Snap.FindStat(TEXT("skill:18"));
	const FPersonalUICharacterStat* B = Snap.FindStat(TEXT("skill:34"));
	if (!TestTrue(TEXT("Both skills on the page"), A && B))
	{
		return false;
	}
	TestTrue(TEXT("Item Tinkering: untrained, 2 credits, can be trained"), A->Group == EPersonalUISkillGroup::Untrained && A->TrainCost == 2 && PersonalUICharacterModel::CanTrain(*A, Snap.SkillCredits));
	TestTrue(TEXT("Not usable untrained: in Unusable Skills, 6 credits, can be trained (3)"), B->Group == EPersonalUISkillGroup::Unusable && B->TrainCost == 6
		&& PersonalUICharacterModel::CanTrain(*B, Snap.SkillCredits));

	TArray<PersonalUICharacter::FSent> Sent;
	PersonalUICharacter::SetSentForTests([&Sent](const PersonalUICharacter::FSent& S) { Sent.Add(S); });
	PersonalUICharacter::SetAskForTests([](const FPersonalUIConfirmForm&, TFunction<void(const FString&)> OnAnswer) { OnAnswer(TEXT("Train")); return true; });
	PersonalUICharacter::SetNoPendingForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUICharacter::SetSentForTests(nullptr);
		PersonalUICharacter::SetAskForTests(nullptr);
		PersonalUICharacter::SetNoPendingForTests(false);
		PersonalUICharacter::SetSnapshotForTests(nullptr);
	};
	PersonalUICharacter::SetSnapshotForTests(&Snap);
	TestTrue(TEXT("Train Item Tinkering"), PersonalUICharacter::AskTrain(TEXT("skill:18"), TEXT("test")));
	TestTrue(TEXT("Train the skill not usable untrained"), PersonalUICharacter::AskTrain(TEXT("skill:34"), TEXT("test")));
	if (TestEqual(TEXT("Two requests"), Sent.Num(), 2))
	{
		TestEqual(TEXT("TrainSkill 18 with 2, TrainSkill 34 with 6"), FString::Printf(TEXT("%s %d %lld, %s %d %lld"), *Sent[0].What, Sent[0].Id, Sent[0].Amount, *Sent[1].What, Sent[1].Id, Sent[1].Amount),
			FString(TEXT("TrainSkill 18 2, TrainSkill 34 6")));
	}
	// The server's reply, through the session's handlers.
	FPersonalNewInterface::HandleGameMessageForTests(Session, SkillUpdate(1, Tinkering, 2));
	FPersonalNewInterface::HandleGameMessageForTests(Session, IntUpdate(1, 24, 8));
	FPersonalNewInterface::HandleGameMessageForTests(Session, SkillUpdate(1, NeedsTraining, 2));
	FPersonalNewInterface::HandleGameMessageForTests(Session, IntUpdate(2, 24, 2));
	Snap = Read();
	A = Snap.FindStat(TEXT("skill:18"));
	B = Snap.FindStat(TEXT("skill:34"));
	TestTrue(TEXT("After the reply: both trained"), A && B && A->Group == EPersonalUISkillGroup::Trained && B->Group == EPersonalUISkillGroup::Trained);
	TestEqual(TEXT("After the reply: the credits down to 2"), Snap.SkillCredits, 2);
	// Not enough credits: nothing asked, nothing sent.
	FPersonalUICharacterSnapshot Poor = Snap;
	for (FPersonalUICharacterStat& S : Poor.Skills)
	{
		if (S.Id == NeedsTraining)
		{
			S.Group = EPersonalUISkillGroup::Unusable;
			S.TrainCost = 6;
		}
	}
	Poor.SkillCredits = 5;
	PersonalUICharacter::SetSnapshotForTests(&Poor);
	TestFalse(TEXT("5 credits, 6 needed: not asked"), PersonalUICharacter::AskTrain(TEXT("skill:34"), TEXT("test")));
	TestEqual(TEXT("5 credits, 6 needed: nothing sent"), Sent.Num(), 2);
	return true;
}

// 4: recruiting. One client shows: the recruit request sent (FellowshipRecruit 0x00A5 with the target), the Automatically Accept option
// sent (SetSingleCharacterOption 0x0005, option 0x12) and kept in the character's options, and the accept path when the target does not
// accept automatically (the server's ConfirmationRequest 0x0274 of type Fellowship, answered Yes: ConfirmationResponse 0x0275). With the
// option on, the server adds the fellow at once and asks nothing (Fellowship.cs:121-124). The other direction is the same two steps
// with the roles changed. The server refuses a recruit of a player who ignores fellowship requests (option 0x02) before it looks at
// automatic accepting (Player_Fellowship.cs:99-103).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFixesRecruitTest, "ACE.Personal.UI.Fixes.Recruit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFixesRecruitTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFixesTests;
	constexpr int32 Other = 0x50000003;
	// The page: Recruit sends the request for the player selected in the world; an option sends its switch.
	TArray<int32> Recruits;
	TArray<TPair<int32, bool>> Options;
	PersonalUICommunity::FEnv Env;
	Env.SendRecruit = [&Recruits](int32 Guid) { Recruits.Add(Guid); };
	Env.SendOption = [&Options](int32 Option, bool bOn) { Options.Add({Option, bOn}); };
	PersonalUICommunity::ResetForTests();
	PersonalUICommunity::SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		PersonalUICommunity::SetEnvForTests(nullptr);
		PersonalUICommunity::SetSnapshotForTests(nullptr);
		PersonalUICommunity::ResetForTests();
	};
	FPersonalUICommunitySnapshot S;
	S.bValid = true;
	S.PlayerGuid = Player;
	S.Fellowship.bIn = true;
	S.Fellowship.LeaderGuid = Player;
	S.Fellowship.Fellows.AddDefaulted();
	S.Fellowship.Fellows[0].Guid = Player;
	S.Target.Guid = Other;
	S.Target.Name = TEXT("Testgoon");
	S.Target.bPlayer = true;
	PersonalUICommunity::SetSnapshotForTests(&S);
	for (const bool bAuto : {true, false})
	{
		Recruits.Reset();
		Options.Reset();
		PersonalUICommunity::SetOption(PersonalUICommunityOption::AutoAcceptFellowshipRequests, bAuto, TEXT("test"));
		TestTrue(bAuto ? TEXT("Auto-accept on: the option sent") : TEXT("Auto-accept off: the option sent"),
			Options.Num() == 1 && Options[0].Key == PersonalUICommunityOption::AutoAcceptFellowshipRequests && Options[0].Value == bAuto);
		TestTrue(TEXT("Recruit: sent for the player selected"), PersonalUICommunity::Recruit(TEXT("test")) && Recruits == TArray<int32>{Other});
	}

	// The session: what goes out, and the accept path.
	FSentActions Out;
	FACESession Session;
	FPersonalNewInterface::SetInWorldForTests(Session, Player);
	Session.SendSetSingleCharacterOption(PersonalUICommunityOption::AutoAcceptFellowshipRequests, true);
	TestTrue(TEXT("SetSingleCharacterOption 0x12 on, and kept in the options"), Out.Count(ACEGameAction::SetSingleCharacterOption) == 1
		&& JoinWords(Out.Words(0)) == TEXT("0x12 0x1") && Session.IsCharacterOptionSet(PersonalUICommunityOption::AutoAcceptFellowshipRequests));
	Session.SendFellowshipRecruit(Other);
	TestEqual(TEXT("FellowshipRecruit with the target"), Out.Sent.Num() == 2 && Out.Sent[1].Key == ACEGameAction::FellowshipRecruit ? JoinWords(Out.Words(1)) : FString(), FString(TEXT("0x50000003")));
	// The target's side without automatic accepting: the server asks (type 4, Fellowship), Yes answers it.
	FACEBinaryWriter Ask;
	Ask.WriteUInt32(4);
	Ask.WriteUInt32(77);
	Ask.WriteString16L(TEXT("+Gvbz"));
	FPersonalNewInterface::HandleGameMessageForTests(Session, GameEvent(0x0274, Ask.GetData()));
	TestTrue(TEXT("The fellowship question is kept for its window"), Session.GetConfirmations().Num() == 1 && Session.GetConfirmations()[0].Type == 4
		&& Session.GetConfirmations()[0].Context == 77 && Session.GetConfirmations()[0].Prompt == TEXT("+Gvbz"));
	TestTrue(TEXT("Yes: answered"), Session.RespondToConfirmation(4, 77, true));
	TestEqual(TEXT("ConfirmationResponse 4, 77, yes"), Out.Sent.Num() == 3 && Out.Sent[2].Key == 0x0275 ? JoinWords(Out.Words(2)) : FString(), FString(TEXT("0x4 0x4D 0x1")));
	TestEqual(TEXT("The question is gone"), Session.GetConfirmations().Num(), 0);
	return true;
}

// 6: the squelch list read from the server's message (SetSquelchDB 0x01F4 as SquelchDB.cs writes it) and shown on the page as the page
// reads it; added (one entry) and removed (the list sent again without it).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFixesSquelchListTest, "ACE.Personal.UI.Fixes.SquelchList",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFixesSquelchListTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFixesTests;
	auto SquelchDB = [](const TArray<TPair<uint32, FString>>& Characters)
	{
		FACEBinaryWriter W;
		W.WriteUInt16(0);	// accounts
		W.WriteUInt16(0);
		W.WriteUInt16(uint16(Characters.Num()));
		W.WriteUInt16(32);	// buckets
		for (const TPair<uint32, FString>& C : Characters)
		{
			W.WriteUInt32(C.Key);
			W.WriteInt32(4);	// filters
			W.WriteUInt32(0xFFFFFFFFu);
			W.WriteUInt32(0xFFFFFFFFu);
			W.WriteUInt32(0);
			W.WriteUInt32(0);
			W.WriteString16L(C.Value);
			W.WriteUInt32(0);	// not an account squelch
		}
		W.WriteInt32(0);	// global: no filters
		W.WriteString16L(FString());
		W.WriteUInt32(0);
		return W.GetData();
	};
	FACESession Session;
	FPersonalNewInterface::SetInWorldForTests(Session, Player);
	FPersonalNewInterface::HandleSquelchDBForTests(Session, SquelchDB({{0x50000003u, TEXT("Testgoon")}}));
	TArray<FPersonalUISquelch> Shown = PersonalUICommunity::SquelchesFrom(Session.GetSquelches());
	TestTrue(TEXT("Added: Testgoon, a character squelch, on the page"), Shown.Num() == 1 && Shown[0].Guid == 0x50000003 && Shown[0].Name == TEXT("Testgoon") && !Shown[0].bAccount);
	FPersonalNewInterface::HandleSquelchDBForTests(Session, SquelchDB({{0x50000005u, TEXT("Zed")}, {0x50000003u, TEXT("Testgoon")}}));
	Shown = PersonalUICommunity::SquelchesFrom(Session.GetSquelches());
	TestTrue(TEXT("Two: by name"), Shown.Num() == 2 && Shown[0].Name == TEXT("Testgoon") && Shown[1].Name == TEXT("Zed"));
	FPersonalNewInterface::HandleSquelchDBForTests(Session, SquelchDB({}));
	TestEqual(TEXT("Removed: the list empty again"), PersonalUICommunity::SquelchesFrom(Session.GetSquelches()).Num(), 0);
	return true;
}

// 8: Swear's and Kick's questions are retail's own texts, read from the DAT string table (table 0x23000001, ids 0x048B3F2E and 0x09692CBE);
// the copy used without the DAT files has the same words.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFixesRetailTextTest, "ACE.Personal.UI.Fixes.RetailText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFixesRetailTextTest::RunTest(const FString& Parameters)
{
	PersonalUIRetailText::ResetForTests();
	ON_SCOPE_EXIT { PersonalUIRetailText::ResetForTests(); };
	TestEqual(TEXT("Without the DAT: Swear's copy"), PersonalUIRetailText::Question(PersonalUIRetailText::SwearQuestion, TEXT("Testgoon")), FString(TEXT("Do you wish to swear to Testgoon?")));
	TestEqual(TEXT("Without the DAT: Kick's copy"), PersonalUIRetailText::Question(PersonalUIRetailText::KickQuestion, TEXT("Testgoon")),
		FString(TEXT("Are you sure you wish to kick Testgoon from your allegiance?")));
	const FString Dir = ACETestDatDirectory();
	if (!FPaths::FileExists(Dir / TEXT("client_local_English.dat")) || !PersonalUIRetailText::Load(Dir))
	{
		AddInfo(TEXT("The retail DAT files are not on this computer: the copy only."));
		return true;
	}
	bool bDat = false;
	const FString Swear = PersonalUIRetailText::Question(PersonalUIRetailText::SwearQuestion, TEXT("Testgoon"), &bDat);
	TestTrue(TEXT("Swear: from the DAT, the same words as the copy"), bDat && Swear == PersonalUIRetailText::Copy(PersonalUIRetailText::SwearQuestion, TEXT("Testgoon")));
	const FString Kick = PersonalUIRetailText::Question(PersonalUIRetailText::KickQuestion, TEXT("Testgoon"), &bDat);
	TestTrue(TEXT("Kick: from the DAT, the same words as the copy"), bDat && Kick == PersonalUIRetailText::Copy(PersonalUIRetailText::KickQuestion, TEXT("Testgoon")));
	AddInfo(FString::Printf(TEXT("DAT: '%s' / '%s'"), *Swear, *Kick));
	return true;
}

// 12: a target bar tooltip's top left is 14 css px right of the pointer's hot spot and 22 below it, kept on screen at the right and bottom
// edges without going back over the pointer; the bar's own tooltip opens there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFixesToolbarTipTest, "ACE.Personal.UI.Fixes.ToolbarTip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFixesToolbarTipTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITargetToolbar;
	const FSlateRect Screen(0.f, 0.f, 1000.f, 800.f);
	const FVector2D Size(80.0, 24.0);
	// Fixes before the merge (2026-12-01): the offset is the cursor picture's reach and a gap of 2 css px (it was 14 by 22 css px). Here:
	// retail's pointer at Cursor size 100%, 15 by 28.
	PersonalUITipPlace::SetCursorReachForTests(FVector2D(15.0, 28.0));
	ON_SCOPE_EXIT { PersonalUITipPlace::SetCursorReachForTests({}); };
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		const FVector2D Off(15.0 + PersonalUISizes::CssPx(2.f, Step), 28.0 + PersonalUISizes::CssPx(2.f, Step));
		TestEqual(At + TEXT("the offset"), TipOffsetPx(Step), Off);
		TestEqual(At + TEXT("beside the pointer"), TipPlace(FVector2D(100.0, 100.0), Size, Screen, Step), FVector2D(100.0, 100.0) + Off);
		TestEqual(At + TEXT("at the right edge: moved in, still below the pointer"), TipPlace(FVector2D(990.0, 100.0), Size, Screen, Step), FVector2D(920.0, 100.0 + Off.Y));
		TestEqual(At + TEXT("at the bottom edge: moved up, still right of the pointer"), TipPlace(FVector2D(100.0, 790.0), Size, Screen, Step), FVector2D(100.0 + Off.X, 776.0));
		TestEqual(At + TEXT("in the corner"), TipPlace(FVector2D(995.0, 795.0), Size, Screen, Step), FVector2D(920.0, 776.0));
	}
	TestEqual(TEXT("A menu still goes to the other side where there is no room"), SPersonalUIPopupAnchor::Place(FVector2D(990.0, 100.0), Size, Screen), FVector2D(910.0, 100.0));
	// The bar's own tooltip: opened for the pointer, here at a place of its own (the mouse may move during the test).
	PersonalUITargetBar::Host();
	const TSharedPtr<SPersonalUITargetToolbar> Bar = PersonalUITargetBar::Bar();
	if (TestTrue(TEXT("The bar"), Bar.IsValid()) && FSlateApplication::IsInitialized())
	{
		const FVector2D Pointer(400.0, 300.0);
		Bar->SetPointerForTests(Pointer);
		ON_SCOPE_EXIT { Bar->SetPointerForTests({}); };
		Bar->ShowTipFor(EPart::Gem1);
		TestEqual(TEXT("A gem's tooltip open"), Bar->GetOpenTip(), FString(TEXT("Spells")));
		TestEqual(TEXT("Opened for the pointer's hot spot"), Bar->GetTipPointer(), Pointer);
		Bar->CloseTip();
	}
	return true;
}

// 13 (the Shortcut Bars, 2026-11-29): the Action Deck is off while the new interface is on, as Waypoint (the hold of 2026-11-28 and its
// always shown window are gone): off when the interface comes on, kept off, given back as the player left it when it goes off, and
// remembered across a restart with the interface on. A missing deck (no package) needs nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFixesDeckWindowTest, "ACE.Personal.UI.Fixes.DeckWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFixesDeckWindowTest::RunTest(const FString& Parameters)
{
	const FString PreviousIni = GGameUserSettingsIni;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIFixesDeckOff.ini");
	FConfigFile File;
	File.NoSave = true;
	GConfig->SetFile(GGameUserSettingsIni, &File);
	ON_SCOPE_EXIT { GGameUserSettingsIni = PreviousIni; };
	struct FWorld
	{
		bool bDeck = true;
		bool bWaypoint = false;
		bool bNew = false;
		int32 DeckWrites = 0;
	};
	TSharedRef<FWorld> W = MakeShared<FWorld>();
	auto MakeActions = [W]
	{
		FPersonalNewInterfaceSwitch::FActions A;
		A.SwapKeys = [W](bool bNew) { W->bNew = bNew; return true; };
		A.IsWaypointEnabled = [W] { return W->bWaypoint; };
		A.SetWaypointEnabled = [W](bool b) { W->bWaypoint = b; };
		A.IsDeckEnabled = [W] { return W->bDeck; };
		A.SetDeckEnabled = [W](bool b) { W->bDeck = b; ++W->DeckWrites; };
		A.IsElementVisible = [](const FString&) { return false; };
		A.SetElementVisible = [](const FString&, bool) {};
		A.SetLayer = [](bool) {};
		A.Notice = [](const FString&) {};
		return A;
	};
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	{
		FPersonalNewInterfaceSwitch Switch(MakeActions());
		Switch.Update(true, true, FString());
		TestTrue(TEXT("on: the Action Deck turned off"), Switch.IsApplied() && !W->bDeck);
		TestTrue(TEXT("on: its earlier state kept (on)"), Switch.GetDeckBefore().Get(false));
		W->bDeck = true;
		Switch.Update(true, true, FString());
		TestFalse(TEXT("on: turned on again in the Plugin Manager, off again at the next tick"), W->bDeck);
		// A restart with the interface on: the earlier state is read back.
		FPersonalNewInterfaceSwitch Restarted(MakeActions());
		Restarted.LoadStored();
		TestTrue(TEXT("restart: the earlier state remembered"), Restarted.GetDeckBefore().Get(false));
		Switch.Update(false, true, FString());
		TestTrue(TEXT("off: the Action Deck back on, as the player left it"), !Switch.IsApplied() && W->bDeck);
		TestFalse(TEXT("off: nothing remembered"), Switch.GetDeckBefore().IsSet());
	}
	{
		// A deck the player had off stays off, and nothing is written when the interface goes off.
		W->bDeck = false;
		FPersonalNewInterfaceSwitch Switch(MakeActions());
		Switch.Update(true, true, FString());
		const int32 Writes = W->DeckWrites;
		Switch.Update(false, true, FString());
		TestTrue(TEXT("a deck that was off: still off after"), !W->bDeck && W->DeckWrites == Writes);
	}
	{
		// The new interface already on before this build (applied at the start, nothing stored): the deck's state then is the player's.
		W->bDeck = true;
		W->bNew = true;
		GConfig->RemoveKey(TEXT("Personal.NewInterface"), TEXT("ActionDeckBefore"), GGameUserSettingsIni);
		GConfig->SetString(TEXT("Personal.NewInterface"), TEXT("ActiveKeySet"), TEXT("NewInterface"), GGameUserSettingsIni);
		FPersonalNewInterfaceSwitch Switch(MakeActions());
		Switch.LoadStored();
		Switch.Update(true, true, FString());
		TestTrue(TEXT("already on: the deck turned off, its state remembered"), !W->bDeck && Switch.GetDeckBefore().Get(false));
		Switch.Update(false, true, FString());
		TestTrue(TEXT("already on, then off: the deck back"), W->bDeck);
		GConfig->RemoveKey(TEXT("Personal.NewInterface"), TEXT("ActiveKeySet"), GGameUserSettingsIni);
	}
	{
		// No deck at all (no package): nothing to do.
		FPersonalNewInterfaceSwitch::FActions A = MakeActions();
		A.IsDeckEnabled = nullptr;
		A.SetDeckEnabled = nullptr;
		FPersonalNewInterfaceSwitch Switch(MoveTemp(A));
		Switch.Update(true, true, FString());
		Switch.Update(false, true, FString());
		TestTrue(TEXT("no deck: the switch works"), !Switch.IsApplied());
	}
	TestEqual(TEXT("the switch's tooltip"), FString(PersonalUIActionDeckHold::Tooltip), FString(TEXT("AC++ replaces the Action Deck.")));
	return true;
}

#endif
