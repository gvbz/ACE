#include "HAL/IConsoleManager.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIWorld.h"

namespace
{
	FAutoConsoleCommand PersonalUIMapCommand(TEXT("personal.UI.Map"),
		TEXT("New interface, the map: dest <coordinates> (the destination, as 42.1N, 33.6E); dest clear; center (back to the character); stay (the view stops following); "
			"zoom <meters across>; fill <0|1> (Fill Walkable Areas); where <piece> (map build 2's pieces; see PersonalUIMapPage)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const FString Rest = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
			if (Verb == TEXT("dest"))
			{
				if (Rest.TrimStartAndEnd().Equals(TEXT("clear"), ESearchCase::IgnoreCase))
				{
					PersonalUIMapDestination::Clear(TEXT("console"));
				}
				else if (!PersonalUIMapDestination::SetFromText(Rest, TEXT("console")))
				{
					PersonalUIWorld::Log(FString::Printf(TEXT("(console): '%s' is no coordinate pair (as 42.1N, 33.6E)"), *Rest));
				}
			}
			else if (Verb == TEXT("center"))
			{
				PersonalUIWorld::CenterOnCharacter(TEXT("console"));
			}
			else if (Verb == TEXT("stay"))
			{
				PersonalUIWorld::StopFollowing(TEXT("console"));
			}
			else if (Verb == TEXT("zoom"))
			{
				const FACEPosition Player = PersonalUIWorld::Player();
				const bool bDungeon = PersonalUIWorld::IsIndoors(Player) && PersonalUIWorld::Show(PersonalUIWorld::EShow::DungeonLayout);
				PersonalUIWorld::SetZoomMeters(bDungeon, FCString::Atod(*Rest), TEXT("console"));
			}
			else if (Verb == TEXT("fill") && Args.Num() > 1)
			{
				// For measured runs: Fill Walkable Areas, as the Map page's check box.
				PersonalUIWorld::SetShow(PersonalUIWorld::EShow::FillWalkableAreas, FCString::Atoi(*Rest) != 0, TEXT("console"));
			}
			else if (Verb == TEXT("where"))
			{
				PersonalUIWorld::Where(Rest);
			}
			PersonalUIWorld::Log(TEXT("(console): ") + PersonalUIWorld::Describe());
		}));
}
