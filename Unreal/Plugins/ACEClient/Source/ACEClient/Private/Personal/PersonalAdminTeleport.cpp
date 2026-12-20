#include "Personal/PersonalAdminTeleport.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Personal/PersonalFreeCamera.h"
#include "Personal/UI/PersonalUIMapDestination.h"

namespace PersonalAdminTeleport
{
namespace
{
	TAutoConsoleVariable<int32> CVarClick(TEXT("personal.Admin.TeleportOnDestinationClick"), 0,
		TEXT("1 a click on the destination's Coordinates on the World, Map page teleports an admin character there (@tele), with the Development Dashboard only; 0 the page as for players."));
	TFunction<void(const FString&)> TestSink;

	/** The game instance of the game world: the client's, or a test's. */
	UGameInstance* FindGame()
	{
		if (!GEngine) return nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
			if ((Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE) && Context.OwningGameInstance) return Context.OwningGameInstance;
		return nullptr;
	}

	FAutoConsoleCommand CommandTeleport(TEXT("personal.Admin.TeleportToDestination"),
		TEXT("Teleports an admin character to the Map's destination (@tele), with the Development Dashboard only. Nothing without a destination or for one in a dungeon."),
		FConsoleCommandDelegate::CreateLambda([]
		{
			UGameInstance* Game = FindGame();
			if (!PersonalFreeCamera::HasDashboard(Game))
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalAdminTeleport: not sent, it needs the Development Dashboard"));
				return;
			}
			Send(Game, TEXT("Admin tab button"));
		}));
}

FString Line(const FPersonalUIMapDestination& Destination, bool bHas)
{
	if (!bHas || Destination.DungeonLandblock != 0) return FString();
	// Waypoint's coordinates: X east, Y north.
	const double North = Destination.Coordinates.Y, East = Destination.Coordinates.X;
	return FString::Printf(TEXT("@tele %.4f%c %.4f%c"), FMath::Abs(North), North < 0. ? TEXT('S') : TEXT('N'), FMath::Abs(East), East < 0. ? TEXT('W') : TEXT('E'));
}

bool IsClickOn(const UGameInstance* Game)
{
	return CVarClick.GetValueOnGameThread() != 0 && PersonalFreeCamera::HasDashboard(Game);
}

bool Send(UGameInstance* Game, const TCHAR* Why)
{
	const FString Text = Line(PersonalUIMapDestination::Get(), PersonalUIMapDestination::Has());
	if (Text.IsEmpty())
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalAdminTeleport: not sent (%s), %s"), Why, PersonalUIMapDestination::Has() ? TEXT("the destination is in a dungeon") : TEXT("no destination"));
		return false;
	}
	if (TestSink)
	{
		TestSink(Text);
		return true;
	}
	UACEClientSubsystem* Client = Game ? Game->GetSubsystem<UACEClientSubsystem>() : nullptr;
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	if (!Session || Client->GetSessionState() != EACESessionState::InWorld) return false;
	Session->SendTalk(Text);
	UE_LOG(LogTemp, Display, TEXT("PersonalAdminTeleport: sent '%s' (%s)"), *Text, Why);
	return true;
}

bool TakeDestinationClick()
{
	UGameInstance* Game = FindGame();
	return IsClickOn(Game) && Send(Game, TEXT("Map page click"));
}

void SetSinkForTests(TFunction<void(const FString&)> Sink)
{
	TestSink = MoveTemp(Sink);
}
}
