// New interface, server windows run 2 (2026-11-30): the barber window (PersonalUIBarber.h).
#include "Personal/UI/PersonalUIBarber.h"
#include "Personal/UI/PersonalUIDatArt.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACECharacterAppearanceComponent.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACEUIResourceResolver.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/DrawElements.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIBarberData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FLinearColor Gold() { return FLinearColor(FColor(0xD9, 0xA8, 0x3A)); }
	FLinearColor GoldDark() { return FLinearColor(FColor(0x7A, 0x55, 0x16)); }
	FLinearColor LabelColor() { return FLinearColor(FColor(0xF0, 0xCC, 0x7A)); }

	/** One white brush for every flat fill (MakeBox draws with its tint, not the brush's color). */
	const FSlateBrush* White()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	/** A white rounded brush of a radius (kept: a brush must outlive the frame's drawing; the color is the tint). */
	const FSlateBrush* Round(float Radius)
	{
		static TMap<int32, TSharedPtr<FSlateRoundedBoxBrush>> Brushes;
		const int32 Key = FMath::Max(1, FMath::RoundToInt(Radius * 4.f));
		TSharedPtr<FSlateRoundedBoxBrush>& B = Brushes.FindOrAdd(Key);
		if (!B)
		{
			B = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, Key / 4.f);
		}
		return B.Get();
	}

	/** The left panel's box and the preview's box (a thin gold line on black). */
	class SPersonalUIBarberBox : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIBarberBox)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			// MakeBox draws with the tint it is given, not the brush's own color: one white brush, the colors as tints.
			const FLinearColor Fill(0.f, 0.f, 0.f, 0.55f);
			const FLinearColor Line(FColor(0x8A, 0x6D, 0x3B));
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), White(), ESlateDrawEffect::None, Fill);
			FSlateDrawElement::MakeBox(Out, Layer + 1, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), 1.f), White(), ESlateDrawEffect::None, Line);
			FSlateDrawElement::MakeBox(Out, Layer + 1, PersonalUIPaint::Px(G, 0.f, float(Size.Y - 1), float(Size.X), 1.f), White(), ESlateDrawEffect::None, Line);
			FSlateDrawElement::MakeBox(Out, Layer + 1, PersonalUIPaint::Px(G, 0.f, 0.f, 1.f, float(Size.Y)), White(), ESlateDrawEffect::None, Line);
			FSlateDrawElement::MakeBox(Out, Layer + 1, PersonalUIPaint::Px(G, float(Size.X - 1), 0.f, 1.f, float(Size.Y)), White(), ESlateDrawEffect::None, Line);
			return Layer + 2;
		}
	};

	// 2026-11-30 (gvbz, audit): the controls are retail's own pictures from the game's art (the barber's DAT layout 0x2100000F, element
	// 0x10000598 BarberField), not drawn from lines. Their ids:
	//   a row's left arrow (0x1000030A)   0x06004C8F, rollover 0x06004C90, not available 0x06004C91      47 by 44
	//   a row's right arrow (0x1000030B)  0x06004C92, rollover 0x06004C93, not available 0x06005F13      47 by 44
	//   rotate clockwise (0x100005A4)     0x06004D51, rollover 0x06004D52, on 0x06005DA7                 60 by 54
	//   rotate counter-clockwise (...A5)  0x06004D53, rollover 0x06004D54, on 0x06005DA8                 60 by 54
	//   the dial's ring (Circle)          0x06004D44                                                     110 by 112
	//   the dial's disk (Disk)            the DAT's map 0x25000010: 0x1000000E (in the chosen color), 0x10000010 (no shade: eyes)
	//   a color spot (ColorSpot1 to 9)    the same map: 0x1000000D (its black in the spot's color), 0x1000000F (no color)   37 by 44
	//   the chosen spot's pointer         0x06004D47 to 0x06004D4F (ColorArrow1 to 9)
	//   the shade's handle                0x06004D50                                                     33 by 21
	namespace BarberArt
	{
		constexpr uint32 LeftArrow[3] = {0x06004C8F, 0x06004C90, 0x06004C91};
		constexpr uint32 RightArrow[3] = {0x06004C92, 0x06004C93, 0x06005F13};
		constexpr uint32 RotateClockwise[3] = {0x06004D51, 0x06004D52, 0x06005DA7};
		constexpr uint32 RotateCounterClockwise[3] = {0x06004D53, 0x06004D54, 0x06005DA8};
		constexpr uint32 Circle = 0x06004D44;
		constexpr uint32 ColorMap = 0x25000010;
		constexpr uint32 DiskKey = 0x1000000E, DiskPlugKey = 0x10000010, SpotKey = 0x1000000D, SpotEmptyKey = 0x1000000F;
		constexpr uint32 ColorArrowFirst = 0x06004D47;
		constexpr uint32 ShadeHandle = 0x06004D50;
		/** Retail's sizes (css px at 100%). */
		constexpr float RowArrowW = 47.f, RowArrowH = 44.f, RotateW = 60.f, RotateH = 54.f;
		/** The color wheel in retail's own pixels (BarberColorWheel, 220 by 220), less the empty 8 at its left and 6 at its top: 200 by 204. */
		constexpr float WheelW = 200.f, WheelH = 204.f, WheelOffX = 8.f, WheelOffY = 6.f;
		struct FBox4 { float X, Y, W, H; };
		constexpr FBox4 Dial = {52.f, 54.f, 110.f, 112.f};
		constexpr FBox4 Spots[9] = {{89, 6, 37, 44}, {141, 18, 37, 44}, {170, 68, 37, 44}, {163, 123, 37, 44}, {119, 165, 37, 44}, {57, 165, 37, 44}, {14, 123, 37, 44},
			{8, 68, 37, 44}, {37, 18, 37, 44}};
		constexpr FBox4 SpotArrows[9] = {{91, 39, 33, 29}, {123, 49, 31, 30}, {145, 81, 34, 34}, {142, 120, 31, 32}, {108, 148, 36, 32}, {70, 149, 35, 32}, {40, 118, 29, 36},
			{36, 78, 30, 35}, {56, 50, 32, 31}};
		/** The shade's track (GradientScroll) and its handle's travel (retail: the handle's top at the shade times 64). */
		constexpr FBox4 Shade = {90.f, 65.f, 33.f, 85.f};
		constexpr float ShadeTravel = 64.f, ShadeHandleH = 21.f;
	}

	/**
	 * One of retail's arrows as a button: its picture ready, under the pointer (and held: retail has no pressed picture), and its third
	 * picture when it is not available (a row that cannot change) or on (a rotate arrow turning the head). A press acts.
	 */
	class SPersonalUIBarberArrow : public SPersonalUIPressable
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIBarberArrow) : _Ready(0), _Hover(0), _Third(0), _bAvailable(true), _bBlank(false) {}
			SLATE_ARGUMENT(uint32, Ready)
			SLATE_ARGUMENT(uint32, Hover)
			/** Not available (bAvailable false) or on (bOn). */
			SLATE_ARGUMENT(uint32, Third)
			SLATE_ARGUMENT(bool, bAvailable)
			/** Draws nothing: a press area (a row's label). */
			SLATE_ARGUMENT(bool, bBlank)
			SLATE_ATTRIBUTE(bool, bOn)
			SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs)
		{
			Ready = InArgs._Ready;
			Hover = InArgs._Hover;
			Third = InArgs._Third;
			bAvailable = InArgs._bAvailable;
			bBlank = InArgs._bBlank;
			bOn = InArgs._bOn;
			ForceLook = InArgs._ForceLook;
			if (bAvailable)
			{
				OnAct = InArgs._OnClicked;
			}
			else
			{
				// Not available: it stays in place and takes no press.
				SetVisibility(EVisibility::HitTestInvisible);
			}
		}
		/** The picture drawn now (0: none). */
		uint32 GetPicture() const
		{
			if (bBlank)
			{
				return 0;
			}
			if (!bAvailable || bOn.Get(false))
			{
				return Third;
			}
			const EPersonalUIPressLook Look = GetLook();
			return Look == EPersonalUIPressLook::Hover || Look == EPersonalUIPressLook::Held ? Hover : Ready;
		}
		bool IsAvailable() const { return bAvailable; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			if (const FSlateBrush* B = PersonalUIDatArt::Brush(GetPicture()))
			{
				const FIntPoint Size = PersonalUIPaint::SizePx(G);
				FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), B);
				return Layer + 1;
			}
			return Layer;
		}
	private:
		uint32 Ready = 0, Hover = 0, Third = 0;
		bool bAvailable = true;
		bool bBlank = false;
		TAttribute<bool> bOn;
	};

	/** The color wheel in retail's pictures: nine spots around the dial (its ring and disk), the chosen spot's pointer, the shade's handle. */
	class SPersonalUIBarberColors : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIBarberColors) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		/** A box of the wheel (retail's pixels) in the widget's local units. */
		static FBox2D LocalBox(const BarberArt::FBox4& B, FVector2D Size)
		{
			const double KX = Size.X / double(BarberArt::WheelW), KY = Size.Y / double(BarberArt::WheelH);
			const FVector2D Min((B.X - BarberArt::WheelOffX) * KX, (B.Y - BarberArt::WheelOffY) * KY);
			return FBox2D(Min, Min + FVector2D(B.W * KX, B.H * KY));
		}
		/** The pictures drawn now (tests): the ring, the disk, the nine spots, the pointer, the handle; 0 where none. */
		static TArray<uint32> PicturesNow()
		{
			using namespace PersonalUIBarber;
			const FEditor& E = Editor();
			const TArray<FColor> Colors = SpotColors(E);
			const int32 Chosen = ChosenSpot(E);
			const bool bPlug = E.ColorField == 1 || !Colors.IsValidIndex(Chosen);
			TArray<uint32> Out = {BarberArt::Circle, E.Model.MappedAsset(BarberArt::ColorMap, bPlug ? BarberArt::DiskPlugKey : BarberArt::DiskKey)};
			for (int32 I = 0; I < 9; ++I)
			{
				Out.Add(E.Model.MappedAsset(BarberArt::ColorMap, Colors.IsValidIndex(I) ? BarberArt::SpotKey : BarberArt::SpotEmptyKey));
			}
			Out.Add(Colors.IsValidIndex(Chosen) && Chosen < 9 ? BarberArt::ColorArrowFirst + uint32(Chosen) : 0u);
			Out.Add(ShadeOf(E) >= 0.0 ? BarberArt::ShadeHandle : 0u);
			return Out;
		}
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			using namespace PersonalUIBarber;
			const FEditor& E = Editor();
			const FVector2D Size = FVector2D(G.GetLocalSize());
			const TArray<FColor> Colors = SpotColors(E);
			const int32 Chosen = ChosenSpot(E);
			auto Draw = [&](int32 L, const FSlateBrush* B, const BarberArt::FBox4& Box, const FLinearColor& Tint = FLinearColor::White)
			{
				if (B)
				{
					const FBox2D R = LocalBox(Box, Size);
					FSlateDrawElement::MakeBox(Out, L, G.ToPaintGeometry(FVector2f(R.GetSize()), FSlateLayoutTransform(FVector2f(R.Min))), B, ESlateDrawEffect::None, Tint);
				}
			};
			// As retail's elements, in their order: the ring, the disk (in the chosen color; its other picture when there is no shade), the
			// spots (a spot's black in its color), the chosen spot's pointer, the shade's handle.
			Draw(Layer, PersonalUIDatArt::Brush(BarberArt::Circle), BarberArt::Dial);
			const bool bPlug = E.ColorField == 1 || !Colors.IsValidIndex(Chosen);
			Draw(Layer + 1, PersonalUIDatArt::Brush(E.Model.MappedAsset(BarberArt::ColorMap, bPlug ? BarberArt::DiskPlugKey : BarberArt::DiskKey)), BarberArt::Dial,
				bPlug ? FLinearColor::White : FLinearColor(Colors[Chosen]));
			for (int32 I = 0; I < 9; ++I)
			{
				const bool bFilled = Colors.IsValidIndex(I);
				Draw(Layer + 2, bFilled ? PersonalUIDatArt::BrushWithBlackAs(E.Model.MappedAsset(BarberArt::ColorMap, BarberArt::SpotKey), Colors[I])
					: PersonalUIDatArt::Brush(E.Model.MappedAsset(BarberArt::ColorMap, BarberArt::SpotEmptyKey)), BarberArt::Spots[I]);
			}
			if (Colors.IsValidIndex(Chosen) && Chosen < 9)
			{
				Draw(Layer + 3, PersonalUIDatArt::Brush(BarberArt::ColorArrowFirst + uint32(Chosen)), BarberArt::SpotArrows[Chosen]);
			}
			const double Shade = ShadeOf(E);
			if (Shade >= 0.0)
			{
				const BarberArt::FBox4 Handle = {BarberArt::Shade.X, BarberArt::Shade.Y + float(Shade) * BarberArt::ShadeTravel, BarberArt::Shade.W, BarberArt::ShadeHandleH};
				Draw(Layer + 4, PersonalUIDatArt::Brush(BarberArt::ShadeHandle), Handle);
			}
			return Layer + 5;
		}
		virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			const FVector2D Size = FVector2D(G.GetLocalSize());
			const FVector2D At = FVector2D(G.AbsoluteToLocal(Event.GetScreenSpacePosition()));
			// The shade's track first (it lies inside the ring of spots), then a spot.
			if (PersonalUIBarber::ShadeOf(PersonalUIBarber::Editor()) >= 0.0 && LocalBox(BarberArt::Shade, Size).IsInside(At))
			{
				bDragging = true;
				SetShadeAt(G, At);
				return FReply::Handled().CaptureMouse(SharedThis(this));
			}
			for (int32 I = 0; I < 9; ++I)
			{
				if (LocalBox(BarberArt::Spots[I], Size).IsInside(At))
				{
					PersonalUIBarber::PickColor(PersonalUIBarber::Editor(), I);
					return FReply::Handled();
				}
			}
			return FReply::Unhandled();
		}
		virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& Event) override
		{
			if (bDragging)
			{
				SetShadeAt(G, FVector2D(G.AbsoluteToLocal(Event.GetScreenSpacePosition())));
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override
		{
			bDragging = false;
			return FReply::Handled().ReleaseMouseCapture();
		}
	private:
		void SetShadeAt(const FGeometry& G, FVector2D At)
		{
			// Retail (UACEUICharGenBinder::MouseMove): the shade is the pointer's place less 10 below the track's top, over 64.
			const FVector2D Size = FVector2D(G.GetLocalSize());
			const FBox2D Track = LocalBox(BarberArt::Shade, Size);
			const double K = Size.Y / double(BarberArt::WheelH);
			PersonalUIBarber::SetShade(PersonalUIBarber::Editor(), FMath::Clamp((At.Y - Track.Min.Y - 10.0 * K) / (double(BarberArt::ShadeTravel) * K), 0.0, 1.0));
		}
		bool bDragging = false;
	};

	/** The head's preview: the capture as the Backpack draws its model; a drag turns it. */
	class SPersonalUIBarberPreview : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIBarberPreview) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			if (const FSlateBrush* B = PersonalUIBarber::PreviewBrush())
			{
				FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 1.f, 1.f, float(Size.X - 2), float(Size.Y - 2)), B,
					ESlateDrawEffect::InvertAlpha | ESlateDrawEffect::PreMultipliedAlpha, FLinearColor::White);
			}
			return Layer + 1;
		}
		virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			LastX = Event.GetScreenSpacePosition().X;
			bDragging = true;
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& Event) override
		{
			if (!bDragging)
			{
				return FReply::Unhandled();
			}
			// Retail: the drag turns the head by the pointer's travel (PreviewYaw += dx).
			const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
			PersonalUIBarber::Editor().Yaw += float(Event.GetScreenSpacePosition().X - LastX) / Scale;
			LastX = Event.GetScreenSpacePosition().X;
			return FReply::Handled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override
		{
			bDragging = false;
			return FReply::Handled().ReleaseMouseCapture();
		}
	private:
		bool bDragging = false;
		double LastX = 0.0;
	};

	/** The preview stage: as retail's (UACEUICharGenBinder::RefreshPreview in barber mode), far from the world. */
	struct FStage
	{
		TStrongObjectPtr<AActor> Preview;
		TStrongObjectPtr<UTextureRenderTarget2D> Target;
		USceneCaptureComponent2D* Capture = nullptr;
		FSlateBrush Brush;
		FVector Camera = FVector(0, -65, 170);
		uint32 AnimationId = 0;
		bool bAnimated = false;
		float Clock = 0.f;
		/** What the model was applied for last, and how often it was applied. */
		PersonalUIBarber::FShown Shown;
		int32 Applies = 0;

		void Release()
		{
			if (Preview.IsValid())
			{
				Preview->Destroy();
			}
			Preview.Reset();
			Target.Reset();
			Capture = nullptr;
			Brush = FSlateBrush();
			Shown = PersonalUIBarber::FShown();
			Applies = 0;
		}
	};
}

