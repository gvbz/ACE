// New interface, Hover Descriptions: the option and the card in the game (PersonalUIHoverCardLive.h).
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Containers/Ticker.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/PersonalObjectClass.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIHoverCardWidget.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUIItemDbCollect.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUISpellsPage.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "UI/ACEAppraisalFormatting.h"
#include "UI/ACERetailObjectNames.h"
#include "Widgets/SWindow.h"

// Inside the card's namespace: its names are seen with no using directive, which a unity build would carry into the next file.
namespace PersonalUIHoverCard::LiveData
{
	using PersonalUIItemDb::FDetails;

	struct FKept
	{
		TSharedPtr<const FDetails> Details;
		/** Unix seconds. */
		int64 At = 0;
	};

	struct FState
	{
		TOptional<bool> TestActive;
		TOptional<FEnv> TestEnv;
		/** Details from a hover's own appraisal (an item the item database does not hold), by item. */
		TMap<int32, FKept> Kept;
		/** When each item was asked, the requests waited for, and the items the server refused. */
		TMap<int32, double> Asked;
		TMap<int32, double> Waiting;
		TSet<int32> Refused;
		/** A run's items whose examine text is logged at their next reply. */
		TSet<int32> LogExamine;
		int32 Requests = 0;
		double LastWait = -1.0;
		// The card open now, where, and for which pointer.
		TWeakPtr<SPersonalUIHoverCard> Open;
		TWeakPtr<SPersonalUIPopupAnchor> OpenAnchor;
		FVector2D OpenPointer = FVector2D::ZeroVector;
		FSlateRect OpenBounds;
		/** The card's top left as placed (desktop pixels). */
		FVector2D OpenAt = FVector2D::ZeroVector;
		// Holding Shift: the keys, whether the pointer left the held card's slot, and that slot.
		bool bShiftLeft = false;
		bool bShiftRight = false;
		bool bKeys = false;
		bool bAway = false;
		TWeakPtr<const SWidget> Slot;
		/** A slot was given (at the opening or a leave): its going away closes a held card (prompt 3). */
		bool bSlot = false;
		/** Plan 57: the open card is a record's (a Global Inventory row), and whether its row is still shown. */
		bool bRecord = false;
		TFunction<bool()> Alive;
		/** While a card is held: the check of its slot and item (CheckHeld), a few times a second. The game's focus event. */
		FTSTicker::FDelegateHandle HeldCheck;
		FDelegateHandle ActiveHandle;
		int32 SidesOpened = 0;
		// The short effect lines, read once.
		TOptional<FString> EffectsPath;
		TMap<int32, FString> Effects;
		bool bEffectsRead = false;
		int32 EffectLoads = 0;
		TWeakPtr<FACESession> Listened;
		FDelegateHandle AppraisalHandle;
		int32 Opened = 0;
		double BuildMsMax = 0.0;
	};

	FState& S()
	{
		static FState St;
		return St;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: HoverCard %s"), *Text);
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUIServerWindows::Client();
	}

	UACEDatSubsystem* Dat()
	{
		UACEClientSubsystem* C = Client();
		return C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	}

	FString MaterialName(int32 Material)
	{
		return Material >= 1 && Material <= 77 ? FString(ACERetailObjectNames::GetMaterialTypeName(uint32(Material))) : FString();
	}

	FString SpellName(int32 Id)
	{
		UACEDatSubsystem* D = Dat();
		FString Name;
		uint32 Icon = 0;
		return D && D->TryGetSpellInfo(uint32(Id), Name, Icon) && !Name.IsEmpty() ? Name : FString::Printf(TEXT("Spell %d"), Id);
	}

	/** The details the item database has of an item (its packs, worn items and storages). */
	TSharedPtr<const FDetails> DetailsOfItem(int32 Guid)
	{
		const PersonalUIItemDb::FItem* Stored = nullptr;
		if (const PersonalUIItemDb::FCharacter* Character = PersonalUIItemDb::Current())
		{
			Stored = Character->FindItem(Guid);
			for (int32 I = 0; !Stored && I < Character->Storages.Num(); ++I)
			{
				Stored = Character->Storages[I].Items.FindByPredicate([Guid](const PersonalUIItemDb::FItem& It) { return It.Guid == Guid; });
			}
		}
		return Stored ? Stored->Details : nullptr;
	}

	bool LiveItem(int32 Guid, FItem& Out)
	{
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (!Session)
		{
			return false;
		}
		const FACEWorldObject* O = Session->GetWorldObjects().Find(Guid);
		if (!O)
		{
			// A vendor's ware is known from its list only.
			O = Session->GetVendorMerchandise().FindByPredicate([Guid](const FACEWorldObject& Each) { return Each.Guid == Guid; });
		}
		if (!O || O->Name.IsEmpty())
		{
			return false;
		}
		Out = FItem();
		Out.Guid = Guid;
		// The name as the Backpack's tooltip and the examine window's title have it (its material in front).
		Out.Name = ACERetailObjectNames::Name(*O);
		if (Out.Name.IsEmpty())
		{
			Out.Name = PersonalUIItemDb::Collect::FullName(O->Name, MaterialName(O->MaterialType));
		}
		Out.Icon.Icon = O->IconId;
		Out.Icon.Overlay = O->IconOverlayId;
		Out.Icon.Underlay = O->IconUnderlayId;
		Out.Icon.Effects = O->UiEffects;
		Out.Icon.ItemType = int32(O->ItemType);
		Out.Class = int32(PersonalObjectClass::Classify(*O));
		Out.Material = O->MaterialType;
		Out.Value = O->Value;
		Out.Burden = O->Burden;
		Out.Structure = O->Structure;
		Out.MaxStructure = O->MaxStructure;
		Out.Workmanship = O->SalvageWorkmanship >= 0.f ? double(O->SalvageWorkmanship) : -1.0;
		Out.Coverage = O->ClothingPriority;
		Out.ValidSlots = O->ValidLocations;
		Out.UseSpell = O->SpellDID;
		Out.bWielded = O->WielderId != 0 && O->WielderId == Session->GetPlayerGuid();
		Out.Details = DetailsOfItem(Guid);
		return true;
	}

