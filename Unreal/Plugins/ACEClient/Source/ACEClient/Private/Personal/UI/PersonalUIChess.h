#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"

class SPersonalUIPxCanvas;
class SPersonalUIButton;
struct FPersonalUIWindowSpec;

/**
 * New interface, server windows run 2 (2026-11-30): the chess window (references Chess_NewGame, Chess_NotInGame; Chess_LastMove only
 * for the look). Chess stays as retail and is only replicated in the new frame (gvbz): the window takes retail's side panel page
 * (MiniGamePanel_Field, the existing page hook) and does exactly what retail's does through its own steps: the board turned as retail
 * turns it (the player's own color at the bottom), a click on the piece and a click on the square (retail's click rules and its
 * selection frame), Resign (retail's question, asked in the new question window), Stalemate and Retract, retail's messages. Nothing
 * retail lacks: no player names, no To Move line, no outline on the last move. From the references: the frame, the title Chess, the
 * board's and the pieces' look, the files and ranks (following the board's turn), the buttons and the text when not in a game.
 */
namespace PersonalUIChess
{
	inline const TCHAR* WindowId = TEXT("Chess");
	inline const TCHAR* NotInGameText = TEXT("Double-click a chessboard in the world to join a game. Board pieces will appear here once joined.");

	struct FSource
	{
		TFunction<bool(FPersonalNewInterface::FRetailChess&)> Read;
		TFunction<void(FPersonalNewInterface::EChessAct, int32, int32)> Act;
	};
	void SetSourceForTests(const FSource* Source);

	/** The board square (X, Y: white's back rank at Y 0) shown at a column and row from the top left, as retail turns the board. */
	FIntPoint SquareAt(int32 Column, int32 RowFromTop, int32 MyColor);
	/** The file letter under a column and the rank number beside a row, as the board is turned. */
	FString FileLabel(int32 Column, int32 MyColor);
	FString RankLabel(int32 RowFromTop, int32 MyColor);
	/** The glyph for a piece code (0 none; + white, - black; 1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king). */
	FString PieceGlyph(int8 Piece);
	/**
	 * 2026-11-30 (gvbz, audit): retail's picture of a piece in the game's art (1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king; negative
	 * for black): 0x06004CFD to 0x06004D02 for white (pawn, bishop, knight, rook, queen, king), 0x06004D03 to 0x06004D08 for black. 0: none.
	 */
	uint32 PiecePicture(int8 Piece);

	void SquareClicked(int32 Column, int32 RowFromTop);
	void PressResign();
	void PressStalemate();
	bool IsOpen();
	void Open(const TCHAR* Source);
	void Close(const TCHAR* Source);
	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	void Reset();
	void OnInterfaceSwitched();
	FString Describe();
	FPersonalUIWindowSpec MakeSpec(bool bInGame);
}

class SPersonalUIChess : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChess) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Refresh(bool bForce = false);
	static TSharedPtr<SPersonalUIChess> FindIn(const TSharedPtr<SWidget>& Content);
	TSharedPtr<SWidget> GetPiece(const FString& Name) const;
	TSharedPtr<SWidget> GetSquare(int32 Column, int32 RowFromTop) const;
	TSharedPtr<SPersonalUIButton> GetButton(int32 Index) const;

private:
	void Build();
	FString ShapeNow() const;
	TOptional<EPersonalUIPressLook> ForceLook;
	int32 BuiltStep = 0;
	FString BuiltShape;
	TMap<FString, TSharedPtr<SWidget>> Pieces;
	TArray<TSharedPtr<SWidget>> Squares;
	TArray<TSharedPtr<SPersonalUIButton>> Buttons;
};
