#pragma once

#include "CoreMinimal.h"
#include "Mods/ACEPluginSubsystem.h"

/**
 * (gvbz, 2026-12-14) the line filters of gvbz's Chat Filters plugin (2.0.6, main.lua CATS), built into Settings, Chat.
 * - 32 filters under 7 headings. Each matches as the plugin's rules do: message type, sender kind (a line with no sender is the
 *   server's unless the rule says another kind or any), and the text (contains, starts with, exact or a pattern; case ignored unless
 *   the plugin's rule is case sensitive). Matched with the client's own plugin-rule matcher (UACEPluginSubsystem::MatchesPluginChat).
 * - Each filter has five boxes, the main window (0) and chat windows 1 to 4. A ticked box shows the line in that window; an unticked
 *   one hides it there. A filter only hides: the channel boxes decide as before, and the plugin's own rules still apply.
 * - A line is matched once, when it arrives (HiddenWindows, from his HandleChatMessage): the windows it is hidden in. With every box
 *   ticked nothing is matched. With the new interface off nothing runs.
 * - The final testing fixes (gvbz, 2026-12-15): a line that a filter of You Cast or Others Cast matches is decided by those filters alone; All Casts
 *   decides only the cast lines no other filter matches. Any other two filters that match one line both hide it, as before.
 * - All boxes start ticked. Kept per computer in GameUserSettings.ini ([Personal.UI] ChatFilters: key:mask of the unticked windows).
 *   A box acts at once; Settings, Chat's Defaults ticks every box again.
 */
namespace PersonalUIChatFilters
{
	inline constexpr int32 NumWindows = 5;

	struct FFilter
	{
		/** The plugin's key (its saved name). */
		const TCHAR* Key = nullptr;
		/** The row's name (the chat filters build's list). */
		const TCHAR* Name = nullptr;
		int32 Heading = 0;
		/** The plugin's rules: any one that matches matches the filter. */
		TArray<FACEPluginChatFilter> Rules;
	};

	/** The 7 headings, in order. */
	const TArray<FString>& Headings();
	/** The 32 filters, in the plugin's order (grouped by heading). */
	const TArray<FFilter>& Filters();
	int32 FindFilter(const FString& Key);

	/** Whether filter I shows in window W (0 the main window, 1 to 4 the chat windows). */
	bool IsShown(int32 Window, int32 Filter);
	/** A box: in effect at once, saved (with the settings page's one-second wait). */
	void SetShown(int32 Window, int32 Filter, bool bShown, const TCHAR* Source);
	/** Every box ticked again (Settings, Chat's Defaults). */
	void Defaults(const TCHAR* Source);
	/** Any box unticked. */
	bool AnyHidden();

	/** Whether one filter matches a line; SenderType as PluginChatSenderType gives it ("server" for a line with no sender). */
	bool Matches(int32 Filter, const FString& Text, const FString& Sender, int32 ChatType, const FString& SenderType);
	/**
	 * The windows (bit 0 the main window, bits 1 to 4 chat windows 1 to 4) a line is hidden in by the filters. 0 with the new interface
	 * off or every box ticked (nothing matched then). The sender's kind is looked up only for a rule that needs it.
	 */
	uint8 HiddenWindows(const UACEPluginSubsystem* Plugins, const FString& Text, const FString& Sender, int32 ChatType);

	// --- Tests ---------------------------------------------------------------------------------------------------------------
	struct FCounts
	{
		/** Lines matched (HiddenWindows past its early outs). */
		int32 Lines = 0;
		/** Rules tested (MatchesPluginChat calls). */
		int32 Rules = 0;
	};
	FCounts CountsForTests();
	/** Read again from the settings file, the counts set to 0. */
	void ReloadForTests();
}
