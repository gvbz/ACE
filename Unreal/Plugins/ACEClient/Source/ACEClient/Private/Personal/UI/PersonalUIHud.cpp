// New interface, stage F (2026-11-29): the pieces on screen during play. The rules and the hub; the widgets are in
// PersonalUIHudWidgets.cpp, the friend-line helpers in PersonalUIHudRetail.cpp.
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "ACEClientSubsystem.h"
#include "UI/ACEUIElementManager.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "ACEDatSubsystem.h"
#include "ACELinkQuality.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "ACECharacterAppearanceComponent.h"
#include "ACEWorldEntityActor.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUIRemoteArrow.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIHudWidgets.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace PersonalUIHudData
{
	struct FCharacterState
	{
		TMap<FString, FPersonalUIWindowSaved> Windows;
		/** After-merge build 2: the vitals' form (UIHud.json "VitalsForm"; unset in a file from before). */
		TOptional<PersonalUIHud::EVitalsForm> Form;
		/** Own chat windows, build 2: the open chat windows and minimized ("ChatWindows", "ChatMinimized"; unset until first changed). */
		TOptional<PersonalUIHud::FChatState> Chat;
		/** Map build 2: the own destination and the Compass's show state ("Map"; unset until first changed). */
		TOptional<PersonalUIHud::FMapState> Map;
		/** Automation build 4: the named sections (PersonalUIHud::CharacterSections), each kept whole. */
		TMap<FString, TSharedPtr<FJsonObject>> Sections;
	};

	struct FHudState
	{
		/** The places file's text as last written, and how often it was written (tests). */
		FString Written;
		FString WrittenPath;
		int32 Writes = 0;
		// Tests' stand-ins (unset: the client's).
		TOptional<PersonalUIHud::FVitals> TestVitals;
		TOptional<bool> TestNumbers;
		TOptional<PersonalUIHud::FIndicators> TestIndicators;
		TOptional<TArray<FACEActiveEnchantment>> TestEnchantments;
		TFunction<bool(int32, FString&, FString&)> TestSpellText;
		TOptional<bool> TestTimes;
		TOptional<FACELinkStatus> TestLink;
		TOptional<bool> TestHoverOn;
		FString TestSavePath;
		TOptional<FString> TestCharacter;
		TArray<FString> Clicks;
		TWeakObjectPtr<UACEUIGameplayBinder> TestBinder;
		TFunction<void(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> TestAsk;

		// Places per character.
		bool bLoaded = false;
		TMap<FString, FCharacterState> Characters;
		FString Current;
		/** Goes up when Current changes or the file is to be read again (the chat windows read their state again). */
		int32 ChatSerial = 0;
		/** The pieces whose first place (the retail piece's) is still to be set for the current character. */
		TSet<FString> FirstPlacePending;

		// The layers.
		TWeakPtr<SConstraintCanvas> WindowLayer;
		TWeakPtr<SConstraintCanvas> ModalLayer;
		TSharedPtr<SWidget> NoticesWidget;
		TSharedPtr<SWidget> HoverWidget;
		bool bPiecesOpen = false;
		/** The vitals' form the window was built in. */
		PersonalUIHud::EVitalsForm FormShown = PersonalUIHud::EVitalsForm::HorizontalStacked;
		/** The form while no character is known (it is not saved). */
		TOptional<PersonalUIHud::EVitalsForm> NoCharacterForm;

		// Effects and link status.
		PersonalUIHud::EEffects Effects = PersonalUIHud::EEffects::None;
		int32 Selected = 0;
		bool bLinkOpen = false;
		double NextPing = 0.0;
		int32 Pings = 0;

		// Notices and the hover name.
		PersonalUIHud::FNotices Notices;
		FString HoverName;
		FVector2D HoverCursor = FVector2D::ZeroVector;
		uint64 HoverFrame = 0;

		// Registrations.
		TArray<int32> ReplacedIds;
		TArray<int32> TakeoverIds;
		bool bSavedHook = false;
		/** Stage F: the first place could not be set yet (no desk geometry); tried again each frame. */
		double LastDescribe = 0.0;
	};

	FHudState& Hud()
	{
		static FHudState S;
		return S;
	}

	int32 HudCss(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	const TCHAR* EffectsPage(PersonalUIHud::EEffects List)
	{
		return List == PersonalUIHud::EEffects::Harmful ? TEXT("NegativeEffectsPanel_Field") : TEXT("PositiveEffectsPanel_Field");
	}

	void SaveFile();
	void LoadFile();
	void SyncCharacter();
	/** After-merge build 2: the form of a character with none saved, from the old option Vertical Vitals Bars. */
	PersonalUIHud::EVitalsForm StartForm();
	void OpenPieces();
	void ClosePieces();
	FPersonalUIWindowSpec VitalsSpec(PersonalUIHud::EVitalsForm Form);
	FPersonalUIWindowSpec StatusSpec();
	FPersonalUIWindowSpec EffectsSpec(PersonalUIHud::EEffects List);
	FPersonalUIWindowSpec LinkSpec();
}

namespace PersonalUIHud
{
const TCHAR* const VitalsId = TEXT("HudVitals");
const TCHAR* const StatusId = TEXT("HudStatus");
const TCHAR* const EffectsId = TEXT("HudEffects");
const TCHAR* const LinkId = TEXT("HudLinkStatus");

TConstArrayView<const TCHAR*> WindowIds()
{
	// Run 2: the combat bar and the jump meter (PersonalUIHudCombat.h) keep their places per character with the others.
	static const TCHAR* Ids[] = {VitalsId, StatusId, EffectsId, LinkId, PersonalUIHudCombat::CombatId, PersonalUIHudCombat::JumpId,
		PersonalUIShortcutBars::MainId, PersonalUIShortcutBars::AuxId, PersonalUICompass::WindowId, PersonalUIRemoteArrow::WindowId};
	return Ids;
}

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Hud %s"), *Text);
}

UACEClientSubsystem* Client()
{
	return PersonalUITargetBar::Client();
}

UACEUIGameplayBinder* Binder()
{
	if (UACEUIGameplayBinder* Test = PersonalUIHudData::Hud().TestBinder.Get())
	{
		return Test;
	}
	return PersonalUITargetToolbar::Binder();
}

void SetBinderForTests(UACEUIGameplayBinder* InBinder)
{
	PersonalUIHudData::Hud().TestBinder = InBinder;
}

void SetAskForTests(TFunction<void(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask)
{
	PersonalUIHudData::Hud().TestAsk = MoveTemp(Ask);
}

// --- Vitals ----------------------------------------------------------------------------------------------------------------------

float FVital::Share() const
{
	return Max > 0 ? FMath::Clamp(float(Current) / float(Max), 0.f, 1.f) : 0.f;
}

FString FVital::Numbers() const
{
	return FString::Printf(TEXT("%d/%d"), Current, Max);
}

FString FVital::Percent() const
{
	// Rounded (the reference reads 607/843 as 72% and 349/776 as 45%); 100% only when full, 0% only when empty.
	if (Max <= 0 || Current <= 0)
	{
		return TEXT("0%");
	}
	const int32 Percent = Current >= Max ? 100 : FMath::Clamp(FMath::RoundToInt(float(Current) * 100.f / float(Max)), 1, 99);
	return FString::Printf(TEXT("%d%%"), Percent);
}

FVitals VitalsFrom(const FACEPlayerVitals& V)
{
	FVitals Out;
	Out.bValid = V.bValid;
	Out.Health = {V.Health, V.MaxHealth};
	Out.Stamina = {V.Stamina, V.MaxStamina};
	Out.Mana = {V.Mana, V.MaxMana};
	return Out;
}

FVitals Vitals()
{
	using namespace PersonalUIHudData;
	if (Hud().TestVitals)
	{
		return *Hud().TestVitals;
	}
	const UACEClientSubsystem* C = Client();
	return C ? VitalsFrom(C->GetPlayerVitals()) : FVitals();
}

void SetVitalsForTests(TOptional<FVitals> InVitals)
{
	PersonalUIHudData::Hud().TestVitals = MoveTemp(InVitals);
}

float ClampLength(float LengthCss)
{
	return FMath::Clamp(LengthCss, MinLengthCss, MaxLengthCss);
}

int32 ClampVial(int32 VialCss)
{
	// The nearest odd height from 13 to 25 (an even one goes up).
	const int32 V = FMath::Clamp(VialCss, MinVialCss, MaxVialCss);
	return MinVialCss + 2 * ((V - MinVialCss + 1) / 2);
}

bool IsVerticalForm(EVitalsForm Form)
{
	return Form == EVitalsForm::VerticalStacked || Form == EVitalsForm::VerticalColumn;
}

bool IsStackedForm(EVitalsForm Form)
{
	return Form == EVitalsForm::HorizontalStacked || Form == EVitalsForm::VerticalStacked;
}

EVitalsForm FormOf(bool bVertical, bool bStacked)
{
	return bVertical ? (bStacked ? EVitalsForm::VerticalStacked : EVitalsForm::VerticalColumn) : (bStacked ? EVitalsForm::HorizontalStacked : EVitalsForm::HorizontalRow);
}

const TCHAR* FormName(EVitalsForm Form)
{
	switch (Form)
	{
	case EVitalsForm::HorizontalRow: return TEXT("horizontal row");
	case EVitalsForm::VerticalStacked: return TEXT("vertical stacked");
	case EVitalsForm::VerticalColumn: return TEXT("vertical column");
	default: return TEXT("horizontal stacked");
	}
}

bool FormFromName(const FString& Name, EVitalsForm& Out)
{
	for (const EVitalsForm F : {EVitalsForm::HorizontalStacked, EVitalsForm::HorizontalRow, EVitalsForm::VerticalStacked, EVitalsForm::VerticalColumn})
	{
		if (Name == FormName(F))
		{
			Out = F;
			return true;
		}
	}
	return false;
}

float ThickCss(int32 VialCss, bool bStacked)
{
	return (bStacked ? 3.f : 1.f) * float(ClampVial(VialCss)) + 2.f * VialTopCss;
}

int32 VialForThickCss(float Thick, bool bStacked)
{
	int32 Best = DefaultVialCss;
	float BestD = TNumericLimits<float>::Max();
	for (int32 V = MinVialCss; V <= MaxVialCss; V += 2)
	{
		const float D = FMath::Abs(ThickCss(V, bStacked) - Thick);
		if (D < BestD)
		{
			BestD = D;
			Best = V;
		}
	}
	return Best;
}

float TextCssFor(int32 VialCss)
{
	return 10.f + float(ClampVial(VialCss) - MinVialCss) / 2.f;
}

FName VialPiece(int32 Index, int32 VialCss)
{
	static const TCHAR* Kinds[3] = {TEXT("health"), TEXT("stamina"), TEXT("mana")};
	return FName(*FString::Printf(TEXT("vital_%s_full_%d"), Kinds[FMath::Clamp(Index, 0, 2)], ClampVial(VialCss)));
}

int32 VialForThickPx(int32 ThickPx, int32 Step, bool bStacked)
{
	for (int32 V = MinVialCss; V <= MaxVialCss; V += 2)
	{
		if (PersonalUISizes::CssPx(ThickCss(V, bStacked), Step) == ThickPx)
		{
			return V;
		}
	}
	return VialForThickCss(float(ThickPx) * 100.f / float(FMath::Max(1, Step)), bStacked);
}

FVector2D VitalsInsideCss(float LengthCss, int32 VialCss, EVitalsForm Form)
{
	const float L = ClampLength(LengthCss);
	const float T = ThickCss(VialCss, IsStackedForm(Form));
	return IsVerticalForm(Form) ? FVector2D(T, L) : FVector2D(L, T);
}

FVector2D VitalsInsideCss(float LengthCss, int32 VialCss, bool bVertical)
{
	return VitalsInsideCss(LengthCss, VialCss, FormOf(bVertical, true));
}

int32 SnapThickPx(int32 WantedPx, int32 Step, bool bStacked)
{
	// The heights' insides at the step, in pixels as the desk rounds css px; the nearest one (a tie: the smaller).
	int32 Best = PersonalUISizes::CssPx(ThickCss(DefaultVialCss, bStacked), Step);
	int32 BestD = MAX_int32;
	for (int32 V = MinVialCss; V <= MaxVialCss; V += 2)
	{
		const int32 Px = PersonalUISizes::CssPx(ThickCss(V, bStacked), Step);
		const int32 D = FMath::Abs(Px - WantedPx);
		if (D < BestD)
		{
			BestD = D;
			Best = Px;
		}
	}
	return Best;
}

FVialSpans VialSpans(int32 LengthPx, int32 TextureW, int32 EndPx)
{
	FVialSpans Out;
	const int32 L = FMath::Clamp(LengthPx, 0, TextureW);
	const int32 E = FMath::Clamp(EndPx, 0, L);
	Out.LeftSrc = 0;
	Out.LeftW = L - E;
	Out.EndSrc = TextureW - E;
	Out.EndW = E;
	return Out;
}

FIntRect VialRepeatPx(int32 TextureW, int32 Step)
{
	const int32 Period = FMath::Max(1, PersonalUISizes::CssPx(VialPeriodCss, Step));
	const int32 From = PersonalUISizes::CssPx(VialRepeatFromCss, Step);
	const int32 Last = TextureW - PersonalUISizes::CssPx(VialRepeatEndGapCss, Step);
	const int32 Periods = FMath::Max(1, (Last - From) / Period);
	return FIntRect(From, Period, From + Periods * Period, Period);
}

TArray<FVialPart> VialParts(int32 LengthPx, int32 TextureW, int32 EndPx, int32 Step)
{
	TArray<FVialPart> Out;
	if (LengthPx <= TextureW)
	{
		const FVialSpans S = VialSpans(LengthPx, TextureW, EndPx);
		Out.Add({0, S.LeftSrc, S.LeftW});
		Out.Add({S.LeftW, S.EndSrc, S.EndW});
		return Out;
	}
	const FIntRect Repeat = VialRepeatPx(TextureW, Step);
	const int32 From = Repeat.Min.X, To = Repeat.Max.X;
	const int32 E = FMath::Clamp(EndPx, 0, TextureW);
	const int32 Body = LengthPx - E;
	Out.Add({0, 0, To});
	for (int32 Dst = To; Dst < Body;)
	{
		const int32 W = FMath::Min(To - From, Body - Dst);
		Out.Add({Dst, From, W});
		Dst += W;
	}
	Out.Add({Body, TextureW - E, E});
	return Out;
}

int32 FillPx(int32 LengthPx, float Share)
{
	if (Share <= 0.f)
	{
		return 0;
	}
	if (Share >= 1.f)
	{
		return LengthPx;
	}
	return FMath::Clamp(FMath::RoundToInt(float(LengthPx) * Share), 1, FMath::Max(1, LengthPx - 1));
}

namespace
{
	/**
	 * The form the vitals' sizes are read in: the open window's form (its inside on the desk), else the character's (its saved inside is
	 * kept in the character's form: SetVitalsForm and SyncCharacter turn it). A size set is always saved in the character's form, the one
	 * the window opens in next.
	 */
	EVitalsForm SizeForm()
	{
		return PersonalUIWindows::Desk().IsOpen(VitalsId) ? PersonalUIHudData::Hud().FormShown : VitalsForm();
	}
}

EVitalsForm VitalsForm()
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	if (!S.Current.IsEmpty())
	{
		if (const FCharacterState* State = S.Characters.Find(S.Current); State && State->Form.IsSet())
		{
			return State->Form.GetValue();
		}
	}
	else if (S.NoCharacterForm.IsSet())
	{
		return S.NoCharacterForm.GetValue();
	}
	return StartForm();
}

void SetVitalsForm(EVitalsForm Form, const TCHAR* Source)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	SyncCharacter();
	// The same length and height in the new form, read in the form they are in now; the same place (kept as a share of the room left on
	// the screen, so a form that would reach past an edge is moved in, as on a screen change).
	const float Length = VitalsLengthCss();
	const int32 Vial = VitalsVialCss();
	if (S.Current.IsEmpty())
	{
		S.NoCharacterForm = Form;
	}
	else
	{
		S.Characters.FindOrAdd(S.Current).Form = Form;
	}
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIWindowSaved Saved = D.FindSaved(VitalsId) ? *D.FindSaved(VitalsId) : FPersonalUIWindowSaved();
	Saved.InsideCss = VitalsInsideCss(Length, Vial, Form);
	Saved.bHasSize = true;
	D.SetSaved(VitalsId, &Saved);
	Log(FString::Printf(TEXT("vitals form: %s (%s; length %.0f, vials %d)"), FormName(Form), Source, Length, Vial));
	// The window switches at once (its new size is already on the desk); a closed one opens in the new form (Tick).
	if (PersonalUIWindows::IsOpen(VitalsId))
	{
		OpenPieces();
	}
	PersonalUIWindows::Save();
	SaveFile();
}

bool IsVertical()
{
	return IsVerticalForm(VitalsForm());
}

bool IsStacked()
{
	return IsStackedForm(VitalsForm());
}

void SetVertical(bool bVertical)
{
	SetVitalsForm(FormOf(bVertical, IsStacked()), TEXT("console"));
}

float VitalsLengthCss()
{
	const FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const bool bVertical = IsVerticalForm(SizeForm());
	if (D.IsOpen(VitalsId))
	{
		const FIntPoint Inside = D.InsidePx(VitalsId);
		return ClampLength(float(bVertical ? Inside.Y : Inside.X) * 100.f / float(D.GetStep()));
	}
	if (const FPersonalUIWindowSaved* S = D.FindSaved(VitalsId); S && S->bHasSize)
	{
		return ClampLength(float(bVertical ? S->InsideCss.Y : S->InsideCss.X));
	}
	return DefaultLengthCss;
}

int32 VitalsVialCss()
{
	const FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const EVitalsForm Form = SizeForm();
	const bool bVertical = IsVerticalForm(Form);
	if (D.IsOpen(VitalsId))
	{
		// The inside across in pixels is one of the heights' (the desk snaps it): the height whose pixels it is.
		const FIntPoint Inside = D.InsidePx(VitalsId);
		return VialForThickPx(bVertical ? Inside.X : Inside.Y, D.GetStep(), IsStackedForm(Form));
	}
	if (const FPersonalUIWindowSaved* S = D.FindSaved(VitalsId); S && S->bHasSize)
	{
		return VialForThickCss(float(bVertical ? S->InsideCss.X : S->InsideCss.Y), IsStackedForm(Form));
	}
	return DefaultVialCss;
}

void SetVitalsSize(float LengthCss, int32 VialCss)
{
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIWindowSaved S = D.FindSaved(VitalsId) ? *D.FindSaved(VitalsId) : FPersonalUIWindowSaved();
	S.InsideCss = VitalsInsideCss(LengthCss, VialCss, VitalsForm());
	S.bHasSize = true;
	D.SetSaved(VitalsId, &S);
	PersonalUIWindows::Save();
	Log(FString::Printf(TEXT("vitals %.0f long, vials %d high (text %.0f px)"), ClampLength(LengthCss), ClampVial(VialCss), TextCssFor(VialCss)));
}

void SetVitalsLengthCss(float LengthCss)
{
	SetVitalsSize(LengthCss, VitalsVialCss());
}

FPersonalUIWindowSaved UpgradeVitalsSaved(const FPersonalUIWindowSaved& Saved, int32 FileVersion)
{
	FPersonalUIWindowSaved Out = Saved;
	if (FileVersion < 2 && Saved.bHasSize)
	{
		// One height (13: 42 across) before: the length is the longer side; it is kept, the height becomes the default.
		const bool bVertical = Saved.InsideCss.Y > Saved.InsideCss.X;
		Out.InsideCss = VitalsInsideCss(float(bVertical ? Saved.InsideCss.Y : Saved.InsideCss.X), DefaultVialCss, bVertical);
	}
	return Out;
}

bool ShowNumbers()
{
	using namespace PersonalUIHudData;
	if (Hud().TestNumbers)
	{
		return *Hud().TestNumbers;
	}
	return FPersonalNewInterface::ShowVitalNumbers(Binder());
}

void ClickVitals(const TCHAR* Source)
{
	using namespace PersonalUIHudData;
	if (Hud().TestNumbers)
	{
		Hud().TestNumbers = !*Hud().TestNumbers;
	}
	else if (UACEUIGameplayBinder* B = Binder())
	{
		// Retail's own click on its health meter: it toggles the numbers and saves the setting ([ACEClient] ShowVitalNumbers).
		FPersonalNewInterface::ClickRetailElement(B, TEXT("HealthMeter"));
	}
	Hud().Clicks.Insert(TEXT("retail HealthMeter"), 0);
	Log(FString::Printf(TEXT("vitals clicked (%s): numbers %s"), Source, ShowNumbers() ? TEXT("shown") : TEXT("hidden")));
}

void SetShowNumbersForTests(TOptional<bool> bShow)
{
	PersonalUIHudData::Hud().TestNumbers = bShow;
}

// --- Status bar -------------------------------------------------------------------------------------------------------------------

const TCHAR* IndicatorLabel(EIndicator Indicator)
{
	static const TCHAR* Labels[NumIndicators] = {TEXT("Link Status"), TEXT("Beneficial Spells in Effect"), TEXT("Harmful Spells in Effect"), TEXT("Vitae"),
		TEXT("Character Information"), TEXT("Chess"), TEXT("Log Off")};
	return Indicator < EIndicator::Count ? Labels[int32(Indicator)] : TEXT("");
}

const TCHAR* IndicatorSymbol(EIndicator Indicator)
{
	static const TCHAR* Symbols[NumIndicators] = {TEXT("link"), TEXT("beneficial"), TEXT("harmful"), TEXT("vitae"), TEXT("burden"), TEXT("chess"), TEXT("logoff")};
	return Indicator < EIndicator::Count ? Symbols[int32(Indicator)] : TEXT("");
}

const TCHAR* IndicatorRetailName(EIndicator Indicator)
{
	static const TCHAR* Names[NumIndicators] = {TEXT("LinkStatusIndicator"), TEXT("PositiveEffectsIndicator"), TEXT("NegativeEffectsIndicator"),
		TEXT("VitaeIndicator"), TEXT("BurdenIndicator"), TEXT("MiniGameIndicator"), TEXT("LogoffButton")};
	return Indicator < EIndicator::Count ? Names[int32(Indicator)] : TEXT("");
}

EBand LinkBand(const FACELinkStatus& Status)
{
	switch (ACELinkQuality::Evaluate(Status))
	{
	case ACELinkQuality::EQuality::Poor: return EBand::Red;
	case ACELinkQuality::EQuality::Fair: return EBand::Yellow;
	default: return EBand::Green;
	}
}

EBand BurdenBand(float Ratio)
{
	return Ratio >= 2.f ? EBand::Red : Ratio >= 1.f ? EBand::Yellow : EBand::Green;
}

float BurdenRatio(int32 Burden, int32 BuffedStrength, int32 CapacityAugs)
{
	// Retail (ACEUIGameplayBinder_Status.cpp ComputeBurdenRatio).
	const int32 Strength = FMath::Max(1, BuffedStrength);
	const int32 Bonus = FMath::Clamp(30 * FMath::Clamp(CapacityAugs, 0, 5), 0, 150);
	const int32 Capacity = FMath::Max(1, 150 * Strength + Strength * Bonus);
	return float(FMath::Max(0, Burden)) / float(Capacity);
}

bool IsListed(const FACEActiveEnchantment& E)
{
	return !E.bVitae && E.SpellId != 666 && !E.bCooldown && E.SpellId < 0x8000;
}

FIndicators IndicatorsFrom(const TArray<FACEActiveEnchantment>& Enchantments, const FACELinkStatus& Link, bool bHasVitae, float VitaeMul,
	float BurdenRatioValue, bool bChess)
{
	FIndicators Out;
	Out.Link = LinkBand(Link);
	for (const FACEActiveEnchantment& E : Enchantments)
	{
		if (!IsListed(E))
		{
			continue;
		}
		(E.bBeneficial ? Out.bBeneficial : Out.bHarmful) = true;
	}
	Out.bVitae = bHasVitae && VitaeMul < 0.999f;
	Out.Burden = BurdenBand(BurdenRatioValue);
	Out.bChess = bChess;
	return Out;
}

FIndicators Indicators()
{
	using namespace PersonalUIHudData;
	if (Hud().TestIndicators)
	{
		return *Hud().TestIndicators;
	}
	UACEClientSubsystem* C = Client();
	if (!C)
	{
		return FIndicators();
	}
	// Once a frame (the seven buttons each ask when they paint).
	static uint64 Frame = MAX_uint64;
	static FIndicators Last;
	if (Frame == GFrameCounter)
	{
		return Last;
	}
	Frame = GFrameCounter;
	float VitaeMul = 1.f;
	const bool bVitae = C->TryGetVitaeMultiplier(VitaeMul);
	// The burden as retail counts it: the encumbrance the server sent (else the player object's), against the capacity.
	const FACEPlayerVitals V = C->GetPlayerVitals();
	int32 Burden = 0;
	if (!C->TryGetPlayerEncumbrance(Burden))
	{
		FACEWorldObject Self;
		C->GetWorldObject(C->GetPlayerGuid(), Self);
		Burden = Self.Burden;
	}
	const float Ratio = BurdenRatio(Burden, V.bValid ? V.GetBuffedStrength() : 100, V.bValid ? V.CarryingCapacityAugs : 0);
	Last = IndicatorsFrom(C->GetActiveEnchantments(), C->GetLinkStatus(), bVitae, VitaeMul, Ratio, FPersonalNewInterface::IsChessActive(Binder()));
	return Last;
}

void SetIndicatorsForTests(TOptional<FIndicators> InIndicators)
{
	PersonalUIHudData::Hud().TestIndicators = MoveTemp(InIndicators);
}

FName SymbolPiece(EIndicator Indicator, const FIndicators& S)
{
	const TCHAR* State = TEXT("off");
	auto Band = [](EBand B) { return B == EBand::Red ? TEXT("red") : B == EBand::Yellow ? TEXT("yellow") : TEXT("green"); };
	switch (Indicator)
	{
	case EIndicator::Link: State = Band(S.Link); break;
	case EIndicator::Beneficial: State = S.bBeneficial ? TEXT("blue") : TEXT("off"); break;
	case EIndicator::Harmful: State = S.bHarmful ? TEXT("red") : TEXT("off"); break;
	case EIndicator::Vitae: State = S.bVitae ? TEXT("rose") : TEXT("off"); break;
	case EIndicator::Burden: State = Band(S.Burden); break;
	case EIndicator::Chess: State = S.bChess ? TEXT("on") : TEXT("off"); break;
	case EIndicator::LogOff: State = TEXT("gold"); break;
	default: break;
	}
	return FName(*FString::Printf(TEXT("status_sym_%s_%s"), IndicatorSymbol(Indicator), State));
}

void ClickIndicator(EIndicator Indicator, const TCHAR* Source)
{
	using namespace PersonalUIHudData;
	if (Indicator == EIndicator::LogOff)
	{
		// Retail logs off at once; the new interface asks first (gvbz, 2026-11-29). Ok is retail's own log off click.
		const FPersonalUIConfirmForm* Form = FPersonalUIConfirmForm::Find(TEXT("ConfirmLogOff"));
		Hud().Clicks.Insert(TEXT("question Log Off"), 0);
		Log(FString::Printf(TEXT("Log Off clicked (%s): asking"), Source));
		UACEClientSubsystem* C = Client();
		UWorld* World = C && C->GetGameInstance() ? C->GetGameInstance()->GetWorld() : nullptr;
		auto OnAnswer = [](const FString& Button)
		{
			Log(FString::Printf(TEXT("Log Off answered '%s'"), *Button));
			if (Button == TEXT("Ok"))
			{
				Hud().Clicks.Insert(TEXT("retail LogoffButton"), 0);
				if (UACEUIGameplayBinder* B = Binder())
				{
					FPersonalNewInterface::ClickRetailElement(B, TEXT("LogoffButton"));
				}
			}
		};
		if (Form && Hud().TestAsk)
		{
			Hud().TestAsk(*Form, OnAnswer);
		}
		else if (!Form || !PersonalUIQuestion::Ask(World, *Form, OnAnswer))
		{
			Log(TEXT("Log Off: the question could not open (no modal layer)"));
		}
		return;
	}
	if (Indicator == EIndicator::Burden)
	{
		// 2026-11-29 (gvbz): the Character section on the page it last showed (the key page the first time); a second click closes
		// it, as the section's key does.
		const int32 Section = PersonalUIMenu::FindSection(TEXT("Character"));
		const int32 Page = PersonalUIMenu::LastShownPage(Section);
		Hud().Clicks.Insert(FString::Printf(TEXT("section Character %s"), *PersonalUIMenu::PageName(Section, Page != INDEX_NONE ? Page : PersonalUIMenu::KeyPage(Section))), 0);
		Log(FString::Printf(TEXT("%s clicked (%s): the Character section, %s"), IndicatorLabel(Indicator), Source,
			Page != INDEX_NONE ? *FString::Printf(TEXT("its last page %s"), *PersonalUIMenu::PageName(Section, Page)) : TEXT("its key page")));
		PersonalUIMenu::SectionKey(Section, Page, Source);
		return;
	}
	const FString Retail = IndicatorRetailName(Indicator);
	Hud().Clicks.Insert(TEXT("retail ") + Retail, 0);
	Log(FString::Printf(TEXT("%s clicked (%s): retail's %s"), IndicatorLabel(Indicator), Source, *Retail));
	if (UACEUIGameplayBinder* B = Binder())
	{
		FPersonalNewInterface::ClickRetailElement(B, Retail);
	}
	else if (Indicator == EIndicator::Beneficial || Indicator == EIndicator::Harmful)
	{
		// Tests without a binder: what retail's click reaches through the takeover.
		ToggleEffects(Indicator == EIndicator::Beneficial ? EEffects::Beneficial : EEffects::Harmful, Source);
	}
	else if (Indicator == EIndicator::Link)
	{
		ToggleLink(Source);
	}
}

TArray<FString> ClicksForTests()
{
	return PersonalUIHudData::Hud().Clicks;
}

void ClearClicksForTests()
{
	PersonalUIHudData::Hud().Clicks.Reset();
}

// --- Effects -------------------------------------------------------------------------------------------------------------------

const TCHAR* EffectsTitle(EEffects List)
{
	return List == EEffects::Harmful ? TEXT("Harmful Spells in Effect") : TEXT("Beneficial Spells in Effect");
}

TArray<FACEActiveEnchantment> Winners(const TArray<FACEActiveEnchantment>& All)
{
	// CEnchantmentRegistry::Duel (retail, Status 169-182): the strongest per category; equal power, the one applied later.
	TMap<int32, FACEActiveEnchantment> Best;
	TArray<int32> Order;
	for (const FACEActiveEnchantment& E : All)
	{
		if (!IsListed(E))
		{
			continue;
		}
		FACEActiveEnchantment* Existing = Best.Find(E.SpellCategory);
		if (!Existing)
		{
			Best.Add(E.SpellCategory, E);
			Order.Add(E.SpellCategory);
		}
		else if (E.PowerLevel > Existing->PowerLevel
			|| (E.PowerLevel == Existing->PowerLevel && E.ReceivedAt + E.StartTime >= Existing->ReceivedAt + Existing->StartTime))
		{
			*Existing = E;
		}
	}
	TArray<FACEActiveEnchantment> Out;
	for (const int32 Category : Order)
	{
		Out.Add(Best[Category]);
	}
	return Out;
}

int32 MinutesLeft(const FACEActiveEnchantment& E, double Now)
{
	// The time left as UACEUIGameplayBinder::FormatEnchantmentRemaining counts it, in whole minutes (automation build B tabs).
	if (E.Duration < 0.f)
	{
		return INDEX_NONE;
	}
	const double Since = E.ReceivedAt > 0.0 ? FMath::Max(0.0, Now - E.ReceivedAt) : 0.0;
	const double Remaining = double(E.Duration) + double(E.StartTime) - Since;
	if (!FMath::IsFinite(Remaining) || Remaining < 0.0)
	{
		return INDEX_NONE;
	}
	return FMath::FloorToInt(FMath::Min(Remaining, double(MAX_int32))) / 60;
}

FString MinutesText(int32 Minutes)
{
	// Automation build B tabs (gvbz, 2026-12-07): no seconds counting down in the lists.
	if (Minutes < 0)
	{
		return FString();
	}
	if (Minutes == 0)
	{
		return TEXT("<1 min");
	}
	return Minutes >= 60 ? FString::Printf(TEXT("%dh %dm"), Minutes / 60, Minutes % 60) : FString::Printf(TEXT("%d min"), Minutes);
}

FString TimeLeft(const FACEActiveEnchantment& E, double Now)
{
	return MinutesText(MinutesLeft(E, Now));
}

TArray<FEffectRow> EffectRows(const TArray<FACEActiveEnchantment>& All, EEffects List, TFunctionRef<FString(int32)> NameOf, double Now, bool bTimes)
{
	TArray<FEffectRow> Rows;
	if (List == EEffects::None)
	{
		return Rows;
	}
	for (const FACEActiveEnchantment& E : Winners(All))
	{
		if (E.bBeneficial != (List == EEffects::Beneficial))
		{
			continue;
		}
		FEffectRow Row;
		Row.SpellId = E.SpellId;
		Row.Name = NameOf(E.SpellId);
		if (Row.Name.IsEmpty())
		{
			Row.Name = FString::Printf(TEXT("Spell %d"), E.SpellId);
		}
		Row.Time = bTimes ? TimeLeft(E, Now) : FString();
		Rows.Add(MoveTemp(Row));
	}
	Rows.StableSort([](const FEffectRow& A, const FEffectRow& B) { return A.Name.Compare(B.Name, ESearchCase::CaseSensitive) < 0; });
	return Rows;
}

TArray<FACEActiveEnchantment> Enchantments()
{
	using namespace PersonalUIHudData;
	if (Hud().TestEnchantments)
	{
		return *Hud().TestEnchantments;
	}
	const UACEClientSubsystem* C = Client();
	return C ? C->GetActiveEnchantments() : TArray<FACEActiveEnchantment>();
}

void SetEnchantmentsForTests(TOptional<TArray<FACEActiveEnchantment>> InEnchantments)
{
	PersonalUIHudData::Hud().TestEnchantments = MoveTemp(InEnchantments);
}

namespace
{
	bool SpellText(int32 SpellId, FString& OutName, FString& OutDescription)
	{
		using namespace PersonalUIHudData;
		if (Hud().TestSpellText)
		{
			return Hud().TestSpellText(SpellId, OutName, OutDescription);
		}
		const UACEClientSubsystem* C = Client();
		UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
		if (!Dat)
		{
			return false;
		}
		uint32 Icon = 0;
		const bool bName = Dat->TryGetSpellInfo(uint32(SpellId), OutName, Icon);
		Dat->TryGetSpellDescription(uint32(SpellId), OutDescription);
		return bName;
	}
}

FString SpellName(int32 SpellId)
{
	FString Name, Description;
	SpellText(SpellId, Name, Description);
	return Name.IsEmpty() ? FString::Printf(TEXT("Spell %d"), SpellId) : Name;
}

FString SpellDescription(int32 SpellId)
{
	FString Name, Description;
	SpellText(SpellId, Name, Description);
	return Description;
}

void SetSpellTextForTests(TFunction<bool(int32, FString&, FString&)> Text)
{
	PersonalUIHudData::Hud().TestSpellText = MoveTemp(Text);
}

bool ShowTimes()
{
	using namespace PersonalUIHudData;
	if (Hud().TestTimes)
	{
		return *Hud().TestTimes;
	}
	const UACEClientSubsystem* C = Client();
	return C && C->IsCharacterOptionSet(0x15);
}

void SetShowTimesForTests(TOptional<bool> bShow)
{
	PersonalUIHudData::Hud().TestTimes = bShow;
}

EEffects ShownEffects()
{
	return PersonalUIWindows::IsOpen(EffectsId) ? PersonalUIHudData::Hud().Effects : EEffects::None;
}

void ToggleEffects(EEffects List, const TCHAR* Source)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	if (List == EEffects::None || ShownEffects() == List)
	{
		CloseEffects(Source);
		return;
	}
	const bool bSwitch = ShownEffects() != EEffects::None;
	S.Effects = List;
	S.Selected = 0;
	SyncCharacter();
	// A new content (the title is the window's): the frame is built again in place.
	PersonalUIWindows::Open(EffectsSpec(List), SNew(SPersonalUIEffects).List(List));
	Log(FString::Printf(TEXT("effects %s (%s): %s"), bSwitch ? TEXT("switched") : TEXT("opened"), Source, EffectsTitle(List)));
}