namespace PersonalUIBarber
{
using namespace PersonalUIBarberData;

namespace
{
	struct FState
	{
		FEditor Editor;
		FStage Stage;
		bool bOpen = false;
		uint32 Revision = 0;
		bool bClosingOwn = false;
		TOptional<FTestEnv> TestEnv;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: barber %s"), *Text);
	}

	TSharedPtr<FACESession> Session()
	{
		UACEClientSubsystem* C = PersonalUIServerWindows::Client();
		return C ? C->GetSession() : nullptr;
	}

	UACEDatSubsystem* Dat()
	{
		UACEClientSubsystem* C = PersonalUIServerWindows::Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UACEDatSubsystem>() : nullptr;
	}

	/** The session's barber now: the profile, the heritage and gender, its revision. False when it is not open. */
	bool ReadBarber(FACEBarberProfile& Profile, uint32& Heritage, uint32& Gender, uint32& Revision)
	{
		if (S().TestEnv.IsSet())
		{
			return S().TestEnv->Read && S().TestEnv->Read(Profile, Heritage, Gender, Revision);
		}
		const TSharedPtr<FACESession> Sess = Session();
		if (!Sess || Sess->GetState() != EACESessionState::InWorld || !Sess->IsBarberOpen())
		{
			return false;
		}
		Profile = Sess->GetBarberProfile();
		Heritage = Sess->GetPlayerVitals().HeritageGroup;
		Gender = Sess->GetPlayerVitals().Gender;
		Revision = Sess->GetBarberRevision();
		return true;
	}

