#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalFarPick.h"

class AACEPlayerController;
class APlayerController;
class FACESession;
namespace PersonalUIHudCombat { struct FCombatState; }
struct FACEPlayerVitals;
struct FACEBookInfo;
struct FACEWorldObject;
struct FACEAppraisalInfo;
struct FACEChessEvent;
struct FACEChatDisplayLine;
class UACEUIGameplayBinder;
class UWorld;

/**
 * New interface (option New Interface): what the hooks in the retail interface ask, and the registries
 * the new windows fill. While the new interface is off, or nothing is registered, every hook passes through.
 * - Page takeovers: a retail side panel page (and tab) that a new window shows instead.
 * - Replaced windows: retail floating windows (by element name) that stay hidden.
 * - Escape: new windows in the three groups of the Escape order.
 * - Section keys: what the nine new key actions open.
 * The switch itself is in PersonalNewInterfaceSwitch.h, the keys in PersonalNewInterfaceKeys.h.
 */
class FPersonalNewInterface
{
public:
	/** A retail page (and tab) shown by a new window. An empty Tab takes every tab of the page. */
	struct FPageTakeover
	{
		FString Page;
		FString Tab;
		TFunction<void(const FString& Tab)> Open;
		TFunction<void()> Close;
		TFunction<bool(const FString& Tab)> IsOpen;
	};

	/**
	 * The Escape order after use-with: small popups first (the front one), then every window, the one opened last first
	 * (2026-11-30, gvbz: the main menu window as every other window; PopupWindow and MainMenu are one order).
	 */
	enum class EEscapeGroup : uint8
	{
		SmallPopup,
		PopupWindow,
		MainMenu,
	};
	struct FEscapeWindow
	{
		EEscapeGroup Group = EEscapeGroup::PopupWindow;
		TFunction<bool()> IsOpen;
		TFunction<void()> Close;
		/** Higher is in front. Equal: the window registered last is in front. */
		TFunction<int32()> ZOrder;
	};

	/** True while the new interface is applied in the world: the hooks may take over. */
	static bool IsActive() { return bActive; }
	static void SetActive(bool bInActive) { bActive = bInActive; }

	// Registries filled by later stages. Each returns an id for Unregister.
	static int32 RegisterPage(FPageTakeover Takeover);
	static int32 RegisterReplacedWindow(const FString& ElementName);
	static int32 RegisterEscapeWindow(FEscapeWindow Window);
	static int32 RegisterSectionKey(const FString& Section, TFunction<void()> Open);
	static void Unregister(int32 Id);
	static int32 NumTakeovers();
	/** Retail floating windows that are replaced, whether or not the new interface is on. */
	static TArray<FString> ReplacedWindows();

	// Hooks in UACEUIGameplayBinder (one marked line each).
	/** ShowPanelPage: true when a new window took the page (the retail panel stays closed). */
	static bool ShowPanelPage(UACEUIGameplayBinder* Binder, const FString& Page);
	/**
	 * Stage D5 1b: the pack that was used (a double click, the use key, its shortcut) when retail's inventory page was asked for,
	 * taken once (0: none). Retail sets the page's pack (SelectedPackGuid) right before it opens the page on a use; the takeover
	 * reads it and sets it back to 0 (the retail page falls back to the main backpack), so the key or the toolbar's button that
	 * open the page later carry no pack.
	 */
	static int32 TakeUsedPack();
	/** Tests: as if retail's use of a pack had set it. */
	static void SetUsedPackForTests(int32 Pack);
	/** Tests: retail's inventory page's pack (SelectedPackGuid), set as a use sets it, and read back. */
	static void SetRetailPackForTests(UACEUIGameplayBinder* Binder, int32 Pack);
	static int32 GetRetailPackForTests(const UACEUIGameplayBinder* Binder);
	/**
	 * Run 2 (2026-11-29), ToggleKeyboardMappingUI: with the new interface on, retail's keyboard window does not open; the Settings
	 * section's Keybinds page opens instead (the keyboard settings action). True then.
	 */
	static bool ToggleKeyboardMappingUI();
	/** Tests: retail's keyboard refresh (every tick in play), through the friend line. */
	static void RefreshRetailKeyboardForTests(UACEUIGameplayBinder* Binder);
	/** ToggleGameplayPanel: true when a new window took the page and tab; it opens, switches or closes it. */
	static bool ToggleGameplayPanel(UACEUIGameplayBinder* Binder, const FString& Page, const FString& Tab);
	/** SetFloatyVisible and RefreshVitalsOverlays: true when this retail window must stay hidden. */
	static bool IsWindowReplaced(const FString& ElementName);
	/** GetStatTooltipAt: true while the cursor (desktop pixels) is over a new-interface piece, so no retail stat, spell or map tooltip shows through it. */
	static bool IsCursorOverPiece(FVector2D Absolute);

	/** Escape with the new interface on: closes the front new window of the first group that has one. False lets the key through to retail. */
	static bool HandleEscape(bool bUseWithActive);
	/**
	 * Interface v179 fixes: Escape from the own key pre-processor. His client help window (OpenClientHelp, viewport order 1610, above the
	 * new interface's windows) closes first, as his HandleEscape does, unless an own question window (order 5000, above it) is open;
	 * then HandleEscape. True when the key was taken.
	 */
	static bool HandleEscapeFor(class AACEPlayerController* PC, bool bUseWithActive);
	/** Hide UI: closes every open small popup of that Escape order (2000: the menus and the list boxes) as Escape would. Returns how many. */
	static int32 ClosePopupsOfOrder(int32 Order);

	/** A section key while the new interface is on. Section is the action's label, for example Backpack. */
	static void OpenSection(const FString& Section);

