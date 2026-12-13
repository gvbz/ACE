#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class SPersonalUITextInput;
class UACEDatSubsystem;
class UACEUIResourceResolver;
struct FACEAppraisalInfo;
struct FACEPlayerVitals;
struct FACEWorldObject;
struct FPersonalUIWindowSpec;

/**
 * New interface, stage G (2026-11-30): the examine window (the texture README's "Server windows, run 1", serverwindows1_rects.json:
 * Examine_Item, Examine_Spell, Examine_Player, Examine_Creature). One framed window (thin frame, the title bar with the name and
 * Close, the stone body) for an item, a spell, a player and a creature, in place of retail's.
 * - Content from the client's own formatters (ACEAppraisalFormatting.h), so every line retail shows is there, in retail's order and
 *   colors, laid out as drawn: an item's Value, Burden and Workmanship as rows, then its text in the scroll box, the inscription
 *   under it; a spell's school and icon, its rows, the description and the ingredients; a creature's or player's headings and level
 *   box, the nine stat rows, then a player's rows in the drawing's groups with Enlightenment (the server's int 390). The 3D model
 *   stands behind a player's or creature's rows.
 * - Opened by every way retail's is (it shows each appraisal the player asked for), and by the Spellbook's menu (a spell); it
 *   follows the selection, toggles on the Examine key or the target window's glass and closes when the selection is cleared, as
 *   retail's does. It does not end mouse look (gvbz, 2026-11-30).
 * 2026-11-30 (gvbz, audit):
 * - It stays open when the selection is cleared (a click elsewhere in the world).
 * - One height for all kinds (DefaultHeightCss until the bottom edge is dragged; the height set is kept for every kind, as retail's one
 *   window); each kind keeps its width.
 * - An item: no inner box; the rows and the text on the window's ground with the spell window's margins, the inscription box (four
 *   lines, 300 characters at most, its own scrollbar for a longer text) at the bottom, no Inscription caption; when it does not fit the
 *   window gets the shared scrollbar, as the other kinds.
 * - A spell and a player: under the header block the title bar's line (its bright row and its shadow row) across the inside, in place of
 *   the thick band. A creature keeps the band.
 * - A player's or creature's 3D model runs from under the header block to the window's bottom, behind the text; it does not scroll.
 * Audit fixes 2 (gvbz, 2026-11-30), replacing the lines above where they differ:
 * - One width for all kinds (InsideWidthCss, 360). A creature has the same line under its header block as a spell and a player.
 * - A new height builds nothing again: the content is always in the window's scroll box (the chain bar, shown only while needed), and
 *   the pieces that depend on the height are moved in place. The text keeps its place from the top and is cut at the window's inside.
 * - An item's inscription box stays at the window's bottom; only the rows and the text above it scroll.
 * - The whole 3D model fits in the area under the header block of the window as it opens, and keeps that size in a taller window.
 */
namespace PersonalUIExamine
{
	enum class EKind : uint8
	{
		None,
		Item,
		Spell,
		Player,
		Creature,
	};

	/** A value row (label left, value right), or a heading (gold, centered) when bHeading. */
	struct FRow
	{
		FString Label;
		FString Value;
		FLinearColor Color = FLinearColor::White;
		bool bHeading = false;
		/** The value in the bold ink (names, dates) rather than the value color. */
		bool bName = false;
	};

	/** A line of an item's text; an empty line is the gap between paragraphs. */
	struct FLine
	{
		FString Text;
		FLinearColor Color = FLinearColor::White;
	};

	struct FModel
	{
		EKind Kind = EKind::None;
		int32 Guid = 0;
		int32 SpellId = 0;
		FString Title;
		/** Waiting for the server's appraisal (retail's text in the item layout). */
		bool bWaiting = false;
		// An item.
		TArray<FRow> TopRows;
		TArray<FLine> Lines;
		bool bInscription = false;
		bool bCanEdit = false;
		FString Inscription;
		FString Scribe;
		// A spell.
		FString School;
		uint32 SpellIcon = 0;
		TArray<FRow> SpellRows;
		FString Description;
		FString Ingredients;
		// A player or a creature.
		TArray<FString> HeadLines;
		FString Level;
		TArray<FRow> Stats;
		/** The rows after the stats: headings and value rows in their groups (a group starts at a heading or at bGroupStart). */
		TArray<FRow> Extras;
		FString Legend;
	};