	FViewer LiveViewer()
	{
		FViewer V;
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (!C || !Session)
		{
			return V;
		}
		const FACEPlayerVitals& P = C->GetPlayerVitalsView();
		V.bValid = P.bValid;
		V.Name = Session->GetPlayerName();
		V.Level = P.Level;
		V.Heritage = P.HeritageGroup;
		V.AllegianceRank = P.EffectiveAllegianceRank;
		for (const FACESkillInfo& Skill : P.Skills)
		{
			FViewerSkill& Out = V.Skills.Add(Skill.SkillId);
			Out.Current = Skill.Current;
			Out.Base = Skill.GetDisplayBase();
			Out.Training = Skill.AdvancementClass;
		}
		for (int32 I = 1; I <= 6; ++I)
		{
			V.Attribute[I] = P.GetAttributeCurrent(I);
			V.AttributeBase[I] = P.GetAttributeBase(I);
		}
		V.Vital[0] = P.MaxHealth;
		V.Vital[1] = P.MaxStamina;
		V.Vital[2] = P.MaxMana;
		V.VitalBase[0] = P.GetVitalBase(1);
		V.VitalBase[1] = P.GetVitalBase(3);
		V.VitalBase[2] = P.GetVitalBase(5);
		// The auras on the character (the end-of-retail weapon spells are cast on the wielder): the client has their names, not which
		// of a weapon's values each one raises.
		for (const FACEActiveEnchantment& E : C->GetActiveEnchantments(false))
		{
			const FString Name = SpellName(E.SpellId);
			if (E.bBeneficial && Name.StartsWith(TEXT("Aura of ")) && !V.WeaponAuras.Contains(Name))
			{
				V.WeaponAuras.Add(Name);
				V.WeaponAuraIds.Add(E.SpellId);
			}
		}
		return V;
	}

	bool LiveSpell(int32 SpellId, FSpell& Out)
	{
		UACEDatSubsystem* D = Dat();
		FString Name, Text;
		uint32 Icon = 0;
		if (!D || !D->TryGetSpellInfo(uint32(SpellId), Name, Icon) || !D->TryGetSpellExamination(uint32(SpellId), Text))
		{
			return false;
		}
		Out = SpellFromExamination(SpellId, Name, Text);
		return true;
	}

