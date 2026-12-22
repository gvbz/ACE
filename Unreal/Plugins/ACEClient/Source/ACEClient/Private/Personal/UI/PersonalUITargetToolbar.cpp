#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIResourceResolver.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

// The helpers below are used inside each function (a file-wide using would reach the files a unity build puts after this one).

namespace PersonalUITargetToolbarData
{
	int32 TtCss(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** A piece's texture size at a step from the manifest (the image's whole size, its pad included). */
	FIntPoint TtPieceSize(FName Piece, int32 Step, FIntPoint Fallback)
	{
		// The size drawn at any step from 80 to 120 (a resampled piece's between the made steps).
		const FIntPoint Size = FPersonalUIStyle::Get().ManifestSizeAt(Piece, Step);
		return Size.X > 0 ? Size : Fallback;
	}

	/** The name: bold serif 12/16. */
	PersonalUIFonts::FSpec TtNameSpec()
	{
		return {true, 12.f, 16.f, 0.f};
	}

	/** Retail's drag-over picture on its toolbar bag (BigBackpack_Icon_DragAccept's DropIn state, 0x060011F7). */
	constexpr uint32 TtDragOverDid = 0x060011F7u;

	struct FTtState
	{
		const PersonalUITargetToolbar::FEnv* TestEnv = nullptr;
		PersonalUITargetToolbar::FEnv Live;
		bool bLiveMade = false;
		int32 ToolbarId = 0;
		int32 SpellBarId = 0;
		/** The retail spell bar was shown when the new interface hid it (magic mode); it is shown again when the interface goes. */
		bool bSpellBarHidden = false;
		TStrongObjectPtr<UTexture2D> DragOverTexture;
		FSlateBrush DragOverBrush;
		bool bDragOverTried = false;
	};

	FTtState& TtState()
	{
		static FTtState S;
		return S;
	}

	const FSlateBrush* TtDragOverBrush()
	{
		FTtState& S = TtState();
		if (!S.bDragOverTried)
		{
			UACEClientSubsystem* C = PersonalUITargetBar::Client();
			UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
			if (UTexture2D* T = R ? R->ResolveIconTexture(TtDragOverDid) : nullptr)
			{
				S.bDragOverTried = true;
				S.DragOverTexture.Reset(T);
				S.DragOverBrush.SetResourceObject(T);
				S.DragOverBrush.DrawAs = ESlateBrushDrawType::Image;
				S.DragOverBrush.Tiling = ESlateBrushTileType::NoTile;
				S.DragOverBrush.ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
			}
		}
		return S.DragOverTexture ? &S.DragOverBrush : nullptr;
	}

	void TtLog(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: target bar %s"), *Text);
	}

	int32 TtSectionIndex(int32 Gem)
	{
		return PersonalUIMenu::FindSection(PersonalUITargetToolbar::GemSection(Gem));
	}

	/** The front-most open main menu window that shows the gem's section (empty: none). */
	FString TtWindowOfSection(int32 Section)
	{
		const TArray<FString> Open = PersonalUIMenu::OpenWindows();
		for (int32 I = Open.Num() - 1; I >= 0; --I)
		{
			if (PersonalUIMenu::IsOpen(Open[I]) && PersonalUIMenu::SectionOf(Open[I]) == Section)
			{
				return Open[I];
			}
		}
		return FString();
	}
}

