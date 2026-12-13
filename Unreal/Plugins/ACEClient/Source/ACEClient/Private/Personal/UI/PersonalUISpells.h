#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUISpellsModel.h"

class SPersonalUISpellsPage;
class SWidget;
class UACEClientSubsystem;
struct FSlateBrush;
struct FPersonalUIConfirmForm;
enum class EPersonalUISpellsPage : uint8;

/**
 * New interface, stage E2: the Spells section's pages in the game (decided by gvbz on the decision sheet, 2026-11-27).
 * - Reads the spellbook, the filters and the components from the client a few times a second while a page is open, and hands every
 *   page the snapshot when it changed.
 * - Spellbook: the selection per window (the first spell shown when the page opens; kept while the window is open); the filters
 *   are the server's own (retail's spellbook filters, per character); a double click puts the spell on the Action Deck's first
 *   empty slot (the bottom row from the left, then the rows above); a drag binds it to the Action Deck slot or the retail spell
 *   bar it is let go over; a right click offers Remove from Spellbook, which asks first.
 * - Components: Keep is sent as retail's field sends it (on Enter or when the field loses the keyboard, only when it changes).
 * - Takes over retail's spell panel (Spellbook and Components) while the new interface is on.
 * Console: personal.UI.Spells <Spellbook|Components> [new] | select <n|id|name> | school <name> [on|off] | level <n> [on|off]
 * | double <n|id|name> | drag <n|id|name> <deck <slot>|bar <slot>|x y> | menu <n|id|name> | pick | answer <Remove|Cancel|escape|close>
 * | keep <component> <n> [enter|focus|escape] | deck | log (see the command's help).
 */
namespace PersonalUISpells
{
	/** Where the client comes from (the new interface's subsystem sets it). */
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	/** Once a frame: reads the client while a page is open and feeds the pages. */
	void Tick(float DeltaTime);
	/** A new page for a main menu window on the Spells section. */
	TSharedRef<SPersonalUISpellsPage> MakePage(const FString& WindowId, EPersonalUISpellsPage Page);
	TArray<TSharedRef<SPersonalUISpellsPage>> Pages();
	const FPersonalUISpellsSnapshot& Current();
	/** Reads the client now (false: not in the world, or a made-up snapshot shows). */
	bool ReadNow();

	// Selection, per window, kept while the window is open.
	int32 SelectedSpell(const FString& WindowId);
	void SetSelectedSpell(const FString& WindowId, int32 SpellId);
	void ForgetClosedWindows();

	/** The selected spell's description lines (the client's spell examination). */
	FPersonalUISpellDetails Details(int32 SpellId);

	// Actions.
	/** Turns a school or a level of retail's spellbook filters on or off (sent to the server as retail does). */
	void SetSchool(int32 School, bool bOn, const TCHAR* Source);
	void SetLevel(int32 Level, bool bOn, const TCHAR* Source);
	/** Long check fixes (plan 46): a Self, Other, Harmful or Beneficial box (PersonalUISpellsModel::EKind), kept per character. */
	void SetKind(uint8 Kind, bool bOn, const TCHAR* Source);
	/**
	 * A double click: the spell on the Action Deck's first empty slot; the slot, or INDEX_NONE (a full deck: a chat line). Stage E2
	 * 1b: with the Action Deck plugin off, retail's spellbook double click instead (the retail spell bar's open tab), no chat line.
	 */
	int32 AddToDeck(int32 SpellId, const TCHAR* Source);
	/**
	 * Stage E2 1b: a spell learned (the server's MagicUpdateSpell), as retail's spellbook takes it (HandleSpellLearned): a spell the
	 * filters admit (its school and its level checked) is selected on the Spellbook page, which shows; any other: nothing opens and
	 * nothing is selected.
	 */
	void OnSpellLearned(int32 SpellId, const TCHAR* Source);
	/** The page's list scrolls to this spell once (a learned spell); 0 when none is waiting for the window. */
	int32 TakeReveal(const FString& WindowId);
	/** A drag let go at a point (desktop pixels): an Action Deck slot, or the retail spell bar; what took it, or empty. */
	FString DropSpell(int32 SpellId, FVector2D Absolute, const TCHAR* Source);
	/** Remove <spell> from the Spellbook? (Cancel, Remove); Remove sends retail's remove. False when it cannot be asked. */
	bool AskRemove(int32 SpellId, const TCHAR* Source);
	/**
	 * Stage G (gvbz, 2026-11-30): the spell's menu rows, in this order: Examine (the examine window for the spell), Add to Shortcut Menu
	 * (as a double click: the first empty slot of the Shortcut Menu's page shown; with none, a notice), Remove from Spellbook.
	 */
	TArray<FString> MenuRowTexts();
	bool ExamineSpell(int32 SpellId, const TCHAR* Source);
	/** Automation build B: the source of the Examine under way (the examine window logs it); the Spellbook's menu outside one. */
	const TCHAR* ExamineSource();
	/** Second changes: the row's word on every own menu of a spell, an item or a pack. */
	inline constexpr const TCHAR* ExamineRow = TEXT("Examine");
	/** The notice when the Shortcut Menu's page shown has no empty slot (gvbz, server windows run 2). */
	inline constexpr const TCHAR* PageFullNotice = TEXT("No empty slots available.");
	bool IsQuestionOpen();
	/** The open question's answer (Remove, Cancel, escape, close); false when none is open. */
	bool AnswerQuestion(const FString& Answer);
	/** A Keep field committed: sent when it changes. False when nothing was sent. */
	bool CommitKeep(int32 Wcid, const FString& Text, const TCHAR* Source);

