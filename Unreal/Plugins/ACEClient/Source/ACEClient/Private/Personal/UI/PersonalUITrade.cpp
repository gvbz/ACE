// New interface, server windows run 2 (2026-11-30): the trade window (PersonalUITrade.h).
#include "Personal/UI/PersonalUITrade.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACETypes.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUITradeData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FLinearColor NameColor() { return FLinearColor(FColor(228, 228, 0)); }
	FLinearColor NumberColor() { return FLinearColor(FColor(121, 210, 121)); }

	/**
	 * Audit fixes 2 (gvbz, 2026-11-30): the window is slightly wider (968 css px inside at 100%; it was 960) so that each slot area holds 11
	 * whole slots with nothing of a slot's width left free at its right. Across, in pixels at a step: 14, their row (11 slots), 4, the line
	 * between the sides, your row (11 slots), 13. What was right of the line moved right with it.
	 */
	struct FTradeAcross
	{
		int32 RowW = 0, OtherLeft = 0, Divider = 0, DividerW = 1, SelfLeft = 0, Width = 0;
		/** How far the pieces right of the middle moved from their places in the 960 wide window. */
		int32 Shift = 0;
	};

	FTradeAcross Across(int32 Step)
	{
		FTradeAcross A;
		A.RowW = SPersonalUIServerRow::WidthPxForSlots(PersonalUITrade::SlotsPerSide, Step);
		A.OtherLeft = Css(14.f, Step);
		A.Divider = A.OtherLeft + A.RowW + Css(4.f, Step);
		A.DividerW = FMath::Max(1, Css(1.f, Step));
		A.SelfLeft = A.Divider + A.DividerW;
		A.Width = A.SelfLeft + A.RowW + Css(13.f, Step);
		A.Shift = A.Divider - Css(480.f, Step);
		return A;
	}
	FLinearColor ArrowGrey() { return FLinearColor(FColor(96, 94, 90)); }
	FLinearColor ArrowGreen() { return FLinearColor(FColor(70, 170, 80)); }

	/** The thin line between the two sides. */
	class SPersonalUITradeDivider : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUITradeDivider)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			// MakeBox draws with the tint it is given, not the brush's own color.
			static const FSlateColorBrush Brush(FLinearColor::White);
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), &Brush, ESlateDrawEffect::None, FLinearColor(FColor(0x6E, 0x55, 0x2E)));
			return Layer + 1;
		}
	};
}

// ---------------------------------------------------------------------------------------------------------------------------
// The arrow

void SPersonalUITradeArrow::Construct(const FArguments& InArgs)
{
	bLeft = InArgs._bLeft;
	bButton = InArgs._bButton;
	bAccepted = InArgs._bAccepted;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	SetVisibility(bButton ? EVisibility::Visible : EVisibility::HitTestInvisible);
}

