// New interface, Hover Descriptions: the card's widget and its pictures (PersonalUIHoverCardWidget.h).
#include "Personal/UI/PersonalUIHoverCardWidget.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameInstance.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"

namespace PersonalUIHoverCardWidgetData
{
	struct FArtState
	{
		TOptional<PersonalUIHoverCardArt::FArt> TestArt;
		TFunction<FString(int32)> TestNames;
		int32 Protection[8] = {0, 0, 0, 0, 0, 0, 0, 0};
		bool bSearched = false;
		int32 Searches = 0;
	};

	FArtState& ArtState()
	{
		static FArtState St;
		return St;
	}

	FLinearColor Linear(FColor Color)
	{
		return FLinearColor(Color);
	}
}

void SPersonalUIHoverCard::Construct(const FArguments& InArgs, const PersonalUIHoverCard::FCard& InCard)
{
	SetVisibility(InArgs._Visibility);
	SetCanTick(false);
	Step = InArgs._Step.Get(PersonalUIScale::Step());
	SetCard(InCard);
}

FSlateFontInfo SPersonalUIHoverCard::FontAt(PersonalUIHoverCard::EFont Font, int32 InStep)
{
	PersonalUIFonts::FSpec Spec;
	Spec.bBold = PersonalUIHoverCard::FontBold(Font);
	Spec.Css = float(PersonalUIHoverCard::FontCss(Font));
	Spec.SpacingEm = 0.f;
	FSlateFontInfo Info = PersonalUIFonts::Font(Spec);
	// The card paints in pixels (scale 1), so the font carries the step.
	Info.Size = Spec.Css * 0.75f * float(InStep) / 100.f;
	return Info;
}

int32 SPersonalUIHoverCard::MeasurePx(const FString& Text, PersonalUIHoverCard::EFont Font, int32 InStep)
{
	if (Text.IsEmpty())
	{
		return 0;
	}
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		// No renderer (a test without one): about half the size a letter.
		return FMath::CeilToInt(Text.Len() * PersonalUIHoverCard::FontCss(Font) * 0.5f * InStep / 100.f);
	}
	return FMath::CeilToInt(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, FontAt(Font, InStep), 1.f).X);
}

PersonalUIHoverCard::FLayout SPersonalUIHoverCard::LayAt(const PersonalUIHoverCard::FCard& InCard, int32 InStep)
{
	// One layout measures a text more than once (its width, then its cut): each text of a font is measured once.
	TMap<FString, int32> Widths[int32(PersonalUIHoverCard::EFont::Count)];
	return PersonalUIHoverCard::Lay(InCard, InStep, [&Widths, InStep](const FString& Text, PersonalUIHoverCard::EFont Font)
	{
		TMap<FString, int32>& Known = Widths[int32(Font)];
		if (const int32* Found = Known.Find(Text))
		{
			return *Found;
		}
		return Known.Add(Text, MeasurePx(Text, Font, InStep));
	});
}

PersonalUIHoverCard::FLayout SPersonalUIHoverCard::LayEnchantmentsAt(const TArray<PersonalUIHoverCard::FEnchantLine>& Lines, int32 InStep)
{
	return PersonalUIHoverCard::LayEnchantments(Lines, InStep, [InStep](const FString& Text, PersonalUIHoverCard::EFont Font) { return MeasurePx(Text, Font, InStep); });
}

int32 SPersonalUIHoverCard::BorderPx(int32 InStep)
{
	return PersonalUISizes::Px(PersonalUISizes::ESize::Outline, InStep);
}

FIntRect SPersonalUIHoverCard::GroundPx(FIntPoint Size, int32 InStep)
{
	// Inside the black outline and the thin line.
	const int32 In = 2 * BorderPx(InStep);
	return FIntRect(In, In, Size.X - In, Size.Y - In);
}

void SPersonalUIHoverCard::SetHeld(bool bInHeld)
{
	if (bHeld == bInHeld)
	{
		return;
	}
	bHeld = bInHeld;
	// Held, the pointer can move onto the card; else it never takes the hover from the slot under it.
	SetVisibility(bHeld ? EVisibility::Visible : EVisibility::HitTestInvisible);
	if (!bHeld)
	{
		SetHot(INDEX_NONE);
		ClearSide();
	}
}