namespace PersonalUITargetToolbar
{
FVector2D TipOffsetPx(int32 Step)
{
	return PersonalUITipPlace::OffsetPx(Step);
}

FVector2D TipPlace(FVector2D Pointer, FVector2D Size, const FSlateRect& Bounds, int32 Step)
{
	return SPersonalUIPopupAnchor::Place(Pointer + TipOffsetPx(Step), Size, Bounds, false);
}

EPart GemPart(int32 Gem)
{
	using namespace PersonalUITargetToolbarData;
	return Gem >= 0 && Gem < NumGems ? EPart(uint8(EPart::Gem0) + Gem) : EPart::None;
}

int32 GemOf(EPart Part)
{
	using namespace PersonalUITargetToolbarData;
	return Part >= EPart::Gem0 && Part <= EPart::Gem5 ? int32(uint8(Part) - uint8(EPart::Gem0)) : INDEX_NONE;
}

const TCHAR* PartName(EPart Part)
{
	using namespace PersonalUITargetToolbarData;
	switch (Part)
	{
	case EPart::Stance: return TEXT("stance");
	case EPart::Pack: return TEXT("pack");
	case EPart::Use: return TEXT("use");
	case EPart::Examine: return TEXT("examine");
	case EPart::None: return TEXT("none");
	// After-merge build 3: the Shortcut Menu's gem is shortcutmenu on the console (personal.UI.Toolbar click shortcutmenu).
	default: return GemOf(Part) == ShortcutMenuGem ? TEXT("shortcutmenu") : GemSection(GemOf(Part));
	}
}

const TCHAR* GemSection(int32 Gem)
{
	using namespace PersonalUITargetToolbarData;
	static const TCHAR* Names[NumGems] = {TEXT("Community"), TEXT("Spells"), TEXT("Character"), TEXT("Shortcut Menu"), TEXT("World"), TEXT("Settings")};
	return Gem >= 0 && Gem < NumGems ? Names[Gem] : TEXT("");
}

const TCHAR* GemRetailPage(int32 Gem)
{
	using namespace PersonalUITargetToolbarData;
	// The retail toolbar's panel buttons (ACEUIGameplayBinder.cpp HandleNamedClick): Social, Magic, Skills, World, Options. After-merge
	// build 3: the fourth gem is the Shortcut Menu's, no retail page (Quests opens from its tab and its key commands).
	static const TCHAR* Pages[NumGems] = {TEXT("SocialPanel_Field"), TEXT("SpellManagementPanel_Field"), TEXT("SkillManagementPanel_Field"),
		TEXT(""), TEXT("WorldPanel_Field"), TEXT("OptionsPanel_Field")};
	return Gem >= 0 && Gem < NumGems ? Pages[Gem] : TEXT("");
}

const TCHAR* GemSymbol(int32 Gem)
{
	using namespace PersonalUITargetToolbarData;
	static const TCHAR* Symbols[NumGems] = {TEXT("community"), TEXT("spells"), TEXT("character"), TEXT("shortcut_menu"), TEXT("world"), TEXT("settings")};
	return Gem >= 0 && Gem < NumGems ? Symbols[Gem] : TEXT("");
}

FLayoutPx Layout(int32 Step)
{
	using namespace PersonalUITargetToolbarData;
	FLayoutPx L;
	auto C = [Step](float Css) { return TtCss(Css, Step); };
	// The ground is one picture of the whole inside: its size at the step is the inside's.
	// 2026-11-29 (gvbz): the gold frame is gone. The box is 350 by 69 (an 8-slot pack window's width), the pack window's thin line and the
	// dark edge around it, outside the box (1 css px each), drawn solid at every opacity.
	const FIntPoint Ground = TtPieceSize(TEXT("toolbar_ground_peace_closed"), Step, FIntPoint(C(350.f), C(69.f)));
	L.Frame = 2 * PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step);
	const int32 F = L.Frame;
	L.Size = Ground + FIntPoint(2 * F, 2 * F);
	L.Ground = FIntRect(FIntPoint(F, F), FIntPoint(F, F) + Ground);
	// The middle from 65, 210 wide; click areas on the ground: the stance picture left of it, the pack right of it, the full height.
	const int32 Mid = F + C(65.f);
	L.Stance = FIntRect(F, F, Mid, F + Ground.Y);
	L.Pack = FIntRect(Mid + C(210.f), F, F + Ground.X, F + Ground.Y);
	const FIntPoint Hand = TtPieceSize(TEXT("toolbar_use"), Step, FIntPoint(C(23.f), C(31.f)));
	const FIntPoint Glass = TtPieceSize(TEXT("toolbar_examine"), Step, FIntPoint(C(22.f), C(31.f)));
	// From the middle's left: the hand at 0, 38; the glass at 188, 36; six gems of 26, 6 apart, from 12, 6 down.
	L.Use = FIntRect(FIntPoint(Mid, F + C(38.f)), FIntPoint(Mid, F + C(38.f)) + Hand);
	L.Examine = FIntRect(FIntPoint(Mid + C(188.f), F + C(36.f)), FIntPoint(Mid + C(188.f), F + C(36.f)) + Glass);
	for (int32 I = 0; I < NumGems; ++I)
	{
		const FIntPoint At(Mid + C(12.f + 32.f * I), F + C(6.f));
		L.Gems[I] = FIntRect(At, At + FIntPoint(C(26.f), C(26.f)));
	}
	// The name and the meter from 27, 157 wide: the name's line at 36 (42 with no meter), the meter at 52, 11 high.
	L.NameWithMeter = FIntRect(Mid + C(27.f), F + C(36.f), Mid + C(27.f) + C(157.f), F + C(36.f) + C(16.f));
	L.NameAlone = FIntRect(Mid + C(27.f), F + C(42.f), Mid + C(27.f) + C(157.f), F + C(42.f) + C(16.f));
	L.Meter = FIntRect(FIntPoint(Mid + C(27.f), F + C(52.f)), FIntPoint(Mid + C(27.f), F + C(52.f)) + FIntPoint(C(157.f), C(11.f)));
	// Retail's count on its missile button: centered on the stance picture, 5 above the ground's bottom.
	L.Ammo = FIntRect(F, F + Ground.Y - C(5.f) - C(16.f), Mid, F + Ground.Y - C(5.f));
	// Retail's drag-over picture over the bag's top right (38 by 38 at 100%).
	L.DragOver = FIntRect(FIntPoint(F + Ground.X - C(38.f), F), FIntPoint(F + Ground.X, F + C(38.f)));
	return L;
}

TArray<FIntRect> SolidGroundParts(const FLayoutPx& L, int32 Step)
{
	using namespace PersonalUITargetToolbarData;
	// The ground's gold lines are 5 css px at the top and the bottom (measured in the baked pictures at every step).
	// Run 2 (2026-11-29): only the two gold lines stay solid, across the whole ground; the stance picture and the bag fade with it.
	const int32 Line = TtCss(5.f, Step);
	return {FIntRect(L.Ground.Min.X, L.Ground.Min.Y, L.Ground.Max.X, L.Ground.Min.Y + Line), FIntRect(L.Ground.Min.X, L.Ground.Max.Y - Line, L.Ground.Max.X, L.Ground.Max.Y)};
}

FIntPoint SizePx(int32 Step)
{
	using namespace PersonalUITargetToolbarData;
	return Layout(Step).Size;
}

FIntRect PartRect(const FLayoutPx& L, EPart Part)
{
	using namespace PersonalUITargetToolbarData;
	switch (Part)
	{
	case EPart::Stance: return L.Stance;
	case EPart::Pack: return L.Pack;
	case EPart::Use: return L.Use;
	case EPart::Examine: return L.Examine;
	case EPart::None: return FIntRect();
	default: return L.Gems[GemOf(Part)];
	}
}

EPart PartAt(const FLayoutPx& L, FIntPoint P)
{
	using namespace PersonalUITargetToolbarData;
	auto In = [&P](const FIntRect& R) { return P.X >= R.Min.X && P.Y >= R.Min.Y && P.X < R.Max.X && P.Y < R.Max.Y; };
	// Front to back: the gems, the hand and the glass, then the ground's areas.
	for (int32 I = 0; I < NumGems; ++I)
	{
		if (In(L.Gems[I]))
		{
			return GemPart(I);
		}
	}
	if (In(L.Use))
	{
		return EPart::Use;
	}
	if (In(L.Examine))
	{
		return EPart::Examine;
	}
	if (In(L.Stance))
	{
		return EPart::Stance;
	}
	if (In(L.Pack))
	{
		return EPart::Pack;
	}
	return EPart::None;
}