void CloseEffects(const TCHAR* Source)
{
	using namespace PersonalUIHudData;
	if (PersonalUIWindows::IsOpen(EffectsId))
	{
		PersonalUIWindows::Close(EffectsId, Source);
	}
	Hud().Effects = EEffects::None;
	Hud().Selected = 0;
}

int32 SelectedSpell()
{
	return PersonalUIHudData::Hud().Selected;
}

void SelectSpell(int32 SpellId, const TCHAR* Source)
{
	using namespace PersonalUIHudData;
	if (Hud().Selected == SpellId)
	{
		return;
	}
	Hud().Selected = SpellId;
	Log(FString::Printf(TEXT("effects row selected (%s): %s"), Source, SpellId ? *SpellName(SpellId) : TEXT("none")));
}

// --- Link status --------------------------------------------------------------------------------------------------------------

FLinkValues LinkValues(const FACELinkStatus& Status)
{
	FLinkValues Out;
	Out.Loss = FString::Printf(TEXT("%.2f%%"), Status.PacketLossPercent);
	Out.Ping = Status.bHasPing && Status.RoundTripSeconds > 0.f ? FString::Printf(TEXT("%.0f ms"), Status.RoundTripSeconds * 1000.f) : FString(TEXT("????"));
	return Out;
}

