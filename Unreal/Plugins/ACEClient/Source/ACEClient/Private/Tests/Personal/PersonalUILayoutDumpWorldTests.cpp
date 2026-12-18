#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUICompassWidget.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIMapView.h"
#include "Personal/UI/PersonalUIWorld.h"

/** Layout dump: the chat windows (the main one and 1 to 4) and the Compass, in the chat tests' world (the client, its session, the DAT files). */
namespace PersonalUILayoutDumpWorld
{
	using namespace PersonalUIChatTests;
	namespace Compass = PersonalUICompass;
	namespace Dest = PersonalUIMapDestination;

	constexpr int32 Self = 0x50000001;

	/** A place in Holtburg (landblock A9B4), facing a compass heading, moved by meters east, north and up. */
	FACEPosition Holtburg(double HeadingDeg = 0.0, FVector Meters = FVector::ZeroVector)
	{
		FACEPosition P;
		P.CellId = int32(0xA9B40000u);
		P.Location = FVector(84.0, 12.0, 0.0) + Meters;
		const double Half = FMath::DegreesToRadians(HeadingDeg) * 0.5;
		P.RotationW = float(FMath::Cos(Half));
		P.RotationXYZ = FVector(0.0, 0.0, -FMath::Sin(Half));
		return P;
	}