FName GroundName(int32 Mode, bool bPressed, bool bOpen)
{
	using namespace PersonalUITargetToolbarData;
	const TCHAR* Stance = Mode == int32(ACECombatMode::Melee) ? TEXT("melee")
		: Mode == int32(ACECombatMode::Missile) ? TEXT("missile")
		: Mode == int32(ACECombatMode::Magic) ? TEXT("magic")
		: TEXT("peace");
	return FName(FString::Printf(TEXT("toolbar_ground_%s%s_%s"), Stance, bPressed ? TEXT("_pressed") : TEXT(""), bOpen ? TEXT("open") : TEXT("closed")));
}

FName GemBodyName(bool bOn, EPersonalUIPressLook Look, bool bEnabled)
{
	using namespace PersonalUITargetToolbarData;
	// As the other gems (SPersonalUIGem::BodyName), in the xs size.
	const TCHAR* Name = !bEnabled ? TEXT("disabled")
		: Look == EPersonalUIPressLook::Held ? (bOn ? TEXT("on_held") : TEXT("held"))
		: Look == EPersonalUIPressLook::Hover ? (bOn ? TEXT("on_hover") : TEXT("off_hover"))
		: (bOn ? TEXT("on") : TEXT("off"));
	return FName(FString(TEXT("gem_xs_")) + Name);
}

FName GemSymbolName(int32 Gem, bool bOnSymbol)
{
	using namespace PersonalUITargetToolbarData;
	return FName(FString::Printf(TEXT("sym_%s_xs_%s"), GemSymbol(Gem), bOnSymbol ? TEXT("on") : TEXT("off")));
}

// ---------------------------------------------------------------------------------------------------------------------------
// The env

UACEUIGameplayBinder* Binder()
{
	using namespace PersonalUITargetToolbarData;
	UACEClientSubsystem* C = PersonalUITargetBar::Client();
	const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
	AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
	return PC ? PC->GetActionDeckBinder() : nullptr;
}

FEnv LiveEnv()
{
	using namespace PersonalUITargetToolbarData;
	FEnv E;
	E.CombatMode = [] { return FPersonalNewInterface::CombatModeOf(Binder()); };
	E.Ammo = [] { return FPersonalNewInterface::AmmoCount(Binder()); };
	// 2026-11-29 (gvbz): the pack picture is the main pack's pack window: open exactly while that window is open.
	E.IsPackOpen = [] { return PersonalUIPackWindows::IsOpen(PersonalUIBackpack::Current().PlayerGuid); };
	// After-merge build 3: the Shortcut Menu's gem: on while the menu is shown, always available.
	E.IsSectionOpen = [](int32 Gem) { return Gem == ShortcutMenuGem ? PersonalUIShortcutBars::IsMenuShown() : !TtWindowOfSection(TtSectionIndex(Gem)).IsEmpty(); };
	E.IsGemEnabled = [](int32 Gem) { return Gem == ShortcutMenuGem || FPersonalNewInterface::HasPageTakeover(GemRetailPage(Gem)); };
	E.ClickStance = [] { FPersonalNewInterface::ClickStance(Binder()); };
	E.ClickPack = []
	{
		// 2026-11-29 (gvbz): opens the main pack's pack window (its own place, size and pin as kept), or closes it when open. The
		// Backpack page keeps its key, its tab and its gem.
		const int32 Main = PersonalUIBackpack::Current().PlayerGuid;
		if (PersonalUIPackWindows::IsOpen(Main))
		{
			PersonalUIPackWindows::Close(Main, TEXT("target bar"));
		}
		else
		{
			// The inventory is read only while a page or a pack window is open: read now for the player's id.
			PersonalUIBackpack::ReadIfPossible();
			PersonalUIPackWindows::Open(PersonalUIBackpack::Current().PlayerGuid);
		}
	};
	E.ClickGem = [](int32 Gem)
	{
		if (Gem == ShortcutMenuGem)
		{
			// After-merge build 3: shows and hides the Shortcut Menu.
			PersonalUIShortcutBars::SetMenuShown(!PersonalUIShortcutBars::IsMenuShown(), TEXT("target bar"));
			return;
		}
		// Long check fixes: each gem opens its own window on the page its section last showed, and leaves the others as they
		// are; lit, a press closes the window that shows its section (its own first). The keys never change a gem's window.
		PersonalUIMenu::GemPress(TtSectionIndex(Gem), TEXT("target bar"));
	};
	E.Use = [] { FPersonalNewInterface::UseSelected(Binder()); };
	E.Examine = [] { FPersonalNewInterface::ExamineSelected(Binder()); };
	E.PutInMainPack = [](int32 Item, int32 Amount) { FPersonalNewInterface::PutInMainPack(Binder(), Item, Amount); };
	E.IsDragOverPack = [] { return PersonalUIBackpack::DragTarget().bToolbar; };
	return E;
}

void SetEnvForTests(const FEnv* InEnv)
{
	using namespace PersonalUITargetToolbarData;
	TtState().TestEnv = InEnv;
}

const FEnv& Env()
{
	using namespace PersonalUITargetToolbarData;
	FTtState& S = TtState();
	if (S.TestEnv)
	{
		return *S.TestEnv;
	}
	if (!S.bLiveMade)
	{
		S.Live = LiveEnv();
		S.bLiveMade = true;
	}
	return S.Live;
}

int32 CombatMode()
{
	using namespace PersonalUITargetToolbarData;
	return Env().CombatMode ? Env().CombatMode() : int32(ACECombatMode::NonCombat);
}

