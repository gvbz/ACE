#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"

class SPersonalUIPxCanvas;
class SPersonalUIServerRow;
class SPersonalUIPopupAnchor;
class SPersonalUIButton;
class SPersonalUIWindowButton;
struct FPersonalUIWindowSpec;
struct FACEWorldObject;
namespace PersonalUIBackpack { struct FDropTarget; }

/**
 * New interface, server windows run 2 (2026-11-30): the salvage window (references Salvage_Empty, Salvage_Items). Retail's salvage
 * queue is its model; adding, taking out and Salvage are retail's own steps (FPersonalNewInterface::RetailSalvageAct).
 * - Opens from an owned Ust as today (retail's ShowSalvagePanel); closes as retail (nothing is sent; retail sends nothing).
 * - A drop from the Backpack, the pack windows or the main pack's window adds by retail's rules and message; a pack adds its items.
 * - A double click or a drag out takes an item out; a right click opens Examine. Queued items show the offered mark (retail's).
 * - Salvage sends retail's 0x027D; the result is retail's chat lines. Not available while the row is empty.
 */
namespace PersonalUISalvage
{
	inline const TCHAR* WindowId = TEXT("Salvage");
	/** After-merge build 1: the row is exactly this many whole slots wide at every step (SPersonalUIServerRow::WidthPxForSlots). */
	inline constexpr int32 SlotsShown = 18;
	inline const TCHAR* WarningLead = TEXT("Warning:");
	inline const TCHAR* WarningRest = TEXT(" items in this panel will be destroyed.");

	struct FSource
	{
		TFunction<bool(FPersonalNewInterface::FRetailSalvage&)> Read;
		TFunction<bool(FPersonalNewInterface::ESalvageAct, int32)> Act;
		TFunction<bool(int32, FACEWorldObject&)> Object;
		TFunction<void(int32)> Examine;
	};
	void SetSourceForTests(const FSource* Source);

	void ItemClicked(int32 Guid);
	void ItemDoubleClicked(int32 Guid);
	void RowDropped(int32 Guid, const PersonalUIBackpack::FDropTarget& Where);
	void PressSalvage();
	void CloseByPlayer(const TCHAR* Source);
	bool IsOpen();
	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	void Reset();
	FString Describe();
	FPersonalUIWindowSpec MakeSpec();
}

class SPersonalUISalvage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISalvage) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Refresh(bool bForce = false);
	static TSharedPtr<SPersonalUISalvage> FindIn(const TSharedPtr<SWidget>& Content);
	TSharedPtr<SPersonalUIServerRow> GetRow() const { return Row; }
	TSharedPtr<SPersonalUIButton> GetSalvageButton() const { return SalvageButton; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SWidget> GetWarning() const { return Warning; }
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	void OpenMenu(int32 Guid, FVector2D AbsoluteAt);
	bool TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const;

private:
	void Build();
	FString ShapeNow() const;
	TOptional<EPersonalUIPressLook> ForceLook;
	int32 BuiltStep = 0;
	FString BuiltShape;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIServerRow> Row;
	TSharedPtr<SPersonalUIButton> SalvageButton;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SWidget> Warning;
};