	// --- The model (no Slate, no client: tests build it from made-up appraisals) ----------------------------------------------
	/** Every line of retail's item text, the Value, Burden and Workmanship rows taken out of it. */
	FModel ItemModel(const FACEAppraisalInfo& Info, UACEDatSubsystem* Dat, const FACEPlayerVitals* Viewer);
	/**
	 * A player or a creature. Headings: heritage, title and killer status (a player's character layout), or the kind (a creature).
	 * bPlayer: Enlightenment is shown (from the subject; with no subject known, when the server sent it).
	 */
	FModel CharacterModel(const FACEAppraisalInfo& Info, TConstArrayView<FString> HeadLines, const FString& AllegianceName, bool bPlayer);
	/** A spell from the DAT's examination text (TryGetSpellExamination) and its name and icon. */
	FModel SpellModel(int32 SpellId, const FString& Name, uint32 Icon, const FString& Details);
	/** The waiting state for a selection (retail's text). */
	FModel WaitingModel(int32 Guid, const FString& Name);
	/** The model for an appraisal as the game has it (the formatters, the DAT, the subject, the viewer). */
	FModel ModelFor(const FACEAppraisalInfo& Info);
	/** 2026-11-30: the height every kind opens at until the bottom edge is dragged, and the least it can be dragged to (css px). */
	inline constexpr float DefaultHeightCss = 412.f;
	/** Audit fixes 2 (2026-11-30): the inside's width, one for all kinds. */
	inline constexpr float InsideWidthCss = 360.f;
	inline constexpr float MinHeightCss = 240.f;
	/** Retail's limit for an inscription (measured by gvbz on the retail client). */
	inline constexpr int32 InscriptionMaxLength = 300;
	/** The inscription box: four lines of 21 with 10 above and below, frame included. */
	inline constexpr float InscriptionBoxCss = 104.f;
	/**
	 * Long check fixes (plan 46): every kind's labels, text and values start this far from the frame at the left and end this far
	 * before the scrollbar's place at the right (the bar's place is kept so the text does not move when the bar shows).
	 */
	inline constexpr float MarginCss = 12.f;
	inline constexpr float ScrollbarCss = 14.f;
	/** The text's width, css px: the inside less both margins and the scrollbar's place. */
	inline constexpr float TextWidthCss = 360.f - 2.f * 12.f - 14.f;
	/** An item's inscription: the line in place of the box (the title's line, 2 css px), then the area under it. */
	inline constexpr float InscriptionLineCss = 2.f;
	/**
	 * Long check fixes (plan 46, item 22): the line's top above the bottom frame with no signature (the line, the area and its 18 under
	 * it): 124 css px. The Effects window's line above the description is as far from its bottom frame.
	 */
	inline constexpr float InscriptionLineFromBottomCss = InscriptionLineCss + InscriptionBoxCss + 18.f;
	/** The window's inside in css px for a model: the kind's width (the references') and the one height (DefaultHeightCss). */
	FVector2D InsideCss(const FModel& Model);
	/** The content's own size in css px (every kind; it scrolls when the window is shorter). */
	FVector2D ContentCss(const FModel& Model);
	/**
	 * The 3D model's area in a player's or creature's window, css px of the inside: the inside's whole width, from under the header
	 * block's line to the bottom of the window as it opens (DefaultHeightCss); in a shorter window (InsideHeightCss) to its bottom.
	 * The whole model is drawn inside it.
	 */
	FBox2D ModelRectCss(const FModel& Model, float InsideHeightCss);
	/** An item's inscription block under its text, css px: the box, and under it the signature's line or the bottom margin. */
	float InscriptionBlockCss(const FModel& Model);
	/** The desk's spec for a model. */
	FPersonalUIWindowSpec MakeSpec(const FModel& Model);
	inline const TCHAR* WindowId = TEXT("Examine");

	// --- The window in the game -----------------------------------------------------------------------------------------------
	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	bool IsOpen();
	const FModel& Shown();
	/** Shows a model (opens the window or shows it in place). Source for the log. */
	void Show(const FModel& Model, const TCHAR* Source);
	/** Closes it (the player: retail's dismissal; a reply already asked for is not shown). An open inscription edit is committed first. */
	void Close(const TCHAR* Source);
	/** The Spellbook's menu: Examine on a spell. False when the spell is not known. */
	bool OpenSpell(int32 SpellId, const TCHAR* Source);
	/**
	 * The Examine key (from PersonalNewInterfaceKeys::Poll, after retail's own handling of it in the same poll) and the target window's
	 * glass: retail toggles an open examination of the selection. bWasShowingSelection: the window showed the selection before the
	 * key or the glass was handled.
	 */
	void OnExamineCommand(bool bWasShowingSelection, const TCHAR* Source);
	/** The window shows the client's selected object now. */
	bool IsShowingSelection();
	/** The Examine key's poll (PersonalNewInterfaceKeys::Poll). */
	void PollKeys(APlayerController* PC);
	/** A reply as the session gives it (tests feed their own). */
	void HandleAppraisal(const FACEAppraisalInfo& Info);
	/** The selection changed (tests feed their own): follows it, as retail. */
	void HandleSelection(int32 Guid, const FString& Name, bool bValid);
	/** The inscription's edit (tests): begin, the text, commit (Enter with Ctrl, Tab, a press elsewhere) or cancel (Escape). */
	bool BeginInscriptionEdit();
	void CommitInscription(const FString& Text, const TCHAR* Source);
	void CancelInscription();
	bool IsEditingInscription();
	/** Tests: what the inscription commit sent (empty: nothing), and the client in place of the game's (null: the game's). */
	FString LastInscriptionSentForTests();
	struct FTestEnv
	{
		TFunction<void(int32 Guid)> Identify;
		TFunction<void(int32 Guid, const FString& Text)> SetInscription;
		TFunction<int32()> SelectedObject;
		TFunction<FString()> PlayerName;
		TFunction<FString()> AccountName;
		/** The item is the player's (in a pack or worn). */
		TFunction<bool(int32 Guid)> IsMine;
		TFunction<uint64()> RequestSerial;
		TFunction<int32()> RequestGuid;
	};
	void SetEnvForTests(const FTestEnv* Env);
	/** The 3D model's picture of the shown player or creature (null: none yet). */
	const FSlateBrush* GameModelBrush();
	/** The log line. */
	FString Describe();
}