	bool Finish(const FACEBarberProfile& Profile)
	{
		if (S().TestEnv.IsSet())
		{
			return S().TestEnv->Finish && S().TestEnv->Finish(Profile);
		}
		const TSharedPtr<FACESession> Sess = Session();
		return Sess && Sess->FinishBarber(Profile);
	}

	/** Loads retail's model for the barber (as UACEUICharGenBinder::InitializeBarber). */
	bool Load(FEditor& E, const FACEBarberProfile& Profile, uint32 Heritage, uint32 Gender)
	{
		E = FEditor();
		bool bModel = false;
		if (S().TestEnv.IsSet())
		{
			bModel = S().TestEnv->Load && S().TestEnv->Load(E.Model, E.Strings);
		}
		else if (UACEDatSubsystem* D = Dat(); D && D->GetPortalDat())
		{
			FString Error;
			bModel = E.Model.Load(*D->GetPortalDat(), Error);
			if (bModel)
			{
				E.Model.LoadStrings(D->GetDatDirectory());
				E.Strings.LoadStrings(D->GetDatDirectory(), 0x23000001);
			}
		}
		if (!bModel || !E.Model.RestoreBarber(Profile, Heritage, Gender))
		{
			return false;
		}
		E.Original = Profile;
		E.Initial = E.Model.Selection;
		E.bSuppress = E.bSuppressOriginal = Profile.HasSuppressedEffect(E.Model.Selection.Heritage);
		E.bLoaded = true;
		E.bDirty = true;
		return true;
	}