	// The drag of a spell from the list (a press that moved), to the point the left button is let go.
	void BeginDrag(int32 SpellId, FVector2D Absolute);
	bool IsDragging();
	int32 DraggedSpell();
	void DragTo(FVector2D Absolute);
	/** Lets go at a point: DropSpell there. */
	void DropAt(FVector2D Absolute);
	void CancelDrag();
	/** The dragged spell's icon at the pointer (on the new interface's modal layer). */
	TSharedRef<SWidget> MakeDragFloat();

	/** The spell's icon as retail's spellbook draws it (ResolveSpellIcon); null when there is none. */
	const FSlateBrush* SpellIcon(int32 SpellId);
	/** A component's icon and the components' ground under it (as the Backpack draws a component). */
	const FSlateBrush* ComponentIcon(int32 IconDid);
	const FSlateBrush* ComponentGround();

	/** The question for Remove: title Remove Spell, Remove <spell> from the Spellbook? (Cancel, Remove). */
	FPersonalUIConfirmForm RemoveForm(const FString& SpellName);

	/**
	 * Retail's spell panel (SpellManagementPanel_Field: Spellbook and Components) opens the new pages: with a tab (the Spellbook
	 * and Components keys), that page; without (the toolbar's button, a spell learned), a window on the section comes to the front,
	 * else the section opens on Spellbook. Once; tests may call it again.
	 */
	void RegisterTakeover();
	void UnregisterTakeover();
	int32 PageForRetailTab(const FString& Tab);

	/** The log line: the spellbook, the filters, the components. */
	FString Describe();

	// Tests.
	/** What the pages and the actions do with the world, instead of the client. */
	struct FEnv
	{
		/** The Action Deck plugin is on; its fourth row is shown; a slot is empty; binds a spell to a slot. */
		TFunction<bool()> DeckOn;
		TFunction<bool()> DeckFourthRow;
		TFunction<bool(int32 Index)> DeckSlotEmpty;
		TFunction<bool(int32 Index, int32 SpellId)> DeckBind;
		/** A drop on the Action Deck at a point: whether a slot is there, and the slot that took the spell (INDEX_NONE: none). */
		TFunction<bool(FVector2D At, int32 SpellId, int32& OutSlot)> DeckDrop;
		/** A drop on the retail interface (its spell bar): what took it, or empty. */
		TFunction<FString(FVector2D At, int32 SpellId)> RetailDrop;
		/** Stage E2 1b: retail's spellbook double click (the spell bar's open tab): what took it, or empty (already there). */
		TFunction<FString(int32 SpellId)> RetailBarAdd;
		/** The point is on a window of the new interface. */
		TFunction<bool(FVector2D At)> OverNewWindow;
		TFunction<void(const FString&)> Chat;
		TFunction<void(uint32 Filters)> SendFilters;
		TFunction<void(int32 SpellId)> SendRemove;
		TFunction<void(int32 Wcid, int32 Amount)> SendKeep;
		TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask;
		TFunction<FPersonalUISpellDetails(int32 SpellId)> Details;
		TFunction<const FSlateBrush*(int32 Id)> Icon;
		/** Stage G: a notice at the top of the screen (the client's notices). */
		TFunction<void(const FString&)> Notice;
		/** Stage G: the examine window for a spell (the menu's Examine). */
		TFunction<bool(int32 SpellId)> Examine;
	};
	/** Tests: the world from here (null: the client). */
	void SetEnvForTests(const FEnv* Env);
	/** Tests: shows a made-up snapshot on every page and stops reading the client until null. */
	void SetSnapshotForTests(const FPersonalUISpellsSnapshot* Snapshot);
}