bool IsPackOpen()
{
	using namespace PersonalUITargetToolbarData;
	return Env().IsPackOpen && Env().IsPackOpen();
}

bool IsSectionOpen(int32 Gem)
{
	using namespace PersonalUITargetToolbarData;
	return Env().IsSectionOpen && Env().IsSectionOpen(Gem);
}

bool IsGemEnabled(int32 Gem)
{
	using namespace PersonalUITargetToolbarData;
	return Env().IsGemEnabled && Env().IsGemEnabled(Gem);
}

EMeter MeterFor(float& OutShare)
{
	using namespace PersonalUITargetToolbarData;
	const FPersonalUITargetSelection Sel = PersonalUITargetBar::Selection();
	OutShare = 0.f;
	if (!Sel.bValid)
	{
		return EMeter::None;
	}
	// As retail's selection field: health first (a creature or a player, after the server's reply), else an owned item's mana
	// (after the item mana reply).
	if (Sel.bShowHealth)
	{
		OutShare = FMath::Clamp(Sel.Health, 0.f, 1.f);
		return EMeter::Health;
	}
	if (Sel.bShowMana)
	{
		OutShare = FMath::Clamp(Sel.Mana, 0.f, 1.f);
		return EMeter::Mana;
	}
	return EMeter::None;
}

void Click(EPart Part)
{
	using namespace PersonalUITargetToolbarData;
	const FEnv& E = Env();
	const int32 Gem = GemOf(Part);
	if (Gem != INDEX_NONE)
	{
		if (!IsGemEnabled(Gem))
		{
			TtLog(FString::Printf(TEXT("gem %s: not available, nothing"), GemSection(Gem)));
			return;
		}
		const bool bWasOpen = IsSectionOpen(Gem);
		if (E.ClickGem)
		{
			E.ClickGem(Gem);
		}
		TtLog(FString::Printf(TEXT("gem %s: %s"), GemSection(Gem), bWasOpen ? TEXT("closed") : TEXT("opened")));
		return;
	}
	switch (Part)
	{
	case EPart::Stance:
		TtLog(FString::Printf(TEXT("stance clicked (mode %d)"), CombatMode()));
		if (E.ClickStance)
		{
			E.ClickStance();
		}
		break;
	case EPart::Pack:
		TtLog(FString::Printf(TEXT("pack clicked (%s)"), IsPackOpen() ? TEXT("open: closes") : TEXT("closed: opens")));
		if (E.ClickPack)
		{
			E.ClickPack();
		}
		break;
	case EPart::Use:
		TtLog(FString::Printf(TEXT("hand clicked (%s)"), PersonalUITargetBar::Selection().bValid ? TEXT("the selection used") : TEXT("nothing selected: the use cursor")));
		if (E.Use)
		{
			E.Use();
		}
		break;
	case EPart::Examine:
		TtLog(FString::Printf(TEXT("glass clicked (%s)"), PersonalUITargetBar::Selection().bValid ? TEXT("the selection examined") : TEXT("nothing selected: the examine cursor")));
		if (E.Examine)
		{
			E.Examine();
		}
		break;
	default:
		break;
	}
}

FSlateRect PackAbsolute()
{
	using namespace PersonalUITargetToolbarData;
	const TSharedPtr<SPersonalUITargetToolbar> W = PersonalUITargetBar::Bar();
	if (!W || !FPersonalNewInterface::IsActive())
	{
		return FSlateRect();
	}
	const FGeometry& G = W->GetTickSpaceGeometry();
	if (G.GetLocalSize().X <= 0.f)
	{
		return FSlateRect();
	}
	const FLayoutPx L = Layout(PersonalUIScale::Step());
	const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
	const FVector2D Min = FVector2D(G.LocalToAbsolute(FVector2D(L.Pack.Min) / Scale));
	const FVector2D Max = FVector2D(G.LocalToAbsolute(FVector2D(L.Pack.Max) / Scale));
	return FSlateRect(Min, Max);
}

bool IsOverPack(FVector2D Absolute)
{
	using namespace PersonalUITargetToolbarData;
	const FSlateRect R = PackAbsolute();
	return R.GetArea() > 0.f && R.ContainsPoint(Absolute);
}

void RegisterReplacedWindows()
{
	using namespace PersonalUITargetToolbarData;
	FTtState& S = TtState();
	if (S.ToolbarId)
	{
		return;
	}
	// The whole retail toolbar with its shortcut rows; the new interface's switch hides it and shows it again when it goes off.
	S.ToolbarId = FPersonalNewInterface::RegisterReplacedWindow(TEXT("RootGameplay_FloatyToolbar_Field"));
	// The retail combat window in every mode: the spell bar in magic mode, and (stage F run 2, 2026-11-29) the melee and missile bar,
	// which the own combat bar replaces (PersonalUIHudCombat.h).
	S.SpellBarId = FPersonalNewInterface::RegisterReplacedWindow(TEXT("RootGameplay_FloatyCombatPanel_Field"));
}

void UnregisterReplacedWindows()
{
	using namespace PersonalUITargetToolbarData;
	FTtState& S = TtState();
	FPersonalNewInterface::Unregister(S.ToolbarId);
	FPersonalNewInterface::Unregister(S.SpellBarId);
	S.ToolbarId = S.SpellBarId = 0;
}