	FACEWorldObject Creature(int32 Guid, double East, double North, double Up = 0.0)
	{
		FACEWorldObject O;
		O.Guid = Guid;
		O.Name = FString::Printf(TEXT("Creature %d"), Guid);
		O.ItemType = ACEItemType::Creature;
		O.ObjectDescriptionFlags = ACEObjectDescFlag::Attackable;
		O.RadarBehavior = ACERadarBehavior::ShowMovement;
		O.bHasPosition = true;
		O.Position = Holtburg(0.0, FVector(East, North, Up));
		return O;
	}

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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpWorldTest, "PersonalDump.UILayouts.World",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpWorldTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpWorld;
	if (!CanDraw(*this))
	{
		return true;
	}
	FChatWorld W(TEXT("LayoutDumpWorld"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	FDefaults Defaults;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	PersonalUIHud::SetCharacterForTests(TEXT("test/layoutdump"));
	ON_SCOPE_EXIT
	{
		PersonalUIWindows::CloseAll();
		Dest::ResetForTests();
		PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
		PersonalUIWorld::ResetForTests();
		Compass::ResetForTests();
		PersonalUIHud::SetCharacterForTests(FString());
		Chat::SetActiveForTests(TOptional<bool>());
		FPersonalUIMapSource::Get().Shutdown();
	};
	Chat::SetActiveForTests(true);
	for (const int32 Scale : Scales())
	{
		auto Css = [Scale](float V) { return PersonalUISizes::CssPx(V, Scale); };
		const FIntPoint Screen = SetStep(Scale, FVector2D(1000.0, 800.0));

		// The main chat window with lines of several colors, one long enough to wrap; then chat window 1 to 4 with a line each.
		PersonalUIWindows::CloseAll();
		W.Show(Scale, Screen, FIntRect(Css(30.f), Css(380.f), Css(30.f) + Css(660.f), Css(380.f) + Css(210.f)));
		if (Chat::IsExpanded())
		{
			Chat::ToggleExpanded(TEXT("test"));
			W.Show(Scale, Screen, FIntRect(Css(30.f), Css(380.f), Css(30.f) + Css(660.f), Css(380.f) + Css(210.f)));
		}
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
		DumpDesk(*this, TEXT("chat"), TEXT("main"), Scale, Chat::WindowId, Screen);
		for (int32 N = 1; N <= 4; ++N)
		{
			PersonalUIWindows::CloseAll();
			W.ShowWindow(N, FIntRect(Css(40.f), Css(60.f), Css(40.f) + Css(510.f), Css(60.f) + Css(150.f)));
			D.MoveTo(Chat::WindowIdOf(N), FIntPoint(Css(40.f), Css(60.f)));
			DumpDesk(*this, TEXT("chat"), FString::Printf(TEXT("window_%d"), N), Scale, Chat::WindowIdOf(N), Screen);
			Chat::SetWindowOpen(N, false, TEXT("test"));
		}

		// The Compass at Holtburg with creatures, a player, a portal, two fellows (one the leader) and a destination.
		PersonalUIWindows::CloseAll();
		Dest::ResetForTests();
		PersonalUIWorld::ResetForTests();
		Compass::ResetForTests();
		Compass::SetUiLockForTests(true);
		const FACEPosition Here = Holtburg(20.0);
		Compass::FTestWorld World;
		World.World.Self = Self;
		{
			FACEWorldObject Me;
			Me.Guid = Self;
			Me.bIsPlayer = true;
			Me.bHasPosition = true;
			Me.Position = Here;
			World.Objects.Add(Me);
			World.Objects.Add(Creature(10, 30.0, 20.0));
			World.Objects.Add(Creature(11, 38.0, 26.0));
			World.Objects.Add(Creature(12, -45.0, 60.0, 9.0));
			World.Objects.Add(Creature(13, -70.0, -30.0));
			FACEWorldObject Other = Creature(14, 15.0, -50.0);
			Other.bIsPlayer = true;
			Other.ItemType = 0;
			Other.ObjectDescriptionFlags = 0;
			World.Objects.Add(Other);
			FACEWorldObject Portal;
			Portal.Guid = 15;
			Portal.ItemType = ACEItemType::Portal;
			Portal.RadarBehavior = ACERadarBehavior::ShowAlways;
			Portal.ObjectDescriptionFlags = ACEObjectDescFlag::Portal;
			Portal.bHasPosition = true;
			Portal.Position = Holtburg(0.0, FVector(80.0, -60.0, 0.0));
			World.Objects.Add(Portal);
			FACEWorldObject Fellow = Other;
			Fellow.Guid = 16;
			Fellow.Position = Holtburg(0.0, FVector(-20.0, 15.0, 0.0));
			World.Objects.Add(Fellow);
			FACEWorldObject Leader = Other;
			Leader.Guid = 17;
			Leader.Position = Holtburg(0.0, FVector(-28.0, 22.0, 0.0));
			World.Objects.Add(Leader);
			World.World.Fellowship.bValid = true;
			World.World.Fellowship.LeaderGuid = 17;
			FACEFellowshipMember A, B;
			A.Guid = 16;
			B.Guid = 17;
			World.World.Fellowship.Members = {A, B};
			World.World.Selected = 11;
		}
		Compass::SetWorldForTests(World);
		PersonalUIWorld::SetPlayerForTests(Here);
		Compass::SetRotating(false, TEXT("test"));
		Compass::SetZoomMeters(300.0, nullptr);
		Dest::Set(ACEWaypoint::Coordinates(Here) + FVector2D(90.0, 70.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		Compass::Sync();
		D.MoveTo(Compass::WindowId, FIntPoint(Css(40.f), Css(40.f)));
		{
			// Paint until the round map is loaded.
			FPersonalUIMapSource& Source = FPersonalUIMapSource::Get();
			const TSharedRef<SWidget> Scene = DeskScene();
			const double Start = FPlatformTime::Seconds();
			bool bReady = false;
			while (!bReady && FPlatformTime::Seconds() - Start < 180.0)
			{
				Paint(Scene, Screen);
				Source.Tick();
				bReady = Source.FarTexture() != nullptr && !Source.IsLoading(SPersonalUICompass::ViewName());
				FPlatformProcess::Sleep(0.005f);
			}
			TestTrue(FString::Printf(TEXT("%d%%: the Compass's map is loaded"), Scale), bReady);
		}
		DumpDesk(*this, TEXT("compass"), TEXT("holtburg"), Scale, Compass::WindowId, Screen);
	}
	PersonalUIWindows::CloseAll();
	return true;
}
#endif
