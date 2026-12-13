#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Personal/UI/PersonalUIControls.h"
#include "ACECharacterCreation.h"

class SPersonalUIPxCanvas;
class SPersonalUIButton;
class SPersonalUICheck;
class SPersonalUIWindowButton;
struct FPersonalUIWindowSpec;
struct FSlateBrush;

/**
 * New interface, server windows run 2 (2026-11-30): the barber window (reference Barber.png and the README). Every control retail's
 * barber has (UACEUICharGenBinder in barber mode, ACEUIBarberBinder.cpp): hair style, eyes, nose and mouth with their arrows; skin; the
 * color spots of the field chosen (hair colors, eye colors, the skin) and its shade (hair, skin); the heritage's own option (Suppress
 * Crown, Earthbound, No Flame); the head's preview, turned by the two arrows (on until pressed again, as retail) or a drag, zoomed with
 * the wheel. The editing is retail's own model (FACECharacterCreation: RestoreBarber, BuildBarberProfile) and its rules copied.
 * - Apply: retail's FinishBarber with the edit (0x0311). Cancel (gvbz): a FinishBarber with the unchanged values, so the server clears
 *   its barber state (retail sends nothing). Escape is Cancel.
 * - One marked line (the top of UACEUIGameplayBinder::RefreshBarber) keeps retail's editor shut while the new interface is on.
 */
namespace PersonalUIBarber
{
	inline const TCHAR* WindowId = TEXT("Barber");

	/** The editor: retail's model and the barber's own state. */
	struct FEditor
	{
		FACECharacterCreation Model;
		FACECharacterCreation Strings;
		FACEBarberProfile Original;
		FACECGSelection Initial;
		bool bSuppress = false;
		bool bSuppressOriginal = false;
		/** The field whose colors the spots show: 0 hair, 1 eyes, 2 nose, 3 mouth, 4 skin (retail's ColorField). */
		int32 ColorField = 0;
		/** 1 clockwise, -1 counter-clockwise, 0 still (retail's RotateDirection: a press toggles it). */
		int32 Turning = 0;
		float Yaw = 180.f;
		float Zoom = 0.f;
		bool bLoaded = false;
		/** The preview must be built again. */
		bool bDirty = true;
	};

	// --- Retail's rules (no Slate) ---------------------------------------------------------------------------------------
	/** One step of a field's choices (retail's Spin): 0 hair style, 1 eyes, 2 nose, 3 mouth; the colors then show that field. */
	void Spin(FEditor& E, int32 Field, int32 Direction);
	/** A color spot clicked (retail's ColorSpot): hair or eye color of the field shown. */
	void PickColor(FEditor& E, int32 Index);
	/** The shade (retail's GradientScroll): hair or skin, 0 to 1. */
	void SetShade(FEditor& E, double Shade);
	/** The field's shade shown now, or -1 when it has none (eyes). */
	double ShadeOf(const FEditor& E);
	/**
	 * Fixes before the merge (gvbz, 2026-12-01): what the head's preview shows for the edit. The model is applied again (its appearance
	 * and its preview materials) only when this changes. The shade picks one of a palette set's palettes, so most pointer moves of a
	 * shade drag change nothing that is shown; before, every one of them applied the model again.
	 */
	struct FShown
	{
		uint64 Appearance = 0;
		uint32 Setup = 0;
		uint32 Animation = 0;
		bool bAnimated = false;
		bool bValid = false;
		bool operator==(const FShown& O) const
		{
			return Appearance == O.Appearance && Setup == O.Setup && Animation == O.Animation && bAnimated == O.bAnimated && bValid == O.bValid;
		}
	};
	/** The edit's model as retail's BuildBarberPreview makes it (the profile's head, textures and palettes). False: no appearance. */
	bool PreviewObject(const FEditor& E, FACEWorldObject& Out);
	/** What the preview shows for the edit (bAnimate: zoomed out, the idle animation plays). */
	FShown ShownFor(const FEditor& E, bool bAnimate, FACEWorldObject* OutObject = nullptr);
	/** How often the preview's model was applied since the window opened (the log). */
	int32 StageApplies();
	/** The heritage has its own option (Shadowbound, Penumbraen: Suppress Crown; Empyrean: Earthbound; Undead: No Flame). */
	bool HasOption(const FEditor& E);
	FString OptionText(const FEditor& E);
	/** The labels of the rows (retail's barber strings), and whether nose and mouth show (not for Gear Knights and Olthoi). */
	TArray<FString> RowLabels(const FEditor& E);
	/** What Apply sends, and what Cancel sends (the unchanged values). */
	FACEBarberProfile ApplyProfile(const FEditor& E);
	FACEBarberProfile CancelProfile(const FEditor& E);
	/** The colors of the spots of the field shown (at most 9). */
	TArray<FColor> SpotColors(const FEditor& E);
	/** The chosen spot of the field shown, or INDEX_NONE. */
	int32 ChosenSpot(const FEditor& E);

	/** Tests: the session's barber and the send in place of the game's (Finish gets the profile; null: the game's). */
	struct FTestEnv
	{
		TFunction<bool(FACEBarberProfile& Profile, uint32& Heritage, uint32& Gender, uint32& Revision)> Read;
		TFunction<bool(const FACEBarberProfile&)> Finish;
		/** The model loaded (the DAT's character creation), or false. */
		TFunction<bool(FACECharacterCreation& Model, FACECharacterCreation& Strings)> Load;
	};
	void SetEnvForTests(const FTestEnv* Env);
	FEditor& Editor();
	/**
	 * Audit fixes 2 (gvbz, 2026-11-30): the turn (FEditor::Turning) a rotate arrow starts: the left arrow 1, the right arrow -1, as
	 * retail's two arrows turn the head. They were the other way round.
	 */
	int32 TurnOfButton(bool bLeftButton);

	void Apply();
	void Cancel(const TCHAR* Source);
	bool IsOpen();
	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	void Reset();
	/** The interface switch: the barber closes (decided by gvbz; the server clears its state as with Cancel). */
	void OnInterfaceSwitched();
	FString Describe();
	FPersonalUIWindowSpec MakeSpec();
	/** The preview's picture (the game's capture), or null. */
	const FSlateBrush* PreviewBrush();
}

class SPersonalUIBarber : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIBarber) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Refresh(bool bForce = false);
	static TSharedPtr<SPersonalUIBarber> FindIn(const TSharedPtr<SWidget>& Content);
	TSharedPtr<SWidget> GetPiece(const FString& Name) const;
	TArray<FString> GetPieceNames() const;

	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Build();
	FString ShapeNow() const;
	TOptional<EPersonalUIPressLook> ForceLook;
	int32 BuiltStep = 0;
	FString BuiltShape;
	TMap<FString, TSharedPtr<SWidget>> Pieces;
	TArray<FString> PieceOrder;
};