	// Read through the friend line in UACEUIGameplayBinder.
	/** The window that blocks switching, as the notice names it (vendor window, trade window, loot window, salvage window, keyboard layout window), or empty. */
	static FString BlockingWindow(const UACEUIGameplayBinder* Binder);
	/** Use-with targeting (a key or tool waiting for its target): Escape is left to retail, which cancels it. */
	static bool IsUseWithActive(const UACEUIGameplayBinder* Binder, const APlayerController* PC);
	/** Fix round B: what an own item slot asks of a pending use. */
	enum class EUseTargetAsk : uint8
	{
		/** Only whether one is pending. */
		Pending,
		/** The item is its target (his TryCompletePendingUseWithTarget: a target that does not fit keeps it pending with his message). */
		Complete,
		/** The character is its target (the model where no worn item is picked). */
		CompleteOnCharacter,
		/** It is canceled (his CancelPendingUseWith). */
		Cancel,
	};
	/**
	 * Fix round B, a use on a target: the one check of the own item slots. While a use is pending (IsUseWithActive) it does what Ask says
	 * through his public calls and returns true; with none pending it does nothing and returns false. PC null: the binder's controller.
	 */
	static bool TakeUseTarget(UACEUIGameplayBinder* Binder, const APlayerController* PC, int32 Guid, EUseTargetAsk Ask);
	/**
	 * Fix round B: the pending use's cursor over an own item (bCharacter: over the character): his fitting or not fitting shape (cursors 40
	 * and 41) by his own test (IsPendingUseTargetCompatible), set as his hover pass sets it over his inventory. Called after his pass.
	 */
	static void ShowUseTargetCursor(const UACEUIGameplayBinder* Binder, APlayerController* PC, int32 Guid, bool bCharacter);
	/** Tests: a use waiting for its target, as his UseInventoryItem leaves one for an item used on a target (0: none). */
	static void SetPendingUseForTests(UACEUIGameplayBinder* Binder, int32 Source);
	/** Tests: whether his range rule (TickSelectionRange) looks at this selected object when its time comes. */
	static bool IsRangeRuleLookingForTests(UACEUIGameplayBinder* Binder, int32 Selected);
	/** A retail (DAT) window is at the point (desktop pixels): the same test as the DAT part of AACEPlayerController::IsMouseOverBlockingUI. */
	static bool IsRetailWindowAt(const UACEUIGameplayBinder* Binder, FVector2D Absolute);
	/** AACEPlayerController::IsMouseOverBlockingUI, for the free camera. */
	static bool IsMouseOverUI(const AACEPlayerController* Controller);
	/** Ends autorun, for the free camera: the character stays put. */
	static void StopAutoRun(AACEPlayerController* Controller);

	/** The notice name of the first open window, in the order vendor, trade, loot, salvage, keyboard layout. */
	static FString BlockingWindowName(bool bVendor, bool bTrade, bool bLoot, bool bSalvage, bool bKeyboard);

	// Stage D3: the retail inventory's own steps for the Backpack page, read and called through the friend line.
	/** The retail vendor window is open. */
	static bool IsVendorOpen(const UACEUIGameplayBinder* Binder);
	/** The open vendor takes the item in its sell list (retail's CanStageVendorSellItem). */
	static bool CanAddToSellList(const UACEUIGameplayBinder* Binder, int32 Guid);
	/** Puts the whole item into the open vendor's sell list, as a drop on the vendor window does. */
	static void AddToSellList(UACEUIGameplayBinder* Binder, int32 Guid);
	static bool IsInSellList(const UACEUIGameplayBinder* Binder, int32 Guid);
	/** Drops the whole item on the ground, as retail's drop on the world does (it posts retail's message when it cannot). */
	static void DropOnGround(UACEUIGameplayBinder* Binder, int32 Guid);
	/** The equipment location retail wields an item at, preferring a place (0: where it goes; rings and bracelets: a free side). */
	static int64 WieldLocation(const UACEUIGameplayBinder* Binder, int32 Guid, int64 PreferredMask);
	/** Dragging on the model (2026-12-03): the outermost worn item covering a region mask (Thwargle's FindUpperEquippedItem); 0: none. */
	static int32 UpperWornItem(const UACEUIGameplayBinder* Binder, int64 Mask);
	/**
	 * Dragging on the model (2026-12-03): a mana stone or an item used on a target, dropped on the model, used on the character as
	 * Thwargle's doll does (the paper doll drop: the item waits as the use-with source unless one waits already, then
	 * TryCompletePendingUseWithTarget with the character).
	 */
	static void UseOnCharacter(UACEUIGameplayBinder* Binder, int32 Guid);

	// Stage D3 1b: retail's windows and drags.
	/** Retail's own drop of an item on the world at a point (desktop pixels), as its drag would end there. */
	static void DropInWorld(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount, FVector2D Absolute);
	/** Which retail window that takes items is under a point (in retail's own order), and the open container for the loot window. */
	static uint8 RetailTargetAt(const UACEUIGameplayBinder* Binder, FVector2D Absolute, int32& OutContainer);
	/** Ends an item's drag from the new page on a retail window as retail's own drag would end there (its whole dispatcher). */
	static void DropOnRetail(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount, int32 IconDid, FVector2D Absolute);
	/** Offers an item in the open trade window, as a drop on it does; and whether it is offered. */
	static void AddToTrade(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount);
	static bool IsInTrade(const UACEUIGameplayBinder* Binder, int32 Guid);
	/**
	 * Retail's inventory drag now (active, past its threshold): the item, the amount, where it comes from. False when none.
	 * FromList: 1 the sell list, 2 the salvage or house list or a side pack being moved (the page takes those as nothing).
	 */
	static bool GetRetailDrag(const UACEUIGameplayBinder* Binder, int32& OutItem, int32& OutAmount, int32& OutShortcutSlot, int32& OutFromList);
	/** Ends retail's drag with nothing done (its icon goes; the canvas's capture ends). */
	static void CancelRetailDrag(UACEUIGameplayBinder* Binder);
	/** Takes an item out of the vendor's sell list, as retail's drag out of the list does. */
	static void RemoveFromSellList(UACEUIGameplayBinder* Binder, int32 Guid);
	/** Removes a shortcut, as retail's drag off the shortcut bar does. */
	static void RemoveShortcut(UACEUIGameplayBinder* Binder, int32 Slot);
	/** The Shortcut Bars' auxiliary bar: retail's use of a shortcut slot (the binder's UseShortcutSlot, as its shortcut key; 0-based). */
	static void UseShortcut(UACEUIGameplayBinder* Binder, int32 Slot);
	/** Test commands: the middle of a retail element on screen (desktop pixels); false when it is not shown. */
	static bool RetailElementCenter(const UACEUIGameplayBinder* Binder, const FString& Name, FVector2D& OutAbsolute);
	/**
	 * Stage E1 1b, test commands and tests: a click on a retail element by name, handled as the binder handles a click once its
	 * hit test found the element (OnElementActivated). False when the binder has no such element.
	 */
	static bool ClickRetailElement(UACEUIGameplayBinder* Binder, const FString& Name);
	/** Whether a retail element is shown (a page of the retail side panel, for example). */
	static bool IsRetailElementShown(const UACEUIGameplayBinder* Binder, const FString& Name);
	/** Test commands: starts retail's own drag of an item, past its threshold, at a point (as a press and move in its panel). */
	static bool BeginRetailDrag(UACEUIGameplayBinder* Binder, int32 Guid, FVector2D Absolute);
	/**
	 * Stage E2: ends a spell's drag from the new Spellbook page as retail's own drag from its spellbook ends at a point
	 * (TryFinishSpellDrag: the Action Deck, a spell bar tab, a spell bar slot; elsewhere nothing). False without a binder.
	 */
	static bool DropSpellOnRetail(UACEUIGameplayBinder* Binder, int32 SpellId, FVector2D Absolute);
	/**
	 * Stage E2 1b: retail's spellbook double click on a spell, through the binder's own path (two clicks on it, TryFinishSpellDrag):
	 * the spell is added to the open spell bar tab's first empty place, unless it is already on that tab. False without a binder.
	 */
	static bool AddSpellToRetailBar(UACEUIGameplayBinder* Binder, int32 SpellId);
	/**
	 * Stage E2: the retail spellbook's own filters follow a change made on the new page (the binder copies the server's value only
	 * when it starts), so its spellbook shows the same spells when the new interface is turned off.
	 */
	static void SyncRetailSpellbookFilters(UACEUIGameplayBinder* Binder, uint32 Filters);
	/** Stage E2, test commands: the middle of the retail spell bar's slot (0 is the first shown) on screen; false when not shown. */
	static bool SpellBarSlotCenter(const UACEUIGameplayBinder* Binder, int32 Slot, FVector2D& OutAbsolute);