void Tick()
{
	using namespace PersonalUITargetToolbarData;
	FTtState& S = TtState();
	UACEClientSubsystem* C = PersonalUITargetBar::Client();
	UACEUIElementManager* Manager = C ? C->GetUIElementManager() : nullptr;
	UACEUIGameplayBinder* B = Binder();
	if (!Manager || !B)
	{
		S.bSpellBarHidden = false;
		return;
	}
	static const FString Window(TEXT("RootGameplay_FloatyCombatPanel_Field"));
	const TSharedPtr<FACEUIElement> El = Manager->FindElementByName(Window);
	const bool bMagic = FPersonalNewInterface::CombatModeOf(B) == int32(ACECombatMode::Magic);
	if (FPersonalNewInterface::IsActive() && S.SpellBarId)
	{
		// The combat window shown when the new interface came on (the binder shows it only on a change of mode, which the replaced
		// window then keeps hidden). Stage F run 2: in every mode (the own combat bar replaces the melee and missile bar).
		if (El && El->bVisible)
		{
			Manager->SetElementVisibleByName(Window, false);
			S.bSpellBarHidden = bMagic;
			TtLog(bMagic ? TEXT("the retail spell bar hidden (magic mode, the new interface on)") : TEXT("the retail combat bar hidden (the new interface on)"));
		}
		if (!bMagic)
		{
			// Melee and missile: PersonalUIHudCombat shows retail's window again when the new interface goes off.
			S.bSpellBarHidden = false;
		}
		return;
	}
	if (S.bSpellBarHidden)
	{
		S.bSpellBarHidden = false;
		if (bMagic && El && !El->bVisible)
		{
			Manager->SetElementVisibleByName(Window, true);
			TtLog(TEXT("the retail spell bar shown again (the new interface off)"));
		}
	}
}

FString Describe()
{
	using namespace PersonalUITargetToolbarData;
	float Share = 0.f;
	const EMeter M = MeterFor(Share);
	FString Gems;
	for (int32 I = 0; I < NumGems; ++I)
	{
		Gems += FString::Printf(TEXT("%s%s %s"), I ? TEXT(", ") : TEXT(""), GemSection(I), !IsGemEnabled(I) ? TEXT("disabled") : IsSectionOpen(I) ? TEXT("on") : TEXT("off"));
	}
	const TSharedPtr<SPersonalUITargetToolbar> W = PersonalUITargetBar::Bar();
	return FString::Printf(TEXT("ground %s; gems %s; name '%s'; meter %s%s; ammo %d; drag over the pack %s"),
		W ? *W->GetGroundName().ToString() : *GroundName(CombatMode(), false, IsPackOpen()).ToString(), *Gems,
		*PersonalUITargetBar::Selection().Name, M == EMeter::Health ? TEXT("health") : M == EMeter::Mana ? TEXT("mana") : TEXT("none"),
		M != EMeter::None ? *FString::Printf(TEXT(" %.0f%%"), Share * 100.f) : TEXT(""), Env().Ammo ? Env().Ammo() : 0,
		Env().IsDragOverPack && Env().IsDragOverPack() ? TEXT("yes") : TEXT("no"));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The widget

void SPersonalUITargetToolbar::Construct(const FArguments& InArgs)
{
	using namespace PersonalUITargetToolbarData;
	ForcePart = InArgs._ForcePart;
	ForceLook = InArgs._ForceLook;
	SetVisibility(EVisibility::Visible);
	Build();
}

void SPersonalUITargetToolbar::Refresh()
{
	using namespace PersonalUITargetToolbarData;
	Build();
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUITargetToolbar::Build()
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	const int32 Step = PersonalUIScale::Step();
	const FLayoutPx L = Layout(Step);
	const FPersonalUITargetSelection Sel = PersonalUITargetBar::Selection();
	++Builds;
	ShownStep = Step;
	ShownName = Sel.bValid ? Sel.Name : FString();
	Meter = MeterFor(MeterShare);
	BuiltMeter = Meter;
	const TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(L.Size);
	NameBox.Reset();
	NameText.Reset();
	if (!ShownName.IsEmpty())
	{
		// Bold serif 12/16 in ink, a 1 px black shadow below, centered in its box (one line, an ellipsis when too long), the capitals
		// centered on the line box; no line or ground of its own.
		const FIntRect Line = Meter != EMeter::None ? L.NameWithMeter : L.NameAlone;
		const FSlateFontInfo Font = PersonalUIFonts::Font(TtNameSpec());
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(Line.Height()), Font, Step, 1.f);
		const int32 Room = FMath::Max(Line.Height(), Top + PersonalUITextCenter::AscentPx(Font, Step, 1.f) + TtCss(6.f, Step));
		TSharedRef<SBox> Box = SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Top)
			.Padding(0.f, PersonalUIScale::Units(FMath::Max(0, Top)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SAssignNew(NameText, STextBlock)
				.Text(FText::FromString(ShownName))
				.Font(Font)
				.ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
				.ShadowOffset(FVector2D(0.f, 1.f))
				.ShadowColorAndOpacity(FLinearColor::Black)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
		NameBox = Box;
		Canvas->Add(Box, FIntRect(Line.Min, FIntPoint(Line.Max.X, Line.Min.Y + Room)));
	}
	// The ammo count on the missile picture, white, centered, as retail writes it there.
	const int32 Ammo = Env().Ammo ? Env().Ammo() : 0;
	if (Ammo > 0)
	{
		const FSlateFontInfo Font = PersonalUIFonts::Font(TtNameSpec());
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(L.Ammo.Height()), Font, Step, 1.f);
		Canvas->Add(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, Top)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(STextBlock)
				.Text(FText::AsNumber(Ammo))
				.Font(Font)
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.ShadowOffset(FVector2D(1.f, 1.f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			], FIntRect(L.Ammo.Min, FIntPoint(L.Ammo.Max.X, L.Ammo.Max.Y + TtCss(6.f, Step))));
	}
	ShownAmmo = Ammo;
	ChildSlot
	[
		SAssignNew(Anchor, SPersonalUIPopupAnchor)
		[
			PersonalUIHit::Blocker(Canvas)
		]
	];
}

