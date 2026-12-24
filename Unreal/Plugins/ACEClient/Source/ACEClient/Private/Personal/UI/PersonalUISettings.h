#pragma once

#include "CoreMinimal.h"

class SPersonalUISettingsPage;
class UACEClientSubsystem;
class UACEUIGameplayBinder;

/** The five pages of the Settings section, in the main menu window's order. */
enum class EPersonalUISettingsPage : uint8
{
	GamePlay,
	Character,
	Chat,
	Config,
	Keybinds,
};

/**
 * New interface, stage E5 run 1 (decided by gvbz, 2026-11-28): the Settings section's pages in the game, and the one options layer
 * every page reads and writes through.
 * - The pages read and write the same options as the retail options panel, so both interfaces always match: the server's character
 *   options, the chat windows' masks and opacities ([ACEClient.DatHUD]). After each own write the retail panel's own copy follows
 *   (its Character draft and Reset snapshot, its chat Reset snapshots). Only the Interface group (Game Play) is the new interface's.
 * - UI fixes (gvbz, 2026-12-08): Character and Chat take effect at once, with no Apply. A Character check box sends its one option
 *   (a single-option message, so the server joins and leaves chat channels and tells friends), only when it changes it; a Chat check
 *   box or opacity sets the chat windows at once. The files are written by PersonalUISettingsSave (a second after the last change).
 *   Defaults asks first (AskDefaults) and then sets every option of the page that differs from its default.
 * - Takes over retail's options panel (OptionsPanel_Field): Escape with no window open and the gem open Game Play; the O and F11
 *   keys open the Settings page last shown. The Config action (ToggleConfigOptionsPanel) opens the Config page
 *   (PersonalUISettingsConfig); retail's options panel is not reachable while the new interface is on.
 * Console: personal.UI.Settings (see the command's help).
 */
namespace PersonalUISettings
{
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	/** The client, its first player controller and the retail interface's binder (null without a client). */
	UACEClientSubsystem* Client();
	class APlayerController* PlayerController();
	UACEUIGameplayBinder* RetailBinder();
	void Tick(float DeltaTime);
	TSharedRef<SPersonalUISettingsPage> MakePage(const FString& WindowId, EPersonalUISettingsPage Page);
	TArray<TSharedRef<SPersonalUISettingsPage>> Pages();
	/** The Settings page shown last (Game Play before any). */
	EPersonalUISettingsPage LastPage();
	FString PageName(EPersonalUISettingsPage Page);

	// --- Lists ---------------------------------------------------------------------------------------------------------------
	/** Title case as the pages show labels: every word capitalized but a, an, the, and, or, nor, but, as, at, by, for, in, of, on, to, with (not first, not last). */
	FString TitleCase(const FString& Text);
	/** A row of the Character page: a heading (Option INDEX_NONE) or an option with its label in title case. */
	struct FCharacterRow
	{
		int32 Option = INDEX_NONE;
		FString Label;
	};
	/** The client's list (retail's InitOptions order, the binder's OptionsRows): 6 headings, 52 options. */
	const TArray<FCharacterRow>& CharacterRows();
	/** The 15 chat groups (ACERetailChat::FilterGroups) with their labels in title case. */
	struct FChatGroup
	{
		FString Label;
		uint64 Mask = 0;
	};
	const TArray<FChatGroup>& ChatGroups();
	inline constexpr int32 NumChatWindows = 5;
	/** A window shows a group when it has every bit of the group's mask. */
	bool HasGroup(uint64 WindowMask, int32 Group);
	uint64 WithGroup(uint64 WindowMask, int32 Group, bool bOn);

	// --- The options layer: character options ---------------------------------------------------------------------------------
	/** The option's value in the client now (the server's option, kept by the client as it sends it). */
	bool IsOptionSet(int32 Option);
	/** Sends one option (SetSingleCharacterOption) and retail's Character tab follows. Only in the world. */
	void SetOption(int32 Option, bool bOn, const TCHAR* Source);
	/** UI fixes: a Character check box: sends the option at once when it changes it; true when sent. */
	bool SetCharacterOption(int32 Option, bool bOn, const TCHAR* Source);
	/** Retail's defaults (ACE.Entity CharacterOptions1/2.Default): each option of the page that differs is sent; returns how many. */
	int32 DefaultsCharacter(const TCHAR* Source);

	// --- The options layer: chat ---------------------------------------------------------------------------------------------
	uint64 ChatFilter(int32 Window);
	FVector2D ChatOpacity();
	/** UI fixes: a Chat check box, in effect at once (the main window always shows Gameplay). */
	void SetChatGroup(int32 Window, int32 Group, bool bOn, const TCHAR* Source);
	/** Linked as retail's: inactive stays at or below active (the one moved wins); in effect at once. */
	void SetChatOpacity(bool bActive, float Value);
	/** gvbz's chat (2026-12-16): his masks for the main window and the four windows, his opacity (.5 and .5), and the chat font of the
	 *  layout in use (Arial and its size). */
	void DefaultsChat(const TCHAR* Source);
	/** At world entry, once per computer: gvbz's chat masks and opacity where the player still has retail's (nothing of their own). */
	void ApplyChatDefaultsOnce();

	// --- Defaults (UI fixes) ---------------------------------------------------------------------------------------------------
	inline constexpr const TCHAR* DefaultsQuestion = TEXT("Set every option on this page to its default?");
	/** The page's Defaults button: asks in the question window (Defaults, Cancel); Defaults sets the page's options at once. */
	void AskDefaults(EPersonalUISettingsPage Page, const TCHAR* Source);
	/** Defaults of a page without the question (the console, tests). */
	void Defaults(EPersonalUISettingsPage Page, const TCHAR* Source);

	// --- Game Play ------------------------------------------------------------------------------------------------------------
	/** The six buttons, in order: Leave World, Quit, Help, Keybinds (gvbz, 2026-12-22), Plugin Manager, Reset Graphics. */
	TConstArrayView<const TCHAR*> GamePlayButtons();
	/** Run 2: opens the Keybinds page as a page key does (a second time with it shown, closes the window). False without a settings section. */
	bool OpenKeybinds(const TCHAR* Source);
	/** Does what retail's Game Play button does (retail's own handler); Keybinds opens the own page. False when not done. */
	bool ClickGamePlay(const FString& Label, const TCHAR* Source);

	// --- The takeover ---------------------------------------------------------------------------------------------------------
	void RegisterTakeover();
	void UnregisterTakeover();
	FString Describe();

	// --- Tests ---------------------------------------------------------------------------------------------------------------
	struct FEnv
	{
		TFunction<uint32()> Options1;
		TFunction<uint32()> Options2;
		TFunction<void(int32 Option, bool bOn)> SendOption;
		TFunction<void(int32 Option, bool bOn)> SyncRetailOption;
		TFunction<uint64(int32 Window)> ChatFilter;
		TFunction<void(const TArray<uint64>& Masks)> SetChatFilters;
		TFunction<FVector2D()> ChatOpacity;
		TFunction<void(float Inactive, float Active)> SetChatOpacity;
		TFunction<bool(const FString& RetailName)> ClickRetail;
		/** Questions: called instead of the question window (Answer is called with a button, or never). */
		TFunction<void(const FString& Text, const TArray<FString>& Buttons, TFunction<void(const FString&)> Answer)> Ask;
	};
	void SetEnvForTests(const FEnv* Env);
	void ResetForTests();
	/** Retail's Game Play element for a label (empty for an unknown one). */
	FString RetailButtonName(const FString& Label);
}