int32 SPersonalUITradeArrow::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUITradeData;
	const FIntPoint Size = PersonalUIPaint::SizePx(G);
	// The arrow: a body two thirds of the height, a head the full height at its pointed end, drawn row by row (a flat fill).
	FLinearColor Fill = IsAccepted() ? ArrowGreen() : ArrowGrey();
	if (bButton && GetLook() == EPersonalUIPressLook::Hover)
	{
		Fill = Fill * 1.15f;
		Fill.A = 1.f;
	}
	static const FSlateColorBrush White(FLinearColor::White);
	const int32 HeadW = FMath::Max(1, Size.Y * 2 / 3);
	const int32 BodyTop = Size.Y / 6, BodyBottom = Size.Y - Size.Y / 6;
	const FLinearColor Outline(0.f, 0.f, 0.f, 0.8f);
	for (int32 Y = 0; Y < Size.Y; ++Y)
	{
		// The head's width at this row: full at the middle, nothing at the top and bottom.
		const float Mid = (Size.Y - 1) * 0.5f;
		const int32 Reach = FMath::RoundToInt(HeadW * (1.f - FMath::Abs(Y - Mid) / FMath::Max(1.f, Mid)));
		int32 From = 0, To = 0;
		const bool bBody = Y >= BodyTop && Y < BodyBottom;
		if (bLeft)
		{
			From = HeadW - Reach;
			To = bBody ? Size.X : HeadW;
		}
		else
		{
			From = bBody ? 0 : Size.X - HeadW;
			To = Size.X - HeadW + Reach;
		}
		if (To > From)
		{
			FSlateDrawElement::MakeBox(Out, LayerId, PersonalUIPaint::Px(G, float(From), float(Y), float(To - From), 1.f), &White, ESlateDrawEffect::None, Fill);
		}
	}
	// "Trade" on the body.
	const FSlateFontInfo Font = PersonalUIFonts::Font({false, 12.f, 15.f, 0.f});
	FVector2D TextSize(0.0, 0.0);
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(FText::FromString(TEXT("Trade")), Font, 1.f);
	}
	const float BodyLeft = bLeft ? float(HeadW) : 0.f, BodyRight = bLeft ? float(Size.X) : float(Size.X - HeadW);
	const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
	const FVector2D TextPx(((BodyLeft + BodyRight) * 0.5f) - TextSize.X * Scale * 0.5f, Size.Y * 0.5f - TextSize.Y * Scale * 0.5f);
	FSlateDrawElement::MakeText(Out, LayerId + 1, G.ToPaintGeometry(FVector2f(TextSize), FSlateLayoutTransform(FVector2f(TextPx / Scale))), FText::FromString(TEXT("Trade")),
		Font, ESlateDrawEffect::None, IsAccepted() ? FLinearColor(FColor(220, 222, 215)) : FLinearColor(FColor(180, 176, 166)));
	(void)Outline;
	return LayerId + 2;
}

namespace PersonalUITrade
{
using namespace PersonalUITradeData;
using FRetailTrade = FPersonalNewInterface::FRetailTrade;
using ETradeAct = FPersonalNewInterface::ETradeAct;

namespace
{
	struct FState
	{
		TOptional<FSource> TestSource;
		bool bOpen = false;
		int32 DropId = INDEX_NONE;
		bool bClosingOwn = false;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: trade %s"), *Text);
	}

	const FSource& Src()
	{
		static FSource Game;
		if (S().TestSource.IsSet())
		{
			return S().TestSource.GetValue();
		}
		if (!Game.Read)
		{
			Game.Read = [](FRetailTrade& Out) { return FPersonalNewInterface::ReadRetailTrade(PersonalUIServerWindows::Binder(), Out); };
			Game.Act = [](ETradeAct Act, int32 A) { FPersonalNewInterface::RetailTradeAct(PersonalUIServerWindows::Binder(), Act, A); };
			Game.Object = [](int32 Guid, FACEWorldObject& Out)
			{
				UACEClientSubsystem* C = PersonalUIServerWindows::Client();
				return C && C->GetWorldObject(Guid, Out);
			};
			Game.Examine = [](int32 Guid) { PersonalUIServerRow::ExamineInGame(Guid); };
		}
		return Game;
	}

	FRetailTrade ReadNow()
	{
		FRetailTrade V;
		if (Src().Read)
		{
			Src().Read(V);
		}
		return V;
	}

	void Act(ETradeAct Act, int32 A = 0)
	{
		if (Src().Act)
		{
			Src().Act(Act, A);
		}
	}

	TSharedPtr<SPersonalUITrade> Content()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
		return Frame ? SPersonalUITrade::FindIn(Frame->GetContent()) : nullptr;
	}

	void OpenWindow()
	{
		if (!PersonalUIWindows::HasLayer() && !S().TestSource.IsSet())
		{
			return;
		}
		const TSharedRef<SPersonalUITrade> Window = SNew(SPersonalUITrade);
		PersonalUIWindows::Open(MakeSpec(), Window);
		Window->GiveArrowsToFrame();
	}
}

void SetSourceForTests(const FSource* Source)
{
	S().TestSource = Source ? TOptional<FSource>(*Source) : TOptional<FSource>();
}

void PressTrade()
{
	const FRetailTrade V = ReadNow();
	Log(V.bSelfAccepted ? TEXT("Trade: the accept taken back") : TEXT("Trade: accept"));
	Act(ETradeAct::Trade);
}