FACELinkStatus LinkStatus()
{
	using namespace PersonalUIHudData;
	if (Hud().TestLink)
	{
		return *Hud().TestLink;
	}
	const UACEClientSubsystem* C = Client();
	return C ? C->GetLinkStatus() : FACELinkStatus();
}

void SetLinkStatusForTests(TOptional<FACELinkStatus> Status)
{
	PersonalUIHudData::Hud().TestLink = MoveTemp(Status);
}

bool IsLinkOpen()
{
	return PersonalUIWindows::IsOpen(LinkId);
}

void ToggleLink(const TCHAR* Source)
{
	using namespace PersonalUIHudData;
	if (IsLinkOpen())
	{
		PersonalUIWindows::Close(LinkId, Source);
		return;
	}
	SyncCharacter();
	PersonalUIWindows::Open(LinkSpec(), SNew(SPersonalUILinkStatus));
	// Retail asks for a ping at once and every 5 s while its page is open.
	Hud().NextPing = 0.0;
	Log(FString::Printf(TEXT("link status opened (%s)"), Source));
}

int32 PingsSentForTests()
{
	return PersonalUIHudData::Hud().Pings;
}

// --- Notices ------------------------------------------------------------------------------------------------------------------

FLinearColor NoticeColor()
{
	// The client's notice color (ShowTransientInfo): one yellow for every notice.
	return FLinearColor(1.f, 0.9f, 0.2f);
}

