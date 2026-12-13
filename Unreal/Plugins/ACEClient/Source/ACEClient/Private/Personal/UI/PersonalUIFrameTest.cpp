#include "Personal/UI/PersonalUIFrameTest.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Layout/ArrangedChildren.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Widgets/SPanel.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUISizes::EText;

namespace PersonalUIFrameTest
{
namespace
{
	/** The test window's content: a caption with its id and size at the top left, and (TestSlots) the grid of slots under it. */
	class SFrameTestBody : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SFrameTestBody)
			{
				_Visibility = EVisibility::SelfHitTestInvisible;
			}
		SLATE_END_ARGS()

		SFrameTestBody() : Children(this) {}

		void Construct(const FArguments& InArgs, const FString& InId)
		{
			Id = InId;
			SetVisibility(InArgs._Visibility);
			const FString WindowId = Id;
			Children.Add(SNew(STextBlock)
				.TextStyle(&FPersonalUIStyle::Get().TextStyle(EText::Caption))
				.Text_Lambda([WindowId]
				{
					const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
					const FIntPoint Inside = Desk.InsidePx(WindowId);
					const int32 Step = FMath::Max(1, Desk.GetStep());
					FString Slots;
					if (const FPersonalUIWindowSpec* Spec = Desk.FindSpec(WindowId); Spec && Spec->IsStepped())
					{
						const int32 SlotPx = FMath::Max(1, PersonalUISizes::CssPx(Spec->StepCss, Step));
						Slots = FString::Printf(TEXT(" · %d × %d slots"), (Inside.X - PersonalUISizes::CssPx(float(Spec->StepBaseCss.X), Step)) / SlotPx,
							(Inside.Y - PersonalUISizes::CssPx(float(Spec->StepBaseCss.Y), Step)) / SlotPx);
					}
					return FText::FromString(FString::Printf(TEXT("%s%s · %.0f × %.0f css px"), *WindowId, *Slots, Inside.X * 100.0 / Step, Inside.Y * 100.0 / Step));
				}));
			const FPersonalUIWindowSpec* Spec = FindSpec(Id);
			if (Spec && Spec->IsStepped())
			{
				for (int32 I = 0; I < Spec->MaxSteps.X * Spec->MaxSteps.Y; ++I)
				{
					Children.Add(SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Empty));
				}
			}
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
			const int32 Step = PersonalUIScale::Step();
			const FVector2D Size = AllottedGeometry.GetLocalSize() * Scale;
			auto Place = [&](int32 Index, FIntPoint At, FIntPoint WH)
			{
				const TSharedRef<SWidget> Child = Children[Index];
				if (ArrangedChildren.Accepts(Child->GetVisibility()))
				{
					ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Child, FVector2D(At) / Scale, FVector2D(WH) / Scale));
				}
			};
			const int32 Pad = PersonalUISizes::CssPx(8.f, Step);
			const FVector2D Text = Children[0]->GetDesiredSize() * Scale;
			Place(0, FIntPoint(Pad, PersonalUISizes::CssPx(6.f, Step)), FIntPoint(FMath::Max(0, FMath::RoundToInt(Size.X) - 2 * Pad), FMath::CeilToInt(Text.Y)));
			const FPersonalUIWindowSpec* Spec = FindSpec(Id);
			if (!Spec || !Spec->IsStepped())
			{
				return;
			}
			// The slots reflow to the columns and rows that fit the inside.
			const int32 SlotPx = PersonalUISizes::Px(ESize::ItemSlot, Step);
			const FIntPoint Base(PersonalUISizes::CssPx(float(Spec->StepBaseCss.X), Step), PersonalUISizes::CssPx(float(Spec->StepBaseCss.Y), Step));
			const int32 Cols = FMath::Clamp((FMath::RoundToInt(Size.X) - Base.X) / SlotPx, 0, Spec->MaxSteps.X);
			const int32 Rows = FMath::Clamp((FMath::RoundToInt(Size.Y) - Base.Y) / SlotPx, 0, Spec->MaxSteps.Y);
			const FIntPoint Origin(Pad, Base.Y - Pad);
			for (int32 I = 0; I < Cols * Rows && I + 1 < Children.Num(); ++I)
			{
				Place(I + 1, Origin + FIntPoint((I % Cols) * SlotPx, (I / Cols) * SlotPx), FIntPoint(SlotPx, SlotPx));
			}
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }

	private:
		FString Id;
		TSlotlessChildren<SWidget> Children;
	};

	TArray<FPersonalUIWindowSpec> MakeSpecs()
	{
		TArray<FPersonalUIWindowSpec> Out;
		FPersonalUIWindowSpec Fixed;
		Fixed.Id = TEXT("TestFixed");
		Fixed.Title = TEXT("Fixed");
		Fixed.DefaultInsideCss = FVector2D(320.0, 120.0);
		Fixed.DefaultPlace = FVector2D(0.30, 0.25);
		Fixed.bSnaps = true;
		Out.Add(Fixed);

		FPersonalUIWindowSpec Slots;
		Slots.Id = TEXT("TestSlots");
		Slots.Title = TEXT("Slots");
		Slots.bPin = true;
		Slots.Resize = EPersonalUIResize::All;
		Slots.StepCss = 40.f;
		// 8 css px around the grid, and the caption's row above it.
		Slots.StepBaseCss = FVector2D(16.0, 40.0);
		Slots.DefaultSteps = FIntPoint(6, 3);
		Slots.MinSteps = FIntPoint(4, 1);
		// Slot windows (later the pack windows): at most 12 by 12, the same limit across and down (gvbz, 2026-11-25).
		Slots.MaxSteps = FIntPoint(12, 12);
		Slots.DefaultPlace = FVector2D(0.50, 0.25);
		Slots.bSnaps = true;
		Out.Add(Slots);

		FPersonalUIWindowSpec Chat;
		Chat.Id = TEXT("TestChat");
		Chat.Resize = EPersonalUIResize::All;
		Chat.DefaultInsideCss = FVector2D(400.0, 180.0);
		Chat.MinInsideCss = FVector2D(240.0, 120.0);
		Chat.DefaultPlace = FVector2D(0.30, 0.70);
		Chat.bSnaps = true;
		Out.Add(Chat);

		FPersonalUIWindowSpec Full;
		Full.Id = TEXT("TestFull");
		Full.Title = TEXT("Full");
		Full.bFullFrame = true;
		Full.bPin = true;
		Full.Resize = EPersonalUIResize::Bottom;
		Full.DefaultInsideCss = FVector2D(360.0, 200.0);
		Full.MinInsideCss = FVector2D(360.0, 120.0);
		Full.MaxInsideCss = FVector2D(360.0, 480.0);
		Full.DefaultPlace = FVector2D(0.70, 0.25);
		// The full frame does not snap, whatever is asked.
		Full.bSnaps = true;
		Out.Add(Full);
		return Out;
	}
}