	void UpdateStage(float DeltaTime)
	{
		FState& St = S();
		FEditor& E = St.Editor;
		FStage& Stage = St.Stage;
		UWorld* World = FPersonalNewInterface::WorldOf(PersonalUIServerWindows::Binder());
		UACEDatSubsystem* D = Dat();
		if (!St.bOpen || !E.bLoaded || !World || !D || St.TestEnv.IsSet())
		{
			if (Stage.Preview.IsValid())
			{
				Stage.Release();
			}
			return;
		}
		if (!Stage.Preview.IsValid())
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(-61000, -61000, -61000), FRotator::ZeroRotator, Params);
			if (!Actor)
			{
				return;
			}
			USceneComponent* Root = NewObject<USceneComponent>(Actor);
			Actor->SetRootComponent(Root);
			Root->RegisterComponent();
			Actor->SetActorLocation(FVector(-61000, -61000, -61000));
			UACECharacterAppearanceComponent* App = NewObject<UACECharacterAppearanceComponent>(Actor);
			App->RegisterComponent();
			UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>();
			Target->ClearColor = FLinearColor(0, 0, 0, 1);
			Target->InitCustomFormat(400, 400, PF_FloatRGBA, true);
			Target->UpdateResourceImmediate(true);
			USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(Actor);
			Capture->SetupAttachment(Root);
			Capture->RegisterComponent();
			Capture->TextureTarget = Target;
			Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
			Capture->bCaptureEveryFrame = false;
			Capture->bCaptureOnMovement = false;
			Capture->ShowFlags.SetAtmosphere(false);
			Capture->ShowFlags.SetFog(false);
			Capture->ShowFlags.SetMotionBlur(false);
			Capture->ShowFlags.SetAntiAliasing(false);
			Capture->ShowFlags.SetEyeAdaptation(false);
			Capture->ShowFlags.SetBloom(false);
			Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
			Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
			Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
			Capture->bAlwaysPersistRenderingState = true;
			Capture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
			Capture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
			Capture->PostProcessSettings.bOverride_ToneCurveAmount = true;
			Capture->PostProcessSettings.ToneCurveAmount = 0.f;
			Capture->PostProcessSettings.bOverride_BlueCorrection = true;
			Capture->PostProcessSettings.BlueCorrection = 0.f;
			Capture->PostProcessSettings.bOverride_ExpandGamut = true;
			Capture->PostProcessSettings.ExpandGamut = 0.f;
			Stage.Preview.Reset(Actor);
			Stage.Target.Reset(Target);
			Stage.Capture = Capture;
			Stage.Brush = FSlateBrush();
			Stage.Brush.SetResourceObject(Target);
			Stage.Brush.DrawAs = ESlateBrushDrawType::Image;
			Stage.Brush.ImageSize = FVector2D(400.0, 400.0);
			Stage.Shown = FShown();
			E.bDirty = true;
		}
		UACECharacterAppearanceComponent* App = Stage.Preview->FindComponentByClass<UACECharacterAppearanceComponent>();
		const bool bAnimate = E.Zoom > 0.f;
		if (App && (E.bDirty || Stage.bAnimated != bAnimate))
		{
			// Fixes before the merge (gvbz, 2026-12-01): the model is applied, and its preview materials are made, only when what it shows
			// changed (FShown). A shade drag marks the edit dirty at every new shade, but the shade picks one of a set's palettes, so most
			// of those moves show the same model; before, each one applied the appearance again and made new materials for every part.
			FACEWorldObject Object;
			const FShown Now = ShownFor(E, bAnimate, &Object);
			if (!(Now == Stage.Shown) || !Stage.Shown.bValid)
			{
				if (Now.bValid)
				{
					const bool bChanged = App->GetAppliedAppearanceHash() != Object.Appearance.GetContentHash() || App->GetSetupId() != Object.SetupId;
					App->ApplyWorldObject(Object, 100, false);
					if (bChanged || Stage.AnimationId != Now.Animation || Stage.bAnimated != bAnimate)
					{
						App->SetPreviewAnimation(Now.Animation, bAnimate);
					}
					Stage.AnimationId = Now.Animation;
					Stage.bAnimated = bAnimate;
				}
				Stage.Capture->ClearShowOnlyComponents();
				TArray<UPrimitiveComponent*> Prims;
				Stage.Preview->GetComponents(Prims);
				for (UPrimitiveComponent* Prim : Prims)
				{
					Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Prim->SetLightingChannels(false, false, true);
					Prim->SetVisibleInSceneCaptureOnly(true);
					for (int32 I = 0; I < Prim->GetNumMaterials(); ++I)
					{
						Prim->SetMaterial(I, D->CreateExaminationMaterial(Prim->GetMaterial(I), Stage.Preview.Get()));
					}
					Stage.Capture->ShowOnlyComponent(Prim);
				}
				Stage.Shown = Now;
				++Stage.Applies;
			}
			E.bDirty = false;
		}
		// Retail's turning (120 degrees a second while an arrow is on) and its camera (barber: close to the head; the wheel zooms out).
		E.Yaw += E.Turning * 120.f * DeltaTime;
		if (App && App->GetMeshRoot())
		{
			App->GetMeshRoot()->SetRelativeRotation(FRotator(0, E.Yaw, 0));
		}
		const uint32 Heritage = E.Model.Selection.Heritage;
		FVector Close = (Heritage == 6 || Heritage >= 12) ? FVector(0, -80, 150) : FVector(0, -65, 170);
		FVector Far(0, -250, 95);
		if (Heritage == 12)
		{
			Far = FVector(0, -380, 115);
		}
		if (Heritage == 13)
		{
			Far = FVector(0, -570, 165);
		}
		Stage.Camera = FMath::Lerp(Close, Far, E.Zoom);
		Stage.Capture->SetRelativeLocation(Stage.Camera / Stage.Preview->GetActorScale3D());
		Stage.Capture->SetRelativeRotation(FRotator(0, 90, 0));
		Stage.Capture->FOVAngle = 45.f;
		Stage.Clock += DeltaTime;
		if (Stage.Clock >= 1.f / 60.f)
		{
			Stage.Clock = 0.f;
			Stage.Capture->CaptureScene();
		}
	}

	TSharedPtr<SPersonalUIBarber> Content()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
		return Frame ? SPersonalUIBarber::FindIn(Frame->GetContent()) : nullptr;
	}

	void OpenWindow()
	{
		if (!PersonalUIWindows::HasLayer() && !S().TestEnv.IsSet())
		{
			return;
		}
		PersonalUIWindows::Open(MakeSpec(), SNew(SPersonalUIBarber));
	}

	void CloseWindow(const TCHAR* Why)
	{
		FState& St = S();
		if (St.bOpen && PersonalUIWindows::IsOpen(WindowId))
		{
			St.bClosingOwn = true;
			PersonalUIWindows::Close(WindowId, Why);
			St.bClosingOwn = false;
		}
		if (St.bOpen)
		{
			PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
		}
		St.bOpen = false;
		St.Stage.Release();
	}
}