void FNotices::Add(const FString& Message, double Now)
{
	// As ShowTransientInfo: trimmed; an identical repeat of the top line only refreshes its time; else newest first, four at most.
	const FString Text = Message.TrimEnd();
	if (Text.IsEmpty())
	{
		return;
	}
	if (Lines.Num() && Lines[0].Text == Text)
	{
		Lines[0].Time = Now;
		return;
	}
	Lines.Insert({Text, Now}, 0);
	if (Lines.Num() > MaxNotices)
	{
		Lines.SetNum(MaxNotices);
	}
}

TArray<FNoticeShown> FNotices::Shown(double Now) const
{
	TArray<FNoticeShown> Out;
	for (const FLine& L : Lines)
	{
		const double Age = Now - L.Time;
		if (Age < 0.0 || Age >= NoticeHoldSeconds + NoticeFadeSeconds)
		{
			continue;
		}
		Out.Add({L.Text, float(FMath::Clamp(1.0 - (Age - NoticeHoldSeconds) / NoticeFadeSeconds, 0.0, 1.0))});
	}
	return Out;
}

FNotices& Notices()
{
	return PersonalUIHudData::Hud().Notices;
}

bool TakeNotice(const FString& Message)
{
	if (!FPersonalNewInterface::IsActive())
	{
		return false;
	}
	// Hide UI: a notice while the interface is hidden is taken and not shown, also not after it is shown again.
	if (PersonalUIHide::IsHidden())
	{
		Log(FString::Printf(TEXT("notice while hidden, not shown: %s"), *Message.TrimEnd()));
		return true;
	}
	Notices().Add(Message, FPlatformTime::Seconds());
	Log(FString::Printf(TEXT("notice: %s"), *Message.TrimEnd()));
	return true;
}

FString TopNotice()
{
	const TArray<FNoticeShown> Shown = Notices().Shown(FPlatformTime::Seconds());
	return Shown.Num() ? Shown[0].Text : FString();
}

float NoticeTopCss(const FIntRect& VitalsPx, int32 ScreenWidthPx, int32 Step)
{
	// 18 css px from the top; under the vitals (6 css px) when they are at the top center, as the client moves its notices.
	const float Top = 18.f;
	if (VitalsPx.Area() <= 0)
	{
		return Top;
	}
	const float Scale = float(Step) / 100.f;
	const float Center = float(ScreenWidthPx) / 2.f;
	const float Half = 225.f * Scale;
	const float TopPx = Top * Scale;
	if (VitalsPx.Min.X < Center + Half && VitalsPx.Max.X > Center - Half && float(VitalsPx.Min.Y) < TopPx + 72.f * Scale && float(VitalsPx.Max.Y) > TopPx)
	{
		return float(VitalsPx.Max.Y) / Scale + 6.f;
	}
	return Top;
}

// --- World tooltip -----------------------------------------------------------------------------------------------------------

bool IsHoverNameOn()
{
	using namespace PersonalUIHudData;
	if (Hud().TestHoverOn)
	{
		return *Hud().TestHoverOn;
	}
	const UACEClientSubsystem* C = Client();
	return !C || C->IsCharacterOptionSet(0x08);
}

void SetHoverNameOnForTests(TOptional<bool> bOn)
{
	PersonalUIHudData::Hud().TestHoverOn = bOn;
}

bool TakeHoverName(const FString& Name, FVector2D CursorAbsolute)
{
	using namespace PersonalUIHudData;
	if (!FPersonalNewInterface::IsActive())
	{
		return false;
	}
	FHudState& S = Hud();
	S.HoverName = IsHoverNameOn() ? Name : FString();
	S.HoverCursor = CursorAbsolute;
	S.HoverFrame = GFrameCounter;
	return true;
}

FString HoverName()
{
	using namespace PersonalUIHudData;
	// Shown while the controller hands it over every frame (it stops over the interface, in mouse look, with the interface hidden).
	return GFrameCounter - Hud().HoverFrame <= 1 ? Hud().HoverName : FString();
}

FVector2D HoverCursor()
{
	return PersonalUIHudData::Hud().HoverCursor;
}

FVector2D TipPlace(FVector2D Pointer, FVector2D Size, const FSlateRect& Bounds, int32 Step)
{
	return PersonalUITargetToolbar::TipPlace(Pointer, Size, Bounds, Step);
}

// --- The retail pieces --------------------------------------------------------------------------------------------------------

TConstArrayView<const TCHAR*> ReplacedRetailWindows()
{
	// Run 2: the power bar window (the jump meter and the Advanced power bar; its marked line in RefreshPowerbarOverlay asks). The combat
	// window is registered by the target bar's toolbar (PersonalUITargetToolbar::RegisterReplacedWindows), in every mode.
	static const TCHAR* Names[] = {TEXT("RootGameplay_FloatyVitals_Field"), TEXT("RootGameplay_FloatySideVitals_Field"), TEXT("RootGameplay_FloatyIndicators_Field"),
		PersonalUIHudCombat::RetailPowerBarWindow};
	return Names;
}

void RegisterReplaced()
{
	using namespace PersonalUIHudData;
	if (Hud().ReplacedIds.Num())
	{
		return;
	}
	for (const TCHAR* Name : ReplacedRetailWindows())
	{
		Hud().ReplacedIds.Add(FPersonalNewInterface::RegisterReplacedWindow(Name));
	}
}

void UnregisterReplaced()
{
	using namespace PersonalUIHudData;
	for (const int32 Id : Hud().ReplacedIds)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	Hud().ReplacedIds.Reset();
}

bool IsRegistered()
{
	return PersonalUIHudData::Hud().ReplacedIds.Num() == ReplacedRetailWindows().Num();
}

void RegisterTakeovers()
{
	using namespace PersonalUIHudData;
	if (Hud().TakeoverIds.Num())
	{
		return;
	}
	for (const EEffects List : {EEffects::Beneficial, EEffects::Harmful})
	{
		FPersonalNewInterface::FPageTakeover T;
		T.Page = EffectsPage(List);
		// An indicator's click comes through ShowPanelPage (retail's TogglePanelPage never sees its page open): the same list again
		// closes it. A key comes through ToggleGameplayPanel, which asks IsOpen first.
		T.Open = [List](const FString&)
		{
			if (FPersonalNewInterface::IsOpeningFromShowPanelPage())
			{
				ToggleEffects(List, TEXT("indicator"));
			}
			else if (ShownEffects() != List)
			{
				ToggleEffects(List, TEXT("key"));
			}
		};
		T.IsOpen = [List](const FString&) { return ShownEffects() == List; };
		T.Close = [] { CloseEffects(TEXT("key")); };
		Hud().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(T)));
	}
	FPersonalNewInterface::FPageTakeover Link;
	Link.Page = TEXT("LinkStatusPanel_Field");
	Link.Open = [](const FString&)
	{
		if (FPersonalNewInterface::IsOpeningFromShowPanelPage() || !IsLinkOpen())
		{
			ToggleLink(FPersonalNewInterface::IsOpeningFromShowPanelPage() ? TEXT("indicator") : TEXT("key"));
		}
	};
	Link.IsOpen = [](const FString&) { return IsLinkOpen(); };
	Link.Close = [] { if (IsLinkOpen()) { ToggleLink(TEXT("key")); } };
	Hud().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Link)));
}

void UnregisterTakeovers()
{
	using namespace PersonalUIHudData;
	for (const int32 Id : Hud().TakeoverIds)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	Hud().TakeoverIds.Reset();
}

// --- The hub -----------------------------------------------------------------------------------------------------------------

FString CharacterKey()
{
	using namespace PersonalUIHudData;
	if (Hud().TestCharacter)
	{
		return *Hud().TestCharacter;
	}
	const UACEClientSubsystem* C = Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	if (!Session || C->GetSessionState() != EACESessionState::InWorld)
	{
		return FString();
	}
	FACEWorldObject Self;
	if (!C->GetWorldObject(C->GetPlayerGuid(), Self) || Self.Name.IsEmpty())
	{
		return FString();
	}
	FString Name = Self.Name;
	Name.RemoveFromStart(TEXT("+"));
	return PersonalUIBackpack::FOpenPacks::Key(Session->GetServerName(), Name);
}

FString SavePath()
{
	using namespace PersonalUIHudData;
	return Hud().TestSavePath.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("Personal/UIHud.json") : Hud().TestSavePath;
}

int32 NumFileWritesForTests()
{
	return PersonalUIHudData::Hud().Writes;
}

void SetSavePathForTests(const FString& Path)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	S.TestSavePath = Path;
	S.bLoaded = false;
	S.Characters.Reset();
	S.Current.Reset();
	S.FirstPlacePending.Reset();
	++S.ChatSerial;
}

void SetCharacterForTests(const FString& Key)
{
	using namespace PersonalUIHudData;
	Hud().TestCharacter = Key.IsEmpty() ? TOptional<FString>() : TOptional<FString>(Key);
	SyncCharacter();
}

void ReloadForTests()
{
	using namespace PersonalUIHudData;
	Hud().bLoaded = false;
	Hud().Characters.Reset();
	Hud().Current.Reset();
	Hud().TestCharacter.Reset();
	++Hud().ChatSerial;
}