void SPersonalUITargetToolbar::Sync()
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	const FPersonalUITargetSelection Sel = PersonalUITargetBar::Selection();
	const FString Name = Sel.bValid ? Sel.Name : FString();
	float Share = 0.f;
	const EMeter Now = MeterFor(Share);
	const int32 Ammo = Env().Ammo ? Env().Ammo() : 0;
	// The name moves down when the meter goes: built again only when what is shown changes.
	if (Name != ShownName || PersonalUIScale::Step() != ShownStep || (Now == EMeter::None) != (BuiltMeter == EMeter::None) || Ammo != ShownAmmo)
	{
		Build();
	}
	Meter = Now;
	MeterShare = Share;
}

void SPersonalUITargetToolbar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Sync();
	// The tooltip after half a second over a gem, the hand, the glass or the pack picture (not while a part is held or the bar is moved).
	const bool bTipPart = Hover == EPart::Use || Hover == EPart::Examine || Hover == EPart::Pack || GemOf(Hover) != INDEX_NONE;
	if (bTipPart && Held == EPart::None && !bMoving && HoverSince >= 0.0 && InCurrentTime - HoverSince > 0.5 && OpenTip.IsEmpty())
	{
		ShowTipFor(Hover);
		HoverSince = -2.0;
	}
}

FName SPersonalUITargetToolbar::GetGroundName() const
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	return GroundName(CombatMode(), LookOf(EPart::Stance) == EPersonalUIPressLook::Held, IsPackOpen());
}

EPersonalUIPressLook SPersonalUITargetToolbar::LookOf(PersonalUITargetToolbar::EPart Part) const
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	if (ForcePart != EPart::None && ForceLook.IsSet())
	{
		return Part == ForcePart ? ForceLook.GetValue() : EPersonalUIPressLook::Ready;
	}
	const int32 Gem = GemOf(Part);
	if (Gem != INDEX_NONE && !IsGemEnabled(Gem))
	{
		return EPersonalUIPressLook::Ready;
	}
	if (Held == Part)
	{
		return bHeldOver ? EPersonalUIPressLook::Held : EPersonalUIPressLook::Ready;
	}
	return Held == EPart::None && Hover == Part ? EPersonalUIPressLook::Hover : EPersonalUIPressLook::Ready;
}

int32 SPersonalUITargetToolbar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	using namespace PersonalUIControlsData;
	const int32 Step = PersonalUIScale::Step();
	const FLayoutPx L = Layout(Step);
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The pack window's frame around the box (the dark edge, then the thin line; solid at every opacity), then the ground: one picture
	// of the whole box for the stance, held or not, and the pack. Stage E5: Target Bar Opacity fades the ground picture (the stance
	// picture and the bag included); the two gold lines, the frame and everything drawn over the ground stay solid.
	const float GroundAlpha = PersonalUIInterfaceLook::Alpha(PersonalUIInterfaceLook::EOpacity::TargetBar);
	{
		const int32 One = L.Frame / 2;
		// The shared thin border with rounded corners.
		PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(0, 0, Size.X, Size.Y), One, true);
	}
	if (GroundAlpha >= 1.f)
	{
		PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, GetGroundName(), L.Ground.Min.X, L.Ground.Min.Y, L.Ground.Width(), L.Ground.Height());
	}
	else
	{
		PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, GetGroundName(), L.Ground.Min.X, L.Ground.Min.Y, L.Ground.Width(), L.Ground.Height(),
			FLinearColor(1.f, 1.f, 1.f, GroundAlpha));
		const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
		for (const FIntRect& Solid : SolidGroundParts(L, Step))
		{
			const FSlateRect Clip(FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(Solid.Min) / Scale)), FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(Solid.Max) / Scale)));
			OutDrawElements.PushClip(FSlateClippingZone(Clip));
			PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, GetGroundName(), L.Ground.Min.X, L.Ground.Min.Y, L.Ground.Width(), L.Ground.Height());
			OutDrawElements.PopClip();
		}
	}
	// The hand and the glass, over the ground's bottom line.
	const bool bUseHeld = LookOf(EPart::Use) == EPersonalUIPressLook::Held;
	const bool bGlassHeld = LookOf(EPart::Examine) == EPersonalUIPressLook::Held;
	PaintImage(OutDrawElements, LayerId + 2, AllottedGeometry, bUseHeld ? TEXT("toolbar_use_pressed") : TEXT("toolbar_use"), L.Use.Min.X, L.Use.Min.Y, L.Use.Width(), L.Use.Height());
	PaintImage(OutDrawElements, LayerId + 2, AllottedGeometry, bGlassHeld ? TEXT("toolbar_examine_pressed") : TEXT("toolbar_examine"), L.Examine.Min.X, L.Examine.Min.Y, L.Examine.Width(), L.Examine.Height());
	// The gems, in front of the hand and the glass: the body for its state and look, the symbol centered on it (green while on or
	// held, 1 css px lower while held; disabled at half its color).
	for (int32 I = 0; I < NumGems; ++I)
	{
		const EPart Part = GemPart(I);
		const bool bEnabled = IsGemEnabled(I);
		const bool bOn = bEnabled && IsSectionOpen(I);
		const EPersonalUIPressLook Look = LookOf(Part);
		const FIntRect& R = L.Gems[I];
		PaintImage(OutDrawElements, LayerId + 3, AllottedGeometry, GemBodyName(bOn, Look, bEnabled), R.Min.X, R.Min.Y, R.Width(), R.Height());
		const bool bLowered = bEnabled && Look == EPersonalUIPressLook::Held;
		const float Shade = !bEnabled ? 0.5f : bOn && Look == EPersonalUIPressLook::Held ? 0.78f : 1.f;
		const FName Symbol = GemSymbolName(I, bEnabled && (bOn || bLowered));
		PaintImage(OutDrawElements, LayerId + 4, AllottedGeometry, Symbol, R.Min.X, R.Min.Y + (bLowered ? TtCss(1.f, Step) : 0), R.Width(), R.Height(),
			PersonalUIControlsData::Shade(Shade));
	}
	// The meter under the name: empty, then full clipped from the right at the share (a share above 0 keeps one pixel); never stretched.
	if (Meter != EMeter::None)
	{
		const bool bHealth = Meter == EMeter::Health;
		const FName Empty = bHealth ? TEXT("toolbar_meter_health_empty") : TEXT("toolbar_meter_mana_empty");
		const FName Full = bHealth ? TEXT("toolbar_meter_health_full") : TEXT("toolbar_meter_mana_full");
		PaintImage(OutDrawElements, LayerId + 4, AllottedGeometry, Empty, L.Meter.Min.X, L.Meter.Min.Y, L.Meter.Width(), L.Meter.Height());
		const float S = FMath::Clamp(MeterShare, 0.f, 1.f);
		const int32 Shown = S <= 0.f ? 0 : FMath::Clamp(FMath::RoundToInt(L.Meter.Width() * S), 1, L.Meter.Width());
		if (Shown > 0)
		{
			const int32 Pad = FPersonalUIStyle::Get().PadPx(Full);
			const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
			const FSlateRect Clip(FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(L.Meter.Min.X - Pad, L.Meter.Min.Y - Pad) / Scale)),
				FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(L.Meter.Min.X + Shown, L.Meter.Max.Y + Pad) / Scale)));
			OutDrawElements.PushClip(FSlateClippingZone(Clip));
			PaintImage(OutDrawElements, LayerId + 5, AllottedGeometry, Full, L.Meter.Min.X, L.Meter.Min.Y, L.Meter.Width(), L.Meter.Height());
			OutDrawElements.PopClip();
		}
	}
	// Retail's drag-over picture while an item is over the bag.
	const bool bDragOver = (ForcePart == EPart::Pack && ForceLook.IsSet() && ForceLook.GetValue() == EPersonalUIPressLook::Hover)
		|| (Env().IsDragOverPack && Env().IsDragOverPack());
	if (bDragOver)
	{
		if (const FSlateBrush* Brush = TtDragOverBrush())
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4, PersonalUIPaint::Px(AllottedGeometry, float(L.DragOver.Min.X), float(L.DragOver.Min.Y),
				float(L.DragOver.Width()), float(L.DragOver.Height())), Brush);
		}
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 6, InWidgetStyle, bParentEnabled);
}

