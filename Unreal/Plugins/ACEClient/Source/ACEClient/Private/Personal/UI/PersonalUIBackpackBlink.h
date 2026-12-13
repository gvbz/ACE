#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;

/**
 * New interface, automation build 1 (gvbz, 2026-12-05): the worn item clicked on the Backpack page's character model blinks.
 * - Made as Thwargle's own blink on his paper doll (UACEUIGameplayBinder::RefreshSelection and TickSelectionFlash, v166): the
 *   Setup parts of the regions whose outermost worn item is the clicked one (PersonalUIBackpackPick::Regions) get a copy of each
 *   of their materials, and the copy's EmissiveStrength is changed: the item's own colors, brighter and then darker. No color is
 *   laid over them, no material file is added. When the blink ends the parts get their own materials back.
 * - His numbers: 0.4 s in all, once; the first 0.2 s at the part's strength plus 1, the last 0.2 s at 0.6 of it.
 * - His blink draws his doll again on every frame while it runs. Here the model is drawn again only when the look changes: at the
 *   start, at 0.2 s and at the end (three captures). Between them a frame costs one comparison; with no blink, one test for zero.
 * - A click during a blink starts it again for the item clicked.
 */
namespace PersonalUIBackpackBlink
{
	/** Thwargle's numbers (TickSelectionFlash). */
	inline constexpr double Seconds = 0.4;
	inline constexpr double BrightSeconds = 0.2;
	inline constexpr float BrightAdd = 1.f;
	inline constexpr float DarkFactor = 0.6f;

	enum class EPhase : uint8
	{
		/** No blink: the parts' own materials. */
		None,
		Bright,
		Dark,
	};
	/** The look at a time since the start: Bright to 0.2 s, Dark to 0.4 s, then None. */
	EPhase PhaseAt(double Elapsed);
	/** A part material's EmissiveStrength in a phase, from its own value. */
	float StrengthIn(EPhase Phase, float Base);
	/** The Setup parts of the regions whose outermost worn item is Item (as Thwargle's blink picks them). */
	TArray<int32> PartsOf(int32 Item, const TFunction<int32(int64 Mask)>& UpperWorn);

	/**
	 * The part materials of a figure (an actor with the client's appearance component) while they are changed: a copy of every
	 * material of the given parts, kept with the material it stands for. Its owner calls Restore before it goes (it holds objects).
	 */
	class FPartShade
	{
	public:
		/** The parts in the phase's look; None gives them their own materials back. A part's mesh that is gone is left out. */
		void Show(AActor* Actor, TConstArrayView<int32> Parts, EPhase Phase);
		void Restore();
		int32 NumSlots() const { return Slots.Num(); }

	private:
		struct FSlot
		{
			TWeakObjectPtr<UPrimitiveComponent> Mesh;
			int32 Index = 0;
			TStrongObjectPtr<UMaterialInterface> Original;
			TStrongObjectPtr<UMaterialInstanceDynamic> Copy;
			float Base = 1.f;
		};
		TArray<FSlot> Slots;
	};

	/** What shows the blink: the game's is the page's rig (PersonalUIBackpack.cpp); tests record. Phase None: as before the blink. */
	using FShow = TFunction<void(TConstArrayView<int32> Parts, EPhase Phase)>;
	void SetShow(FShow Show);

	/** A left click on the model picked a worn item: its blink starts (again, when one runs). Nothing for an item with no parts. */
	void Start(int32 Item);
	/** Once a frame (PersonalUIBackpack::Tick): shows the next look when its time has come. Nothing with no blink. */
	void Tick();
	/** Ends a running blink now, the parts as before (the rig goes or the character is put on it again). */
	void Stop();

	bool IsRunning();
	/** The item blinking; 0: none. */
	int32 Item();
	EPhase Phase();
	/** Tests: how many times a look was shown since the process started. */
	int32 NumShown();
}