void PressClearAll()
{
	Log(TEXT("Clear All"));
	Act(ETradeAct::ClearAll);
}

void ItemClicked(int32 Guid)
{
	Act(ETradeAct::Select, Guid);
}

void CloseByPlayer(const TCHAR* Source)
{
	FState& St = S();
	if (!St.bOpen)
	{
		return;
	}
	St.bOpen = false;
	St.bClosingOwn = true;
	Act(ETradeAct::Close);
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		PersonalUIWindows::Close(WindowId, Source);
	}
	St.bClosingOwn = false;
	PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	Log(FString::Printf(TEXT("closed (%s): the server told"), Source));
}

bool IsOpen()
{
	return S().bOpen;
}

FIntPoint InsidePx(int32 Step)
{
	return FIntPoint(PersonalUITradeData::Across(Step).Width, PersonalUITradeData::Css(152.f, Step));
}

FPersonalUIWindowSpec MakeSpec()
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	Spec.Title.Reset();
	Spec.bClose = false;
	Spec.bPin = false;
	Spec.bSnaps = true;
	Spec.Resize = EPersonalUIResize::None;
	Spec.DefaultInsideCss = FVector2D(968.0, 152.0);
	// Audit fixes 2: the inside is the slot areas' own pixels at a step (11 whole slots each), so no part of a slot is left at any step.
	Spec.InsidePxAt = [](int32 Step) { return InsidePx(Step); };
	Spec.DefaultPlace = FVector2D(0.5, 0.72);
	Spec.OnClosed = [](const FString& Source)
	{
		if (!S().bClosingOwn)
		{
			CloseByPlayer(*Source);
		}
	};
	return Spec;
}

void Register()
{
	Unregister();
	S().DropId = PersonalUIServerWindows::RegisterDropTarget(WindowId, [](FVector2D At, PersonalUIBackpack::FDropTarget& Out)
	{
		const TSharedPtr<SPersonalUITrade> C = Content();
		return C && C->TargetAt(At, Out);
	});
}

void Unregister()
{
	if (S().DropId != INDEX_NONE)
	{
		PersonalUIServerWindows::UnregisterDropTarget(S().DropId);
		S().DropId = INDEX_NONE;
	}
}

void Reset()
{
	FState& St = S();
	if (St.bOpen && PersonalUIWindows::IsOpen(WindowId))
	{
		St.bClosingOwn = true;
		PersonalUIWindows::Close(WindowId, TEXT("reset"));
		St.bClosingOwn = false;
	}
	if (St.bOpen)
	{
		PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	}
	St.bOpen = false;
}

void Tick(float DeltaTime)
{
	FState& St = S();
	if (!FPersonalNewInterface::IsActive() && !St.TestSource.IsSet())
	{
		if (St.bOpen)
		{
			Reset();
		}
		return;
	}
	const FRetailTrade V = ReadNow();
	if (V.bOpen && !St.bOpen)
	{
		St.bOpen = true;
		OpenWindow();
		PersonalUIServerWindows::OnCursorWindowOpened(WindowId);
		Log(FString::Printf(TEXT("opened with 0x%08X '%s'"), uint32(V.Partner), *V.PartnerName));
	}
	else if (!V.bOpen && St.bOpen)
	{
		Log(TEXT("closed (retail's state)"));
		Reset();
		return;
	}
	if (St.bOpen && !PersonalUIWindows::IsOpen(WindowId) && PersonalUIWindows::HasLayer())
	{
		OpenWindow();
	}
	if (const TSharedPtr<SPersonalUITrade> C = Content())
	{
		C->Refresh();
	}
}

