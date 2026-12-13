// New interface, item database: the run-only console verbs (plan 42, "Interim": personal.UI.ItemDb list|char|import|where).
#include "Personal/UI/PersonalUIItemDb.h"
#include "HAL/IConsoleManager.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalUIServerWindows.h"

namespace PersonalUIItemDbCommands
{
	using namespace PersonalUIItemDb;

	void Out(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: ItemDb (console) %s"), *Text);
	}

	FString ItemLine(const FItem& It)
	{
		return FString::Printf(TEXT("0x%08X '%s' class %d stack %d %s%s %s%s"), uint32(It.Guid), *It.Name, It.Class, It.Stack, PlaceName(It.Place),
			It.Place == EPlace::Pack ? *FString::Printf(TEXT(" 0x%08X"), uint32(It.Container)) : It.Place == EPlace::Worn
				? *FString::Printf(TEXT(" slot 0x%llX"), It.WornSlot) : TEXT(""),
			It.HasDetails() ? *FString::Printf(TEXT("details (%d ints, %d spells)"), It.Details->Ints.Num(), It.Details->Spells.Num())
				: It.bWantsDetails ? TEXT("details wanted") : TEXT("no details needed"),
			It.bStale ? TEXT(", stale") : TEXT(""));
	}

	/** The Global Inventory plugin: installed, enabled, and the interface switch's remembered state. */
	FString PluginState()
	{
		UACEClientSubsystem* C = PersonalUIServerWindows::Client();
		UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		const UACEPluginSubsystem* Plugins = GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr;
		const UPersonalNewInterfaceSubsystem* NI = GI ? GI->GetSubsystem<UPersonalNewInterfaceSubsystem>() : nullptr;
		const TSharedPtr<FACEClientPlugin>* P = Plugins ? Plugins->Plugins.FindByPredicate([](const TSharedPtr<FACEClientPlugin>& X) { return X && X->Id == TEXT("global_inventory"); }) : nullptr;
		const TOptional<bool> Before = NI ? NI->GetSwitch().GetGlobalInventoryBefore() : TOptional<bool>();
		return FString::Printf(TEXT("plugin global_inventory %s; new interface %s; remembered before %s"), P ? ((*P)->Enabled ? TEXT("enabled") : TEXT("disabled")) : TEXT("not installed"),
			NI && NI->GetSwitch().IsApplied() ? TEXT("on") : TEXT("off"), Before.IsSet() ? (*Before ? TEXT("on") : TEXT("off")) : TEXT("none"));
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.ItemDb"),
		TEXT("New interface, item database: where (state, file, size); list (saved characters of this server); char <name> [all] (its counts and items); import <path> (a Virindi Global Inventory .db). For a test run: item <hex id>; drop <hex id>|wcid <n>; put <hex id> <hex container>; plugin <0|1>."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("where"));
			if (Verb == TEXT("where"))
			{
				Out(Describe());
				Out(PluginState());
				const FString Server = CurrentServer(), Character = CurrentCharacter();
				if (!Server.IsEmpty())
				{
					Out(FString::Printf(TEXT("file %s, %lld bytes"), *Store::PathOf(Server, Character), Store::FileSize(Server, Character)));
				}
			}
			else if (Verb == TEXT("list"))
			{
				const TArray<FString> Names = SavedCharacters();
				Out(FString::Printf(TEXT("%d saved characters of %s"), Names.Num(), *CurrentServer()));
				for (const FString& Name : Names)
				{
					FCharacter C;
					if (GetCharacter(Name, C))
					{
						Out(FString::Printf(TEXT("  %s: %d items, %d storages, updated %lld%s, %lld bytes"), *Name, C.ItemCount(), C.Storages.Num(), C.Updated,
							C.bImported ? TEXT(", imported") : TEXT(""), Store::FileSize(CurrentServer(), Name)));
					}
				}
			}
			else if (Verb == TEXT("char") && Args.Num() > 1)
			{
				const bool bAll = Args.Num() > 2 && Args.Last().ToLower() == TEXT("all");
				const FString Name = FString::Join(TArrayView<const FString>(Args).Slice(1, Args.Num() - 1 - (bAll ? 1 : 0)), TEXT(" "));
				FCharacter C;
				if (!GetCharacter(Name, C))
				{
					Out(FString::Printf(TEXT("%s: not saved"), *Name));
					return;
				}
				int32 Wanted = 0, Have = 0, Stale = 0;
				for (const FItem& It : C.Items)
				{
					Wanted += It.bWantsDetails;
					Have += It.bWantsDetails && It.HasDetails();
					Stale += It.bStale;
				}
				Out(FString::Printf(TEXT("%s: %d items (%d want details, %d have them, %d stale), %d storages%s"), *Name, C.Items.Num(), Wanted, Have, Stale,
					C.Storages.Num(), C.bImported ? TEXT(", imported") : TEXT("")));
				const int32 Shown = bAll ? C.Items.Num() : FMath::Min(10, C.Items.Num());
				for (int32 I = 0; I < Shown; ++I)
				{
					Out(TEXT("  ") + ItemLine(C.Items[I]));
				}
				for (const FStorage& St : C.Storages)
				{
					Out(FString::Printf(TEXT("  storage '%s' 0x%08X: %d items, saved %lld"), *St.Name, uint32(St.Guid), St.Items.Num(), St.Saved));
					for (int32 I = 0; I < St.Items.Num() && (bAll || I < 5); ++I)
					{
						Out(TEXT("    ") + ItemLine(St.Items[I]));
					}
				}
			}
			else if (Verb == TEXT("import") && Args.Num() > 1)
			{
				const FString Path = FString::Join(TArrayView<const FString>(Args).Slice(1, Args.Num() - 1), TEXT(" ")).TrimQuotes();
				FString Why;
				Out(StartImport(Path, Why) ? FString::Printf(TEXT("import of %s started"), *Path) : FString::Printf(TEXT("import not started: %s"), *Why));
			}
			else if (Verb == TEXT("item") && Args.Num() > 1)
			{
				// <hex id>: the item as the store has it (the character's own, or in a storage).
				const int32 Guid = int32(FParse::HexNumber(*Args[1]));
				const FCharacter* C = Current();
				const FItem* It = C ? C->FindItem(Guid) : nullptr;
				FString Where = TEXT("own");
				if (C && !It)
				{
					for (const FStorage& St : C->Storages)
					{
						It = St.Items.FindByPredicate([Guid](const FItem& X) { return X.Guid == Guid; });
						if (It)
						{
							Where = FString::Printf(TEXT("storage '%s'"), *St.Name);
							break;
						}
					}
				}
				Out(It ? FString::Printf(TEXT("item %08X (%s): %s"), uint32(Guid), *Where, *ItemLine(*It)) : FString::Printf(TEXT("item %08X: not in the store"), uint32(Guid)));
			}
			else if ((Verb == TEXT("drop") || Verb == TEXT("put") || Verb == TEXT("merge") || Verb == TEXT("plugin")) && Args.Num() > 1)
			{
				// For a test run: drop <hex id> | drop wcid <n> (every carried stack of that class) | put <hex id> <hex container> | plugin <0|1>
				// (the Global Inventory plugin enabled or disabled, as its Plugin Manager switch).
				UACEClientSubsystem* Client = PersonalUIServerWindows::Client();
				const TSharedPtr<FACESession> S = Client ? Client->GetSession() : nullptr;
				if (!S)
				{
					Out(TEXT("not in the world"));
					return;
				}
				if (Verb == TEXT("plugin"))
				{
					if (UACEPluginSubsystem* Plugins = Client->GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
					{
						Plugins->SetEnabled(TEXT("global_inventory"), FCString::Atoi(*Args[1]) != 0);
					}
					Out(PluginState());
				}
				else if (Verb == TEXT("merge") && Args.Num() > 3)
				{
					const int32 From = int32(FParse::HexNumber(*Args[1])), To = int32(FParse::HexNumber(*Args[2])), Amount = FCString::Atoi(*Args[3]);
					Client->SendStackableMerge(From, To, Amount);
					Out(FString::Printf(TEXT("merge %d of %08X into %08X"), Amount, uint32(From), uint32(To)));
				}
				else if (Verb == TEXT("put") && Args.Num() > 2)
				{
					const int32 Item = int32(FParse::HexNumber(*Args[1])), Into = int32(FParse::HexNumber(*Args[2]));
					Client->SendPutItemInContainer(Item, Into, 0, false);
					Out(FString::Printf(TEXT("put %08X into %08X"), uint32(Item), uint32(Into)));
				}
				else if (Args[1].ToLower() == TEXT("wcid") && Args.Num() > 2)
				{
					const int32 Wcid = FCString::Atoi(*Args[2]);
					const int32 Player = S->GetPlayerGuid();
					TArray<int32> Drop;
					for (const TPair<int32, FACEWorldObject>& P : S->GetWorldObjects())
					{
						FACEWorldObject Pack;
						const bool bCarried = P.Value.WielderId == 0 && (P.Value.ContainerId == Player
							|| (P.Value.ContainerId != 0 && S->GetWorldObject(P.Value.ContainerId, Pack) && Pack.ContainerId == Player));
						if (P.Value.WeenieClassId == Wcid && bCarried)
						{
							Drop.Add(P.Key);
						}
					}
					for (const int32 Item : Drop)
					{
						Client->SendDropItem(Item);
						Out(FString::Printf(TEXT("drop %08X (class %d)"), uint32(Item), Wcid));
					}
				}
				else
				{
					const int32 Item = int32(FParse::HexNumber(*Args[1]));
					Client->SendDropItem(Item);
					Out(FString::Printf(TEXT("drop %08X"), uint32(Item)));
				}
			}
			else
			{
				Out(TEXT("verbs: where | list | char <name> [all] | import <path of a .db> | item <hex> | drop <hex>|wcid <n> | put <hex> <hex> | plugin <0|1>"));
			}
		}));
}