	// Stage E3 1b: the open book through the session's own book steps (the friend line in FACESession), and retail's journal.
	/**
	 * Sends the shown page's text when it differs from the server's (BookModifyPage), and shows NextPage after the server's answer
	 * (the shown page itself: it stays; INDEX_NONE: none). Only a change: a blank page is not deleted, as retail's own save would.
	 * False when nothing was sent (not changed, a page the player may not change, a write waiting).
	 */
	static bool SaveBookPage(FACESession& Session, int32 NextPage);
	/**
	 * The Components page's Keep (gvbz, 2026-12-12): as FACESession::SendSetDesiredComponentLevel, without its limit of 5,000 (a taper's
	 * Keep goes to 40,000; the page limits each component). The session's own table changes as it is sent; 0 removes the entry.
	 */
	static void SendDesiredComponent(FACESession& Session, int32 Wcid, int32 Amount);
	/** Shows another page of the open book, the shown page sent first when it changed. False when it cannot turn now. */
	static bool TurnBookPage(FACESession& Session, int32 PageIndex);
	/** Adds a page at the end (BookAddPage), the shown page sent first when it changed. False at the book's page limit or while a write waits. */
	static bool AddBookPage(FACESession& Session);
	/** Deletes the shown page (BookDeletePage); the next page shows after the server's answer (the one before for the last page). */
	static bool DeleteBookPage(FACESession& Session);
	/** The player may delete the shown page, as the client knows the server's rule: the player wrote it, or the book ignores authors. */
	static bool CanDeleteBookPage(const FACESession& Session);
	/**
	 * 2026-11-28 (fixes 2): Delete Page can be clicked (and its question asked) for the shown page of the player's while the typed
	 * page is sent or the book is read again: the delete waits for the server's answer. Not while a delete of the page waits.
	 */
	static bool CanAskDeleteBookPage(const FACESession& Session);
	/** The shown page's text differs from the server's. */
	static bool IsBookPageChanged(const FACESession& Session);
	/** An unconfirmed write: the book must be closed and opened again before it can be written (retail's message says so). */
	static bool IsBookRefreshRequired(const FACESession& Session);
	/** The open book has room for a page, or a page the player may change (wrote, or the book ignores authors). */
	static bool CanWriteBook(const FACESession& Session);
	/** Closes the book on the client after sending its changed page (as ClearBook, without deleting a blank page). */
	static void CloseBook(FACESession& Session);
	/** Retail's journal reads its file again the next time it shows (the new Journal page wrote it). */
	static void ReloadRetailJournal(UACEUIGameplayBinder* Binder);
	/** Tests: retail's journal will read its file again the next time it shows. */
	static bool WillRetailJournalReload(const UACEUIGameplayBinder* Binder);
	/** Tests: retail's journal keeps its files in this folder (its own test hook); its pages' titles as it holds them. */
	static void SetRetailJournalRootForTests(UACEUIGameplayBinder* Binder, const FString& Root);
	static TArray<FString> RetailJournalTitlesForTests(const UACEUIGameplayBinder* Binder);
	/** Tests: a session in the world as this player with this book open (not connected: nothing leaves the client). */
	static void SetBookForTests(FACESession& Session, int32 PlayerGuid, const FACEBookInfo& Book);
	/** Tests: the write waiting for the server's answer: modify <page> '<text>' then <next>, add <page>, delete <page> then <next>; empty: none. */
	static FString PendingBookWriteForTests(const FACESession& Session);
	/** Tests: the server's answer to the waiting write, taken by the session's own handler (an add's book data read back at once). */
	static void AnswerBookWriteForTests(FACESession& Session, bool bSuccess);
	/** 2026-11-28: the book read again after an add is still waited for (as in the game, until the book's data comes). */
	static void SetBookRefreshForTests(FACESession& Session, bool bRequired);
	/** 2026-11-28: the server's squelch list (SetSquelchDB 0x01F4, its payload as the server writes it) given to the session's own handler. */
	static void HandleSquelchDBForTests(FACESession& Session, const TArray<uint8>& Payload);
	/** 2026-11-28: a whole server message (its opcode first) through the session's own handler, as it comes in. */
	static void HandleGameMessageForTests(FACESession& Session, const TArray<uint8>& MessageBytes);
	/** In the world as a player (tests). */
	static void SetInWorldForTests(FACESession& Session, int32 PlayerGuid);
	/** Tests (fixes 2): an object the session knows (as an ObjectCreate would add it). */
	static void AddWorldObjectForTests(FACESession& Session, const FACEWorldObject& Object);
	static const FACEPlayerVitals& PlayerVitalsForTests(const FACESession& Session);
	static FACEPlayerVitals& MutablePlayerVitalsForTests(FACESession& Session);
	/** Stage E4: Send Tell as retail's tell button does it: the text in the chat input, which gets the keyboard. False without one. */
	static bool StartTell(UACEUIGameplayBinder* Binder, const FString& Text);
	/** Stage E4, tests: the chat input's text. */
	static FString ChatInputForTests(const UACEUIGameplayBinder* Binder);
	/** Stage E4, tests: the binder's chat input (the game makes it with the gameplay screen). */
	static void SetChatEntryForTests(UACEUIGameplayBinder* Binder, class UEditableTextBox* Entry);
	/** Tests: the book writes these helpers sent so far, and the last one (as PendingBookWriteForTests words it). */
	static int32 BookWritesSentForTests();
	static FString LastBookWriteForTests();