// --- Retail's rules ------------------------------------------------------------------------------------------------------

void Spin(FEditor& E, int32 Field, int32 Direction)
{
	// Retail's UACEUICharGenBinder::Spin for the barber's fields.
	const FACECGSex* Sex = E.Model.Sex();
	if (!Sex)
	{
		return;
	}
	E.ColorField = Field;
	auto Step = [Direction](uint32& V, int32 N) { V = N ? uint32((int32(V) + Direction + N) % N) : 0; };
	switch (Field)
	{
	case 0: Step(E.Model.Selection.HairStyle, Sex->Hair.Num()); break;
	case 1: Step(E.Model.Selection.Eyes, Sex->Eyes.Num()); break;
	case 2: Step(E.Model.Selection.Nose, Sex->Nose.Num()); break;
	case 3: Step(E.Model.Selection.Mouth, Sex->Mouth.Num()); break;
	default: break;
	}
	E.bDirty = true;
}

void PickColor(FEditor& E, int32 Index)
{
	// Retail's ColorSpot: hair colors for the hair, eye colors for the eyes.
	const FACECGSex* Sex = E.Model.Sex();
	if (!Sex || Index < 0)
	{
		return;
	}
	if (E.ColorField == 0 && Sex->HairColors.IsValidIndex(Index))
	{
		E.Model.Selection.HairColor = Index;
	}
	if (E.ColorField == 1 && Sex->EyeColors.IsValidIndex(Index))
	{
		E.Model.Selection.EyeColor = Index;
	}
	E.bDirty = true;
}

void SetShade(FEditor& E, double Shade)
{
	// Retail's GradientScroll: the hair's shade for the hair, the skin's for the nose, mouth and skin.
	double* Hue = E.ColorField == 0 ? &E.Model.Selection.HairHue : (E.ColorField >= 2 && E.ColorField <= 4) ? &E.Model.Selection.SkinHue : nullptr;
	const double New = FMath::Clamp(Shade, 0.0, 1.0);
	// Fixes before the merge: a pointer move that leaves the shade where it is (along the track, or past its ends) changes nothing.
	if (Hue && *Hue != New)
	{
		*Hue = New;
		E.bDirty = true;
	}
}

bool PreviewObject(const FEditor& E, FACEWorldObject& Object)
{
	// Retail's BuildBarberPreview: the edit's appearance with the profile's head, textures and palettes.
	if (!E.Model.BuildAppearance(Object, true))
	{
		return false;
	}
	using B = FACEBarberProfile;
	const FACEBarberProfile P = ApplyProfile(E);
	Object.SetupId = P.Values[B::Setup];
	Object.Appearance.PaletteBaseId = P.Values[B::BasePalette];
	if (P.Values[B::Head])
	{
		auto* Head = Object.Appearance.AnimPartChanges.FindByPredicate([](const auto& A) { return A.PartIndex == 16; });
		if (!Head)
		{
			Head = &Object.Appearance.AnimPartChanges.AddDefaulted_GetRef();
		}
		Head->PartIndex = 16;
		Head->PartId = P.Values[B::Head];
	}
	for (int32 Field : {B::HairTexture, B::EyesTexture, B::NoseTexture, B::MouthTexture})
	{
		if (!P.Values[Field] || !P.Values[Field + 1])
		{
			continue;
		}
		auto* T = Object.Appearance.TextureChanges.FindByPredicate([&](const auto& A) { return uint32(A.OldTexture) == P.Values[Field + 1]; });
		if (!T)
		{
			T = &Object.Appearance.TextureChanges.AddDefaulted_GetRef();
			T->PartIndex = 16;
		}
		T->OldTexture = P.Values[Field + 1];
		T->NewTexture = P.Values[Field];
	}
	const int32 Offsets[] = {0, 192, 256}, Counts[] = {192, 64, 64};
	for (int32 I = 0; I < 3; ++I)
	{
		if (P.Values[B::SkinPalette + I])
		{
			Object.Appearance.SubPalettes.RemoveAll([&](const auto& A) { return A.Offset == Offsets[I]; });
			auto& Pal = Object.Appearance.SubPalettes.AddDefaulted_GetRef();
			Pal.SubPaletteId = P.Values[B::SkinPalette + I];
			Pal.Offset = Offsets[I];
			Pal.NumColors = Counts[I];
		}
	}
	return true;
}

FShown ShownFor(const FEditor& E, bool bAnimate, FACEWorldObject* OutObject)
{
	FShown Out;
	FACEWorldObject Object;
	Out.bValid = PreviewObject(E, Object);
	if (Out.bValid)
	{
		const uint32 Heritage = E.Model.Selection.Heritage;
		Out.Appearance = Object.Appearance.GetContentHash();
		Out.Setup = Object.SetupId;
		Out.Animation = E.Model.MappedAsset(0x25000010, Heritage == 12 ? 0x10000011 : Heritage == 13 ? 0x10000013 : bAnimate ? 0x10000006 : 0x10000005);
		Out.bAnimated = bAnimate;
	}
	if (OutObject)
	{
		*OutObject = MoveTemp(Object);
	}
	return Out;
}

int32 StageApplies()
{
	return S().Stage.Applies;
}

double ShadeOf(const FEditor& E)
{
	return E.ColorField == 0 ? E.Model.Selection.HairHue : (E.ColorField >= 2 && E.ColorField <= 4) ? E.Model.Selection.SkinHue : -1.0;
}