void SPersonalUIHoverCard::SetHot(int32 InHot)
{
	const int32 Next = bHeld && Main.Layout.Hots.IsValidIndex(InHot) ? InHot : INDEX_NONE;
	if (Next == Hot)
	{
		return;
	}
	Hot = Next;
	if (Hot == INDEX_NONE)
	{
		ClearSide();
	}
	if (OnHot)
	{
		OnHot(Hot);
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SPersonalUIHoverCard::PointerAt(FIntPoint Px)
{
	SetHot(bHeld ? Main.Layout.HotAt(Px) : INDEX_NONE);
}

FReply SPersonalUIHoverCard::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bHeld)
	{
		// The card paints in pixels: a local unit is 1 / the scale pixels.
		const FVector2D Local = FVector2D(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())) * MyGeometry.Scale;
		PointerAt(FIntPoint(FMath::FloorToInt(Local.X), FMath::FloorToInt(Local.Y)));
	}
	return FReply::Unhandled();
}

void SPersonalUIHoverCard::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SLeafWidget::OnMouseLeave(MouseEvent);
	SetHot(INDEX_NONE);
}

void SPersonalUIHoverCard::SetSide(const PersonalUIHoverCard::FLayout& InLayout, const PersonalUIHoverCard::FIcon& InIcon, FIntPoint OffsetPx)
{
	Side = FDrawn();
	Side.Layout = InLayout;
	Resolve(Side, InIcon);
	SideOffset = OffsetPx;
	bSide = true;
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SPersonalUIHoverCard::ClearSide()
{
	if (bSide)
	{
		bSide = false;
		Side = FDrawn();
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void SPersonalUIHoverCard::Resolve(FDrawn& Drawn, const PersonalUIHoverCard::FIcon& Icon) const
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCardWidgetData;
	const PersonalUIHoverCardArt::FArt Art = PersonalUIHoverCardArt::Now();
	Drawn.Pictures.Init(nullptr, Drawn.Layout.Ops.Num());
	Drawn.Plates.Reset();
	Drawn.HeadUnder = nullptr;
	for (int32 I = 0; I < Drawn.Layout.Ops.Num(); ++I)
	{
		const FOp& Op = Drawn.Layout.Ops[I];
		switch (Op.Kind)
		{
		case EOp::Plate:
		{
			TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateRoundedBoxBrush>(Linear(Op.Color), float(Op.Radius), Linear(Op.Edge), 1.f);
			Drawn.Plates.Add(Brush);
			Drawn.Pictures[I] = Brush.Get();
			break;
		}
		case EOp::HeadIcon:
			Drawn.Pictures[I] = Icon.Spell != 0 ? (Art.Spell ? Art.Spell(Icon.Spell) : nullptr) : (Art.Item ? Art.Item(Icon, Drawn.HeadUnder) : nullptr);
			break;
		case EOp::SpellIcon:
			Drawn.Pictures[I] = Art.Spell ? Art.Spell(Op.Id) : nullptr;
			break;
		case EOp::ProtectionIcon:
			Drawn.Pictures[I] = Art.Protection ? Art.Protection(Op.Id) : nullptr;
			break;
		default:
			break;
		}
	}
}

void SPersonalUIHoverCard::SetCard(const PersonalUIHoverCard::FCard& InCard)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCardWidgetData;
	const double Start = FPlatformTime::Seconds();
	Card = InCard;
	Main.Layout = LayAt(Card, Step);
	Fonts.Reset();
	for (int32 F = 0; F < int32(EFont::Count); ++F)
	{
		Fonts.Add(FontAt(EFont(F), Step));
	}
	Resolve(Main, Card.Icon);
	// The rows moved: no part is hot until the pointer moves again.
	Hot = INDEX_NONE;
	ClearSide();
	++Builds;
	LastBuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	Invalidate(EInvalidateWidgetReason::Layout | EInvalidateWidgetReason::Paint);
}

FVector2D SPersonalUIHoverCard::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	// Its size in pixels whatever scales it: under a piece's scaler a pixel is 1 / the scale units.
	const float Scale = LayoutScaleMultiplier > KINDA_SMALL_NUMBER ? LayoutScaleMultiplier : 1.f;
	return FVector2D(Main.Layout.Size) / Scale;
}