FIntRect RectPx(const FString& Id)
{
	return PersonalUIWindows::Desk().IsOpen(Id) ? PersonalUIWindows::Desk().Rect(Id) : FIntRect();
}

void SetLayer(const TSharedPtr<SConstraintCanvas>& Windows, const TSharedPtr<SConstraintCanvas>& Modal)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	if (const TSharedPtr<SConstraintCanvas> Old = S.WindowLayer.Pin(); Old && S.NoticesWidget && Old != Windows)
	{
		Old->RemoveSlot(S.NoticesWidget.ToSharedRef());
	}
	if (const TSharedPtr<SConstraintCanvas> Old = S.ModalLayer.Pin(); Old && S.HoverWidget && Old != Modal)
	{
		Old->RemoveSlot(S.HoverWidget.ToSharedRef());
	}
	if (!Windows)
	{
		S.WindowLayer.Reset();
		S.ModalLayer.Reset();
		S.NoticesWidget.Reset();
		S.HoverWidget.Reset();
		S.bPiecesOpen = false;
		CloseEffects(TEXT("layer"));
		return;
	}
	if (S.WindowLayer.Pin() != Windows)
	{
		// The notices over the world and under the windows (they take no press).
		S.NoticesWidget = SNew(SPersonalUINotices);
		Windows->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(-1)[S.NoticesWidget.ToSharedRef()];
		S.WindowLayer = Windows;
	}
	if (Modal && S.ModalLayer.Pin() != Modal)
	{
		// The hover name over every window (it only shows over the world).
		S.HoverWidget = SNew(SPersonalUIWorldTip);
		Modal->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(1999)[S.HoverWidget.ToSharedRef()];
		S.ModalLayer = Modal;
	}
	OpenPieces();
}

void OpenPiecesForTests()
{
	PersonalUIHudData::OpenPieces();
}

void Tick(float DeltaTime)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	// Run 2: the combat bar and the jump meter shown and hidden by the binder's state (and retail's combat window back when the new
	// interface goes off).
	PersonalUIHudCombat::Tick();
	if (!S.WindowLayer.IsValid() || !FPersonalNewInterface::IsActive())
	{
		return;
	}
	SyncCharacter();
	// The pieces are always shown while the new interface is on (a closeall or a form switch builds them again).
	if (!PersonalUIWindows::IsOpen(VitalsId) || !PersonalUIWindows::IsOpen(StatusId) || S.FormShown != VitalsForm())
	{
		OpenPieces();
	}
	// The retail piece's place for a piece that has none yet for this character (the desk's geometry is there after a frame).
	if (S.FirstPlacePending.Num())
	{
		const TSharedRef<SPersonalUIWindowDesk> DeskW = PersonalUIWindows::DeskWidget();
		const FGeometry& G = DeskW->GetCachedGeometry();
		if (G.GetLocalSize().X > 0.f)
		{
			for (const FString& Id : S.FirstPlacePending.Array())
			{
				if (!PersonalUIWindows::IsOpen(Id))
				{
					continue;
				}
				// Automation build 4: Remote Arrow starts centered across, its top at 12% of the screen's height.
				if (Id == PersonalUIRemoteArrow::WindowId)
				{
					PersonalUIWindows::Desk().MoveTo(Id, PersonalUIRemoteArrow::FirstPlace(PersonalUIWindows::Desk().GetScreen(), PersonalUIWindows::Desk().Rect(Id).Size()));
					Log(FString::Printf(TEXT("'%s' starts at its first place: %s"), *Id, *PersonalUIWindows::Describe(Id)));
					S.FirstPlacePending.Remove(Id);
					continue;
				}
				// The Shortcut Bars start at their own place (no retail window is theirs).
				if (Id == PersonalUIShortcutBars::MainId || Id == PersonalUIShortcutBars::AuxId)
				{
					Log(FString::Printf(TEXT("'%s' starts at its default place: %s"), *Id, *PersonalUIWindows::Describe(Id)));
					S.FirstPlacePending.Remove(Id);
					continue;
				}
				const TCHAR* Retail = Id == VitalsId ? (IsVertical() ? TEXT("RootGameplay_FloatyVitals_Field") : TEXT("RootGameplay_FloatySideVitals_Field"))
					: Id == StatusId ? TEXT("RootGameplay_FloatyIndicators_Field")
					: Id == PersonalUICompass::WindowId ? PersonalUICompass::RetailRadarWindow
					: Id == PersonalUIHudCombat::CombatId || Id == PersonalUIHudCombat::JumpId ? PersonalUIHudCombat::RetailWindowFor(Id) : TEXT("RootGameplay_FloatyPanel_Field");
				FSlateRect R;
				const FIntRect Mine = PersonalUIWindows::Desk().Rect(Id);
				if (FPersonalNewInterface::RetailElementRect(Binder(), Retail, R))
				{
					const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
					const FVector2D Center = G.AbsoluteToLocal(R.GetCenter()) * Scale;
					const FIntPoint At(FMath::RoundToInt(Center.X - Mine.Width() / 2.f), FMath::RoundToInt(Center.Y - Mine.Height() / 2.f));
					PersonalUIWindows::Desk().MoveTo(Id, At);
					Log(FString::Printf(TEXT("'%s' starts at retail's %s: %s"), *Id, Retail, *PersonalUIWindows::Describe(Id)));
				}
				else
				{
					Log(FString::Printf(TEXT("'%s' starts at its default place (retail's %s not found): %s"), *Id, Retail, *PersonalUIWindows::Describe(Id)));
				}
				S.FirstPlacePending.Remove(Id);
			}
		}
	}
	// Retail asks the server for a ping every 5 s while its link status page is open.
	if (IsLinkOpen())
	{
		const double Now = FPlatformTime::Seconds();
		if (Now >= S.NextPing)
		{
			S.NextPing = Now + 5.0;
			if (UACEClientSubsystem* C = Client())
			{
				C->SendPingRequest();
				++S.Pings;
			}
		}
	}
}

FString Describe()
{
	using namespace PersonalUIHudData;
	const FVitals V = Vitals();
	const FIndicators I = Indicators();
	FString Symbols;
	for (int32 N = 0; N < NumIndicators; ++N)
	{
		Symbols += (N ? TEXT(", ") : TEXT("")) + SymbolPiece(EIndicator(N), I).ToString().RightChop(11);
	}
	float BurdenShare = 0.f;
	if (UACEClientSubsystem* C = Client())
	{
		const FACEPlayerVitals PV = C->GetPlayerVitals();
		int32 Burden = 0;
		if (!C->TryGetPlayerEncumbrance(Burden))
		{
			FACEWorldObject Self;
			C->GetWorldObject(C->GetPlayerGuid(), Self);
			Burden = Self.Burden;
		}
		BurdenShare = BurdenRatio(Burden, PV.bValid ? PV.GetBuffedStrength() : 100, PV.bValid ? PV.CarryingCapacityAugs : 0);
	}
	return FString::Printf(TEXT("character '%s'; vitals %s %s, %s, %s, %s, length %.0f, vials %d, numbers %s; status %s (burden %.0f%%); effects %s (selected %d); link %s; notices %d ('%s'); hover '%s'; %s; %s"),
		*Hud().Current, FormName(VitalsForm()), *V.Health.Numbers(), *V.Stamina.Numbers(), *V.Mana.Numbers(),
		*PersonalUIWindows::Describe(VitalsId), VitalsLengthCss(), VitalsVialCss(), ShowNumbers() ? TEXT("shown") : TEXT("hidden"), *Symbols, BurdenShare * 100.f,
		ShownEffects() == EEffects::None ? TEXT("closed") : EffectsTitle(ShownEffects()), SelectedSpell(), IsLinkOpen() ? TEXT("open") : TEXT("closed"),
		Notices().Shown(FPlatformTime::Seconds()).Num(), *TopNotice(), *HoverName(), *PersonalUIWindows::Describe(StatusId),
		IsRegistered() ? TEXT("retail vitals and indicators replaced") : TEXT("retail pieces not registered"));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Places per character, the window specs

namespace PersonalUIHudData
{
	void LoadFile()
	{
		FHudState& S = Hud();
		S.bLoaded = true;
		S.Characters.Reset();
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *PersonalUIHud::SavePath(), FFileHelper::EHashOptions::None, FILEREAD_Silent)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
		{
			return;
		}
		// Version 2 (HUD sizes, 2026-11-29): the vitals' height is saved with their length (before: one height).
		int32 Version = 1;
		Root->TryGetNumberField(TEXT("version"), Version);
		const TSharedPtr<FJsonObject>* Chars = nullptr;
		if (!Root->TryGetObjectField(TEXT("characters"), Chars))
		{
			return;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& C : (*Chars)->Values)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (!C.Value->TryGetObject(Obj))
			{
				continue;
			}
			FCharacterState& State = S.Characters.Add(C.Key);
			// Version 3 (after-merge build 2): the vitals' form; a file from before has none.
			FString FormText;
			PersonalUIHud::EVitalsForm Form;
			if ((*Obj)->TryGetStringField(TEXT("VitalsForm"), FormText) && PersonalUIHud::FormFromName(FormText, Form))
			{
				State.Form = Form;
			}
			// Own chat windows, build 2: the open chat windows' numbers and minimized; a file from before has neither.
			const TArray<TSharedPtr<FJsonValue>>* ChatOpen = nullptr;
			bool bChatMinimized = false;
			const bool bHasOpen = (*Obj)->TryGetArrayField(TEXT("ChatWindows"), ChatOpen);
			const bool bHasMinimized = (*Obj)->TryGetBoolField(TEXT("ChatMinimized"), bChatMinimized);
			if (bHasOpen || bHasMinimized)
			{
				PersonalUIHud::FChatState Chat;
				Chat.bMinimized = bChatMinimized;
				for (int32 I = 0; bHasOpen && I < ChatOpen->Num(); ++I)
				{
					const int32 N = int32((*ChatOpen)[I]->AsNumber());
					if (N >= 1 && N <= 4)
					{
						Chat.OpenMask |= 1 << (N - 1);
					}
				}
				State.Chat = Chat;
			}
			// Map build 2: the own destination and the Compass's show state; a file from before has none.
			const TSharedPtr<FJsonObject>* MapObj = nullptr;
			if ((*Obj)->TryGetObjectField(TEXT("Map"), MapObj))
			{
				PersonalUIHud::FMapState Map;
				double Dungeon = 0.0;
				Map.bHasDestination = (*MapObj)->TryGetNumberField(TEXT("east"), Map.East) && (*MapObj)->TryGetNumberField(TEXT("north"), Map.North);
				(*MapObj)->TryGetStringField(TEXT("name"), Map.Name);
				if ((*MapObj)->TryGetNumberField(TEXT("dungeon"), Dungeon) && Dungeon >= 0.0 && Dungeon <= double(MAX_uint32))
				{
					Map.DungeonLandblock = uint32(Dungeon);
				}
				(*MapObj)->TryGetBoolField(TEXT("compass"), Map.bCompassShown);
				// Map build 3: the Compass's size and zoom; a file from before has neither.
				(*MapObj)->TryGetNumberField(TEXT("compassSize"), Map.CompassRingCss);
				(*MapObj)->TryGetNumberField(TEXT("compassZoom"), Map.CompassZoomMeters);
				State.Map = Map;
			}
			for (const TPair<FString, TSharedPtr<FJsonValue>>& W : (*Obj)->Values)
			{
				const TSharedPtr<FJsonObject>* WObj = nullptr;
				if (PersonalUIHud::CharacterSections().Contains(W.Key) && W.Value->TryGetObject(WObj))
				{
					// Automation build 4: a named section, kept whole.
					State.Sections.Add(W.Key, *WObj);
				}
				else if (W.Key != TEXT("Map") && W.Value->TryGetObject(WObj))
				{
					const FPersonalUIWindowSaved Saved = FPersonalUIDesk::SavedFromJson(*WObj);
					State.Windows.Add(W.Key, W.Key == PersonalUIHud::VitalsId ? PersonalUIHud::UpgradeVitalsSaved(Saved, Version) : Saved);
				}
			}
		}
	}

	void SaveFile()
	{
		FHudState& S = Hud();
		if (S.Current.IsEmpty())
		{
			return;
		}
		// The desk holds the current character's places: they go to its state, then the whole file is written.
		FCharacterState& State = S.Characters.FindOrAdd(S.Current);
		bool bChanged = State.Form.IsSet() || State.Chat.IsSet() || State.Map.IsSet() || State.Sections.Num() > 0;
		for (const TCHAR* Id : PersonalUIHud::WindowIds())
		{
			if (const FPersonalUIWindowSaved* Saved = PersonalUIWindows::Desk().FindSaved(Id))
			{
				State.Windows.Add(Id, *Saved);
				bChanged = true;
			}
		}
		if (!bChanged)
		{
			return;
		}
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetNumberField(TEXT("version"), 3);
		Root->SetStringField(TEXT("units"), TEXT("per <server>/<character>: each piece's window state as the windows' file keeps it (w, h: inside in css px; x, y: share of the room left); VitalsForm: the vitals' form; ChatWindows: the open chat windows' numbers; ChatMinimized: the chat windows minimized; Map: the own destination (east, north in map coordinates, name, dungeon: the landblock of a point indoors) and compass (the Compass shown), compassSize (its ring across, css px), compassZoom (its round map across, meters)"));
		TSharedRef<FJsonObject> Chars = MakeShared<FJsonObject>();
		for (const TPair<FString, FCharacterState>& C : S.Characters)
		{
			TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
			for (const TPair<FString, FPersonalUIWindowSaved>& W : C.Value.Windows)
			{
				Obj->SetObjectField(W.Key, FPersonalUIDesk::SavedToJson(W.Value, false));
			}
			if (C.Value.Form.IsSet())
			{
				Obj->SetStringField(TEXT("VitalsForm"), PersonalUIHud::FormName(C.Value.Form.GetValue()));
			}
			if (C.Value.Chat.IsSet())
			{
				TArray<TSharedPtr<FJsonValue>> Open;
				for (int32 N = 1; N <= 4; ++N)
				{
					if (C.Value.Chat->OpenMask & (1 << (N - 1)))
					{
						Open.Add(MakeShared<FJsonValueNumber>(N));
					}
				}
				Obj->SetArrayField(TEXT("ChatWindows"), Open);
				Obj->SetBoolField(TEXT("ChatMinimized"), C.Value.Chat->bMinimized);
			}
			if (C.Value.Map.IsSet())
			{
				const PersonalUIHud::FMapState& Map = C.Value.Map.GetValue();
				TSharedRef<FJsonObject> MapObj = MakeShared<FJsonObject>();
				if (Map.bHasDestination)
				{
					MapObj->SetNumberField(TEXT("east"), Map.East);
					MapObj->SetNumberField(TEXT("north"), Map.North);
					if (!Map.Name.IsEmpty())
					{
						MapObj->SetStringField(TEXT("name"), Map.Name);
					}
					if (Map.DungeonLandblock != 0)
					{
						MapObj->SetNumberField(TEXT("dungeon"), double(Map.DungeonLandblock));
					}
				}
				MapObj->SetBoolField(TEXT("compass"), Map.bCompassShown);
				if (Map.CompassRingCss > 0.0)
				{
					MapObj->SetNumberField(TEXT("compassSize"), Map.CompassRingCss);
				}
				if (Map.CompassZoomMeters > 0.0)
				{
					MapObj->SetNumberField(TEXT("compassZoom"), Map.CompassZoomMeters);
				}
				Obj->SetObjectField(TEXT("Map"), MapObj);
			}
			for (const TPair<FString, TSharedPtr<FJsonObject>>& Section : C.Value.Sections)
			{
				if (Section.Value.IsValid())
				{
					Obj->SetObjectField(Section.Key, Section.Value);
				}
			}
			Chars->SetObjectField(C.Key, Obj);
		}
		Root->SetObjectField(TEXT("characters"), Chars);
		FString Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		// 2026-11-29: written only when it changed (the jump meter's window closes at every jump and moves nothing).
		const FString Path = PersonalUIHud::SavePath();
		if (S.WrittenPath == Path && S.Written == Text && IFileManager::Get().FileExists(*Path))
		{
			return;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		FFileHelper::SaveStringToFile(Text, *Path);
		S.Written = Text;
		S.WrittenPath = Path;
		++S.Writes;
	}

}

