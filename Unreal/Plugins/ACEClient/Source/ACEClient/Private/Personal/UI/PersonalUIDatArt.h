#pragma once

#include "CoreMinimal.h"

class FACEDatTextureResolver;
struct FSlateBrush;

/**
 * New interface (2026-11-30, the audit's barber and chess): retail's own pictures from the game's art (the portal DAT's 0x06 pictures),
 * as brushes at the pictures' own size. Read through the client's DAT texture resolver, as retail's interface reads them; kept for the
 * run. Null outside the game (no DAT) or when a picture is not there: the caller then draws nothing.
 */
namespace PersonalUIDatArt
{
	/** A picture as the DAT has it. */
	const FSlateBrush* Brush(uint32 PictureId);
	/**
	 * A picture with its black pixels in a color, their coverage kept (retail's barber color spots: UACEUICharGenBinder::RefreshColors).
	 */
	const FSlateBrush* BrushWithBlackAs(uint32 PictureId, FColor Color);
	/** The picture's size in its own pixels (css px at 100%), or zero. */
	FIntPoint SizeOf(uint32 PictureId);
	/** Tests: the resolver in place of the game's (null: the game's). The cached brushes are dropped. */
	void SetResolverForTests(FACEDatTextureResolver* Resolver);
	/** The pictures asked for so far that were found, for the log. */
	TArray<uint32> Loaded();
}