TConstArrayView<FPersonalUIWindowSpec> Specs()
{
	static const TArray<FPersonalUIWindowSpec> All = MakeSpecs();
	return All;
}

const FPersonalUIWindowSpec* FindSpec(const FString& Id)
{
	for (const FPersonalUIWindowSpec& Spec : Specs())
	{
		if (Spec.Id.Equals(Id, ESearchCase::IgnoreCase))
		{
			return &Spec;
		}
	}
	return nullptr;
}

TSharedRef<SWidget> MakeBody(const FString& Id)
{
	return SNew(SFrameTestBody, Id);
}

void OpenOnDesk()
{
	for (const FPersonalUIWindowSpec& Spec : Specs())
	{
		PersonalUIWindows::Open(Spec, MakeBody(Spec.Id));
	}
}

bool Open(UWorld* World)
{
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	const UPersonalNewInterfaceSubsystem* NewInterface = GI ? GI->GetSubsystem<UPersonalNewInterfaceSubsystem>() : nullptr;
	if (!FPersonalNewInterface::IsActive() || !NewInterface || !NewInterface->GetLayer())
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: the test windows need the new interface on in the world (personal.NewInterface 1)"));
		return false;
	}
	OpenOnDesk();
	return true;
}

void Close()
{
	for (const FPersonalUIWindowSpec& Spec : Specs())
	{
		PersonalUIWindows::Close(Spec.Id, TEXT("console"));
	}
}

void Reset()
{
	for (const FPersonalUIWindowSpec& Spec : Specs())
	{
		PersonalUIWindows::Forget(Spec.Id);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: saved state of the test frames cleared (%s)"), *PersonalUIWindows::SavePath());
}

void Pin(const FString& Id, int32 On)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || !Spec->bPin || !PersonalUIWindows::IsOpen(Spec->Id))
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalUI: no open test window with Pin named '%s' (TestSlots, TestFull)"), *Id);
		return;
	}
	PersonalUIWindows::SetPinned(Spec->Id, On < 0 ? !PersonalUIWindows::Desk().IsPinned(Spec->Id) : On > 0);
}

void Front(const FString& Id)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || !PersonalUIWindows::IsOpen(Spec->Id))
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalUI: no open test window named '%s'"), *Id);
		return;
	}
	PersonalUIWindows::Raise(Spec->Id);
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: window '%s' in front (new windows in front of plugin windows: %s)"), *Spec->Id,
		PersonalUILayerOrder::AreNewWindowsInFront() ? TEXT("yes") : TEXT("no"));
}

void Move(const FString& Id, float XCss, float YCss)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || !PersonalUIWindows::IsOpen(Spec->Id))
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalUI: no open test window named '%s'"), *Id);
		return;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const int32 Step = Desk.GetStep();
	// As a drag by the title bar: the window comes to the front, then moves.
	PersonalUIWindows::Raise(Spec->Id);
	Desk.MoveTo(Spec->Id, FIntPoint(PersonalUISizes::CssPx(XCss, Step), PersonalUISizes::CssPx(YCss, Step)));
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s moved (console)"), *PersonalUIWindows::Describe(Spec->Id));
}

void TogglePluginManager(UWorld* World)
{
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	if (UACEPluginSubsystem* Plugins = GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr)
	{
		Plugins->TogglePanel();
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Plugin Manager toggled (new windows in front of plugin windows: %s)"),
			PersonalUILayerOrder::AreNewWindowsInFront() ? TEXT("yes") : TEXT("no"));
	}
}
}