namespace PersonalUIHud
{
FChatState ChatState()
{
	using namespace PersonalUIHudData;
	const FHudState& S = Hud();
	const FCharacterState* State = S.Current.IsEmpty() ? nullptr : S.Characters.Find(S.Current);
	return State && State->Chat.IsSet() ? State->Chat.GetValue() : FChatState();
}

void SetChatState(const FChatState& State)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	if (S.Current.IsEmpty())
	{
		return;
	}
	S.Characters.FindOrAdd(S.Current).Chat = State;
	SaveFile();
}

int32 ChatStateSerial()
{
	return PersonalUIHudData::Hud().ChatSerial;
}

TConstArrayView<const TCHAR*> CharacterSections()
{
	// Autopack (plan 41): "Autopack", the character's rule list. Long check fixes (plan 46): "Spellbook", the Self, Other, Harmful and
	// Beneficial boxes.
	static const TCHAR* Names[] = {TEXT("FindTarget"), TEXT("RemoteArrow"), TEXT("Autopack"), TEXT("Spellbook")};
	return Names;
}

TSharedPtr<FJsonObject> CharacterSection(const FString& Name)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	if (!S.bLoaded)
	{
		LoadFile();
	}
	const FCharacterState* State = S.Current.IsEmpty() ? nullptr : S.Characters.Find(S.Current);
	const TSharedPtr<FJsonObject>* Found = State ? State->Sections.Find(Name) : nullptr;
	return Found ? *Found : nullptr;
}

void SetCharacterSection(const FString& Name, const TSharedPtr<FJsonObject>& Section)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	if (S.Current.IsEmpty() || !CharacterSections().Contains(Name))
	{
		return;
	}
	S.Characters.FindOrAdd(S.Current).Sections.Add(Name, Section);
	SaveFile();
}

FMapState MapState()
{
	using namespace PersonalUIHudData;
	const FHudState& S = Hud();
	const FCharacterState* State = S.Current.IsEmpty() ? nullptr : S.Characters.Find(S.Current);
	return State && State->Map.IsSet() ? State->Map.GetValue() : FMapState();
}

void SetMapState(const FMapState& State)
{
	using namespace PersonalUIHudData;
	FHudState& S = Hud();
	if (S.Current.IsEmpty())
	{
		return;
	}
	FCharacterState& Mine = S.Characters.FindOrAdd(S.Current);
	if (Mine.Map.IsSet() && Mine.Map.GetValue() == State)
	{
		return;
	}
	Mine.Map = State;
	SaveFile();
}
}

namespace PersonalUIHudData
{
	PersonalUIHud::EVitalsForm StartForm()
	{
		bool bOn = false;
		const bool bVertical = GConfig && GConfig->GetBool(TEXT("Personal.UI"), PersonalUIHud::VerticalKey, bOn, GGameUserSettingsIni) && bOn;
		return PersonalUIHud::FormOf(bVertical, true);
	}

	void SyncCharacter()
	{
		FHudState& S = Hud();
		if (!S.bSavedHook)
		{
			S.bSavedHook = true;
			// Every save of the windows' state (a piece moved or sized): the pieces' places go to the character's state and file.
			PersonalUIWindows::AddOnSaved([] { SaveFile(); });
		}
		if (!S.bLoaded)
		{
			LoadFile();
		}
		const FString Key = PersonalUIHud::CharacterKey();
		if (Key.IsEmpty() || Key == S.Current)
		{
			return;
		}
		// The character before keeps the places the desk has for it.
		SaveFile();
		S.Current = Key;
		++S.ChatSerial;
		const bool bKnown = S.Characters.Contains(Key);
		{
			// After-merge build 2: a character with no saved form (first time, or a file from before) starts stacked, vertical when the old
			// option is on; it is read this once. A size from before (always stacked) goes to that form: the length is the longer side.
			FCharacterState& Mine = S.Characters.FindOrAdd(Key);
			if (!Mine.Form.IsSet())
			{
				Mine.Form = StartForm();
				if (FPersonalUIWindowSaved* V = Mine.Windows.Find(PersonalUIHud::VitalsId); V && V->bHasSize)
				{
					const float Length = float(FMath::Max(V->InsideCss.X, V->InsideCss.Y));
					const int32 Vial = PersonalUIHud::VialForThickCss(float(FMath::Min(V->InsideCss.X, V->InsideCss.Y)), true);
					V->InsideCss = PersonalUIHud::VitalsInsideCss(Length, Vial, Mine.Form.GetValue());
				}
				PersonalUIHud::Log(FString::Printf(TEXT("character '%s': vitals start in the %s form"), *Key, PersonalUIHud::FormName(Mine.Form.GetValue())));
			}
		}
		const FCharacterState* State = bKnown ? S.Characters.Find(Key) : nullptr;
		S.FirstPlacePending.Reset();
		for (const TCHAR* Id : PersonalUIHud::WindowIds())
		{
			const FPersonalUIWindowSaved* Saved = State ? State->Windows.Find(Id) : nullptr;
			PersonalUIWindows::Desk().SetSaved(Id, Saved);
			if (!Saved || !Saved->bHasPlace)
			{
				S.FirstPlacePending.Add(Id);
			}
		}
		PersonalUIHud::Log(FString::Printf(TEXT("character '%s': %s"), *Key, State ? TEXT("its places") : TEXT("first time, the retail pieces' places")));
	}

	FPersonalUIWindowSpec VitalsSpec(PersonalUIHud::EVitalsForm Form)
	{
		using namespace PersonalUIHud;
		FPersonalUIWindowSpec Spec;
		Spec.Id = VitalsId;
		Spec.bOwnLook = true;
		Spec.bHud = true;
		Spec.bClose = false;
		Spec.bPin = false;
		Spec.bSnaps = true;
		Spec.bOwnSave = true;
		Spec.FramePxAt = [](int32 Step) { return HudCss(VitalsFrameCss, Step); };
		// The whole window is the move band (no title bar); the vials are its parts (a press on them is theirs unless Quick-show).
		Spec.MoveBandPx = [](int32 Step) { return HudCss(MaxLengthCss, Step); };
		Spec.bMoveFromAnywhere = true;
		// HUD sizes (2026-11-29): every edge. Along the vials the length (160 to 1200), across them the seven heights (the desk snaps
		// the inside across to the nearest height's pixels at the step). 2026-12-02 (gvbz): no corners; the short side's edge has them.
		Spec.Resize = EPersonalUIResize::All;
		Spec.bNoCorners = true;
		// After-merge build 2: in one row or one column the inside across is one vial's.
		const bool bVertical = IsVerticalForm(Form);
		const bool bStacked = IsStackedForm(Form);
		Spec.DefaultInsideCss = VitalsInsideCss(DefaultLengthCss, DefaultVialCss, Form);
		Spec.MinInsideCss = VitalsInsideCss(MinLengthCss, MinVialCss, Form);
		Spec.MaxInsideCss = VitalsInsideCss(MaxLengthCss, MaxVialCss, Form);
		Spec.SnapInsidePx = [bVertical, bStacked](int32 Step, int32 Axis, int32 WantedPx) { return Axis == (bVertical ? 0 : 1) ? SnapThickPx(WantedPx, Step, bStacked) : WantedPx; };
		// Retail's vitals: at the top center.
		Spec.DefaultPlace = FVector2D(0.5, 0.0);
		return Spec;
	}