int32 SPersonalUIHoverCard::PaintDrawn(const FDrawn& Drawn, FIntPoint Offset, int32 Band, const FGeometry& G, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle) const
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCardWidgetData;
	const FIntPoint Size = Drawn.Layout.Size;
	const float OX = float(Offset.X), OY = float(Offset.Y);
	// The standards' thin brown border (the piece the pack windows and the target window use), and inside it the tooltip's ground: the
	// tooltip's box drawn larger than the card, so its own frame falls outside the ground's box and is cut away.
	PersonalUIThinBorder::Paint(OutDrawElements, LayerId, G, FIntRect(Offset, Offset + Size), BorderPx(Step), true);
	const FIntRect Ground = GroundPx(Size, Step);
	const int32 Over = PersonalUISizes::CssPx(8.f, Step);
	OutDrawElements.PushClip(FSlateClippingZone(PersonalUIPaint::Px(G, OX + float(Ground.Min.X), OY + float(Ground.Min.Y), float(Ground.Width()), float(Ground.Height()))));
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, G, TEXT("tooltip"), Offset.X - Over, Offset.Y - Over, Size.X + 2 * Over, Size.Y + 2 * Over);
	OutDrawElements.PopClip();
	const int32 BoxLayer = LayerId + 1, PictureLayer = LayerId + 2, ShadowLayer = LayerId + 3, TextLayer = LayerId + 4;
	const int32 Shadow = FMath::Max(1, PersonalUISizes::CssPx(1.f, Step));
	static const FSlateColorBrush White(FLinearColor::White);
	if (Drawn.Layout.Hots.IsValidIndex(Band))
	{
		// The hovered row's light band, on the ground and under the row's text.
		const FIntRect& R = Drawn.Layout.Hots[Band].Rect;
		FSlateDrawElement::MakeBox(OutDrawElements, BoxLayer, PersonalUIPaint::Px(G, OX + float(R.Min.X), OY + float(R.Min.Y), float(R.Width()), float(R.Height())), &White,
			ESlateDrawEffect::None, FLinearColor(PersonalUIHoverCard::BandColor()));
	}
	for (int32 I = 0; I < Drawn.Layout.Ops.Num(); ++I)
	{
		const FOp& Op = Drawn.Layout.Ops[I];
		const FIntRect& R = Op.Rect;
		const FPaintGeometry At = PersonalUIPaint::Px(G, OX + float(R.Min.X), OY + float(R.Min.Y), float(R.Width()), float(R.Height()));
		const FSlateBrush* Picture = Drawn.Pictures.IsValidIndex(I) ? Drawn.Pictures[I] : nullptr;
		switch (Op.Kind)
		{
		case EOp::Text:
		{
			const FSlateFontInfo& Font = Fonts[int32(Op.Font)];
			FSlateDrawElement::MakeText(OutDrawElements, ShadowLayer, PersonalUIPaint::Px(G, OX + float(R.Min.X + Shadow), OY + float(R.Min.Y + Shadow), float(R.Width()), float(R.Height())),
				Op.Text, Font, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.78f));
			FSlateDrawElement::MakeText(OutDrawElements, TextLayer, At, Op.Text, Font, ESlateDrawEffect::None, Linear(Op.Color));
			break;
		}
		case EOp::Fill:
			FSlateDrawElement::MakeBox(OutDrawElements, BoxLayer, At, &White, ESlateDrawEffect::None, Linear(Op.Color));
			break;
		case EOp::Plate:
			if (Picture)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, BoxLayer, At, Picture, ESlateDrawEffect::None, Picture->GetTint(InWidgetStyle));
			}
			break;
		case EOp::FadeRule:
		{
			// The line at full strength but for 30 css px at each end, where it fades out.
			const FLinearColor Line = Linear(Op.Color);
			const float Wide = float(R.Width()), Fade = FMath::Min(Wide / 2.f, float(PersonalUISizes::CssPx(30.f, Step)));
			TArray<FSlateGradientStop> Stops;
			Stops.Emplace(FVector2D(0.0, 0.0), Line.CopyWithNewOpacity(0.f));
			Stops.Emplace(FVector2D(Fade, 0.0), Line);
			Stops.Emplace(FVector2D(Wide - Fade, 0.0), Line);
			Stops.Emplace(FVector2D(Wide, 0.0), Line.CopyWithNewOpacity(0.f));
			FSlateDrawElement::MakeGradient(OutDrawElements, BoxLayer, At, Stops, Orient_Vertical);
			break;
		}
		case EOp::HeadIcon:
			if (Drawn.HeadUnder)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, BoxLayer, At, Drawn.HeadUnder, ESlateDrawEffect::None, Drawn.HeadUnder->GetTint(InWidgetStyle));
			}
			if (Picture)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, PictureLayer, At, Picture, ESlateDrawEffect::None, Picture->GetTint(InWidgetStyle));
			}
			break;
		case EOp::SpellIcon:
		case EOp::ProtectionIcon:
			if (Picture)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, PictureLayer, At, Picture, ESlateDrawEffect::None, Picture->GetTint(InWidgetStyle));
			}
			break;
		}
	}
	return TextLayer;
}

