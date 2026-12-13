#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUICharacterModel.h"

class SPersonalUICharacterPage;
class UACEClientSubsystem;
class UACEDatSubsystem;
struct FACEPlayerVitals;
struct FSlateBrush;
struct FPersonalUIConfirmForm;
enum class EPersonalUICharacterPage : uint8;

/**
 * New interface, stage E1: the Character section's pages in the game (decided by gvbz on the decision sheet, 2026-11-27).
 * - Reads the character from the client a few times a second while a page is open, and hands every page the snapshot when it
 *   changed (the retail panel polls the same values every frame; nothing in the client's files is needed).
 * - Keeps each window's selection per page (Attributes, Skills, Titles) while the window stays open; the first row when a page
 *   opens with nothing selected.
 * - Raises (1 or 10, at once, no question and no wait, as retail: the whole cost or nothing), trains (after the question Train <skill> for <n>
 *   Skill Credits?, Train and Cancel; Escape and the close box cancel) and sets the display title, with the client's own calls.
 * - Takes over retail's Attributes, Skills and Titles pages while the new interface is on (the page registry of stage A): whatever
 *   opens them opens the new page.
 * Console: personal.UI.Character <page> [new] | select <key|n> | raise [1|10] [key] | train [key] | answer <Train|Cancel|escape|close>
 * | title <n|id|name> | settitle [n|id] | doubletitle <n|id> | tip <key|n> | tipclose | log (see the command's help).
 */
namespace PersonalUICharacter
{
	/** Where the client comes from (the new interface's subsystem sets it). */
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	/** Once a frame: reads the character while a page is open and feeds the pages. */
	void Tick(float DeltaTime);
	/** A new page for a main menu window on the Character section. */
	TSharedRef<SPersonalUICharacterPage> MakePage(const FString& WindowId, EPersonalUICharacterPage Page);
	/** The pages open now. */
	TArray<TSharedRef<SPersonalUICharacterPage>> Pages();
	/** The snapshot the pages show. */
	const FPersonalUICharacterSnapshot& Current();
	/** Reads the character now (false: no character in the world, or a made-up one shows). */
	bool ReadNow();
	/**
	 * The client's cost of RankCount more points: attributes and vitals with Thwargle's TryGetStatRaiseCost (the ranks in V, v176;
	 * at the training limit true with 0), skills with TryGetSkillXpToNextRank (the experience spent).
	 */
	bool XpToNext(UACEDatSubsystem* Dat, const FACEPlayerVitals& V, const FPersonalUICharacterStat& Stat, int32 AdvancementClass, int32 RankCount,
		int64& OutNeeded, int64& OutMax);

	// Selection, per window and page, kept while the window is open.
	FString SelectedKey(const FString& WindowId, EPersonalUICharacterPage Page);
	void SetSelectedKey(const FString& WindowId, EPersonalUICharacterPage Page, const FString& Key);
	/** After-merge build 1: grows with every SetSelectedKey (a page looks its selection up again only then). */
	uint32 SelectionRevision();
	int32 SelectedTitle(const FString& WindowId);
	void SetSelectedTitle(const FString& WindowId, int32 TitleId);
	/** Forgets the selections of windows that are no longer open. */
	void ForgetClosedWindows();

	// Actions.
	/** Raises a stat by 1 or by 10; false (with a log line) when the arrow is not available. */
	bool Raise(const FString& Key, int32 Times, const TCHAR* Source);
	/** Asks Train <skill> for <n> Skill Credits?; Train sends it. False when the arrow is not available. */
	bool AskTrain(const FString& Key, const TCHAR* Source);
	/** The open training question's answer (Train, Cancel, escape, close); false when none is open. */
	bool AnswerQuestion(const FString& Answer);
	bool IsQuestionOpen();
	/** Sets the display title; false when it already is. */
	bool SetDisplayTitle(int32 TitleId, const TCHAR* Source);
	/** Training or a title sent and not answered yet (its arrow or button waits until the character changes, at most 3 s). Raises never wait. */
	bool IsPending(const FString& Key);

	/** What an action sent (tests: instead of the client). */
	struct FSent
	{
		FString What;
		int32 Id = 0;
		int64 Amount = 0;
	};
	void SetSentForTests(TFunction<void(const FSent&)> Sink);
	/** Tests: the question is asked here instead of the modal layer (return false: it cannot be asked). */
	void SetAskForTests(TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask);
	/** Tests: shows a made-up snapshot on every page and stops reading the client until null. */
	void SetSnapshotForTests(const FPersonalUICharacterSnapshot* Snapshot);
	/** Tests: no wait after a raise (the arrow is available again at once). */
	void SetNoPendingForTests(bool bNoPending);

	/** The game's icon (a DAT image id) as the retail panel draws it; null when there is none. */
	const FSlateBrush* IconBrush(int32 Did);
	/** Tests: icons from here (null: the game's). */
	void SetIconsForTests(TFunction<const FSlateBrush*(int32)> Icons);

	/** The training question for a skill: Train <skill> for <n> Skill Credits? (Cancel, Train). */
	FPersonalUIConfirmForm TrainForm(const FPersonalUICharacterStat& Skill);

	/**
	 * Retail's Attributes, Skills and Titles pages (SkillManagementPanel_Field) open the new page; retail's Character Information
	 * page (CharacterInfoPanel_Field, the burden indicator's click) opens nothing. Once; tests may call it again.
	 */
	void RegisterTakeover();
	void UnregisterTakeover();
	/** The new page for a retail tab (AttributePage, SkillPage, CharacterTitlePage; empty: the section as its key opens it). */
	int32 PageForRetailTab(const FString& Tab);

	/** '<name>' level n, ... (the log line). */
	FString Describe();
}
