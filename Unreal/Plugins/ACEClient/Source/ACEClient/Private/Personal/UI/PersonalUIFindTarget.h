#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "ACETypes.h"
#include "Dom/JsonObject.h"

/**
 * New interface, automation build 4 (gvbz, 2026-12-05 and 2026-12-07): Find Target, which takes over Third
 * Eye's functions. This file holds its rules and its state, with no Slate: the watch list, the options, the detection, what is new, the
 * chat line and the sound's request, the world marks. The window is PersonalUIFindTargetWindow.h; the Compass draws its red x.
 *
 * - The watch list: up to 128 names, each 1 to 256 characters, Exact (the object's name equals the text) or Contains, on or off. Names
 *   compare without case; no regular expressions. The same text with the same kind is in the list once. A new name is on; the list keeps
 *   the order the names were added in.
 * - A target: while Watch for Targets is on, an object of the client's set (as the plugin host gives Third Eye: not the character, a
 *   selectable world object in the character's area, within 240 m, the nearest 512) that is not dead (bDying), is within Detection Range
 *   and matches a name that is on. It runs whether the window is open or not and whether the Compass shows or not.
 * - It looks at most twice a second (LookSeconds). A name's match is kept per name until the list changes. Targets nearest first.
 * - New: a target that was not detected in the last 30 seconds (by its id; a change of its name or class counts as new).
 * - Kept per character in UIHud.json ("FindTarget"): the watch list and every option. The list starts empty; Third Eye's is not read.
 */
namespace PersonalUIFindTarget
{
	inline constexpr int32 MaxNames = 128;
	inline constexpr int32 MaxNameChars = 256;
	inline constexpr double LookSeconds = 0.5;
	inline constexpr double NewSeconds = 30.0;
	/** The Compass's red x and the world marks: the nearest 16. */
	inline constexpr int32 MarkCap = 16;
	/** The chat line names at most three, then ", +<k> More". */
	inline constexpr int32 ChatNames = 3;
	/** At most one chat line a second. */
	inline constexpr double ChatSeconds = 1.0;
	/** The host's set (ACEPluginCompanion.cpp:233, 238): 240 m, the nearest 512. */
	inline constexpr double SetMeters = 240.0;
	inline constexpr int32 SetCap = 512;
	inline constexpr int32 RangeMin = 5;
	inline constexpr int32 RangeMax = 240;
	inline constexpr int32 RangeStep = 5;
	inline constexpr int32 VolumeStep = 5;

	inline const TCHAR* const WindowId = TEXT("FindTargetWindow");
	/** The Keybinds entry (group UI, after Wiki Window; Ctrl+F at first): its name and its command id. */
	inline const TCHAR* const KeyLabel = TEXT("Find Target");
	inline const TCHAR* const KeyCommand = TEXT("personal.FindTarget");
	inline const TCHAR* const DefaultSoundName = TEXT("Default Chime");
	/** The own copy of Third Eye's sounds\alert.wav, under the client's Data\Personal\UI. */
	inline const TCHAR* const DefaultSoundFile = TEXT("Sounds/find_target.wav");

	// --- The watch list -----------------------------------------------------------------------------------------------------------
	struct FWatchName
	{
		FString Text;
		bool bExact = false;
		bool bOn = true;
	};
	enum class EAddRefusal : uint8
	{
		None,
		Empty,
		TooLong,
		Duplicate,
		Full,
	};
	/** Why a text cannot be added with that kind (None: it can). The text is trimmed first. */
	EAddRefusal CanAdd(const TArray<FWatchName>& List, const FString& Text, bool bExact);
	/** Adds it, on, at the end; false when CanAdd refuses it. */
	bool Add(TArray<FWatchName>& List, const FString& Text, bool bExact);
	/** "Exact" or "Contains". */
	const TCHAR* KindName(bool bExact);
	/** The name matches the object's name by its kind, without case (only the text; on or off is not looked at). */
	bool NameMatches(const FWatchName& Name, const FString& ObjectName);