PersonalUITargetToolbar::EPart SPersonalUITargetToolbar::PartUnder(const FGeometry& G, FVector2D Absolute) const
{
	using namespace PersonalUITargetToolbarData;
	const FVector2D Local = G.AbsoluteToLocal(Absolute) * (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f);
	return PersonalUITargetToolbar::PartAt(PersonalUITargetToolbar::Layout(PersonalUIScale::Step()), FIntPoint(FMath::FloorToInt(Local.X), FMath::FloorToInt(Local.Y)));
}

void SPersonalUITargetToolbar::ShowTipFor(PersonalUITargetToolbar::EPart Part)
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	const int32 Gem = GemOf(Part);
	const FString Text = Gem != INDEX_NONE ? FString(GemSection(Gem)) : Part == EPart::Use ? FString(TEXT("Use Selected Object"))
		: Part == EPart::Examine ? FString(TEXT("Examine Selected Object")) : Part == EPart::Pack ? FString(TEXT("Main Pack Window")) : FString();
	if (Text.IsEmpty() || !Anchor)
	{
		return;
	}
	// Just past the cursor picture's lower right corner, kept on screen without going back under the pointer; it stays there
	// while the pointer stays on the part.
	const int32 Step = PersonalUIScale::Step();
	const FVector2D Pointer = TestPointer.IsSet() ? TestPointer.GetValue() : FSlateApplication::IsInitialized() ? FVector2D(FSlateApplication::Get().GetCursorPos()) : FVector2D::ZeroVector;
	const FVector2D At = Pointer + TipOffsetPx(Step);
	Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Text)), At, false, false);
	OpenTip = Text;
	TipPointer = Pointer;
}

void SPersonalUITargetToolbar::CloseTip()
{
	using namespace PersonalUITargetToolbarData;
	if (Anchor && Anchor->IsOpen())
	{
		Anchor->Close();
	}
	OpenTip.Reset();
}

FReply SPersonalUITargetToolbar::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	CloseTip();
	HoverSince = -2.0;
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	const EPart Part = PartUnder(MyGeometry, MouseEvent.GetScreenSpacePosition());
	const FPersonalUIDeskOptions& O = PersonalUIWindows::Desk().Options;
	const int32 Gem = GemOf(Part);
	const bool bButton = Part != EPart::None && (Gem == INDEX_NONE || IsGemEnabled(Gem));
	// The windows' rule: with Quick-show held it moves from anywhere; unlocked, a plain drag on its empty parts. A press on a part is
	// that part's (held look; it acts on release over it).
	if (O.bQuickShow || (!bButton && PersonalUITargetBar::CanMoveNow()))
	{
		bMoving = true;
		DownAt = MouseEvent.GetScreenSpacePosition();
		StartPlace = PersonalUITargetBar::RectPx().Min;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	if (!bButton)
	{
		return FReply::Handled();
	}
	Held = Part;
	bHeldOver = true;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPersonalUITargetToolbar::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUITargetToolbarData;
	// Retail: a double click is two clicks (the second press acts again on its release).
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUITargetToolbar::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	if (bMoving && HasMouseCapture())
	{
		const FVector2D Delta = MouseEvent.GetScreenSpacePosition() - DownAt;
		PersonalUITargetBar::DragTo(StartPlace + FIntPoint(FMath::RoundToInt(Delta.X), FMath::RoundToInt(Delta.Y)), MouseEvent.IsShiftDown());
		return FReply::Handled();
	}
	const EPart Under = PartUnder(MyGeometry, MouseEvent.GetScreenSpacePosition());
	if (Held != EPart::None)
	{
		bHeldOver = Under == Held;
	}
	if (Under != Hover)
	{
		Hover = Under;
		CloseTip();
		HoverSince = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
	}
	return FReply::Handled();
}