	void OnReply(const FACEAppraisalInfo& Info)
	{
		// For a run (personal.UI.HoverCard examine <id>): the examine window's own text of the item, line by line, beside its card's.
		if (S().LogExamine.Remove(Info.ObjectGuid) > 0)
		{
			UACEClientSubsystem* C = Client();
			const FString Text = ACEAppraisalFormatting::ItemExaminationText(Info, Dat(), true, true, C ? &C->GetPlayerVitalsView() : nullptr);
			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines, true);
			Log(FString::Printf(TEXT("examine %08X: %d lines, armor %08X weapon %08X resistance %08X"), uint32(Info.ObjectGuid), Lines.Num(), uint32(Info.ArmorEnchantments),
				uint32(Info.WeaponEnchantments), uint32(Info.ResistanceEnchantments)));
			for (const FString& Line : Lines)
			{
				// The spell descriptions are not on the card.
				if (Line.StartsWith(TEXT("Spell Descriptions:")) || Line.StartsWith(TEXT("Enchantments:")))
				{
					break;
				}
				Log(FString::Printf(TEXT("examine %08X: %s"), uint32(Info.ObjectGuid), *Line));
			}
		}
		TakeReply(Info);
	}

	/** The session's appraisal replies, from the first card on (a card changes only on a reply). */
	void Listen()
	{
		FState& St = S();
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (St.Listened == Session)
		{
			return;
		}
		if (const TSharedPtr<FACESession> Old = St.Listened.Pin())
		{
			Old->OnAppraisal.Remove(St.AppraisalHandle);
		}
		St.Listened = Session;
		St.AppraisalHandle = Session ? Session->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info) { OnReply(Info); }) : FDelegateHandle();
	}

	FEnv MakeLiveEnv()
	{
		FEnv E;
		E.Item = [](int32 Guid, FItem& Out) { return LiveItem(Guid, Out); };
		E.Viewer = [] { return LiveViewer(); };
		E.Names.Skill = [](int32 Skill)
		{
			UACEDatSubsystem* D = Dat();
			FString Name;
			uint32 Icon = 0;
			return D && D->TryGetSkillInfo(uint32(Skill), Name, Icon) ? Name : FString();
		};
		E.Names.Material = [](int32 Material) { return MaterialName(Material); };
		E.Names.Slayer = [](int32 Type) { return ACEAppraisalFormatting::SlayerProperty(Dat(), uint32(Type)); };
		E.Names.Heritage = [](int32 Heritage) { return ACEAppraisalFormatting::RequirementEnumName(Dat(), 0x10000002, Heritage); };
		E.Names.Set = [](int32 Set) { return ACEAppraisalFormatting::EquipmentSetName(Set); };
		E.Spell = [](int32 SpellId, FSpell& Out) { return LiveSpell(SpellId, Out); };
		E.Request = [](int32 Guid)
		{
			if (UACEClientSubsystem* C = Client())
			{
				// As the Global Inventory window's: no examine window opens for the reply and nothing is printed.
				PersonalUIAuto::MarkQuiet(Guid, FPlatformTime::Seconds());
				C->RequestBackgroundAppraisal(Guid);
			}
		};
		E.Now = [] { return FPlatformTime::Seconds(); };
		E.Details = [](const FACEAppraisalInfo& Info) { return TSharedPtr<const FDetails>(PersonalUIItemDb::DetailsOf(Info, SpellName)); };
		E.OverSlot = [](const TSharedPtr<const SWidget>& Slot)
		{
			return Slot && FSlateApplication::IsInitialized() && Slot->GetPaintSpaceGeometry().IsUnderLocation(FSlateApplication::Get().GetCursorPos());
		};
		return E;
	}

	const FEnv& Env()
	{
		if (S().TestEnv.IsSet())
		{
			return *S().TestEnv;
		}
		static const FEnv Live = MakeLiveEnv();
		return Live;
	}

	double Now()
	{
		return Env().Now ? Env().Now() : FPlatformTime::Seconds();
	}

	/**
	 * The item as the game has it, with the newest details known: the game's (the item database's), or those a hover's own appraisal
	 * brought when the game has none or only details from before plan 56.
	 */
	bool FindItem(int32 Guid, FItem& Out)
	{
		if (Guid == 0 || !Env().Item || !Env().Item(Guid, Out))
		{
			return false;
		}
		if (const FKept* Kept = S().Kept.Find(Guid); Kept && Kept->Details.IsValid() && (!Out.Details.IsValid() || !Out.Details->HasHoverData()))
		{
			Out.Details = Kept->Details;
		}
		return true;
	}

	FCard CardOf(const FItem& Item)
	{
		return BuildItem(Item, Env().Viewer ? Env().Viewer() : FViewer(), Env().Names);
	}

	/** One quiet appraisal for an item with no details (or details from before plan 56), unless one is waited for or was refused. */
	void RequestIfNeeded(const FItem& Item)
	{
		FState& St = S();
		if (Item.Details.IsValid() && Item.Details->HasHoverData())
		{
			return;
		}
		const double T = Now();
		if (const double* Since = St.Waiting.Find(Item.Guid))
		{
			if (T - *Since < AnswerSeconds)
			{
				return;
			}
			St.Waiting.Remove(Item.Guid);
		}
		if (St.Refused.Contains(Item.Guid) || !Env().Request)
		{
			return;
		}
		if (const double* Before = St.Asked.Find(Item.Guid); Before && T - *Before < AnswerSeconds)
		{
			return;
		}
		if (St.Asked.Num() > 512)
		{
			St.Asked.Reset();
		}
		St.Asked.Add(Item.Guid, T);
		St.Waiting.Add(Item.Guid, T);
		++St.Requests;
		Env().Request(Item.Guid);
		Log(FString::Printf(TEXT("quiet appraisal of '%s' 0x%08X asked (request %d)"), *Item.Name, uint32(Item.Guid), St.Requests));
	}

	FSlateRect BoundsOf(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor)
	{
		FSlateRect Bounds(-1e7f, -1e7f, 1e7f, 1e7f);
		if (Anchor && FSlateApplication::IsInitialized())
		{
			const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(Anchor.ToSharedRef());
			if (Window && !Window->IsVirtualWindow())
			{
				Bounds = Window->GetClientRectInScreen();
			}
		}
		return Bounds;
	}

	/** The open card, when it is still the pop-up of its anchor. */
	TSharedPtr<SPersonalUIHoverCard> OpenCard()
	{
		FState& St = S();
		const TSharedPtr<SPersonalUIHoverCard> Card = St.Open.Pin();
		const TSharedPtr<SPersonalUIPopupAnchor> Anchor = St.OpenAnchor.Pin();
		return Card && Anchor && Anchor->GetPopup() == Card ? Card : nullptr;
	}

	/** The held card's hot part changed: the second window of that part, or none. */
	void OnHot(int32 Hot)
	{
		FState& St = S();
		const TSharedPtr<SPersonalUIHoverCard> Card = St.Open.Pin();
		if (Card && OpenSide(Card.ToSharedRef(), Hot, St.OpenAt, St.OpenBounds))
		{
			++St.SidesOpened;
			const FIntPoint Size = Card->GetSideLayout().Size, Offset = Card->GetSideOffsetPx();
			const int32 Spell = Card->GetLayout().Hots[Hot].Spell;
			Log(FString::Printf(TEXT("held: %s, its window %d by %d px at %.0f %.0f (%s of the card)"), Spell ? *FString::Printf(TEXT("spell row %d"), Spell) : TEXT("the Enchantments line"),
				Size.X, Size.Y, St.OpenAt.X + Offset.X, St.OpenAt.Y + Offset.Y, Offset.X > 0 ? TEXT("right") : TEXT("left")));
		}
	}

	/** The check of a held card's slot and item (CheckHeld) runs while a card is held, not at each frame; none in tests. */
	void WatchHeld(bool bOn)
	{
		FState& St = S();
		if (St.HeldCheck.IsValid())
		{
			FTSTicker::RemoveTicker(St.HeldCheck);
			St.HeldCheck.Reset();
		}
		if (bOn && !St.TestEnv.IsSet())
		{
			St.HeldCheck = FTSTicker::GetCoreTicker().AddTicker(TEXT("PersonalUIHoverCardHeld"), HeldCheckSeconds, [](float)
			{
				PersonalUIHoverCard::CheckHeld();
				return PersonalUIHoverCard::IsHeld();
			});
		}
	}

	/** A held card closes at once, with its second window (a part of the card). Why: for the log. */
	void CloseHeld(const TSharedPtr<SPersonalUIHoverCard>& Card, const TCHAR* Why)
	{
		FState& St = S();
		Log(FString::Printf(TEXT("held: item 0x%08X, %s: the card closes"), uint32(Card->ItemGuid), Why));
		Card->SetHeld(false);
		St.bAway = false;
		WatchHeld(false);
		if (const TSharedPtr<SPersonalUIPopupAnchor> Anchor = St.OpenAnchor.Pin())
		{
			Anchor->Close();
		}
	}

	/** The open card takes the keys' state: an item's card is held while Shift is down. */
	void ApplyHold()
	{
		FState& St = S();
		const TSharedPtr<SPersonalUIHoverCard> Card = OpenCard();
		if (!Card)
		{
			return;
		}
		const bool bHold = (St.bShiftLeft || St.bShiftRight) && Card->ItemGuid != 0 && IsInEffect();
		if (bHold == Card->IsHeld())
		{
			return;
		}
		if (bHold)
		{
			Card->SetHeld(true);
			WatchHeld(true);
			Log(FString::Printf(TEXT("held: item 0x%08X"), uint32(Card->ItemGuid)));
			return;
		}
		// Shift released: the second window closes, and the card too unless the pointer rests on the card's own slot.
		Card->SetHeld(false);
		WatchHeld(false);
		const bool bClose = St.bAway && !(Env().OverSlot && Env().OverSlot(St.Slot.Pin()));
		St.bAway = false;
		Log(FString::Printf(TEXT("released: item 0x%08X, the card %s"), uint32(Card->ItemGuid), bClose ? TEXT("closes") : TEXT("stays (the pointer is on its slot)")));
		if (bClose)
		{
			if (const TSharedPtr<SPersonalUIPopupAnchor> Anchor = St.OpenAnchor.Pin())
			{
				Anchor->Close();
			}
		}
	}

	/** The Shift keys from key events, from the first card on; their state now is read once then and at each card's opening. */
	void ListenKeys()
	{
		FState& St = S();
		if (S().TestEnv.IsSet() || !FSlateApplication::IsInitialized())
		{
			return;
		}
		const FModifierKeysState Keys = FSlateApplication::Get().GetModifierKeys();
		St.bShiftLeft = Keys.IsLeftShiftDown();
		St.bShiftRight = Keys.IsRightShiftDown();
		if (!St.bKeys)
		{
			St.bKeys = true;
			PersonalUIControls::SetKeyListener(TEXT("PersonalUIHoverCard"), [](const FKey& Key, bool bDown)
			{
				if (Key == EKeys::LeftShift || Key == EKeys::RightShift)
				{
					SetShift(Key == EKeys::LeftShift, bDown);
				}
			});
			// Prompt 3: the game losing focus closes a held card (a Shift release missed meanwhile cannot leave it held).
			St.ActiveHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddLambda([](const bool bActive) { SetActive(bActive); });
		}
	}

	bool Show(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, const FCard& Card, int32 Guid, int32 SpellId, FVector2D Pointer, const TSharedPtr<const SWidget>& Slot)
	{
		FState& St = S();
		// A card still open on another anchor (held there) goes: one card at a time.
		if (const TSharedPtr<SPersonalUIPopupAnchor> Old = St.OpenAnchor.Pin(); Old && Old != Anchor && OpenCard().IsValid())
		{
			Old->Close();
		}
		const TSharedRef<SPersonalUIHoverCard> Widget = SNew(SPersonalUIHoverCard, Card);
		Widget->ItemGuid = Guid;
		Widget->SpellId = SpellId;
		Widget->OnHot = [](int32 Hot) { OnHot(Hot); };
		St.OpenBounds = BoundsOf(Anchor);
		St.OpenPointer = Pointer;
		St.OpenAt = Place(Pointer, PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), FVector2D(Widget->GetSizePx()), St.OpenBounds);
		Anchor->Open(Widget, St.OpenAt, false, false);
		St.Open = Widget;
		St.OpenAnchor = Anchor;
		St.bAway = false;
		St.Slot = Slot;
		St.bSlot = Slot.IsValid();
		St.bRecord = false;
		St.Alive = nullptr;
		++St.Opened;
		St.BuildMsMax = FMath::Max(St.BuildMsMax, Widget->GetLastBuildMs());
		const FVector2D At = St.OpenAt;
		Log(FString::Printf(TEXT("open: %s '%s' (%s), %d by %d px at %.0f %.0f, built in %.2f ms"), Guid ? *FString::Printf(TEXT("item 0x%08X"), uint32(Guid)) : *FString::Printf(TEXT("spell %d"), SpellId),
			*Card.Name, Card.bSimple ? TEXT("simple") : *Card.Order(), Widget->GetSizePx().X, Widget->GetSizePx().Y, At.X, At.Y, Widget->GetLastBuildMs()));
		// Shift pressed before the card opened holds it now.
		ListenKeys();
		ApplyHold();
		return true;
	}

	FString EffectsPathNow()
	{
		if (S().EffectsPath.IsSet())
		{
			return *S().EffectsPath;
		}
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
		return (Plugin ? Plugin->GetBaseDir() / TEXT("Data/Personal/UI") : FPaths::ProjectPluginsDir() / TEXT("ACEClient/Data/Personal/UI")) / EffectsFile;
	}
}