/** The examine window's content for a model, at the active Interface Scale step (built again when the step changes). */
class SPersonalUIExamine : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIExamine) : _ModelBrush(nullptr) {}
		SLATE_ARGUMENT(PersonalUIExamine::FModel, Model)
		/** Pictures: the scroll box's handle at this start and length (css px), as the reference draws it. */
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
		/** Pictures and tests: the model's brush (the 3D model) in place of the game's capture (null: none). */
		SLATE_ARGUMENT(const FSlateBrush*, ModelBrush)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	const PersonalUIExamine::FModel& GetModel() const { return Model; }
	/** The pieces by name (tests and pictures): rows "row <label>" and "value <label>", "heading <text>", "rule", "scroll", "inscription",
	 * "inscription label", "level", "level box", "school", "icon", "line <n>", "model". */
	TSharedPtr<SWidget> GetPiece(const FString& Name) const;
	TArray<FString> GetPieceNames() const;
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	TSharedPtr<SPersonalUITextInput> GetInscriptionBox() const { return InscriptionBox; }
	static TSharedPtr<SPersonalUIExamine> FindIn(const TSharedPtr<SWidget>& Content);
	/**
	 * Audit fixes 2: the inside's height in pixels (the tick reads it from the window; tests set it). The scroll box, the model's area
	 * and an item's inscription block are moved in place; nothing is built again. The counts tell a build from such a move.
	 */
	void SetViewHeightPx(int32 Height);
	int32 GetBuildCount() const { return BuildCount; }
	int32 GetHeightLayouts() const { return HeightLayouts; }
	/** What does not scroll: the scroll box and an item's inscription block ("scroll", "inscription", "signature" are placed on it). */
	TSharedPtr<SPersonalUIPxCanvas> GetOuterCanvas() const { return OuterCanvas; }
	TSharedPtr<SPersonalUIPxCanvas> GetBackCanvas() const { return BackCanvas; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void Build();
	/** Returns the scrolling content's height in pixels (the rows and the text; the inscription block is placed by LayOutHeight). */
	int32 BuildItem(SPersonalUIPxCanvas& Canvas, int32 Step);
	void LayOutHeight();
	void BuildSpell(SPersonalUIPxCanvas& Canvas, int32 Step);
	void BuildCharacter(SPersonalUIPxCanvas& Canvas, int32 Step);

	PersonalUIExamine::FModel Model;
	TOptional<FVector2D> ForceThumbCss;
	const FSlateBrush* FixedModelBrush = nullptr;
	bool bFixedModel = false;
	int32 BuiltStep = 0;
	TMap<FString, TSharedPtr<SWidget>> Pieces;
	TArray<FString> PieceOrder;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TSharedPtr<SPersonalUITextInput> InscriptionBox;
	/** The 3D model's own canvas, under the rows (one canvas paints its children from one layer: the text could come out under the picture). */
	TSharedPtr<SPersonalUIPxCanvas> BackCanvas;
	TSharedPtr<SPersonalUIPxCanvas> OuterCanvas;
	int32 BuildCount = 0;
	int32 HeightLayouts = 0;
	/** Server windows run 2: the inside's height it was built for (pixels; the bottom edge makes the window taller). */
	int32 BuiltViewPx = 0;
	/** The inside's height the window gave it last (pixels; 0 before the first layout). */
	int32 AllottedPx = 0;
	/** The inside's height in pixels for a build (at least the kind's own height). */
	int32 ViewPx(int32 Step) const;
};