	// Health bars above monsters (through the session's friend line; defined in PersonalHealthBars.cpp).
	/** The server's VR capability flags (0 before its answer, and on a server without the extension). */
	static uint32 VRCapabilitiesOf(const FACESession& Session);
	/** A headset sends its own feature bits (bLocalVRFeedback). */
	static bool HasHeadsetFeedback(const FACESession& Session);
	/**
	 * Sends the VR feature request again (FACESession::SendVRSubscriptions, which asks PersonalHealthBars for its bit). When that sends
	 * nothing (no bit left) and bClearWhenNone, a request with no bits is sent instead, so the server drops the health-bar bit.
	 */
	static void ResendVRSubscriptions(FACESession& Session, bool bClearWhenNone);
	/** The selection brackets' corner (12 retail pixels at the retail interface's scale) in screen pixels. */
	static float SelectionCornerPx(const UACEUIGameplayBinder* Binder, float ViewportScale);
	/** Test runs: the retail options panel on its Config page (bScrollToEnd: its settings window scrolled to the Interface section). */
	static bool OpenRetailConfigPage(UACEUIGameplayBinder* Binder, bool bScrollToEnd);
	/** Test runs: the retail side panel closed. */
	static void CloseRetailPanel(UACEUIGameplayBinder* Binder);

	// The target bar in the retail toolbar's layout (through the binder's friend line; defined in PersonalUITargetToolbarRetail.cpp).
	/** The binder's combat mode (ACECombatMode: 1 peace, 2 melee, 4 missile, 8 magic); 1 without a binder. */
	static int32 CombatModeOf(const UACEUIGameplayBinder* Binder);
	/** The retail toolbar's stance button for the current mode, clicked as retail's own (peace to the held weapon's mode and back). */
	static bool ClickStance(UACEUIGameplayBinder* Binder);
	/** The retail toolbar's hand: use the selected object, or with none the use target cursor (UseSelectedObject). */
	static void UseSelected(UACEUIGameplayBinder* Binder);
	/** The retail toolbar's magnifying glass: examine the selected object (or close its examine window), or with none the examine cursor. */
	static void ExamineSelected(UACEUIGameplayBinder* Binder);
	/** The ammo count retail writes on its missile button (SyncCombatAmmoCount); 0 when it shows none. */
	static int32 AmmoCount(UACEUIGameplayBinder* Binder);
	/** An item dropped on the retail toolbar's bag: into the main pack at its first place (retail's MoveInventoryAmount). */
	static void PutInMainPack(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount);
	/** A replaced retail window that is hidden only while a rule holds (the retail spell bar: the combat window in magic mode). */
	static int32 RegisterReplacedWindowWhen(const FString& ElementName, TFunction<bool()> When);
	/** A new window takes this retail page (a takeover is registered for it). */
	static bool HasPageTakeover(const FString& Page);
	/** Stage E5: the takeover's Open was called from ShowPanelPage (Escape, a toolbar button, a gem), not from ToggleGameplayPanel (a key). */
	static bool IsOpeningFromShowPanelPage() { return bShowPanelPageCall; }

	// Stage E5, the Settings pages (through the binder's friend line; defined in PersonalUISettingsRetail.cpp).
	/**
	 * A click on a button of retail's Game Play page by its element name, handled by retail's own handler as if retail's options
	 * panel were open (with the new interface on it never is; settings fixes). False when not handled.
	 */
	static bool ClickRetailOption(UACEUIGameplayBinder* Binder, const FString& Name);
	/**
	 * Tests: names whose retail action cannot run in a test (Quit, Plugin Manager, Reset Graphics) go to this instead of retail's
	 * handler, at the same point (retail's options panel taken as open, its element still closed). The stub returns true when it
	 * took the name, false to let retail's handler run. Null: every name goes to retail.
	 */
	static void SetRetailOptionStubForTests(TFunction<bool(UACEUIGameplayBinder* Binder, const FString& Name)> Stub);
	/** Tests: whether retail's handler would take its options panel's buttons now (its panel is the open page). */
	static bool IsRetailOptionsPageOpenForTests(const UACEUIGameplayBinder* Binder);
	/** Tests: the notice retail shows at the top of the screen (its transient info line), empty when none. */
	static FString RetailNoticeForTests(const UACEUIGameplayBinder* Binder);
	/** After an own write of a character option: retail's Character tab's draft and Reset snapshot follow, and its rows are drawn again. */
	static void SyncRetailCharacterOption(UACEUIGameplayBinder* Binder, int32 Option, bool bOn);
	/** A chat window's message mask (0 the main window, 1 to 4 the chat windows). */
	static uint64 RetailChatFilter(const UACEUIGameplayBinder* Binder, int32 Window);
	/** Writes the five masks (main window first), the Reset snapshots follow, and they are saved as retail saves them. */
	static void SetRetailChatFilters(UACEUIGameplayBinder* Binder, const TArray<uint64>& Masks);
	/** The chat windows' inactive (X) and active (Y) opacity. */
	static FVector2D RetailChatOpacity(const UACEUIGameplayBinder* Binder);
	/** Writes both, linked as retail links them (inactive at or below active); the Reset snapshot follows; saved. */
	static void SetRetailChatOpacity(UACEUIGameplayBinder* Binder, float Inactive, float Active);
	/** Retail's Config page reads every row again from the saved values (its ResetVideo), and the options panel is drawn again. */
	static void ResetRetailConfig(UACEUIGameplayBinder* Binder);
	/** Retail's options panel's row count on a tab (CharacterSettingsPage, ChatPage, ConfigPage), as its list builds it. */
	static int32 RetailOptionsRowCount(UACEUIGameplayBinder* Binder, const FString& Tab);
	/** Tests: retail's Character tab's draft and snapshot. */
	static void RetailCharacterDraftForTests(const UACEUIGameplayBinder* Binder, uint32& OutDraft1, uint32& OutDraft2, uint32& OutSnap1, uint32& OutSnap2);
	/** Tests: retail's chat Reset snapshots. */
	static TArray<uint64> RetailChatSnapshotForTests(const UACEUIGameplayBinder* Binder);