bool HasOption(const FEditor& E)
{
	const uint32 H = E.Model.Selection.Heritage;
	return H == 5 || H == 9 || H == 10 || H == 11;
}

FString OptionText(const FEditor& E)
{
	const uint32 H = E.Model.Selection.Heritage;
	const TCHAR* Key = H == 9 ? TEXT("ID_Barber_Empyrean_Earthbound") : H == 11 ? TEXT("ID_Barber_Undead_NoFlame") : TEXT("ID_Barber_Shadow_NoCrown");
	const FString Text = E.Strings.Text(Key);
	return Text.IsEmpty() ? FString(H == 9 ? TEXT("Earthbound") : H == 11 ? TEXT("No Flame") : TEXT("Suppress Crown")) : Text;
}

TArray<FString> RowLabels(const FEditor& E)
{
	TArray<FString> Out = {TEXT("Hair Style"), TEXT("Eyes")};
	const FACECGSex* Sex = E.Model.Sex();
	if (!Sex || Sex->Nose.Num() > 0)
	{
		Out.Add(TEXT("Nose"));
	}
	if (!Sex || Sex->Mouth.Num() > 0)
	{
		Out.Add(TEXT("Mouth"));
	}
	return Out;
}

FACEBarberProfile ApplyProfile(const FEditor& E)
{
	return E.Model.BuildBarberProfile(E.Original, E.Initial, E.bSuppress);
}

FACEBarberProfile CancelProfile(const FEditor& E)
{
	FACECharacterCreation Unchanged = E.Model;
	Unchanged.Selection = E.Initial;
	return Unchanged.BuildBarberProfile(E.Original, E.Initial, E.bSuppressOriginal);
}

TArray<FColor> SpotColors(const FEditor& E)
{
	// Retail's colors for the field shown: hair colors, eye colors, or the skin's one sample (nose, mouth, skin).
	TArray<FColor> Out = E.Model.ColorSamples(E.ColorField);
	Out.SetNum(FMath::Min(Out.Num(), 9));
	return Out;
}

int32 ChosenSpot(const FEditor& E)
{
	return E.ColorField == 0 ? int32(E.Model.Selection.HairColor) : E.ColorField == 1 ? int32(E.Model.Selection.EyeColor) : (E.ColorField >= 2 && E.ColorField <= 4 ? 0 : INDEX_NONE);
}

void SetEnvForTests(const FTestEnv* Env)
{
	S().TestEnv = Env ? TOptional<FTestEnv>(*Env) : TOptional<FTestEnv>();
	S().Revision = 0;
}

int32 TurnOfButton(bool bLeftButton)
{
	return bLeftButton ? 1 : -1;
}

FEditor& Editor()
{
	return S().Editor;
}

const FSlateBrush* PreviewBrush()
{
	return S().Stage.Target.IsValid() ? &S().Stage.Brush : nullptr;
}

void Apply()
{
	FState& St = S();
	if (!St.bOpen || !St.Editor.bLoaded)
	{
		return;
	}
	const bool bSent = Finish(ApplyProfile(St.Editor));
	Log(bSent ? TEXT("Apply: FinishBarber sent") : TEXT("Apply: not sent (the barber is gone)"));
	CloseWindow(TEXT("Apply"));
}

void Cancel(const TCHAR* Source)
{
	FState& St = S();
	if (!St.bOpen)
	{
		return;
	}
	// Gvbz: Cancel tells the server, with the unchanged values (the server clears its barber state and applies the same look).
	const bool bSent = St.Editor.bLoaded && Finish(CancelProfile(St.Editor));
	Log(FString::Printf(TEXT("Cancel (%s): %s"), Source, bSent ? TEXT("FinishBarber with the unchanged values sent") : TEXT("nothing sent")));
	CloseWindow(Source);
}

bool IsOpen()
{
	return S().bOpen;
}

FPersonalUIWindowSpec MakeSpec()
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	Spec.Title = TEXT("Barber");
	Spec.bClose = true;
	Spec.bPin = false;
	Spec.bSnaps = true;
	Spec.Resize = EPersonalUIResize::None;
	Spec.DefaultInsideCss = FVector2D(500.0, 459.0);
	Spec.DefaultPlace = FVector2D(0.5, 0.4);
	Spec.OnClosed = [](const FString& Source)
	{
		if (!S().bClosingOwn)
		{
			// Close and Escape are Cancel.
			S().bClosingOwn = true;
			Cancel(*Source);
			S().bClosingOwn = false;
		}
	};
	return Spec;
}

void Register()
{
}

void Unregister()
{
	Reset();
}

void Reset()
{
	CloseWindow(TEXT("reset"));
	S().Revision = 0;
}

void OnInterfaceSwitched()
{
	if (S().bOpen)
	{
		Cancel(TEXT("the interface switch"));
	}
	else
	{
		// Retail's barber open at the switch: closed the same way (the unchanged values sent), so neither window keeps it.
		FACEBarberProfile Profile;
		uint32 Heritage = 0, Gender = 0, Revision = 0;
		FEditor Temp;
		if (ReadBarber(Profile, Heritage, Gender, Revision) && Load(Temp, Profile, Heritage, Gender))
		{
			Finish(CancelProfile(Temp));
			Log(TEXT("retail's barber closed at the switch: FinishBarber with the unchanged values sent"));
		}
	}
	S().Revision = 0;
}

void Tick(float DeltaTime)
{
	FState& St = S();
	if (!FPersonalNewInterface::IsActive() && !St.TestEnv.IsSet())
	{
		if (St.bOpen)
		{
			Reset();
		}
		return;
	}
	FACEBarberProfile Profile;
	uint32 Heritage = 0, Gender = 0, Revision = 0;
	if (ReadBarber(Profile, Heritage, Gender, Revision))
	{
		if (!St.bOpen || Revision != St.Revision)
		{
			St.Revision = Revision;
			if (!Load(St.Editor, Profile, Heritage, Gender))
			{
				Log(TEXT("the barber's data could not be loaded"));
				return;
			}
			if (!St.bOpen)
			{
				St.bOpen = true;
				OpenWindow();
				PersonalUIServerWindows::OnCursorWindowOpened(WindowId);
				Log(FString::Printf(TEXT("opened (heritage %u, gender %u)"), Heritage, Gender));
			}
		}
	}
	else if (St.bOpen)
	{
		Log(TEXT("closed (the session's barber is gone)"));
		CloseWindow(TEXT("session"));
		return;
	}
	if (!St.bOpen)
	{
		return;
	}
	if (!PersonalUIWindows::IsOpen(WindowId) && PersonalUIWindows::HasLayer())
	{
		OpenWindow();
	}
	UpdateStage(DeltaTime);
	if (const TSharedPtr<SPersonalUIBarber> C = Content())
	{
		C->Refresh();
	}
}