namespace PersonalUIHoverCard
{
bool IsOn()
{
	bool bOn = true;
	if (GConfig)
	{
		GConfig->GetBool(SettingsSection, SettingsKey, bOn, GGameUserSettingsIni);
	}
	return bOn;
}

void SetOn(bool bOn, const TCHAR* Source)
{
	using namespace LiveData;
	if (!GConfig)
	{
		return;
	}
	GConfig->SetBool(SettingsSection, SettingsKey, bOn, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	PersonalUIInterfaceLook::BumpOptionsRevision();
	Log(FString::Printf(TEXT("option %s (%s, saved)"), bOn ? TEXT("on") : TEXT("off"), Source));
}

bool SetDefault()
{
	if (IsOn())
	{
		return false;
	}
	SetOn(true, TEXT("Defaults"));
	return true;
}

bool IsInEffect()
{
	using namespace LiveData;
	const bool bActive = S().TestActive.IsSet() ? *S().TestActive : FPersonalNewInterface::IsActive();
	return bActive && IsOn();
}

void SetNewInterfaceForTests(TOptional<bool> bActive)
{
	using namespace LiveData;
	S().TestActive = bActive;
}

void SetEnvForTests(TOptional<FEnv> InEnv)
{
	using namespace LiveData;
	S().TestEnv = MoveTemp(InEnv);
}

FVector2D Place(FVector2D Pointer, FVector2D Offset, FVector2D Size, const FSlateRect& Bounds)
{
	FVector2D Pos = Pointer + Offset;
	if (Pos.X + Size.X > Bounds.Right)
	{
		// No room at the right: left of the pointer, as far from it as the card is at the right.
		const double Gap = FMath::Max(2.0, Offset.X - FMath::FloorToDouble(Offset.X * 0.5));
		Pos.X = Pointer.X - Gap - Size.X;
	}
	Pos.X = FMath::Max(double(Bounds.Left), FMath::Min(Pos.X, double(Bounds.Right) - Size.X));
	// Taller than the room under the pointer: moved up.
	Pos.Y = FMath::Max(double(Bounds.Top), FMath::Min(Pos.Y, double(Bounds.Bottom) - Size.Y));
	return FVector2D(FMath::RoundToDouble(Pos.X), FMath::RoundToDouble(Pos.Y));
}

bool MakeItemCard(int32 Guid, FCard& Out)
{
	using namespace LiveData;
	FItem Item;
	if (!FindItem(Guid, Item))
	{
		return false;
	}
	Out = CardOf(Item);
	return true;
}

bool MakeSpellCard(int32 SpellId, FCard& Out)
{
	using namespace LiveData;
	FSpell Spell;
	if (SpellId == 0 || !Env().Spell || !Env().Spell(SpellId, Spell))
	{
		return false;
	}
	Out = BuildSpell(Spell);
	return true;
}

bool OpenItem(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, int32 Guid, FVector2D Pointer, const TSharedPtr<const SWidget>& Slot)
{
	using namespace LiveData;
	if (!IsInEffect() || !Anchor || Anchor->IsMenuOpen() || Guid == 0)
	{
		return false;
	}
	FItem Item;
	if (!FindItem(Guid, Item))
	{
		return false;
	}
	if (!S().TestEnv.IsSet())
	{
		Listen();
	}
	RequestIfNeeded(Item);
	return Show(Anchor, CardOf(Item), Guid, 0, Pointer, Slot);
}

bool OpenRecord(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, const PersonalUIItemDb::FItem& Record, bool bLive, FVector2D Pointer, TFunction<bool()> Alive)
{
	using namespace LiveData;
	if (!IsInEffect() || !Anchor || Anchor->IsMenuOpen() || Record.Guid == 0)
	{
		return false;
	}
	FItem Item;
	const bool bClient = bLive && FindItem(Record.Guid, Item);
	if (bClient)
	{
		if (!S().TestEnv.IsSet())
		{
			Listen();
		}
		RequestIfNeeded(Item);
	}
	else
	{
		Item = FromRecord(Record);
	}
	if (!Show(Anchor, CardOf(Item), Record.Guid, 0, Pointer, nullptr))
	{
		return false;
	}
	FState& St = S();
	St.bRecord = !bClient;
	St.Alive = MoveTemp(Alive);
	Log(FString::Printf(TEXT("open: a Global Inventory row's card, %s"), bClient ? TEXT("the client's item") : TEXT("from its record (no appraisal)")));
	return true;
}

bool IsRecordCard()
{
	using namespace LiveData;
	return OpenCard().IsValid() && S().bRecord;
}

bool OpenSpell(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, int32 SpellId, FVector2D Pointer)
{
	using namespace LiveData;
	FCard Card;
	if (!IsInEffect() || !Anchor || Anchor->IsMenuOpen() || !MakeSpellCard(SpellId, Card))
	{
		return false;
	}
	return Show(Anchor, Card, 0, SpellId, Pointer, nullptr);
}

TSharedPtr<SPersonalUIHoverCard> CardOn(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor)
{
	static const FName CardType(TEXT("SPersonalUIHoverCard"));
	const TSharedPtr<SWidget> Popup = Anchor ? Anchor->GetPopup() : nullptr;
	return Popup && Popup->GetType() == CardType ? StaticCastSharedPtr<SPersonalUIHoverCard>(Popup) : nullptr;
}

void SetShift(bool bLeft, bool bDown)
{
	using namespace LiveData;
	(bLeft ? S().bShiftLeft : S().bShiftRight) = bDown;
	ApplyHold();
}

bool IsShiftDown()
{
	using namespace LiveData;
	return S().bShiftLeft || S().bShiftRight;
}

bool IsHeld()
{
	using namespace LiveData;
	const TSharedPtr<SPersonalUIHoverCard> Card = OpenCard();
	return Card && Card->IsHeld();
}

bool IsHeldOn(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor)
{
	using namespace LiveData;
	return Anchor && IsHeld() && S().OpenAnchor.Pin() == Anchor;
}

bool KeepOnLeave(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, const TSharedPtr<const SWidget>& Slot)
{
	using namespace LiveData;
	if (!IsHeldOn(Anchor))
	{
		return false;
	}
	FState& St = S();
	St.bAway = true;
	if (Slot)
	{
		St.Slot = Slot;
		St.bSlot = true;
	}
	return true;
}

void SetActive(bool bActive)
{
	using namespace LiveData;
	if (bActive)
	{
		return;
	}
	FState& St = S();
	// Shift counts as up: its release is not seen while another program is in front.
	St.bShiftLeft = false;
	St.bShiftRight = false;
	if (const TSharedPtr<SPersonalUIHoverCard> Card = OpenCard(); Card && Card->IsHeld())
	{
		CloseHeld(Card, TEXT("the game lost focus"));
	}
}

bool CheckHeld()
{
	using namespace LiveData;
	const FState& St = S();
	const TSharedPtr<SPersonalUIHoverCard> Card = OpenCard();
	if (!Card || !Card->IsHeld())
	{
		return false;
	}
	FItem Item;
	// Plan 57: a Global Inventory row's card closes when its row goes; a record's card has no client object to look for.
	const TCHAR* Why = St.bSlot && !St.Slot.IsValid() ? TEXT("its slot went away") : St.Alive && !St.Alive() ? TEXT("its row went away")
		: !St.bRecord && !FindItem(Card->ItemGuid, Item) ? TEXT("its item went away") : nullptr;
	if (!Why)
	{
		return false;
	}
	CloseHeld(Card, Why);
	return true;
}

bool OpenSide(const TSharedRef<SPersonalUIHoverCard>& Card, int32 Hot, FVector2D CardAt, const FSlateRect& Bounds)
{
	if (!Card->GetLayout().Hots.IsValidIndex(Hot))
	{
		return false;
	}
	const FHot& Part = Card->GetLayout().Hots[Hot];
	const int32 Step = Card->GetStep();
	FLayout Side;
	FIcon Icon;
	if (Part.Spell != 0)
	{
		FCard Spell;
		if (!MakeSpellCard(Part.Spell, Spell))
		{
			Card->ClearSide();
			return false;
		}
		Side = SPersonalUIHoverCard::LayAt(Spell, Step);
		Icon = Spell.Icon;
	}
	else
	{
		Side = SPersonalUIHoverCard::LayEnchantmentsAt(EnchantLines(Card->GetCard()), Step);
	}
	const FSlateRect CardRect(CardAt, CardAt + FVector2D(Card->GetSizePx()));
	const FVector2D At = PlaceSide(CardRect, Part.Rect, FVector2D(Side.Size), Bounds, Part.Spell == 0, Step);
	Card->SetSide(Side, Icon, FIntPoint(FMath::RoundToInt(At.X - CardAt.X), FMath::RoundToInt(At.Y - CardAt.Y)));
	return true;
}

FVector2D PlaceSide(const FSlateRect& Card, const FIntRect& RowPx, FVector2D Size, const FSlateRect& Bounds, bool bEnchantments, int32 Step)
{
	const double Gap = double(PersonalUISizes::CssPx(2.f, Step));
	FVector2D Pos(Card.Right + Gap, 0.0);
	if (Pos.X + Size.X > Bounds.Right)
	{
		Pos.X = Card.Left - Gap - Size.X;
	}
	Pos.X = FMath::Max(double(Bounds.Left), FMath::Min(Pos.X, double(Bounds.Right) - Size.X));
	Pos.Y = bEnchantments ? FMath::Max(double(Card.Top), double(Card.Bottom) - Size.Y) : double(Card.Top) + RowPx.Min.Y - PersonalUISizes::CssPx(Scaled(11.f), Step);
	Pos.Y = FMath::Max(double(Bounds.Top), FMath::Min(Pos.Y, double(Bounds.Bottom) - Size.Y));
	return FVector2D(FMath::RoundToDouble(Pos.X), FMath::RoundToDouble(Pos.Y));
}

TArray<FEnchantLine> EnchantLines(const FCard& Card)
{
	using namespace LiveData;
	TArray<FEnchantLine> Lines;
	for (int32 I = 0; I < Card.EnchantNames.Num(); ++I)
	{
		FEnchantLine& Line = Lines.AddDefaulted_GetRef();
		Line.Name = Card.EnchantNames[I];
		const int32 Id = Card.EnchantIds.IsValidIndex(I) ? Card.EnchantIds[I] : 0;
		Line.Effect = Id == 0 ? FString() : Env().Effect ? Env().Effect(Id) : EffectLine(Id);
		if (Line.Effect.IsEmpty() && Id != 0)
		{
			// No short form: the game's sentence.
			FSpell Spell;
			if (Env().Spell && Env().Spell(Id, Spell))
			{
				Line.Effect = Spell.Effect;
				Line.bSentence = true;
			}
		}
	}
	return Lines;
}

int32 ParseEffects(const FString& Text, TMap<int32, FString>& Out)
{
	int32 Taken = 0;
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, true);
	for (const FString& Line : Lines)
	{
		FString Id, Effect;
		if (Line.StartsWith(TEXT("#")) || !Line.Split(TEXT("\t"), &Id, &Effect))
		{
			continue;
		}
		const int32 Spell = FCString::Atoi(*Id);
		Effect.TrimStartAndEndInline();
		if (Spell > 0 && !Effect.IsEmpty())
		{
			Out.Add(Spell, Effect);
			++Taken;
		}
	}
	return Taken;
}

FString EffectLine(int32 SpellId)
{
	using namespace LiveData;
	FState& St = S();
	if (!St.bEffectsRead)
	{
		// Once, at the first use.
		St.bEffectsRead = true;
		++St.EffectLoads;
		const double Start = FPlatformTime::Seconds();
		const FString Path = EffectsPathNow();
		FString Text;
		const bool bRead = FFileHelper::LoadFileToString(Text, *Path);
		const int32 Taken = bRead ? ParseEffects(Text, St.Effects) : 0;
		Log(FString::Printf(TEXT("effect lines: %d read from %s in %.1f ms%s"), Taken, *Path, (FPlatformTime::Seconds() - Start) * 1000.0, bRead ? TEXT("") : TEXT(" (the file is missing)")));
	}
	return St.Effects.FindRef(SpellId);
}

int32 NumEffectLoads()
{
	using namespace LiveData;
	return S().EffectLoads;
}

int32 NumEffects()
{
	using namespace LiveData;
	return S().Effects.Num();
}

void SetEffectsFileForTests(TOptional<FString> Path)
{
	using namespace LiveData;
	FState& St = S();
	St.EffectsPath = MoveTemp(Path);
	St.Effects.Reset();
	St.bEffectsRead = false;
}

void TakeReply(const FACEAppraisalInfo& Info)
{
	using namespace LiveData;
	FState& St = S();
	const int32 Guid = Info.ObjectGuid;
	if (Guid == 0 || Info.bIsCreature)
	{
		return;
	}
	// Only an item a hover asked for, or the open card's item (its reply may be the item database's own or a hand examine).
	TSharedPtr<SPersonalUIHoverCard> Open = St.Open.Pin();
	const TSharedPtr<SPersonalUIPopupAnchor> Anchor = St.OpenAnchor.Pin();
	if (Open && (!Anchor || Anchor->GetPopup() != Open || Open->ItemGuid != Guid || St.bRecord))
	{
		// Plan 57: a record's card (another character's item) is never laid out again from a reply.
		Open.Reset();
	}
	const double* Since = St.Waiting.Find(Guid);
	if (!Since && !Open)
	{
		return;
	}
	const double T = Now();
	const double Waited = Since ? T - *Since : -1.0;
	St.Waiting.Remove(Guid);
	if (!Info.bSuccess)
	{
		St.Refused.Add(Guid);
		Log(FString::Printf(TEXT("appraisal of 0x%08X refused: its card stays simple"), uint32(Guid)));
		return;
	}
	if (!Env().Details)
	{
		return;
	}
	if (St.Kept.Num() > 256)
	{
		St.Kept.Reset();
	}
	FKept& Kept = St.Kept.FindOrAdd(Guid);
	Kept.Details = Env().Details(Info);
	Kept.At = PersonalUIItemDb::UnixNow();
	if (Waited >= 0.0)
	{
		St.LastWait = Waited;
	}
	FString Line = FString::Printf(TEXT("details of 0x%08X came"), uint32(Guid));
	if (Waited >= 0.0)
	{
		Line += FString::Printf(TEXT(" %.2f s after the request"), Waited);
	}
	if (Open)
	{
		// The open card becomes the full card in place.
		FItem Item;
		const TSharedPtr<const FDetails> Details = Kept.Details;
		if (FindItem(Guid, Item))
		{
			// This reply's details are the newest.
			Item.Details = Details;
			const FCard Card = CardOf(Item);
			Open->SetCard(Card);
			St.BuildMsMax = FMath::Max(St.BuildMsMax, Open->GetLastBuildMs());
			St.OpenAt = Place(St.OpenPointer, PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), FVector2D(Open->GetSizePx()), St.OpenBounds);
			Anchor->MoveTo(St.OpenAt);
			const FVector2D At = St.OpenAt;
			Line += FString::Printf(TEXT("; the open card laid out again in %.2f ms (%s), %d by %d px at %.0f %.0f"), Open->GetLastBuildMs(), *Card.Order(), Open->GetSizePx().X,
				Open->GetSizePx().Y, At.X, At.Y);
		}
	}
	Log(Line);
}