int32 SPersonalUIHoverCard::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// As a hover tooltip: not drawn while the progress text shows at the pointer.
	if (PersonalUITooltips::IsHoverHidden())
	{
		return LayerId;
	}
	++Paints;
	int32 Top = PaintDrawn(Main, FIntPoint::ZeroValue, Hot, AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle);
	if (bSide)
	{
		// The second window beside the card, over it where the screen's edge pushes it onto the card.
		Top = PaintDrawn(Side, SideOffset, INDEX_NONE, AllottedGeometry, OutDrawElements, Top + 1, InWidgetStyle);
	}
	return Top;
}

namespace PersonalUIHoverCardArt
{
const TCHAR* ProtectionSpellName(int32 Protection)
{
	static const TCHAR* Names[] = {TEXT("Blade Protection Other I"), TEXT("Piercing Protection Other I"), TEXT("Bludgeoning Protection Other I"),
		TEXT("Fire Protection Other I"), TEXT("Cold Protection Other I"), TEXT("Acid Protection Other I"), TEXT("Lightning Protection Other I"), TEXT("Nether Bolt I")};
	return Protection >= 0 && Protection < 8 ? Names[Protection] : TEXT("");
}

int32 ProtectionSpell(int32 Protection)
{
	using namespace PersonalUIHoverCardWidgetData;
	FArtState& St = ArtState();
	if (!St.bSearched)
	{
		// Once: the table read by id until the eight names are found.
		TFunction<FString(int32)> NameOf = St.TestNames;
		if (!NameOf)
		{
			UACEClientSubsystem* Client = PersonalUIServerWindows::Client();
			UACEDatSubsystem* Dat = Client && Client->GetGameInstance() ? Client->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
			if (!Dat)
			{
				return 0;
			}
			NameOf = [Dat](int32 Id)
			{
				FString Name;
				uint32 Icon = 0;
				return Dat->TryGetSpellInfo(uint32(Id), Name, Icon) ? Name : FString();
			};
		}
		St.bSearched = true;
		++St.Searches;
		const double Start = FPlatformTime::Seconds();
		int32 Found = 0, Read = 0;
		for (int32 Id = 1; Id <= 7000 && Found < 8; ++Id)
		{
			++Read;
			const FString Name = NameOf(Id);
			for (int32 P = 0; P < 8 && !Name.IsEmpty(); ++P)
			{
				if (St.Protection[P] == 0 && Name == ProtectionSpellName(P))
				{
					St.Protection[P] = Id;
					++Found;
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: HoverCard protection icons: %d of 8 spells found in %d table rows, %.1f ms (%d %d %d %d %d %d %d %d)"), Found, Read,
			(FPlatformTime::Seconds() - Start) * 1000.0, St.Protection[0], St.Protection[1], St.Protection[2], St.Protection[3], St.Protection[4], St.Protection[5],
			St.Protection[6], St.Protection[7]);
	}
	return Protection >= 0 && Protection < 8 ? St.Protection[Protection] : 0;
}

void SetSpellNamesForTests(TFunction<FString(int32 SpellId)> NameOf)
{
	using namespace PersonalUIHoverCardWidgetData;
	FArtState& St = ArtState();
	St.TestNames = MoveTemp(NameOf);
	St.bSearched = false;
	for (int32& Id : St.Protection)
	{
		Id = 0;
	}
}

int32 NumSearches()
{
	using namespace PersonalUIHoverCardWidgetData;
	return ArtState().Searches;
}

FArt Now()
{
	using namespace PersonalUIHoverCardWidgetData;
	if (ArtState().TestArt.IsSet())
	{
		return *ArtState().TestArt;
	}
	FArt Art;
	Art.Item = [](const PersonalUIHoverCard::FIcon& Icon, const FSlateBrush*& OutUnder) -> const FSlateBrush*
	{
		// As the Backpack draws an item: its underlay for its type, the icon with its overlay and effects.
		const FPersonalUIBackpackArt Backpack = PersonalUIBackpack::ArtNow();
		if (!Backpack.Item)
		{
			return nullptr;
		}
		FPersonalUIBackpackItem Item;
		Item.Guid = 1;
		Item.IconId = Icon.Icon;
		Item.OverlayId = Icon.Overlay;
		Item.UnderlayId = Icon.Underlay;
		Item.Effects = Icon.Effects;
		Item.ItemType = Icon.ItemType;
		const FPersonalUIBackpackIcons Icons = Backpack.Item(Item);
		OutUnder = Icons.Under;
		return Icons.Icon;
	};
	Art.Spell = [](int32 SpellId) { return PersonalUISpells::SpellIcon(SpellId); };
	Art.Protection = [](int32 Protection) { return PersonalUISpells::SpellIcon(ProtectionSpell(Protection)); };
	return Art;
}

void SetForTests(TOptional<FArt> Art)
{
	using namespace PersonalUIHoverCardWidgetData;
	ArtState().TestArt = MoveTemp(Art);
}
}