	// Stage F (2026-11-29), the pieces during play (through the binder's friend line; defined in PersonalUIHudRetail.cpp).
	/** Retail's vital numbers setting (bShowVitalNumbers, [ACEClient] ShowVitalNumbers): shown. False without a binder. */
	static bool ShowVitalNumbers(const UACEUIGameplayBinder* Binder);
	/** A chess game is going on (retail's chess indicator). */
	static bool IsChessActive(const UACEUIGameplayBinder* Binder);
	/** A retail element's box on screen (desktop pixels), shown or not; false when the binder has no such element or no canvas. */
	static bool RetailElementRect(const UACEUIGameplayBinder* Binder, const FString& Name, FSlateRect& OutAbsolute);
	/** Retail's own notice path (ShowTransientInfo): with the new interface on, its marked line hands the notice to the own notices. */
	static void ShowRetailNotice(UACEUIGameplayBinder* Binder, const FString& Text);
	/** Hook in ShowTransientInfo: true when the own notices took the notice (the retail box stays as it is). */
	static bool TakeNotice(const FString& Message);
	/** Tests: what retail's key handler does for a page key (PollInterfaceKeyboardActions: ToggleGameplayPanel with no tab). */
	static void ToggleKeyForTests(UACEUIGameplayBinder* Binder, const FString& Page);

	// Stage F run 2 (2026-11-29): the combat bar and the jump meter drive the binder's own combat state (PersonalUIHudCombat.h).
	/** The binder's combat state as its bar would show it (mode, Advanced, the charge, the mark, the height, the options, the jump). */
	static void ReadCombat(const UACEUIGameplayBinder* Binder, PersonalUIHudCombat::FCombatState& Out);
	/** A press on a height button: retail's pointer press on its button (BeginCombatPowerCharge held, the pointer's hold). */
	static bool PressCombatHeight(UACEUIGameplayBinder* Binder, uint32 Height);
	/** The release of that press, wherever the pointer is: retail's TryReleaseCombatButton. */
	static bool ReleaseCombatHeight(UACEUIGameplayBinder* Binder);
	/** The mark moved on the power bar (retail's slider drag sets RequestedAttackPower). */
	static void SetCombatMark(UACEUIGameplayBinder* Binder, float Power);
	/** Retail's combat window as the binder shows it for its mode (the new interface off): magic, or melee and missile unless Advanced. */
	static void ShowRetailCombatWindow(UACEUIGameplayBinder* Binder);
	/** Tests: the binder's charge started Seconds ago (as retail's own tests set it), and its player controller. */
	static void SetCombatChargeStartForTests(UACEUIGameplayBinder* Binder, double SecondsAgo);
	static void SetPlayerControllerForTests(UACEUIGameplayBinder* Binder, AACEPlayerController* PC);
	/** Tests: the binder's tick of its combat (TickCombatAutoAttack) and its bar's refresh (RefreshCombatPanelOverlays). */
	static void TickCombatForTests(UACEUIGameplayBinder* Binder);