int32 NumRequests()
{
	using namespace LiveData;
	return S().Requests;
}

bool IsWaiting(int32 Guid)
{
	using namespace LiveData;
	return S().Waiting.Contains(Guid);
}

double LastWaitSeconds()
{
	using namespace LiveData;
	return S().LastWait;
}

void ResetForTests()
{
	using namespace LiveData;
	FState& St = S();
	if (const TSharedPtr<FACESession> Old = St.Listened.Pin())
	{
		Old->OnAppraisal.Remove(St.AppraisalHandle);
	}
	WatchHeld(false);
	if (St.ActiveHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(St.ActiveHandle);
	}
	St = FState();
}

FString Describe()
{
	using namespace LiveData;
	const FState& St = S();
	return FString::Printf(TEXT("option %s, %s; cards opened %d, the longest build %.2f ms; quiet appraisals asked %d, waited for %d, refused %d, details kept %d; the last wait %.2f s; Shift %s, card %s, second windows opened %d; effect lines %d (read %d times)"),
		IsOn() ? TEXT("on") : TEXT("off"), IsInEffect() ? TEXT("in effect") : TEXT("not in effect"), St.Opened, St.BuildMsMax, St.Requests, St.Waiting.Num(), St.Refused.Num(),
		St.Kept.Num(), St.LastWait, IsShiftDown() ? TEXT("down") : TEXT("up"), IsHeld() ? TEXT("held") : TEXT("not held"), St.SidesOpened, St.Effects.Num(), St.EffectLoads);
}