	FPersonalUIWindowSpec StatusSpec()
	{
		using namespace PersonalUIHud;
		FPersonalUIWindowSpec Spec;
		Spec.Id = StatusId;
		Spec.bOwnLook = true;
		Spec.bHud = true;
		Spec.bClose = false;
		Spec.bPin = false;
		Spec.bSnaps = true;
		Spec.bOwnSave = true;
		// The window is 242 by 38 css px; its thin line and the dark edge lie outside it. The frame for the bands: 3 css px.
		Spec.FramePxAt = [](int32 Step) { return HudCss(3.f, Step); };
		Spec.MoveBandPx = [](int32 Step) { return HudCss(38.f, Step); };
		Spec.Resize = EPersonalUIResize::None;
		Spec.DefaultInsideCss = FVector2D(236.0, 32.0);
		// Audit fixes 2 (gvbz, 2026-11-30): the window's size at a step is the row of buttons' own (SPersonalUIStatusBar::SizePx), less the
		// frame's two bands: the css size rounded as a whole was a pixel wider or narrower than the row at some steps.
		Spec.InsidePxAt = [](int32 Step) { return SPersonalUIStatusBar::SizePx(Step) - FIntPoint(2 * HudCss(3.f, Step), 2 * HudCss(3.f, Step)); };
		// Retail's indicators: at the bottom center.
		Spec.DefaultPlace = FVector2D(0.5, 1.0);
		return Spec;
	}

	static_assert(PersonalUIHud::EffectsInsideWidthCss == PersonalUIExamine::InsideWidthCss, "plan 46: the Effects window is the examine window's width");

	FPersonalUIWindowSpec EffectsSpec(PersonalUIHud::EEffects List)
	{
		using namespace PersonalUIHud;
		FPersonalUIWindowSpec Spec;
		Spec.Id = EffectsId;
		Spec.Title = EffectsTitle(List);
		Spec.bClose = true;
		Spec.bPin = false;
		Spec.bSnaps = true;
		Spec.bOwnSave = true;
		// 348 by 624 css px with the thin frame (4) and the title bar (40): the inside 340 by 576. Long check fixes (plan 46): as wide as
		// the examine window, 368 outside (the inside 360).
		Spec.DefaultInsideCss = FVector2D(double(EffectsInsideWidthCss), 576.0);
		// 2026-11-30 (gvbz, audit): sizable from the bottom edge; never shorter than three rows of the list over the description (224).
		Spec.Resize = EPersonalUIResize::Bottom;
		Spec.MinInsideCss = FVector2D(double(EffectsInsideWidthCss), 224.0);
		Spec.DefaultPlace = FVector2D(1.0, 0.5);
		Spec.OnClosed = [](const FString&)
		{
			Hud().Effects = EEffects::None;
			Hud().Selected = 0;
		};
		return Spec;
	}

	FPersonalUIWindowSpec LinkSpec()
	{
		using namespace PersonalUIHud;
		FPersonalUIWindowSpec Spec;
		Spec.Id = LinkId;
		Spec.Title = TEXT("Link Status");
		Spec.bClose = true;
		Spec.bPin = false;
		Spec.bSnaps = true;
		Spec.bOwnSave = true;
		// 338 by 339 css px: the inside 330 by 291.
		Spec.DefaultInsideCss = FVector2D(330.0, 291.0);
		Spec.DefaultPlace = FVector2D(1.0, 0.5);
		return Spec;
	}