	// --- The options ----------------------------------------------------------------------------------------------------------------
	/** Where the chat line goes: the main chat, or chat window 1 to 4. */
	enum class EChat : uint8
	{
		Main,
		Window1,
		Window2,
		Window3,
		Window4,
	};
	inline constexpr int32 NumChats = 5;
	/** "Main Chat", "Chat Window 1", ... */
	const TCHAR* ChatName(EChat Chat);
	struct FOptions
	{
		bool bWatch = true;
		bool bMarkWorld = false;
		int32 RangeMeters = 240;
		bool bChat = true;
		EChat Chat = EChat::Main;
		bool bSound = false;
		/** The chosen sound: its own copy's path (empty: the default) and its file's name. */
		FString SoundFile;
		FString SoundName;
		int32 VolumePercent = 70;
		/** The Nearby tab: the order (0 Default, 1 Distance, 2 Name, 3 Relevance), Expand All, and the kind boxes (ticked: shown). */
		int32 NearbySort = 3;
		bool bNearbyExpand = false;
		/** Off: gvbz's default (2026-12-16). */
		bool bNearbyPlayers = !PersonalUIDefaultLayout::IsEnabled();
		bool bNearbyMonsters = !PersonalUIDefaultLayout::IsEnabled();
		bool bNearbyOther = true;

		bool IsDefaultSound() const { return SoundFile.IsEmpty(); }
		/** "Default Chime", or the chosen file's name. */
		FString SoundLabel() const;
	};
	int32 SnapRange(int32 Meters);
	int32 SnapVolume(int32 Percent);

	struct FState
	{
		TArray<FWatchName> Names;
		FOptions Options;
	};
	TSharedRef<FJsonObject> ToJson(const FState& State);
	FState FromJson(const TSharedPtr<FJsonObject>& Json);

	// --- The detection ----------------------------------------------------------------------------------------------------------------
	/** An object of the set, as the detection reads it. */
	struct FSeenObject
	{
		int32 Guid = 0;
		FString Name;
		int32 ClassId = 0;
		FACEPosition Position;
		bool bDead = false;
		double Meters = 0.0;
	};
	struct FTarget
	{
		int32 Guid = 0;
		FString Name;
		int32 ClassId = 0;
		double Meters = 0.0;
		FACEPosition Position;
	};
	/** Whole meters as shown: "38 m". */
	FString MetersText(double Meters);
	/** One look's result. */
	struct FLook
	{
		/** Nearest first. */
		TArray<FTarget> Targets;
		/** The targets new in this look, nearest first. */
		TArray<FTarget> New;
	};
	/** The detection's memory: each name's match until the list changes, and what was detected in the last 30 seconds. */
	class FDetector
	{
	public:
		/**
		 * One look at the set (the character is not in it). Nothing is detected with watching off. Ranges are the options'.
		 */
		FLook Look(const TArray<FSeenObject>& Set, const TArray<FWatchName>& Names, int32 ListSerial, const FOptions& Options, double Now);
		void Reset();
		/** Matches worked out (not read from the kept ones), for the tests. */
		int32 MatchesWorkedOut() const { return Worked; }

	private:
		struct FSeen
		{
			FString Name;
			int32 ClassId = 0;
			double Time = 0.0;
		};
		TMap<FString, bool> Matches;
		int32 MatchesSerial = -1;
		TMap<int32, FSeen> Seen;
		int32 Worked = 0;
	};

	// --- The alerts ---------------------------------------------------------------------------------------------------------------------
	/** "Target Detected: Drudge Skulker (38 m), Drudge Prowler (57 m), +2 More" for the new targets of one look (nearest first). */
	FString ChatLine(const TArray<FTarget>& New);
	/** Where the line goes: the chosen window, or the main chat when that window is closed. */
	EChat ChatTarget(EChat Chosen, TFunctionRef<bool(int32 Window)> IsWindowOpen);