FString Describe()
{
	const FState& St = S();
	if (!St.bOpen)
	{
		return TEXT("barber closed");
	}
	const FACECGSelection& Sel = St.Editor.Model.Selection;
	return FString::Printf(TEXT("barber open: hair %u, eyes %u, nose %u, mouth %u, hair color %u (%.2f), eye color %u, skin %.2f, option %s, field %d, turning %d, zoom %.2f"),
		Sel.HairStyle, Sel.Eyes, Sel.Nose, Sel.Mouth, Sel.HairColor, Sel.HairHue, Sel.EyeColor, Sel.SkinHue, St.Editor.bSuppress ? TEXT("on") : TEXT("off"),
		St.Editor.ColorField, St.Editor.Turning, St.Editor.Zoom);
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.Barber"),
		TEXT("New interface, server windows run 2: the barber window. log; spin <0-3> <-1|1> (hair style, eyes, nose, mouth); field <0-4> "
			"(the colors of: hair, eyes, nose, mouth, skin); color <n>; shade <0-1>; option; turn <-1|1>; zoom <0-1>; apply; cancel; "
			"where <piece name> (a piece's middle, desktop pixels, for a real click)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			FEditor& E = Editor();
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const float A = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
			const float B = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 0.f;
			if (Verb == TEXT("spin")) Spin(E, int32(A), int32(B));
			else if (Verb == TEXT("field")) { E.ColorField = FMath::Clamp(int32(A), 0, 4); E.bDirty = true; }
			else if (Verb == TEXT("color")) PickColor(E, int32(A) - 1);
			else if (Verb == TEXT("shade")) SetShade(E, A);
			else if (Verb == TEXT("option")) { E.bSuppress = !E.bSuppress; E.bDirty = true; }
			else if (Verb == TEXT("turn")) E.Turning = E.Turning == int32(A) ? 0 : int32(A);
			else if (Verb == TEXT("zoom")) E.Zoom = FMath::Clamp(A, 0.f, 1.f);
			else if (Verb == TEXT("apply")) Apply();
			else if (Verb == TEXT("cancel")) Cancel(TEXT("console"));
			else if (Verb == TEXT("where") && Args.Num() > 1)
			{
				const FString Name = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
				const TSharedPtr<SPersonalUIBarber> C = Content();
				const TSharedPtr<SWidget> Piece = C ? C->GetPiece(Name) : nullptr;
				if (Piece)
				{
					const FVector2D At = FVector2D(Piece->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
					Log(FString::Printf(TEXT("(console): where %s: %.0f %.0f"), *Name, At.X, At.Y));
				}
				else
				{
					Log(FString::Printf(TEXT("(console): where %s: not shown"), *Name));
				}
			}
			Log(TEXT("(console): ") + Describe());
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

void SPersonalUIBarber::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	Build();
}

TSharedPtr<SPersonalUIBarber> SPersonalUIBarber::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUIBarber")))
	{
		return StaticCastSharedPtr<SPersonalUIBarber>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUIBarber> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

TSharedPtr<SWidget> SPersonalUIBarber::GetPiece(const FString& Name) const
{
	const TSharedPtr<SWidget>* P = Pieces.Find(Name);
	return P ? *P : nullptr;
}

TArray<FString> SPersonalUIBarber::GetPieceNames() const
{
	return PieceOrder;
}

FString SPersonalUIBarber::ShapeNow() const
{
	using namespace PersonalUIBarber;
	const FEditor& E = Editor();
	return FString::Printf(TEXT("%d|%u|%d|%d"), E.bLoaded ? 1 : 0, E.Model.Selection.Heritage, HasOption(E) ? 1 : 0, RowLabels(E).Num());
}

void SPersonalUIBarber::Refresh(bool bForce)
{
	const FString Shape = ShapeNow();
	if (bForce || Shape != BuiltShape || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
}

FReply SPersonalUIBarber::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Retail: the wheel zooms the head out and in (Zoom 0 to 1, a tenth a notch).
	PersonalUIBarber::FEditor& E = PersonalUIBarber::Editor();
	E.Zoom = FMath::Clamp(E.Zoom - MouseEvent.GetWheelDelta() * 0.1f, 0.f, 1.f);
	return FReply::Handled();
}

void SPersonalUIBarber::Build()
{
	using namespace PersonalUIBarber;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltShape = ShapeNow();
	Pieces.Reset();
	PieceOrder.Reset();
	const FEditor& E = Editor();
	const TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(FIntPoint(Css(500.f, Step), Css(459.f, Step)));
	auto Add = [&](const FString& Name, const TSharedRef<SWidget>& W, const FIntRect& R)
	{
		Canvas->Add(W, R);
		Pieces.Add(Name, W);
		PieceOrder.Add(Name);
	};
	// The left panel's box (208 by 429 at 16,14) and the preview's box (200 by 200 at 263,13).
	Add(TEXT("controls box"), SNew(SPersonalUIBarberBox), FIntRect(Css(16.f, Step), Css(14.f, Step), Css(224.f, Step), Css(443.f, Step)));
	Add(TEXT("preview box"), SNew(SPersonalUIBarberBox), FIntRect(Css(263.f, Step), Css(13.f, Step), Css(463.f, Step), Css(213.f, Step)));
	Add(TEXT("preview"), SNew(SPersonalUIBarberPreview), FIntRect(Css(263.f, Step), Css(13.f, Step), Css(463.f, Step), Css(213.f, Step)));
	// The rows: the label (gold) at 18, 44 apart from 20; retail's arrows (47 by 44) on the middles of the arrows drawn before (120.5 and
	// 170.5), on the row's middle. The skin's row has them too, not available (it cannot change), as retail shows it.
	const FSlateFontInfo LabelFont = PersonalUIFonts::Font({false, 16.f, 21.f, 0.f});
	const TArray<FString> Labels = RowLabels(E);
	const int32 RowH = Css(28.f, Step);
	for (int32 I = 0; I <= Labels.Num(); ++I)
	{
		const bool bSkin = I == Labels.Num();
		const FString Label = bSkin ? FString(TEXT("Skin")) : Labels[I];
		const int32 Field = bSkin ? 4 : (Label == TEXT("Hair Style") ? 0 : Label == TEXT("Eyes") ? 1 : Label == TEXT("Nose") ? 2 : 3);
		const int32 Y = Css(20.f + 44.f * I, Step);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(RowH), LabelFont, Step);
		// A click on the label shows that field's colors (retail: a press on the row; the skin's row has no arrows).
		TSharedRef<SWidget> LabelText = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, Top)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(STextBlock).Text(FText::FromString(Label)).Font(LabelFont)
				.ColorAndOpacity_Lambda([Field] { return FSlateColor(Editor().ColorField == Field ? FLinearColor(FColor(0xFF, 0xF0, 0xA0)) : LabelColor()); })
			];
		Add(FString::Printf(TEXT("label %s"), *Label), LabelText, FIntRect(Css(18.f, Step), Y, Css(103.f, Step), Y + RowH));
		Add(FString::Printf(TEXT("field %s"), *Label), SNew(PersonalUIBarberData::SPersonalUIBarberArrow).bBlank(true).ForceLook(ForceLook)
			.OnClicked(FSimpleDelegate::CreateLambda([Field] { Editor().ColorField = Field; Editor().bDirty = true; })), FIntRect(Css(18.f, Step), Y, Css(103.f, Step), Y + RowH));
		{
			using namespace PersonalUIBarberData;
			const int32 ArrowW = Css(BarberArt::RowArrowW, Step), ArrowH = Css(BarberArt::RowArrowH, Step);
			const int32 ArrowY = Y + (RowH - ArrowH) / 2;
			const int32 LeftX = Css(120.5f - BarberArt::RowArrowW / 2.f, Step), RightX = Css(170.5f - BarberArt::RowArrowW / 2.f, Step);
			Add(FString::Printf(TEXT("%s left"), *Label), SNew(SPersonalUIBarberArrow).Ready(BarberArt::LeftArrow[0]).Hover(BarberArt::LeftArrow[1]).Third(BarberArt::LeftArrow[2])
				.bAvailable(!bSkin).ForceLook(ForceLook)
				.OnClicked(FSimpleDelegate::CreateLambda([Field] { Spin(Editor(), Field, -1); })), FIntRect(LeftX, ArrowY, LeftX + ArrowW, ArrowY + ArrowH));
			Add(FString::Printf(TEXT("%s right"), *Label), SNew(SPersonalUIBarberArrow).Ready(BarberArt::RightArrow[0]).Hover(BarberArt::RightArrow[1]).Third(BarberArt::RightArrow[2])
				.bAvailable(!bSkin).ForceLook(ForceLook)
				.OnClicked(FSimpleDelegate::CreateLambda([Field] { Spin(Editor(), Field, 1); })), FIntRect(RightX, ArrowY, RightX + ArrowW, ArrowY + ArrowH));
		}
	}
	// The colors: retail's wheel (200 by 204 of its own pixels), across the controls box's middle, from 236.
	{
		using namespace PersonalUIBarberData;
		Add(TEXT("colors"), SNew(SPersonalUIBarberColors), FIntRect(Css(20.f, Step), Css(236.f, Step), Css(20.f + BarberArt::WheelW, Step), Css(236.f + BarberArt::WheelH, Step)));
		// The rotate arrows (retail's, 60 by 54) under the preview's two ends, 7 under it: a press turns the head until pressed again
		// (retail). Retail's pictures by their place (its clockwise arrow at the left). Audit fixes 2 (gvbz, 2026-11-30): what the two
		// buttons do is swapped, so each turns the head the way retail's does; pictures and places as they were.
		const int32 TurnW = Css(BarberArt::RotateW, Step), TurnH = Css(BarberArt::RotateH, Step), TurnY = Css(220.f, Step);
		Add(TEXT("turn left"), SNew(SPersonalUIBarberArrow).Ready(BarberArt::RotateClockwise[0]).Hover(BarberArt::RotateClockwise[1]).Third(BarberArt::RotateClockwise[2])
			.ForceLook(ForceLook)
			.bOn_Lambda([] { return Editor().Turning == TurnOfButton(true); })
			.OnClicked(FSimpleDelegate::CreateLambda([] { FEditor& Ed = Editor(); Ed.Turning = Ed.Turning == TurnOfButton(true) ? 0 : TurnOfButton(true); })),
			FIntRect(Css(263.f, Step), TurnY, Css(263.f, Step) + TurnW, TurnY + TurnH));
		Add(TEXT("turn right"), SNew(SPersonalUIBarberArrow).Ready(BarberArt::RotateCounterClockwise[0]).Hover(BarberArt::RotateCounterClockwise[1])
			.Third(BarberArt::RotateCounterClockwise[2]).ForceLook(ForceLook)
			.bOn_Lambda([] { return Editor().Turning == TurnOfButton(false); })
			.OnClicked(FSimpleDelegate::CreateLambda([] { FEditor& Ed = Editor(); Ed.Turning = Ed.Turning == TurnOfButton(false) ? 0 : TurnOfButton(false); })),
			FIntRect(Css(463.f, Step) - TurnW, TurnY, Css(463.f, Step), TurnY + TurnH));
	}
	// The heritage's option (a check box) at 255,284.
	if (HasOption(E))
	{
		Add(TEXT("option"), SNew(SPersonalUICheck).Text(FText::FromString(OptionText(E))).bChecked_Lambda([] { return Editor().bSuppress; }).ForceLook(ForceLook)
			.OnChanged(FOnPersonalUIBool::CreateLambda([](bool bOn) { Editor().bSuppress = bOn; Editor().bDirty = true; })),
			FIntRect(Css(255.f, Step), Css(282.f, Step), Css(470.f, Step), Css(304.f, Step)));
	}
	// Cancel and Apply (96 by 32) at 263,324 and 367,324.
	Add(TEXT("Cancel"), SNew(SPersonalUIButton).Text(FText::FromString(TEXT("Cancel"))).Color(EPersonalUIButtonColor::Red).FixedWidthPx(Css(96.f, Step))
		.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(EPersonalUIButtonState::Ready) : TOptional<EPersonalUIButtonState>())
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIBarber::Cancel(TEXT("Cancel")); })), FIntRect(Css(263.f, Step), Css(324.f, Step), Css(359.f, Step), Css(356.f, Step)));
	Add(TEXT("Apply"), SNew(SPersonalUIButton).Text(FText::FromString(TEXT("Apply"))).Color(EPersonalUIButtonColor::Red).FixedWidthPx(Css(96.f, Step))
		.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(EPersonalUIButtonState::Ready) : TOptional<EPersonalUIButtonState>())
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIBarber::Apply(); })), FIntRect(Css(367.f, Step), Css(324.f, Step), Css(463.f, Step), Css(356.f, Step)));
	ChildSlot[Canvas];
}