	void OpenPieces()
	{
		using namespace PersonalUIHud;
		FHudState& S = Hud();
		SyncCharacter();
		// After-merge build 2: the character's form; its saved size is in that form (SetVitalsForm and SyncCharacter keep it so).
		const EVitalsForm Form = VitalsForm();
		S.FormShown = Form;
		PersonalUIWindows::Open(VitalsSpec(Form), SNew(SPersonalUIVitals).Form(Form));
		if (!PersonalUIWindows::IsOpen(StatusId))
		{
			PersonalUIWindows::Open(StatusSpec(), SNew(SPersonalUIStatusBar));
		}
		S.bPiecesOpen = true;
		PersonalUIWindows::Save();
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// personal.UI.Hud

namespace PersonalUIHudConsole
{
	/**
	 * Run helper: an object's middle on the screen (desktop pixels), for a real pointer over it: the player itself (self), the nearest
	 * creature that is not a player (creature), the nearest item lying on the ground (item), or a guid in hex. False when none is in view.
	 */
	bool ObjectPoint(const FString& What, FVector2D& OutAbsolute, FString& OutName)
	{
		UACEClientSubsystem* C = PersonalUIHud::Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
		UWorld* World = PC ? PC->GetWorld() : nullptr;
		if (!World)
		{
			return false;
		}
		const int32 Self = C->GetPlayerGuid();
		const AACEWorldEntityActor* SelfActor = PersonalCreatureWatch::FindActor(World, Self);
		const FVector From = SelfActor ? SelfActor->GetActorLocation() : FVector::ZeroVector;
		int32 Guid = 0;
		const FString W = What.ToLower();
		if (W == TEXT("self"))
		{
			Guid = Self;
		}
		else if (W == TEXT("creature") || W == TEXT("item"))
		{
			double Best = TNumericLimits<double>::Max();
			for (const FACEWorldObject& O : C->GetWorldObjects())
			{
				const bool bCreature = (O.ItemType & 0x10) != 0;
				const bool bWanted = W == TEXT("creature") ? bCreature && !O.bIsPlayer && O.Guid != Self
					: !bCreature && !O.bIsPlayer && O.ContainerId == 0 && O.WielderId == 0 && O.bHasPosition;
				const AACEWorldEntityActor* A = bWanted ? PersonalCreatureWatch::FindActor(World, O.Guid) : nullptr;
				if (!A)
				{
					continue;
				}
				FVector2D Px;
				if (!PC->ProjectWorldLocationToScreen(A->GetActorLocation(), Px, true))
				{
					continue;
				}
				const double D = FVector::Dist(A->GetActorLocation(), From);
				if (D < Best)
				{
					Best = D;
					Guid = O.Guid;
				}
			}
		}
		else
		{
			Guid = int32(FParse::HexNumber(*What));
		}
		AActor* Actor = Guid ? PersonalCreatureWatch::FindActor(World, Guid) : nullptr;
		if (!Actor && Guid == Self)
		{
			// The player is the controller's pawn (not in the presenter's index).
			Actor = PC->GetPawn();
		}
		if (!Actor)
		{
			return false;
		}
		FVector Point = Actor->GetActorLocation() + FVector(0.0, 0.0, 30.0);
		FBox Visual(ForceInit);
		if (const UACECharacterAppearanceComponent* Appearance = Actor->FindComponentByClass<UACECharacterAppearanceComponent>(); Appearance && Appearance->GetVisualWorldBounds(Visual))
		{
			Point = Visual.GetCenter();
		}
		else
		{
			const FBox Bounds = Actor->GetComponentsBoundingBox(true);
			if (Bounds.IsValid)
			{
				Point = Bounds.GetCenter();
			}
		}
		FVector2D Px;
		if (!PC->ProjectWorldLocationToScreen(Point, Px, true))
		{
			return false;
		}
		const UGameViewportClient* GVC = World->GetGameViewport();
		const TSharedPtr<SViewport> ViewportWidget = GVC ? GVC->GetGameViewportWidget() : nullptr;
		if (!ViewportWidget)
		{
			return false;
		}
		const FGeometry& G = ViewportWidget->GetCachedGeometry();
		OutAbsolute = FVector2D(G.LocalToAbsolute(FVector2D(Px) / (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f)));
		FACEWorldObject Obj;
		C->GetWorldObject(Guid, Obj);
		OutName = FString::Printf(TEXT("0x%08X '%s'"), uint32(Guid), *Obj.Name);
		return true;
	}

	static FAutoConsoleCommand Command(
		TEXT("personal.UI.Hud"),
		TEXT("New interface, stage F: the pieces during play. No argument: their state in the log. vertical 0|1 (the vitals' saved form: vertical or horizontal, stacked or not kept); ")
		TEXT("length <css px> (the vitals' length); vitals <length> <vial height> (13 to 25); numbers (a click on the vitals); click <indicator> (link, beneficial, harmful, vitae, burden, ")
		TEXT("chess, logoff: a click on the status bar's button); effects beneficial|harmful|close; select <row> (an effects row, 0 the first); effectsrows (each row's shown time text; automation build B tabs); ")
		TEXT("link (the link status window); notice <text> (retail's notice path); where <piece> (vitals | status <indicator> | effects row <n> | ")
		TEXT("effects close | link close | question <button>: the piece's middle in desktop pixels, for a real click; vitals left|right|top|bottom: ")
		TEXT("a point on that edge, for a real drag; vitals topleft|topright|bottomleft|bottomright: a corner | object self|creature|item|<hex id>: its middle on the screen); selectself (the player selected); ")
		TEXT("nearstatus (the vitals 5 css px left of the status bar); reset (forgets this character's places: the retail pieces' places again); ")
		TEXT("uilock 0|1 (test runs: the client's UI lock, as retail's Lock UI button sets it); where packclose [n] (the main pack window's Close ")
		TEXT("button, or that of the nth pack of its packs row); where packrow <n> | packslot <n> | packedge right|bottom|corner | packhead (the main pack window's pieces); ")
		TEXT("where packwinlast <n> (the last item's slot in the window of the nth pack of its row); ")
		TEXT("form <name> (after-merge build 3: the vitals' form: horizontal stacked | horizontal row | vertical stacked | vertical column); ")
		TEXT("where button 1|2 (the vitals' first or second button, shown with Quick-show)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			using namespace PersonalUIHud;
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			if (Verb == TEXT("uilock") && Args.Num() > 1)
			{
				// 2026-11-29, test runs: the UI unlocked for real drags on the pieces (retail's own lock; saved as retail saves it).
				UACEUIElementManager* Manager = Client() ? Client()->GetUIElementManager() : nullptr;
				if (Manager)
				{
					Manager->SetUiLocked(FCString::Atoi(*Args[1]) != 0);
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Hud UI lock (console): %s"), !Manager ? TEXT("no client") : Manager->IsUiLocked() ? TEXT("locked") : TEXT("unlocked"));
				return;
			}
			auto Indicator = [](const FString& Name)
			{
				for (int32 I = 0; I < NumIndicators; ++I)
				{
					if (Name.Equals(IndicatorSymbol(EIndicator(I)), ESearchCase::IgnoreCase))
					{
						return EIndicator(I);
					}
				}
				return EIndicator::Count;
			};
			auto Abs = [](const TSharedPtr<SWidget>& W, FVector2D& Out)
			{
				if (!W)
				{
					return false;
				}
				const FGeometry& G = W->GetCachedGeometry();
				if (G.GetLocalSize().X <= 0.f)
				{
					return false;
				}
				Out = FVector2D(G.LocalToAbsolute(G.GetLocalSize() * 0.5f));
				return true;
			};
			if (Verb == TEXT("vertical") && Args.Num() > 1)
			{
				SetVertical(FCString::Atoi(*Args[1]) != 0);
			}
			else if (Verb == TEXT("form") && Args.Num() > 1)
			{
				// After-merge build 3, for the check screening: the vitals' form by its name (its words, as FormName gives them).
				const FString Name = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")).ToLower();
				EVitalsForm Form;
				if (FormFromName(Name, Form))
				{
					SetVitalsForm(Form, TEXT("console"));
				}
				else
				{
					Log(FString::Printf(TEXT("form '%s': not a form (horizontal stacked, horizontal row, vertical stacked, vertical column)"), *Name));
				}
			}
			else if (Verb == TEXT("length") && Args.Num() > 1)
			{
				SetVitalsLengthCss(FCString::Atof(*Args[1]));
			}
			else if (Verb == TEXT("vitals") && Args.Num() > 1)
			{
				// HUD sizes: personal.UI.Hud vitals <length> <vial height> (the height kept when left out).
				SetVitalsSize(FCString::Atof(*Args[1]), Args.Num() > 2 ? FCString::Atoi(*Args[2]) : VitalsVialCss());
			}
			else if (Verb == TEXT("numbers"))
			{
				ClickVitals(TEXT("console"));
			}
			else if (Verb == TEXT("click") && Args.Num() > 1 && Indicator(Args[1]) != EIndicator::Count)
			{
				ClickIndicator(Indicator(Args[1]), TEXT("console"));
			}
			else if (Verb == TEXT("effects") && Args.Num() > 1)
			{
				const FString L = Args[1].ToLower();
				if (L == TEXT("close"))
				{
					CloseEffects(TEXT("console"));
				}
				else
				{
					ToggleEffects(L == TEXT("harmful") ? EEffects::Harmful : EEffects::Beneficial, TEXT("console"));
				}
			}
			else if (Verb == TEXT("select") && Args.Num() > 1)
			{
				const TArray<FEffectRow> Rows = EffectRows(Enchantments(), ShownEffects(), [](int32 Id) { return SpellName(Id); }, FPlatformTime::Seconds(), false);
				const int32 N = FCString::Atoi(*Args[1]);
				SelectSpell(Rows.IsValidIndex(N) ? Rows[N].SpellId : 0, TEXT("console"));
			}
			else if (Verb == TEXT("effectsrows"))
			{
				// Automation build B tabs, for a test run: each row of the effects window with the time text it shows, and how often a row's
				// time text has been built.
				const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(EffectsId);
				const TSharedPtr<SPersonalUIEffects> E = W ? SPersonalUIEffects::FindIn(W->GetContent()) : nullptr;
				TArray<FString> Parts;
				for (const FEffectRow& R : E ? E->GetRows() : TArray<FEffectRow>())
				{
					Parts.Add(FString::Printf(TEXT("%s = %s"), *R.Name, R.Time.IsEmpty() ? TEXT("(none)") : *E->TimeTextOf(R.SpellId).ToString()));
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Hud effects rows: %s; %d rows, times %s, %d time texts built: %s"), E ? TEXT("open") : TEXT("no effects window"), Parts.Num(),
					ShowTimes() ? TEXT("shown") : TEXT("off"), E ? E->GetTimeTextBuilds() : 0, *FString::Join(Parts, TEXT("; ")));
				return;
			}
			else if (Verb == TEXT("watch"))
			{
				// Automation build 3 step A: personal.UI.Hud watch <frames>: the effects description's widest line on each frame after the next change.
				const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(EffectsId);
				const TSharedPtr<SPersonalUIEffects> E = W ? SPersonalUIEffects::FindIn(W->GetContent()) : nullptr;
				if (E)
				{
					E->WatchDescription(Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 5);
				}
				else
				{
					Log(TEXT("effects description watch: the effects window is not open"));
				}
			}
			else if (Verb == TEXT("link"))
			{
				ToggleLink(TEXT("console"));
			}
			else if (Verb == TEXT("notice") && Args.Num() > 1)
			{
				FString Text;
				for (int32 I = 1; I < Args.Num(); ++I)
				{
					Text += (I > 1 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				FPersonalNewInterface::ShowRetailNotice(Binder(), Text);
			}
			else if (Verb == TEXT("nearstatus"))
			{
				// Run helper: the vitals' window 5 css px left of the status bar, lined up with its top (not snapped), for a real drag that
				// snaps them together.
				FPersonalUIDesk& D = PersonalUIWindows::Desk();
				if (D.IsOpen(VitalsId) && D.IsOpen(StatusId))
				{
					const FIntRect S = D.Rect(StatusId), V = D.Rect(VitalsId);
					D.MoveTo(VitalsId, FIntPoint(S.Min.X - V.Width() - PersonalUISizes::CssPx(5.f, D.GetStep()), S.Min.Y));
					Log(FString::Printf(TEXT("vitals near the status bar: %s"), *PersonalUIWindows::Describe(VitalsId)));
				}
			}
			else if (Verb == TEXT("selectself"))
			{
				// Run helper: the player selected (as Select Yourself does), so the target bar's glass appraises the player.
				if (UACEClientSubsystem* C = Client())
				{
					C->SelectObject(C->GetPlayerGuid());
				}
			}
			else if (Verb == TEXT("reset"))
			{
				using namespace PersonalUIHudData;
				FHudState& S = Hud();
				S.Characters.Remove(S.Current);
				const FString Key = S.Current;
				S.Current.Reset();
				for (const TCHAR* Id : WindowIds())
				{
					PersonalUIWindows::Desk().SetSaved(Id, nullptr);
				}
				SaveFile();
				SyncCharacter();
				Log(FString::Printf(TEXT("places of '%s' forgotten"), *Key));
			}
			else if (Verb == TEXT("where") && Args.Num() > 1)
			{
				const FString What = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
				FVector2D At = FVector2D::ZeroVector;
				bool bFound = false;
				const FString P = Args[1].ToLower();
				if (P == TEXT("vitals"))
				{
					bFound = Abs(PersonalUIWindows::Find(VitalsId), At);
					// where vitals left|right|top|bottom: a point on that edge's sizing band (2 css px in), for a real drag.
					const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(VitalsId);
					if (bFound && W && Args.Num() > 2)
					{
						const FGeometry& G = W->GetCachedGeometry();
						const FVector2D Size = FVector2D(G.GetLocalSize());
						const float In = 2.f * float(PersonalUIScale::Step()) / 100.f / (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f);
						const FString Edge = Args[2].ToLower();
						const bool bL = Edge.Contains(TEXT("left")), bR = Edge.Contains(TEXT("right")), bT = Edge.StartsWith(TEXT("top")), bB = Edge.StartsWith(TEXT("bottom"));
						const FVector2D Local(bL ? In : bR ? Size.X - In : Size.X / 2.0, bT ? In : bB ? Size.Y - In : Size.Y / 2.0);
						At = FVector2D(G.LocalToAbsolute(Local));
					}
				}
				else if (P == TEXT("button") && Args.Num() > 2)
				{
					// After-merge build 3, for the check screening: the vitals' button 1 (Change Orientation) or 2 (Split or Stack).
					const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(VitalsId);
					const TSharedPtr<SPersonalUIVitals> V = W ? SPersonalUIVitals::FindIn(W->GetContent()) : nullptr;
					const int32 N = FCString::Atoi(*Args[2]);
					bFound = V && (N == 1 || N == 2) && Abs(V->GetButton(N - 1), At);
				}
				else if (P == TEXT("packclose"))
				{
					// 2026-11-29, test runs: the main pack's pack window's Close button, for a real click. 2026-11-30: packclose <n>: the
					// Close button of the window of the nth pack of the main pack window's packs row.
					const int32 Guid = Args.Num() > 2 ? [&Args]
					{
						const TSharedPtr<SPersonalUIPackWindow> Main = PersonalUIPackWindows::Find(PersonalUIBackpack::Current().PlayerGuid);
						return Main ? Main->GetRowPack(FCString::Atoi(*Args[2]) - 1) : 0;
					}() : PersonalUIBackpack::Current().PlayerGuid;
					const TSharedPtr<SPersonalUIPackWindow> Pack = PersonalUIPackWindows::Find(Guid);
					bFound = Pack && Abs(Pack->GetCloseButton(), At);
				}
				else if (P == TEXT("packwinlast") && Args.Num() > 2)
				{
					// 2026-11-30, test runs: the last item's slot in the window of the nth pack of the main pack window's packs row (to drag an
					// item back where it came from).
					const TSharedPtr<SPersonalUIPackWindow> Main = PersonalUIPackWindows::Find(PersonalUIBackpack::Current().PlayerGuid);
					const int32 Guid = Main ? Main->GetRowPack(FCString::Atoi(*Args[2]) - 1) : 0;
					const TSharedPtr<SPersonalUIPackWindow> Pack = PersonalUIPackWindows::Find(Guid);
					const FPersonalUIBackpackPack* Shown = PersonalUIBackpack::Current().FindPack(Guid);
					bFound = Pack && Shown && Shown->Items.Num() > 0 && Abs(Pack->GetSlot(Shown->Items.Num() - 1), At);
				}
				else if (P == TEXT("packrow") || P == TEXT("packslot") || P == TEXT("packedge") || P == TEXT("packhead"))
				{
					// 2026-11-30, test runs: the main pack window's pieces for real clicks and drags: packrow <n> (the nth place of the packs
					// row), packslot <n> (its nth item slot), packedge right|bottom|corner (2 css px in from that edge, where a sizable
					// window's resize band is), packhead (the head's empty part, between the name and Pin).
					const TSharedPtr<SPersonalUIPackWindow> Main = PersonalUIPackWindows::Find(PersonalUIBackpack::Current().PlayerGuid);
					const int32 N = Args.Num() > 2 ? FCString::Atoi(*Args[2]) - 1 : 0;
					if (Main && P == TEXT("packrow"))
					{
						bFound = Abs(Main->GetRowPlace(N), At);
					}
					else if (Main && P == TEXT("packslot"))
					{
						bFound = Abs(Main->GetSlot(N), At);
					}
					else if (Main && P == TEXT("packhead"))
					{
						// A free place of the head: one button's width left of Close (2026-11-30: the window has no Pin).
					const FGeometry& G = Main->GetCloseButton()->GetCachedGeometry();
						bFound = G.GetLocalSize().X > 0.f;
						At = FVector2D(G.LocalToAbsolute(FVector2D(-G.GetLocalSize().X, G.GetLocalSize().Y * 0.5f)));
					}
					else if (Main)
					{
						const FGeometry& G = Main->GetCachedGeometry();
						const FVector2D Size = FVector2D(G.GetLocalSize());
						const float In = 2.f * float(PersonalUIScale::Step()) / 100.f / (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f);
						const FString Edge = Args.Num() > 2 ? Args[2].ToLower() : FString(TEXT("right"));
						const bool bR = Edge != TEXT("bottom"), bB = Edge != TEXT("right");
						bFound = Size.X > 0.0;
						At = FVector2D(G.LocalToAbsolute(FVector2D(bR ? Size.X - In : Size.X / 2.0, bB ? Size.Y - In : Size.Y / 2.0)));
					}
				}
				else if (P == TEXT("status") && Args.Num() > 2 && Indicator(Args[2]) != EIndicator::Count)
				{
					const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(StatusId);
					const TSharedPtr<SPersonalUIStatusBar> Bar = W ? StaticCastSharedPtr<SPersonalUIStatusBar>(SPersonalUIStatusBar::FindIn(W->GetContent())) : nullptr;
					bFound = Bar && Abs(Bar->GetButton(Indicator(Args[2])), At);
				}
				else if (P == TEXT("effects") && Args.Num() > 2)
				{
					const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(EffectsId);
					if (Args[2].ToLower() == TEXT("close"))
					{
						bFound = W && W->GetWindow() && Abs(StaticCastSharedPtr<SWidget>(W->GetWindow()->GetCloseButton()), At);
					}
					else if (Args.Num() > 3)
					{
						const TSharedPtr<SPersonalUIEffects> E = W ? SPersonalUIEffects::FindIn(W->GetContent()) : nullptr;
						bFound = E && Abs(E->GetRow(FCString::Atoi(*Args[3])), At);
					}
				}
				else if (P == TEXT("link") && Args.Num() > 2)
				{
					const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(LinkId);
					bFound = W && W->GetWindow() && Abs(StaticCastSharedPtr<SWidget>(W->GetWindow()->GetCloseButton()), At);
				}
				else if (P == TEXT("check") && Args.Num() > 2)
				{
					// where check <label>: a Settings page's toggle (Snap Windows), for a real click.
					const FString Label = FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" "));
					for (const TSharedRef<SPersonalUISettingsPage>& Page : PersonalUISettings::Pages())
					{
						if (const TSharedPtr<SPersonalUICheck> Check = Page->GetCheck(Label); Check && Abs(Check, At))
						{
							bFound = true;
							break;
						}
					}
				}
				else if (P == TEXT("object") && Args.Num() > 2)
				{
					FString Name;
					bFound = ObjectPoint(Args[2], At, Name);
					if (bFound)
					{
						Log(FString::Printf(TEXT("object %s on the screen"), *Name));
					}
				}
				else if (P == TEXT("question") && Args.Num() > 2)
				{
					const TSharedPtr<SPersonalUIConfirm> Q = PersonalUIQuestion::Current();
					const int32 Index = Q ? Q->GetForm().ShownButtons().IndexOfByPredicate([&Args](const FString& B) { return B.Equals(FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")), ESearchCase::IgnoreCase); }) : INDEX_NONE;
					bFound = Q && Q->GetButtons().IsValidIndex(Index) && Abs(StaticCastSharedPtr<SWidget>(Q->GetButtons()[Index]), At);
				}
				Log(bFound ? FString::Printf(TEXT("where %s = %d %d"), *What, FMath::RoundToInt(At.X), FMath::RoundToInt(At.Y)) : FString::Printf(TEXT("where %s = none"), *What));
				return;
			}
			Log(Describe());
		}));
}