int32 FRowUnder::Get(FVector2D Pointer, uint32 Revision, TFunctionRef<int32()> Find)
{
	if (Pointer != LastPointer || Revision != LastRevision)
	{
		LastPointer = Pointer;
		LastRevision = Revision;
		Last = Find();
		++Finds;
	}
	return Last;
}

void FRowRest::Tick(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, int32 SpellUnderPointer, double TimeNow)
{
	if (!Anchor || !FSlateApplication::IsInitialized())
	{
		return;
	}
	const bool bOn = IsInEffect();
	const bool bPressed = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	const int32 Over = bOn ? SpellUnderPointer : 0;
	if (Over != Spell || bPressed)
	{
		if (bOpen)
		{
			bOpen = false;
			if (CardOn(Anchor).IsValid())
			{
				Anchor->Close();
			}
		}
		Spell = Over;
		Since = TimeNow;
		bDone = bPressed;
		return;
	}
	if (bOpen && !CardOn(Anchor).IsValid())
	{
		// Closed by something else (a press): not opened again on this row.
		bOpen = false;
	}
	if (Spell != 0 && !bDone && TimeNow - Since >= 0.5 && !Anchor->IsOpen())
	{
		bDone = true;
		bOpen = OpenSpell(Anchor, Spell, FSlateApplication::Get().GetCursorPos());
	}
}
}