FReply SPersonalUITargetToolbar::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	if (bMoving)
	{
		bMoving = false;
		PersonalUITargetBar::EndMove();
		TtLog(FString::Printf(TEXT("moved: %s"), *PersonalUITargetBar::Describe()));
		return FReply::Handled().ReleaseMouseCapture();
	}
	const EPart Was = Held;
	Held = EPart::None;
	bHeldOver = false;
	if (Was != EPart::None && PartUnder(MyGeometry, MouseEvent.GetScreenSpacePosition()) == Was)
	{
		Click(Was);
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void SPersonalUITargetToolbar::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	using namespace PersonalUITargetToolbarData;
	SCompoundWidget::OnMouseLeave(MouseEvent);
	if (!HasMouseCapture())
	{
		Hover = PersonalUITargetToolbar::EPart::None;
	}
	CloseTip();
	HoverSince = -1.0;
}

void SPersonalUITargetToolbar::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	using namespace PersonalUITargetToolbarData;
	if (bMoving)
	{
		bMoving = false;
		PersonalUITargetBar::EndMove();
	}
	Held = PersonalUITargetToolbar::EPart::None;
	bHeldOver = false;
}

FCursorReply SPersonalUITargetToolbar::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	using namespace PersonalUITargetToolbarData;
	using namespace PersonalUITargetToolbar;
	if (bMoving)
	{
		return FCursorReply::Cursor(EMouseCursor::CardinalCross);
	}
	const EPart Under = PartUnder(MyGeometry, CursorEvent.GetScreenSpacePosition());
	const bool bOnButton = Under != EPart::None && (GemOf(Under) == INDEX_NONE || IsGemEnabled(GemOf(Under)));
	if (PersonalUIWindows::Desk().Options.bQuickShow || (!bOnButton && PersonalUITargetBar::CanMoveNow()))
	{
		return FCursorReply::Cursor(EMouseCursor::CardinalCross);
	}
	return FCursorReply::Cursor(EMouseCursor::Default);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Test commands

namespace PersonalUITargetToolbar
{
namespace
{
	EPart ParsePart(const FString& Word)
	{
		using namespace PersonalUITargetToolbarData;
		for (uint8 P = uint8(EPart::Stance); P <= uint8(EPart::Gem5); ++P)
		{
			if (Word.Equals(PartName(EPart(P)), ESearchCase::IgnoreCase) || (Word.Equals(TEXT("hand"), ESearchCase::IgnoreCase) && EPart(P) == EPart::Use)
				|| (Word.Equals(TEXT("glass"), ESearchCase::IgnoreCase) && EPart(P) == EPart::Examine))
			{
				return EPart(P);
			}
		}
		return EPart::None;
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Toolbar"),
		TEXT("New interface: the target bar in the retail toolbar's layout. log; click <part> (as a click: stance, pack, use|hand, examine|glass, ")
		TEXT("Community, Spells, Character, shortcutmenu, World, Settings); where <part> (the part's middle on the screen, desktop pixels, for a real ")
		TEXT("click); tip <part> (its tooltip shown now); tipclose; dragover <hex id> (an own item's drag held over the bag); drop (let go there)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			using namespace PersonalUITargetToolbarData;
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const EPart Part = Args.Num() >= 2 ? ParsePart(Args[1]) : EPart::None;
			const TSharedPtr<SPersonalUITargetToolbar> W = PersonalUITargetBar::Bar();
			if (Verb == TEXT("click") && Part != EPart::None)
			{
				Click(Part);
			}
			else if (Verb == TEXT("where") && Part != EPart::None && W)
			{
				const FGeometry& G = W->GetTickSpaceGeometry();
				const FIntRect R = PartRect(Layout(PersonalUIScale::Step()), Part);
				const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
				const FVector2D Mid = FVector2D(G.LocalToAbsolute(FVector2D(R.Min + R.Max) * 0.5 / Scale));
				TtLog(FString::Printf(TEXT("(console): %s at %.0f %.0f"), PartName(Part), Mid.X, Mid.Y));
			}
			else if (Verb == TEXT("tip") && Part != EPart::None && W)
			{
				W->ShowTipFor(Part);
			}
			else if (Verb == TEXT("tipclose") && W)
			{
				W->CloseTip();
			}
			else if (Verb == TEXT("dragover") && Args.Num() >= 2)
			{
				// The Backpack's own drag of an own item (the selection's items when it is selected), moved over the bag and held there.
				const int32 Guid = int32(uint32(FCString::Strtoui64(*Args[1], nullptr, 16)));
				const FSlateRect Bag = PackAbsolute();
				const bool bStarted = Bag.GetArea() > 0.f && PersonalUIBackpack::BeginDrag(Guid, Bag.GetCenter() + FVector2D(0.0, 400.0));
				if (bStarted)
				{
					PersonalUIBackpack::DragTo(Bag.GetCenter());
				}
				TtLog(FString::Printf(TEXT("(console): drag of 0x%08X over the bag: %s"), uint32(Guid), bStarted ? TEXT("held there") : TEXT("not started")));
			}
			else if (Verb == TEXT("drop"))
			{
				// The held drag let go over the bag.
				const FSlateRect Bag = PackAbsolute();
				if (PersonalUIBackpack::IsDragging() && Bag.GetArea() > 0.f)
				{
					PersonalUIBackpack::DropAt(Bag.GetCenter());
				}
			}
			TtLog(FString::Printf(TEXT("(console): %s; tooltip '%s'; %s"), *Describe(), W ? *W->GetOpenTip() : TEXT(""), *PersonalUITargetBar::Describe()));
		}));
}
}