	// Stage G (2026-11-30), the windows the server opens (through the binder's and the controller's friend lines; defined in
	// PersonalNewInterfaceServer.cpp).
	/** Retail's loot window: the container open (0: none), the pack it shows (the container itself or one of its side packs). */
	static int32 RetailLootContainer(const UACEUIGameplayBinder* Binder);
	static int32 RetailLootPack(const UACEUIGameplayBinder* Binder);
	/** Shows a side pack of the open container (or the container itself), as a click on retail's pack slot does. */
	static void ShowRetailLootPack(UACEUIGameplayBinder* Binder, int32 Pack);
	/** Closes retail's loot window through its own close step (HideExternalContainer: the server is told). */
	static void CloseRetailLoot(UACEUIGameplayBinder* Binder);
	/** Retail's vendor and trade windows are open (they share the loot window's place). */
	static bool IsRetailVendorOpen(const UACEUIGameplayBinder* Binder);
	static bool IsRetailTradeOpen(const UACEUIGameplayBinder* Binder);
	/**
	 * Marked line at the top of UACEUIGameplayBinder::RefreshExternalContainerOverlays: while the new loot window replaces retail's,
	 * retail's slot icons (separate widgets on the canvas's element layer) are collapsed and true is returned (retail's refresh stops).
	 */
	static bool HideLootOverlays(UACEUIGameplayBinder* Binder);
	/** Retail's examine window is shown; closes it through its own step (ShowExamination(false)). */
	static bool IsRetailExamineShown(const UACEUIGameplayBinder* Binder);
	static void CloseRetailExamination(UACEUIGameplayBinder* Binder);
	/** The controller's mouse look: on now (and toggled), and set (through the controller's friend line). False without a controller. */
	static bool MouseLookState(const AACEPlayerController* PC, bool& bOutToggled);
	static void SetMouseLook(AACEPlayerController* PC, bool bActive, bool bToggled);
	/**
	 * Marked lines at the top of RefreshServerConfirmation, ShowManaStoneConfirmation and RefreshServerPopup: with the new interface on
	 * the question is asked in the new question window (PersonalUIServerQuestions) and retail's window stays hidden. True then.
	 */
	static bool TakeServerConfirmation(UACEUIGameplayBinder* Binder);
	static bool TakeManaStoneConfirmation(UACEUIGameplayBinder* Binder, int32 Source, const FACEWorldObject& Target);
	static bool TakeServerPopup(UACEUIGameplayBinder* Binder);
	/** The question retail's confirmation box would show now (type, context, text), as RefreshServerConfirmation works it out. False: none. */
	static bool PendingServerConfirmation(const UACEUIGameplayBinder* Binder, uint32& OutType, uint32& OutContext, FString& OutPrompt);
	/** Answers it through retail's own step (FinishServerConfirmation: the server gets exactly retail's answer). */
	static void AnswerServerConfirmation(UACEUIGameplayBinder* Binder, bool bAccept);
	/** The mana stone question open (Source, Target; 0: none) and its answer through retail's step (FinishManaStoneConfirmation). */
	static void ManaStoneQuestion(const UACEUIGameplayBinder* Binder, int32& OutSource, int32& OutTarget);
	static void AnswerManaStone(UACEUIGameplayBinder* Binder, bool bAccept);
	/** The server popup in front (0: none) and its dismissal through retail's step (FinishServerPopup). */
	static void AnswerServerPopup(UACEUIGameplayBinder* Binder, uint64 Id);
	/** Tests: sets the mana stone question's state as ShowManaStoneConfirmation does. */
	static void SetManaStoneQuestionForTests(UACEUIGameplayBinder* Binder, int32 Source, int32 Target);
	/** Tests: retail's examine of a spell (ExaminedSpellId) and the binder's last appraisal. */
	static const FACEAppraisalInfo* RetailLastAppraisal(const UACEUIGameplayBinder* Binder);
	/** The binder's world (its player controller's), or null. */
	static UWorld* WorldOf(const UACEUIGameplayBinder* Binder);
	/** The binder's client session, or null. */
	static TSharedPtr<FACESession> SessionOf(const UACEUIGameplayBinder* Binder);
	/** Tests: SessionOf's session for every binder (null: the binder's client's). */
	static void SetServerSessionForTests(TSharedPtr<FACESession> Session);
	/** Tests: retail's own question in its confirmation box (resigning a chess game), and whether it is still asked. */
	static void SetChessResignQuestionForTests(UACEUIGameplayBinder* Binder, bool bAsked);
	static bool IsChessResignQuestionForTests(const UACEUIGameplayBinder* Binder);
	/** Tests: a server popup (0x0004) and a server confirmation (0x0274) as the session queues them. */
	static void AddServerPopupForTests(FACESession& Session, const FString& Message);
	static void AddConfirmationForTests(FACESession& Session, uint32 Type, uint32 Context, const FString& Prompt);

	// Server windows run 2 (2026-11-30): vendor, trade, salvage, chess and the barber, through the binder's friend line (defined in
	// PersonalNewInterfaceServer2.cpp). Retail's state stays the source of truth: the new windows read it and call retail's steps.
	/** Retail's vendor window as it is now. */
	struct FRetailVendor
	{
		int32 Vendor = 0;
		/** 0 Items, 1 Buying, 2 Selling. */
		int32 Page = 0;
		/** The category shown and the categories in stock (indices into ACERetailVendorCategories::Categories, retail's order). */
		int32 Filter = 0;
		TArray<int32> Filters;
		/** The Items page's items (the category's stock in the vendor's order); the buy and sell lists (amount, item). */
		TArray<int32> Stock;
		TArray<TPair<int32, int32>> Buy;
		TArray<TPair<int32, int32>> Sell;
		int32 Selected = 0;
		int32 SellSelected = 0;
		/** The amount retail would use for the selected item (its selection's amount) and its limit; 0 when not set for it. */
		int32 Amount = 0;
		int32 AmountMax = 0;
		bool bAlternateCurrency = false;
		FString Currency;
		int64 Funds = 0;
		int64 Pyreals = 0;
		float SellRate = 1.f;
		float BuyRate = 1.f;
		bool bSplitting = false;
	};
	enum class EVendorAct : uint8
	{
		/** A: the page. */
		Page,
		/** A: the category's index. */
		Filter,
		/** A: the item clicked on the page shown (selected as retail's click on its slot). */
		Select,
		/** A: the amount (clamped to retail's limit). */
		Amount,
		Buy,
		AddToList,
		/** The Buying page's Buy: the selected row (as retail's BuyVendorCartItem). */
		BuyRow,
		BuyAll,
		ClearItem,
		ClearList,
		/** The Selling page's Sell: the selected row. */
		Sell,
		SellAll,
		/** A: the item double-clicked on the page shown (Items: buys it; Buying: buys the row; Selling: takes the row out). */
		DoubleClick,
		/** A: an item taken out of the sell list (a drag out of it). */
		RemoveSell,
		/** A: an item (or a pack: its contents) into the sell list, as retail's drop on its sell list. */
		AddSell,
		/** Retail's close (HideVendorPanel: the server is told). */
		Close,
	};
	static bool ReadRetailVendor(const UACEUIGameplayBinder* Binder, FRetailVendor& Out);
	static void RetailVendorAct(UACEUIGameplayBinder* Binder, EVendorAct Act, int32 A = 0);
	/** After-merge build 1: the Buying page's selected row's whole amount (Buy buys it), or 0 when no row of the list is selected. */
	static int32 VendorRowAmount(const TArray<TPair<int32, int32>>& Buy, int32 Selected);
	/** Marked line at the top of RefreshVendorOverlays: retail's vendor icons and texts stay hidden while the new window shows. */
	static bool HideVendorOverlays(UACEUIGameplayBinder* Binder);