static FAutoConsoleCommand GPersonalUIHoverCardCommand(
	TEXT("personal.UI.HoverCard"),
	TEXT("New interface: Hover Descriptions. log | on | off | card <hex item id> (logs that item's card row by row) | spell <id> (logs that spell's card) | hots (the open card's place and its rows that open a second window)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		using namespace PersonalUIHoverCard;
		const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("log"));
		auto Say = [](const FString& Text) { UE_LOG(LogTemp, Display, TEXT("PersonalUI: HoverCard %s"), *Text); };
		if (Verb == TEXT("on") || Verb == TEXT("off"))
		{
			SetOn(Verb == TEXT("on"), TEXT("console"));
		}
		else if ((Verb == TEXT("card") || Verb == TEXT("spell")) && Args.Num() > 1)
		{
			FCard Card;
			const bool bItem = Verb == TEXT("card");
			const int32 Id = bItem ? int32(FParse::HexNumber(*Args[1])) : FCString::Atoi(*Args[1]);
			if (bItem ? MakeItemCard(Id, Card) : MakeSpellCard(Id, Card))
			{
				TArray<FString> Lines;
				Card.Describe().ParseIntoArrayLines(Lines, false);
				Say(FString::Printf(TEXT("%s %s: %d lines%s"), *Verb, *Args[1], Lines.Num(), Card.bSimple ? TEXT(" (simple)") : TEXT("")));
				for (const FString& Line : Lines)
				{
					Say(FString::Printf(TEXT("%s %s: %s"), *Verb, *Args[1], *Line));
				}
			}
			else
			{
				Say(FString::Printf(TEXT("%s %s: not known"), *Verb, *Args[1]));
			}
		}
		else if (Verb == TEXT("examine") && Args.Num() > 1)
		{
			// For a run: one quiet appraisal now; its reply logs the examine window's text and refreshes the item's details.
			const int32 Guid = int32(FParse::HexNumber(*Args[1]));
			PersonalUIHoverCard::LiveData::Listen();
			PersonalUIHoverCard::LiveData::S().LogExamine.Add(Guid);
			PersonalUIHoverCard::LiveData::S().Waiting.Add(Guid, FPlatformTime::Seconds());
			if (PersonalUIHoverCard::LiveData::Env().Request)
			{
				PersonalUIHoverCard::LiveData::Env().Request(Guid);
			}
			Say(FString::Printf(TEXT("examine %08X asked"), uint32(Guid)));
		}
		else if (Verb == TEXT("hots"))
		{
			// For a run: the open card's place and the middle of each part that opens a second window (desktop pixels).
			const TSharedPtr<SPersonalUIHoverCard> Card = PersonalUIHoverCard::LiveData::OpenCard();
			if (!Card)
			{
				Say(TEXT("hots: no card is open"));
			}
			else
			{
				const FVector2D At = PersonalUIHoverCard::LiveData::S().OpenAt;
				Say(FString::Printf(TEXT("hots: card at %.0f %.0f, %d by %d px, %s, %d parts"), At.X, At.Y, Card->GetSizePx().X, Card->GetSizePx().Y, Card->IsHeld() ? TEXT("held") : TEXT("not held"),
					Card->GetLayout().Hots.Num()));
				int32 Row = 0;
				for (const FHot& Part : Card->GetLayout().Hots)
				{
					const FIntPoint Mid = (Part.Rect.Min + Part.Rect.Max) / 2;
					Say(Part.Spell ? FString::Printf(TEXT("hots: spellrow %d (spell %d): middle %.0f %.0f"), ++Row, Part.Spell, At.X + Mid.X, At.Y + Mid.Y)
						: FString::Printf(TEXT("hots: enchantments: middle %.0f %.0f"), At.X + Mid.X, At.Y + Mid.Y));
				}
			}
		}
		else if (Verb == TEXT("where") && Args.Num() > 1)
		{
			// For a run: the middle of the nth spell row of the Spellbook, or of the Shortcut Menu's first spell slot (desktop pixels).
			const FString What = Args[1].ToLower();
			TSharedPtr<SWidget> Piece;
			FString Name;
			if (What == TEXT("spellrow"))
			{
				const int32 N = Args.Num() > 2 ? FCString::Atoi(*Args[2]) - 1 : 0;
				for (const TSharedRef<SPersonalUISpellsPage>& Page : PersonalUISpells::Pages())
				{
					if (!Piece && Page->GetSpellRows().IsValidIndex(N) && Page->GetShownIds().IsValidIndex(N))
					{
						Piece = Page->GetSpellRows()[N];
						Name = FString::Printf(TEXT("spell %d"), Page->GetShownIds()[N]);
					}
				}
			}
			else if (What == TEXT("spellslot"))
			{
				const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(PersonalUIShortcutBars::MainId);
				const TSharedPtr<SPersonalUIShortcutBar> Bar = Window ? SPersonalUIShortcutBar::FindIn(Window->GetContent()) : nullptr;
				for (int32 I = 0; Bar && !Piece && I < 64; ++I)
				{
					const TSharedPtr<SPersonalUIShortcutSlot> Slot = Bar->GetSlot(I);
					if (Slot && Slot->GetSlot().Kind == PersonalUIShortcuts::EKind::Spell)
					{
						Piece = Slot;
						Name = FString::Printf(TEXT("slot %d, spell %d"), I + 1, Slot->GetSlot().Spell);
					}
				}
			}
			if (Piece && Piece->GetPaintSpaceGeometry().GetLocalSize().X > 0.f)
			{
				const FGeometry& G = Piece->GetPaintSpaceGeometry();
				const FVector2D Mid = FVector2D(G.LocalToAbsolute(FVector2D(G.GetLocalSize()) * .5f));
				Say(FString::Printf(TEXT("where %s (%s): middle %.0f %.0f"), *What, *Name, Mid.X, Mid.Y));
			}
			else
			{
				Say(FString::Printf(TEXT("where %s: not shown"), *What));
			}
		}
		else
		{
			Say(Describe());
		}
	}));