FString Describe()
{
	if (!S().bOpen)
	{
		return TEXT("trade closed");
	}
	const FRetailTrade V = ReadNow();
	return FString::Printf(TEXT("trade open with '%s': %d of theirs (%s), %d of yours (%s)"), *V.PartnerName, V.Other.Num(),
		V.bOtherAccepted ? TEXT("accepted") : TEXT("not accepted"), V.Self.Num(), V.bSelfAccepted ? TEXT("accepted") : TEXT("not accepted"));
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.Trade"),
		TEXT("New interface, server windows run 2: the trade window. log; trade (the Trade arrow); clearall; select <self|other> <n>; close; "
			"where <trade|clearall|close|self n|other n|box> (a piece's middle, desktop pixels, for a real click)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const FRetailTrade V = ReadNow();
			if (Verb == TEXT("trade")) PressTrade();
			else if (Verb == TEXT("clearall")) PressClearAll();
			else if (Verb == TEXT("close")) CloseByPlayer(TEXT("console"));
			else if (Verb == TEXT("select") && Args.Num() > 2)
			{
				const TArray<int32>& List = Args[1].ToLower() == TEXT("self") ? V.Self : V.Other;
				const int32 N = FCString::Atoi(*Args[2]);
				if (List.IsValidIndex(N - 1)) ItemClicked(List[N - 1]);
			}
			else if (Verb == TEXT("where"))
			{
				const TSharedPtr<SPersonalUITrade> C = Content();
				const FString What = Args.IsValidIndex(1) ? Args[1].ToLower() : FString();
				const int32 M = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;
				TSharedPtr<SWidget> Piece;
				if (C)
				{
					if (What == TEXT("trade")) Piece = C->GetArrow(true);
					else if (What == TEXT("clearall")) Piece = C->GetClearAll();
					else if (What == TEXT("close")) Piece = C->GetCloseButton();
					else if (What == TEXT("self") && C->GetRow(true)) Piece = C->GetRow(true)->GetSlot(M - 1);
					else if (What == TEXT("other") && C->GetRow(false)) Piece = C->GetRow(false)->GetSlot(M - 1);
					else if (What == TEXT("box")) Piece = C->GetRow(true);
				}
				const FString Rest = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
				if (Piece)
				{
					const FVector2D At = FVector2D(Piece->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
					Log(FString::Printf(TEXT("(console): where %s: %.0f %.0f"), *Rest, At.X, At.Y));
				}
				else
				{
					Log(FString::Printf(TEXT("(console): where %s: not shown"), *Rest));
				}
			}
			Log(TEXT("(console): ") + Describe());
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

void SPersonalUITrade::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	ForceThumbCss = InArgs._ForceThumbCss;
	Build();
}

TSharedPtr<SPersonalUITrade> SPersonalUITrade::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUITrade")))
	{
		return StaticCastSharedPtr<SPersonalUITrade>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUITrade> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

TSharedPtr<SWidget> SPersonalUITrade::GetText(const FString& Name) const
{
	const TSharedPtr<SWidget>* T = Texts.Find(Name);
	return T ? *T : nullptr;
}

FString SPersonalUITrade::ShapeNow() const
{
	using namespace PersonalUITrade;
	const FRetailTrade V = ReadNow();
	FString Shape = FString::Printf(TEXT("%d|%s|%d%d|"), V.Partner, *V.PartnerName, V.bSelfAccepted ? 1 : 0, V.bOtherAccepted ? 1 : 0);
	for (const int32 G : V.Self) Shape += FString::Printf(TEXT("%d,"), G);
	Shape += TEXT("|");
	for (const int32 G : V.Other) Shape += FString::Printf(TEXT("%d,"), G);
	return Shape;
}

void SPersonalUITrade::Refresh(bool bForce)
{
	const FString Shape = ShapeNow();
	if (bForce || Shape != BuiltShape || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
}

void SPersonalUITrade::OpenMenu(int32 Guid, FVector2D AbsoluteAt)
{
	using namespace PersonalUITrade;
	if (!Anchor || Guid == 0)
	{
		return;
	}
	const TWeakPtr<SPersonalUIPopupAnchor> WeakAnchor = Anchor;
	Anchor->Open(SNew(SPersonalUIMenu).Items(PersonalUIServerRow::ExamineMenu(Guid, [](int32 G) { if (Src().Examine) Src().Examine(G); }))
		.OnClose(FSimpleDelegate::CreateLambda([WeakAnchor]
		{
			if (const TSharedPtr<SPersonalUIPopupAnchor> A = WeakAnchor.Pin())
			{
				A->Close();
			}
		})), AbsoluteAt, true);
}

bool SPersonalUITrade::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const
{
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	if (!GetPaintSpaceGeometry().IsUnderLocation(Absolute))
	{
		return false;
	}
	// Anywhere on the window: offered (as retail's trade window takes a drop anywhere on it).
	Out.Kind = EDropKind::Retail;
	Out.RetailKind = ERetailKind::Trade;
	Out.Point = Absolute;
	Out.bOwnWindow = true;
	return true;
}

void SPersonalUITrade::Build()
{
	using namespace PersonalUITrade;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltShape = ShapeNow();
	const FRetailTrade V = ReadNow();
	const FSource& Source = Src();
	Texts.Reset();
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	const PersonalUITradeData::FTradeAcross A = PersonalUITradeData::Across(Step);
	// A place right of the middle, from its css place in the 960 wide window.
	auto R = [&A, Step](float CssX) { return Css(CssX, Step) + A.Shift; };
	Canvas->SetSizePx(PersonalUITrade::InsidePx(Step));
	const TWeakPtr<SPersonalUITrade> Weak = SharedThis(this);
	const FSlateFontInfo LineFont = PersonalUIFonts::Font(PersonalUIFonts::Body());
	PersonalUIFonts::FSpec NameSpec = PersonalUIFonts::Body();
	NameSpec.bBold = true;
	const FSlateFontInfo NameFont = PersonalUIFonts::Font(NameSpec);
	const int32 LineH = Css(17.f, Step);

	// The line between the sides, from the top to the bottom.
	Canvas->Add(SNew(PersonalUITradeData::SPersonalUITradeDivider), FIntRect(A.Divider, 0, A.Divider + A.DividerW, Css(152.f, Step)));

	auto AddSide = [&](bool bSelf, const FString& Name, int32 Count, int32 LeftPx, int32 RightPx)
	{
		const int32 NameTop = PersonalUITextCenter::TextTopPx(0.f, float(LineH), NameFont, Step);
		TSharedRef<SWidget> NameText = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, NameTop)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)[SNew(STextBlock).Text(FText::FromString(Name)).Font(NameFont).ColorAndOpacity(FSlateColor(NameColor()))];
		Canvas->Add(NameText, FIntRect(LeftPx, Css(2.f, Step), RightPx, Css(2.f, Step) + LineH));
		Texts.Add(bSelf ? TEXT("self name") : TEXT("other name"), NameText);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(LineH), LineFont, Step);
		TSharedRef<SWidget> Total = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, Top)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(TEXT("Total Items: "))).Font(LineFont).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::AsNumber(Count)).Font(LineFont).ColorAndOpacity(FSlateColor(NumberColor()))]
			];
		Canvas->Add(Total, FIntRect(LeftPx, Css(19.f, Step), RightPx, Css(19.f, Step) + LineH));
		Texts.Add(bSelf ? TEXT("self total") : TEXT("other total"), Total);
	};
	// Each side's texts centered between its row's outer edge and the arrows (as before: 14 to 418.5, and 541.5 to the row's right edge).
	AddSide(false, V.PartnerName, V.Other.Num(), A.OtherLeft, R(418.5f));
	AddSide(true, TEXT("You"), V.Self.Num(), R(541.5f), A.SelfLeft + A.RowW);

	// The arrows: the other's (grey, green when accepted) at 420,8; yours (a button) at 484,8, 58 by 28 each.
	SAssignNew(OtherArrow, SPersonalUITradeArrow).bLeft(false).bButton(false).ForceLook(ForceLook)
		.bAccepted_Lambda([] { return ReadNow().bOtherAccepted; });
	Canvas->Add(OtherArrow.ToSharedRef(), FIntRect(R(420.f), Css(8.f, Step), R(478.f), Css(36.f, Step)));
	SAssignNew(SelfArrow, SPersonalUITradeArrow).bLeft(true).bButton(true).ForceLook(ForceLook)
		.bAccepted_Lambda([] { return ReadNow().bSelfAccepted; })
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUITrade::PressTrade(); }));
	Canvas->Add(SelfArrow.ToSharedRef(), FIntRect(R(484.f), Css(8.f, Step), R(542.f), Css(36.f, Step)));
	// Clear All (96 by 32) at 432,42.
	SAssignNew(ClearAll, SPersonalUIButton).Text(FText::FromString(TEXT("Clear All"))).Color(EPersonalUIButtonColor::Red).FixedWidthPx(Css(96.1f, Step))
		.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(EPersonalUIButtonState::Ready) : TOptional<EPersonalUIButtonState>())
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUITrade::PressClearAll(); }));
	Canvas->Add(ClearAll.ToSharedRef(), FIntRect(R(431.9f), Css(42.f, Step), R(528.f), Css(74.f, Step)));
	// Close (24) at 928,8.
	SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).ForceLook(ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUITrade::CloseByPlayer(TEXT("close")); }));
	const int32 B = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
	// Close keeps its distance from the window's right edge (32 css px to its left edge).
	const int32 CloseX = A.Width - Css(32.f, Step);
	Canvas->Add(CloseButton.ToSharedRef(), FIntRect(CloseX, Css(8.f, Step), CloseX + B, Css(8.f, Step) + B));

	// The rows: theirs 462 by 62 at 14,80; yours 466 by 62 at 480.5,80; 10 slots at least each.
	auto MakeRow = [&](const TArray<int32>& Items) -> TSharedRef<SPersonalUIServerRow>
	{
		TArray<FPersonalUIRowSlot> Slots;
		for (const int32 Guid : Items)
		{
			FACEWorldObject Obj;
			if (Source.Object && Source.Object(Guid, Obj))
			{
				Slots.Add(PersonalUIServerRow::SlotFor(Obj));
			}
		}
		SPersonalUIServerRow::FArguments Args;
		// 2026-11-30 (gvbz, audit): the empty slots fill each slot area. Audit fixes 2: 11 whole slots in each, the area exactly that wide.
		Args.FitSlots(PersonalUITrade::SlotsPerSide).Slots(Slots).MinSlots(PersonalUITrade::SlotsPerSide).bBar(true).ForceLook(ForceLook).ForceThumbCss(ForceThumbCss)
			.IsSelected([](int32 Guid)
			{
				UACEClientSubsystem* C = PersonalUIServerWindows::Client();
				return C && C->GetSelectedObject().Guid == Guid;
			})
			.OnClicked(FOnPersonalUIGuid::CreateLambda([](int32 Guid) { PersonalUITrade::ItemClicked(Guid); }))
			.OnRightClicked(FOnPersonalUIGuidPoint::CreateLambda([Weak](int32 Guid, FVector2D At)
			{
				if (const TSharedPtr<SPersonalUITrade> Self = Weak.Pin())
				{
					Self->OpenMenu(Guid, At);
				}
			}));
		return SArgumentNew(Args, SPersonalUIServerRow);
	};
	OtherRow = MakeRow(V.Other);
	Canvas->Add(OtherRow.ToSharedRef(), FIntRect(A.OtherLeft, Css(80.f, Step), A.OtherLeft + A.RowW, Css(80.f, Step) + SPersonalUIServerRow::HeightPx(true, Step)));
	SelfRow = MakeRow(V.Self);
	Canvas->Add(SelfRow.ToSharedRef(), FIntRect(A.SelfLeft, Css(80.f, Step), A.SelfLeft + A.RowW, Css(80.f, Step) + SPersonalUIServerRow::HeightPx(true, Step)));
	SAssignNew(Anchor, SPersonalUIPopupAnchor)[Canvas.ToSharedRef()];
	ChildSlot[Anchor.ToSharedRef()];
	GiveArrowsToFrame();
}

void SPersonalUITrade::GiveArrowsToFrame()
{
	// 2026-11-30 (gvbz, audit): the arrows are outside the move band: no move cursor over them and no move from them (their place and
	// look as built). The frame is there once the window is open; a build after that gives it the new arrows.
	if (const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUITrade::WindowId))
	{
		Frame->SetOwnPieces({OtherArrow, SelfArrow});
	}
}