	// --- The hub (the current character's state, the looks, the alerts) -----------------------------------------------------------------
	const FState& State();
	const FOptions& Options();
	const TArray<FWatchName>& Names();
	/** Goes up with every change of the list or an option. */
	int32 Serial();
	/** Goes up when the list's names or kinds change (the matches are worked out again). */
	int32 ListSerial();
	EAddRefusal CanAddName(const FString& Text, bool bExact);
	bool AddName(const FString& Text, bool bExact, const TCHAR* Why);
	bool RemoveName(int32 Index, const TCHAR* Why);
	bool SetNameOn(int32 Index, bool bOn, const TCHAR* Why);
	void SetWatch(bool bOn, const TCHAR* Why);
	void SetMarkWorld(bool bOn, const TCHAR* Why);
	void SetRange(int32 Meters, const TCHAR* Why);
	void SetChat(bool bOn, const TCHAR* Why);
	void SetChatWindow(EChat Chat, const TCHAR* Why);
	void SetSound(bool bOn, const TCHAR* Why);
	void SetVolume(int32 Percent, const TCHAR* Why);
	/** A chosen file's own copy and its name; Use Default sets the default again. */
	void SetSoundFile(const FString& File, const FString& Name, const TCHAR* Why);
	void UseDefaultSound(const TCHAR* Why);
	/** The Nearby tab's options, kept with the others. Which: 0 Players, 1 Monsters, 2 Other. */
	void SetNearbySort(int32 Sort, const TCHAR* Why);
	void SetNearbyExpand(bool bOn, const TCHAR* Why);
	void SetNearbyShow(int32 Which, bool bOn, const TCHAR* Why);
	/** Test: the sound in use at Alert Volume, also with Sound Alert off. */
	void TestSound(const TCHAR* Why);

	/** The last look's targets (nearest first) and their new ones; the serial goes up when the targets' ids or order change. */
	const FLook& LastLook();
	int32 TargetsSerial();
	/** A target's place now (false when the client no longer knows it). */
	bool PositionOf(int32 Guid, FACEPosition& Out);
	/** Once a frame: a look when one is due; the chat line queue. */
	void Tick();
	/** A look now (tests and the console). */
	void LookNow(const TCHAR* Why);
	/**
	 * Autopack: Enable Find Target switched. Off: the last look's targets, the chat lines waiting and the world marks are
	 * dropped; no look runs while it is off (Tick, LookNow). On: the character's state is read again and a look runs at once, as after a
	 * login.
	 */
	void NoteSwitched(bool bOn);

	/** A target's row: a left click selects it in the world. */
	void SelectInWorld(int32 Guid, const TCHAR* Why);
	/** Set as Destination: the place the object is at now (it does not follow it), as a click on the Map page. */
	bool SetAsDestination(int32 Guid, const TCHAR* Why);
	/** The name of the object selected in the world (empty: none). */
	FString SelectedName();

	// --- Tests ----------------------------------------------------------------------------------------------------------------------------
	struct FTestWorld
	{
		TArray<FSeenObject> Set;
		int32 Selected = 0;
		TSet<int32> OpenChatWindows;
	};
	/** The set, the selection and the open chat windows from the test (unset: the client's). */
	void SetWorldForTests(TOptional<FTestWorld> World);
	/** The clock the looks use (unset: the computer's). */
	void SetNowForTests(TOptional<double> Now);
	/** What the alerts and clicks did, in place of the client: "chat <window> <text>", "sound <file> <volume>", "select <guid>", "marks <n>". */
	void SetOutputForTests(TFunction<void(const FString& What)> Output);
	/** The character's state in memory only (nothing read from or written to UIHud.json). */
	void ResetForTests();
	/** Loads the current character's state again (a login). */
	void ReloadState();
	FString Describe();
	void Log(const FString& Text);
}