	// Housing windows (2026-12-09): the covenant crystal's panel, through the binder's friend line (defined in
	// PersonalNewInterfaceHouse.cpp). Retail's house offer, staging and payment stay the source of truth; nothing of their rules changes.
	/** One requirement of the tab shown: the name as retail writes it (singular for one), paid plus given (at most Required), Required. */
	struct FRetailHouseLine
	{
		FString Name;
		int64 Given = 0;
		int32 Required = 0;
	};
	/** Retail's house panel as it is now (the session's house profile, the items given, the binder's tab, split and question). */
	struct FRetailHouse
	{
		int32 Lord = 0;
		int32 OwnerGuid = 0;
		FString OwnerName;
		/** 1 cottage, 2 villa, 3 mansion, 4 apartment. */
		int32 Type = 0;
		/** The Maintenance tab is shown (else Buy). */
		bool bRentTab = false;
		TArray<FRetailHouseLine> Lines;
		/** The items given on the tab shown, in their order. */
		TArray<int32> Items;
		int32 Selected = 0;
		/** CanPayHouse on the tab shown. */
		bool bCanPay = false;
		/** A split waits for the server (the button and a tab change wait). */
		bool bSplitting = false;
		/** Retail's question of the payment is open (a tab change waits). */
		bool bQuestion = false;
		int32 PlayerGuid = 0;
	};
	enum class EHouseAct : uint8
	{
		/** A: 0 Buy, 1 Maintenance (retail's tab click: not taken while a split waits or a question is open). */
		Tab,
		/** A: an item of the row (selected, as retail's click on its slot). */
		Select,
		/** The selected item out of the row. */
		ClearItem,
		/** Every item out of the row. */
		ClearList,
		/** Retail's payment button (its question first where retail asks one). */
		Pay,
		/** Retail's close (the crystal's close button). */
		Close,
		/** A: an item taken out of the row (a drag out of it). */
		Remove,
		/** A: an item (or a pack: its contents) given; Amount: fewer than the stack splits it first, as retail. */
		Stage,
	};
	static bool ReadRetailHouse(const UACEUIGameplayBinder* Binder, FRetailHouse& Out);
	static void RetailHouseAct(UACEUIGameplayBinder* Binder, EHouseAct Act, int32 A = 0, int32 Amount = 0);
	/** Retail's rule for a drop on the row (CanStageHousePayment on the tab shown): it takes something of this item or pack. */
	static bool CanStageHouseItem(const UACEUIGameplayBinder* Binder, int32 Guid);
	/** Retail's house panel is open (the crystal was used). */
	static bool IsRetailHouseOpen(const UACEUIGameplayBinder* Binder);
	/** Marked line in RefreshHouseOffer, after its closing and split steps: retail's icons and texts stay hidden while the new window shows. */
	static bool HideHouseOverlays(UACEUIGameplayBinder* Binder);

	struct FRetailTrade
	{
		bool bOpen = false;
		int32 Partner = 0;
		FString PartnerName;
		TArray<int32> Self;
		TArray<int32> Other;
		bool bSelfAccepted = false;
		bool bOtherAccepted = false;
		bool bSplitting = false;
	};
	enum class ETradeAct : uint8
	{
		/** Retail's Trade button: accept, or take the accept back. */
		Trade,
		/** Retail's Clear All: ResetTrade (the server resets both sides). */
		ClearAll,
		/** A: an item clicked (selected as retail's click). */
		Select,
		/** Retail's close (HideTradePanel(true): the server is told). */
		Close,
	};
	static bool ReadRetailTrade(const UACEUIGameplayBinder* Binder, FRetailTrade& Out);
	static void RetailTradeAct(UACEUIGameplayBinder* Binder, ETradeAct Act, int32 A = 0);
	/** Marked line at the top of RefreshTradeOverlays. */
	static bool HideTradeOverlays(UACEUIGameplayBinder* Binder);

	struct FRetailSalvage
	{
		int32 Tool = 0;
		TArray<int32> Queue;
	};
	enum class ESalvageAct : uint8
	{
		/** A: an item (or a pack: its items) added by retail's rules and message. */
		Add,
		/** A: an item taken out of the queue. */
		Remove,
		/** A: an item clicked (selected). */
		Select,
		/** Retail's Salvage (SubmitSalvageQueue). */
		Salvage,
		/** Retail's close (HideSalvagePanel; nothing is sent, as retail). */
		Close,
	};
	static bool ReadRetailSalvage(const UACEUIGameplayBinder* Binder, FRetailSalvage& Out);
	static bool RetailSalvageAct(UACEUIGameplayBinder* Binder, ESalvageAct Act, int32 A = 0);
	static bool CanAddRetailSalvage(const UACEUIGameplayBinder* Binder, int32 Guid);
	/** Marked line in RefreshSalvageOverlays (after retail keeps its queue current). */
	static bool HideSalvageOverlays(UACEUIGameplayBinder* Binder);
	/** An item retail marks as offered (in the sell list, the trade or the salvage queue): its icon gets the offered overlay. */
	static bool IsRetailOffered(const UACEUIGameplayBinder* Binder, int32 Guid);
	/** Retail's message line (PostInventorySystemMessage). */
	static void PostRetailMessage(UACEUIGameplayBinder* Binder, const FString& Text);

	struct FRetailChess
	{
		bool bActive = false;
		bool bStarted = false;
		bool bStalemateOffered = false;
		bool bQuitRequested = false;
		int32 Board = 0;
		/** 0 white, 1 black, -1 not playing. */
		int32 MyColor = -1;
		int32 TurnColor = -1;
		int32 SelX = -1;
		int32 SelY = -1;
		bool bPending = false;
		/** 0 empty, + white, - black; abs 1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king; [Y * 8 + X], white's back rank at Y 0. */
		TArray<int8> Squares;
	};
	enum class EChessAct : uint8
	{
		/** A: X (0..7), B: Y (0..7), board squares: retail's click on that square (select, move, clear). */
		Square,
		/** Retail's Resign (its question, asked in the new question window). */
		Resign,
		/** Retail's Stalemate (or Retract while offered). */
		Stalemate,
	};
	static bool ReadRetailChess(const UACEUIGameplayBinder* Binder, FRetailChess& Out);
	static void RetailChessAct(UACEUIGameplayBinder* Binder, EChessAct Act, int32 A = 0, int32 B = 0);
	/** Tests: the binder's chess state as retail's events would leave it. */
	static void SetRetailChessForTests(UACEUIGameplayBinder* Binder, const FRetailChess& State);
	/** Tests: retail's event handler (HandleChessEvent). */
	static void HandleRetailChessEventForTests(UACEUIGameplayBinder* Binder, const FACEChessEvent& Event);
	/** Retail's chess page is open in its side panel; closes it (HidePanel), the game going on. */
	static bool IsRetailChessPageOpen(const UACEUIGameplayBinder* Binder);
	static void CloseRetailChessPage(UACEUIGameplayBinder* Binder);
	/** Marked line at the top of UACEUIGameplayBinder::RefreshBarber: the new barber window takes it; retail's editor is shut. */
	static bool TakeBarber(UACEUIGameplayBinder* Binder);

