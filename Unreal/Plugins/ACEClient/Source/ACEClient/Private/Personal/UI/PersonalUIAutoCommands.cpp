#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISpells.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"

/**
 * New interface, automation build 2: the console verbs of the automatic features, for a scripted run on the test server
 * (personal.UI.Auto). They set a toggle, write what the client knows to the log, and set a test up as the mouse would.
 */
namespace PersonalUIAutoCommands
{
	using PersonalUIBackpack::EAuto;

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Auto (console) %s"), *Text);
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUIServerWindows::Client();
	}

	/** The items of a weenie class in the packs, in the inventory's order, each with its pack's place in the column (0: the main pack). */
	TArray<TPair<FPersonalUIBackpackItem, int32>> ItemsOf(int32 Wcid)
	{
		PersonalUIBackpack::ReadIfPossible();
		TArray<TPair<FPersonalUIBackpackItem, int32>> Out;
		const FPersonalUIBackpackSnapshot& S = PersonalUIBackpack::Current();
		for (int32 P = 0; P < S.Packs.Num(); ++P)
		{
			for (const FPersonalUIBackpackItem& Item : S.Packs[P].Items)
			{
				if (Item.Guid != 0 && Item.WeenieClass == Wcid)
				{
					Out.Add({Item, P});
				}
			}
		}
		return Out;
	}

	int32 NthOf(int32 Wcid, int32 N)
	{
		const TArray<TPair<FPersonalUIBackpackItem, int32>> Items = ItemsOf(Wcid);
		return Items.IsValidIndex(N - 1) ? Items[N - 1].Key.Guid : 0;
	}

	bool Which(const FString& Name, EAuto& Out)
	{
		if (Name == TEXT("combine")) { Out = EAuto::Combine; return true; }
		if (Name == TEXT("recharge")) { Out = EAuto::Recharge; return true; }
		if (Name == TEXT("buy")) { Out = EAuto::BuyComponents; return true; }
		return false;
	}

	void LogState()
	{
		const PersonalUIAuto::FAction& A = PersonalUIAuto::LastAction();
		Log(FString::Printf(TEXT("state: Auto Combine %d, Recharge Equipment %d, Automatically Buy Spell Components %d; looks %d, actions %d, questions %d; waits for: %s; last action kind %d item 0x%08X target 0x%08X"),
			PersonalUIAuto::IsOn(EAuto::Combine), PersonalUIAuto::IsOn(EAuto::Recharge), PersonalUIAuto::IsOn(EAuto::BuyComponents), PersonalUIAuto::NumLooks(),
			PersonalUIAuto::NumActions(), PersonalUIAuto::NumBuyQuestions(), PersonalUIAuto::WaitName(PersonalUIAuto::LastWait()), int32(A.Kind), uint32(A.Item), uint32(A.Target)));
	}

	void LogStacks(int32 Wcid)
	{
		const TArray<TPair<FPersonalUIBackpackItem, int32>> Items = ItemsOf(Wcid);
		TArray<FString> Parts;
		int32 Total = 0;
		for (const TPair<FPersonalUIBackpackItem, int32>& I : Items)
		{
			const bool bProtected = PersonalUIBackpack::IsProtected(PersonalUIBackpack::Current(), PersonalUIBackpack::OpenPacks(), I.Key.Guid);
			Parts.Add(FString::Printf(TEXT("0x%08X %d of %d in pack %d%s"), uint32(I.Key.Guid), FMath::Max(1, I.Key.Count), I.Key.MaxStack, I.Value, bProtected ? TEXT(" protected") : TEXT("")));
			Total += FMath::Max(1, I.Key.Count);
		}
		Log(FString::Printf(TEXT("stacks of %d: %d stacks, %d in all: %s"), Wcid, Items.Num(), Total, *FString::Join(Parts, TEXT("; "))));
	}

	void LogSalvage()
	{
		PersonalUIBackpack::ReadIfPossible();
		UACEClientSubsystem* C = Client();
		TArray<FString> Parts;
		int32 Ust = 0;
		const FPersonalUIBackpackSnapshot& S = PersonalUIBackpack::Current();
		for (int32 P = 0; P < S.Packs.Num(); ++P)
		{
			for (const FPersonalUIBackpackItem& Item : S.Packs[P].Items)
			{
				if (Item.WeenieClass == PersonalUIAuto::UstWeenieClass)
				{
					Ust = Item.Guid;
				}
				if (Item.Guid != 0 && PersonalUIBackpack::IsSalvage(Item))
				{
					FACEWorldObject Obj;
					const float Work = C && C->GetWorldObject(Item.Guid, Obj) ? Obj.SalvageWorkmanship : -1.f;
					Parts.Add(FString::Printf(TEXT("0x%08X material %d workmanship %.2f (number %d) units %d in pack %d"), uint32(Item.Guid), Item.MaterialType, Work,
						PersonalUIAuto::WorkNumber(Work), Item.Structure, P));
				}
			}
		}
		Log(FString::Printf(TEXT("salvage: Ust 0x%08X; %d bags: %s"), uint32(Ust), Parts.Num(), *FString::Join(Parts, TEXT("; "))));
	}

	void LogMana()
	{
		PersonalUIBackpack::ReadIfPossible();
		UACEClientSubsystem* C = Client();
		if (!C)
		{
			return;
		}
		TArray<FString> Worn, Stones;
		const FPersonalUIBackpackSnapshot& S = PersonalUIBackpack::Current();
		const auto Describe = [C](const FPersonalUIBackpackItem& Item)
		{
			FACEWorldObject Obj;
			C->GetWorldObject(Item.Guid, Obj);
			return FString::Printf(TEXT("0x%08X '%s' mana %d of %d%s"), uint32(Item.Guid), *Obj.Name, Obj.ItemCurrentMana, Obj.ItemMaximumMana, (Item.Effects & 1) != 0 ? TEXT(" glow") : TEXT(""));
		};
		for (const FPersonalUIBackpackItem& Item : S.Worn)
		{
			if (Item.Guid != 0)
			{
				Worn.Add(Describe(Item));
			}
		}
		for (const FPersonalUIBackpackPack& Pack : S.Packs)
		{
			for (const FPersonalUIBackpackItem& Item : Pack.Items)
			{
				if (Item.Guid != 0 && (uint32(Item.ItemType) & PersonalUIAuto::ManaStoneType) != 0)
				{
					Stones.Add(Describe(Item));
				}
			}
		}
		Log(FString::Printf(TEXT("mana (-1 unknown, -2 none): worn %d: %s"), Worn.Num(), *FString::Join(Worn, TEXT("; "))));
		Log(FString::Printf(TEXT("mana: stones %d: %s"), Stones.Num(), *FString::Join(Stones, TEXT("; "))));
	}

	void LogComponents()
	{
		PersonalUISpells::ReadNow();
		TArray<FString> Parts;
		for (const FPersonalUIComponent& Row : PersonalUISpells::Current().Components)
		{
			Parts.Add(FString::Printf(TEXT("%s (%d) held %d keep %d"), *Row.Name, Row.Wcid, Row.Held, Row.Keep));
		}
		const TSharedPtr<FACESession> S = Client() ? Client()->GetSession() : nullptr;
		Log(FString::Printf(TEXT("components: %s; vendor 0x%08X, funds %d"), *FString::Join(Parts, TEXT("; ")), uint32(S ? S->GetOpenVendorGuid() : 0), S ? S->GetVendorPurchaseFunds() : 0));
	}

	/** The frame rate over some seconds, counted from the frames drawn (one line at the end). */
	void MeasureFps(double Seconds, const FString& Label)
	{
		struct FCount
		{
			double Start = FPlatformTime::Seconds();
			int32 Frames = 0;
			double Worst = 0.0;
		};
		const TSharedRef<FCount> Count = MakeShared<FCount>();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Count, Seconds, Label](float Delta)
		{
			++Count->Frames;
			Count->Worst = FMath::Max(Count->Worst, double(Delta));
			const double Took = FPlatformTime::Seconds() - Count->Start;
			if (Took < Seconds)
			{
				return true;
			}
			Log(FString::Printf(TEXT("fps %s: %.1f over %.1f s (%d frames, %.2f ms a frame, longest %.1f ms); looks %d"), *Label, Count->Frames / Took, Took, Count->Frames,
				1000.0 * Took / Count->Frames, 1000.0 * Count->Worst, PersonalUIAuto::NumLooks()));
			return false;
		}));
	}

	void Run(const TArray<FString>& Args)
	{
		const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
		const int32 A1 = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		const int32 A2 = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;
		const int32 A3 = Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 0;
		UACEClientSubsystem* C = Client();
		EAuto Toggle;
		if (Verb == TEXT("on") && Args.Num() > 2 && Which(Args[1].ToLower(), Toggle))
		{
			PersonalUIAuto::SetOn(Toggle, A2 != 0);
			LogState();
		}
		else if (Verb == TEXT("log"))
		{
			LogState();
		}
		else if (Verb == TEXT("stacks"))
		{
			LogStacks(A1);
		}
		else if (Verb == TEXT("salvage"))
		{
			LogSalvage();
		}
		else if (Verb == TEXT("mana"))
		{
			LogMana();
		}
		else if (Verb == TEXT("components"))
		{
			LogComponents();
		}
		else if (Verb == TEXT("split") && C)
		{
			// <wcid> <amount> <pack>: that many off the largest stack into a pack of the column (0: the main pack), as the split box does.
			const TArray<TPair<FPersonalUIBackpackItem, int32>> Items = ItemsOf(A1);
			const FPersonalUIBackpackSnapshot& S = PersonalUIBackpack::Current();
			int32 Best = INDEX_NONE;
			for (int32 I = 0; I < Items.Num(); ++I)
			{
				if (Best == INDEX_NONE || Items[I].Key.Count > Items[Best].Key.Count)
				{
					Best = I;
				}
			}
			if (Best == INDEX_NONE || !S.Packs.IsValidIndex(A3) || A2 <= 0 || A2 >= Items[Best].Key.Count)
			{
				Log(FString::Printf(TEXT("split %d %d %d: no such stack, amount or pack"), A1, A2, A3));
				return;
			}
			C->SendStackableSplitToContainer(Items[Best].Key.Guid, S.Packs[A3].Guid, 0, A2);
			Log(FString::Printf(TEXT("split: %d of 0x%08X into pack %d"), A2, uint32(Items[Best].Key.Guid), A3));
		}
		else if (Verb == TEXT("protect"))
		{
			// <wcid> <n> <0|1>: the nth stack of the class, as Protect Items and Unprotect Items.
			const int32 Guid = NthOf(A1, A2);
			if (Guid != 0 && PersonalUIBackpack::OpenPacks().SetItemProtected(Guid, A3 != 0))
			{
				PersonalUIBackpack::OpenPacks().Save(PersonalUIBackpack::SavePath());
			}
			Log(FString::Printf(TEXT("protect: 0x%08X %s"), uint32(Guid), A3 != 0 ? TEXT("protected") : TEXT("not protected")));
		}
		else if (Verb == TEXT("protectpack"))
		{
			// <pack> <0|1>: a side pack of the column (1: the first), as Protect Pack and Unprotect Pack.
			PersonalUIBackpack::ReadIfPossible();
			const FPersonalUIBackpackSnapshot& S = PersonalUIBackpack::Current();
			const int32 Guid = A1 > 0 && S.Packs.IsValidIndex(A1) ? S.Packs[A1].Guid : 0;
			if (Guid != 0 && PersonalUIBackpack::OpenPacks().SetPackProtected(Guid, A2 != 0))
			{
				PersonalUIBackpack::OpenPacks().Save(PersonalUIBackpack::SavePath());
			}
			Log(FString::Printf(TEXT("protectpack %d: 0x%08X %s"), A1, uint32(Guid), A2 != 0 ? TEXT("protected") : TEXT("not protected")));
		}
		else if (Verb == TEXT("appraise") && C)
		{
			// <wcid> <n>: a quiet appraisal of the nth item of the class in the packs (the server's last appraised object, for its admin commands).
			int32 Guid = NthOf(A1, FMath::Max(1, A2));
			// Not in the packs: a worn item of the class.
			for (const FPersonalUIBackpackItem& Item : PersonalUIBackpack::Current().Worn)
			{
				FACEWorldObject Obj;
				if (Guid == 0 && Item.Guid != 0 && C->GetWorldObject(Item.Guid, Obj) && Obj.WeenieClassId == A1)
				{
					Guid = Item.Guid;
				}
			}
			if (Guid != 0)
			{
				PersonalUIAuto::MarkQuiet(Guid, FPlatformTime::Seconds());
				C->RequestBackgroundAppraisal(Guid);
			}
			Log(FString::Printf(TEXT("appraise: 0x%08X"), uint32(Guid)));
		}
		else if (Verb == TEXT("examine") && C)
		{
			// <wcid> <n>: the nth item of the class in the packs examined as the player does (its window opens). This, not a quiet
			// appraisal, leaves the item as the server's last appraised object, which its admin commands act on.
			const int32 Guid = NthOf(A1, FMath::Max(1, A2));
			if (Guid != 0)
			{
				C->SendIdentifyObject(Guid);
			}
			Log(FString::Printf(TEXT("examine: 0x%08X"), uint32(Guid)));
		}
		else if (Verb == TEXT("appraiseworn") && C)
		{
			// <n>: a quiet appraisal of the nth worn item.
			PersonalUIBackpack::ReadIfPossible();
			int32 Guid = 0, N = 0;
			for (const FPersonalUIBackpackItem& Item : PersonalUIBackpack::Current().Worn)
			{
				if (Item.Guid != 0 && ++N == FMath::Max(1, A1))
				{
					Guid = Item.Guid;
				}
			}
			if (Guid != 0)
			{
				PersonalUIAuto::MarkQuiet(Guid, FPlatformTime::Seconds());
				C->RequestBackgroundAppraisal(Guid);
			}
			Log(FString::Printf(TEXT("appraiseworn: 0x%08X"), uint32(Guid)));
		}
		else if (Verb == TEXT("wear"))
		{
			// <wcid>: the first item of the class used, as a double click (worn).
			const int32 Guid = NthOf(A1, 1);
			if (Guid != 0)
			{
				PersonalUIBackpack::ItemDoubleClicked(Guid);
			}
			Log(FString::Printf(TEXT("wear: 0x%08X"), uint32(Guid)));
		}
		else if (Verb == TEXT("keep") && C)
		{
			// <wcid> <amount>: a Components row's Keep, as its field sends it.
			C->SendSetDesiredComponentLevel(A1, A2);
			Log(FString::Printf(TEXT("keep: %d of %d"), A2, A1));
		}
		else if (Verb == TEXT("usenear") && C)
		{
			// <wcid>: the object of that class in the world (not carried) is used, as a double click on it (a vendor opens its window).
			const TSharedPtr<FACESession> S = C->GetSession();
			int32 Guid = 0;
			if (S)
			{
				for (const TPair<int32, FACEWorldObject>& Pair : S->GetWorldObjects())
				{
					if (Pair.Value.WeenieClassId == A1 && Pair.Value.ContainerId == 0 && Pair.Value.WielderId == 0)
					{
						Guid = Pair.Key;
					}
				}
			}
			if (Guid != 0)
			{
				C->SendUseItem(Guid);
			}
			Log(FString::Printf(TEXT("usenear %d: 0x%08X"), A1, uint32(Guid)));
		}
		else if ((Verb == TEXT("appraiseworld") || Verb == TEXT("pickup")) && C)
		{
			// <wcid>: an object of that class lying in the world: appraised quietly (the server's last appraised object, which its
			// admin commands act on; an item in the packs is not one), or picked up into the main pack.
			const TSharedPtr<FACESession> S = C->GetSession();
			int32 Guid = 0;
			if (S)
			{
				for (const TPair<int32, FACEWorldObject>& Pair : S->GetWorldObjects())
				{
					if (Pair.Value.WeenieClassId == A1 && Pair.Value.ContainerId == 0 && Pair.Value.WielderId == 0 && Pair.Value.ParentGuid == 0)
					{
						Guid = Pair.Key;
					}
				}
			}
			if (Guid != 0 && Verb == TEXT("pickup"))
			{
				C->SendPutItemInContainer(Guid, C->GetPlayerGuid(), 0, false);
			}
			else if (Guid != 0)
			{
				PersonalUIAuto::MarkQuiet(Guid, FPlatformTime::Seconds());
				C->RequestBackgroundAppraisal(Guid);
			}
			Log(FString::Printf(TEXT("%s %d: 0x%08X"), *Verb, A1, uint32(Guid)));
		}
		else if (Verb == TEXT("answer") && Args.Num() > 1)
		{
			// <Yes|No>: the open question window's button.
			const TSharedPtr<SPersonalUIConfirm> Q = PersonalUIQuestion::Current();
			Log(FString::Printf(TEXT("answer %s: %s"), *Args[1], Q ? TEXT("a question is open") : TEXT("no question is open")));
			if (Q)
			{
				Q->Answer(Args[1], TEXT("console"));
			}
		}
		else if (Verb == TEXT("question"))
		{
			Log(FString::Printf(TEXT("question: %s"), PersonalUIQuestion::Current() ? TEXT("open") : TEXT("none")));
		}
		else if (Verb == TEXT("drag"))
		{
			// <wcid>|0: begins a drag of the first item of the class at the pointer (held until drag 0), or ends it.
			if (A1 == 0)
			{
				PersonalUIBackpack::CancelDrag();
				Log(TEXT("drag: ended"));
			}
			else
			{
				const int32 Guid = NthOf(A1, 1);
				const bool bBegun = Guid != 0 && FSlateApplication::IsInitialized() && PersonalUIBackpack::BeginDrag(Guid, FSlateApplication::Get().GetCursorPos());
				Log(FString::Printf(TEXT("drag: 0x%08X %s"), uint32(Guid), bBegun ? TEXT("begun") : TEXT("not begun")));
			}
		}
		else if (Verb == TEXT("fps") && Args.Num() > 2)
		{
			MeasureFps(FMath::Max(1.0, FCString::Atod(*Args[1])), Args[2]);
		}
		else
		{
			Log(TEXT("verbs: on <combine|recharge|buy> <0|1>; log; stacks <wcid>; salvage; mana; components; split <wcid> <amount> <pack>; protect <wcid> <n> <0|1>; protectpack <pack> <0|1>; "
				"appraise <wcid> <n>; examine <wcid> <n>; appraiseworn <n>; appraiseworld <wcid>; pickup <wcid>; wear <wcid>; keep <wcid> <amount>; usenear <wcid>; answer <Yes|No>; question; drag <wcid>|0; fps <seconds> <label>"));
		}
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.Auto"),
		TEXT("New interface, automation build 2: the automatic features. on <combine|recharge|buy> <0|1> (a toggle); log (the toggles, looks, actions, what it waits for); "
			"stacks <wcid>, salvage, mana, components (what the client knows, to the log). For a test run: split <wcid> <amount> <pack> (off the largest stack into a pack of "
			"the column, 0 the main pack); protect <wcid> <n> <0|1>; protectpack <pack> <0|1> (a side pack of the column, 1 the first); appraise <wcid> <n>, appraiseworn <n> and appraiseworld <wcid> (a quiet appraisal); examine <wcid> <n> (as the player examines it: the server's last appraised object, for its admin commands); pickup <wcid> (an object lying in the world into the main pack); "
			"wear <wcid>; keep <wcid> <amount> (a Components row's Keep); usenear <wcid> (uses that object in the world, such as a vendor); answer <Yes|No> and question "
			"(the open question window); drag <wcid>|0 (holds a drag of an item, ends it); fps <seconds> <label> (the frame rate over that time)."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Run));
}