	// Own chat windows, build 1 (2026-12-03), through the binder's friend line (defined in PersonalNewInterfaceChat.cpp). The chat system
	// stays Thwargle's: the own window reads his stored lines and calls his steps.
	/** Goes up with every stored line and every clear, of any chat window (ChatDisplayRevision); 0 without a binder. */
	static uint64 ChatRevision(const UACEUIGameplayBinder* Binder);
	/** A chat window's stored lines, routed, filtered and formatted (ChatDisplayLines; 0 the main window, 1 to 4 the chat windows). */
	static TConstArrayView<FACEChatDisplayLine> ChatLines(const UACEUIGameplayBinder* Binder, int32 Window);
	/** The lines a chat window keeps (MaxChatLines, 120). */
	static int32 ChatLineCap();
	/**
	 * The windows (bit 0 the main window, 1 to 4 the chat windows) whose chat filters hide a line, from his HandleChatMessage,
	 * once per line; 0 with the new interface off or every filter box ticked (PersonalUIChatFilters.cpp).
	 */
	static uint8 ChatFilterHidden(const class UACEPluginSubsystem* Plugins, const FString& Text, const FString& Sender, int32 ChatType);
	/** The destination typed text goes to (ChatSendChannel, 0 to 13), and his step that sets it (SetChatSendChannel, with his rules). */
	static int32 ChatChannel(const UACEUIGameplayBinder* Binder);
	static void SetChatChannel(UACEUIGameplayBinder* Binder, int32 Channel);
	/** A destination's short caption (his ChatSendChannelLabel: Chat, Fell, Alg, ...). */
	static FString ChatChannelCaption(int32 Channel);
	/**
	 * A line typed in an own input (Window: 0 the main window, 1 to 4 the chat windows): his entry of that window emptied first (a draft left
	 * in it would read as a prefill), then his TrySendChatFromEntry with that window as the source (@clear and @title act on it), then
	 * CancelPendingChatRefocus (his hidden entry is not focused). False when he did not take it.
	 */
	static bool SendChat(UACEUIGameplayBinder* Binder, const FString& Text, int32 Window = 0);
	/** What his send left in his entry of that window (the prefill of a bare /r, /mr or /pr), taken out of it; empty when nothing. */
	static FString TakeChatPrefill(UACEUIGameplayBinder* Binder, int32 Window = 0);
	/** Tests: the window his last send came from (ChatSourceWindow: what @clear and @title act on). */
	static int32 ChatSourceWindowForTests(const UACEUIGameplayBinder* Binder);
	/** Map build 2: his Derethian calendar text for game ticks (FormatDerethDateTime: "<Month> <day>, <year> P.Y.  <hour>"); empty without a binder. */
	static FString DerethDateTime(const UACEUIGameplayBinder* Binder, double GameTicks);
	/** Tests: his own step that opens and closes his chat window 1 to 4 (the click his numbered button and his key end in). */
	static void ToggleRetailChatWindowForTests(UACEUIGameplayBinder* Binder, int32 Window);
	/** Own chat windows, build 2: the title stored for a chat window (1 to 4; his FloatyChatTitles, set with @title); the own windows do not show it. */
	static FString ChatWindowTitle(const UACEUIGameplayBinder* Binder, int32 Window);
	/** The binder's client (the selection, the squelch list and the heritage for the destination list's rules); null without one. */
	static class UACEClientSubsystem* ChatClient(const UACEUIGameplayBinder* Binder);
	/** His stay-in-chat option (the character option 0x800, read as his send reads it): after a send the input keeps the keyboard. */
	static bool StaysInChat(const UACEUIGameplayBinder* Binder);
	/** Tests: the last player who sent a tell (what /r answers), and the character options word 1 (0x800: stay in chat), on a session. */
	static void SetLastTellSenderForTests(FACESession& Session, int32 Guid, const FString& Name);
	static void SetCharacterOptions1ForTests(FACESession& Session, uint32 Options);
	/** Tests: the rows in his main log, and the time in seconds of one layout prepass of it (what his tick runs each frame at the bottom). */
	static int32 RetailChatLogRowsForTests(const UACEUIGameplayBinder* Binder);
	static double RetailChatLogPrepassForTests(UACEUIGameplayBinder* Binder);
	/**
	 * Research into the weapon swap (PersonalSwapTrace): the session's own waits, read only: the item its equipment swap waits for, the
	 * stows left before the wield, whether the wield went out, the mode it restores after it; the mode asked and not yet answered, and a
	 * peace mode from the server it holds back meanwhile (INDEX_NONE: none).
	 */
	struct FSwapWaits
	{
		int32 Item = 0;
		int32 Stows = 0;
		bool bWieldSent = false;
		int32 RestoreMode = 0;
		int32 PendingMode = 0;
		int32 DeferredMode = INDEX_NONE;
	};
	static FSwapWaits SwapWaitsOf(const FACESession& Session);

	// Map build 3 (2026-12-04), the Compass, through the binder's friend line (defined in PersonalUICompass.cpp).
	/** His rule for what retail's radar shows (ShouldShowOnRadar). */
	static bool ShowsOnRadar(const FACEWorldObject& Object, int32 SelfGuid);
	/**
	 * His radar's marks, its dot for the player and its coordinates are widgets of their own on the canvas, placed by his
	 * RefreshRadarOverlays while the radar's picture element (RadarImage) reads as shown; hiding the radar's window alone leaves them.
	 * This shows or hides that element through his manager's own step (SetElementVisibleByName). False when the binder has none.
	 */
	static bool SetRetailRadarImageShown(UACEUIGameplayBinder* Binder, bool bShown);
	/** Tests: his radar refresh run once, then how many of his radar's own widgets (marks, the player's dot, the coordinates) show. */
	static int32 RetailRadarWidgetsShownForTests(UACEUIGameplayBinder* Binder);

private:
	static bool bActive;
	static int32 UsedPack;
	static bool bShowPanelPageCall;
};
