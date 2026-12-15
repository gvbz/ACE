#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/CoreStyle.h"
#include "ACEClientSubsystem.h"
#include "ACEInputBindings.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalNewInterfacePlugin.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUIShortcutMacro.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Personal/UI/PersonalUIShortcutElements.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "ACEDatSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUIRecovery.h"
#include "Personal/UI/PersonalUIRecoveryWidgets.h"
#include "Personal/UI/PersonalUIAutoBuffPlan.h"
#include "Personal/UI/PersonalUISummon.h"
#include "Widgets/Text/STextBlock.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIPressMove.h"
#include "Personal/UI/PersonalUIThumbButtons.h"
#include "DummyViewport.h"
#include "Engine/GameViewportClient.h"
#include "UObject/StrongObjectPtr.h"
#include "Layout/WidgetPath.h"
#include "Tests/Personal/PersonalUIStoneGroundCheck.h"
#include "Input/Events.h"

/**
 * New interface, the Shortcut Bars (2026-11-29): the model and its file, the readiness rules and the use of every kind, the macro parser
 * and runner, the keys (the commands, the defaults, held-key combinations, the pause rules), the two windows through Slate's input path,
 * the slot menus and the macro window through their widgets, the drops, the options, the plugin entry, and the pictures against the
 * palette's references (shortcutbars_rects.json; strict at 100%). The picture helpers are copies of the Hud tests', in this file's own
 * namespace.
 */
namespace PersonalUIShortcutBarsTests
{
	using PersonalUIShortcuts::FSlot;
	using PersonalUIShortcuts::FBook;
	using PersonalUIShortcuts::EKind;
	namespace SB = PersonalUIShortcutBars;

	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	/** After-merge build 4a: the tests' war spells (defined with the build's tests below). */
	TArray<PersonalUIShortcutElements::FSpellFacts> TestWar();

	constexpr int32 Player = 0x50000001;
	const TCHAR* Server = TEXT("Test Server");

	FACEWorldObject Item(int32 Guid, const FString& Name, int32 Class, int32 Stack = 1, int32 Type = 0x20)
	{
		FACEWorldObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.WeenieClassId = Class;
		O.StackSize = Stack;
		O.ItemType = Type;
		O.IconId = 0x06001000 + Class;
		O.ContainerId = Player;
		return O;
	}

	/**
	 * Plan 51: the queue's, the stops' and Autocast's tests keep their runs as before: the self buffs (and banes) bound after the Auto Buff
	 * slot on its page, left to right, then each row up from its first slot, to the first blank slot or the page's last slot (a test source,
	 * PersonalUIBuffSequence::SetRunsForTests). The planner's own run has its tests (AutoBuffRun, ACE.Personal.UI.AutoBuff.*).
	 */
	TArray<int32> SlotRun(const FSlot& Slot, const SB::FWorld& W)
	{
		using namespace PersonalUIShortcuts;
		const FBook& Book = SB::Book();
		const int32 Index = int32(&Slot - Book.Slots.GetData());
		TArray<int32> Out;
		if (Index < 0 || Index >= Book.Slots.Num())
		{
			return Out;
		}
		const int32 Page = Index / Places, Place = Index % Places;
		int32 Column = ColumnOf(Place) + 1;
		for (int32 Row = RowOf(Place); Row < MaxRows; ++Row)
		{
			for (; Column < Columns; ++Column)
			{
				const FSlot& S = Book.At(Page, PlaceOf(Row, Column));
				if (S.IsEmpty())
				{
					return Out;
				}
				if (S.Kind == EKind::Spell && W.KnownSpells.Contains(S.Spell) && PersonalUIBuffSequence::SpellOf(S.Spell).IsCast())
				{
					Out.Add(S.Spell);
				}
			}
			Column = 0;
		}
		return Out;
	}

	/** A world the readiness rules read: in the world, magic confirmed, two spells known, a few items. */
	SB::FWorld MagicWorld()
	{
		SB::FWorld W;
		W.bInWorld = true;
		W.Player = Player;
		W.ConfirmedMode = int32(ACECombatMode::Magic);
		W.KnownSpells = {1790, 2054};
		W.Inventory = {Item(0x80000010, TEXT("Mana Stone"), 2434, 3), Item(0x80000011, TEXT("Mana Stone"), 2434, 2), Item(0x80000020, TEXT("Healing Kit"), 628)};
		W.Inventory[2].ObjectDescriptionFlags = 0x10000;
		W.Inventory[2].Structure = 10;
		W.Inventory[2].MaxStructure = 10;
		return W;
	}

	/** A settings file, windows' and places' files, a folder of the bars' own, the new interface on, the new set's default keys, and the
	 *  recorders of the use and the auxiliary bar; everything put back at the end. */
	struct FBarsFixture
	{
		FString PreviousIni;
		FConfigFile File;
		FString Folder;
		TArray<FString> Calls;
		TArray<FString> Notices;
		SB::FUseEnv Use;
		SB::FAuxEnv Aux;
		int32 AuxItems[PersonalUIShortcuts::AuxSlots] = {};
		TMap<int32, int32> Stacks;
		FSlateColorBrush IconBrush = FSlateColorBrush(FLinearColor(0.2f, 0.4f, 0.8f, 1.f));

		explicit FBarsFixture(const TCHAR* Name)
		{
			PreviousIni = GGameUserSettingsIni;
			const FString Base = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			GGameUserSettingsIni = Base + TEXT(".ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			IFileManager::Get().Delete(*(Base + TEXT(".hud.json")), false, true, true);
			IFileManager::Get().Delete(*(Base + TEXT(".windows.json")), false, true, true);
			Folder = Base + TEXT(".bars");
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
			PersonalUIWindows::SetSavePathForTests(Base + TEXT(".windows.json"));
			PersonalUIHud::SetSavePathForTests(Base + TEXT(".hud.json"));
			PersonalUIHud::SetCharacterForTests(TEXT("test/shortcutbars"));
			FPersonalUIStyle::SetDataDirForTests(FString());
			SB::ResetForTests();
			SB::SetFolderForTests(Folder);
			SB::SetCharacterForTests(Server, Player);
			FPersonalNewInterface::SetActive(true);
			// The new set's default keys (the slot labels read the active keys).
			ACEInputBindings::Reload();
			PersonalNewInterfaceKeys::ApplyActive(PersonalUIKeybinds::DefaultSet());
			Use.CastSpell = [this](int32 Spell) { Calls.Add(FString::Printf(TEXT("cast %d"), Spell)); return true; };
			Use.CastWith = [this](int32 Spell, int32 Caster) { Calls.Add(FString::Printf(TEXT("wand %d %08X"), Spell, uint32(Caster))); return true; };
			Use.UseItem = [this](int32 Guid) { Calls.Add(FString::Printf(TEXT("item %08X"), uint32(Guid))); };
			Use.UseKit = [this](int32 Guid) { Calls.Add(FString::Printf(TEXT("kit %08X"), uint32(Guid))); return true; };
			Use.TargetSelf = [this] { Calls.Add(TEXT("self")); };
			Use.Attack = [this](int32 Height) { Calls.Add(FString::Printf(TEXT("attack %d"), Height)); };
			Use.Dispatch = [this](const FString& Command) { Calls.Add(TEXT("chat ") + Command); return true; };
			Use.Notice = [this](const FString& Line) { Notices.Add(Line); };
			SB::SetUseEnvForTests(&Use);
			Aux.Get = [this](int32 Slot) { return AuxItems[Slot]; };
			Aux.Add = [this](int32 Slot, int32 Guid, int32 From)
			{
				const int32 Displaced = AuxItems[Slot];
				for (int32& Each : AuxItems)
				{
					Each = Each == Guid ? 0 : Each;
				}
				AuxItems[Slot] = Guid;
				if (Displaced && Displaced != Guid && From != INDEX_NONE)
				{
					AuxItems[From] = Displaced;
				}
				Calls.Add(FString::Printf(TEXT("aux add %d %08X from %d"), Slot + 1, uint32(Guid), From + 1));
			};
			Aux.Remove = [this](int32 Slot) { Calls.Add(FString::Printf(TEXT("aux remove %d"), Slot + 1)); AuxItems[Slot] = 0; };
			Aux.Use = [this](int32 Slot) { Calls.Add(FString::Printf(TEXT("aux use %d"), Slot + 1)); };
			Aux.Stack = [this](int32 Guid) { return Stacks.Contains(Guid) ? Stacks[Guid] : 1; };
			SB::SetAuxEnvForTests(&Aux);
			const FSlateBrush* Brush = &IconBrush;
			PersonalUIShortcutBarsWidgets::SetIconsForTests([Brush](const FSlot& S, int32)
			{
				PersonalUIShortcutBarsWidgets::FIcons I;
				I.Icon = S.IsEmpty() ? nullptr : Brush;
				I.bSpell = S.Kind == EKind::Spell;
				return I;
			});
			SB::SetWorldForTests(MagicWorld());
			// Plan 51: the runs of the queue's tests (SlotRun); the planner's tests set none.
			PersonalUIBuffSequence::SetRunsForTests(&SlotRun);
		}

		~FBarsFixture()
		{
			SB::CloseMacroWindow(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			SB::ResetForTests();
			PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
			PersonalUIShortcutMacro::SetIconSourceForTests(nullptr);
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIHud::SetSavePathForTests(FString());
			PersonalUIHud::SetCharacterForTests(FString());
			PersonalUIKeybinds::ResetForTests();
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
			GGameUserSettingsIni = PreviousIni;
			ACEInputBindings::Reload();
		}

		FString Joined() const
		{
			return FString::Join(Calls, TEXT("; "));
		}
	};

	// --- Slate's input path (a copy of the Hud tests' scene) --------------------------------------------------------------------

	struct FHitScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;
		TOptional<FWidgetAndPointer> Handler;

		FHitScene(const TSharedRef<SWidget>& Content, FIntPoint InSize)
			: Window(SNew(SVirtualWindow).Size(FVector2D(InSize)))
			, Size(InSize)
		{
			Window->SetContent(Content);
		}

		void Paint()
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				++GFrameCounter;
				Window->SlatePrepass(1.f);
				const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform());
				Grid.SetHittestArea(FVector2D::ZeroVector, FVector2D(Size));
				Grid.Clear();
				FSlateWindowElementList Elements(Window);
				const FPaintArgs Args(nullptr, Grid, FVector2D::ZeroVector, FApp::GetCurrentTime(), 0.f);
				Window->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
			}
		}

		static FPointerEvent Event(FIntPoint P, FKey Button, bool bHeld, FKey HeldButton = EKeys::LeftMouseButton)
		{
			const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
			TSet<FKey> Pressed;
			if (bHeld)
			{
				Pressed.Add(HeldButton);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}

		static bool IsWindowWidget(const SWidget& Widget)
		{
			return Widget.GetType() == FName(TEXT("SVirtualWindow")) || Widget.GetType() == FName(TEXT("SWindow"));
		}

		TSharedPtr<SWidget> Press(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
			const FPointerEvent Down = Event(P, Button, true, Button);
			for (const FWidgetAndPointer& Each : Path)
			{
				if (!IsWindowWidget(Each.Widget.Get()) && Each.Widget->OnPreviewMouseButtonDown(Each.Geometry, Down).IsEventHandled())
				{
					break;
				}
			}
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (!IsWindowWidget(Path[I].Widget.Get()) && Path[I].Widget->OnMouseButtonDown(Path[I].Geometry, Down).IsEventHandled())
				{
					Handler = Path[I];
					return Path[I].Widget;
				}
			}
			Handler.Reset();
			return nullptr;
		}

		void Move(FIntPoint P)
		{
			if (Handler.IsSet())
			{
				Handler->Widget->OnMouseMove(Handler->Geometry, Event(P, EKeys::Invalid, true));
			}
		}

		void Release(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			if (Handler.IsSet())
			{
				const FWidgetAndPointer H = Handler.GetValue();
				Handler.Reset();
				H.Widget->OnMouseButtonUp(H.Geometry, Event(P, Button, false));
			}
		}

		TSharedPtr<SWidget> Click(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			const TSharedPtr<SWidget> Took = Press(P, Button);
			Release(P, Button);
			Paint();
			return Took;
		}

		void Drag(FIntPoint From, FIntPoint To)
		{
			Press(From);
			Move(From + FIntPoint(6, 6));
			Move(To);
			Release(To);
			Paint();
		}

		void Hover(FIntPoint P)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
			for (const FWidgetAndPointer& Each : Path)
			{
				Each.Widget->OnMouseEnter(Each.Geometry, Event(P, EKeys::Invalid, false));
			}
		}
	};

	FIntPoint Middle(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	FIntRect RectOf(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return FIntRect();
		}
		const FGeometry& G = Widget->GetPaintSpaceGeometry();
		const FVector2f P = G.GetAbsolutePosition(), S = G.GetAbsoluteSize();
		const FIntPoint Min(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y));
		return FIntRect(Min, Min + FIntPoint(FMath::RoundToInt(S.X), FMath::RoundToInt(S.Y)));
	}

	TSharedRef<SWidget> DeskRoot()
	{
		return SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()];
	}

	TSharedPtr<SPersonalUIShortcutBar> BarOf(const TCHAR* Id)
	{
		const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(Id);
		return W ? SPersonalUIShortcutBar::FindIn(W->GetContent()) : nullptr;
	}

	// --- Pictures (copies of the Hud tests' helpers) ------------------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
	};

	FString ThemeDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUITheme="), Dir) ? Dir : FString();
	}

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	bool LoadPng(const FString& Path, FPicture& Out)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			return false;
		}
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			return false;
		}
		Out.W = int32(Decoder->GetWidth());
		Out.H = int32(Decoder->GetHeight());
		Out.Pixels.SetNumUninitialized(Out.W * Out.H);
		FMemory::Memcpy(Out.Pixels.GetData(), Raw.GetData(), Raw.Num());
		return true;
	}

	bool SavePng(const FString& Path, const FPicture& Picture)
	{
		TArray<FColor> Opaque = Picture.Pixels;
		for (FColor& P : Opaque)
		{
			P.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Picture.W, Picture.H, Opaque, Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[Content];
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	FPicture Crop(const FPicture& P, const FIntRect& R)
	{
		FPicture Out;
		Out.W = R.Width();
		Out.H = R.Height();
		Out.Pixels.Init(FColor::Black, Out.W * Out.H);
		for (int32 Y = 0; Y < Out.H; ++Y)
		{
			for (int32 X = 0; X < Out.W; ++X)
			{
				const int32 SX = R.Min.X + X, SY = R.Min.Y + Y;
				if (SX >= 0 && SY >= 0 && SX < P.W && SY < P.H)
				{
					Out.Pixels[Y * Out.W + X] = P.At(SX, SY);
				}
			}
		}
		return Out;
	}

	FPicture Pair(const FPicture& Reference, const FPicture& Client)
	{
		FPicture Out;
		const int32 Gap = 16;
		Out.W = Reference.W + Gap + Client.W;
		Out.H = FMath::Max(Reference.H, Client.H);
		Out.Pixels.Init(FColor(16, 16, 18, 255), Out.W * Out.H);
		for (int32 Y = 0; Y < Reference.H; ++Y) for (int32 X = 0; X < Reference.W; ++X) Out.Pixels[Y * Out.W + X] = Reference.At(X, Y);
		for (int32 Y = 0; Y < Client.H; ++Y) for (int32 X = 0; X < Client.W; ++X) Out.Pixels[Y * Out.W + Reference.W + Gap + X] = Client.At(X, Y);
		return Out;
	}

	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
	}

	struct FRefPart
	{
		FString Cls;
		FString Text;
		FString Label;
		double X = 0, Y = 0, W = 0, H = 0;
		FIntRect Px(int32 Grow = 0) const
		{
			return FIntRect(FMath::FloorToInt(X) - Grow, FMath::FloorToInt(Y) - Grow, FMath::CeilToInt(X + W) + Grow, FMath::CeilToInt(Y + H) + Grow);
		}
	};

	struct FRef
	{
		bool bValid = false;
		double WX = 0, WY = 0, WW = 0, WH = 0;
		TArray<FRefPart> Parts;
		TArray<FRefPart> Find(const FString& ClsStart) const
		{
			return Parts.FilterByPredicate([&ClsStart](const FRefPart& P) { return P.Cls.StartsWith(ClsStart); });
		}
	};

	FRef LoadRef(const TSharedPtr<FJsonObject>& Rects, int32 Step, const TCHAR* Name)
	{
		FRef Out;
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const TSharedPtr<FJsonObject>* Pic = nullptr;
		if (!Rects || !Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(Name, Pic))
		{
			return Out;
		}
		const TArray<TSharedPtr<FJsonValue>>* W = nullptr;
		if ((*Pic)->TryGetArrayField(TEXT("window"), W) && W->Num() == 4)
		{
			Out.WX = (*W)[0]->AsNumber();
			Out.WY = (*W)[1]->AsNumber();
			Out.WW = (*W)[2]->AsNumber();
			Out.WH = (*W)[3]->AsNumber();
		}
		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if ((*Pic)->TryGetArrayField(TEXT("parts"), Parts))
		{
			for (const TSharedPtr<FJsonValue>& V : *Parts)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FRefPart P;
				O->TryGetStringField(TEXT("cls"), P.Cls);
				O->TryGetStringField(TEXT("text"), P.Text);
				O->TryGetStringField(TEXT("label"), P.Label);
				const TArray<TSharedPtr<FJsonValue>>* R = nullptr;
				if (O->TryGetArrayField(TEXT("rect"), R) && R->Num() == 4)
				{
					P.X = (*R)[0]->AsNumber();
					P.Y = (*R)[1]->AsNumber();
					P.W = (*R)[2]->AsNumber();
					P.H = (*R)[3]->AsNumber();
				}
				Out.Parts.Add(P);
			}
		}
		Out.bValid = true;
		return Out;
	}

	TSharedPtr<FJsonObject> LoadRects(const TCHAR* File)
	{
		TSharedPtr<FJsonObject> Rects;
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference") / File)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			return nullptr;
		}
		return Rects;
	}

	struct FCompare
	{
		double Mean = 0.0;
		double Share = 0.0;
	};

	FCompare ComparePixels(const FPicture& A, const FPicture& B, const TArray<FIntRect>& Skip)
	{
		double Sum = 0;
		int64 Count = 0, Over = 0;
		for (int32 Y = 0; Y < FMath::Min(A.H, B.H); ++Y)
		{
			for (int32 X = 0; X < FMath::Min(A.W, B.W); ++X)
			{
				if (Skip.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
				{
					continue;
				}
				const FColor P = A.At(X, Y), Q = B.At(X, Y);
				const int32 DR = FMath::Abs(P.R - Q.R), DG = FMath::Abs(P.G - Q.G), DB = FMath::Abs(P.B - Q.B);
				Sum += (DR + DG + DB) / 3.0;
				++Count;
				Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
			}
		}
		FCompare C;
		C.Mean = Count ? Sum / Count : 0.0;
		C.Share = Count ? double(Over) / Count : 0.0;
		return C;
	}

	/** The box of pixels brighter than a level in their brightest channel (gold or white text) inside an area. Empty when none. */
	FIntRect InkBox(const FPicture& P, const FIntRect& Area, int32 Level = 150)
	{
		FIntRect Box(MAX_int32, MAX_int32, MIN_int32, MIN_int32);
		bool bAny = false;
		for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min(P.H, Area.Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(P.W, Area.Max.X); ++X)
			{
				const FColor C = P.At(X, Y);
				if (FMath::Max3(C.R, C.G, C.B) > Level)
				{
					Box.Min.X = FMath::Min(Box.Min.X, X);
					Box.Min.Y = FMath::Min(Box.Min.Y, Y);
					Box.Max.X = FMath::Max(Box.Max.X, X + 1);
					Box.Max.Y = FMath::Max(Box.Max.Y, Y + 1);
					bAny = true;
				}
			}
		}
		return bAny ? Box : FIntRect();
	}

	/** The picker's icons as the reference counts them: 293 (7 pages). */
	TArray<PersonalUIShortcutMacro::FIcon> TestIcons(bool bAll)
	{
		TArray<PersonalUIShortcutMacro::FIcon> Out;
		for (int32 I = 0; I < (bAll ? 293 : 12); ++I)
		{
			Out.Add({uint32(0x06001000 + I), I % 5 == 0 ? FString::Printf(TEXT("Mana Stone %d"), I) : FString(), 0});
		}
		return Out;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The model and its file

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsModelTest, "ACE.Personal.UI.ShortcutBars.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsModelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	// Places: row 1 is the bottom row; the rows shown are the lowest ones, a fourth on top.
	TestEqual(TEXT("place of row 2, place 1"), PlaceOf(1, 0), 12);
	TestEqual(TEXT("its label"), PlaceLabel(12), FString(TEXT("Row 2, Slot 1")));
	TestEqual(TEXT("three rows: the top one drawn is row 3"), RowAtDisplay(0, 3), 2);
	TestEqual(TEXT("four rows: the top one drawn is row 4"), RowAtDisplay(0, 4), 3);
	// The Action Deck's row defaults and its short forms.
	TestEqual(TEXT("place 1: 1"), KeyLabel(DefaultChord(0)), FString(TEXT("1")));
	TestEqual(TEXT("place 11: -"), KeyLabel(DefaultChord(10)), FString(TEXT("-")));
	TestEqual(TEXT("place 12: ="), KeyLabel(DefaultChord(11)), FString(TEXT("=")));
	TestEqual(TEXT("row 2: Ctrl"), KeyLabel(DefaultChord(12)), FString(TEXT("C+1")));
	TestEqual(TEXT("row 3: Shift"), KeyLabel(DefaultChord(35)), FString(TEXT("S+=")));
	TestEqual(TEXT("row 4: Alt"), KeyLabel(DefaultChord(46)), FString(TEXT("A+-")));
	TestEqual(TEXT("a held key"), KeyLabel(FInputChord(EKeys::One), {EKeys::V}), FString(TEXT("V+1")));
	TestEqual(TEXT("Ctrl+Shift+1"), KeyLabel(FInputChord(EKeys::One, true, true, false, false)), FString(TEXT("C+S+1")));
	// Pages wrap both ways.
	TestEqual(TEXT("after page 8 comes page 1"), WrapPage(7, 1), 0);
	TestEqual(TEXT("before page 1 comes page 8"), WrapPage(0, -1), 7);
	FBook Book;
	TestEqual(TEXT("a new book is empty"), Book.NumFilled(), 0);
	const FSlot Spell = FSlot::MakeSpell(1790, TEXT("Acid Streak I"), 0x06001234);
	const FSlot Melee = FSlot::MakeAttack(false, HeightLow);
	TestEqual(TEXT("an attack's title"), Melee.Title(), FString(TEXT("Melee Low")));
	TestEqual(TEXT("target self's title"), FSlot::MakeSelf().Title(), FString(TEXT("Target Self")));
	// Fill, move, swap, clear.
	TestTrue(TEXT("fill"), Set(Book, 0, 0, Spell));
	TestFalse(TEXT("the same again changes nothing"), Set(Book, 0, 0, Spell));
	TestTrue(TEXT("a filled slot onto an empty one moves"), Swap(Book, 0, 0, 5) && Book.At(0, 0).IsEmpty() && Book.At(0, 5) == Spell);
	Set(Book, 0, 6, Melee);
	TestTrue(TEXT("two filled slots swap"), Swap(Book, 0, 5, 6) && Book.At(0, 5) == Melee && Book.At(0, 6) == Spell);
	TestTrue(TEXT("clear"), Clear(Book, 0, 5) && Book.At(0, 5).IsEmpty());
	// Pages: each page its own slots; the page shown wraps.
	Set(Book, 3, 0, Melee);
	TestTrue(TEXT("page 4 has its own slot 1"), Book.At(3, 0) == Melee && Book.At(0, 0).IsEmpty());
	Book.Page = 7;
	TestTrue(TEXT("turning past page 8"), TurnPage(Book, 1) && Book.Page == 0);
	TestTrue(TEXT("turning before page 1"), TurnPage(Book, -1) && Book.Page == 7);
	// The first empty place among the rows shown, the bottom row first; a row not shown keeps its slots.
	FBook Rows;
	for (int32 C = 0; C < Columns; ++C)
	{
		Set(Rows, 0, PlaceOf(0, C), Spell);
	}
	Set(Rows, 0, PlaceOf(2, 4), Melee);
	TestEqual(TEXT("one row full: none"), FirstEmpty(Rows, 0, 1), INDEX_NONE);
	TestEqual(TEXT("two rows: row 2's first"), FirstEmpty(Rows, 0, 2), PlaceOf(1, 0));
	TestTrue(TEXT("row 3 not shown keeps its slot"), Rows.At(0, PlaceOf(2, 4)) == Melee);
	// The file: the same book back; bad slots skipped; another version refused.
	FSlot Macro = FSlot::MakeMacro(TEXT("Home"), 0x06004CF7, TEXT("/hom\n/wait 30000\n/f I'm home."), 250);
	Set(Book, 1, 47, Macro);
	FSlot Thing;
	Thing.Kind = EKind::Item;
	Thing.Guid = 0x80000010;
	Thing.ClassId = 2434;
	Thing.Name = TEXT("Mana Stone");
	Thing.Icon = 0x06002000;
	Thing.ItemType = 0x800;
	Set(Book, 2, 13, Thing);
	Set(Book, 2, 14, FSlot::MakeSelf());
	FBook Back;
	FString Error;
	TArray<FString> Problems;
	TestTrue(TEXT("the file's JSON read back"), FromJson(ToJson(Book), Back, Error, &Problems) && Back == Book && Problems.Num() == 0);
	TSharedRef<FJsonObject> Bad = ToJson(Book);
	TArray<TSharedPtr<FJsonValue>> PageList = Bad->GetArrayField(TEXT("pages"));
	TSharedRef<FJsonObject> Extra = MakeShared<FJsonObject>();
	Extra->SetNumberField(TEXT("place"), 49);
	Extra->SetStringField(TEXT("kind"), TEXT("spell"));
	TArray<TSharedPtr<FJsonValue>> SlotList = PageList[0]->AsObject()->GetArrayField(TEXT("slots"));
	SlotList.Add(MakeShared<FJsonValueObject>(Extra));
	PageList[0]->AsObject()->SetArrayField(TEXT("slots"), SlotList);
	Bad->SetArrayField(TEXT("pages"), PageList);
	TestTrue(TEXT("a slot at place 49 skipped with a line"), FromJson(Bad, Back, Error, &Problems) && Problems.Num() == 1 && Back == Book);
	Bad->SetNumberField(TEXT("version"), 2);
	TestFalse(TEXT("another version refused"), FromJson(Bad, Back, Error));
	TestTrue(TEXT("with its reason"), Error.Contains(TEXT("version 2")));
	TestEqual(TEXT("the file's name: MD5 of the server and the id"), FileName(TEXT("Local Test"), 0x50000001), FMD5::HashAnsiString(TEXT("Local Test")) + TEXT(".50000001.json"));
	TestTrue(TEXT("in the new interface's own place"), Folder().EndsWith(TEXT("Personal/ShortcutBars")));
	// The hub: a new character starts empty; a change is written at once; each character its own file; nothing from the Action Deck.
	FBarsFixture F(TEXT("PersonalUIShortcutBarsModel"));
	// An Action Deck file for the same server and character, as his plugin names it: never read.
	const FString DeckFile = FPaths::ProjectSavedDir() / TEXT("ClientPlugins/ActionDeck") / FileName(Server, Player);
	const bool bDeckFileThere = IFileManager::Get().FileExists(*DeckFile);
	TestEqual(TEXT("a new character: empty"), SB::Book().NumFilled(), 0);
	TestTrue(TEXT("bind writes the file"), SB::Bind(3, Spell, TEXT("test")) && IFileManager::Get().FileExists(*SB::FilePath()));
	TestTrue(TEXT("the file is the bars' own, not the Action Deck's"), SB::FilePath().StartsWith(F.Folder) && SB::FilePath() != DeckFile);
	SB::TurnPage(1, TEXT("test"));
	SB::SetCharacterForTests(Server, Player + 1);
	TestEqual(TEXT("another character: empty"), SB::Book().NumFilled(), 0);
	SB::SetCharacterForTests(Server, Player);
	TestTrue(TEXT("back: its slot and the page shown read from its file"), SB::Book().At(0, 3) == Spell && SB::Book().Page == 1);
	TestEqual(TEXT("the Action Deck's file is not made or changed"), IFileManager::Get().FileExists(*DeckFile), bDeckFileThere);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Using a slot: the readiness rules, the dispatcher, the macro parser and runner

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsUseTest, "ACE.Personal.UI.ShortcutBars.Use",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsUseTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsUse"));
	SB::FWorld W = MagicWorld();
	FSlot Stone;
	Stone.Kind = EKind::Item;
	Stone.Guid = 0x80000011;
	Stone.ClassId = 2434;
	Stone.Name = TEXT("Mana Stone");
	Stone.ItemType = 0x20;
	// The Action Deck's rules, in its words.
	SB::FReady R = SB::ReadyIn(Stone, W);
	TestTrue(TEXT("item: ready, both stacks counted, the bound one preferred"), R.bReady && R.Count == 5 && R.Guid == 0x80000011);
	FSlot Gone = Stone;
	Gone.ClassId = 9999;
	TestEqual(TEXT("item not carried"), SB::ReadyIn(Gone, W).Reason, FString(TEXT("None available in your inventory.")));
	SB::FWorld Unusable = W;
	Unusable.Usable = [](const FACEWorldObject&) { return false; };
	TestEqual(TEXT("item that cannot be used"), SB::ReadyIn(Stone, Unusable).Reason, FString(TEXT("This item cannot be used.")));
	TestTrue(TEXT("a known spell in magic stance"), SB::ReadyIn(FSlot::MakeSpell(1790, TEXT("x"), 0), W).bReady);
	TestEqual(TEXT("an unknown spell"), SB::ReadyIn(FSlot::MakeSpell(1, TEXT("x"), 0), W).Reason, FString(TEXT("This spell is not known.")));
	SB::FWorld Peace = W;
	Peace.ConfirmedMode = int32(ACECombatMode::NonCombat);
	TestEqual(TEXT("a spell in peace"), SB::ReadyIn(FSlot::MakeSpell(1790, TEXT("x"), 0), Peace).Reason, FString(TEXT("Requires magic stance.")));
	TestEqual(TEXT("melee in magic"), SB::ReadyIn(FSlot::MakeAttack(false, HeightHigh), W).Reason, FString(TEXT("Requires melee stance.")));
	TestEqual(TEXT("missile in magic"), SB::ReadyIn(FSlot::MakeAttack(true, HeightHigh), W).Reason, FString(TEXT("Requires missile stance.")));
	TestTrue(TEXT("target self in any stance"), SB::ReadyIn(FSlot::MakeSelf(), Peace).bReady);
	SB::FWorld Dead = W;
	Dead.bDead = true;
	TestEqual(TEXT("dead"), SB::ReadyIn(Stone, Dead).Reason, FString(TEXT("Cannot act while dead.")));
	SB::FWorld Busy = W;
	Busy.bBusy = true;
	TestEqual(TEXT("busy"), SB::ReadyIn(Stone, Busy).Reason, FString(TEXT("Waiting for the current action.")));
	TestEqual(TEXT("empty"), SB::ReadyIn(FSlot(), W).Reason, FString(TEXT("Drag an inventory item or spell here.")));
	// The dispatcher on the page shown: every kind's call.
	SB::Bind(0, FSlot::MakeSpell(1790, TEXT("Acid Streak I"), 0), TEXT("test"));
	SB::Bind(1, Stone, TEXT("test"));
	FSlot Kit = Stone;
	Kit.ClassId = 628;
	Kit.Name = TEXT("Healing Kit");
	SB::Bind(2, Kit, TEXT("test"));
	SB::Bind(3, FSlot::MakeSelf(), TEXT("test"));
	SB::Bind(4, FSlot::MakeAttack(false, HeightLow), TEXT("test"));
	TestTrue(TEXT("a spell cast"), SB::Use(0, TEXT("test")) && F.Calls.Last() == TEXT("cast 1790"));
	TestTrue(TEXT("an item used"), SB::Use(1, TEXT("test")) && F.Calls.Last() == TEXT("item 80000011"));
	TestTrue(TEXT("a kit on its target"), SB::Use(2, TEXT("test")) && F.Calls.Last() == TEXT("kit 80000020"));
	TestTrue(TEXT("target self"), SB::Use(3, TEXT("test")) && F.Calls.Last() == TEXT("self"));
	TestFalse(TEXT("an attack out of melee stance: not used"), SB::Use(4, TEXT("test")));
	TestEqual(TEXT("its line"), F.Notices.Last(), FString(TEXT("Requires melee stance.")));
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	SB::SetWorldForTests(W);
	TestTrue(TEXT("in melee: the attack at Low"), SB::Use(4, TEXT("test")) && F.Calls.Last() == FString::Printf(TEXT("attack %d"), HeightLow));
	TestFalse(TEXT("a spell in melee: not cast"), SB::Use(0, TEXT("test")));
	TestEqual(TEXT("its line"), F.Notices.Last(), FString(TEXT("Requires magic stance.")));
	TestFalse(TEXT("an empty slot does nothing"), SB::Use(20, TEXT("test")));
	// The macro parser (the Action Deck's limits and lines).
	TArray<SB::FMacroStep> Steps;
	FString Error;
	TestTrue(TEXT("a macro"), SB::ParseMacro(TEXT("/hom\n/wait 30000\n/f I'm home."), Steps, Error) && Steps.Num() == 3 && Steps[1].WaitMs == 30000);
	TestFalse(TEXT("a line without / or @"), SB::ParseMacro(TEXT("hello"), Steps, Error));
	TestEqual(TEXT("its line"), Error, FString(TEXT("Line 1: start each chat command with / or @.")));
	TestFalse(TEXT("a wait over an hour"), SB::ParseMacro(TEXT("/say a\n/wait 3600001"), Steps, Error));
	TestFalse(TEXT("only waits"), SB::ParseMacro(TEXT("/wait 10"), Steps, Error));
	TestEqual(TEXT("its line"), Error, FString(TEXT("Add at least one chat command.")));
	FString Long;
	for (int32 I = 0; I < 129; ++I)
	{
		Long += TEXT("/say x\n");
	}
	TestFalse(TEXT("129 commands"), SB::ParseMacro(Long, Steps, Error));
	TestEqual(TEXT("a name of 81"), SB::CheckMacro(FString::ChrN(81, TEXT('a')), 0x06004CF7, TEXT("/say a"), 0), FString(TEXT("Enter a macro name of 1 to 80 characters.")));
	TestEqual(TEXT("an icon that is not one"), SB::CheckMacro(TEXT("a"), 0x12345678, TEXT("/say a"), 0), FString(TEXT("Choose an icon from the icon picker.")));
	TestTrue(TEXT("a macro that can be saved"), SB::CheckMacro(TEXT("Home"), 0x06004CF7, TEXT("/hom"), 100).IsEmpty());
	// The runner: one command per tick, the waits, the spacing; one macro at a time; Stop Macro.
	SB::SetMacroClockForTests(100.0);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	SB::Bind(5, FSlot::MakeMacro(TEXT("Home"), 0x06004CF7, TEXT("/hom\n/wait 2000\n/f I'm home.\n/say done"), 500), TEXT("test"));
	F.Calls.Reset();
	TestTrue(TEXT("the macro starts"), SB::Use(5, TEXT("test")) && SB::IsMacroRunning());
	TestEqual(TEXT("its first command at once"), F.Joined(), FString(TEXT("chat /hom")));
	TestTrue(TEXT("its status"), SB::MacroStatus().StartsWith(TEXT("Home")));
	// Fixes after build 3: its own slot would stop it; another macro's slot is refused as before.
	SB::Bind(6, FSlot::MakeMacro(TEXT("Away"), 0x06004CF7, TEXT("/say away"), 0), TEXT("test"));
	TestFalse(TEXT("a second macro refused"), SB::Use(6, TEXT("test")));
	TestTrue(TEXT("the first still runs"), SB::IsMacroRunning());
	TestEqual(TEXT("its line"), F.Notices.Last(), FString(TEXT("A macro is already running. Stop it before starting another.")));
	SB::TickMacro(100.4);
	TestEqual(TEXT("the spacing holds the next"), F.Calls.Num(), 1);
	// The wait starts when the runner reaches it (after the spacing), as the Action Deck's: 100.6 + 2 s.
	SB::TickMacro(100.6);
	TestEqual(TEXT("the wait holds the next"), F.Calls.Num(), 1);
	SB::TickMacro(102.5);
	TestEqual(TEXT("still waiting"), F.Calls.Num(), 1);
	SB::TickMacro(102.7);
	TestEqual(TEXT("after the wait"), F.Calls.Last(), FString(TEXT("chat /f I'm home.")));
	SB::StopMacro(TEXT("Stop Macro"));
	TestFalse(TEXT("stopped"), SB::IsMacroRunning());
	SB::TickMacro(110.0);
	TestEqual(TEXT("nothing more after Stop Macro"), F.Calls.Num(), 2);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Keys: the commands and their group, the defaults, held-key combinations, the pause rules, the pages

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsKeysTest, "ACE.Personal.UI.ShortcutBars.Keys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace KB = PersonalUIKeybinds;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsKeys"));
	// The commands: 48 places, two page commands and (after-merge build 3) Toggle Shortcut Menu, then retail's Shortcut 1 to 16, in the group Shortcut Menu (2026-11-29).
	TestEqual(TEXT("the bars' commands"), SB::Actions().Num(), Places + 3);
	TestEqual(TEXT("the group"), FString(KB::Groups()[KB::GroupShortcutBars]), FString(TEXT("Shortcut Menu")));
	TestTrue(TEXT("the commands' page"), SB::Actions().Num() && FString(SB::Actions()[0].Page) == TEXT("Shortcut Menu"));
	const TArray<KB::FCommand> Group = KB::CommandsOf(KB::GroupShortcutBars);
	TestEqual(TEXT("the group's rows"), Group.Num(), Places + 3 + AuxSlots);
	if (Group.Num() == Places + 3 + AuxSlots)
	{
		// HUD sizes side item (2026-11-29): Row 1, Slot 1 to Row 4, Slot 12 (no brackets, the slot within its row, row 1 the bottom row).
		for (int32 P = 0; P < Places; ++P)
		{
			const FString Want = FString::Printf(TEXT("Row %d, Slot %d"), P / Columns + 1, P % Columns + 1);
			TestEqual(FString::Printf(TEXT("command %d: %s"), P + 1, *Want), Group[P].Label, Want);
		}
		TestEqual(TEXT("first: Row 1, Slot 1"), Group[0].Label, FString(TEXT("Row 1, Slot 1")));
		TestEqual(TEXT("13th: Row 2, Slot 1"), Group[12].Label, FString(TEXT("Row 2, Slot 1")));
		TestEqual(TEXT("48th: Row 4, Slot 12"), Group[Places - 1].Label, FString(TEXT("Row 4, Slot 12")));
		TestEqual(TEXT("then Next Page"), Group[Places].Label, FString(TEXT("Next Page")));
		TestEqual(TEXT("then Previous Page"), Group[Places + 1].Label, FString(TEXT("Previous Page")));
		TestEqual(TEXT("then Toggle Shortcut Menu (after-merge build 3)"), Group[Places + 2].Label, FString(TEXT("Toggle Shortcut Menu")));
		TestEqual(TEXT("then Shortcut 1"), Group[Places + 3].Label, FString(TEXT("Shortcut 1")));
		TestEqual(TEXT("last: Shortcut 16"), Group.Last().Label, FString(TEXT("Shortcut 16")));
	}
	TestFalse(TEXT("Shortcut 1 to 16 are no longer removed"), KB::IsRemoved(ACEInputBindings::Shortcut(0)) || KB::IsRemoved(ACEInputBindings::Shortcut(15)));
	TestTrue(TEXT("Shortcut 17 and 18 have no command"), KB::IsRemoved(ACEInputBindings::Shortcut(16)) && KB::IsRemoved(ACEInputBindings::Shortcut(17)));
	TestTrue(TEXT("not in the Combat group"), !KB::CommandsOf(3).ContainsByPredicate([](const KB::FCommand& C) { return C.Key == ACEInputBindings::Shortcut(0); }));
	// The defaults: the Action Deck's rows; - and = leave Previous and Next Radar Object; the page commands and Shortcut 1 to 18 have none.
	const KB::FKeySet D = KB::DefaultSet();
	auto First = [&D](FKey Command) { const TArray<PersonalNewInterfaceKeys::FKeySet::FSlot>* S = D.Bindings.Find(Command); return S && S->Num() ? (*S)[0].Chord : FInputChord(); };
	TestEqual(TEXT("Slot 1: 1"), First(SB::SlotCommand(0)), FInputChord(EKeys::One));
	TestEqual(TEXT("Slot 11: -"), First(SB::SlotCommand(10)), FInputChord(EKeys::Hyphen));
	TestEqual(TEXT("Slot 12: ="), First(SB::SlotCommand(11)), FInputChord(EKeys::Equals));
	TestEqual(TEXT("Slot 13: Ctrl+1"), First(SB::SlotCommand(12)), FInputChord(EKeys::One, false, true, false, false));
	TestEqual(TEXT("Slot 25: Shift+1"), First(SB::SlotCommand(24)), FInputChord(EKeys::One, true, false, false, false));
	TestEqual(TEXT("Slot 37: Alt+1"), First(SB::SlotCommand(36)), FInputChord(EKeys::One, false, false, true, false));
	bool bRadarHyphen = false;
	for (const TPair<FKey, TArray<PersonalNewInterfaceKeys::FKeySet::FSlot>>& Pair : D.Bindings)
	{
		for (const PersonalNewInterfaceKeys::FKeySet::FSlot& S : Pair.Value)
		{
			bRadarHyphen |= Pair.Key != SB::SlotCommand(10) && S.Chord == FInputChord(EKeys::Hyphen) && S.ControllerModifiers.IsEmpty();
		}
	}
	TestFalse(TEXT("- is no other command's in the default set"), bRadarHyphen);
	TestFalse(TEXT("Next Page has no default"), First(SB::PageCommand(true)).Key.IsValid());
	TestFalse(TEXT("Shortcut 1 has no default"), First(ACEInputBindings::Shortcut(0)).Key.IsValid());
	// A set saved earlier: the slot defaults only where the key is free (- stays on Previous Radar Object), Shortcut keys not carried.
	{
		KB::FKeySet Old = D;
		const FKey Radar = ACEInputBindings::Action(TEXT("SelectionPreviousCompassItem"));
		for (const ACEInputBindings::FAction& A : SB::Actions())
		{
			Old.Bindings.Remove(A.Key);
		}
		Old.Bindings.FindOrAdd(Radar).SetNum(ACEInputBindings::BindingSlots);
		Old.Bindings[Radar][0].Chord = FInputChord(EKeys::Hyphen);
		Old.Bindings.FindOrAdd(ACEInputBindings::Shortcut(0)).SetNum(ACEInputBindings::BindingSlots);
		Old.Bindings[ACEInputBindings::Shortcut(0)][0].Chord = FInputChord(EKeys::F1);
		TArray<FString> Report;
		KB::Upgrade(Old, &Report);
		auto OldFirst = [&Old](FKey Command) { const TArray<PersonalNewInterfaceKeys::FKeySet::FSlot>* S = Old.Bindings.Find(Command); return S && S->Num() ? (*S)[0].Chord : FInputChord(); };
		TestEqual(TEXT("upgrade: Slot 1 gets 1"), OldFirst(SB::SlotCommand(0)), FInputChord(EKeys::One));
		TestFalse(TEXT("upgrade: Slot 11 does not take - from Previous Radar Object"), OldFirst(SB::SlotCommand(10)).Key.IsValid());
		TestEqual(TEXT("upgrade: - stays on Previous Radar Object"), OldFirst(Radar), FInputChord(EKeys::Hyphen));
		TestFalse(TEXT("upgrade: Shortcut 1's retail key not carried"), OldFirst(ACEInputBindings::Shortcut(0)).Key.IsValid());
		AddInfo(TEXT("upgrade report: ") + FString::Join(Report, TEXT(" | ")));
	}
	// Held-key combinations: named, saved and loaded, and matched with the key held.
	TestEqual(TEXT("V+1 named"), KB::KeyText(FInputChord(EKeys::One), {EKeys::V}), FString(TEXT("V+1")));
	TestEqual(TEXT("Ctrl+V+1 named"), KB::KeyText(FInputChord(EKeys::One, false, true, false, false), {EKeys::V}), FString(TEXT("V+Ctrl+1")));
	TestEqual(TEXT("three keys"), KB::ComboKeys(FInputChord(EKeys::One, false, true, false, false), {EKeys::V}), 3);
	{
		KB::FKeySet Set = D;
		Set.Bindings[SB::SlotCommand(0)][0] = {FInputChord(EKeys::One), {EKeys::V}};
		PersonalNewInterfaceKeys::Save(PersonalNewInterfaceKeys::ESet::NewInterface, Set);
		KB::FKeySet Loaded;
		TestTrue(TEXT("saved and loaded with its held key"), PersonalNewInterfaceKeys::Load(PersonalNewInterfaceKeys::ESet::NewInterface, Loaded)
			&& Loaded.Bindings[SB::SlotCommand(0)][0].ControllerModifiers == TArray<FKey>{EKeys::V} && Loaded.Bindings[SB::SlotCommand(0)][0].Chord == FInputChord(EKeys::One));
		// Slot 1 on V+1, Slot 2 on 1: with V held, 1 is Slot 1's; without, Slot 2's.
		Set.Bindings[SB::SlotCommand(1)][0] = {FInputChord(EKeys::One), {}};
		PersonalNewInterfaceKeys::ApplyActive(Set);
		const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		APlayerController* PC = World->SpawnActor<APlayerController>();
		PC->PlayerInput = NewObject<UPlayerInput>(PC);
		auto Key = [PC](FKey K, bool bDown)
		{
			const FInputKeyEventArgs Event = FInputKeyEventArgs::CreateSimulated(K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f);
			PC->InputKey(Event);
			PC->PlayerInput->InputKey(Event);
			PC->PlayerInput->ProcessInputStack({}, 1.f / 90.f, false);
		};
		Key(EKeys::V, true);
		Key(EKeys::One, true);
		TestTrue(TEXT("V held, 1: Slot 1"), ACEInputBindings::Pressed(PC, SB::SlotCommand(0)));
		TestFalse(TEXT("V held, 1: not Slot 2"), ACEInputBindings::Pressed(PC, SB::SlotCommand(1)));
		Key(EKeys::One, false);
		Key(EKeys::V, false);
		Key(EKeys::One, true);
		TestFalse(TEXT("1 alone: not Slot 1"), ACEInputBindings::Pressed(PC, SB::SlotCommand(0)));
		TestTrue(TEXT("1 alone: Slot 2"), ACEInputBindings::Pressed(PC, SB::SlotCommand(1)));
		Key(EKeys::One, false);
		// The Keybinds page's lock pauses them (as while the page is shown).
		KB::AcquireLock();
		Key(EKeys::One, true);
		TestFalse(TEXT("the Keybinds page shown: the slot key paused"), ACEInputBindings::Pressed(PC, SB::SlotCommand(1)));
		Key(EKeys::One, false);
		KB::ReleaseLock();
		PersonalNewInterfaceKeys::ApplyActive(D);
	}
	// The capture through Slate's input path: a key held before the last is a held key; Ctrl+Shift+1; a held key with a command is asked.
	if (FSlateApplication::IsInitialized())
	{
		TArray<FString> Asked;
		KB::FEnv Env;
		Env.Ask = [&Asked](const FString& Text, const TArray<FString>&, TFunction<void(const FString&)> Answer) { Asked.Add(Text); Answer(TEXT("Yes")); };
		TArray<FString> Lines;
		Env.Notices = &Lines;
		KB::SetEnvForTests(&Env);
		ON_SCOPE_EXIT { KB::SetEnvForTests(nullptr); };
		FSlateApplication& App = FSlateApplication::Get();
		auto Down = [&App](FKey K, const FModifierKeysState& M = FModifierKeysState()) { App.ProcessKeyDownEvent(FKeyEvent(K, M, 0, false, 0, 0)); };
		auto Up = [&App](FKey K, const FModifierKeysState& M = FModifierKeysState()) { App.ProcessKeyUpEvent(FKeyEvent(K, M, 0, false, 0, 0)); };
		KB::BeginCapture(SB::SlotCommand(5), KB::SlotKey1);
		Down(EKeys::V);
		Down(EKeys::Six);
		Up(EKeys::Six);
		Up(EKeys::V);
		TestEqual(TEXT("captured V+6"), KB::KeyText(KB::DraftChord(SB::SlotCommand(5), KB::SlotKey1), KB::DraftModifiers(SB::SlotCommand(5), KB::SlotKey1)), FString(TEXT("V+6")));
		const FModifierKeysState CtrlShift(true, false, true, false, false, false, false, false, false);
		KB::BeginCapture(SB::SlotCommand(6), KB::SlotKey1);
		Down(EKeys::LeftShift, CtrlShift);
		Down(EKeys::LeftControl, CtrlShift);
		Down(EKeys::One, CtrlShift);
		Up(EKeys::One, CtrlShift);
		Up(EKeys::LeftControl);
		Up(EKeys::LeftShift);
		TestEqual(TEXT("captured Ctrl+Shift+1"), KB::KeyText(KB::DraftChord(SB::SlotCommand(6), KB::SlotKey1)), FString(TEXT("Ctrl+Shift+1")));
		// A held key that has a command of its own (W, Move Forward): asked like a conflict.
		const int32 Before = Asked.Num();
		KB::BeginCapture(SB::SlotCommand(7), KB::SlotKey1);
		Down(EKeys::W);
		Down(EKeys::Two);
		Up(EKeys::Two);
		Up(EKeys::W);
		TestTrue(TEXT("W+2: asked"), Asked.Num() == Before + 1 && Asked.Last().Contains(TEXT("is the key of")));
		AddInfo(TEXT("held-key question: ") + (Asked.Num() ? Asked.Last() : FString()));
		KB::CancelCapture();
	}
	// The page commands and the slot keys on the page shown; an empty slot's key does nothing; a row not shown still takes its key.
	SB::SetRows(1);
	SB::Bind(PlaceOf(2, 0), FSlot::MakeSelf(), TEXT("test"));
	SB::PressCommandForTests(SB::SlotCommand(PlaceOf(2, 0)));
	TestEqual(TEXT("a row not shown takes its key"), F.Calls.Num() ? F.Calls.Last() : FString(), FString(TEXT("self")));
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(3));
	TestEqual(TEXT("an empty slot's key does nothing"), F.Calls.Num(), 0);
	SB::PressCommandForTests(SB::PageCommand(true));
	TestEqual(TEXT("Next Page"), SB::Book().Page, 1);
	SB::Bind(PlaceOf(2, 0), FSlot::MakeSpell(1790, TEXT("Acid Streak I"), 0), TEXT("test"));
	SB::PressCommandForTests(SB::SlotCommand(PlaceOf(2, 0)));
	TestEqual(TEXT("the key acts on the page shown"), F.Calls.Num() ? F.Calls.Last() : FString(), FString(TEXT("cast 1790")));
	SB::PressCommandForTests(SB::PageCommand(false));
	SB::PressCommandForTests(SB::PageCommand(false));
	TestEqual(TEXT("Previous Page from page 1: page 8"), SB::Book().Page, 7);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The windows through Slate's input path

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsWindowTest, "ACE.Personal.UI.ShortcutBars.Window",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsWindow"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SyncWindowsForTests();
	TestTrue(TEXT("both menus open"), PersonalUIWindows::IsOpen(SB::MainId) && PersonalUIWindows::IsOpen(SB::AuxId));
	// The boxes on the pack windows' grid (2026-11-29), the thin line and the dark edge (2 px at 100%) outside them.
	TestEqual(TEXT("three rows: 542 by 168 and the frame"), Desk.Rect(SB::MainId).Size(), FIntPoint(542 + 4, 168 + 4));
	TestEqual(TEXT("the Auxiliary Menu: 350 by 98 and the frame"), Desk.Rect(SB::AuxId).Size(), FIntPoint(350 + 4, 98 + 4));
	for (const int32 Rows : {4, 2, 1, 3})
	{
		SB::SetRows(Rows);
		SB::SyncWindowsForTests();
		const FIntPoint Size = Desk.Rect(SB::MainId).Size() - FIntPoint(4, 4);
		AddInfo(FString::Printf(TEXT("%d rows: %d by %d"), Rows, Size.X, Size.Y));
		TestTrue(FString::Printf(TEXT("%d rows: its size"), Rows), Rows == 1 ? FMath::Abs(Size.X - 557) <= 2 && Size.Y == 84 : Size == FIntPoint(542, 42 + 42 * Rows));
	}
	Desk.MoveTo(SB::MainId, FIntPoint(200, 500));
	Desk.MoveTo(SB::AuxId, FIntPoint(900, 500));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(SB::MainId);
	const TSharedPtr<SPersonalUIShortcutBar> AuxBar = BarOf(SB::AuxId);
	if (!TestTrue(TEXT("the bars' widgets"), Main && AuxBar))
	{
		return false;
	}
	// A click on a slot uses it (the page shown).
	SB::Bind(0, FSlot::MakeSpell(1790, TEXT("Acid Streak I"), 0), TEXT("test"));
	Scene.Click(Middle(RectOf(Main->GetSlot(0))));
	TestEqual(TEXT("a click casts"), F.Calls.Num() ? F.Calls.Last() : FString(), FString(TEXT("cast 1790")));
	// The arrows: up is the next page, down the previous; after 8 comes 1.
	Scene.Click(Middle(RectOf(Main->GetArrow(0))));
	TestEqual(TEXT("the up arrow: page 2"), SB::Book().Page, 1);
	Scene.Click(Middle(RectOf(Main->GetArrow(1))));
	Scene.Click(Middle(RectOf(Main->GetArrow(1))));
	TestEqual(TEXT("the down arrow from page 1: page 8"), SB::Book().Page, 7);
	Scene.Click(Middle(RectOf(Main->GetArrow(0))));
	TestEqual(TEXT("the up arrow from page 8: page 1"), SB::Book().Page, 0);
	// Drags: slot to slot swaps, onto the bar's own ground nothing, out of the bar clears.
	SB::Bind(1, FSlot::MakeAttack(true, HeightHigh), TEXT("test"));
	Scene.Drag(Middle(RectOf(Main->GetSlot(0))), Middle(RectOf(Main->GetSlot(1))));
	TestTrue(TEXT("a drag onto another slot swaps"), SB::Book().Shown(0).Kind == EKind::Missile && SB::Book().Shown(1).Kind == EKind::Spell);
	const FIntRect Name = RectOf(Main->GetHeadSpace());
	Scene.Drag(Middle(RectOf(Main->GetSlot(1))), Middle(Name));
	TestTrue(TEXT("onto the bar's head: nothing"), SB::Book().Shown(1).Kind == EKind::Spell);
	Scene.Drag(Middle(RectOf(Main->GetSlot(1))), FIntPoint(100, 100));
	TestTrue(TEXT("out of the bar: cleared"), SB::Book().Shown(1).IsEmpty());
	// The slot menu: Set Key..., Add Macro... (Edit Macro... for an attack), Clear Slot.
	Scene.Click(Middle(RectOf(Main->GetSlot(0))), EKeys::RightMouseButton);
	TestTrue(TEXT("a right click opens the menu"), Main->GetMenu().IsValid());
	// Automation build B: a function's slot has Edit Macro... first.
	TestEqual(TEXT("its items (an attack: Edit Macro... first)"), FString::Join(SB::MenuItems(false, 0), TEXT(", ")), FString(TEXT("Edit Macro..., Set Key..., Clear Slot")));
	TestEqual(TEXT("an empty slot: Add Macro..."), FString::Join(SB::MenuItems(false, 7), TEXT(", ")), FString(TEXT("Set Key..., Add Macro..., Clear Slot")));
	if (const TSharedPtr<SPersonalUIMenu> Menu = StaticCastSharedPtr<SPersonalUIMenu>(Main->GetMenu()))
	{
		// The rows through the input path: the third is Clear Slot.
		const FIntRect M = RectOf(Menu);
		const int32 RowH = PersonalUISizes::Px(PersonalUISizes::ESize::MenuRowHeight, 100);
		Scene.Click(FIntPoint(M.Min.X + M.Width() / 2, M.Min.Y + 2 + RowH * 2 + RowH / 2));
		TestTrue(TEXT("Clear Slot"), SB::Book().Shown(0).IsEmpty());
	}
	TestEqual(TEXT("the auxiliary bar's menu"), FString::Join(SB::MenuItems(true, 0), TEXT(", ")), FString(TEXT("Set Key..., Clear Slot")));
	// Key labels and their option; the tooltip.
	TestEqual(TEXT("slot 1's key label"), Main->GetSlot(0)->GetKeyLabel(), FString(TEXT("1")));
	TestEqual(TEXT("slot 13's key label"), Main->GetSlot(12)->GetKeyLabel(), FString(TEXT("C+1")));
	SB::SetShowKeyLabels(false);
	TestTrue(TEXT("Show Key Labels off: none"), Main->GetSlot(0)->GetKeyLabel().IsEmpty());
	SB::SetShowKeyLabels(true);
	SB::Bind(2, FSlot::MakeSpell(5000, TEXT("Unknown Spell"), 0), TEXT("test"));
	const TArray<FString> Tip = Main->GetSlot(2)->TipLines();
	TestTrue(TEXT("the tooltip: its key and why it is not ready"), Main->GetSlot(2)->TipTitle() == TEXT("Unknown Spell") && Tip.Contains(TEXT("Key: 3")) && Tip.Contains(TEXT("This spell is not known.")));
	// Pin: the head and line hidden; only the ground around the slots is the bar.
	Scene.Click(Middle(RectOf(Main->GetPinButton())));
	TestTrue(TEXT("Pin"), Desk.IsPinned(SB::MainId) && !Main->IsChromeShown());
	Scene.Paint();
	const FIntRect Window = Desk.Rect(SB::MainId);
	TestFalse(TEXT("pinned: the head is not the bar"), Main->IsOver(FVector2D(Middle(Name))));
	TestTrue(TEXT("pinned: its slots are"), Main->IsOver(FVector2D(Middle(RectOf(Main->GetSlot(5))))));
	// Pinned (2026-11-29): the box's width, 8 css px above the slots (the box starts 2 px in, the slots 2 + 36).
	TestEqual(TEXT("pinned: the box's width, 8 above the slots"), Main->GetPinnedPx(), FIntRect(2, 30, 2 + 542, 2 + 168));
	PersonalUIWindows::SetPinned(SB::MainId, false);
	// Opacity.
	SB::SetOpacityLive(20);
	TestTrue(TEXT("20%"), FMath::IsNearlyEqual(SB::GroundAlpha(), .2f));
	SB::SaveOpacity();
	TestEqual(TEXT("saved"), SB::Opacity(), 20);
	SB::SetOpacityLive(60);
	SB::SaveOpacity();
	// The auxiliary bar: a click uses the shortcut, a drag moves it, a drag out removes it.
	F.AuxItems[0] = 0x80000010;
	F.Stacks.Add(0x80000010, 12);
	Scene.Paint();
	TestEqual(TEXT("its count"), AuxBar->GetSlot(0)->GetCountText(), FString(TEXT("12")));
	Scene.Click(Middle(RectOf(AuxBar->GetSlot(0))));
	TestEqual(TEXT("a click uses the shortcut"), F.Calls.Last(), FString(TEXT("aux use 1")));
	Scene.Drag(Middle(RectOf(AuxBar->GetSlot(0))), Middle(RectOf(AuxBar->GetSlot(4))));
	TestTrue(TEXT("a drag moves it"), F.AuxItems[4] == 0x80000010 && F.AuxItems[0] == 0);
	Scene.Drag(Middle(RectOf(AuxBar->GetSlot(4))), FIntPoint(100, 100));
	TestTrue(TEXT("a drag out removes it"), F.AuxItems[4] == 0 && F.Calls.Last() == TEXT("aux remove 5"));
	// Show Auxiliary Shortcut Menu.
	SB::SetShowAuxBar(false);
	SB::SyncWindowsForTests();
	TestFalse(TEXT("Show Auxiliary Shortcut Menu off: hidden"), PersonalUIWindows::IsOpen(SB::AuxId));
	SB::SetShowAuxBar(true);
	// Fixes after build 3: a running macro adds no line under the slots; the window keeps its place and size.
	SB::SetMacroClockForTests(10.0);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	const FIntRect Before = Desk.Rect(SB::MainId);
	SB::Bind(3, FSlot::MakeMacro(TEXT("Wait"), 0x06004CF7, TEXT("/say a\n/wait 5000\n/say b"), 0), TEXT("test"));
	SB::Use(3, TEXT("test"));
	SB::SyncWindowsForTests();
	Scene.Paint();
	Scene.Paint();
	TestTrue(TEXT("a macro runs"), SB::IsMacroRunning());
	TestEqual(TEXT("the window keeps its place and size while a macro runs"), Desk.Rect(SB::MainId), Before);
	SB::StopMacro(TEXT("test"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// 2026-11-29: the slot grid, the names, the - and + buttons, the Auxiliary Menu

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsGridTest, "ACE.Personal.UI.ShortcutBars.Grid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsGridTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace W = PersonalUIShortcutBarsWidgets;
	namespace G = PersonalUISlotGrid;
	// One source (PersonalUISlotGrid.h): 40 css px slots, 2 apart, the pack window's padding; the size table's values at a step.
	TestTrue(TEXT("the grid's css numbers"), G::SlotCss == 40.f && G::GapCss == 2.f && G::PadTopCss == 6.f && G::HeadGapCss == 6.f && G::PadSideCss == 8.f && G::PadBottomCss == 8.f);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		TestEqual(At + TEXT("the slot is the size table's"), G::SlotPx(Step), PersonalUISizes::Px(PersonalUISizes::ESize::ItemSlot, Step));
		TestEqual(At + TEXT("the gap is the size table's space-1"), G::GapPx(Step), PersonalUISizes::Px(PersonalUISizes::ESize::Space1, Step));
		const int32 Pitch = G::PitchPx(Step);
		const int32 Frame = W::FramePx(Step);
		// The pack windows, the Backpack page, the Shortcut Menu and the Auxiliary Menu read the same numbers.
		TestEqual(At + TEXT("the Backpack page's row step is the grid's"), PersonalUIBackpack::RowStepPx(Step), Pitch);
		// Plan 57: the side packs' windows are gone; the main pack's window is the 8-slot pack window.
		const FIntPoint Pack8 = PersonalUIPackWindows::MainInsidePx(Step, 2);
		TestEqual(At + TEXT("an 8-slot pack window's inside"), Pack8.X, G::PadLeftPx(Step) + G::RunPx(8, Step) + G::PadRightPx(Step));
		TestEqual(At + TEXT("an 8-slot pack window is the target window's box (350 css px at the step)"), Pack8.X, PersonalUITargetToolbar::Layout(Step).Ground.Width());
		TestTrue(At + TEXT("the side pads: 8 css px, whole pixels, the left the smaller half"), G::PadLeftPx(Step) <= G::PadRightPx(Step) && G::PadRightPx(Step) - G::PadLeftPx(Step) <= 1
			&& FMath::Abs(G::PadLeftPx(Step) - Css(8.f, Step)) <= 1);
		const W::FLayoutPx Aux = W::Layout(Step, true, 2);
		TestEqual(At + TEXT("the Auxiliary Menu is an 8-slot pack window's width"), Aux.Box.Width(), Pack8.X);
		TestEqual(At + TEXT("the Auxiliary Menu: 8 all around, two rows"), Aux.Box.Height(), 2 * G::PadSidePx(Step) + G::RunPx(2, Step));
		TestEqual(At + TEXT("the Auxiliary Menu: 16 slots"), Aux.Slots.Num(), 16);
		for (const int32 Rows : {1, 2, 3, 4})
		{
			const W::FLayoutPx L = W::Layout(Step, false, Rows);
			const FString R = At + FString::Printf(TEXT("%d rows: "), Rows);
			TestEqual(R + TEXT("the box inside the frame"), L.Box, FIntRect(Frame, Frame, L.Size.X - Frame, L.Size.Y - Frame));
			TestEqual(R + TEXT("the height"), L.Box.Height(), G::SlotsTopPx(Step) + G::RunPx(Rows, Step) + G::PadBottomPx(Step));
			if (Rows > 1)
			{
				TestEqual(R + TEXT("the width: the column 20, 4, twelve slots, 8 at each side"), L.Box.Width(), G::PadLeftPx(Step) + G::PadRightPx(Step) + Css(20.f, Step) + Css(4.f, Step) + G::RunPx(12, Step));
			}
			// The slots: 2 apart both ways, 8 from the box's right and bottom.
			bool bGrid = true;
			for (int32 I = 1; I < L.Slots.Num(); ++I)
			{
				const FIntRect& A = L.Slots[I - 1];
				const FIntRect& B = L.Slots[I];
				bGrid &= (B.Min.Y == A.Min.Y && B.Min.X - A.Min.X == Pitch) || (B.Min.Y - A.Min.Y == Pitch);
			}
			TestTrue(R + TEXT("slots 2 apart both ways"), bGrid);
			TestEqual(R + TEXT("8 right of the slots"), L.Box.Max.X - L.SlotArea.Max.X, G::PadRightPx(Step));
			TestEqual(R + TEXT("8 under the slots"), L.Box.Max.Y - L.SlotArea.Max.Y, G::PadBottomPx(Step));
			// Pinned: the same width, the slots in place, 8 above them.
			TestEqual(R + TEXT("pinned: the box's width"), L.Pinned.Width(), L.Box.Width());
			TestEqual(R + TEXT("pinned: 8 above the slots"), L.SlotArea.Min.Y - L.Pinned.Min.Y, G::PadSidePx(Step));
			TestEqual(R + TEXT("pinned: 8 under the slots"), L.Pinned.Max.Y - L.SlotArea.Max.Y, G::PadBottomPx(Step));
		}
	}
	// At 100% the rect file's numbers: 542 wide; 126, 168, 210 high; one row 84; pinned 542 by 140; the Auxiliary Menu 350 by 98.
	const W::FLayoutPx L3 = W::Layout(100, false, 3);
	TestEqual(TEXT("100%: 3 rows 542 by 168"), L3.Box.Size(), FIntPoint(542, 168));
	TestEqual(TEXT("100%: 2 rows 126"), W::Layout(100, false, 2).Box.Height(), 126);
	TestEqual(TEXT("100%: 4 rows 210"), W::Layout(100, false, 4).Box.Height(), 210);
	TestEqual(TEXT("100%: one row 84"), W::Layout(100, false, 1).Box.Height(), 84);
	TestEqual(TEXT("100%: pinned 542 by 140"), L3.Pinned.Size(), FIntPoint(542, 140));
	TestEqual(TEXT("100%: the Auxiliary Menu 350 by 98"), W::Layout(100, true, 2).Box.Size(), FIntPoint(350, 98));
	TestEqual(TEXT("100%: the head: -, + and Pin, 24, 4 apart, 28 css px left of Close at the head's right (after-merge build 3)"), FString::Printf(TEXT("%d %d %d %d %d"), L3.Smaller.Min.X, L3.Larger.Min.X, L3.Pin.Min.X, L3.Pin.Max.X, L3.Close.Max.X),
		FString::Printf(TEXT("%d %d %d %d %d"), 2 + 454 - 28, 2 + 482 - 28, 2 + 510 - 28, 2 + 534 - 28, 2 + 534));
	TestEqual(TEXT("100%: the css sizes"), W::MainSizeCss(3), FVector2D(542.0, 168.0));
	TestEqual(TEXT("100%: the Auxiliary Menu's css size"), W::AuxSizeCss(), FVector2D(350.0, 98.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsNamesTest, "ACE.Personal.UI.ShortcutBars.Names",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsNamesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	namespace KB = PersonalUIKeybinds;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsNames"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Desk.SetScreen(FIntPoint(1600, 900), 100);
	SB::SyncWindowsForTests();
	FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(SB::MainId), Aux = BarOf(SB::AuxId);
	if (!TestTrue(TEXT("both menus"), Main && Aux))
	{
		return false;
	}
	// HUD sizes (2026-11-29, ShortcutMenu_title.png): no name in the head; its empty part is an empty box. No text anywhere in the
	// window reads the name. The Auxiliary Menu has no head.
	const TSharedPtr<SWidget> HeadSpace = Main->GetHeadSpace();
	TestTrue(TEXT("the head's empty part: an empty box"), HeadSpace.IsValid() && HeadSpace->GetChildren()->Num() == 1
		&& HeadSpace->GetChildren()->GetChildAt(0) == SNullWidget::NullWidget);
	TArray<FString> Texts;
	TFunction<void(const TSharedRef<SWidget>&)> Walk = [&Texts, &Walk](const TSharedRef<SWidget>& W)
	{
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			Texts.Add(StaticCastSharedRef<STextBlock>(W)->GetText().ToString());
		}
		FChildren* C = W->GetChildren();
		for (int32 I = 0; C && I < C->Num(); ++I)
		{
			Walk(C->GetChildAt(I));
		}
	};
	Walk(Main.ToSharedRef());
	TestFalse(FString::Printf(TEXT("no text reads the name (texts: %s)"), *FString::Join(Texts, TEXT(", "))), Texts.Contains(TEXT("Shortcut Menu")) || Texts.Contains(TEXT("Shortcut Bars")));
	TestFalse(TEXT("the Auxiliary Menu: no head, no Pin"), Aux->GetHeadSpace().IsValid() || Aux->GetPinButton().IsValid());
	// The head's empty part moves the window (the windows' rule: Quick-show held, or the UI unlocked); -, + and Pin stay at the right.
	{
		const FIntRect Before = Desk.Rect(SB::MainId);
		const FIntRect Space = RectOf(HeadSpace);
		const FIntPoint ArrowIn = RectOf(Main->GetArrow(0)).Min - Before.Min;
		// Plan 57: Clear Page, a fifth 24 px window button 4 before -; the empty part ends 4 before it.
		const FIntRect Clear = RectOf(Main->GetClearPageButton());
		TestTrue(TEXT("the empty part: from the head's left to 4 before Clear Page"), Space.Width() > 300 && Space.Max.X + 4 == Clear.Min.X);
		TestTrue(TEXT("Clear Page: 24 px, 4 before -, on the head's row"), Clear.Width() == 24 && Clear.Height() == 24 && Clear.Max.X + 4 == RectOf(Main->GetSmallerButton()).Min.X
			&& Clear.Min.Y == RectOf(Main->GetSmallerButton()).Min.Y);
		TestTrue(TEXT("-, + and Pin at the right, then Close"), RectOf(Main->GetPinButton()).Max.X == Before.Max.X - 2 - 8 - 28 && RectOf(Main->GetCloseButton()).Max.X == Before.Max.X - 2 - 8);
		Desk.Options.bQuickShow = true;
		Scene.Paint();
		const FIntPoint At = Middle(Space);
		const TSharedPtr<SWidget> Took = Scene.Press(At);
		TestTrue(TEXT("a press on the head's empty part is the frame's move"), Took.IsValid() && Desk.IsDragging() && Desk.GetDragZone() == EPersonalUIZone::Move);
		Desk.DragTo(FIntPoint(-120, -90), true);
		Scene.Release(At + FIntPoint(-120, -90));
		Scene.Paint();
		TestEqual(TEXT("dragged by its head: moved 120 left and 90 up"), Desk.Rect(SB::MainId).Min, Before.Min + FIntPoint(-120, -90));
		TestEqual(TEXT("the arrows where they were in the window"), RectOf(Main->GetArrow(0)).Min - Desk.Rect(SB::MainId).Min, ArrowIn);
		// Locked, without Quick-show: the head does nothing.
		Desk.Options = FPersonalUIDeskOptions();
		Scene.Paint();
		Scene.Press(Middle(RectOf(HeadSpace)));
		TestFalse(TEXT("locked: a press on the head moves nothing"), Desk.IsDragging());
		Scene.Release(Middle(RectOf(HeadSpace)));
		Desk.MoveTo(SB::MainId, Before.Min);
		Scene.Paint();
	}
	// The Keybinds group and the commands' page; Settings, Config (2026-11-30, the audit; before: Game Play): the group and its options.
	TestEqual(TEXT("the Keybinds group"), FString(KB::Groups()[KB::GroupShortcutBars]), FString(TEXT("Shortcut Menu")));
	const TSharedRef<SPersonalUISettingsPage> Page = SNew(SPersonalUISettingsPage).Page(EPersonalUISettingsPage::Config);
	TestTrue(TEXT("Config: the category Shortcut Menu Options"), Page->GetHeadingTexts().Contains(TEXT("Shortcut Menu Options")) && !Page->GetHeadingTexts().Contains(TEXT("Shortcut Bars")));
	TestTrue(TEXT("Config: Shortcut Menu Rows, Shortcut Menu Opacity, Show Auxiliary Shortcut Menu"), Page->GetSelect(TEXT("Shortcut Menu Rows")).IsValid()
		&& Page->GetPlaced().Contains(TEXT("content:slider track Shortcut Menu Opacity")) && Page->GetCheck(TEXT("Show Auxiliary Shortcut Menu")).IsValid());
	// The lines the player reads.
	TestEqual(TEXT("the full line"), FString(SB::FullLine), FString(TEXT("The Shortcut Menu is full.")));
	// The head buttons' tooltips.
	Main->GetSmallerButton()->ShowTipForTests();
	TestEqual(TEXT("-: Smaller"), Main->GetOpenTipTitle(), FString(TEXT("Smaller")));
	Main->CloseTip();
	Main->GetLargerButton()->ShowTipForTests();
	TestEqual(TEXT("+: Larger"), Main->GetOpenTipTitle(), FString(TEXT("Larger")));
	Main->CloseTip();
	// Saved keys and file names stay (nothing to carry over): the option keys and the window ids.
	TestEqual(TEXT("the window ids stay"), FString(SB::MainId) + TEXT(" ") + SB::AuxId, FString(TEXT("ShortcutBars AuxiliaryBar")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsScaleTest, "ACE.Personal.UI.ShortcutBars.Scale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsScaleTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsScale"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SyncWindowsForTests();
	FHitScene Scene(DeskRoot(), Screen);
	Desk.MoveTo(SB::MainId, FIntPoint(300, 600));
	Desk.MoveTo(SB::AuxId, FIntPoint(1000, 600));
	Scene.Paint();
	TestEqual(TEXT("the default: 100%"), SB::MenuScale(), 100);
	const FIntRect Start = Desk.Rect(SB::MainId);
	const FIntRect AuxStart = Desk.Rect(SB::AuxId);
	auto ClickButton = [&](bool bLarger)
	{
		const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(SB::MainId);
		const TSharedPtr<SPersonalUIShortcutHeadButton> B = Main ? (bLarger ? Main->GetLargerButton() : Main->GetSmallerButton()) : nullptr;
		const TSharedPtr<SWidget> Took = Scene.Click(Middle(RectOf(B)));
		Scene.Paint();
		return Took == B;
	};
	// + to 200% by clicks: 10 a click; the window keeps its bottom-left corner; its box is the layout at the step times the scale.
	for (int32 Want = 110; Want <= 200; Want += 10)
	{
		TestTrue(FString::Printf(TEXT("+ to %d%%: the click is the button's"), Want), ClickButton(true));
		TestEqual(FString::Printf(TEXT("+: %d%%"), Want), SB::MenuScale(), Want);
		const FIntRect R = Desk.Rect(SB::MainId);
		TestTrue(FString::Printf(TEXT("%d%%: the bottom-left corner kept (or on screen)"), Want), (R.Min.X == Start.Min.X && R.Max.Y == Start.Max.Y) || R.Min.Y == 0);
		const PersonalUIShortcutBarsWidgets::FLayoutPx L = PersonalUIShortcutBarsWidgets::Layout(SB::MenuPercent(), false, SB::Rows());
		TestEqual(FString::Printf(TEXT("%d%%: its size at %d%% of Interface Scale"), Want, Want), R.Size(), L.Size);
	}
	TestEqual(TEXT("200%: the box"), BarOf(SB::MainId)->GetLayout().Box.Size(), FIntPoint(1084, 336));
	// At its limit + is disabled: the disabled look, and a click does nothing.
	const TSharedPtr<SPersonalUIShortcutHeadButton> Larger = BarOf(SB::MainId)->GetLargerButton();
	TestTrue(TEXT("200%: + disabled"), Larger->IsAtLimit() && !Larger->CanAct() && Larger->GetPiece() == FName(TEXT("winbtn")) && Larger->GlyphColor() == PersonalUIText::InkDisabled());
	ClickButton(true);
	TestEqual(TEXT("200%: a click on + does nothing"), SB::MenuScale(), 200);
	TestFalse(TEXT("200%: - enabled"), BarOf(SB::MainId)->GetSmallerButton()->IsAtLimit());
	// The other windows follow Interface Scale only.
	TestEqual(TEXT("the Auxiliary Menu unchanged"), Desk.Rect(SB::AuxId), AuxStart);
	TestEqual(TEXT("the Auxiliary Menu drawn at Interface Scale"), BarOf(SB::AuxId)->GetPercent(), 100);
	// The textures from the nearest step: 200% of 100 is drawn with 160's.
	TestEqual(TEXT("200%: drawn at 200 per 100 css px"), BarOf(SB::MainId)->GetPercent(), 200);
	// - down to 80%.
	for (int32 Want = 190; Want >= 80; Want -= 10)
	{
		ClickButton(false);
		TestEqual(FString::Printf(TEXT("-: %d%%"), Want), SB::MenuScale(), Want);
	}
	const TSharedPtr<SPersonalUIShortcutHeadButton> Smaller = BarOf(SB::MainId)->GetSmallerButton();
	TestTrue(TEXT("80%: - disabled"), Smaller->IsAtLimit() && !Smaller->CanAct());
	ClickButton(false);
	TestEqual(TEXT("80%: a click on - does nothing"), SB::MenuScale(), 80);
	TestEqual(TEXT("80%: the bottom-left corner kept"), FIntPoint(Desk.Rect(SB::MainId).Min.X, Desk.Rect(SB::MainId).Max.Y), FIntPoint(Start.Min.X, Start.Max.Y));
	// The console.
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.Shortcuts scale 150"), *GLog, nullptr);
	TestEqual(TEXT("the console: 150%"), SB::MenuScale(), 150);
	TestEqual(TEXT("150%: the box"), PersonalUIShortcutBarsWidgets::Layout(SB::MenuPercent(), false, 3).Box.Size(), FIntPoint(813, 252));
	// Interface Scale 120% with the menu at 150%: 180 per 100 css px.
	PersonalUIScale::SetTestStep(120);
	Desk.SetScreen(Screen, 120);
	TestEqual(TEXT("Interface Scale 120% times 150%"), SB::MenuPercent(), 180);
	PersonalUIScale::SetTestStep(100);
	Desk.SetScreen(Screen, 100);
	// Stays on screen: at the right edge, scaled up.
	Desk.MoveTo(SB::MainId, FIntPoint(Screen.X, 200));
	SB::SetMenuScale(200, TEXT("test"));
	TestTrue(TEXT("200% at the right edge: on screen"), Desk.Rect(SB::MainId).Max.X <= Screen.X && Desk.Rect(SB::MainId).Min.X >= 0);
	// Snapping uses the scaled box: the Auxiliary Menu snapped under it meets its scaled bottom.
	const FIntRect M = Desk.Rect(SB::MainId);
	Desk.Options.bUiLocked = false;
	if (Desk.BeginDrag(SB::AuxId, EPersonalUIZone::Move))
	{
		const FIntRect A = Desk.Rect(SB::AuxId);
		Desk.DragTo(FIntPoint(M.Min.X + 3, M.Max.Y + 4) - A.Min, false);
		Desk.EndDrag();
	}
	TestEqual(TEXT("snapped under the scaled box"), Desk.Rect(SB::AuxId).Min, FIntPoint(M.Min.X, M.Max.Y));
	Desk.Options.bUiLocked = true;
	// Kept per character with the window's place: another character starts at 100%; back, 200% again.
	PersonalUIWindows::Save();
	PersonalUIHud::SetCharacterForTests(TEXT("test/shortcutbars2"));
	TestEqual(TEXT("another character: 100%"), SB::MenuScale(), 100);
	PersonalUIHud::SetCharacterForTests(TEXT("test/shortcutbars"));
	TestEqual(TEXT("back: 200%"), SB::MenuScale(), 200);
	FString Hud;
	FFileHelper::LoadFileToString(Hud, *PersonalUIHud::SavePath());
	TestTrue(TEXT("in the places file with the window's place"), Hud.Contains(TEXT("\"scale\":200")) || Hud.Contains(TEXT("\"scale\": 200")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAuxMenuTest, "ACE.Personal.UI.ShortcutBars.AuxMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAuxMenuTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace KB = PersonalUIKeybinds;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAuxMenu"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	// A pinned state saved from the bar before is dropped.
	{
		FPersonalUIWindowSaved Old;
		Old.bPinned = true;
		Desk.SetSaved(SB::AuxId, &Old);
	}
	SB::SyncWindowsForTests();
	TestFalse(TEXT("a saved pinned state dropped"), Desk.IsPinned(SB::AuxId));
	Desk.MoveTo(SB::AuxId, FIntPoint(600, 500));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Aux = BarOf(SB::AuxId);
	if (!TestTrue(TEXT("the Auxiliary Menu"), Aux.IsValid()))
	{
		return false;
	}
	// Two rows of eight: the server's shortcuts 1 to 16.
	TestEqual(TEXT("16 slots"), Aux->GetSlots().Num(), 16);
	TestEqual(TEXT("slot 9 is the second row's first"), Aux->GetLayout().Slots[8].Min, FIntPoint(Aux->GetLayout().Slots[0].Min.X, Aux->GetLayout().Slots[0].Min.Y + 42));
	TestEqual(TEXT("the last place is shortcut 16"), Aux->GetLayout().Places.Last(), 15);
	TestTrue(TEXT("no title, no Pin, always its line"), !Aux->GetHeadSpace().IsValid() && !Aux->GetPinButton().IsValid() && Aux->IsChromeShown());
	TestFalse(TEXT("the desk gives it no Pin"), Desk.FindSpec(SB::AuxId)->bPin);
	// Its slots through the input path: an item added, used and removed; slot 16 is the server's 16.
	F.AuxItems[15] = 0x80000010;
	Scene.Paint();
	Scene.Click(Middle(RectOf(Aux->GetSlot(15))));
	TestEqual(TEXT("slot 16 used"), F.Calls.Last(), FString(TEXT("aux use 16")));
	Scene.Drag(Middle(RectOf(Aux->GetSlot(15))), Middle(RectOf(Aux->GetSlot(0))));
	TestTrue(TEXT("moved to 1"), F.AuxItems[0] == 0x80000010 && F.AuxItems[15] == 0);
	Scene.Click(Middle(RectOf(Aux->GetSlot(0))), EKeys::RightMouseButton);
	TestEqual(TEXT("its menu"), FString::Join(SB::MenuItems(true, 0), TEXT(", ")), FString(TEXT("Examine, Set Key..., Clear Slot")));
	if (const TSharedPtr<SWidget> Menu = Aux->GetMenu())
	{
		Aux->GetAnchor()->Close();
	}
	// It moves by the windows' rule, as the vitals: locked, its ground and slots are no move band; with Quick-show held, anywhere on it
	// is (a press on a slot goes to the window's frame, not the slot) and the desk's drag moves it.
	const FIntRect Before = Desk.Rect(SB::AuxId);
	const FIntPoint SlotAt = Middle(RectOf(Aux->GetSlot(3)));
	TestFalse(TEXT("locked: no move band"), Desk.ZoneAt(SB::AuxId, SlotAt - Before.Min) == EPersonalUIZone::Move || Desk.BeginDrag(SB::AuxId, EPersonalUIZone::Move));
	Desk.Options.bQuickShow = true;
	TestEqual(TEXT("Quick-show: its slot is the move band"), Desk.ZoneAt(SB::AuxId, SlotAt - Before.Min), EPersonalUIZone::Move);
	const TSharedPtr<SWidget> Took = Scene.Press(SlotAt);
	Scene.Release(SlotAt);
	TestTrue(TEXT("Quick-show: a press on a slot is the window's, not the slot's"), Took.IsValid() && Took->GetType() == FName(TEXT("SPersonalUIFrameWindow")));
	if (Desk.BeginDrag(SB::AuxId, EPersonalUIZone::Move))
	{
		Desk.DragTo(FIntPoint(100, -50), false);
		Desk.EndDrag();
	}
	Desk.Options.bQuickShow = false;
	TestEqual(TEXT("Quick-show: moved"), Desk.Rect(SB::AuxId).Min, Before.Min + FIntPoint(100, -50));
	TestTrue(TEXT("Quick-show: the slot was not dragged out"), F.AuxItems[0] == 0x80000010);
	// Shortcut 17 and 18: no command; a saved key set at version 3 is upgraded once (their keys cleared, Shortcut 1's kept).
	KB::FKeySet Set = KB::DefaultSet();
	for (const int32 I : {0, 16, 17})
	{
		Set.Bindings.FindOrAdd(ACEInputBindings::Shortcut(I)).SetNum(ACEInputBindings::BindingSlots);
		Set.Bindings[ACEInputBindings::Shortcut(I)][0].Chord = FInputChord(I == 0 ? EKeys::F1 : I == 16 ? EKeys::F11 : EKeys::F12);
	}
	Set.Bindings[SB::SlotCommand(0)][0].Chord = FInputChord(EKeys::F5);
	TArray<FString> Report;
	KB::Upgrade(Set, &Report, 3);
	TestEqual(TEXT("version 3 to 4: Shortcut 17's key cleared"), Set.Bindings[ACEInputBindings::Shortcut(16)][0].Chord.Key, FKey());
	TestEqual(TEXT("version 3 to 4: Shortcut 18's key cleared"), Set.Bindings[ACEInputBindings::Shortcut(17)][0].Chord.Key, FKey());
	TestEqual(TEXT("version 3 to 4: Shortcut 1's key kept"), Set.Bindings[ACEInputBindings::Shortcut(0)][0].Chord.Key, FKey(EKeys::F1));
	TestEqual(TEXT("version 3 to 4: a slot key the player changed kept"), Set.Bindings[SB::SlotCommand(0)][0].Chord.Key, FKey(EKeys::F5));
	// Automation build 4 (2026-12-07): version 5 adds Find Target's Ctrl+F. Hide UI fixes (2026-12-08): version 6 adds Hide UI's Alt+X.
	// Interface on v179 (2026-12-10): version 7 adds the keys of the commands of his v168 and v174. Version 8 drops World panel's.
	TestEqual(TEXT("the key set's version"), KB::KeySetVersion, 8);
	AddInfo(TEXT("upgrade report: ") + FString::Join(Report, TEXT(" | ")));
	TestFalse(TEXT("Shortcut 17 is no Keybinds row"), KB::CommandsOf(KB::GroupShortcutBars).ContainsByPredicate([](const KB::FCommand& C) { return C.Key == ACEInputBindings::Shortcut(16); }));
	TestEqual(TEXT("Shortcut 17 is no menu's command"), SB::AuxCommandIndex(ACEInputBindings::Shortcut(16)), INDEX_NONE);
	// What the server holds in 17 and 18 is left alone: nothing reads or writes them.
	F.Calls.Reset();
	SB::SyncWindowsForTests();
	Scene.Paint();
	TestFalse(TEXT("nothing sent for 17 and 18"), F.Calls.ContainsByPredicate([](const FString& C) { return C.Contains(TEXT(" 17")) || C.Contains(TEXT(" 18")); }));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The macro window through its widgets

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMacroTest, "ACE.Personal.UI.ShortcutBars.Macro",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMacroTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMacro"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	const int32 Place = PlaceOf(2, 5);
	TestTrue(TEXT("Add Macro... opens it"), SB::OpenMacroWindow(Place, TEXT("test")) && SB::IsMacroWindowOpen());
	TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	if (!TestTrue(TEXT("the window"), W.IsValid()))
	{
		return false;
	}
	FHitScene Scene(SNew(SPersonalUIScaler)[W.ToSharedRef()], FIntPoint(900, 900));
	Scene.Paint();
	TestFalse(TEXT("New Macro"), W->IsEditing());
	TestEqual(TEXT("Hotkey: the slot's key as text"), W->GetHotkeyText(), FString(TEXT("Shift+6")));
	TestTrue(TEXT("All Icons chosen at first"), W->IsAll() && W->GetAllRadio()->IsEnabled());
	TestEqual(TEXT("the pager"), W->GetPagerText(), FString(TEXT("1 / 7 · 293 Icons")));
	TestEqual(TEXT("42 icons on a page"), W->GetGridSlots().Num(), PersonalUIShortcutMacro::PerPage);
	Scene.Click(Middle(RectOf(W->GetButton(TEXT("Next")))));
	TestEqual(TEXT("> : page 2"), W->GetPage(), 1);
	Scene.Click(Middle(RectOf(W->GetButton(TEXT("Previous")))));
	TestEqual(TEXT("< : page 1"), W->GetPage(), 0);
	W->SetSearch(TEXT("Mana Stone 1"));
	TestTrue(TEXT("the search finds by name"), W->NumIcons() > 0 && W->NumIcons() < 293);
	W->SetSearch(TEXT("0600101"));
	TestEqual(TEXT("the search finds by id"), W->NumIcons(), 16);
	W->SetSearch(FString());
	Scene.Paint();
	Scene.Click(Middle(RectOf(W->GetYoursRadio())));
	TestTrue(TEXT("Your Items and Spells"), !W->IsAll() && W->NumIcons() == 12);
	Scene.Click(Middle(RectOf(W->GetAllRadio())));
	Scene.Paint();
	Scene.Click(Middle(RectOf(W->GetGridSlots()[3])));
	TestEqual(TEXT("an icon picked"), W->GetIcon(), uint32(0x06001003));
	// Saving: an empty name refused with its line; then saved.
	W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom\n/wait 30000\n/f I'm home.")));
	TestFalse(TEXT("no name: not saved"), W->Save());
	TestEqual(TEXT("its line"), W->GetError(), FString(TEXT("Enter a macro name of 1 to 80 characters.")));
	W->GetNameInput()->SetText(FText::FromString(TEXT("Home")));
	W->GetDelayInput()->SetText(FText::FromString(TEXT("abc")));
	TestFalse(TEXT("a delay that is not a number"), W->Save());
	W->GetDelayInput()->SetText(FText::FromString(TEXT("250")));
	Scene.Paint();
	Scene.Click(Middle(RectOf(W->GetButton(TEXT("Save")))));
	TestFalse(TEXT("Save closes it"), SB::IsMacroWindowOpen());
	const FSlot Saved = SB::Book().Shown(Place);
	TestTrue(TEXT("the slot holds the macro"), Saved.Kind == EKind::Macro && Saved.Name == TEXT("Home") && Saved.Icon == 0x06001003 && Saved.MacroDelayMs == 250);
	// Edit Macro: the fields filled; Cancel changes nothing.
	SB::OpenMacroWindow(Place, TEXT("test"));
	W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	TestTrue(TEXT("Edit Macro with its fields"), W->IsEditing() && W->GetNameInput()->GetText().ToString() == TEXT("Home") && W->GetIcon() == 0x06001003);
	W->Cancel(TEXT("test"));
	TestTrue(TEXT("Cancel: closed, unchanged"), !SB::IsMacroWindowOpen() && SB::Book().Shown(Place) == Saved);
	// Automation build B: an attack or Target Self chosen in the selector, then Save Macro, fills the slot and closes the window.
	const TCHAR* Labels[] = {TEXT("Melee Low"), TEXT("Melee Medium"), TEXT("Melee High"), TEXT("Missile Low"), TEXT("Missile Medium"), TEXT("Missile High"), TEXT("Target Self")};
	for (const TCHAR* Label : Labels)
	{
		SB::OpenMacroWindow(Place, TEXT("test"));
		W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		FHitScene S2(SNew(SPersonalUIScaler)[W.ToSharedRef()], FIntPoint(900, 1100));
		S2.Paint();
		int32 Cell = INDEX_NONE;
		for (int32 I = 0; I < PersonalUIShortcutMacro::NumFunctions; ++I)
		{
			Cell = FString(PersonalUIShortcutMacro::FunctionName(PersonalUIShortcutMacro::EFunction(I))) == Label ? I : Cell;
		}
		// Automation build B tabs: the Function tab, by a click on it.
		S2.Click(Middle(RectOf(W->GetTabRow()->GetTabs()[1])));
		S2.Click(Middle(RectOf(W->GetFunctionCells()[Cell])));
		TestTrue(FString::Printf(TEXT("%s chosen, the window still open"), Label), SB::IsMacroWindowOpen() && W->GetFunctionText() == Label);
		S2.Paint();
		S2.Click(Middle(RectOf(W->GetButton(TEXT("Save")))));
		TestTrue(FString::Printf(TEXT("%s fills the slot and closes"), Label), !SB::IsMacroWindowOpen() && SB::Book().Shown(Place).Title() == Label);
	}
	// Automation build B tabs: while it is open the bars' keys work (it blocks nothing); they wait only while a field has the keyboard.
	SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
	SB::OpenMacroWindow(Place, TEXT("test"));
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(0));
	TestEqual(TEXT("not modal: the slot's key works while it is open"), F.Joined(), FString(TEXT("self")));
	W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	// The slot holds Target Self now: the window opened on Function; Macro Name is on the Macro tab.
	if (W)
	{
		W->ShowTab(PersonalUIShortcutMacro::ETab::Macro, TEXT("test"));
	}
	const TSharedPtr<SWidget> Field = W ? W->GetNameInput()->GetEditable() : nullptr;
	SB::SetKeyboardFocusForTests([Field] { return Field; });
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(0));
	TestEqual(TEXT("a field has the keyboard: the key waits"), F.Calls.Num(), 0);
	SB::SetKeyboardFocusForTests(nullptr);
	SB::CloseMacroWindow(TEXT("test"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Drops from the Spellbook and the Backpack

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsDropsTest, "ACE.Personal.UI.ShortcutBars.Drops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsDropsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsDrops"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Desk.SetScreen(FIntPoint(1600, 900), 100);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(200, 500));
	Desk.MoveTo(SB::AuxId, FIntPoint(900, 500));
	FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(SB::MainId);
	const TSharedPtr<SPersonalUIShortcutBar> AuxBar = BarOf(SB::AuxId);
	// A Spellbook double click: the first empty place of the page shown, the bottom row first (the Spellbook's own path).
	const int32 Added = PersonalUISpells::AddToDeck(1790, TEXT("test"));
	TestEqual(TEXT("a double click: the bottom row's first place"), SB::Book().Shown(0).Spell, 1790);
	AddInfo(FString::Printf(TEXT("AddToDeck gave the deck's slot %d"), Added));
	PersonalUISpells::AddToDeck(2054, TEXT("test"));
	TestEqual(TEXT("then the next"), SB::Book().Shown(1).Spell, 2054);
	// A Spellbook drag let go on a place (the Spellbook's own drop path).
	PersonalUISpells::DropSpell(1790, FVector2D(Middle(RectOf(Main->GetSlot(PlaceOf(2, 4))))), TEXT("test"));
	TestEqual(TEXT("a drag onto row 3, place 5"), SB::Book().Shown(PlaceOf(2, 4)).Spell, 1790);
	int32 Place = 0;
	TestTrue(TEXT("a spell on the auxiliary bar: taken, nothing bound"), SB::DropSpell(FVector2D(Middle(RectOf(AuxBar->GetSlot(0)))), 1790, Place) && Place == INDEX_NONE);
	// One item from the Backpack or a pack window.
	TestTrue(TEXT("an item onto a place"), SB::DropItem(FVector2D(Middle(RectOf(Main->GetSlot(5)))), 0x80000010) && SB::Book().Shown(5).Name == TEXT("Mana Stone"));
	TestTrue(TEXT("the main pack: target self"), SB::DropItem(FVector2D(Middle(RectOf(Main->GetSlot(6)))), Player) && SB::Book().Shown(6).Kind == EKind::Self);
	TestTrue(TEXT("an item onto the auxiliary bar: the server's shortcut"), SB::DropItem(FVector2D(Middle(RectOf(AuxBar->GetSlot(2)))), 0x80000010) && F.AuxItems[2] == 0x80000010);
	TestFalse(TEXT("elsewhere: not the bars'"), SB::DropItem(FVector2D(50.0, 50.0), 0x80000010));
	// Full: the line.
	SB::SetRows(1);
	for (int32 C = 0; C < Columns; ++C)
	{
		SB::Bind(C, FSlot::MakeSelf(), TEXT("test"));
	}
	TestEqual(TEXT("full: none"), SB::AddSpell(1790, TEXT("test")), INDEX_NONE);
	TestEqual(TEXT("its line"), F.Notices.Last(), FString(SB::FullLine));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The options on Settings, Config (2026-11-30, the audit: moved from Game Play)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsOptionsTest, "ACE.Personal.UI.ShortcutBars.Options",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsOptions"));
	TestEqual(TEXT("defaults: 3 rows"), SB::Rows(), 3);
	TestEqual(TEXT("60%"), SB::Opacity(), 60);
	TestTrue(TEXT("the auxiliary bar shown, key labels on, timers off"), SB::ShowAuxBar() && SB::ShowKeyLabels() && !SB::ShowTargetTimers());
	PersonalUIScale::SetTestStep(100);
	const TSharedRef<SPersonalUISettingsPage> Page = SNew(SPersonalUISettingsPage).Page(EPersonalUISettingsPage::Config);
	TestTrue(TEXT("the category's heading"), Page->GetHeadingTexts().Contains(TEXT("Shortcut Menu Options")));
	const TMap<FString, FIntRect>& Placed = Page->GetPlaced();
	// 2026-11-30 (gvbz, audit): the options are on the Config page, in that page's row sizes: the pieces in their order down the column,
	// each row 12 in from the column's sides. Audit fixes 2: the category Shortcut Menu Options, directly below User Interface Options.
	const TCHAR* Pieces[] = {TEXT("content:heading Shortcut Menu Options"), TEXT("content:select Shortcut Menu Rows"), TEXT("content:slider track Shortcut Menu Opacity"),
		TEXT("content:toggle Show Auxiliary Shortcut Menu"), TEXT("content:toggle Show Target Effect Timers"), TEXT("content:toggle Show Key Labels")};
	int32 LastBottom = -1;
	for (const TCHAR* Name : Pieces)
	{
		const FIntRect* R = Placed.Find(Name);
		if (TestTrue(FString::Printf(TEXT("%s is on the Config page"), Name), R != nullptr))
		{
			TestTrue(FString::Printf(TEXT("%s under the piece before it (%d, after %d)"), Name, R->Min.Y, LastBottom), R->Min.Y >= LastBottom);
			LastBottom = R->Max.Y;
		}
	}
	if (const FIntRect* Heading = Placed.Find(TEXT("content:heading Shortcut Menu Options")))
	{
		const FIntRect* Toggle = Placed.Find(TEXT("content:toggle Show Key Labels"));
		TestTrue(TEXT("the rows 12 in from the heading's left"), Toggle && Toggle->Min.X == Heading->Min.X + 12);
		const FIntRect* Other = Placed.Find(TEXT("content:heading User Interface Options"));
		TestTrue(TEXT("directly below User Interface Options, in its column"), Other && Heading->Min.X == Other->Min.X && Heading->Min.Y > Other->Max.Y);
	}
	// Each takes effect at once.
	if (!TestTrue(TEXT("the renamed options"), Page->GetSelect(TEXT("Shortcut Menu Rows")).IsValid() && Page->GetCheck(TEXT("Show Auxiliary Shortcut Menu")).IsValid()))
	{
		return false;
	}
	TestFalse(TEXT("no option keeps the old names"), Page->GetSelect(TEXT("Shortcut Bar Rows")).IsValid() || Page->GetCheck(TEXT("Show Auxiliary Bar")).IsValid());
	Page->GetSelect(TEXT("Shortcut Menu Rows"))->Pick(1);
	TestEqual(TEXT("Shortcut Menu Rows 2"), SB::Rows(), 2);
	for (const TCHAR* Label : {TEXT("Show Auxiliary Shortcut Menu"), TEXT("Show Target Effect Timers"), TEXT("Show Key Labels")})
	{
		Page->GetCheck(Label)->Click();
	}
	TestTrue(TEXT("the three toggles"), !SB::ShowAuxBar() && SB::ShowTargetTimers() && !SB::ShowKeyLabels());
	TestFalse(TEXT("after-merge build 2: no Vertical Vitals Bars on Config"), Page->GetCheck(TEXT("Vertical Vitals Bars")).IsValid());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The plugin entry

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsPluginEntryTest, "ACE.Personal.UI.ShortcutBars.PluginEntry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsPluginEntryTest::RunTest(const FString& Parameters)
{
	UACEPluginSubsystem* Plugins = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.OwningGameInstance && Context.OwningGameInstance->GetSubsystem<UACEPluginSubsystem>())
		{
			Plugins = Context.OwningGameInstance->GetSubsystem<UACEPluginSubsystem>();
			break;
		}
	}
	UGameInstance* GI = nullptr;
	if (!Plugins)
	{
		GI = NewObject<UGameInstance>(GEngine);
		GI->Init();
		Plugins = GI->GetSubsystem<UACEPluginSubsystem>();
	}
	ON_SCOPE_EXIT { if (GI) { GI->Shutdown(); } };
	if (!TestNotNull(TEXT("the plugin subsystem"), Plugins))
	{
		return false;
	}
	auto Find = [Plugins] { const TSharedPtr<FACEClientPlugin>* P = Plugins->Plugins.FindByPredicate([](const TSharedPtr<FACEClientPlugin>& E) { return E && E->Id == PersonalNewInterfacePlugin::Id; }); return P ? *P : nullptr; };
	TestFalse(TEXT("not registered while tests run (Thwargle's tests count the entries)"), Find().IsValid());
	PersonalNewInterfacePlugin::SetRegisterInTestsForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalNewInterfacePlugin::SetRegisterInTestsForTests(false);
		Plugins->Plugins.RemoveAll([](const TSharedPtr<FACEClientPlugin>& E) { return E && E->Id == PersonalNewInterfacePlugin::Id; });
	};
	PersonalNewInterfacePlugin::Register(*Plugins);
	const TSharedPtr<FACEClientPlugin> P = Find();
	if (!TestTrue(TEXT("registered"), P.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("its name"), P->Name, FString(TEXT("New Interface")));
	TestEqual(TEXT("its description"), P->Description, FString(TEXT("A new look for the windows, by gvbz. While it is on, Waypoint and the Action Deck are off.")));
	TestTrue(TEXT("no permissions, api 1, no controls"), P->Permissions.IsEmpty() && P->Api == 1 && P->DisplayControls() == TEXT("none") && !P->ShowSettings());
	TestFalse(TEXT("not an installed or catalog folder (no Uninstall)"), P->Directory.Contains(TEXT("ClientPlugins")));
	PersonalNewInterfacePlugin::Register(*Plugins);
	TestEqual(TEXT("once"), Plugins->Plugins.FilterByPredicate([](const TSharedPtr<FACEClientPlugin>& E) { return E && E->Id == PersonalNewInterfacePlugin::Id; }).Num(), 1);
	bool bOn = false;
	P->Enabled = true;
	TestTrue(TEXT("its switch is the interface's"), PersonalNewInterfacePlugin::IsEntryEnabled(bOn) && bOn);
	P->Enabled = false;
	TestTrue(TEXT("off"), PersonalNewInterfacePlugin::IsEntryEnabled(bOn) && !bOn);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pictures (-RenderOffscreen): every reference at every step (strict at 100%, reported at the others)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsPicturesTest, "ACE.Personal.UI.ShortcutBars.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	const TSharedPtr<FJsonObject> Rects = LoadRects(TEXT("shortcutbars_rects.json"));
	if (!Rects)
	{
		AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/shortcutbars_rects.json) are not on this computer: nothing to compare."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsPictures"));
	// The Auxiliary Menu's reference shows F1 and F2 on its first two slots (Shortcut 1 and 2 have no default key).
	{
		PersonalUIKeybinds::FKeySet Keys = PersonalUIKeybinds::DefaultSet();
		Keys.Bindings.FindOrAdd(ACEInputBindings::Shortcut(0)).SetNum(ACEInputBindings::BindingSlots);
		Keys.Bindings.FindOrAdd(ACEInputBindings::Shortcut(1)).SetNum(ACEInputBindings::BindingSlots);
		Keys.Bindings[ACEInputBindings::Shortcut(0)][0].Chord = FInputChord(EKeys::F1);
		Keys.Bindings[ACEInputBindings::Shortcut(1)][0].Chord = FInputChord(EKeys::F2);
		PersonalNewInterfaceKeys::ApplyActive(Keys);
	}
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	SB::SetWorldForTests({});
	// 2026-11-29: the references are drawn at 100% Shortcut Menu Opacity with Umber (the stone ground).
	SB::SetOpacityLive(100);
	SB::SaveOpacity();
	PersonalUIInterfaceLook::SetBackground(0);
	const FString Out = PictureDir() / TEXT("ShortcutBars");
	TArray<FString> Summary = {TEXT("Picture | step | worst rect (px, piece) | pixels outside the text and icons: mean, share > 24")};
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	struct FShot
	{
		const TCHAR* Name;
		int32 Rows;
		int32 Page;
		bool bAux;
		bool bPinned;
		bool bMenu;
		bool bMacro;
		/** After-merge build 3: Hide Blank Slots on; the menu's own scale; only at the 100% step; the shot whose slots are filled when this
		 *  one has no reference yet (its first run makes the picture and its rects, Out/<step>/<name>_rects.json). */
		bool bHideBlank = false;
		int32 Scale = 100;
		bool bOnly100 = false;
		const TCHAR* Template = nullptr;
		/** Fixes after build 3: a macro named Test runs on slot 1 of row 1, its shade held at the strong end of its pulse. */
		bool bRunningMacro = false;
		/** After-merge build 4a: the seven changers on the top row and five fire war spells on slots 8 to 12 of row 1 (the fire changer
		 *  marked); a cooldown cover of 30 seconds on slot 1 of row 1 (Target Self there). */
		bool bChangers = false;
		bool bCooldown = false;
		/** After-merge build 4b: the essence marks on slot 1 of row 1 (Target Self there), as testessence: 1 cast and fill, 2 paused and
		 *  fill, 3 cast and 0 uses (fixes after build 4b: the red 0, no blocked symbol). */
		int32 Essence = 0;
		/** Fixes after build 4b: uses left on slots 1 to 3 of row 1 (Target Self there), as testuses: 43 white, 3 yellow, 1 red. */
		bool bUses = false;
		/**
		 * Automation build 2: the six attacks on slots 1 to 6 of row 1 (melee high, medium, low, then missile), nothing else: 1 available
		 * (the melee three drawn in melee mode, the missile three in missile mode, put together in one picture), 2 in magic mode (not
		 * available). The six slots are also saved enlarged 3 times (<name>_x3.png).
		 */
		int32 Attacks = 0;
	};
	const FShot Shots[] = {
		{TEXT("ShortcutBars_3Rows"), 3, 0, false, false, false, false},
		{TEXT("ShortcutBars_Pinned"), 3, 0, false, true, false, false},
		{TEXT("ShortcutBars_4Rows"), 4, 1, false, false, false, false},
		{TEXT("ShortcutBars_2Rows"), 2, 2, false, false, false, false},
		{TEXT("ShortcutBars_1Row"), 1, 7, false, false, false, false},
		{TEXT("ShortcutBars_SlotMenu"), 2, 0, false, false, true, false},
		{TEXT("AuxMenu"), 3, 0, true, false, false, false},
		{TEXT("Macro_New"), 3, 0, false, false, false, true},
		{TEXT("ShortcutBars_PinnedHideBlank"), 3, 0, false, true, false, false, true, 100, false, TEXT("ShortcutBars_Pinned")},
		{TEXT("ShortcutBars_Scale130"), 3, 0, false, false, false, false, false, 130, true, TEXT("ShortcutBars_3Rows")},
		{TEXT("ShortcutBars_MacroRunning"), 3, 0, false, false, false, false, false, 100, false, TEXT("ShortcutBars_3Rows"), true},
		{TEXT("ShortcutBars_Changers"), 2, 0, false, false, false, false, false, 100, false, TEXT("ShortcutBars_2Rows"), false, true, false},
		{TEXT("ShortcutBars_Cooldown"), 3, 0, false, false, false, false, false, 100, false, TEXT("ShortcutBars_3Rows"), false, false, true},
		{TEXT("ShortcutBars_EssenceMarks"), 3, 0, false, false, false, false, false, 100, false, TEXT("ShortcutBars_3Rows"), false, false, false, 1},
		{TEXT("ShortcutBars_EssencePaused"), 3, 0, false, false, false, false, false, 100, false, TEXT("ShortcutBars_3Rows"), false, false, false, 2},
		{TEXT("ShortcutBars_EssenceEmpty"), 3, 0, false, false, false, false, false, 100, false, TEXT("ShortcutBars_3Rows"), false, false, false, 3},
		{TEXT("ShortcutBars_UsesLeft"), 3, 0, false, false, false, false, false, 100, false, TEXT("ShortcutBars_3Rows"), false, false, false, 0, true},
		{TEXT("ShortcutBars_Attacks"), 1, 7, false, false, false, false, false, 100, false, TEXT("ShortcutBars_1Row"), false, false, false, 0, false, 1},
		{TEXT("ShortcutBars_AttacksNotAvailable"), 1, 7, false, false, false, false, false, 100, false, TEXT("ShortcutBars_1Row"), false, false, false, 0, false, 2},
	};
	ON_SCOPE_EXIT
	{
		SB::StopMacro(TEXT("picture"));
		SB::SetMacroPulseHold({});
		SB::SetTestCooldown(INDEX_NONE, 0.0);
		SB::SetMacroClockForTests({});
		PersonalUIShortcutElements::SetSpellsForTests({});
		SB::SetTestEssenceMarks({});
		SB::SetTestUses({});
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1300.f, Step), Css(950.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		const int32 M = Css(24.f, Step);
		for (const FShot& Shot : Shots)
		{
			if (Shot.bOnly100 && Step != 100)
			{
				continue;
			}
			// Plan 48 fixes: with no palette rectangles at this step, the slots are the 100% reference's, and the whole picture is compared.
			const bool bWhole = PersonalUIWholePicture::At(Step);
			const int32 RefStep = PersonalUIWholePicture::RectsStep(Step);
			const FRef Ref = LoadRef(Rects, RefStep, Shot.Name);
			FPicture Reference;
			const bool bHaveRef = !bWhole && Ref.bValid && LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference);
			const bool bOwnSlots = bHaveRef || (bWhole && Ref.bValid);
			if (!bOwnSlots && !Shot.Template)
			{
				AddInfo(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			// After-merge build 3: a new picture's first run: its slots as its template's, the picture and its rects written, nothing compared.
			const FRef FillRef = bOwnSlots ? Ref : LoadRef(Rects, RefStep, Shot.Template);
			SB::SetHideBlankSlots(Shot.bHideBlank);
			SB::StopMacro(TEXT("picture"));
			SB::SetMacroPulseHold({});
			SB::SetTestCooldown(INDEX_NONE, 0.0);
			SB::SetMacroClockForTests({});
			PersonalUIShortcutElements::SetSpellsForTests({});
			SB::SetTestEssenceMarks({});
			SB::SetTestUses({});
			PersonalUIWindows::CloseAll();
			SB::CloseMacroWindow(TEXT("picture"));
			Desk.SetSaved(SB::MainId, nullptr);
			Desk.SetSaved(SB::AuxId, nullptr);
			// The reference's slots: a filled one holds a spell (its icon is not compared), at the place its row and column give.
			SB::SetCharacterForTests(Server, Player + 7);
			SB::SetRows(Shot.Rows);
			SB::SetPage(Shot.Page, TEXT("picture"));
			for (int32 P = 0; P < Places; ++P)
			{
				SB::Clear(P, TEXT("picture"));
			}
			for (int32& Each : F.AuxItems)
			{
				Each = 0;
			}
			F.Stacks.Reset();
			const TArray<FRefPart> SlotParts = FillRef.Find(TEXT("ac-slot "));
			// The pack windows' grid: a slot and its gap (2026-11-29), at the menu's own scale.
			const double SlotW = 42.0 * RefStep / 100.0 * (bOwnSlots ? Shot.Scale : 100) / 100.0;
			if (!Shot.bMacro && SlotParts.Num())
			{
				double MinX = TNumericLimits<double>::Max(), MinY = TNumericLimits<double>::Max();
				for (const FRefPart& S : SlotParts)
				{
					MinX = FMath::Min(MinX, S.X);
					MinY = FMath::Min(MinY, S.Y);
				}
				const int32 RowsShown = Shot.bAux ? 2 : Shot.Rows;
				for (const FRefPart& S : SlotParts)
				{
					const int32 C = FMath::RoundToInt((S.X - MinX) / SlotW), D = FMath::RoundToInt((S.Y - MinY) / SlotW);
					if (!S.Cls.Contains(TEXT("filled")))
					{
						continue;
					}
					if (Shot.bAux)
					{
						F.AuxItems[D * AuxColumns + C] = 0x80000100 + D * AuxColumns + C;
					}
					else
					{
						SB::Bind(PlaceOf(RowAtDisplay(D, RowsShown), C), FSlot::MakeSpell(1000 + C, TEXT("Spell"), 0), TEXT("picture"));
					}
				}
				for (const FRefPart& P : FillRef.Find(TEXT("ac-slot__count")))
				{
					const int32 C = FMath::RoundToInt((P.X + P.W - MinX) / SlotW - 0.5), D = FMath::RoundToInt((P.Y - MinY) / SlotW - 0.5);
					const int32 Guid = 0x80000100 + D * AuxColumns + C;
					F.Stacks.Add(Guid, FCString::Atoi(*P.Text));
				}
			}
			if (Shot.bRunningMacro)
			{
				// Slot 1 of row 1 (the bottom row), as the console's testmacro.
				const int32 MacroPlace = PlaceOf(0, 0);
				SB::Bind(MacroPlace, FSlot::MakeMacro(TEXT("Test"), MainPackIcon, TEXT("/wait 3600000\n/say done"), 0), TEXT("picture"));
				SB::SetMacroPulseHold(100);
				// A macro starts only in the world: a test world for the start, then none again (the other slots keep their look).
				SB::SetWorldForTests(MagicWorld());
				TestTrue(FString::Printf(TEXT("%s: the macro runs"), *At), SB::Use(MacroPlace, TEXT("picture")) && SB::IsMacroRunning());
				SB::SetWorldForTests({});
			}
			if (Shot.bChangers)
			{
				// After-merge build 4a: the page's own slots, then the changers and five fire war spells (the tests' table).
				for (int32 P = 0; P < Places; ++P)
				{
					SB::Clear(P, TEXT("picture"));
				}
				PersonalUIShortcutElements::SetSpellsForTests(TestWar());
				SB::BindChangers(TEXT("picture"));
				const int32 Fire[] = {9001, 9101, 9201, 9401, 9501};
				for (int32 I = 0; I < UE_ARRAY_COUNT(Fire); ++I)
				{
					SB::Bind(PlaceOf(0, 7 + I), FSlot::MakeSpell(Fire[I], TEXT("Spell"), 0), TEXT("picture"));
				}
				TestEqual(FString::Printf(TEXT("%s: the fire changer marked"), *At), SB::PageElement(), int32(PersonalUIShortcutElements::Fire));
			}
			if (Shot.bCooldown)
			{
				// After-merge build 4a: as the console's testcooldown 30, the clock held so the cover shows 30.
				SB::Bind(PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("picture"));
				SB::SetMacroClockForTests(100.0);
				SB::SetTestCooldown(PlaceOf(0, 0), 30.0);
			}
			if (Shot.Essence)
			{
				// After-merge build 4b: as the console's testessence on slot 1 of row 1 (Target Self there).
				SB::Bind(PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("picture"));
				SB::FEssenceMarks Marks;
				Marks.bCast = Shot.Essence != 2;
				Marks.bPaused = Shot.Essence == 2;
				Marks.bFill = Shot.Essence != 3;
				SB::SetTestEssenceMarks(Marks);
				if (Shot.Essence == 3)
				{
					SB::SetTestUses({{PlaceOf(0, 0), 0}});
				}
			}
			if (Shot.bUses)
			{
				// Fixes after build 4b: as the console's testuses, on three slots: white, yellow and red.
				for (int32 C = 0; C < 3; ++C)
				{
					SB::Bind(PlaceOf(0, C), FSlot::MakeSelf(), TEXT("picture"));
				}
				SB::SetTestUses({{PlaceOf(0, 0), 43}, {PlaceOf(0, 1), 3}, {PlaceOf(0, 2), 1}});
			}
			if (Shot.Attacks)
			{
				// Automation build 2: the six attacks alone on the row.
				for (int32 P = 0; P < Places; ++P)
				{
					SB::Clear(P, TEXT("picture"));
				}
				for (int32 I = 0; I < 6; ++I)
				{
					SB::Bind(PlaceOf(0, I), FSlot::MakeAttack(I >= 3, HeightHigh + I % 3), TEXT("picture"));
				}
				SB::FWorld World = MagicWorld();
				if (Shot.Attacks == 1)
				{
					World.ConfirmedMode = int32(ACECombatMode::Melee);
				}
				SB::SetWorldForTests(World);
			}
			const TSharedRef<SWidget> Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[DeskRoot()];
			TSharedPtr<SWidget> Scene = Root;
			FIntRect WindowRect;
			TSharedPtr<SPersonalUIShortcutBar> Bar;
			TSharedPtr<SPersonalUIShortcutMacroWindow> MacroW;
			if (Shot.bMacro)
			{
				SB::Bind(PlaceOf(2, 5), FSlot(), TEXT("picture"));
				SB::OpenMacroWindow(PlaceOf(2, 5), TEXT("picture"));
				MacroW = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
				MacroW->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom\n/wait 30000\n/f I'm home.")));
				MacroW->PickIcon(MacroW->PageIcons()[0]);
				Scene = SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(M), PersonalUIScale::Units(M), 0.f, 0.f)[SNew(SPersonalUIScaler)[MacroW.ToSharedRef()]];
			}
			else
			{
				SB::SetMenuScale(Shot.Scale, TEXT("picture"));
				SB::SyncWindowsForTests();
				const TCHAR* Id = Shot.bAux ? SB::AuxId : SB::MainId;
				if (!Shot.bAux)
				{
					PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
				}
				Desk.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
				PersonalUIWindows::SetPinned(Id, Shot.bPinned);
				Bar = BarOf(Id);
			}
			Render(Scene.ToSharedRef(), Screen);
			if (Shot.bMenu && Bar)
			{
				const FRefPart MenuPart = Ref.Find(TEXT("ac-menu"))[0];
				const FIntRect W = Desk.Rect(SB::MainId);
				Bar->OpenMenu(0, FVector2D(W.Min) + FVector2D(MenuPart.X - Ref.WX, MenuPart.Y - Ref.WY) * (double(Step) / RefStep));
				Render(Scene.ToSharedRef(), Screen);
			}
			const FPicture Picture = Render(Scene.ToSharedRef(), Screen);
			if (Shot.bMacro)
			{
				WindowRect = RectOf(MacroW);
			}
			else
			{
				// The reference's window is the box; the thin line and the dark edge lie outside it.
				WindowRect = Desk.Rect(Shot.bAux ? SB::AuxId : SB::MainId);
				if (Shot.bPinned && Bar)
				{
					WindowRect = FIntRect(WindowRect.Min + Bar->GetPinnedPx().Min, WindowRect.Min + Bar->GetPinnedPx().Max);
				}
				else if (Bar)
				{
					WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
				}
			}
			// The reference's window at its 24 css px margin (the pinned one at its own place in the picture).
			const FIntPoint RefWindow = bHaveRef ? FIntPoint(FMath::RoundToInt(Ref.WX), FMath::RoundToInt(Ref.WY)) : FIntPoint(M, M);
			const FIntPoint Origin = WindowRect.Min - RefWindow;
			const FIntPoint From100 = bWhole && Shot.bMenu ? PersonalUIWholePicture::SizeFrom100(ThemeDir(), Shot.Name, Step) : FIntPoint::ZeroValue;
			const FIntPoint CropSize = bHaveRef ? FIntPoint(Reference.W, Reference.H) : From100.X > 0 ? From100 : WindowRect.Size() + FIntPoint(2 * M, 2 * M);
			FPicture Client = Crop(Picture, FIntRect(Origin, Origin + CropSize));
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			auto Local = [&Origin](const FIntRect& R) { return FIntRect(R.Min - Origin, R.Max - Origin); };
			if (Shot.Attacks && Bar)
			{
				// The six slots, enlarged 3 times (each pixel as a 3 by 3 block), and their looks.
				const FIntPoint WinAt = Desk.Rect(SB::MainId).Min;
				FIntRect Six;
				bool bAllReady = true, bNoneReady = true;
				// Available: the missile three as missile mode draws them, laid into the picture made in melee mode.
				FPicture Whole = Picture;
				if (Shot.Attacks == 1)
				{
					bool bMeleeReady = true, bMissileReady = true;
					for (int32 I = 0; I < 3; ++I)
					{
						const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(PlaceOf(0, I));
						bMeleeReady &= S.IsValid() && S->IsReadyLook();
					}
					SB::FWorld Missile = MagicWorld();
					Missile.ConfirmedMode = int32(ACECombatMode::Missile);
					SB::SetWorldForTests(Missile);
					Render(Scene.ToSharedRef(), Screen);
					const FPicture Second = Render(Scene.ToSharedRef(), Screen);
					for (int32 I = 3; I < 6; ++I)
					{
						const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(PlaceOf(0, I));
						bMissileReady &= S.IsValid() && S->IsReadyLook();
						if (S.IsValid())
						{
							const FIntRect R = RectOf(S);
							for (int32 Y = FMath::Max(0, R.Min.Y); Y < FMath::Min(Whole.H, R.Max.Y); ++Y)
							{
								for (int32 X = FMath::Max(0, R.Min.X); X < FMath::Min(Whole.W, R.Max.X); ++X)
								{
									Whole.Pixels[Y * Whole.W + X] = Second.Pixels[Y * Second.W + X];
								}
							}
						}
					}
					TestTrue(FString::Printf(TEXT("%s: %s: the melee slots available in melee mode, the missile slots in missile mode"), *At, Shot.Name), bMeleeReady && bMissileReady);
					Client = Crop(Whole, FIntRect(Origin, Origin + CropSize));
					SavePng(Base + TEXT(".png"), Client);
				}
				for (int32 I = 0; I < 6; ++I)
				{
					const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(PlaceOf(0, I));
					if (!TestTrue(FString::Printf(TEXT("%s: %s: attack slot %d is there"), *At, Shot.Name, I + 1), S.IsValid() && S->IsFilled()))
					{
						continue;
					}
					const FIntRect R = RectOf(S);
					Six = I == 0 ? R : FIntRect(FIntPoint(FMath::Min(Six.Min.X, R.Min.X), FMath::Min(Six.Min.Y, R.Min.Y)), FIntPoint(FMath::Max(Six.Max.X, R.Max.X), FMath::Max(Six.Max.Y, R.Max.Y)));
					bAllReady &= S->IsReadyLook();
					bNoneReady &= !S->IsReadyLook();
				}
				TestTrue(FString::Printf(TEXT("%s: %s: the six slots' look"), *At, Shot.Name), Shot.Attacks == 2 ? bNoneReady : !bAllReady && !bNoneReady);
				const int32 Pad = Css(4.f, Step);
				const FPicture Cut = Crop(Whole, FIntRect(Six.Min - FIntPoint(Pad, Pad), Six.Max + FIntPoint(Pad, Pad)));
				FPicture Big;
				Big.W = Cut.W * 3;
				Big.H = Cut.H * 3;
				Big.Pixels.SetNumUninitialized(Big.W * Big.H);
				for (int32 Y = 0; Y < Big.H; ++Y)
				{
					for (int32 X = 0; X < Big.W; ++X)
					{
						Big.Pixels[Y * Big.W + X] = Cut.Pixels[(Y / 3) * Cut.W + X / 3];
					}
				}
				SavePng(Base + TEXT("_x3.png"), Big);
				SB::SetWorldForTests({});
			}
			if (Bar)
			{
				// After-merge build 3: the client's own rects of the picture, in the rects file's form (the new pictures' entries).
				const PersonalUIShortcutBarsWidgets::FLayoutPx& DL = Bar->GetLayout();
				const FIntPoint WinAt = Desk.Rect(Shot.bAux ? SB::AuxId : SB::MainId).Min;
				TArray<TSharedPtr<FJsonValue>> Parts;
				auto Part = [&](const FString& Cls, const FIntRect& Abs, const FString& Text, const FString& Label)
				{
					const FIntRect R = Local(Abs);
					TSharedRef<FJsonObject> P = MakeShared<FJsonObject>();
					P->SetStringField(TEXT("cls"), Cls);
					P->SetArrayField(TEXT("rect"), {MakeShared<FJsonValueNumber>(R.Min.X), MakeShared<FJsonValueNumber>(R.Min.Y), MakeShared<FJsonValueNumber>(R.Width()), MakeShared<FJsonValueNumber>(R.Height())});
					if (!Text.IsEmpty())
					{
						P->SetStringField(TEXT("text"), Text);
					}
					if (!Label.IsEmpty())
					{
						P->SetStringField(TEXT("label"), Label);
					}
					Parts.Add(MakeShared<FJsonValueObject>(P));
				};
				Part(Shot.bPinned ? TEXT("ac-packwin sbw sbpin") : TEXT("ac-packwin sbw"), WindowRect, FString(), FString());
				for (int32 I = 0; I < DL.Slots.Num(); ++I)
				{
					const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(DL.Places[I]);
					Part(S && S->IsFilled() ? TEXT("ac-slot ac-slot--icon ac-slot--filled") : TEXT("ac-slot ac-slot--icon"), FIntRect(WinAt + DL.Slots[I].Min, WinAt + DL.Slots[I].Max), FString(), FString());
				}
				for (int32 I = 0; I < DL.Slots.Num(); ++I)
				{
					const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(DL.Places[I]);
					const FIntRect K = S && !S->IsHiddenBlank() ? S->KeyBoxPx() : FIntRect();
					if (K.Area() > 0)
					{
						Part(TEXT("k"), FIntRect(WinAt + DL.Slots[I].Min + K.Min, WinAt + DL.Slots[I].Min + K.Max), S->GetKeyLabel(), FString());
					}
				}
				if (!Shot.bAux)
				{
					if (!Shot.bPinned)
					{
						Part(TEXT("ac-winbtn"), FIntRect(WinAt + DL.Smaller.Min, WinAt + DL.Smaller.Max), FString(TEXT("\x2212")), TEXT("Smaller"));
						Part(TEXT("ac-winbtn"), FIntRect(WinAt + DL.Larger.Min, WinAt + DL.Larger.Max), TEXT("+"), TEXT("Larger"));
						Part(TEXT("ac-winbtn"), FIntRect(WinAt + DL.Pin.Min, WinAt + DL.Pin.Max), FString(), TEXT("Pin"));
						Part(TEXT("ac-winbtn"), FIntRect(WinAt + DL.Close.Min, WinAt + DL.Close.Max), FString(), TEXT("Close"));
					}
					Part(TEXT("ar"), FIntRect(WinAt + DL.ArrowA.Min, WinAt + DL.ArrowA.Max), FString(), FString());
					Part(TEXT("ar"), FIntRect(WinAt + DL.ArrowB.Min, WinAt + DL.ArrowB.Max), FString(), FString());
					Part(TEXT("pn"), FIntRect(WinAt + DL.Number.Min, WinAt + DL.Number.Max), FString::FromInt(SB::Book().Page + 1), FString());
				}
				TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
				const FIntRect W = Local(WindowRect);
				Entry->SetArrayField(TEXT("window"), {MakeShared<FJsonValueNumber>(W.Min.X), MakeShared<FJsonValueNumber>(W.Min.Y), MakeShared<FJsonValueNumber>(W.Width()), MakeShared<FJsonValueNumber>(W.Height())});
				Entry->SetArrayField(TEXT("parts"), Parts);
				FString Json;
				FJsonSerializer::Serialize(Entry, TJsonWriterFactory<>::Create(&Json));
				FFileHelper::SaveStringToFile(Json, *(Base + TEXT("_rects.json")));
			}
			if (!bHaveRef)
			{
				if (bWhole)
				{
					PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base);
				}
				else
				{
					AddError(FString::Printf(TEXT("%s: %s has no reference yet: its picture and rects written (%s), nothing compared"), *At, Shot.Name, *Base));
				}
				SB::SetHideBlankSlots(false);
				SB::SetMenuScale(100, TEXT("picture"));
				PersonalUIWindows::SetPinned(SB::MainId, false);
				continue;
			}
			SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
			{
				// The made-up items' icons are left out.
				TArray<FIntRect> MadeUp;
				for (const FRefPart& P : Ref.Parts)
				{
					if (P.Cls.StartsWith(TEXT("ac-ico")))
					{
						MadeUp.Add(P.Px(2));
					}
				}
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base, MadeUp);
			}
			double Worst = 0.0;
			FString WorstPiece;
			auto Check = [&](const FString& Piece, const FIntRect& C, double X, double Y, double W, double H)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - X), FMath::Abs(C.Min.Y - Y)), FMath::Max(FMath::Abs(C.Width() - W), FMath::Abs(C.Height() - H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), X, Y, W, H);
				TestTrue(Text, Largest <= 2.0);
			};
			// The menu's reference: its window is the bar and the menu below it; the bar is its first part.
			const TArray<FRefPart> BarPart = Ref.Find(TEXT("ac-packwin "));
			if (Shot.bMenu && BarPart.Num())
			{
				Check(TEXT("window"), Local(WindowRect), BarPart[0].X, BarPart[0].Y, BarPart[0].W, BarPart[0].H);
			}
			else
			{
				Check(TEXT("window"), Local(WindowRect), Ref.WX, Ref.WY, Ref.WW, Ref.WH);
			}
			TArray<FIntRect> Skip;
			for (const FRefPart& P : Ref.Parts)
			{
				if (!P.Text.IsEmpty() || P.Cls.StartsWith(TEXT("g-")) || P.Cls.StartsWith(TEXT("ac-ico")) || P.Cls == TEXT("input") || P.Cls.StartsWith(TEXT("ac-input")))
				{
					Skip.Add(P.Px(2));
				}
			}
			if (Bar)
			{
				// The slots, in the reference's order (left to right, top to bottom), and their key labels.
				const TArray<FRefPart> RefSlots = Ref.Find(TEXT("ac-slot "));
				const PersonalUIShortcutBarsWidgets::FLayoutPx& L = Bar->GetLayout();
				const FIntRect WinNow = Desk.Rect(Shot.bAux ? SB::AuxId : SB::MainId);
				for (int32 I = 0; I < RefSlots.Num() && I < L.Slots.Num(); ++I)
				{
					const FIntRect C(WinNow.Min + L.Slots[I].Min, WinNow.Min + L.Slots[I].Max);
					Check(FString::Printf(TEXT("slot %d"), I + 1), Local(C), RefSlots[I].X, RefSlots[I].Y, RefSlots[I].W, RefSlots[I].H);
				}
				const TArray<FRefPart> Keys = Ref.Parts.FilterByPredicate([](const FRefPart& P) { return P.Cls == TEXT("k"); });
				for (const FRefPart& Key : Keys)
				{
					// The key's slot: the reference's slot it lies in.
					const int32 I = RefSlots.IndexOfByPredicate([&Key](const FRefPart& S) { return Key.X >= S.X && Key.X < S.X + S.W && Key.Y >= S.Y && Key.Y < S.Y + S.H; });
					if (!L.Places.IsValidIndex(I))
					{
						continue;
					}
					const FRefPart& Ki = Key;
					const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(L.Places[I]);
					const FIntRect K = S ? S->KeyBoxPx() : FIntRect();
					const FIntRect C(WinNow.Min + L.Slots[I].Min + K.Min, WinNow.Min + L.Slots[I].Min + K.Max);
					TestEqual(FString::Printf(TEXT("%s: %s key %d's text"), *At, Shot.Name, I + 1), S ? S->GetKeyLabel() : FString(), Ki.Text);
					Check(FString::Printf(TEXT("key %d"), I + 1), Local(C), Ki.X, Ki.Y, Ki.W, Ki.H);
				}
				if (!Shot.bAux && !Shot.bPinned)
				{
					// The head's -, + and Pin (2026-11-29): their places, and the marks centered on their buttons by their ink, as the reference's.
					const TArray<FRefPart> Buttons = Ref.Find(TEXT("ac-winbtn"));
					for (const FRefPart& B : Buttons)
					{
						const FIntRect R = B.Label == TEXT("Smaller") ? L.Smaller : B.Label == TEXT("Larger") ? L.Larger : B.Label == TEXT("Close") ? L.Close : L.Pin;
						Check(TEXT("button ") + B.Label, Local(FIntRect(WinNow.Min + R.Min, WinNow.Min + R.Max)), B.X, B.Y, B.W, B.H);
						if (!B.Text.IsEmpty())
						{
							const int32 In = Css(6.f, Step);
							const FIntRect Area(FMath::RoundToInt(B.X) + In, FMath::RoundToInt(B.Y) + In, FMath::RoundToInt(B.X + B.W) - In, FMath::RoundToInt(B.Y + B.H) - In);
							const FIntRect OwnArea = Local(FIntRect(WinNow.Min + R.Min + FIntPoint(In, In), WinNow.Min + R.Max - FIntPoint(In, In)));
							// The minus is dimmer at 80 (its line lies over two pixel rows).
							const int32 Level = Step == 80 ? 90 : 150;
							const FIntRect RefInk = InkBox(Reference, Area, Level), Ink = InkBox(Client, OwnArea, Level);
							const FString Text = FString::Printf(TEXT("%s: %s '%s' centered (ink %d,%d %dx%d, reference %d,%d %dx%d)"), *At, Shot.Name, *B.Label,
								Ink.Min.X, Ink.Min.Y, Ink.Width(), Ink.Height(), RefInk.Min.X, RefInk.Min.Y, RefInk.Width(), RefInk.Height());
							Summary.Add(Text);
							// gvbz's rule: a symbol is centered in its box by its ink. The reference draws both marks about 2 px below the button's
							// middle (CSS centers their line box, not their ink): checked against the button, the reference's offset reported.
							// The client's own button (its place is checked against the reference's above).
							const FIntRect Own = Local(FIntRect(WinNow.Min + R.Min, WinNow.Min + R.Max));
							const FVector2D Mid = FVector2D(Ink.Min + Ink.Max) / 2.0, BMid = FVector2D(Own.Min + Own.Max) / 2.0, RefMid = FVector2D(RefInk.Min + RefInk.Max) / 2.0;
							Summary.Add(FString::Printf(TEXT("%s: %s '%s': ink middle %.1f,%.1f; the button's %.1f,%.1f; the reference's ink %.1f,%.1f (%+.1f, %+.1f from the button's)"),
								*At, Shot.Name, *B.Label, Mid.X, Mid.Y, BMid.X, BMid.Y, RefMid.X, RefMid.Y, RefMid.X - BMid.X, RefMid.Y - BMid.Y));
							TestTrue(Text + FString::Printf(TEXT(", on the button's middle %.1f,%.1f"), BMid.X, BMid.Y), Ink.Width() > 0 && FMath::Abs(Mid.X - BMid.X) <= 1.0 && FMath::Abs(Mid.Y - BMid.Y) <= 1.0);
						}
					}
					TestEqual(At + TEXT(": the head's buttons (after-merge build 3: -, +, Pin and Close)"), Buttons.Num(), 4);
					const TArray<FRefPart> Arrows = Ref.Parts.FilterByPredicate([](const FRefPart& P) { return P.Cls == TEXT("ar"); });
					for (int32 I = 0; I < 2 && I < Arrows.Num(); ++I)
					{
						const FIntRect A = I == 0 ? L.ArrowA : L.ArrowB;
						Check(FString::Printf(TEXT("arrow %d"), I + 1), Local(FIntRect(WinNow.Min + A.Min, WinNow.Min + A.Max)), Arrows[I].X, Arrows[I].Y, Arrows[I].W, Arrows[I].H);
					}
					const TArray<FRefPart> Number = Ref.Parts.FilterByPredicate([](const FRefPart& P) { return P.Cls == TEXT("pn"); });
					if (Number.Num())
					{
						// The number's ink centered where the reference's is.
						const FIntRect RefInk = InkBox(Reference, Number[0].Px(3)), Ink = InkBox(Client, Number[0].Px(3));
						const FString Text = FString::Printf(TEXT("%s: %s the page number '%s' (ink %d,%d %dx%d, reference %d,%d %dx%d)"), *At, Shot.Name, *Number[0].Text,
							Ink.Min.X, Ink.Min.Y, Ink.Width(), Ink.Height(), RefInk.Min.X, RefInk.Min.Y, RefInk.Width(), RefInk.Height());
						Summary.Add(Text);
						TestTrue(Text, Ink.Width() > 0 && FMath::Abs((Ink.Min.X + Ink.Max.X) - (RefInk.Min.X + RefInk.Max.X)) <= 3 && FMath::Abs((Ink.Min.Y + Ink.Max.Y) - (RefInk.Min.Y + RefInk.Max.Y)) <= 3);
					}
				}
				if (Shot.bMenu)
				{
					const TArray<FRefPart> Items = Ref.Find(TEXT("ac-menu__item"));
					const TSharedPtr<SWidget> Menu = Bar->GetMenu();
					if (Menu && Items.Num())
					{
						const FRefPart MenuPart = Ref.Find(TEXT("ac-menu"))[0];
						// Automation build 3 step A: the reference is the client's picture with Examine first (four rows; the old one is in
						// Reference\Replaced\AutoBuild3).
						TestEqual(TEXT("the menu's rows as the reference's"), SB::MenuItems(false, 0).Num(), Items.Num());
						// The menu opens at its reference's place, which is between pixels at 80 and 120: against the nearest pixel.
						Check(TEXT("menu"), Local(RectOf(Menu)), FMath::RoundToDouble(MenuPart.X), FMath::RoundToDouble(MenuPart.Y), MenuPart.W, MenuPart.H);
					}
				}
			}
			if (MacroW)
			{
				// After-merge build 4a: the window's placed pieces in the picture's pixels (Macro_New_pieces.json), for its rects entry.
				{
					const FIntRect BodyAt = RectOf(MacroW->GetBody());
					TSharedRef<FJsonObject> Pieces = MakeShared<FJsonObject>();
					for (const TPair<FString, FIntRect>& P : MacroW->GetPlaced())
					{
						const FIntRect R = Local(FIntRect(BodyAt.Min + P.Value.Min, BodyAt.Min + P.Value.Max));
						Pieces->SetArrayField(P.Key, {MakeShared<FJsonValueNumber>(R.Min.X), MakeShared<FJsonValueNumber>(R.Min.Y), MakeShared<FJsonValueNumber>(R.Width()), MakeShared<FJsonValueNumber>(R.Height())});
					}
					// Automation build B tabs: the window itself, for the reference's window entry.
					{
						const FIntRect R = Local(RectOf(MacroW));
						Pieces->SetArrayField(TEXT("window"), {MakeShared<FJsonValueNumber>(R.Min.X), MakeShared<FJsonValueNumber>(R.Min.Y), MakeShared<FJsonValueNumber>(R.Width()), MakeShared<FJsonValueNumber>(R.Height())});
					}
					FString Json;
					FJsonSerializer::Serialize(Pieces, TJsonWriterFactory<>::Create(&Json));
					FFileHelper::SaveStringToFile(Json, *(Base + TEXT("_pieces.json")));
				}
				// The macro window's pieces: the inputs, the buttons, the grid's first and last slots.
				const FIntRect BodyR = RectOf(MacroW->GetBody());
				auto Piece = [&](const FString& Name, const FRefPart& P)
				{
					if (const FIntRect* R = MacroW->GetPlaced().Find(Name))
					{
						Check(Name, Local(FIntRect(BodyR.Min + R->Min, BodyR.Min + R->Max)), P.X, P.Y, P.W, P.H);
					}
				};
				const TArray<FRefPart> Inputs = Ref.Find(TEXT("ac-input"));
				if (Inputs.Num() >= 4)
				{
					Piece(TEXT("input Macro Name"), Inputs[0]);
					Piece(TEXT("input search"), Inputs[1]);
					Piece(TEXT("input Commands"), Inputs[2]);
					Piece(TEXT("input Delay"), Inputs[3]);
				}
				for (const FRefPart& P : Ref.Find(TEXT("ac-btn")))
				{
					const FString Name = P.Text == TEXT("<") ? TEXT("Previous") : P.Text == TEXT(">") ? TEXT("Next") : P.Text;
					Piece(TEXT("button ") + Name, P);
				}
				const TArray<FRefPart> Grid = Ref.Find(TEXT("ac-slot"));
				if (Grid.Num() > 2)
				{
					Piece(TEXT("icon"), Grid[0]);
					Piece(TEXT("grid 0"), Grid[1]);
					Piece(FString::Printf(TEXT("grid %d"), Grid.Num() - 2), Grid.Last());
				}
				TestEqual(At + TEXT(": the pager's text"), MacroW->GetPagerText(), FString(TEXT("1 / 7 · 293 Icons")));
			}
			const FCompare C = ComparePixels(Reference, Client, Skip);
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%%"), Shot.Name, Step, Worst, *WorstPiece, C.Mean, C.Share * 100.0));
			SB::CloseMacroWindow(TEXT("picture"));
			if (Bar)
			{
				Bar->CloseTip();
				if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
				{
					A->Close();
				}
			}
			PersonalUIWindows::SetPinned(SB::MainId, false);
			PersonalUIWindows::SetPinned(SB::AuxId, false);
			SB::SetHideBlankSlots(false);
			SB::SetMenuScale(100, TEXT("picture"));
		}
	}
	FFileHelper::SaveStringToFile(FString::Join(Summary, TEXT("\n")), *(Out / TEXT("Summary.txt")));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// 2026-11-29 (gvbz, Window_ground_stone.png option C): the stone ground on the Shortcut Menu and the Auxiliary Menu; pinned keeps the
// ground and the line; unlocked, a drag from a slot or a button moves the window and a click without moving still acts.

// Pictures (-RenderOffscreen): the Shortcut Menu (not pinned; pinned it has no ground since after-merge build 3, ShortcutBars.PinnedSlotsOnly) and the Auxiliary Menu at every step against the model of the
// ground's layers (PersonalUIStoneGroundCheck.h), Umber and Oxblood, Shortcut Menu Opacity 100, 60 and 20; stone, not a flat color;
// the thin line solid on all four sides (pinned: around the pinned box); the slots solid.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsStoneGroundTest, "ACE.Personal.UI.ShortcutBars.StoneGround",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsStoneGroundTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsStoneGround"));
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	SB::SetWorldForTests({});
	const FString Out = PictureDir() / TEXT("StoneGround");
	TArray<FString> Summary = {TEXT("Piece | step | color | opacity | result")};
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FColor Under(0x30, 0x30, 0x34);
	const FColor Want = PersonalUIPaint::ThinLine().ToFColor(true);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIStoneGroundCheck::FTiles Tiles;
		if (!TestTrue(At + TEXT(": the stone and grain tiles"), Tiles.Load(Step)))
		{
			continue;
		}
		const FIntPoint Screen(Css(1300.f, Step), Css(700.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		SB::SetRows(3);
		SB::SetShowAuxBar(true);
		SB::SyncWindowsForTests();
		Desk.MoveTo(SB::MainId, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
		Desk.MoveTo(SB::AuxId, FIntPoint(Css(60.f, Step), Css(400.f, Step)));
		const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)] + SOverlay::Slot()[DeskRoot()];
		struct FPiece
		{
			const TCHAR* Name;
			const TCHAR* Id;
			bool bPinned;
		};
		for (const FPiece& Piece : {FPiece{TEXT("ShortcutMenu"), SB::MainId, false}, FPiece{TEXT("AuxMenu"), SB::AuxId, false}})
		{
			PersonalUIWindows::SetPinned(SB::MainId, Piece.bPinned);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(Piece.Id);
			if (!TestTrue(At + TEXT(": ") + Piece.Name, Bar.IsValid()))
			{
				continue;
			}
			TMap<int32, FColor> SlotAt100;
			for (const int32 Background : {0, 3})
			{
				for (const int32 Percent : {100, 60, 20})
				{
					PersonalUIInterfaceLook::SetBackground(Background);
					SB::SetOpacityLive(Percent);
					Render(Scene, Screen);
					const FPicture P = Render(Scene, Screen);
					const FString Color = PersonalUIInterfaceLook::BackgroundNames()[Background];
					const FString Where = FString::Printf(TEXT("%s, %s, %s, %d%%"), *At, Piece.Name, *Color, Percent);
					const FIntPoint WinMin = Desk.Rect(Piece.Id).Min;
					const PersonalUIShortcutBarsWidgets::FLayoutPx& L = Bar->GetLayout();
					// The box (the ground): the window's box, or pinned the pinned box; the line and the dark edge outside it.
					const FIntRect Box = Piece.bPinned ? FIntRect(WinMin + L.Pinned.Min, WinMin + L.Pinned.Max) : FIntRect(WinMin + L.Box.Min, WinMin + L.Box.Max);
					TArray<FIntRect> Skip;
					// The slots with their drop shadow (the slot pictures' pad reaches up to 4 css px out).
					const int32 Pad = Css(4.f, Step);
					for (const FIntRect& S : L.Slots)
					{
						Skip.Add(FIntRect(WinMin + S.Min - FIntPoint(Pad, Pad), WinMin + S.Max + FIntPoint(Pad, Pad)));
					}
					if (Bar->GetArrow(0))
					{
						Skip.Add(FIntRect(WinMin + L.Column.Min - FIntPoint(Pad, Pad), WinMin + L.Column.Max + FIntPoint(Pad, Pad)));
					}
					if (!Piece.bPinned && Bar->GetPinButton())
					{
						// Plan 57: from Clear Page, left of -.
						Skip.Add(FIntRect(WinMin + L.ClearPage.Min - FIntPoint(Pad, Pad), WinMin + L.Close.Max + FIntPoint(Pad, Pad)));
					}
					// 2026-11-30 (gvbz: the ground does not move while pinned): the tiles from the window's box, pinned or not.
					const PersonalUIStoneGroundCheck::FResult R = PersonalUIStoneGroundCheck::Compare(P, Box, WinMin + L.Box.Min, Skip, Under,
						PersonalUIInterfaceLook::BackgroundSrgb(Background), Tiles, Percent / 100.f);
					Summary.Add(FString::Printf(TEXT("%s | %d | %s | %d | %s"), Piece.Name, Step, *Color, Percent, *R.ToString()));
					TestTrue(Where + TEXT(": the stone ground: ") + R.ToString(), R.Count > 1000 && R.Mean <= 1.5 && R.Largest <= 8.0);
					if (Percent == 100)
					{
						TestTrue(Where + FString::Printf(TEXT(": stone, not a flat color (spread %.2f, model %.2f)"), R.Spread, R.ModelSpread),
							R.Spread > 1.0 && FMath::Abs(R.Spread - R.ModelSpread) <= 0.5);
					}
					// The thin line just outside the box on all four sides, solid at every opacity (pinned too: 2026-11-29).
					const FIntPoint Mid((Box.Min.X + Box.Max.X) / 2, (Box.Min.Y + Box.Max.Y) / 2);
					const int32 One = FMath::Max(1, PersonalUIShortcutBarsWidgets::FramePx(Bar->GetPercent()) / 2);
					for (const FIntPoint Pt : {FIntPoint(Box.Min.X - One, Mid.Y), FIntPoint(Box.Max.X, Mid.Y), FIntPoint(Mid.X, Box.Min.Y - One), FIntPoint(Mid.X, Box.Max.Y)})
					{
						const FColor C = P.At(Pt.X, Pt.Y);
						TestTrue(Where + FString::Printf(TEXT(": the thin line at %d,%d (%d,%d,%d, wanted %d,%d,%d)"), Pt.X - Box.Min.X, Pt.Y - Box.Min.Y, C.R, C.G, C.B, Want.R, Want.G, Want.B),
							FMath::Abs(C.R - Want.R) <= 3 && FMath::Abs(C.G - Want.G) <= 3 && FMath::Abs(C.B - Want.B) <= 3);
					}
					// An empty slot's middle: solid at every opacity and color.
					const FIntRect S0(WinMin + L.Slots.Last().Min, WinMin + L.Slots.Last().Max);
					const FColor C = P.At((S0.Min.X + S0.Max.X) / 2, (S0.Min.Y + S0.Max.Y) / 2);
					if (Percent == 100 && Background == 0)
					{
						SlotAt100.Add(0, C);
					}
					else if (const FColor* Was = SlotAt100.Find(0))
					{
						TestTrue(Where + FString::Printf(TEXT(": a slot solid (%d,%d,%d; at 100%% %d,%d,%d)"), C.R, C.G, C.B, Was->R, Was->G, Was->B),
							FMath::Abs(C.R - Was->R) <= 2 && FMath::Abs(C.G - Was->G) <= 2 && FMath::Abs(C.B - Was->B) <= 2);
					}
					if (Percent != 60)
					{
						const int32 M = Css(8.f, Step);
						SavePng(Out / FString::Printf(TEXT("%d/%s_%s_%d.png"), Step, Piece.Name, *Color.Replace(TEXT(" "), TEXT("")), Percent),
							Crop(P, FIntRect(Box.Min - FIntPoint(M, M), Box.Max + FIntPoint(M, M))));
					}
				}
			}
			SB::SaveOpacity();
		}
		PersonalUIWindows::SetPinned(SB::MainId, false);
		PersonalUIWindows::CloseAll();
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("ShortcutBars_Summary.txt")));
	return true;
}

// The windows' convention (2026-11-30, gvbz: af72b9dd4's drag from anywhere taken back for every piece but the vitals): with the UI
// unlocked the Shortcut Menu moves by its head's empty part and the Auxiliary Menu by its free part (its ground around the slots);
// a drag that starts on a slot, a head button or an arrow is that part's own and the window stays: a shortcut is dragged between
// slots and out of the bar, a press released off a button does nothing, a click on one acts. Locked, a plain drag moves neither.
// Through the frame's preview of the press and the input pre-processor's move and release (PersonalUIPressMove.h), as Slate sends them.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsDragFromPartsTest, "ACE.Personal.UI.ShortcutBars.DragFromParts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsDragFromPartsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsDragFromParts"));
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT
	{
		PersonalUIPressMove::Cancel();
		PersonalUIPressMove::SetReleaseCaptureForTests(nullptr);
		PersonalUIScale::SetTestStep(0);
	};
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	Desk.Options = FPersonalUIDeskOptions();
	SB::SetRows(3);
	SB::SetShowAuxBar(true);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(200, 300));
	Desk.MoveTo(SB::AuxId, FIntPoint(900, 300));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	// What the pre-processor's capture release does in Slate: the part that took the press loses it.
	PersonalUIPressMove::SetReleaseCaptureForTests([&Scene]
	{
		if (Scene.Handler.IsSet())
		{
			const FWidgetAndPointer H = Scene.Handler.GetValue();
			Scene.Handler.Reset();
			H.Widget->OnMouseCaptureLost(FCaptureLostEvent(0, 0));
		}
	});
	// A drag as Slate delivers it with the new interface's pre-processor: the press along the path, each move first to the
	// pre-processor (which may keep it), then to the part (or, when the frame took the press, the desk's move); the release likewise.
	auto Drag = [&](FIntPoint From, FIntPoint By)
	{
		Scene.Press(From);
		const bool bFrame = !Desk.GetDragging().IsEmpty();
		const int32 Steps = 6;
		for (int32 I = 1; I <= Steps; ++I)
		{
			const FIntPoint To = From + FIntPoint(By.X * I / Steps, By.Y * I / Steps);
			if (bFrame)
			{
				Desk.DragTo(To - From, false);
			}
			else if (!PersonalUIPressMove::Move(FVector2D(To) + FVector2D(0.5, 0.5), false))
			{
				Scene.Move(To);
			}
		}
		if (!PersonalUIPressMove::Release())
		{
			Scene.Release(From + By);
		}
		Scene.Paint();
	};
	const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(SB::MainId);
	const TSharedPtr<SPersonalUIShortcutBar> AuxBar = BarOf(SB::AuxId);
	if (!TestTrue(TEXT("the bars' widgets"), Main && AuxBar))
	{
		return false;
	}
	// Target Self: always ready, so a click shows as a call.
	SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
	Scene.Paint();
	const FPersonalUIWindowSpec* MainSpec = Desk.FindSpec(SB::MainId);
	const FPersonalUIWindowSpec* AuxSpec = Desk.FindSpec(SB::AuxId);
	TestTrue(TEXT("neither menu moves from anywhere (only the vitals do)"), MainSpec && AuxSpec && !MainSpec->bMoveFromAnywhere && !AuxSpec->bMoveFromAnywhere);

	Desk.Options.bUiLocked = false;
	// 1. A drag on each part is the part's: the window stays, nothing is armed for a move.
	struct FCase
	{
		const TCHAR* Name;
		const TCHAR* Id;
		TFunction<FIntPoint()> Point;
	};
	const FCase Cases[] = {
		{TEXT("an empty Shortcut Menu slot"), SB::MainId, [&] { return Middle(RectOf(Main->GetSlot(5))); }},
		{TEXT("the + button"), SB::MainId, [&] { return Middle(RectOf(Main->GetLargerButton())); }},
		{TEXT("the - button"), SB::MainId, [&] { return Middle(RectOf(Main->GetSmallerButton())); }},
		{TEXT("the up arrow"), SB::MainId, [&] { return Middle(RectOf(Main->GetArrow(0))); }},
		{TEXT("an empty Auxiliary Menu slot"), SB::AuxId, [&] { return Middle(RectOf(AuxBar->GetSlot(5))); }},
	};
	for (const FCase& Case : Cases)
	{
		const FIntPoint Before = Desk.Rect(Case.Id).Min;
		const int32 Calls = F.Calls.Num(), Page = SB::Book().Page, Percent = SB::MenuPercent();
		Drag(Case.Point(), FIntPoint(-60, 40));
		TestEqual(FString::Printf(TEXT("unlocked: a drag from %s: the window stays"), Case.Name), Desk.Rect(Case.Id).Min, Before);
		TestTrue(FString::Printf(TEXT("unlocked: %s released off it does nothing"), Case.Name), F.Calls.Num() == Calls && SB::Book().Page == Page && SB::MenuPercent() == Percent);
		TestFalse(FString::Printf(TEXT("unlocked: no move armed or running after %s"), Case.Name), PersonalUIPressMove::IsArmed() || !Desk.GetDragging().IsEmpty());
	}
	// 2. A shortcut dragged between slots and out of the bar, unlocked: the slot's own drag; the window stays.
	{
		const FIntPoint Before = Desk.Rect(SB::MainId).Min;
		Drag(Middle(RectOf(Main->GetSlot(0))), Middle(RectOf(Main->GetSlot(2))) - Middle(RectOf(Main->GetSlot(0))));
		TestEqual(TEXT("unlocked: a shortcut dragged to another slot: the window stays"), Desk.Rect(SB::MainId).Min, Before);
		TestTrue(TEXT("unlocked: the shortcut moved to that slot"), SB::Book().Shown(2).Kind == EKind::Self && SB::Book().Shown(0).Kind == EKind::Empty);
		Drag(Middle(RectOf(Main->GetSlot(2))), FIntPoint(0, 300));
		TestEqual(TEXT("unlocked: a shortcut dragged out of the bar: the window stays"), Desk.Rect(SB::MainId).Min, Before);
		TestTrue(TEXT("unlocked: the shortcut dragged out is cleared"), SB::Book().Shown(2).Kind == EKind::Empty);
		SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
		Scene.Paint();
	}
	// 3. Clicks still act, unlocked.
	{
		const FIntPoint Before = Desk.Rect(SB::MainId).Min;
		Drag(Middle(RectOf(Main->GetSlot(0))), FIntPoint(1, 0));
		TestEqual(TEXT("unlocked: a click on a slot: the window stays"), Desk.Rect(SB::MainId).Min, Before);
		TestEqual(TEXT("unlocked: and the slot acts (Target Self)"), F.Calls.Num() ? F.Calls.Last() : FString(), FString(TEXT("self")));
		const int32 Percent = SB::MenuPercent();
		Drag(Middle(RectOf(Main->GetLargerButton())), FIntPoint(0, 0));
		TestEqual(TEXT("unlocked: a click on + steps the scale"), SB::MenuPercent(), Percent + 10);
		SB::SetMenuScale(100, TEXT("test"));
		Scene.Paint();
	}
	// 4. The head's empty part and the Auxiliary Menu's free part move them.
	{
		const FIntPoint Before = Desk.Rect(SB::MainId).Min;
		Drag(Middle(RectOf(Main->GetHeadSpace())), FIntPoint(-60, 40));
		TestEqual(TEXT("unlocked: a drag on the head's empty part moves the Shortcut Menu"), Desk.Rect(SB::MainId).Min - Before, FIntPoint(-60, 40));
		Desk.MoveTo(SB::MainId, Before);
		Scene.Paint();
		const FIntRect AuxBox = RectOf(AuxBar);
		const FIntPoint AuxBefore = Desk.Rect(SB::AuxId).Min;
		// The ground between the box's top left and the first slot (its padding), clear of every slot.
		const FIntPoint Free = AuxBox.Min + FIntPoint(PersonalUIShortcutBarsWidgets::FramePx(100) + 3, PersonalUIShortcutBarsWidgets::FramePx(100) + 3);
		TestFalse(TEXT("the Auxiliary Menu's free point is on no slot"), RectOf(AuxBar->GetSlot(0)).Contains(Free));
		Drag(Free, FIntPoint(-60, 40));
		TestEqual(TEXT("unlocked: a drag on the Auxiliary Menu's free part moves it"), Desk.Rect(SB::AuxId).Min - AuxBefore, FIntPoint(-60, 40));
		Desk.MoveTo(SB::AuxId, AuxBefore);
		Scene.Paint();
	}
	// 5. Locked: nothing moves by a plain drag; the slot's drag is the slot's (it swaps).
	Desk.Options.bUiLocked = true;
	{
		SB::Bind(1, FSlot::MakeAttack(true, PersonalUIShortcuts::HeightHigh), TEXT("test"));
		Scene.Paint();
		const FIntPoint Before = Desk.Rect(SB::MainId).Min;
		Drag(Middle(RectOf(Main->GetHeadSpace())), FIntPoint(-60, 40));
		TestEqual(TEXT("locked: a drag on the head's empty part: the window stays"), Desk.Rect(SB::MainId).Min, Before);
		Scene.Drag(Middle(RectOf(Main->GetSlot(0))), Middle(RectOf(Main->GetSlot(1))));
		TestEqual(TEXT("locked: the window stays"), Desk.Rect(SB::MainId).Min, Before);
		TestTrue(TEXT("locked: the slot's drag swaps"), SB::Book().Shown(0).Kind == EKind::Missile && SB::Book().Shown(1).Kind == EKind::Self);
		TestFalse(TEXT("locked: no move armed"), PersonalUIPressMove::IsArmed());
	}
	return true;
}

// The ground does not move while the Shortcut Menu is pinned (gvbz, 2026-11-30). After-merge build 3 (gvbz, 2026-12-02): pinned it shows
// slots only, and Quick-show brings back the whole unpinned look around the unmoved slots. So: rendered not pinned, and pinned with
// Quick-show held, at every step and at its own scale steps (80% to 160%), every pixel of the window and around it is the same in both.
// The other pinnable windows: PackWindow.PinnedStill.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsPinnedStillTest, "ACE.Personal.UI.ShortcutBars.PinnedStill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsPinnedStillTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsPinnedStill"));
	ON_SCOPE_EXIT
	{
		PersonalUIWindows::SetPinned(SB::MainId, false);
		PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		SB::SetMenuScale(100, TEXT("test"));
		PersonalUIScale::SetTestStep(0);
	};
	SB::SetWorldForTests({});
	const FString Out = PictureDir() / TEXT("PinnedStill");
	TArray<FString> Summary = {TEXT("Shortcut Menu | step | its scale | pixels compared | differing (> 1)")};
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (const int32 Scale : {100, 80, 160})
		{
			const FString At = FString::Printf(TEXT("%d%%, its scale %d%%"), Step, Scale);
			PersonalUIScale::SetTestStep(Step);
			const FIntPoint Screen(Css(1300.f, Step), Css(700.f, Step));
			Desk.SetScreen(Screen, Step);
			Desk.Options = FPersonalUIDeskOptions();
			SB::SetRows(3);
			SB::SetMenuScale(Scale, TEXT("test"));
			SB::SyncWindowsForTests();
			Desk.MoveTo(SB::MainId, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
			PersonalUIWindows::SetPinned(SB::MainId, false);
			const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)] + SOverlay::Slot()[DeskRoot()];
			Render(Scene, Screen);
			const FPicture Unpinned = Render(Scene, Screen);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
			if (!TestTrue(At + TEXT(": the Shortcut Menu"), Bar.IsValid()))
			{
				continue;
			}
			const FIntPoint WinMin = Desk.Rect(SB::MainId).Min;
			const int32 M = Css(8.f, Step);
			const FIntRect Body(Desk.Rect(SB::MainId).Min - FIntPoint(M, M), Desk.Rect(SB::MainId).Max + FIntPoint(M, M));
			// Pin shows its pinned state (its green mark) with Quick-show: the button and its drop shadow left out.
			const int32 Pad = PersonalUISizes::CssPx(4.f, PersonalUIShortcutBars::MenuPercent());
			const FIntRect PinR(RectOf(Bar->GetPinButton()).Min - FIntPoint(Pad, Pad), RectOf(Bar->GetPinButton()).Max + FIntPoint(Pad, Pad));
			PersonalUIWindows::SetPinned(SB::MainId, true);
			Desk.Options.bQuickShow = true;
			Render(Scene, Screen);
			const FPicture Quick = Render(Scene, Screen);
			Desk.Options.bQuickShow = false;
			TestEqual(At + TEXT(": the window stays where it is when pinned with Quick-show"), Desk.Rect(SB::MainId).Min, WinMin);
			int64 Compared = 0, Differing = 0;
			FString First;
			FPicture Diff = Crop(Unpinned, Body);
			for (int32 Y = Body.Min.Y; Y < Body.Max.Y; ++Y)
			{
				for (int32 X = Body.Min.X; X < Body.Max.X; ++X)
				{
					if (PinR.Contains(FIntPoint(X, Y)))
					{
						Diff.Pixels[(Y - Body.Min.Y) * Diff.W + X - Body.Min.X] = FColor(0, 0, 60);
						continue;
					}
					const FColor A = Unpinned.At(X, Y), B = Quick.At(X, Y);
					const int32 Most = FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
					Diff.Pixels[(Y - Body.Min.Y) * Diff.W + X - Body.Min.X] = FColor(uint8(FMath::Min(255, Most * 16)), 0, 0);
					++Compared;
					if (Most > 1 && Differing++ == 0)
					{
						First = FString::Printf(TEXT(" (first at %d,%d: %d,%d,%d not pinned, %d,%d,%d pinned with Quick-show)"), X - Body.Min.X, Y - Body.Min.Y, A.R, A.G, A.B, B.R, B.G, B.B);
					}
				}
			}
			SavePng(Out / FString::Printf(TEXT("%d/ShortcutMenu_%d_unpinned.png"), Step, Scale), Crop(Unpinned, Body));
			SavePng(Out / FString::Printf(TEXT("%d/ShortcutMenu_%d_quickshow.png"), Step, Scale), Crop(Quick, Body));
			SavePng(Out / FString::Printf(TEXT("%d/ShortcutMenu_%d_diff.png"), Step, Scale), Diff);
			Summary.Add(FString::Printf(TEXT("Shortcut Menu | %d | %d | %lld | %lld"), Step, Scale, Compared, Differing));
			TestTrue(At + FString::Printf(TEXT(": pinned with Quick-show is the window not pinned (%lld pixels compared, %lld differ%s)"), Compared, Differing, *First),
				Compared > 1000 && Differing == 0);
			PersonalUIWindows::SetPinned(SB::MainId, false);
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("ShortcutBars_Summary.txt")));
	return true;
}

namespace PersonalUIShortcutBarsTests
{
	/** After-merge build 3: a patterned backdrop standing in for the world (16 px squares in three colors). */
	class SPatternBackdrop : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPatternBackdrop) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
			FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			static const FLinearColor Colors[3] = {FLinearColor(FColor(0x4a, 0x6a, 0x5a)), FLinearColor(FColor(0x8a, 0x9a, 0xa8)), FLinearColor(FColor(0x6a, 0x50, 0x40))};
			const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
			const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
			for (int32 Y = 0; Y < Size.Y; Y += 16)
			{
				for (int32 X = 0; X < Size.X; X += 16)
				{
					FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(X), float(Y), 16.f, 16.f), White, ESlateDrawEffect::None,
						Colors[(X / 16 + 2 * (Y / 16)) % 3]);
				}
			}
			return LayerId + 1;
		}
	};
}

// After-merge build 3 (gvbz, 2026-12-02): pinned, the Shortcut Menu shows slots only. Over a patterned backdrop, at every step, with one
// and three rows and at its own scales of 100% and 130%: every pixel of the window and around it, outside the slots, the page arrows (with
// their drawn pad) and the page number, is the backdrop's.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsPinnedSlotsOnlyTest, "ACE.Personal.UI.ShortcutBars.PinnedSlotsOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsPinnedSlotsOnlyTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsPinnedSlotsOnly"));
	ON_SCOPE_EXIT
	{
		PersonalUIWindows::SetPinned(SB::MainId, false);
		SB::SetMenuScale(100, TEXT("test"));
		PersonalUIScale::SetTestStep(0);
	};
	SB::SetWorldForTests({});
	SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
	SB::Bind(2, FSlot::MakeSpell(1790, TEXT("Spell"), 0), TEXT("test"));
	const FString Out = PictureDir() / TEXT("PinnedSlotsOnly");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (const int32 Rows : {3, 1})
		{
			for (const int32 Scale : {100, 130})
			{
				const FString At = FString::Printf(TEXT("%d%%, %d rows, its scale %d%%"), Step, Rows, Scale);
				PersonalUIScale::SetTestStep(Step);
				const FIntPoint Screen(Css(1300.f, Step), Css(700.f, Step));
				Desk.SetScreen(Screen, Step);
				Desk.Options = FPersonalUIDeskOptions();
				SB::SetRows(Rows);
				SB::SetMenuScale(Scale, TEXT("test"));
				SB::SyncWindowsForTests();
				PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
				Desk.MoveTo(SB::MainId, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
				PersonalUIWindows::SetPinned(SB::MainId, true);
				const TSharedRef<SWidget> Backdrop = SNew(SPatternBackdrop);
				const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SPatternBackdrop)] + SOverlay::Slot()[DeskRoot()];
				const FPicture Plain = Render(Backdrop, Screen);
				Render(Scene, Screen);
				const FPicture Pinned = Render(Scene, Screen);
				const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
				if (!TestTrue(At + TEXT(": the Shortcut Menu"), Bar.IsValid()))
				{
					continue;
				}
				const FIntRect Win = Desk.Rect(SB::MainId);
				const PersonalUIShortcutBarsWidgets::FLayoutPx& L = Bar->GetLayout();
				const int32 P = Bar->GetPercent();
				TArray<FIntRect> Shown;
				for (const FIntRect& S : L.Slots)
				{
					Shown.Add(FIntRect(Win.Min + S.Min, Win.Min + S.Max));
				}
				// The arrows' pictures reach past their boxes by their pad (a soft shadow): their drawn area.
				const int32 Pad = Css(4.f, P);
				for (const FIntRect& A : {L.ArrowA, L.ArrowB})
				{
					Shown.Add(FIntRect(Win.Min + A.Min - FIntPoint(Pad, Pad), Win.Min + A.Max + FIntPoint(Pad, Pad)));
				}
				Shown.Add(FIntRect(Win.Min + L.Number.Min, Win.Min + L.Number.Max));
				const int32 M = Css(8.f, Step);
				const FIntRect Around(Win.Min - FIntPoint(M, M), Win.Max + FIntPoint(M, M));
				int64 Compared = 0, Differing = 0;
				FString First;
				FPicture Diff = Crop(Pinned, Around);
				for (int32 Y = Around.Min.Y; Y < Around.Max.Y; ++Y)
				{
					for (int32 X = Around.Min.X; X < Around.Max.X; ++X)
					{
						if (Shown.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
						{
							Diff.Pixels[(Y - Around.Min.Y) * Diff.W + X - Around.Min.X] = FColor(0, 0, 60);
							continue;
						}
						const FColor A = Plain.At(X, Y), B = Pinned.At(X, Y);
						const int32 Most = FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
						Diff.Pixels[(Y - Around.Min.Y) * Diff.W + X - Around.Min.X] = FColor(uint8(FMath::Min(255, Most * 16)), 0, 0);
						++Compared;
						if (Most > 1 && Differing++ == 0)
						{
							First = FString::Printf(TEXT(" (first at %d,%d from the window: %d,%d,%d the backdrop, %d,%d,%d pinned)"), X - Win.Min.X, Y - Win.Min.Y, A.R, A.G, A.B, B.R, B.G, B.B);
						}
					}
				}
				const FString Name = FString::Printf(TEXT("%d/ShortcutMenu_%drows_%d"), Step, Rows, Scale);
				SavePng(Out / Name + TEXT(".png"), Crop(Pinned, Around));
				SavePng(Out / Name + TEXT("_diff.png"), Diff);
				TestTrue(At + FString::Printf(TEXT(": outside the slots, arrows and number only the backdrop (%lld pixels compared, %lld differ%s)"), Compared, Differing, *First),
					Compared > 1000 && Differing == 0);
				PersonalUIWindows::SetPinned(SB::MainId, false);
			}
		}
	}
	return true;
}

// Package check (gvbz, 2026-12-12): the number at a slot's bottom right only for an item that stacks, or one with a count of uses; the largest
// stack is kept with the slot (its file too), so an item that is not carried is judged the same way.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsCountsTest, "ACE.Personal.UI.ShortcutBars.Counts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsCountsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsCounts"));
	SB::FWorld W = MagicWorld();
	FACEWorldObject Caster = Item(0x80000030, TEXT("Orb"), 2366, 1, 0x8000), Bow = Item(0x80000031, TEXT("Yumi"), 363, 1, 0x100), Arrows = Item(0x80000032, TEXT("Arrow"), 300, 1, 0x100);
	Arrows.MaxStackSize = 250;
	W.Inventory.Append({Caster, Bow, Arrows});
	SB::SetWorldForTests(W);
	SB::SetRows(1);
	SB::SyncWindowsForTests();
	const int32 Guids[] = {0x80000030, 0x80000031, 0x80000032, 0x80000010, 0x80000020};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Guids); ++I)
	{
		TestTrue(FString::Printf(TEXT("item %d bound"), I + 1), SB::BindItem(I, Guids[I], TEXT("test")));
	}
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	if (!TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid()))
	{
		SB::SetWorldForTests({});
		return false;
	}
	auto Counts = [&Bar] { TArray<FString> Out; for (int32 I = 0; I < 5; ++I) { Out.Add(Bar->GetSlot(I)->GetCountText()); } return FString::Join(Out, TEXT("|")); };
	TestEqual(TEXT("carried: a caster and a bow none; one arrow 1 (it stacks); two stacks 5; a kit its uses"), Counts(), FString(TEXT("||1|5|10")));
	// None carried: the stack's 0 stays, the caster and the bow show nothing (the bow's type alone does not tell: the slot knows).
	SB::FWorld None = W;
	None.Inventory.Reset();
	SB::SetWorldForTests(None);
	TestTrue(TEXT("not carried: no number on the caster and the bow, 0 on the stacks"), Counts().StartsWith(TEXT("||0|0|")));
	TestFalse(TEXT("not carried: not ready, as before"), SB::Ready(Bar->GetSlot(0)->GetSlot()).bReady);
	// Kept in the file; a slot of an older file learns it from the carried item.
	PersonalUIShortcuts::FBook Read;
	FString Error;
	TestTrue(TEXT("the file keeps the largest stack"), PersonalUIShortcuts::FromJson(PersonalUIShortcuts::ToJson(SB::Book()), Read, Error) && Read.At(0, 1).MaxStack == 1 && Read.At(0, 2).MaxStack == 250);
	FSlot Old = SB::Book().At(0, 1);
	Old.MaxStack = 0;
	TestTrue(TEXT("a missile weapon of an older file: not known, taken as a stack"), Old.Stacks());
	SB::Bind(1, Old, TEXT("test"));
	SB::SetWorldForTests(W);
	TestEqual(TEXT("and known once it is carried"), SB::Book().At(0, 1).MaxStack, 1);
	FSlot OldCaster = SB::Book().At(0, 0);
	OldCaster.MaxStack = 0;
	TestFalse(TEXT("a caster of an older file does not stack, by its type"), OldCaster.Stacks());
	SB::SetWorldForTests({});
	return true;
}

// After-merge build 3 (gvbz, 2026-12-02): pinned, presses on the page column and the slot area (the gaps between slots too) stay with the
// menu (a blocker is under them); a press in the unseen band around them goes to the world. A dragged item released in that band still
// counts as on the menu. Not pinned, the band is the menu's.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsPinnedPressesTest, "ACE.Personal.UI.ShortcutBars.PinnedPresses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsPinnedPressesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsPinnedPresses"));
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { PersonalUIWindows::SetPinned(SB::MainId, false); PersonalUIScale::SetTestStep(0); };
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SetRows(3);
	SB::SyncWindowsForTests();
	PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
	Desk.MoveTo(SB::MainId, FIntPoint(300, 400));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	if (!TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid()))
	{
		return false;
	}
	auto OverMenu = [&Scene](FIntPoint P)
	{
		Scene.Paint();
		for (const FWidgetAndPointer& Each : Scene.Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false))
		{
			if (Each.Widget->GetTag() == FName(PersonalUIHit::BlockerTag) && Each.Widget->GetVisibility() == EVisibility::Visible)
			{
				return true;
			}
		}
		return false;
	};
	const FIntPoint W = Desk.Rect(SB::MainId).Min;
	const PersonalUIShortcutBarsWidgets::FLayoutPx& L = Bar->GetLayout();
	const int32 MidY = (L.SlotArea.Min.Y + L.SlotArea.Max.Y) / 2;
	const FIntPoint BandLeft = W + FIntPoint(L.Box.Min.X + 2, MidY);
	const FIntPoint BandBelow = W + FIntPoint((L.SlotArea.Min.X + L.SlotArea.Max.X) / 2, L.SlotArea.Max.Y + 3);
	const FIntPoint BandRight = W + FIntPoint(L.SlotArea.Max.X + 3, MidY);
	const FIntPoint BandAbove = W + FIntPoint((L.SlotArea.Min.X + L.SlotArea.Max.X) / 2, L.SlotArea.Min.Y - 3);
	const FIntPoint Between = W + FIntPoint(L.Slots[0].Max.X, (L.Slots[0].Min.Y + L.Slots[0].Max.Y) / 2);
	const FIntPoint BetweenRows = W + FIntPoint((L.Slots[0].Min.X + L.Slots[0].Max.X) / 2, L.Slots[0].Max.Y);
	const FIntPoint Column = W + (L.Column.Min + L.Column.Max) / 2;
	// Fixes after build 3: the 4 css px between the page column and the slots, at the column's middle and near its top and bottom.
	const FIntPoint Gap = W + FIntPoint((L.Column.Max.X + L.SlotArea.Min.X) / 2, MidY);
	const FIntPoint GapTop = W + FIntPoint(L.Column.Max.X, L.SlotArea.Min.Y);
	const FIntPoint GapBottom = W + FIntPoint(L.SlotArea.Min.X - 1, L.SlotArea.Max.Y - 1);
	TestTrue(TEXT("not pinned: the band is the menu's"), OverMenu(BandLeft) && OverMenu(BandBelow) && OverMenu(BandAbove));
	PersonalUIWindows::SetPinned(SB::MainId, true);
	Scene.Paint();
	TestFalse(TEXT("pinned: a press left of the column goes to the world"), OverMenu(BandLeft));
	TestFalse(TEXT("pinned: a press under the slots goes to the world"), OverMenu(BandBelow));
	TestFalse(TEXT("pinned: a press right of the slots goes to the world"), OverMenu(BandRight));
	TestFalse(TEXT("pinned: a press above the slots goes to the world"), OverMenu(BandAbove));
	TestTrue(TEXT("pinned: a press between two slots stays with the menu"), OverMenu(Between));
	TestTrue(TEXT("pinned: a press between two rows stays with the menu"), OverMenu(BetweenRows));
	TestTrue(TEXT("pinned: a press on the page column stays with the menu"), OverMenu(Column));
	TestTrue(TEXT("pinned: a press between the column and the slots stays with the menu"), OverMenu(Gap) && OverMenu(GapTop) && OverMenu(GapBottom));
	{
		// Package check (gvbz, 2026-12-12): every point of the slot area, the page column and the gap beside it, the slots and the page arrows
		// themselves too: the world's check (IsMouseOverBlockingUI) asks for a blocker on the pointer's own path of widgets.
		auto OverMenuNow = [&Scene](FIntPoint P)
		{
			return Scene.Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false).ContainsByPredicate([](const FWidgetAndPointer& Each)
				{ return Each.Widget->GetTag() == FName(PersonalUIHit::BlockerTag) && Each.Widget->GetVisibility() == EVisibility::Visible; });
		};
		for (const int32 Rows : {1, 3})
		{
			SB::SetRows(Rows);
			SB::SyncWindowsForTests();
			Scene.Paint();
			Scene.Paint();
			const PersonalUIShortcutBarsWidgets::FLayoutPx& Now = Bar->GetLayout();
			const FIntPoint At = Desk.Rect(SB::MainId).Min;
			int32 Points = 0, Through = 0;
			for (int32 Y = Now.SlotArea.Min.Y; Y < Now.SlotArea.Max.Y; Y += 2)
			{
				for (int32 X = Now.Column.Min.X; X < Now.SlotArea.Max.X; ++X)
				{
					++Points;
					Through += OverMenuNow(At + FIntPoint(X, Y)) ? 0 : 1;
				}
			}
			TestEqual(FString::Printf(TEXT("pinned, %d rows: of %d points of the slot area and the column, points that let the world through"), Rows, Points), Through, 0);
		}
		TestTrue(TEXT("pinned: a slot and its place are the size they are laid out at"), RectOf(Bar->GetSlot(L.Places[5])) == FIntRect(W + L.Slots[5].Min, W + L.Slots[5].Max));
	}
	TestTrue(TEXT("pinned: a slot takes its press"), Scene.Press(W + (L.Slots[5].Min + L.Slots[5].Max) / 2) == StaticCastSharedPtr<SWidget>(Bar->GetSlot(L.Places[5])));
	Scene.Release(W + (L.Slots[5].Min + L.Slots[5].Max) / 2);
	// A drop in the band: still on the menu (no slot under it, nothing bound, not dropped on the ground).
	int32 Place = 0;
	TestEqual(TEXT("pinned: the band counts as the menu for a drop"), SB::BarAt(FVector2D(BandBelow) + FVector2D(.5, .5), Place), FString(SB::MainId));
	TestTrue(TEXT("pinned: a drop in the band is taken"), SB::DropItem(FVector2D(BandLeft) + FVector2D(.5, .5), 0x80000010));
	TestEqual(TEXT("pinned: and binds nothing"), SB::Book().NumFilled(), 0);
	// Quick-show: the whole window again.
	Desk.Options.bQuickShow = true;
	TestTrue(TEXT("pinned with Quick-show: the band is the menu's"), OverMenu(BandLeft) && OverMenu(BandBelow));
	Desk.Options.bQuickShow = false;
	return true;
}

// Fixes after build 3 (gvbz, 2026-12-02, ShortcutMenu_MacroRunning.png A): the running macro on its slot. The menu's size with and without
// a running macro; the start notice; the green shade on its slot only, its pulse and its hold, none on another page; a press shows red and
// its release stops the macro without starting it again; a press that becomes a drag does not stop it (with Disable Dragging nothing
// happens); the slot's key stops it with 0.2 seconds of red; a key on a macro that does not run starts it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMacroOnSlotTest, "ACE.Personal.UI.ShortcutBars.MacroOnSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMacroOnSlotTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMacroOnSlot"));
	PersonalUIScale::SetTestStep(100);
	SB::SetMacroClockForTests(100.0);
	ON_SCOPE_EXIT
	{
		SB::SetDisableDragging(false);
		SB::SetMacroPulseHold({});
		SB::SetMacroClockForTests({});
		PersonalUIScale::SetTestStep(0);
	};
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SetRows(3);
	const int32 Place = PlaceOf(0, 0), Self = PlaceOf(0, 1), Empty = PlaceOf(0, 3);
	SB::Bind(Place, FSlot::MakeMacro(TEXT("Test"), MainPackIcon, TEXT("/wait 60000\n/say done"), 0), TEXT("test"));
	SB::Bind(Self, FSlot::MakeSelf(), TEXT("test"));
	SB::SyncWindowsForTests();
	PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
	Desk.MoveTo(SB::MainId, FIntPoint(300, 400));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	if (!TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid()))
	{
		return false;
	}
	const FIntPoint W = Desk.Rect(SB::MainId).Min;
	auto Center = [&Bar, &W](int32 P)
	{
		const PersonalUIShortcutBarsWidgets::FLayoutPx& L = Bar->GetLayout();
		const int32 I = L.Places.IndexOfByKey(P);
		return L.Slots.IsValidIndex(I) ? W + (L.Slots[I].Min + L.Slots[I].Max) / 2 : FIntPoint::ZeroValue;
	};
	auto ShadeOf = [&Bar](int32 P, FLinearColor& Out) { const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(P); return S && S->MacroShade(Out); };
	const FLinearColor Green = FLinearColor::FromSRGBColor(FColor(0x3C, 0xC8, 0x50));
	const FLinearColor Red = FLinearColor::FromSRGBColor(FColor(0xD7, 0x32, 0x28));
	auto IsColor = [](const FLinearColor& C, const FLinearColor& Want) { return C.Equals(Want.CopyWithNewOpacity(C.A), 1.e-3f); };
	FLinearColor Shade;

	// Started: the menu keeps its place and size; the notice; the green shade on its slot only.
	const FIntRect Before = Desk.Rect(SB::MainId);
	const FIntPoint SizeBefore = Bar->GetLayout().Size;
	TestFalse(TEXT("no macro: no shade"), ShadeOf(Place, Shade));
	F.Notices.Reset();
	TestTrue(TEXT("the macro starts"), SB::Use(Place, TEXT("test")) && SB::IsMacroRunning());
	SB::SyncWindowsForTests();
	Scene.Paint();
	TestEqual(TEXT("running: the menu's place and size are the same"), Desk.Rect(SB::MainId), Before);
	TestEqual(TEXT("running: the menu's layout has the same size"), Bar->GetLayout().Size, SizeBefore);
	TestEqual(TEXT("the start notice"), F.Notices.Num() ? F.Notices[0] : FString(), FString(TEXT("Macro: Test · running")));
	TestTrue(TEXT("the last use's line stays empty"), SB::LastNotice().IsEmpty());
	TestEqual(TEXT("its place"), SB::RunningMacroPlace(), Place);
	TestTrue(TEXT("its slot: green, 10% to 30%"), ShadeOf(Place, Shade) && IsColor(Shade, Green) && Shade.A >= SB::MacroShadeMin - 1.e-4f && Shade.A <= SB::MacroShadeMax + 1.e-4f);
	TestFalse(TEXT("another slot: none"), ShadeOf(Self, Shade) || ShadeOf(Empty, Shade));
	// The pulse: weak at 0 s, strong at 1 s, weak again at 2 s; held by the console's pulse.
	TestTrue(TEXT("the pulse: weak end"), FMath::IsNearlyEqual(SB::MacroShadeAlpha(10.0), .10f, 1.e-4f));
	TestTrue(TEXT("the pulse: strong end after 1 s"), FMath::IsNearlyEqual(SB::MacroShadeAlpha(11.0), .30f, 1.e-4f));
	TestTrue(TEXT("the pulse: halfway after 0.5 s"), FMath::IsNearlyEqual(SB::MacroShadeAlpha(10.5), .20f, 1.e-4f));
	TestTrue(TEXT("the pulse: one every 2 s"), FMath::IsNearlyEqual(SB::MacroShadeAlpha(12.0), .10f, 1.e-4f));
	SB::SetMacroPulseHold(100);
	TestTrue(TEXT("pulse 100: the strong end"), FMath::IsNearlyEqual(SB::MacroShadeAlpha(10.0), .30f, 1.e-4f) && ShadeOf(Place, Shade) && FMath::IsNearlyEqual(Shade.A, .30f, 1.e-4f));
	SB::SetMacroPulseHold(0);
	TestTrue(TEXT("pulse 0: the weak end"), FMath::IsNearlyEqual(SB::MacroShadeAlpha(11.0), .10f, 1.e-4f));
	SB::SetMacroPulseHold({});
	// Another page: nothing shows it; back on its page the slot has it again.
	SB::SetPage(1, TEXT("test"));
	Scene.Paint();
	TestTrue(TEXT("another page: nothing"), SB::RunningMacroPlace() == INDEX_NONE && !ShadeOf(Place, Shade));
	SB::SetPage(0, TEXT("test"));
	Scene.Paint();
	TestTrue(TEXT("back on its page: its slot"), SB::RunningMacroPlace() == Place && ShadeOf(Place, Shade));
	// After-merge build 4a (gvbz, 2026-12-02): a press stops the macro at the press and shows red while held; the release does not start it.
	const int32 CallsBefore = F.Calls.Num();
	Scene.Press(Center(Place));
	Scene.Paint();
	TestFalse(TEXT("pressed: stopped at the press"), SB::IsMacroRunning());
	TestTrue(TEXT("pressed: red at 45% while held"), ShadeOf(Place, Shade) && IsColor(Shade, Red) && FMath::IsNearlyEqual(Shade.A, .45f, 1.e-4f));
	Scene.Release(Center(Place));
	Scene.Paint();
	TestFalse(TEXT("released on it: not started again"), SB::IsMacroRunning());
	SB::TickMacro(1000.0);
	TestFalse(TEXT("not started again by that click"), SB::IsMacroRunning());
	TestEqual(TEXT("no command sent"), F.Calls.Num(), CallsBefore);
	TestTrue(TEXT("after the release: no shade"), !ShadeOf(Place, Shade) && SB::StopFlashPlace() == INDEX_NONE);
	// A press that becomes a drag stops it too; the drag moves the slot as from any slot; its release does not start it.
	TestTrue(TEXT("started again"), SB::Use(Place, TEXT("test")) && SB::IsMacroRunning());
	Scene.Drag(Center(Place), Center(Empty));
	TestFalse(TEXT("a drag: stopped at the press"), SB::IsMacroRunning());
	TestTrue(TEXT("a drag: the slot moved"), SB::Book().Shown(Empty).Name == TEXT("Test") && SB::Book().Shown(Place).IsEmpty());
	Scene.Drag(Center(Empty), Center(Place));
	TestTrue(TEXT("dragged back: on its place, not started"), !SB::IsMacroRunning() && SB::Book().Shown(Place).Name == TEXT("Test"));
	// Disable Dragging: the press stops it; moving away and back does nothing else, and the release on the slot does not start it.
	SB::SetDisableDragging(true);
	TestTrue(TEXT("started again (Disable Dragging)"), SB::Use(Place, TEXT("test")) && SB::IsMacroRunning());
	Scene.Press(Center(Place));
	TestFalse(TEXT("Disable Dragging: stopped at the press"), SB::IsMacroRunning());
	Scene.Move(Center(Place) + FIntPoint(8, 8));
	Scene.Move(Center(Place));
	Scene.Release(Center(Place));
	Scene.Paint();
	TestTrue(TEXT("Disable Dragging: not started again, nothing moved"), !SB::IsMacroRunning() && SB::Book().Shown(Place).Name == TEXT("Test")
		&& SB::Book().Shown(Empty).IsEmpty());
	SB::SetDisableDragging(false);
	// The slot's key stops it, with 0.2 seconds of red (as built).
	TestTrue(TEXT("started for the key"), SB::Use(Place, TEXT("test")) && SB::IsMacroRunning());
	SB::PressCommandForTests(SB::SlotCommand(Place));
	TestFalse(TEXT("its key: stopped"), SB::IsMacroRunning());
	TestTrue(TEXT("its key: red at once"), SB::StopFlashPlace() == Place && ShadeOf(Place, Shade) && IsColor(Shade, Red));
	SB::SetMacroClockForTests(100.0 + SB::StopFlashSeconds + .05);
	TestTrue(TEXT("after 0.2 s: no red"), SB::StopFlashPlace() == INDEX_NONE && !ShadeOf(Place, Shade));
	// A key on a macro that does not run starts it, as before.
	SB::PressCommandForTests(SB::SlotCommand(Place));
	TestTrue(TEXT("its key again: started"), SB::IsMacroRunning() && SB::RunningMacroPlace() == Place);
	SB::StopMacro(TEXT("console"));
	TestTrue(TEXT("the console's stop: no red"), !SB::IsMacroRunning() && SB::StopFlashPlace() == INDEX_NONE);
	return true;
}

// After-merge build 3 (gvbz, 2026-12-02, ShortcutMenu_SlotLine.png B): the line on each Shortcut Menu slot's outer pixel ring. Its width
// and radius at the five steps and at own scales of 130% and 200%; the mask's pixels (the corner outside the line clear, the ring the
// line, the inside clear); a mask made once per size and kept, not per frame; the Auxiliary Menu's slots draw none.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsSlotLineTest, "ACE.Personal.UI.ShortcutBars.SlotLine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsSlotLineTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcutBarsWidgets;
	// The width and the radius: 1 css px a whole pixel, 2 css px by the size table's rounding.
	const int32 Steps[5] = {80, 100, 120, 140, 160};
	const int32 Widths[5] = {1, 1, 1, 1, 2};
	const int32 Radii[5] = {2, 2, 2, 3, 3};
	for (int32 I = 0; I < 5; ++I)
	{
		TestEqual(FString::Printf(TEXT("%d%%: the line's width"), Steps[I]), SlotLineWidthPx(Steps[I]), Widths[I]);
		TestEqual(FString::Printf(TEXT("%d%%: the radius"), Steps[I]), SlotLineRadiusPx(Steps[I]), Radii[I]);
		TestEqual(FString::Printf(TEXT("%d%%: the width as the windows' thin line"), Steps[I]), SlotLineWidthPx(Steps[I]), FramePx(Steps[I]) / 2);
	}
	TestTrue(TEXT("own scale 130% at 100%: width 1, radius 3"), SlotLineWidthPx(130) == 1 && SlotLineRadiusPx(130) == 3);
	TestTrue(TEXT("own scale 200% at 100%: width 2, radius 4"), SlotLineWidthPx(200) == 2 && SlotLineRadiusPx(200) == 4);
	// The mask's pixels at 100% (40 px, width 1, radius 2) and 160% (64 px, width 2, radius 3).
	TestFalse(TEXT("100%: the corner pixel is outside the line"), IsSlotLinePixel(40, 1, 2, 0, 0));
	TestTrue(TEXT("100%: the pixels beside the corner are the line"), IsSlotLinePixel(40, 1, 2, 1, 0) && IsSlotLinePixel(40, 1, 2, 0, 1));
	TestFalse(TEXT("100%: the corner's inner pixel is inside"), IsSlotLinePixel(40, 1, 2, 1, 1));
	TestTrue(TEXT("100%: the outer ring is the line along the edges"), IsSlotLinePixel(40, 1, 2, 20, 0) && IsSlotLinePixel(40, 1, 2, 0, 20) && IsSlotLinePixel(40, 1, 2, 39, 20) && IsSlotLinePixel(40, 1, 2, 20, 39));
	TestFalse(TEXT("100%: one pixel in is inside"), IsSlotLinePixel(40, 1, 2, 20, 1) || IsSlotLinePixel(40, 1, 2, 1, 20));
	TestFalse(TEXT("100%: the other corners are outside the line"), IsSlotLinePixel(40, 1, 2, 39, 0) || IsSlotLinePixel(40, 1, 2, 0, 39) || IsSlotLinePixel(40, 1, 2, 39, 39));
	TestTrue(TEXT("160%: two pixels of line along an edge"), IsSlotLinePixel(64, 2, 3, 30, 0) && IsSlotLinePixel(64, 2, 3, 30, 1) && !IsSlotLinePixel(64, 2, 3, 30, 2));
	TestTrue(TEXT("160%: the corner rounded"), !IsSlotLinePixel(64, 2, 3, 0, 0) && IsSlotLinePixel(64, 2, 3, 1, 1) && !IsSlotLinePixel(64, 2, 3, 2, 2));
	int32 Line = 0;
	for (int32 Y = 0; Y < 40; ++Y)
	{
		for (int32 X = 0; X < 40; ++X)
		{
			Line += IsSlotLinePixel(40, 1, 2, X, Y) ? 1 : 0;
		}
	}
	TestEqual(TEXT("100%: the outer ring less its four corner pixels"), Line, 4 * 39 - 4);
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the painted part skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsSlotLine"));
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { SB::SetMenuScale(100, TEXT("test")); PersonalUIScale::SetTestStep(0); };
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Desk.SetScreen(FIntPoint(1600, 900), 100);
	SB::SetShowAuxBar(true);
	SB::SyncWindowsForTests();
	FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
	Scene.Paint();
	const FSlateBrush* Mask = SlotLineBrush(40, 100);
	TestTrue(TEXT("100%: the mask for a 40 px slot"), Mask && Mask->GetImageSize() == FVector2D(40, 40));
	const int32 Made = SlotLineMasksMadeForTests();
	for (int32 I = 0; I < 5; ++I)
	{
		Scene.Paint();
	}
	TestEqual(TEXT("100%: no mask made while it paints again"), SlotLineMasksMadeForTests(), Made);
	SB::SetMenuScale(130, TEXT("test"));
	Scene.Paint();
	const int32 At130 = SlotLineMasksMadeForTests();
	TestTrue(TEXT("130%: at most one mask more, for the new size"), At130 <= Made + 1 && SlotLineBrush(PersonalUISlotGrid::SlotPx(130), 130) != nullptr);
	Scene.Paint();
	Scene.Paint();
	TestEqual(TEXT("130%: none while it paints again"), SlotLineMasksMadeForTests(), At130);
	SB::SetMenuScale(100, TEXT("test"));
	Scene.Paint();
	TestEqual(TEXT("back to 100%: the kept mask"), SlotLineMasksMadeForTests(), At130);
	return true;
}

// After-merge build 3 (gvbz, 2026-12-02): Close (x) at the right end of the Shortcut Menu's head, -, + and Pin 28 css px left. Closing
// stops a running macro and keeps the menu closed (the per-frame open respects it); the slot and page keys do nothing while closed; the
// Spellbook's add still fills the page. Toggle Shortcut Menu (no default key) shows it again where it was, pinned, at its scale and page.
// The state in the saved window record ("shown": false; a record from before: shown).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsCloseTest, "ACE.Personal.UI.ShortcutBars.Close",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsCloseTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	// The saved record.
	{
		FPersonalUIWindowSaved S;
		S.bHasPlace = true;
		S.Scale = 120;
		const TSharedRef<FJsonObject> Shown = FPersonalUIDesk::SavedToJson(S, false);
		TestFalse(TEXT("shown: no key written"), Shown->HasField(TEXT("shown")));
		S.bHidden = true;
		const TSharedRef<FJsonObject> Hidden = FPersonalUIDesk::SavedToJson(S, false);
		bool bShown = true;
		TestTrue(TEXT("closed: \"shown\": false"), Hidden->TryGetBoolField(TEXT("shown"), bShown) && !bShown);
		TestTrue(TEXT("read back closed"), FPersonalUIDesk::SavedFromJson(Hidden).bHidden);
		TestFalse(TEXT("a record from before (no key): shown"), FPersonalUIDesk::SavedFromJson(Shown).bHidden);
	}
	// The command.
	const ACEInputBindings::FAction* Toggle = SB::Actions().FindByPredicate([](const ACEInputBindings::FAction& A) { return A.Key == SB::ToggleCommand(); });
	TestTrue(TEXT("Toggle Shortcut Menu: in the group Shortcut Menu, no default key"), Toggle && FString(Toggle->Label) == TEXT("Toggle Shortcut Menu")
		&& FString(Toggle->Page) == SB::KeyPage && Toggle->DefaultBindings.Num() == 0);
	{
		const PersonalUIKeybinds::FKeySet Set = PersonalUIKeybinds::DefaultSet();
		const auto* Slots = Set.Bindings.Find(SB::ToggleCommand());
		TestTrue(TEXT("Toggle Shortcut Menu: no key in the new set's defaults"), !Slots || !Slots->ContainsByPredicate([](const auto& S) { return S.Chord.Key.IsValid(); }));
	}
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the window part skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsClose"));
	PersonalUIScale::SetTestStep(100);
	SB::SetMacroClockForTests(100.0);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); PersonalUIWindows::SetPinned(SB::MainId, false); SB::SetMenuScale(100, TEXT("test")); PersonalUIScale::SetTestStep(0); };
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SetRows(2);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(300, 500));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	if (!TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid() && Bar->GetCloseButton().IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("shown at first"), SB::IsMenuShown());
	// The head: Close at the right end, 4 apart from Pin; each button 24.
	{
		const PersonalUIShortcutBarsWidgets::FLayoutPx& L = Bar->GetLayout();
		TestEqual(TEXT("Close at the head's right end"), L.Close.Max.X, L.Head.Max.X);
		TestEqual(TEXT("Pin 28 css px left of the right end"), L.Pin.Max.X, L.Head.Max.X - 28);
		TestEqual(TEXT("+ 28 css px left of where it was (24 + 4 left of Pin)"), L.Larger.Max.X, L.Pin.Min.X - 4);
		TestEqual(TEXT("Close's picture"), Bar->GetCloseButton()->GetPiece(), FName(TEXT("winbtn_close")));
		TestEqual(TEXT("its place on the screen"), RectOf(Bar->GetCloseButton()), FIntRect(Desk.Rect(SB::MainId).Min + L.Close.Min, Desk.Rect(SB::MainId).Min + L.Close.Max));
	}
	// Pinned and at 120%, on page 3, with a macro running: Close (with Quick-show, as the player sees it).
	SB::SetMenuScale(120, TEXT("test"));
	SB::SetPage(2, TEXT("test"));
	SB::SyncWindowsForTests();
	PersonalUIWindows::SetPinned(SB::MainId, true);
	Scene.Paint();
	const FIntRect Before = Desk.Rect(SB::MainId);
	SB::Bind(5, FSlot::MakeMacro(TEXT("Home"), 0x06004CF7, TEXT("/hom\n/wait 2000\n/say done"), 0), TEXT("test"));
	SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
	TestTrue(TEXT("a macro runs"), SB::Use(5, TEXT("test")) && SB::IsMacroRunning());
	SB::SyncWindowsForTests();
	Desk.Options.bQuickShow = true;
	Scene.Paint();
	Bar = BarOf(SB::MainId);
	Scene.Click(Middle(RectOf(Bar->GetCloseButton())));
	Desk.Options.bQuickShow = false;
	SB::SyncWindowsForTests();
	Scene.Paint();
	TestFalse(TEXT("Close: closed"), SB::IsMenuShown());
	TestFalse(TEXT("Close: the window is gone"), PersonalUIWindows::IsOpen(SB::MainId));
	TestFalse(TEXT("Close: the macro stopped"), SB::IsMacroRunning());
	SB::SyncWindowsForTests();
	TestFalse(TEXT("the per-frame open keeps it closed"), PersonalUIWindows::IsOpen(SB::MainId));
	TestTrue(TEXT("the closed state is in the saved record"), Desk.FindSaved(SB::MainId) && Desk.FindSaved(SB::MainId)->bHidden);
	// Keys while closed.
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(0));
	TestEqual(TEXT("closed: a slot key does nothing"), F.Joined(), FString());
	SB::PressCommandForTests(SB::PageCommand(true));
	SB::PressCommandForTests(SB::PageCommand(false));
	TestEqual(TEXT("closed: the page keys do nothing"), SB::Book().Page, 2);
	// The Spellbook's add still fills the first empty slot of the page.
	const int32 Added = SB::AddSpell(1790, TEXT("test"));
	TestTrue(TEXT("closed: the Spellbook's add fills a slot"), Added != INDEX_NONE && SB::Book().Shown(Added).Kind == EKind::Spell);
	// Toggle Shortcut Menu: shown again where it was, pinned, at its scale and page.
	SB::PressCommandForTests(SB::ToggleCommand());
	TestTrue(TEXT("Toggle: shown"), SB::IsMenuShown());
	SB::SyncWindowsForTests();
	Scene.Paint();
	TestTrue(TEXT("Toggle: the window is back"), PersonalUIWindows::IsOpen(SB::MainId));
	TestEqual(TEXT("Toggle: at its place"), Desk.Rect(SB::MainId), Before);
	TestTrue(TEXT("Toggle: still pinned"), Desk.IsPinned(SB::MainId));
	TestEqual(TEXT("Toggle: its scale"), SB::MenuScale(), 120);
	TestEqual(TEXT("Toggle: its page"), SB::Book().Page, 2);
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(0));
	TestEqual(TEXT("shown: a slot key acts"), F.Joined(), FString(TEXT("self")));
	SB::PressCommandForTests(SB::ToggleCommand());
	TestFalse(TEXT("Toggle again: closed"), SB::IsMenuShown());
	SB::SetMenuShown(true, TEXT("test"));
	return true;
}

// After-merge build 3 (gvbz, 2026-12-02): Hide Blank Slots ([Personal.UI] HideBlankSlots, off by default). On and pinned, a blank slot is
// hidden (draws nothing, no tooltip, a press goes to the world); a filled one stays; blanks show while a spell or a slot is dragged and
// while Quick-show is held; not pinned all show; the window keeps its size. The Auxiliary Menu is not touched.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsHideBlankTest, "ACE.Personal.UI.ShortcutBars.HideBlank",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsHideBlankTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsHideBlank"));
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { PersonalUISpells::CancelDrag(); PersonalUIWindows::SetPinned(SB::MainId, false); PersonalUIScale::SetTestStep(0); };
	TestFalse(TEXT("off by default"), SB::HideBlankSlots());
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SetRows(2);
	SB::SetShowAuxBar(true);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(300, 500));
	SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
	SB::Bind(2, FSlot::MakeSelf(), TEXT("test"));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	const TSharedPtr<SPersonalUIShortcutBar> Aux = BarOf(SB::AuxId);
	if (!TestTrue(TEXT("the menus"), Bar.IsValid() && Aux.IsValid()))
	{
		return false;
	}
	auto OverMenu = [&Scene](FIntPoint P)
	{
		Scene.Paint();
		for (const FWidgetAndPointer& Each : Scene.Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false))
		{
			if (Each.Widget->GetTag() == FName(PersonalUIHit::BlockerTag) && Each.Widget->GetVisibility() == EVisibility::Visible)
			{
				return true;
			}
		}
		return false;
	};
	const FIntRect Size = Desk.Rect(SB::MainId);
	const TSharedPtr<SPersonalUIShortcutSlot> Filled = Bar->GetSlot(0);
	const TSharedPtr<SPersonalUIShortcutSlot> Blank = Bar->GetSlot(1);
	const TSharedPtr<SPersonalUIShortcutSlot> BlankRow2 = Bar->GetSlot(PersonalUIShortcuts::PlaceOf(1, 4));
	const FIntPoint BlankAt = Middle(RectOf(Blank)), FilledAt = Middle(RectOf(Filled));
	SB::SetHideBlankSlots(true);
	TestTrue(TEXT("on: written"), SB::HideBlankSlots() && GConfig->GetBoolOrDefault(TEXT("Personal.UI"), TEXT("HideBlankSlots"), false, GGameUserSettingsIni));
	Scene.Paint();
	TestTrue(TEXT("on, not pinned: every slot shows"), !Blank->IsHiddenBlank() && !BlankRow2->IsHiddenBlank() && OverMenu(BlankAt));
	PersonalUIWindows::SetPinned(SB::MainId, true);
	Scene.Paint();
	TestTrue(TEXT("on, pinned: a blank slot is hidden"), Blank->IsHiddenBlank() && BlankRow2->IsHiddenBlank());
	TestFalse(TEXT("on, pinned: a filled slot stays"), Filled->IsHiddenBlank());
	TestEqual(TEXT("on, pinned: the hidden slot takes no press"), Blank->GetVisibility(), EVisibility::HitTestInvisible);
	TestFalse(TEXT("on, pinned: a press on a hidden blank slot goes to the world"), OverMenu(BlankAt));
	TestTrue(TEXT("on, pinned: a filled slot takes its press"), Scene.Press(FilledAt) == StaticCastSharedPtr<SWidget>(Filled));
	Scene.Release(FilledAt);
	TestEqual(TEXT("on, pinned: the window keeps its size"), Desk.Rect(SB::MainId), Size);
	TestFalse(TEXT("the Auxiliary Menu's blank slots are not hidden"), Aux->GetSlot(3)->IsHiddenBlank());
	// No tooltip and no menu: the pointer does not reach it.
	Scene.Paint();
	TestFalse(TEXT("on, pinned: the pointer does not reach a hidden blank slot (no hover, tooltip or menu)"),
		Scene.Grid.GetBubblePath(FVector2D(BlankAt) + FVector2D(0.5, 0.5), 0.f, false).ContainsByPredicate([&Blank](const FWidgetAndPointer& W) { return &W.Widget.Get() == Blank.Get(); }));
	// Something dragged: the blanks show (and take the drop).
	PersonalUISpells::BeginDrag(1790, FVector2D(BlankAt));
	Scene.Paint();
	TestTrue(TEXT("a spell dragged: the blanks show and take the pointer"), !Blank->IsHiddenBlank()
		&& Scene.Grid.GetBubblePath(FVector2D(BlankAt) + FVector2D(0.5, 0.5), 0.f, false).ContainsByPredicate([&Blank](const FWidgetAndPointer& W) { return &W.Widget.Get() == Blank.Get(); }));
	PersonalUISpells::CancelDrag();
	Scene.Paint();
	TestTrue(TEXT("the drag ended: hidden again"), Blank->IsHiddenBlank());
	// Quick-show held: all show.
	Desk.Options.bQuickShow = true;
	Scene.Paint();
	TestTrue(TEXT("Quick-show: the blanks show"), !Blank->IsHiddenBlank() && OverMenu(BlankAt));
	Desk.Options.bQuickShow = false;
	SB::SetHideBlankSlots(false);
	Scene.Paint();
	TestFalse(TEXT("off, pinned: the blanks show"), Blank->IsHiddenBlank());
	return true;
}

// After-merge build 3 (gvbz, 2026-12-02): Disable Dragging ([Personal.UI] DisableDragging, off by default). On, no drag starts from a
// Shortcut Menu slot: no swap, no drag out to clear; drops from the Backpack and the Spellbook still bind; Clear Slot stays in the menu and
// works. The Auxiliary Menu's slots still drag. Both new options are rows of Shortcut Menu Options on Config, Disable Dragging directly
// after Hide Blank Slots, both off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsNoDragTest, "ACE.Personal.UI.ShortcutBars.NoDrag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsNoDragTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsNoDrag"));
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	TestFalse(TEXT("off by default"), SB::DisableDragging());
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SetRows(2);
	SB::SetShowAuxBar(true);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(300, 500));
	Desk.MoveTo(SB::AuxId, FIntPoint(1000, 500));
	SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
	F.AuxItems[0] = 0x80000010;
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	const TSharedPtr<SPersonalUIShortcutBar> Aux = BarOf(SB::AuxId);
	if (!TestTrue(TEXT("the menus"), Bar.IsValid() && Aux.IsValid()))
	{
		return false;
	}
	SB::SetDisableDragging(true);
	TestTrue(TEXT("on: written"), SB::DisableDragging() && GConfig->GetBoolOrDefault(TEXT("Personal.UI"), TEXT("DisableDragging"), false, GGameUserSettingsIni));
	// No slot to slot move.
	Scene.Drag(Middle(RectOf(Bar->GetSlot(0))), Middle(RectOf(Bar->GetSlot(2))));
	TestTrue(TEXT("on: a slot is not moved to another"), SB::Book().Shown(0).Kind == EKind::Self && SB::Book().Shown(2).IsEmpty());
	TestFalse(TEXT("on: no drag started"), PersonalUIShortcutBarsWidgets::IsDragging());
	// No drag out to clear.
	Scene.Drag(Middle(RectOf(Bar->GetSlot(0))), FIntPoint(800, 100));
	TestEqual(TEXT("on: a slot dragged out is not cleared"), SB::Book().Shown(0).Kind, EKind::Self);
	// Drops still bind.
	int32 Place = INDEX_NONE;
	TestTrue(TEXT("on: a spell dropped from the Spellbook binds"), SB::DropSpell(FVector2D(Middle(RectOf(Bar->GetSlot(3)))) + FVector2D(.5, .5), 1790, Place) && Place == 3
		&& SB::Book().Shown(3).Kind == EKind::Spell);
	TestTrue(TEXT("on: an item dropped from the Backpack binds"), SB::DropItem(FVector2D(Middle(RectOf(Bar->GetSlot(4)))) + FVector2D(.5, .5), 0x80000020)
		&& SB::Book().Shown(4).Kind == EKind::Item);
	// Clear Slot stays.
	TestTrue(TEXT("on: Clear Slot in the slot menu"), SB::MenuItems(false, 3).Contains(TEXT("Clear Slot")));
	SB::PickMenu(false, 3, TEXT("Clear Slot"), TEXT("test"));
	TestTrue(TEXT("on: Clear Slot clears"), SB::Book().Shown(3).IsEmpty());
	// The Auxiliary Menu is not touched.
	Scene.Drag(Middle(RectOf(Aux->GetSlot(0))), Middle(RectOf(Aux->GetSlot(5))));
	TestTrue(TEXT("on: the Auxiliary Menu's slots still drag"), F.AuxItems[5] == 0x80000010);
	// Off again: the drag moves.
	SB::SetDisableDragging(false);
	Scene.Drag(Middle(RectOf(Bar->GetSlot(0))), Middle(RectOf(Bar->GetSlot(2))));
	TestTrue(TEXT("off: the drag moves the slot"), SB::Book().Shown(2).Kind == EKind::Self && SB::Book().Shown(0).IsEmpty());
	// Config: both rows, Disable Dragging directly after Hide Blank Slots, both off.
	SB::SetHideBlankSlots(false);
	const TSharedRef<SPersonalUISettingsPage> Page = SNew(SPersonalUISettingsPage).Page(EPersonalUISettingsPage::Config);
	const TMap<FString, FIntRect>& Placed = Page->GetPlaced();
	const FIntRect* Hide = Placed.Find(TEXT("content:toggle Hide Blank Slots"));
	const FIntRect* NoDrag = Placed.Find(TEXT("content:toggle Disable Dragging"));
	const FIntRect* Keys = Placed.Find(TEXT("content:toggle Show Key Labels"));
	TestTrue(TEXT("Config: Hide Blank Slots after Show Key Labels, Disable Dragging directly after it"), Hide && NoDrag && Keys && Hide->Min.Y - Keys->Min.Y == 32 && NoDrag->Min.Y - Hide->Min.Y == 32);
	TestTrue(TEXT("Config: both off"), Page->GetCheck(TEXT("Hide Blank Slots")) && !Page->GetCheck(TEXT("Hide Blank Slots"))->IsChecked()
		&& Page->GetCheck(TEXT("Disable Dragging")) && !Page->GetCheck(TEXT("Disable Dragging"))->IsChecked());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// After-merge build 4a (gvbz, 2026-12-02; UI_Remaining.md 5, "Build 4a"): the wand spell, the element changers, Cooldown Timers and
// stopping a macro. The changers' table here is a small one of the tests' own (PersonalUIShortcutElements::SetSpellsForTests); the real
// DAT's is checked by ACE.Personal.UI.ShortcutElements.Dat.

namespace PersonalUIShortcutBarsTests
{
	namespace EL = PersonalUIShortcutElements;

	/** The category of a form's element (acid, bludgeon, cold, electric, fire, pierce, slash from the form's first). */
	uint32 CategoryOf(uint32 Base, int32 Element)
	{
		static const int32 Offset[EL::Count] = {4, 2, 0, 3, 5, 1, 6};
		return Base + uint32(Offset[Element]);
	}

	/**
	 * The tests' war spells: bolts of level 1 in all seven elements (9001 + element), arcs of level 1 in fire and frost only (9101, 9102),
	 * a fire streak of level 2 with no other element (9201), and a non-war spell (9301, life magic) in the Missile category.
	 */
	TArray<EL::FSpellFacts> TestWar()
	{
		TArray<EL::FSpellFacts> Out;
		for (int32 E = 0; E < EL::Count; ++E)
		{
			Out.Add({9001 + E, EL::WarSchool, CategoryOf(117, E), 1, FString::Printf(TEXT("%s Bolt I"), EL::Name(E)), uint32(0x06001000 + E)});
		}
		Out.Add({9101, EL::WarSchool, CategoryOf(117, EL::Fire), 1, TEXT("Fire Arc I"), 0x06002001});
		Out.Add({9102, EL::WarSchool, CategoryOf(117, EL::Frost), 1, TEXT("Frost Arc I"), 0x06002002});
		Out.Add({9201, EL::WarSchool, CategoryOf(243, EL::Fire), 2, TEXT("Fire Streak II"), 0x06002003});
		// A fire volley and a fire blast of level 3 (the pictures' row), no other element.
		Out.Add({9401, EL::WarSchool, CategoryOf(207, EL::Fire), 3, TEXT("Fire Volley III"), 0x06002005});
		Out.Add({9501, EL::WarSchool, CategoryOf(131, EL::Fire), 3, TEXT("Fire Blast III"), 0x06002006});
		Out.Add({9301, 4, CategoryOf(117, EL::Fire), 1, TEXT("Not War"), 0x06002004});
		return Out;
	}
}

// The wand spell: Wand Spell binds it; the slot follows the held caster (its spell id, its tooltip names the spell); with none held or one
// with no spell it stays and is not available, keeping its last spell; outside magic mode as a spell slot; a use casts through the caster;
// the file keeps it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsWandTest, "ACE.Personal.UI.ShortcutBars.Wand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsWandTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsWand"));
	const int32 Place = PlaceOf(0, 4);
	// No caster held: the slot binds with no spell, "Wand Spell", the plain symbol, not available.
	SB::FWorld W = MagicWorld();
	SB::SetWorldForTests(W);
	TestTrue(TEXT("Wand Spell binds a wand slot"), SB::BindWand(Place, TEXT("test")) && SB::Book().Shown(Place).Kind == EKind::Wand);
	TestEqual(TEXT("never had a spell: Wand Spell"), SB::Book().Shown(Place).Title(), FString(TEXT("Wand Spell")));
	TestEqual(TEXT("no spell yet"), SB::Book().Shown(Place).Spell, 0);
	SB::FReady R = SB::Ready(SB::Book().Shown(Place));
	TestTrue(TEXT("no caster held: not available"), !R.bReady && R.Reason == SB::NoCasterLine);
	TestFalse(TEXT("no caster held: a use does nothing"), SB::Use(Place, TEXT("test")));
	// A caster with a spell is held: the slot takes its spell at once.
	W.HeldCaster = 0x80000050;
	W.HeldCasterSpell = 2054;
	SB::SetWorldForTests(W);
	TestEqual(TEXT("held caster: the slot has its spell"), SB::Book().Shown(Place).Spell, 2054);
	TestEqual(TEXT("its tooltip names the spell"), SB::Book().Shown(Place).Title(), FString(TEXT("Spell 2054")));
	R = SB::Ready(SB::Book().Shown(Place));
	TestTrue(TEXT("held caster, magic mode: ready, the caster used"), R.bReady && R.Guid == 0x80000050 && R.Spell == 2054);
	F.Calls.Reset();
	TestTrue(TEXT("a use casts the spell through the caster"), SB::Use(Place, TEXT("test")) && F.Joined() == TEXT("wand 2054 80000050"));
	// Another caster: the slot follows it (a wand slot on another page too).
	SB::SetPage(3, TEXT("test"));
	SB::BindWand(PlaceOf(1, 0), TEXT("test"));
	SB::SetPage(0, TEXT("test"));
	W.HeldCaster = 0x80000051;
	W.HeldCasterSpell = 1790;
	SB::SetWorldForTests(W);
	TestTrue(TEXT("another caster: followed, on every page"), SB::Book().Shown(Place).Spell == 1790 && SB::Book().At(3, PlaceOf(1, 0)).Spell == 1790);
	// A caster with no spell: kept, not available.
	W.HeldCasterSpell = 0;
	SB::SetWorldForTests(W);
	R = SB::Ready(SB::Book().Shown(Place));
	TestTrue(TEXT("a caster with no spell: the last spell kept, not available"), SB::Book().Shown(Place).Spell == 1790 && !R.bReady && R.Reason == SB::NoCasterSpellLine);
	// None held: kept, not available.
	W.HeldCaster = 0;
	SB::SetWorldForTests(W);
	R = SB::Ready(SB::Book().Shown(Place));
	TestTrue(TEXT("none held: the last spell kept, not available"), SB::Book().Shown(Place).Spell == 1790 && !R.bReady && R.Reason == SB::NoCasterLine);
	// Outside magic mode: as a spell slot.
	W.HeldCaster = 0x80000051;
	W.HeldCasterSpell = 1790;
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	SB::SetWorldForTests(W);
	R = SB::Ready(SB::Book().Shown(Place));
	TestTrue(TEXT("melee mode: Requires magic stance."), !R.bReady && R.Reason == TEXT("Requires magic stance."));
	TestEqual(TEXT("a spell slot says the same"), SB::Ready(FSlot::MakeSpell(1790, TEXT("Spell"), 0)).Reason, R.Reason);
	// The file keeps the wand slot and its last spell; an old file's reader skips the unknown kind with a line.
	FBook Back;
	FString Error;
	TArray<FString> Problems;
	TestTrue(TEXT("the file keeps the wand slot"), FromJson(ToJson(SB::Book()), Back, Error, &Problems) && Back.At(0, Place) == SB::Book().Shown(Place) && Problems.IsEmpty());
	TestEqual(TEXT("the file's version stays 1"), FileVersion, 1);
	// The macro window's Wand Spell fills the window's slot and closes it.
	if (FSlateApplication::IsInitialized())
	{
		const int32 WindowPlace = PlaceOf(0, 8);
		SB::OpenMacroWindow(WindowPlace, TEXT("test"));
		const TSharedPtr<SPersonalUIShortcutMacroWindow> MacroW = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		// Automation build B: chosen in the selector, then Save Macro.
		if (TestTrue(TEXT("the Wand Spell cell"), MacroW.IsValid() && MacroW->GetFunctionCells().Num() == PersonalUIShortcutMacro::NumFunctions))
		{
			MacroW->ChooseFunction(PersonalUIShortcutMacro::EFunction::WandSpell);
			MacroW->GetButton(TEXT("Save"))->Click();
			TestTrue(TEXT("Wand Spell: the slot holds the wand spell, the window closed"), !SB::IsMacroWindowOpen() && SB::Book().Shown(WindowPlace).Kind == EKind::Wand
				&& SB::Book().Shown(WindowPlace).Spell == 1790);
		}
	}
	return true;
}

// The element changers: Element Changer's question (its text, Yes at the left and No at the right; No changes nothing); Yes binds the
// seven in order on slots 1 to 7 of the highest row showing, whatever slot the window was for, and closes it; a changer is a slot kind
// (dragged, cleared, its tooltip names the element, the file keeps it); a use on a page with known, unknown and counterpart-less spells
// and spells in hidden rows; the mark's rule.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsChangersTest, "ACE.Personal.UI.ShortcutBars.Changers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsChangersTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsChangers"));
	EL::SetSpellsForTests(TestWar());
	ON_SCOPE_EXIT
	{
		EL::SetSpellsForTests({});
		SB::SetAskForTests(nullptr);
	};
	SB::SetRows(3);
	// The question: Yes at the left, No at the right; No: nothing changes, the window stays.
	FPersonalUIConfirmForm Asked;
	TFunction<void(const FString&)> Answer;
	SB::SetAskForTests([&Asked, &Answer](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
	{
		Asked = Form;
		Answer = OnAnswer;
		return true;
	});
	const int32 WindowPlace = PlaceOf(0, 9);
	if (FSlateApplication::IsInitialized())
	{
		SB::OpenMacroWindow(WindowPlace, TEXT("test"));
		const TSharedPtr<SPersonalUIShortcutMacroWindow> MacroW = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		if (TestTrue(TEXT("the macro window"), MacroW.IsValid() && MacroW->GetFunctionCells().Num() == PersonalUIShortcutMacro::NumFunctions))
		{
			// Automation build B: Element Changer is a cell of the selector, after Wand Spell; Save Macro asks the question.
			const FIntRect* Wand = MacroW->GetPlaced().Find(TEXT("function Wand Spell"));
			const FIntRect* Changer = MacroW->GetPlaced().Find(TEXT("function Element Changer"));
			TestTrue(TEXT("Element Changer after Wand Spell in the selector's row"), Wand && Changer && Changer->Min.Y == Wand->Min.Y && Changer->Min.X > Wand->Max.X);
			MacroW->ChooseFunction(PersonalUIShortcutMacro::EFunction::ElementChanger);
			MacroW->GetButton(TEXT("Save"))->Click();
			TestEqual(TEXT("the question's text"), Asked.Text, FString(TEXT("Replace slots 1 to 7 of the top row on this page?")));
			TestTrue(TEXT("Yes at the left, No at the right; Escape answers No"), Asked.ShownButtons() == TArray<FString>({TEXT("Yes"), TEXT("No")}) && Asked.Cancel == TEXT("No"));
			const FBook Before = SB::Book();
			if (Answer)
			{
				Answer(TEXT("No"));
			}
			TestTrue(TEXT("No: nothing changes, the window stays"), SB::Book() == Before && SB::IsMacroWindowOpen());
			MacroW->GetButton(TEXT("Save"))->Click();
			if (Answer)
			{
				Answer(TEXT("Yes"));
			}
			TestFalse(TEXT("Yes: the window closes"), SB::IsMacroWindowOpen());
			TestTrue(TEXT("Yes: the window's slot is not used"), SB::Book().Shown(WindowPlace).IsEmpty());
		}
	}
	else
	{
		SB::BindChangers(TEXT("test"));
	}
	// The places and the order: slots 1 to 7 of the highest row showing (3 rows: row 3).
	bool bOrder = true;
	for (int32 E = 0; E < EL::Count; ++E)
	{
		const FSlot& S = SB::Book().Shown(PlaceOf(2, E));
		bOrder &= S.Kind == EKind::Changer && S.Element == E;
	}
	TestTrue(TEXT("fire, frost, acid, lightning, pierce, bludgeon, slash on slots 1 to 7 of the top row"), bOrder && SB::Book().Shown(PlaceOf(2, 7)).IsEmpty());
	TestEqual(TEXT("a changer's tooltip names its element"), SB::Book().Shown(PlaceOf(2, 1)).Title(), FString(TEXT("Element Changer: Frost")));
	// One row: the bottom row.
	SB::SetRows(1);
	SB::BindChangers(TEXT("test"));
	TestTrue(TEXT("one row showing: on row 1"), SB::Book().Shown(PlaceOf(0, 0)).Kind == EKind::Changer && SB::Book().Shown(PlaceOf(0, 6)).Element == EL::Slash);
	for (int32 E = 0; E < EL::Count; ++E)
	{
		SB::Clear(PlaceOf(0, E), TEXT("test"));
	}
	SB::SetRows(2);
	// A slot kind of its own: dragged (swapped) and cleared like any slot; the file keeps it.
	TestTrue(TEXT("a changer moves to another slot"), SB::SwapPlaces(PlaceOf(2, 0), PlaceOf(1, 11), TEXT("test")) && SB::Book().Shown(PlaceOf(1, 11)).Kind == EKind::Changer);
	SB::SwapPlaces(PlaceOf(1, 11), PlaceOf(2, 0), TEXT("test"));
	FBook Back;
	FString Error;
	TArray<FString> Problems;
	TestTrue(TEXT("the file keeps the changers"), FromJson(ToJson(SB::Book()), Back, Error, &Problems) && Back == SB::Book() && Problems.IsEmpty());
	// The mark: no war spell on the page: none.
	TestEqual(TEXT("no war spell: no mark"), SB::PageElement(), INDEX_NONE);
	// A use: the fire bolt (known) and the fire arc (not known) on row 1, the fire streak (none in frost) on row 1, a fire bolt in a hidden
	// row (row 4 with 2 rows shown), a spell that is not war magic.
	SB::Bind(PlaceOf(0, 7), FSlot::MakeSpell(9001, TEXT("Fire Bolt I"), 0), TEXT("test"));
	SB::Bind(PlaceOf(0, 8), FSlot::MakeSpell(9101, TEXT("Fire Arc I"), 0), TEXT("test"));
	SB::Bind(PlaceOf(0, 9), FSlot::MakeSpell(9201, TEXT("Fire Streak II"), 0), TEXT("test"));
	SB::Bind(PlaceOf(3, 4), FSlot::MakeSpell(9001, TEXT("Fire Bolt I"), 0), TEXT("test"));
	SB::Bind(PlaceOf(0, 10), FSlot::MakeSpell(9301, TEXT("Not War"), 0), TEXT("test"));
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {9001, 9002, 9201};
	SB::SetWorldForTests(W);
	TestEqual(TEXT("all fire: the fire changer's mark"), SB::PageElement(), int32(EL::Fire));
	F.Calls.Reset();
	// The frost changer's use (as a click or its key: its slot used; it is in a row not shown now, as a key can use it).
	TestTrue(TEXT("the frost changer's use"), SB::Use(PlaceOf(2, 1), TEXT("test")));
	TestEqual(TEXT("the bolt: frost"), SB::Book().Shown(PlaceOf(0, 7)).Spell, 9002);
	TestEqual(TEXT("the arc: frost, switched though not known"), SB::Book().Shown(PlaceOf(0, 8)).Spell, 9102);
	TestEqual(TEXT("the streak: none in frost, left as it is"), SB::Book().Shown(PlaceOf(0, 9)).Spell, 9201);
	TestEqual(TEXT("the hidden row's bolt: frost"), SB::Book().At(0, PlaceOf(3, 4)).Spell, 9002);
	TestEqual(TEXT("not war magic: left as it is"), SB::Book().Shown(PlaceOf(0, 10)).Spell, 9301);
	TestEqual(TEXT("no cast or other call"), F.Calls.Num(), 0);
	TestEqual(TEXT("the switched slot's name"), SB::Book().Shown(PlaceOf(0, 7)).Name, FString(TEXT("Frost Bolt I")));
	TestTrue(TEXT("the unknown frost arc: not available (This spell is not known.)"), SB::Ready(SB::Book().Shown(PlaceOf(0, 8))).Reason == TEXT("This spell is not known."));
	TestEqual(TEXT("mixed (the fire streak stayed): no mark"), SB::PageElement(), INDEX_NONE);
	// Back to fire: every war spell fire again; the fire changer marked, no other.
	TestEqual(TEXT("the fire changer switches three back"), SB::UseChanger(EL::Fire, TEXT("test")), 3);
	TestTrue(TEXT("all fire again"), SB::Book().Shown(PlaceOf(0, 7)).Spell == 9001 && SB::Book().Shown(PlaceOf(0, 8)).Spell == 9101 && SB::Book().At(0, PlaceOf(3, 4)).Spell == 9001);
	TestEqual(TEXT("the fire changer's mark"), SB::PageElement(), int32(EL::Fire));
	TestEqual(TEXT("a use with nothing to switch"), SB::UseChanger(EL::Fire, TEXT("test")), 0);
	// Only the streak and the bolts: acid has bolts only; the arc and the streak have no acid version.
	SB::UseChanger(EL::Acid, TEXT("test"));
	TestTrue(TEXT("acid: the bolts switched, the arc and the streak left"), SB::Book().Shown(PlaceOf(0, 7)).Spell == 9003 && SB::Book().Shown(PlaceOf(0, 8)).Spell == 9101
		&& SB::Book().Shown(PlaceOf(0, 9)).Spell == 9201);
	SB::UseChanger(EL::Fire, TEXT("test"));
	if (FSlateApplication::IsInitialized())
	{
		// The mark on the slot: the fire changer only (3 rows: the changers' row shows).
		SB::SetRows(3);
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		Desk.SetScreen(FIntPoint(1600, 900), 100);
		PersonalUIScale::SetTestStep(100);
		SB::SyncWindowsForTests();
		FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
		Scene.Paint();
		const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
		if (TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid()))
		{
			int32 Marked = 0;
			for (int32 E = 0; E < EL::Count; ++E)
			{
				const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(PlaceOf(2, E));
				Marked += S && S->IsChangerMarked() ? 1 : 0;
			}
			TestTrue(TEXT("only the fire changer has the orange square"), Bar->GetSlot(PlaceOf(2, 0)) && Bar->GetSlot(PlaceOf(2, 0))->IsChangerMarked() && Marked == 1);
		}
		PersonalUIScale::SetTestStep(0);
	}
	return true;
}

// Cooldown Timers: the seconds as a pure function; an item's running cooldown (from the world's cooldowns, by its shared cooldown id) on
// its slot; the option off: none; the Auxiliary Menu never; the console's test cover; the seconds text made again only when the whole
// seconds change; the use is not blocked; the option on Config after Disable Dragging, on by default.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsCooldownTest, "ACE.Personal.UI.ShortcutBars.Cooldown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsCooldownTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	// The seconds: whole seconds left, rounded up; 0 once ended.
	TestEqual(TEXT("30 s left"), SB::CooldownSecondsLeft(130.0, 100.0), 30);
	TestEqual(TEXT("29.5 s left: 30"), SB::CooldownSecondsLeft(130.0, 100.5), 30);
	TestEqual(TEXT("0.2 s left: 1"), SB::CooldownSecondsLeft(100.2, 100.0), 1);
	TestEqual(TEXT("ended: 0"), SB::CooldownSecondsLeft(100.0, 100.0), 0);
	TestEqual(TEXT("past: 0"), SB::CooldownSecondsLeft(90.0, 100.0), 0);
	FBarsFixture F(TEXT("PersonalUIShortcutBarsCooldown"));
	SB::SetMacroClockForTests(100.0);
	ON_SCOPE_EXIT
	{
		SB::SetMacroClockForTests({});
		SB::SetTestCooldown(INDEX_NONE, 0.0);
		PersonalUIScale::SetTestStep(0);
	};
	TestTrue(TEXT("Cooldown Timers: on by default"), SB::CooldownTimers());
	const int32 Place = PlaceOf(0, 2), Other = PlaceOf(0, 3);
	SB::FWorld W = MagicWorld();
	W.Inventory[0].CooldownId = 213;
	W.Inventory[0].CooldownDuration = 45.0;
	W.Inventory[1].CooldownId = 213;
	W.Inventory[1].CooldownDuration = 45.0;
	W.Cooldowns.Add(213, 145.0);
	SB::SetWorldForTests(W);
	SB::BindItem(Place, 0x80000010, TEXT("test"));
	SB::BindItem(Other, 0x80000020, TEXT("test"));
	TestTrue(TEXT("the item's cooldown on its slot"), FMath::IsNearlyEqual(SB::CooldownEndAt(Place), 145.0) && SB::CooldownSecondsLeft(SB::CooldownEndAt(Place), SB::ClockNow()) == 45);
	TestEqual(TEXT("an item with no cooldown: none"), SB::CooldownEndAt(Other), 0.0);
	F.Calls.Reset();
	TestTrue(TEXT("the use is not blocked"), SB::Use(Place, TEXT("test")) && F.Calls.Num() == 1);
	SB::SetCooldownTimers(false);
	TestEqual(TEXT("Cooldown Timers off: none"), SB::CooldownEndAt(Place), 0.0);
	SB::SetCooldownTimers(true);
	// The console's test cover (slot 1 of row 1, Target Self there).
	SB::Bind(PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("test"));
	SB::SetTestCooldown(PlaceOf(0, 0), 30.0);
	TestEqual(TEXT("testcooldown 30"), SB::CooldownSecondsLeft(SB::CooldownEndAt(PlaceOf(0, 0)), SB::ClockNow()), 30);
	if (FSlateApplication::IsInitialized())
	{
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		Desk.SetScreen(FIntPoint(1600, 900), 100);
		PersonalUIScale::SetTestStep(100);
		SB::SyncWindowsForTests();
		FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
		Scene.Paint();
		const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
		const TSharedPtr<SPersonalUIShortcutBar> Aux = BarOf(SB::AuxId);
		if (TestTrue(TEXT("the menus"), Bar.IsValid() && Bar->GetSlot(Place).IsValid()))
		{
			const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(Place);
			TestTrue(TEXT("the slot's cover: 45"), S->CooldownSeconds() == 45 && S->GetCoverText() == TEXT("45"));
			// Painted again in the same second: the text is not made again; a second later it is.
			const int32 Made = SPersonalUIShortcutSlot::CoverTextsMadeForTests();
			Scene.Paint();
			SB::SetMacroClockForTests(100.4);
			Scene.Paint();
			TestEqual(TEXT("the same whole second: the text kept"), SPersonalUIShortcutSlot::CoverTextsMadeForTests(), Made);
			SB::SetMacroClockForTests(101.0);
			Scene.Paint();
			TestTrue(TEXT("a second later: 44, made once more"), S->GetCoverText() == TEXT("44") && SPersonalUIShortcutSlot::CoverTextsMadeForTests() > Made);
			SB::SetMacroClockForTests(146.0);
			TestEqual(TEXT("ended: no cover"), S->CooldownSeconds(), 0);
			TestEqual(TEXT("another slot: none"), Bar->GetSlot(Other)->CooldownSeconds(), 0);
		}
		if (Aux && Aux->GetSlot(0))
		{
			F.AuxItems[0] = 0x80000010;
			TestEqual(TEXT("the Auxiliary Menu: never"), Aux->GetSlot(0)->CooldownSeconds(), 0);
		}
		// Config: Cooldown Timers directly after Disable Dragging, on.
		const TSharedRef<SPersonalUISettingsPage> Page = SNew(SPersonalUISettingsPage).Page(EPersonalUISettingsPage::Config);
		const FIntRect* NoDrag = Page->GetPlaced().Find(TEXT("content:toggle Disable Dragging"));
		const FIntRect* Timers = Page->GetPlaced().Find(TEXT("content:toggle Cooldown Timers"));
		TestTrue(TEXT("Config: Cooldown Timers directly after Disable Dragging"), NoDrag && Timers && Timers->Min.Y - NoDrag->Min.Y == 32);
		TestTrue(TEXT("Config: on"), Page->GetCheck(TEXT("Cooldown Timers")) && Page->GetCheck(TEXT("Cooldown Timers"))->IsChecked());
	}
	return true;
}

// Stopping a macro: clearing its slot (Clear Slot, a drag out of the menu, Clear), another slot dropped onto it, a bind over it and the
// changers over it stop it; a slot moved onto another place by a swap from it is not a clear. The press is in ShortcutBars.MacroOnSlot.
// Plan 57 (gvbz, 2026-12-15): Clear Page. The head's fifth window button (winbtn_clear, the bin), tooltip Clear Page, hidden with the
// head when pinned; none on the Auxiliary Menu. It asks first (Clear All Shortcut Slots?, Clear Page and Cancel; Escape answers
// Cancel); Cancel changes nothing; Clear Page empties every slot of the page shown, all four rows, every kind, through Clear Slot's code
// (a running macro of the page stopped first), and no other page; not available while the page shown is empty.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsClearPageTest, "ACE.Personal.UI.ShortcutBars.ClearPage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsClearPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsClearPage"));
	SB::SetMacroClockForTests(100.0);
	FPersonalUIConfirmForm Asked;
	TFunction<void(const FString&)> Answer;
	int32 Asks = 0;
	SB::SetAskForTests([&Asked, &Answer, &Asks](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
	{
		Asked = Form;
		Answer = OnAnswer;
		++Asks;
		return true;
	});
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); SB::SetAskForTests(nullptr); };
	SB::SetRows(1);
	SB::SetPage(0, TEXT("test"));
	TestTrue(TEXT("an empty page: Clear Page not available, nothing asked"), SB::IsPageEmpty() && !SB::AskClearPage(TEXT("test")) && Asks == 0);
	// Every kind, in rows shown and rows not shown; a macro running; another page with a slot.
	const int32 MacroPlace = PlaceOf(0, 3);
	SB::Bind(PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("test"));
	SB::Bind(PlaceOf(0, 1), FSlot::MakeAttack(false, HeightLow), TEXT("test"));
	SB::Bind(MacroPlace, FSlot::MakeMacro(TEXT("Test"), MainPackIcon, TEXT("/wait 60000\n/say done"), 0), TEXT("test"));
	SB::Bind(PlaceOf(2, 5), FSlot::MakeSelf(), TEXT("test"));
	SB::Bind(PlaceOf(3, 11), FSlot::MakeAttack(true, HeightHigh), TEXT("test"));
	SB::Bind(PlaceOf(0, 7), FSlot::MakeSelf(), TEXT("test"), 4);
	TestTrue(TEXT("the macro runs"), SB::Use(MacroPlace, TEXT("test")) && SB::IsMacroRunning());
	TestFalse(TEXT("a page with slots"), SB::IsPageEmpty());
	TestTrue(TEXT("Clear Page asks"), SB::AskClearPage(TEXT("test")) && Asks == 1);
	TestEqual(TEXT("the question's text"), Asked.Text, FString(TEXT("Clear All Shortcut Slots?")));
	TestTrue(TEXT("Clear Page at the left, Cancel at the right; Escape answers Cancel"), Asked.ShownButtons() == TArray<FString>({TEXT("Clear Page"), TEXT("Cancel")}) && Asked.Cancel == TEXT("Cancel"));
	const FBook Before = SB::Book();
	if (Answer)
	{
		Answer(TEXT("Cancel"));
	}
	TestTrue(TEXT("Cancel: nothing changed, the macro still runs"), SB::Book().Shown(PlaceOf(0, 0)) == Before.Shown(PlaceOf(0, 0)) && !SB::IsPageEmpty() && SB::IsMacroRunning());
	SB::AskClearPage(TEXT("test"));
	if (Answer)
	{
		Answer(TEXT("Clear Page"));
	}
	TestTrue(TEXT("Clear Page: every slot of the page empty, the rows not shown too"), SB::IsPageEmpty() && SB::Book().Shown(PlaceOf(2, 5)).IsEmpty() && SB::Book().Shown(PlaceOf(3, 11)).IsEmpty());
	TestFalse(TEXT("the page's macro stopped"), SB::IsMacroRunning());
	TestFalse(TEXT("another page untouched"), SB::Book().At(4, PlaceOf(0, 7)).IsEmpty());
	TestFalse(TEXT("an empty page: nothing asked"), SB::AskClearPage(TEXT("test")));
	// An answer that comes after the page changed clears nothing.
	SB::Bind(PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("test"));
	SB::AskClearPage(TEXT("test"));
	SB::SetPage(4, TEXT("test"));
	if (Answer)
	{
		Answer(TEXT("Clear Page"));
	}
	TestTrue(TEXT("the page changed before the answer: nothing cleared"), !SB::Book().At(4, PlaceOf(0, 7)).IsEmpty() && !SB::Book().At(0, PlaceOf(0, 0)).IsEmpty());
	SB::SetPage(0, TEXT("test"));

	// The head's button.
	if (FSlateApplication::IsInitialized())
	{
		PersonalUIScale::SetTestStep(100);
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		Desk.SetScreen(FIntPoint(1600, 900), 100);
		SB::SyncWindowsForTests();
		FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
		Scene.Paint();
		const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(SB::MainId), Aux = BarOf(SB::AuxId);
		if (TestTrue(TEXT("both menus"), Main && Aux))
		{
			const TSharedPtr<SPersonalUIShortcutHeadButton> B = Main->GetClearPageButton();
			TestTrue(TEXT("the Shortcut Menu's head has Clear Page; the Auxiliary Menu none"), B.IsValid() && !Aux->GetClearPageButton().IsValid());
			if (B)
			{
				TestEqual(TEXT("its label"), B->GetLabel(), FString(TEXT("Clear Page")));
				TestEqual(TEXT("the bin's face"), B->GetPiece(), FName(TEXT("winbtn_clear")));
				TestTrue(TEXT("available on a page with slots"), B->CanAct());
				B->ShowTipForTests();
				TestEqual(TEXT("the tooltip"), Main->GetOpenTipTitle(), FString(TEXT("Clear Page")));
				Main->CloseTip();
				const int32 Before2 = Asks;
				Scene.Click(Middle(RectOf(B)));
				TestEqual(TEXT("a click asks"), Asks, Before2 + 1);
				SB::Clear(PlaceOf(0, 0), TEXT("test"));
				Scene.Paint();
				TestTrue(TEXT("an empty page: not available, the disabled face"), !B->CanAct() && B->GetPiece() == FName(TEXT("winbtn_clear_disabled")));
				Scene.Click(Middle(RectOf(B)));
				TestEqual(TEXT("a click on it asks nothing"), Asks, Before2 + 1);
				// Pinned: hidden with the head.
				PersonalUIWindows::SetPinned(SB::MainId, true);
				Desk.Options.bQuickShow = false;
				PersonalUIWindows::SetQuickShowForTests(false);
				Scene.Paint();
				TestFalse(TEXT("pinned: hidden with the head"), B->GetVisibility().IsVisible());
				PersonalUIWindows::SetPinned(SB::MainId, false);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMacroClearTest, "ACE.Personal.UI.ShortcutBars.MacroClear",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMacroClearTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMacroClear"));
	SB::SetMacroClockForTests(100.0);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	SB::SetRows(1);
	const int32 Place = PlaceOf(0, 3), Self = PlaceOf(0, 9);
	const FSlot Macro = FSlot::MakeMacro(TEXT("Test"), MainPackIcon, TEXT("/wait 60000\n/say done"), 0);
	auto Start = [&]
	{
		SB::Bind(Place, Macro, TEXT("test"));
		return SB::Use(Place, TEXT("test")) && SB::IsMacroRunning();
	};
	SB::Bind(Self, FSlot::MakeSelf(), TEXT("test"));
	TestTrue(TEXT("started"), Start());
	SB::PickMenu(false, Place, TEXT("Clear Slot"), TEXT("test"));
	TestTrue(TEXT("Clear Slot: stopped"), !SB::IsMacroRunning() && SB::Book().Shown(Place).IsEmpty());
	TestTrue(TEXT("started again"), Start());
	SB::Clear(Place, TEXT("drag out"));
	TestFalse(TEXT("dragged out of the menu (cleared): stopped"), SB::IsMacroRunning());
	TestTrue(TEXT("started again (a drop onto it)"), Start());
	SB::SwapPlaces(Self, Place, TEXT("drag"));
	TestTrue(TEXT("another slot dropped onto it: stopped"), !SB::IsMacroRunning() && SB::Book().Shown(Place).Kind == EKind::Self);
	SB::SwapPlaces(Self, Place, TEXT("drag"));
	TestTrue(TEXT("started again (a bind over it)"), Start());
	SB::Bind(Place, FSlot::MakeAttack(false, HeightLow), TEXT("macro window"));
	TestFalse(TEXT("bound over: stopped"), SB::IsMacroRunning());
	TestTrue(TEXT("started again (the changers over it)"), Start());
	SB::BindChangers(TEXT("test"));
	TestFalse(TEXT("the changers over it: stopped"), SB::IsMacroRunning());
	// Clearing another slot does not stop it.
	SB::Clear(Place, TEXT("test"));
	TestTrue(TEXT("started again (another slot cleared)"), Start());
	SB::Clear(PlaceOf(0, 0), TEXT("test"));
	TestTrue(TEXT("another slot cleared: still running"), SB::IsMacroRunning());
	SB::StopMacro(TEXT("test"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// After-merge build 4b

namespace PersonalUIShortcutBarsTests
{
	constexpr int32 Essence = 0x80000400;
	constexpr int32 Essence2 = 0x80000401;
	constexpr int32 SidePack = 0x80000700;
	constexpr int32 Spirit = 0x80000701;

	/** The magic world with two summoning essences (cooldown group 213, 20 of 50 uses) and the combat mode given. */
	SB::FWorld EssenceWorld(int32 Mode)
	{
		SB::FWorld W = MagicWorld();
		W.ConfirmedMode = Mode;
		for (const int32 Guid : {Essence, Essence2})
		{
			FACEWorldObject E = Item(Guid, Guid == Essence ? TEXT("Moderate Mana Essence") : TEXT("Moderate Spirit Essence"), Guid == Essence ? 48972 : 48973);
			E.CooldownId = PersonalUIShortcutAuto::EssenceCooldown;
			E.CooldownDuration = 45.0;
			E.Structure = 20;
			E.MaxStructure = 50;
			W.Inventory.Add(E);
		}
		// Automation build 3: an enemy is selected and was attacked (the essence's Autocast needs one; its own test is EssenceEnemy).
		W.Selected = 0x70000001;
		W.bSelectedEnemy = true;
		W.SelectedAttackAt = 1.e12;
		return W;
	}

	FACEWorldObject* Find(SB::FWorld& W, int32 Guid)
	{
		return W.Inventory.FindByPredicate([Guid](const FACEWorldObject& O) { return O.Guid == Guid; });
	}

	void RecordCalls(FBarsFixture& F)
	{
		F.Use.Wield = [&F](int32 Guid, int64 Location) { F.Calls.Add(FString::Printf(TEXT("wield %08X %X"), uint32(Guid), uint32(Location))); };
		F.Use.UseWithTarget = [&F](int32 Source, int32 Target) { F.Calls.Add(FString::Printf(TEXT("usewith %08X %08X"), uint32(Source), uint32(Target))); };
	}

	/** Plan 51: a Summon slot on a place of a page with these carried essences, the first the default (bound as the macro window saves it). */
	bool BindSummon(int32 Page, int32 Place, const SB::FWorld& W, const TArray<int32>& Essences)
	{
		FSlot S = FSlot::MakeSummon();
		for (const int32 Guid : Essences)
		{
			if (const FACEWorldObject* O = W.Inventory.FindByPredicate([Guid](const FACEWorldObject& Each) { return Each.Guid == Guid; }))
			{
				S.Essences.Add(PersonalUIItemList::FromObject(*O));
			}
		}
		return SB::Bind(Place, S, TEXT("test"), Page);
	}
}

// Ammunition with a missile weapon: found by column, the rows shown and the exact kind, the nearest first; wielded only after the weapon's
// swap ended and only when the weapon was wielded; a weapon already held does what it did; nothing while the menu is closed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAmmoTest, "ACE.Personal.UI.ShortcutBars.Ammo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAmmoTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace AU = PersonalUIShortcutAuto;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAmmo"));
	RecordCalls(F);
	SB::SetMacroClockForTests(100.0);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	constexpr int32 Bow = 0x80000300, Crossbow = 0x80000303, Arrows = 0x80000301, Quarrels = 0x80000302;
	SB::FWorld W = MagicWorld();
	W.ConfirmedMode = int32(ACECombatMode::NonCombat);
	auto Add = [&W](int32 Guid, const TCHAR* Name, int32 Class, int64 Valid, int32 Ammo)
	{
		FACEWorldObject O = Item(Guid, Name, Class, Valid == ACEEquipMask::MissileAmmo ? 100 : 1, Valid == ACEEquipMask::MissileAmmo ? 0x100 : 0x100);
		O.ValidLocations = Valid;
		O.AmmoType = Ammo;
		W.Inventory.Add(O);
	};
	Add(Bow, TEXT("Longbow"), 363, ACEEquipMask::MissileWeapon, 1);
	Add(Crossbow, TEXT("Light Crossbow"), 311, ACEEquipMask::MissileWeapon, 2);
	Add(Arrows, TEXT("Arrow"), 300, ACEEquipMask::MissileAmmo, 1);
	Add(Quarrels, TEXT("Quarrel"), 305, ACEEquipMask::MissileAmmo, 2);
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	// The column of the bow (row 1): quarrels in row 2, arrows in row 3; a mana stone above the crossbow, then quarrels.
	SB::BindItem(PlaceOf(0, 4), Bow, TEXT("test"));
	SB::BindItem(PlaceOf(1, 4), Quarrels, TEXT("test"));
	SB::BindItem(PlaceOf(2, 4), Arrows, TEXT("test"));
	SB::BindItem(PlaceOf(0, 6), Crossbow, TEXT("test"));
	SB::BindItem(PlaceOf(1, 6), 0x80000010, TEXT("test"));
	SB::BindItem(PlaceOf(2, 6), Quarrels, TEXT("test"));
	SB::BindItem(PlaceOf(2, 7), Arrows, TEXT("test"));
	const FBook& B = SB::Book();
	TestEqual(TEXT("the bow: the quarrels passed over, the arrows above them"), AU::AmmoAbove(B, B.Page, PlaceOf(0, 4), 3, 1, W), Arrows);
	TestEqual(TEXT("the crossbow: a mana stone passed over, the quarrels"), AU::AmmoAbove(B, B.Page, PlaceOf(0, 6), 3, 2, W), Quarrels);
	TestEqual(TEXT("two rows shown: the arrows' row is hidden: none"), AU::AmmoAbove(B, B.Page, PlaceOf(0, 4), 2, 1, W), 0);
	TestEqual(TEXT("another column: none (arrows only in column 8)"), AU::AmmoAbove(B, B.Page, PlaceOf(0, 5), 3, 1, W), 0);
	TestEqual(TEXT("arrows above a crossbow do not fit: none"), AU::AmmoAbove(B, B.Page, PlaceOf(1, 7), 3, 2, W), 0);
	// The use: the bow now, the arrows waiting for its swap.
	F.Calls.Reset();
	TestTrue(TEXT("the bow's slot used"), SB::Use(PlaceOf(0, 4), TEXT("test")));
	TestEqual(TEXT("the bow first, nothing else"), F.Calls, TArray<FString>({TEXT("item 80000300")}));
	TestEqual(TEXT("the arrows wait"), AU::PendingAmmo(), Arrows);
	W.bSwapPending = true;
	W.bBusy = true;
	SB::SetWorldForTests(W);
	SB::RunPassForTests();
	TestEqual(TEXT("the swap pending: nothing sent"), F.Calls.Num(), 1);
	// The menu closed: the pass does not run.
	W.bSwapPending = false;
	W.bBusy = false;
	Find(W, Bow)->WielderId = Player;
	Find(W, Bow)->CurrentWieldedLocation = ACEEquipMask::MissileWeapon;
	SB::SetWorldForTests(W);
	SB::SetMenuShown(false, TEXT("test"));
	SB::RunPassForTests();
	TestEqual(TEXT("the menu closed: nothing sent"), F.Calls.Num(), 1);
	SB::SetMenuShown(true, TEXT("test"));
	SB::RunPassForTests();
	TestEqual(TEXT("the swap ended, the bow wielded: the arrows wielded after it"), F.Calls,
		TArray<FString>({TEXT("item 80000300"), FString::Printf(TEXT("wield 80000301 %X"), uint32(ACEEquipMask::MissileAmmo))}));
	TestEqual(TEXT("nothing waits"), AU::PendingAmmo(), 0);
	// The bow already held: its slot puts it away (the use), no ammunition.
	F.Calls.Reset();
	SB::Use(PlaceOf(0, 4), TEXT("test"));
	TestTrue(TEXT("held: the use only, nothing waits"), F.Calls.Num() == 1 && AU::PendingAmmo() == 0);
	// The weapon not wielded after its swap (refused): no ammunition.
	Find(W, Bow)->WielderId = 0;
	Find(W, Bow)->CurrentWieldedLocation = 0;
	SB::SetWorldForTests(W);
	SB::Use(PlaceOf(0, 4), TEXT("test"));
	TestEqual(TEXT("waits again"), AU::PendingAmmo(), Arrows);
	F.Calls.Reset();
	SB::RunPassForTests();
	TestTrue(TEXT("not wielded: nothing sent, nothing waits"), F.Calls.Num() == 0 && AU::PendingAmmo() == 0);
	// The crossbow: the quarrels above the mana stone.
	SB::Use(PlaceOf(0, 6), TEXT("test"));
	TestEqual(TEXT("the crossbow: the quarrels wait"), AU::PendingAmmo(), Quarrels);
	// One row shown: no row above, the weapon alone.
	SB::SetRows(1);
	AU::Reset();
	SB::Use(PlaceOf(0, 4), TEXT("test"));
	TestEqual(TEXT("one row: no ammunition waits"), AU::PendingAmmo(), 0);
	return true;
}

// Autocast: only in a combat mode, after the cooldown, never while the pet is out, at 0 uses or busy; off after a requirement refusal and
// only then; one slot at a time; on any page; not while the menu is closed. The menu rows and the marks.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutocastTest, "ACE.Personal.UI.ShortcutBars.Autocast",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutocastTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace AU = PersonalUIShortcutAuto;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutocast"));
	RecordCalls(F);
	double Now = 100.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::Melee));
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(0, 0);
	// Plan 51: Autocast is Summon's; a plain essence slot has no automation rows.
	SB::BindItem(PlaceOf(1, 0), Essence, TEXT("test"));
	TestTrue(TEXT("an essence's slot"), SB::IsEssenceAt(PlaceOf(1, 0)));
	TestEqual(TEXT("a plain essence's menu: Examine and the three, no Autocast or Autofill Spirit"), SB::MenuItems(false, PlaceOf(1, 0)),
		TArray<FString>({TEXT("Examine"), TEXT("Set Key..."), TEXT("Add Macro..."), TEXT("Clear Slot")}));
	SB::Clear(PlaceOf(1, 0), TEXT("test"));
	BindSummon(0, Place, W, {Essence});
	SB::BindItem(PlaceOf(0, 1), 0x80000010, TEXT("test"));
	TestFalse(TEXT("a mana stone's slot is not an essence's"), SB::IsEssenceAt(PlaceOf(0, 1)));
	TestEqual(TEXT("Summon's menu: Edit Macro... first, Autocast after the others"), SB::MenuItems(false, Place),
		TArray<FString>({TEXT("Edit Macro..."), TEXT("Set Key..."), TEXT("Clear Slot"), TEXT("Autocast")}));
	TestEqual(TEXT("another item's menu: Examine and the three"), SB::MenuItems(false, PlaceOf(0, 1)).Num(), 4);
	bool bOn = true;
	TestTrue(TEXT("Autocast: off at first"), SB::MenuRowSwitch(Place, TEXT("Autocast"), bOn) && !bOn);
	SB::PickMenu(false, Place, TEXT("Autocast"), TEXT("test"));
	TestTrue(TEXT("a click switches it on (the check mark)"), SB::MenuRowSwitch(Place, TEXT("Autocast"), bOn) && bOn && SB::Book().Shown(Place).bAutocast);
	auto Pass = [&](double At)
	{
		Now = At;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		return F.Calls;
	};
	const TArray<FString> Used = {TEXT("item 80000400")};
	TestEqual(TEXT("in a combat mode: used"), Pass(100.0), Used);
	TestEqual(TEXT("at once again: it waits"), Pass(100.2).Num(), 0);
	W.Cooldowns.Add(AU::EssenceCooldown, 145.0);
	TestEqual(TEXT("the cooldown running: it waits"), Pass(110.0).Num(), 0);
	W.Cooldowns.Reset();
	TestEqual(TEXT("the cooldown ended: used again"), Pass(146.0), Used);
	W.ConfirmedMode = int32(ACECombatMode::NonCombat);
	TestEqual(TEXT("peace mode: nothing"), Pass(200.0).Num(), 0);
	TestTrue(TEXT("peace mode: the paused arrow"), SB::EssenceMarksAt(Place).bPaused && !SB::EssenceMarksAt(Place).bCast);
	W.ConfirmedMode = int32(ACECombatMode::Missile);
	TestTrue(TEXT("a combat mode: the green arrow"), Pass(201.0).Num() == 1 && SB::EssenceMarksAt(Place).bCast && !SB::EssenceMarksAt(Place).bPaused);
	W.bPetOut = true;
	TestEqual(TEXT("the pet out: it waits"), Pass(210.0).Num(), 0);
	W.bPetOut = false;
	W.bBusy = true;
	TestEqual(TEXT("busy: it waits"), Pass(220.0).Num(), 0);
	W.bBusy = false;
	Find(W, Essence)->Structure = 0;
	TestEqual(TEXT("0 uses: it waits"), Pass(230.0).Num(), 0);
	TestEqual(TEXT("0 uses: the red 0 (no blocked mark)"), SB::UsesShownAt(Place), 0);
	Find(W, Essence)->Structure = 20;
	TestTrue(TEXT("uses again: used, the uses shown"), Pass(240.0).Num() == 1 && SB::UsesShownAt(Place) == 20);
	// Refusals: a requirement one soon after the use turns it off; others do not, nor one heard later.
	TestTrue(TEXT("skill too low"), AU::IsRequirementRefusal(TEXT("Your Summoning is too low to use that item's magic.")));
	TestTrue(TEXT("specialized"), AU::IsRequirementRefusal(TEXT("You must have Summoning specialized to use that item's magic.")));
	TestTrue(TEXT("heritage"), AU::IsRequirementRefusal(TEXT("You must be Aluvian to use that item's magic.")));
	TestTrue(TEXT("level"), AU::IsRequirementRefusal(TEXT("You are not high enough level to use that!")));
	TestTrue(TEXT("mastery"), AU::IsRequirementRefusal(TEXT("You must be a Primalist to use the Moderate Mana Essence")));
	TestFalse(TEXT("no charges: not one"), AU::IsRequirementRefusal(TEXT("Your summoning device does not have enough charges to function!")));
	TestFalse(TEXT("already active: not one"), AU::IsRequirementRefusal(TEXT("Mana Elemental is already active")));
	TestFalse(TEXT("too recently: not one"), AU::IsRequirementRefusal(TEXT("You have used this item too recently")));
	AU::Heard(TEXT("You have used this item too recently"), 241.0);
	TestTrue(TEXT("another refusal: still on"), SB::Book().Shown(Place).bAutocast);
	AU::Heard(TEXT("Your Summoning is too low to use that item's magic."), 241.5);
	TestFalse(TEXT("a requirement refusal: off"), SB::Book().Shown(Place).bAutocast);
	TestEqual(TEXT("off: nothing"), Pass(300.0).Num(), 0);
	SB::SetEssenceRow(SB::Book().Page, Place, true, true, TEXT("test"));
	TestEqual(TEXT("on again: used"), Pass(400.0), Used);
	AU::Heard(TEXT("Your Summoning is too low to use that item's magic."), 406.0);
	TestTrue(TEXT("a refusal 6 s after the use: still on"), SB::Book().Shown(Place).bAutocast);
	// One slot at a time. Step A (gvbz, 2026-12-06): a second essence on page 3 does not take it: its row is not available until it is
	// turned off where it is on.
	SB::SetPage(2, TEXT("test"));
	BindSummon(2, Place, W, {Essence2});
	TestFalse(TEXT("the second Summon: Autocast not available"), SB::MenuRowEnabled(Place, TEXT("Autocast")));
	SB::PickMenu(false, Place, TEXT("Autocast"), TEXT("test"));
	TestTrue(TEXT("a click does nothing: the first keeps it"), !SB::Book().At(2, Place).bAutocast && SB::Book().At(0, Place).bAutocast);
	SB::SetEssenceRow(0, Place, true, false, TEXT("test"));
	TestTrue(TEXT("off on the first: available"), SB::MenuRowEnabled(Place, TEXT("Autocast")));
	SB::PickMenu(false, Place, TEXT("Autocast"), TEXT("test"));
	int32 With = 0;
	for (const FSlot& S : SB::Book().Slots)
	{
		With += S.bAutocast ? 1 : 0;
	}
	TestTrue(TEXT("one slot has it: the new one"), With == 1 && SB::Book().At(2, Place).bAutocast && !SB::Book().At(0, Place).bAutocast);
	// On another page than the one shown it still acts.
	SB::SetPage(0, TEXT("test"));
	TestEqual(TEXT("on page 3 while page 1 shows: used"), Pass(500.0), TArray<FString>({TEXT("item 80000401")}));
	// The menu closed: nothing.
	SB::SetMenuShown(false, TEXT("test"));
	TestEqual(TEXT("the menu closed: nothing"), Pass(600.0).Num(), 0);
	SB::SetMenuShown(true, TEXT("test"));
	TestEqual(TEXT("shown again: used"), Pass(601.0).Num(), 1);
	// The marks: the turning arrow and the spirit together.
	SB::SetPage(2, TEXT("test"));
	SB::SetEssenceRow(2, Place, false, true, TEXT("test"));
	const SB::FEssenceMarks M = SB::EssenceMarksAt(Place);
	TestTrue(TEXT("both marks together"), M.bCast && M.bFill && !M.bPaused);
	TestFalse(TEXT("a slot with neither: no marks"), SB::EssenceMarksAt(PlaceOf(0, 1)).Any());
	return true;
}

// Autofill Spirit: only in peace mode and below the option's number; the spirit found in a side pack; the notice once; the option.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutofillTest, "ACE.Personal.UI.ShortcutBars.AutofillSpirit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutofillTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace AU = PersonalUIShortcutAuto;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutofill"));
	RecordCalls(F);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::NonCombat));
	Find(W, Essence)->Structure = 5;
	FACEWorldObject Pack = Item(SidePack, TEXT("Pack"), 136, 1, 0x200);
	W.Inventory.Add(Pack);
	FACEWorldObject S = Item(Spirit, TEXT("Encapsulated Spirit"), AU::SpiritClass, 3);
	S.ContainerId = SidePack;
	W.Inventory.Add(S);
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(0, 0);
	// Plan 51: Summon's Autofill Spirit and its own Autofill Spirit Below (10 for a new slot, the value set before).
	BindSummon(0, Place, W, {Essence});
	TestEqual(TEXT("Autofill Spirit Below: 10 for a new Summon slot"), SB::Book().Shown(Place).FillBelow, 10);
	TestFalse(TEXT("not in the slot's menu"), SB::MenuItems(false, Place).Contains(TEXT("Autofill Spirit")));
	SB::SetEssenceRow(0, Place, false, true, TEXT("test"));
	TestTrue(TEXT("on"), SB::Book().Shown(Place).bAutofill);
	auto Pass = [&](double At)
	{
		SB::SetMacroClockForTests(At);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		return F.Calls;
	};
	const TArray<FString> Filled = {TEXT("usewith 80000701 80000400")};
	TestEqual(TEXT("peace mode, 5 of 50: the spirit from the side pack used on the essence"), Pass(100.0), Filled);
	TestEqual(TEXT("at once again: it waits for the refill"), Pass(100.5).Num(), 0);
	W.ConfirmedMode = int32(ACECombatMode::Magic);
	TestEqual(TEXT("a combat mode: nothing"), Pass(110.0).Num(), 0);
	W.ConfirmedMode = int32(ACECombatMode::NonCombat);
	Find(W, Essence)->Structure = 10;
	TestEqual(TEXT("10 left, below 10: not fewer, nothing"), Pass(120.0).Num(), 0);
	{
		FSlot Twenty = SB::Book().Shown(Place);
		Twenty.FillBelow = 20;
		SB::BindInPlace(Place, Twenty, TEXT("test"), 0);
	}
	TestEqual(TEXT("the slot's setting at 20: filled"), Pass(130.0), Filled);
	TestEqual(TEXT("kept with the slot"), SB::Book().Shown(Place).FillBelow, 20);
	Find(W, Essence)->Structure = 15;
	Find(W, Essence)->MaxStructure = 15;
	TestEqual(TEXT("full (below 20 but at its full count): nothing"), Pass(140.0).Num(), 0);
	Find(W, Essence)->MaxStructure = 50;
	Find(W, Essence)->Structure = 5;
	// No spirit: the notice once.
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == Spirit; });
	F.Notices.Reset();
	TestEqual(TEXT("no spirit: nothing used"), Pass(150.0).Num(), 0);
	TestEqual(TEXT("no spirit: the notice"), F.Notices, TArray<FString>({TEXT("No Encapsulated Spirit Available in Inventory")}));
	Pass(160.0);
	Pass(170.0);
	TestEqual(TEXT("again: not shown again"), F.Notices.Num(), 1);
	SB::SetEssenceRow(0, Place, false, false, TEXT("test"));
	SB::SetEssenceRow(0, Place, false, true, TEXT("test"));
	Pass(180.0);
	TestEqual(TEXT("the row switched off and on: shown again"), F.Notices.Num(), 2);
	W.Inventory.Add(S);
	TestEqual(TEXT("a spirit carried again: filled"), Pass(190.0), Filled);
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == Spirit; });
	Pass(200.0);
	TestEqual(TEXT("after a spirit was found: shown again"), F.Notices.Num(), 3);
	// The menu closed: nothing.
	W.Inventory.Add(S);
	SB::SetMenuShown(false, TEXT("test"));
	TestEqual(TEXT("the menu closed: nothing"), Pass(210.0).Num(), 0);
	SB::SetMenuShown(true, TEXT("test"));
	// Plan 51: the Config row is gone; the value set there is the starting value of a new Summon slot.
	if (FSlateApplication::IsInitialized())
	{
		const TSharedRef<SPersonalUISettingsPage> Page = SNew(SPersonalUISettingsPage).Page(EPersonalUISettingsPage::Config);
		TestTrue(TEXT("Config: no Autofill Spirit Below row"), !Page->GetPlaced().Contains(TEXT("content:slider track Autofill Spirit Below")) && !Page->GetSlider(TEXT("Autofill Spirit Below")).IsValid());
	}
	PersonalUIShortcuts::SetStartFillBelow(25);
	TestEqual(TEXT("[Personal.UI] AutofillSpiritBelow 25: a new Summon slot starts at 25"), FSlot::MakeSummon().FillBelow, 25);
	PersonalUIShortcuts::SetStartFillBelow(10);
	return true;
}

// The two rows' file: they survive a save and a load; an older file (no fields) reads them as off; an unreadable file is kept once.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsEssenceFileTest, "ACE.Personal.UI.ShortcutBars.EssenceFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsEssenceFileTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsEssenceFile"));
	SB::SetWorldForTests(EssenceWorld(int32(ACECombatMode::Melee)));
	const int32 Place = PlaceOf(1, 3);
	// Plan 51: Summon's Autocast, Autofill Spirit, Autofill Spirit Below and essences survive a save and a load.
	BindSummon(0, Place, EssenceWorld(int32(ACECombatMode::Melee)), {Essence, Essence2});
	SB::SetEssenceRow(0, Place, true, true, TEXT("test"));
	SB::SetEssenceRow(0, Place, false, true, TEXT("test"));
	SB::SetCharacterForTests(Server, Player);
	TestTrue(TEXT("read again: both on, the two essences, the default first"), SB::Book().Shown(Place).bAutocast && SB::Book().Shown(Place).bAutofill
		&& SB::Book().Shown(Place).Essences.Num() == 2 && SB::Book().Shown(Place).Essences[0].Guid == Essence && SB::Book().Shown(Place).FillBelow == 10);
	FBook Read;
	FString Error;
	const TSharedRef<FJsonObject> Json = ToJson(SB::Book());
	TestTrue(TEXT("the file's version stays 1"), Json->GetIntegerField(TEXT("version")) == 1 && FromJson(Json, Read, Error) && Read == SB::Book());
	// A file from before: no fields.
	const FString Old = TEXT("{\"version\":1,\"page\":1,\"pages\":[{\"page\":1,\"slots\":[{\"place\":1,\"kind\":\"item\",\"guid\":1234,\"class\":48972,")
		TEXT("\"name\":\"Moderate Mana Essence\",\"icon\":100712436,\"item_type\":32}]}]}");
	TSharedPtr<FJsonObject> OldJson;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Old), OldJson);
	TestTrue(TEXT("an older file: read, both off, an item slot"), FromJson(OldJson, Read, Error) && Read.At(0, 0).Kind == EKind::Item && !Read.At(0, 0).bAutocast && !Read.At(0, 0).bAutofill);
	SB::SetEssenceRow(0, Place, true, false, TEXT("test"));
	SB::SetEssenceRow(0, Place, false, false, TEXT("test"));
	FString Text;
	FFileHelper::LoadFileToString(Text, *SB::FilePath());
	TestFalse(TEXT("off: not written"), Text.Contains(TEXT("autocast")) || Text.Contains(TEXT("autofill")));
	// An unreadable file: a dated copy beside it before the first write, one only.
	const FString Path = F.Folder / FileName(Server, Player + 1);
	FFileHelper::SaveStringToFile(TEXT("not a shortcut file"), *Path);
	SB::SetCharacterForTests(Server, Player + 1);
	TArray<FString> Copies;
	IFileManager::Get().FindFiles(Copies, *(F.Folder / TEXT("*.unreadable-*.json")), true, false);
	TestEqual(TEXT("read: no copy yet"), Copies.Num(), 0);
	SB::Bind(PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("test"));
	IFileManager::Get().FindFiles(Copies, *(F.Folder / TEXT("*.unreadable-*.json")), true, false);
	FString Kept;
	TestTrue(TEXT("the first write: one copy of the unreadable file"), Copies.Num() == 1 && FFileHelper::LoadFileToString(Kept, *(F.Folder / (Copies.Num() ? Copies[0] : FString())))
		&& Kept == TEXT("not a shortcut file") && Copies[0].StartsWith(FPaths::GetBaseFilename(Path) + TEXT(".unreadable-")));
	SB::Bind(PlaceOf(0, 2), FSlot::MakeSelf(), TEXT("test"));
	SB::SetCharacterForTests(Server, Player + 1);
	SB::Bind(PlaceOf(0, 4), FSlot::MakeSelf(), TEXT("test"));
	Copies.Reset();
	IFileManager::Get().FindFiles(Copies, *(F.Folder / TEXT("*.unreadable-*.json")), true, false);
	TestEqual(TEXT("more writes and a read: still one copy"), Copies.Num(), 1);
	TestEqual(TEXT("the file is the client's again"), SB::Book().NumFilled(), 3);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// Fixes after build 4b

// Uses left on a slot: an item with a full count of uses shows its uses left in place of the count, from the pass's reads (no examine);
// white from 5, the burden bar's yellow at 4 to 2 and its red at 1 and 0; other items keep the count; the test uses override a place.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsUsesLeftTest, "ACE.Personal.UI.ShortcutBars.UsesLeft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsUsesLeftTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsUsesLeft"));
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::Melee));
	FACEWorldObject Kit2 = Item(0x80000021, TEXT("Healing Kit"), 628);
	Kit2.ObjectDescriptionFlags = 0x10000;
	Kit2.Structure = 3;
	Kit2.MaxStructure = 10;
	W.Inventory.Add(Kit2);
	SB::SetWorldForTests(W);
	const int32 EssencePlace = PlaceOf(0, 0), KitPlace = PlaceOf(0, 1), StonePlace = PlaceOf(0, 2), SelfPlace = PlaceOf(0, 3);
	SB::BindItem(EssencePlace, Essence, TEXT("test"));
	SB::BindItem(KitPlace, 0x80000020, TEXT("test"));
	SB::BindItem(StonePlace, 0x80000010, TEXT("test"));
	SB::Bind(SelfPlace, FSlot::MakeSelf(), TEXT("test"));
	TestEqual(TEXT("an essence: its uses left"), SB::UsesShownAt(EssencePlace), 20);
	TestEqual(TEXT("a healing kit: its own uses left"), SB::UsesShownAt(KitPlace), 10);
	TestEqual(TEXT("a stack with no count of uses: none (the count shows)"), SB::UsesShownAt(StonePlace), -1);
	TestEqual(TEXT("target self: none"), SB::UsesShownAt(SelfPlace), -1);
	TestEqual(TEXT("an empty place: none"), SB::UsesShownAt(PlaceOf(0, 4)), -1);
	// A change reaches the client: the next read of the world shows it.
	Find(W, Essence)->Structure = 19;
	SB::SetWorldForTests(W);
	TestEqual(TEXT("a use: one less at the next read"), SB::UsesShownAt(EssencePlace), 19);
	// The kit a use takes: the slot's own while it has uses, else another; only spent ones: 0.
	Find(W, 0x80000020)->Structure = 0;
	SB::SetWorldForTests(W);
	TestEqual(TEXT("the slot's own kit spent: the other kit's uses"), SB::UsesShownAt(KitPlace), 3);
	Find(W, 0x80000021)->Structure = 0;
	SB::SetWorldForTests(W);
	TestEqual(TEXT("every kit spent: 0"), SB::UsesShownAt(KitPlace), 0);
	Find(W, Essence)->Structure = 0;
	SB::SetWorldForTests(W);
	TestEqual(TEXT("an essence at 0 uses: 0"), SB::UsesShownAt(EssencePlace), 0);
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == Essence; });
	SB::SetWorldForTests(W);
	TestEqual(TEXT("not carried: none"), SB::UsesShownAt(EssencePlace), -1);
	// Another page: its own slots.
	SB::SetPage(1, TEXT("test"));
	TestEqual(TEXT("another page: nothing there"), SB::UsesShownAt(KitPlace), -1);
	SB::SetPage(0, TEXT("test"));
	TestEqual(TEXT("back: the kit"), SB::UsesShownAt(KitPlace), 0);
	// The colors.
	const FLinearColor White = PersonalUIText::Ink();
	const FLinearColor Yellow = FLinearColor::FromSRGBColor(FColor(0xD9, 0xA5, 0x20)), Red = FLinearColor::FromSRGBColor(FColor(0xBC, 0x1C, 0x03));
	for (const int32 N : {50, 6, 5})
	{
		TestTrue(FString::Printf(TEXT("%d: white"), N), SB::UsesInk(N).Equals(White));
	}
	for (const int32 N : {4, 3, 2})
	{
		TestTrue(FString::Printf(TEXT("%d: yellow"), N), SB::UsesInk(N).Equals(Yellow));
	}
	for (const int32 N : {1, 0})
	{
		TestTrue(FString::Printf(TEXT("%d: red"), N), SB::UsesInk(N).Equals(Red));
	}
	// The test uses: on any place, whatever it holds; off again.
	SB::SetTestUses({{SelfPlace, 3}});
	TestEqual(TEXT("testuses: drawn on its place"), SB::UsesShownAt(SelfPlace), 3);
	SB::SetTestUses({});
	TestEqual(TEXT("testuses off: none"), SB::UsesShownAt(SelfPlace), -1);
	SB::SetWorldForTests({});
	return true;
}

// An essence's symbol in the Shortcut Menu: drawn without the item's overlay (its level), the underlay and icon kept; other items keep theirs.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsEssenceSymbolTest, "ACE.Personal.UI.ShortcutBars.EssenceSymbol",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsEssenceSymbolTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsEssenceSymbol"));
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::Melee));
	for (FACEWorldObject& O : W.Inventory)
	{
		O.IconOverlayId = 0x06005000;
		O.IconUnderlayId = 0x06006000;
	}
	SB::SetWorldForTests(W);
	const int32 EssencePlace = PlaceOf(0, 0), StonePlace = PlaceOf(0, 1);
	SB::BindItem(EssencePlace, Essence, TEXT("test"));
	SB::BindItem(StonePlace, 0x80000010, TEXT("test"));
	TestTrue(TEXT("the essence's slot: an essence"), SB::IsEssenceShownAt(EssencePlace));
	TestFalse(TEXT("the mana stone's slot: not"), SB::IsEssenceShownAt(StonePlace));
	// The looks asked for while the menu paints, by item.
	TMap<int32, TPair<int32, int32>> Asked;
	const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	PersonalUIShortcutBarsWidgets::SetIconsForTests([&Asked, Brush](const FSlot& S, int32)
	{
		Asked.Add(S.Guid, TPair<int32, int32>(S.Overlay, S.Underlay));
		PersonalUIShortcutBarsWidgets::FIcons I;
		I.Icon = S.IsEmpty() ? nullptr : Brush;
		return I;
	});
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Desk.SetScreen(FIntPoint(1600, 900), 100);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(200, 500));
	FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
	Scene.Paint();
	TestTrue(TEXT("the essence: no overlay, its underlay kept"), Asked.Contains(Essence) && Asked[Essence].Key == 0 && Asked[Essence].Value == 0x06006000);
	TestTrue(TEXT("the mana stone: its overlay kept"), Asked.Contains(0x80000010) && Asked[0x80000010].Key == 0x06005000);
	TestEqual(TEXT("the slot keeps the overlay (only the drawing leaves it out)"), SB::Book().Shown(EssencePlace).Overlay, 0x06005000);
	PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
	SB::SetWorldForTests({});
	return true;
}

// The combat bar and the jump meter snap by their drawn outer edge (the dark edge outside their thin line): snapped over the Shortcut Menu
// (at 100% and 140% of its own scale) the edges meet and the right ends line up, with no gap and no overhang, and the bar is attached;
// the jump meter meets the combat bar the same way. At every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsCombatBarSnapTest, "ACE.Personal.UI.ShortcutBars.CombatBarSnap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsCombatBarSnapTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	namespace HC = PersonalUIHudCombat;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsCombatBarSnap"));
	ON_SCOPE_EXIT
	{
		HC::SetStateForTests({});
		HC::SyncWindowsForTests();
		PersonalUIScale::SetTestStep(0);
	};
	auto RectText = [](const FIntRect& R) { return FString::Printf(TEXT("(%d,%d)-(%d,%d) %dx%d"), R.Min.X, R.Min.Y, R.Max.X, R.Max.Y, R.Width(), R.Height()); };
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (const int32 MenuScale : {100, 140})
		{
			const FString At = FString::Printf(TEXT("%d%%, the menu at %d%%: "), Step, MenuScale);
			PersonalUIScale::SetTestStep(Step);
			const FIntPoint Screen(Css(1600.f, Step), Css(900.f, Step));
			FPersonalUIDesk& D = PersonalUIWindows::Desk();
			D.SetScreen(Screen, Step);
			D.Options = FPersonalUIDeskOptions();
			// The HUD's pieces move only with the UI lock off.
			D.Options.bUiLocked = false;
			HC::SetStateForTests({});
			HC::SyncWindowsForTests();
			PersonalUIWindows::CloseAll();
			SB::SetMenuScale(MenuScale, TEXT("test"));
			SB::SyncWindowsForTests();
			PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
			D.MoveTo(SB::MainId, FIntPoint(Css(300.f, Step), Css(600.f, Step)));
			HC::FCombatState S;
			S.bValid = true;
			S.Mode = 2;
			HC::SetStateForTests(S);
			HC::SyncWindowsForTests();
			FHitScene Scene(DeskRoot(), Screen);
			Scene.Paint();
			// The drawn outer edge: the ground (the bar's widget) and PaintGround's thin line and dark edge outside it.
			const int32 Edge = 2 * FMath::Max(1, Css(1.f, Step));
			auto Drawn = [&](const TCHAR* Id)
			{
				const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(Id);
				const TSharedPtr<SWidget> Bar = !W ? nullptr : FString(Id) == HC::CombatId ? StaticCastSharedPtr<SWidget>(SPersonalUICombatBar::FindIn(W->GetContent()))
					: StaticCastSharedPtr<SWidget>(SPersonalUIJumpMeter::FindIn(W->GetContent()));
				const FIntRect G = RectOf(Bar);
				return FIntRect(G.Min - FIntPoint(Edge, Edge), G.Max + FIntPoint(Edge, Edge));
			};
			const FIntRect Menu = D.Rect(SB::MainId);
			if (!TestTrue(At + TEXT("the combat bar shown"), PersonalUIWindows::IsOpen(HC::CombatId)))
			{
				continue;
			}
			AddInfo(At + FString::Printf(TEXT("menu %s; combat window %s drawn %s"), *RectText(Menu), *RectText(D.Rect(HC::CombatId)), *RectText(Drawn(HC::CombatId))));
			TestEqual(At + TEXT("the combat bar: its rectangle is its drawn outer edge"), Drawn(HC::CombatId), D.Rect(HC::CombatId));
			// Over the menu: 3 px right of its right end and 4 px above it, then snapped.
			const FIntPoint Size = D.Rect(HC::CombatId).Size();
			D.MoveTo(HC::CombatId, FIntPoint(Menu.Max.X - Size.X + 20, Menu.Min.Y - Size.Y - 20));
			TestTrue(At + TEXT("the combat bar moves"), D.BeginDrag(HC::CombatId, EPersonalUIZone::Move));
			D.DragTo(FIntPoint(-20 + 3, 20 - 4), false);
			D.EndDrag();
			Scene.Paint();
			const FIntRect Over = Drawn(HC::CombatId);
			AddInfo(At + FString::Printf(TEXT("snapped over the menu: drawn %s"), *RectText(Over)));
			TestEqual(At + TEXT("over the menu: the drawn edges meet"), Over.Max.Y, Menu.Min.Y);
			TestEqual(At + TEXT("over the menu: the right ends line up"), Over.Max.X, Menu.Max.X);
			if (const FPersonalUIWindowSaved* Saved = D.FindSaved(HC::CombatId))
			{
				TestTrue(At + TEXT("attached: above the menu, its right end"), Saved->Attach[1] == EPersonalUIAttach::Before && Saved->Attach[0] == EPersonalUIAttach::AlignEnd);
			}
			// The jump meter (jump held) over the combat bar: 4 px above it and 3 px right of its left end, then snapped.
			S.Jump = .5f;
			HC::SetStateForTests(S);
			HC::SyncWindowsForTests();
			Scene.Paint();
			if (!TestTrue(At + TEXT("the jump meter shown"), PersonalUIWindows::IsOpen(HC::JumpId)))
			{
				continue;
			}
			AddInfo(At + FString::Printf(TEXT("jump window %s drawn %s"), *RectText(D.Rect(HC::JumpId)), *RectText(Drawn(HC::JumpId))));
			TestEqual(At + TEXT("the jump meter: its rectangle is its drawn outer edge"), Drawn(HC::JumpId), D.Rect(HC::JumpId));
			const FIntRect Bar = D.Rect(HC::CombatId);
			const FIntPoint JSize = D.Rect(HC::JumpId).Size();
			D.MoveTo(HC::JumpId, FIntPoint(Bar.Min.X + 20, Bar.Min.Y - JSize.Y - 20));
			TestTrue(At + TEXT("the jump meter moves"), D.BeginDrag(HC::JumpId, EPersonalUIZone::Move));
			D.DragTo(FIntPoint(-20 + 3, 20 - 4), false);
			D.EndDrag();
			Scene.Paint();
			const FIntRect J = Drawn(HC::JumpId), C = Drawn(HC::CombatId);
			AddInfo(At + FString::Printf(TEXT("the jump meter snapped over the combat bar: drawn %s, the bar drawn %s"), *RectText(J), *RectText(C)));
			TestEqual(At + TEXT("the jump meter over the bar: the drawn edges meet"), J.Max.Y, C.Min.Y);
			TestEqual(At + TEXT("the jump meter over the bar: the left ends line up"), J.Min.X, C.Min.X);
		}
	}
	return true;
}

// An equipped item dragged from its equipment slot of the Backpack page onto a slot: a shortcut is made, as for an item from a pack; the item
// stays worn and nothing is sent. An item that is neither carried nor worn by the player is still refused.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsEquippedItemTest, "ACE.Personal.UI.ShortcutBars.EquippedItem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsEquippedItemTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsEquippedItem"));
	RecordCalls(F);
	constexpr int32 Wand = 0x80000500, Helm = 0x80000501, Ground = 0x80000502, Theirs = 0x80000503;
	SB::FWorld W = MagicWorld();
	auto Worn = [&W](int32 Guid, const TCHAR* Name, int32 Class, int64 Location, int32 Wielder)
	{
		FACEWorldObject O = Item(Guid, Name, Class);
		O.ContainerId = 0;
		O.WielderId = Wielder;
		O.CurrentWieldedLocation = Location;
		O.ValidLocations = Location;
		W.Inventory.Add(O);
	};
	Worn(Wand, TEXT("Wand"), 2366, ACEEquipMask::Held, Player);
	Worn(Helm, TEXT("Helm"), 76, ACEEquipMask::HeadWear, Player);
	Worn(Ground, TEXT("Dagger"), 314, 0, 0);
	Worn(Theirs, TEXT("Sword"), 351, ACEEquipMask::MeleeWeapon, Player + 1);
	SB::SetWorldForTests(W);
	// The rule.
	TestTrue(TEXT("carried in a pack"), SB::IsBindable(*Find(W, 0x80000010), Player, true));
	TestTrue(TEXT("a wielded wand"), SB::IsBindable(*Find(W, Wand), Player, false));
	TestTrue(TEXT("worn armor"), SB::IsBindable(*Find(W, Helm), Player, false));
	TestFalse(TEXT("neither carried nor worn"), SB::IsBindable(*Find(W, Ground), Player, false));
	TestFalse(TEXT("worn by someone else"), SB::IsBindable(*Find(W, Theirs), Player, false));
	// The drop (the Backpack page's drop on the menu goes to DropItem).
	F.Calls.Reset();
	if (FSlateApplication::IsInitialized())
	{
		PersonalUIScale::SetTestStep(100);
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		Desk.SetScreen(FIntPoint(1600, 900), 100);
		SB::SyncWindowsForTests();
		Desk.MoveTo(SB::MainId, FIntPoint(200, 500));
		FHitScene Scene(DeskRoot(), FIntPoint(1600, 900));
		Scene.Paint();
		const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(SB::MainId);
		TestTrue(TEXT("the wand dropped on slot 3: a shortcut"), SB::DropItem(FVector2D(Middle(RectOf(Main->GetSlot(2)))), Wand)
			&& SB::Book().Shown(2).Kind == EKind::Item && SB::Book().Shown(2).Guid == Wand && SB::Book().Shown(2).Name == TEXT("Wand"));
	}
	else
	{
		TestTrue(TEXT("the wand bound on slot 3"), SB::BindItem(2, Wand, TEXT("test")) && SB::Book().Shown(2).Guid == Wand);
	}
	TestTrue(TEXT("the helm bound"), SB::BindItem(3, Helm, TEXT("test")) && SB::Book().Shown(3).Guid == Helm);
	TestEqual(TEXT("nothing sent"), F.Calls.Num(), 0);
	TestTrue(TEXT("the wand stays worn"), Find(W, Wand)->CurrentWieldedLocation == ACEEquipMask::Held && Find(W, Wand)->WielderId == Player);
	TestFalse(TEXT("an item on the ground: refused"), SB::BindItem(4, Ground, TEXT("test")));
	TestEqual(TEXT("its line"), F.Notices.Num() ? F.Notices.Last() : FString(), FString(TEXT("Drag an item from your own inventory.")));
	TestTrue(TEXT("the slot stays empty"), SB::Book().Shown(4).IsEmpty());
	PersonalUIScale::SetTestStep(0);
	SB::SetWorldForTests({});
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// Fix round B (2026-12-03)

// A use on a target: while a use is pending, a slot that holds an item, used by a click or its key, is that use's target and is not
// used itself (a healing kit too; asked before the readiness rules); a slot of another kind is as before; with none pending, as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsUseTargetTest, "ACE.Personal.UI.ShortcutBars.UseTarget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsUseTargetTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsUseTarget"));
	bool bPending = false;
	F.Use.UseTarget = [&F, &bPending](int32 Guid)
	{
		if (!bPending)
		{
			return false;
		}
		F.Calls.Add(FString::Printf(TEXT("target %08X"), uint32(Guid)));
		bPending = false;
		return true;
	};
	SB::FWorld W = MagicWorld();
	SB::SetWorldForTests(W);
	constexpr int32 Stone = 0x80000010, Kit = 0x80000020;
	SB::BindItem(PlaceOf(0, 0), Stone, TEXT("test"));
	SB::BindItem(PlaceOf(0, 1), Kit, TEXT("test"));
	SB::Bind(PlaceOf(0, 2), FSlot::MakeSelf(), TEXT("test"));
	F.Calls.Reset();
	TestTrue(TEXT("no use pending: the slot's use"), SB::Use(PlaceOf(0, 0), TEXT("click")));
	TestEqual(TEXT("no use pending: the item is used as before"), F.Calls, TArray<FString>({TEXT("item 80000010")}));
	F.Calls.Reset();
	bPending = true;
	TestTrue(TEXT("pending, a click on an item slot"), SB::Use(PlaceOf(0, 0), TEXT("click")));
	TestEqual(TEXT("pending: the slot's item is the target and is not used"), F.Calls, TArray<FString>({TEXT("target 80000010")}));
	F.Calls.Reset();
	bPending = true;
	TestTrue(TEXT("pending, the slot's key"), SB::Use(PlaceOf(0, 0), TEXT("key")));
	TestEqual(TEXT("pending, by its key: the target too"), F.Calls, TArray<FString>({TEXT("target 80000010")}));
	F.Calls.Reset();
	bPending = true;
	SB::Use(PlaceOf(0, 1), TEXT("click"));
	TestEqual(TEXT("pending, a healing kit's slot: the kit is the target, not used"), F.Calls, TArray<FString>({TEXT("target 80000020")}));
	F.Calls.Reset();
	bPending = true;
	SB::Use(PlaceOf(0, 2), TEXT("click"));
	TestTrue(TEXT("pending, a slot of another kind (Target Self): as before, the check not asked"), F.Calls == TArray<FString>({TEXT("self")}) && bPending);
	// Asked before the readiness rules: a busy client does not turn the click into a notice.
	W.bBusy = true;
	SB::SetWorldForTests(W);
	F.Calls.Reset();
	F.Notices.Reset();
	TestTrue(TEXT("pending, the client busy"), SB::Use(PlaceOf(0, 0), TEXT("click")));
	TestTrue(TEXT("pending, busy: still the target, no notice"), F.Calls == TArray<FString>({TEXT("target 80000010")}) && F.Notices.Num() == 0);
	// A slot whose item is no longer carried is no target: its notice as before, the use stays pending.
	W.bBusy = false;
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.ObjectDescriptionFlags == 0x10000; });
	SB::SetWorldForTests(W);
	F.Calls.Reset();
	bPending = true;
	TestFalse(TEXT("pending, a slot whose item is not carried: not used"), SB::Use(PlaceOf(0, 1), TEXT("click")));
	TestTrue(TEXT("no target, the use stays pending"), F.Calls.Num() == 0 && bPending);
	SB::SetWorldForTests({});
	return true;
}

// The swap between missile weapons in a combat mode: the requests as sent, in order, and none twice (the swap's fix, 2026-12-04).
// Between launchers from a confirmed combat mode, the same kind included: peace, the launcher, the ammunition of the slot above only
// when it is of another class than the worn one or none is worn, missile mode once, each only after the one before was confirmed.
// No fitting ammunition worn or above: peace and the launcher, then the notice. From a wand or a sword to a launcher and from a
// launcher to a sword or a wand: the same through peace mode, the weapon by his item use and its own mode at the end. A press in
// peace mode, with no confirmed mode, with nothing held and between sword and wand: the slot's use as before; the ammunition step
// after it never changes worn ammunition outside peace mode and never for the worn class. While the sequence runs a weapon slot's press is kept (the last one only) and run after it, or dropped when it is for
// the launcher coming in; another slot is used as always and ends nothing. A wait that runs out and a refused wield end the sequence.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMissileSwapTest, "ACE.Personal.UI.ShortcutBars.MissileSwap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMissileSwapTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace AU = PersonalUIShortcutAuto;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMissileSwap"));
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	constexpr int32 Bow = 0x80000300, Arrows = 0x80000301, Quarrels = 0x80000302, Crossbow = 0x80000303, Shortbow = 0x80000304, Wand = 0x80000305, Atlatl = 0x80000306,
		Darts = 0x80000307, Yumi = 0x80000308, FireArrows = 0x80000309, MoreArrows = 0x8000030A, Sword = 0x8000030B, Stone = 0x80000010;
	const int32 Peace = int32(ACECombatMode::NonCombat), Missile = int32(ACECombatMode::Missile), Magic = int32(ACECombatMode::Magic), Melee = int32(ACECombatMode::Melee);
	const int64 AsLauncher = ACEEquipMask::MissileWeapon, AsAmmo = ACEEquipMask::MissileAmmo;
	const FString AskPeace = FString::Printf(TEXT("mode %d"), Peace), AskMissile = FString::Printf(TEXT("mode %d"), Missile);
	const FString AskMagic = FString::Printf(TEXT("mode %d"), Magic), AskMelee = FString::Printf(TEXT("mode %d"), Melee);
	auto WieldCall = [](int32 Guid, int64 Location) { return FString::Printf(TEXT("wield %08X %X"), uint32(Guid), uint32(Location)); };
	auto ItemCall = [](int32 Guid) { return FString::Printf(TEXT("item %08X"), uint32(Guid)); };
	SB::FWorld W;
	// No stow of worn ammunition in a combat mode in any case: the own code stows nothing itself; an ammunition wield while ammunition
	// is worn makes the session stow the worn one, so each such wield outside peace mode is counted (on the world as the test holds it).
	int32 AmmoChangedInCombat = 0;
	RecordCalls(F);
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	F.Use.Wield = [&F, &W, &AmmoChangedInCombat](int32 Guid, int64 Location)
	{
		if (Location == ACEEquipMask::MissileAmmo && AU::WornAmmo(W) && !AU::InPeace(W))
		{
			++AmmoChangedInCombat;
		}
		F.Calls.Add(FString::Printf(TEXT("wield %08X %X"), uint32(Guid), uint32(Location)));
	};
	auto Wear = [&W](int32 Guid, int64 Location)
	{
		FACEWorldObject* O = Find(W, Guid);
		O->WielderId = Location ? Player : 0;
		O->CurrentWieldedLocation = Location;
	};
	// The world at each case's start: in the mode given, with the weapon and ammunition given worn (0: none).
	auto Start = [&](int32 Mode, int32 WornWeapon, int32 WornAmmo)
	{
		AU::Reset();
		W = MagicWorld();
		W.ConfirmedMode = Mode;
		W.Mode = Mode;
		W.ServerMode = Mode;
		auto Add = [&W](int32 Guid, const TCHAR* Name, int32 Class, int64 Valid, int32 Ammo, int32 Type = ACEItemType::MissileWeapon)
		{
			FACEWorldObject O = Item(Guid, Name, Class, Valid == ACEEquipMask::MissileAmmo ? 100 : 1, Type);
			O.ValidLocations = Valid;
			O.AmmoType = Ammo;
			W.Inventory.Add(O);
		};
		Add(Bow, TEXT("Longbow"), 363, ACEEquipMask::MissileWeapon, 1);
		Add(Shortbow, TEXT("Shortbow"), 364, ACEEquipMask::MissileWeapon, 1);
		Add(Yumi, TEXT("Yumi"), 365, ACEEquipMask::MissileWeapon, 1);
		Add(Crossbow, TEXT("Light Crossbow"), 311, ACEEquipMask::MissileWeapon, 2);
		Add(Atlatl, TEXT("Atlatl"), 12463, ACEEquipMask::MissileWeapon, 4);
		Add(Arrows, TEXT("Arrow"), 300, ACEEquipMask::MissileAmmo, 1);
		Add(MoreArrows, TEXT("Arrow"), 300, ACEEquipMask::MissileAmmo, 1);
		Add(FireArrows, TEXT("Fire Arrow"), 1437, ACEEquipMask::MissileAmmo, 1);
		Add(Quarrels, TEXT("Quarrel"), 305, ACEEquipMask::MissileAmmo, 2);
		Add(Darts, TEXT("Atlatl Dart"), 12464, ACEEquipMask::MissileAmmo, 4);
		Add(Wand, TEXT("Wand"), 2366, ACEEquipMask::Held, 0, ACEItemType::Caster);
		Add(Sword, TEXT("Long Sword"), 351, ACEEquipMask::MeleeWeapon, 0, ACEItemType::MeleeWeapon);
		if (WornWeapon)
		{
			Wear(WornWeapon, WornWeapon == Wand ? ACEEquipMask::Held : WornWeapon == Sword ? ACEEquipMask::MeleeWeapon : ACEEquipMask::MissileWeapon);
		}
		if (WornAmmo)
		{
			Wear(WornAmmo, ACEEquipMask::MissileAmmo);
		}
		SB::SetMacroClockForTests(100.0);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		F.Notices.Reset();
	};
	auto Pass = [&W]
	{
		SB::SetWorldForTests(W);
		SB::RunPassForTests();
	};
	// A slot's key on the world as it is now.
	auto Press = [&W](int32 Column)
	{
		SB::SetWorldForTests(W);
		return SB::Use(PlaceOf(0, Column), TEXT("key"));
	};
	// The session's swap as the server confirms it: the old weapon (and ammunition, 0: it stays) off, the new weapon worn, nothing pending.
	auto Swapped = [&](int32 OldWeapon, int32 OldAmmo, int32 NewWeapon)
	{
		W.bSwapPending = W.bBusy = false;
		Wear(OldWeapon, 0);
		if (OldAmmo)
		{
			Wear(OldAmmo, 0);
		}
		Wear(NewWeapon, NewWeapon == Wand ? ACEEquipMask::Held : NewWeapon == Sword ? ACEEquipMask::MeleeWeapon : ACEEquipMask::MissileWeapon);
	};
	// Columns of row 1: 1 Longbow, 2 crossbow, 3 Shortbow, 4 the crossbow again, 5 atlatl, 6 a mana stone, 7 Yumi, 8 wand, 9 sword.
	// Row 2 above them: Arrows, Quarrels, Arrows, nothing, Darts, nothing, Fire Arrows.
	constexpr int32 ColBow = 0, ColCrossbow = 1, ColShortbow = 2, ColBareCrossbow = 3, ColAtlatl = 4, ColStone = 5, ColYumi = 6, ColWand = 7, ColSword = 8;
	Start(Missile, Bow, Arrows);
	SB::SetRows(2);
	SB::BindItem(PlaceOf(0, ColBow), Bow, TEXT("test"));
	SB::BindItem(PlaceOf(1, ColBow), Arrows, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColCrossbow), Crossbow, TEXT("test"));
	SB::BindItem(PlaceOf(1, ColCrossbow), Quarrels, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColShortbow), Shortbow, TEXT("test"));
	SB::BindItem(PlaceOf(1, ColShortbow), Arrows, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColBareCrossbow), Crossbow, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColAtlatl), Atlatl, TEXT("test"));
	SB::BindItem(PlaceOf(1, ColAtlatl), Darts, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColStone), Stone, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColYumi), Yumi, TEXT("test"));
	SB::BindItem(PlaceOf(1, ColYumi), FireArrows, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColWand), Wand, TEXT("test"));
	SB::BindItem(PlaceOf(0, ColSword), Sword, TEXT("test"));
	SB::SetWorldForTests(W);

	// The rule.
	TestTrue(TEXT("a crossbow while a bow is held, in missile mode: peace first"), AU::NeedsPeaceFirst(*Find(W, Crossbow), W));
	TestTrue(TEXT("an atlatl while a bow is held: peace first too"), AU::NeedsPeaceFirst(*Find(W, Atlatl), W));
	TestTrue(TEXT("another bow while a bow is held (the same kind): peace first too"), AU::NeedsPeaceFirst(*Find(W, Shortbow), W));
	TestFalse(TEXT("a launcher already wielded: not"), AU::NeedsPeaceFirst(*Find(W, Bow), W));
	TestTrue(TEXT("a wand while a bow is held: peace first"), AU::NeedsPeaceFirst(*Find(W, Wand), W));
	TestTrue(TEXT("a sword while a bow is held: peace first"), AU::NeedsPeaceFirst(*Find(W, Sword), W));
	TestFalse(TEXT("a mana stone: not"), AU::NeedsPeaceFirst(*Find(W, Stone), W));
	TestTrue(TEXT("the modes: missile for a launcher, magic for a wand, melee for a sword, none for ammunition or a mana stone"),
		AU::SwapModeOf(*Find(W, Bow)) == Missile && AU::SwapModeOf(*Find(W, Wand)) == Magic && AU::SwapModeOf(*Find(W, Sword)) == Melee
		&& AU::SwapModeOf(*Find(W, Arrows)) == 0 && AU::SwapModeOf(*Find(W, Stone)) == 0);
	TestTrue(TEXT("the classes: two stacks of arrows are one, Fire Arrows are another, quarrels another"), AU::SameClass(*Find(W, Arrows), *Find(W, MoreArrows))
		&& !AU::SameClass(*Find(W, Arrows), *Find(W, FireArrows)) && !AU::SameClass(*Find(W, Arrows), *Find(W, Quarrels)));
	TestTrue(TEXT("the weapons: launchers, the wand and the sword; not ammunition or a mana stone"), AU::IsWeapon(*Find(W, Bow)) && AU::IsWeapon(*Find(W, Wand))
		&& AU::IsWeapon(*Find(W, Sword)) && !AU::IsWeapon(*Find(W, Arrows)) && !AU::IsWeapon(*Find(W, Stone)));
	TestFalse(TEXT("missile mode is not peace mode"), AU::InPeace(W));

	// 1. Bow to bow, the worn ammunition of the class above: peace, the launcher, missile mode. No ammunition wield.
	TestTrue(TEXT("bow to bow: the slot's use"), Press(ColShortbow));
	TestEqual(TEXT("bow to bow: peace mode asked first, nothing else"), F.Calls, TArray<FString>({AskPeace}));
	TestTrue(TEXT("the sequence waits for peace mode"), AU::SwapStep() == AU::ESwapStep::Peace && AU::PendingAmmo() == 0);
	Pass();
	TestEqual(TEXT("still missile mode: nothing more"), F.Calls.Num(), 1);
	W.ConfirmedMode = 0;
	Pass();
	TestEqual(TEXT("the mode change pending: nothing more"), F.Calls.Num(), 1);
	W.ConfirmedMode = Peace;
	Pass();
	TestEqual(TEXT("peace confirmed: the launcher wielded"), F.Calls, TArray<FString>({AskPeace, WieldCall(Shortbow, AsLauncher)}));
	W.bSwapPending = W.bBusy = true;
	Pass();
	TestEqual(TEXT("the launcher's swap pending: nothing more"), F.Calls.Num(), 2);
	Swapped(Bow, 0, Shortbow);
	Pass();
	const TArray<FString> BowToBow({AskPeace, WieldCall(Shortbow, AsLauncher), AskMissile});
	TestEqual(TEXT("bow to bow, the same class worn: peace, the launcher, missile mode; no ammunition wield"), F.Calls, BowToBow);
	TestTrue(TEXT("the sequence waits for the server's answer"), AU::SwapStep() == AU::ESwapStep::Mode);
	W.ConfirmedMode = 0;
	Pass();
	TestTrue(TEXT("no answer yet: it still waits, nothing more sent"), AU::SwapStep() == AU::ESwapStep::Mode && F.Calls == BowToBow);
	W.ConfirmedMode = Missile;
	Pass();
	TestTrue(TEXT("missile mode confirmed: the sequence is over"), AU::SwapStep() == AU::ESwapStep::None);
	Pass();
	Pass();
	TestEqual(TEXT("afterwards nothing more is sent: missile mode was asked once, nothing twice"), F.Calls, BowToBow);
	// Another stack of the class above is worn: the same, nothing is changed for it.
	Start(Missile, Bow, MoreArrows);
	Press(ColShortbow);
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, 0, Shortbow);
	Pass();
	TestEqual(TEXT("another stack of the class above worn: peace, the launcher, missile mode; no ammunition wield"), F.Calls, BowToBow);
	// No row above the launcher, fitting ammunition worn: the same.
	Start(Missile, Bow, Arrows);
	SB::SetRows(1);
	Press(ColShortbow);
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, 0, Shortbow);
	Pass();
	TestEqual(TEXT("nothing above, fitting ammunition worn: peace, the launcher, missile mode"), F.Calls, BowToBow);
	TestEqual(TEXT("and no notice"), F.Notices.Num(), 0);
	SB::SetRows(2);

	// 2. Bow to bow, another class above (Fire Arrows above the Yumi, Arrows worn): peace, the launcher, the ammunition, missile mode.
	Start(Missile, Bow, Arrows);
	TestTrue(TEXT("another class above: the slot's use"), Press(ColYumi));
	TestEqual(TEXT("another class above: peace mode asked first"), F.Calls, TArray<FString>({AskPeace}));
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, 0, Yumi);
	Pass();
	TestEqual(TEXT("the launcher worn: the ammunition of the slot above wielded, in peace mode"), F.Calls,
		TArray<FString>({AskPeace, WieldCall(Yumi, AsLauncher), WieldCall(FireArrows, AsAmmo)}));
	W.bSwapPending = W.bBusy = true;
	Pass();
	TestEqual(TEXT("the ammunition's wield pending: nothing more"), F.Calls.Num(), 3);
	W.bSwapPending = W.bBusy = false;
	Wear(Arrows, 0);
	Wear(FireArrows, AsAmmo);
	Pass();
	TestEqual(TEXT("another class above: peace, the launcher, the ammunition, missile mode"), F.Calls,
		TArray<FString>({AskPeace, WieldCall(Yumi, AsLauncher), WieldCall(FireArrows, AsAmmo), AskMissile}));
	W.ConfirmedMode = Missile;
	Pass();
	Pass();
	TestTrue(TEXT("the sequence is over, nothing sent twice"), AU::SwapStep() == AU::ESwapStep::None && F.Calls.Num() == 4);

	// 3. Bow to crossbow (the session stows the arrows with the bow): peace, the launcher, the ammunition, missile mode.
	Start(Missile, Bow, Arrows);
	TestTrue(TEXT("bow to crossbow: the slot's use"), Press(ColCrossbow));
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, Arrows, Crossbow);
	Pass();
	W.bSwapPending = W.bBusy = false;
	Wear(Quarrels, AsAmmo);
	Pass();
	const TArray<FString> BowToCrossbow({AskPeace, WieldCall(Crossbow, AsLauncher), WieldCall(Quarrels, AsAmmo), AskMissile});
	TestEqual(TEXT("bow to crossbow: peace, the launcher, the ammunition, missile mode"), F.Calls, BowToCrossbow);
	W.ConfirmedMode = Missile;
	Pass();
	Pass();
	TestTrue(TEXT("the sequence is over, nothing sent twice"), AU::SwapStep() == AU::ESwapStep::None && F.Calls == BowToCrossbow);
	// An atlatl while a crossbow is held: the sequence too (its first request).
	Start(Missile, Crossbow, Quarrels);
	Press(ColAtlatl);
	TestEqual(TEXT("an atlatl while a crossbow is held: peace first"), F.Calls, TArray<FString>({AskPeace}));

	// 4. No fitting ammunition worn or above: peace and the launcher, then the notice; peace mode kept.
	Start(Missile, Bow, Arrows);
	TestTrue(TEXT("no ammunition: the slot's use"), Press(ColBareCrossbow));
	W.ConfirmedMode = Peace;
	Pass();
	TestEqual(TEXT("no ammunition: peace, then the launcher"), F.Calls, TArray<FString>({AskPeace, WieldCall(Crossbow, AsLauncher)}));
	TestEqual(TEXT("no notice before the launcher is worn"), F.Notices.Num(), 0);
	Swapped(Bow, Arrows, Crossbow);
	Pass();
	Pass();
	TestEqual(TEXT("no ammunition: nothing more is sent (no missile mode)"), F.Calls.Num(), 2);
	TestEqual(TEXT("and the notice"), F.Notices, TArray<FString>({TEXT("You are out of ammunition!")}));
	TestTrue(TEXT("the sequence is over"), AU::SwapStep() == AU::ESwapStep::None);

	// 5. A press in peace mode: the slot's use as before, no mode asked. The ammunition step after the swap: nothing for the worn
	// class, the ammunition above for another class (peace mode: the change is allowed).
	Start(Peace, Bow, Arrows);
	TestTrue(TEXT("peace mode is peace mode"), AU::InPeace(W));
	TestTrue(TEXT("in peace mode, bow to bow: the slot's use"), Press(ColShortbow));
	TestTrue(TEXT("in peace mode: the launcher's use at once, no sequence"), F.Calls == TArray<FString>({ItemCall(Shortbow)}) && AU::SwapStep() == AU::ESwapStep::None);
	Swapped(Bow, 0, Shortbow);
	Pass();
	Pass();
	TestEqual(TEXT("in peace mode, the worn class above: nothing more is sent"), F.Calls, TArray<FString>({ItemCall(Shortbow)}));
	Start(Peace, Bow, Arrows);
	Press(ColYumi);
	TestTrue(TEXT("in peace mode, another class above: the use, the Fire Arrows wait"), F.Calls == TArray<FString>({ItemCall(Yumi)}) && AU::PendingAmmo() == FireArrows);
	Swapped(Bow, 0, Yumi);
	Pass();
	Pass();
	TestEqual(TEXT("in peace mode, another class above: the ammunition after the swap, no mode asked"), F.Calls,
		TArray<FString>({ItemCall(Yumi), WieldCall(FireArrows, AsAmmo)}));
	Start(Peace, Bow, Arrows);
	Press(ColCrossbow);
	TestTrue(TEXT("in peace mode, bow to crossbow: the use, the quarrels wait"), F.Calls == TArray<FString>({ItemCall(Crossbow)}) && AU::PendingAmmo() == Quarrels);
	Swapped(Bow, Arrows, Crossbow);
	Pass();
	Pass();
	TestEqual(TEXT("in peace mode, bow to crossbow: the ammunition after the swap, no mode asked"), F.Calls,
		TArray<FString>({ItemCall(Crossbow), WieldCall(Quarrels, AsAmmo)}));
	// No confirmed mode at the press, a change pending: the slot's use as before; the worn arrows are not changed outside peace mode.
	Start(0, Bow, Arrows);
	W.Mode = Missile;
	W.ServerMode = Peace;
	TestFalse(TEXT("a mode change pending is not peace mode"), AU::InPeace(W));
	TestFalse(TEXT("no confirmed mode: not the sequence's"), AU::NeedsPeaceFirst(*Find(W, Yumi), W));
	TestTrue(TEXT("no confirmed mode: the slot's use"), Press(ColYumi));
	TestTrue(TEXT("no confirmed mode: the launcher's use at once, no mode asked, no sequence"), F.Calls == TArray<FString>({ItemCall(Yumi)}) && AU::SwapStep() == AU::ESwapStep::None);
	Swapped(Bow, 0, Yumi);
	W.ConfirmedMode = Missile;
	Pass();
	Pass();
	TestTrue(TEXT("then in missile mode with other arrows worn: no ammunition wield, nothing waits"), F.Calls == TArray<FString>({ItemCall(Yumi)}) && AU::PendingAmmo() == 0);
	// In peace mode since login (the server has sent no mode, the client's own is peace): peace mode.
	Start(0, Bow, Arrows);
	W.Mode = Peace;
	W.ServerMode = 0;
	TestTrue(TEXT("no mode sent since login and the client's own is peace: peace mode"), AU::InPeace(W));
	Press(ColYumi);
	Swapped(Bow, 0, Yumi);
	Pass();
	TestEqual(TEXT("in peace mode since login: the use, then the ammunition after the swap"), F.Calls, TArray<FString>({ItemCall(Yumi), WieldCall(FireArrows, AsAmmo)}));

	// 6. A launcher from a wand, in magic mode (the rule by the fix's measurement): peace, the launcher by his item use (it stows the
	// wand), the ammunition above when none or another class is worn, missile mode.
	Start(Magic, Wand, 0);
	TestTrue(TEXT("from a wand: the sequence's"), AU::NeedsPeaceFirst(*Find(W, Bow), W));
	TestTrue(TEXT("from a wand: the slot's use"), Press(ColBow));
	TestTrue(TEXT("from a wand: peace mode asked first, nothing waits outside the sequence"), F.Calls == TArray<FString>({AskPeace}) && AU::PendingAmmo() == 0);
	W.ConfirmedMode = Peace;
	Pass();
	TestEqual(TEXT("from a wand: peace confirmed, the launcher by his item use"), F.Calls, TArray<FString>({AskPeace, ItemCall(Bow)}));
	Swapped(Wand, 0, Bow);
	Pass();
	TestEqual(TEXT("from a wand, no ammunition worn: the arrows above wielded, in peace mode"), F.Calls, TArray<FString>({AskPeace, ItemCall(Bow), WieldCall(Arrows, AsAmmo)}));
	Wear(Arrows, AsAmmo);
	Pass();
	TestEqual(TEXT("from a wand: peace, the launcher, the ammunition, missile mode"), F.Calls, TArray<FString>({AskPeace, ItemCall(Bow), WieldCall(Arrows, AsAmmo), AskMissile}));
	Start(Magic, Wand, Arrows);
	Press(ColYumi);
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Wand, 0, Yumi);
	Pass();
	Wear(Arrows, 0);
	Wear(FireArrows, AsAmmo);
	Pass();
	TestEqual(TEXT("from a wand, other arrows worn: peace, the launcher, the ammunition above, missile mode"), F.Calls,
		TArray<FString>({AskPeace, ItemCall(Yumi), WieldCall(FireArrows, AsAmmo), AskMissile}));
	Start(Magic, Wand, Arrows);
	Press(ColShortbow);
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Wand, 0, Shortbow);
	Pass();
	TestEqual(TEXT("from a wand, the class above worn: peace, the launcher, missile mode"), F.Calls, TArray<FString>({AskPeace, ItemCall(Shortbow), AskMissile}));
	// From a sword, in melee mode: the same.
	Start(Melee, Sword, Arrows);
	TestTrue(TEXT("from a sword: the slot's use"), Press(ColBow));
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Sword, 0, Bow);
	Pass();
	TestEqual(TEXT("from a sword, the class above worn: peace, the launcher, missile mode"), F.Calls, TArray<FString>({AskPeace, ItemCall(Bow), AskMissile}));
	W.ConfirmedMode = Missile;
	Pass();
	Pass();
	TestTrue(TEXT("the sequence is over, nothing sent twice"), AU::SwapStep() == AU::ESwapStep::None && F.Calls.Num() == 3);
	// Fix round B's wield at the launcher's place stays where ammunition of another kind is worn.
	Start(Magic, Wand, Quarrels);
	TestTrue(TEXT("from a wand, another kind worn: the sequence's"), AU::NeedsPeaceFirst(*Find(W, Bow), W));
	Press(ColBow);
	W.ConfirmedMode = Peace;
	Pass();
	TestEqual(TEXT("from a wand, another kind worn: peace, then the launcher wielded at its place"), F.Calls, TArray<FString>({AskPeace, WieldCall(Bow, AsLauncher)}));
	// From a launcher to another weapon: peace, the weapon by his item use (it stows the launcher), the weapon's mode. No ammunition step.
	Start(Missile, Bow, Arrows);
	TestTrue(TEXT("bow to sword: the slot's use"), Press(ColSword));
	TestEqual(TEXT("bow to sword: peace mode asked first"), F.Calls, TArray<FString>({AskPeace}));
	W.ConfirmedMode = Peace;
	Pass();
	TestEqual(TEXT("bow to sword: peace confirmed, the sword by his item use"), F.Calls, TArray<FString>({AskPeace, ItemCall(Sword)}));
	W.bSwapPending = W.bBusy = true;
	Pass();
	TestEqual(TEXT("the sword's swap pending: nothing more"), F.Calls.Num(), 2);
	Swapped(Bow, 0, Sword);
	Pass();
	TestEqual(TEXT("bow to sword: peace, the sword, melee mode; the worn arrows stay"), F.Calls, TArray<FString>({AskPeace, ItemCall(Sword), AskMelee}));
	TestTrue(TEXT("the sequence waits for the server's answer"), AU::SwapStep() == AU::ESwapStep::Mode);
	W.ConfirmedMode = Melee;
	Pass();
	Pass();
	TestTrue(TEXT("melee mode confirmed: the sequence is over, nothing sent twice"), AU::SwapStep() == AU::ESwapStep::None && F.Calls.Num() == 3);
	Start(Missile, Bow, Arrows);
	Press(ColWand);
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, 0, Wand);
	Pass();
	TestEqual(TEXT("bow to wand: peace, the wand, magic mode"), F.Calls, TArray<FString>({AskPeace, ItemCall(Wand), AskMagic}));
	// The sword not worn after its swap (refused): the sequence stops, no mode asked.
	Start(Missile, Bow, Arrows);
	Press(ColSword);
	W.ConfirmedMode = Peace;
	Pass();
	Pass();
	TestTrue(TEXT("the sword not worn after its swap: the sequence stops, no mode asked"), AU::SwapStep() == AU::ESwapStep::None && F.Calls == TArray<FString>({AskPeace, ItemCall(Sword)}));
	// Unchanged: between two weapons that are no launchers; a launcher with nothing held; a press in peace mode.
	Start(Melee, Sword, 0);
	TestFalse(TEXT("sword to wand: not the sequence's"), AU::NeedsPeaceFirst(*Find(W, Wand), W));
	Press(ColWand);
	TestTrue(TEXT("sword to wand: the slot's use as before"), F.Calls == TArray<FString>({ItemCall(Wand)}) && AU::SwapStep() == AU::ESwapStep::None);
	Start(Melee, 0, 0);
	TestFalse(TEXT("nothing held, no ammunition worn: not the sequence's"), AU::NeedsPeaceFirst(*Find(W, Bow), W));
	Press(ColBow);
	TestTrue(TEXT("nothing held: the launcher's use at once; the arrows wait"), F.Calls == TArray<FString>({ItemCall(Bow)}) && AU::PendingAmmo() == Arrows);
	Swapped(Bow, 0, Bow);
	W.ConfirmedMode = Missile;
	Pass();
	Pass();
	TestEqual(TEXT("nothing held, no ammunition worn: the arrows after the swap, as before"), F.Calls, TArray<FString>({ItemCall(Bow), WieldCall(Arrows, AsAmmo)}));
	Start(Melee, 0, Arrows);
	Press(ColYumi);
	Swapped(Yumi, 0, Yumi);
	W.ConfirmedMode = Missile;
	Pass();
	Pass();
	TestEqual(TEXT("nothing held, other arrows worn, a combat mode: the use only, the worn arrows stay"), F.Calls, TArray<FString>({ItemCall(Yumi)}));
	Start(Peace, Bow, Arrows);
	Press(ColSword);
	TestTrue(TEXT("in peace mode, bow to sword: the slot's use as before"), F.Calls == TArray<FString>({ItemCall(Sword)}) && AU::SwapStep() == AU::ESwapStep::None);

	// 7. The kept press. While the sequence runs a weapon slot's press sends nothing and ends nothing; the last one is run after it.
	Start(Missile, Bow, Arrows);
	Press(ColShortbow);
	TestTrue(TEXT("a press on another weapon slot while the sequence waits for peace is taken"), Press(ColCrossbow));
	TestTrue(TEXT("it sends nothing, the sequence goes on, the press is kept"), F.Calls == TArray<FString>({AskPeace}) && AU::SwapStep() == AU::ESwapStep::Peace
		&& AU::KeptPress() == Crossbow);
	TestTrue(TEXT("a press on a third weapon slot is taken"), Press(ColYumi));
	TestTrue(TEXT("the last press only is kept"), F.Calls.Num() == 1 && AU::KeptPress() == Yumi);
	TestTrue(TEXT("a slot that is not a weapon is used as always"), Press(ColStone));
	TestTrue(TEXT("its use goes out; the sequence goes on, the kept press stays"), F.Calls == TArray<FString>({AskPeace, ItemCall(Stone)})
		&& AU::SwapStep() == AU::ESwapStep::Peace && AU::KeptPress() == Yumi);
	W.ConfirmedMode = Peace;
	Pass();
	TestTrue(TEXT("peace confirmed: the launcher wielded, the kept press not run yet"), F.Calls == TArray<FString>({AskPeace, ItemCall(Stone), WieldCall(Shortbow, AsLauncher)})
		&& AU::KeptPress() == Yumi);
	W.bSwapPending = W.bBusy = true;
	TestTrue(TEXT("a weapon slot's press while the sequence's swap is pending is kept, not refused"), Press(ColSword));
	TestTrue(TEXT("it sends nothing"), F.Calls.Num() == 3 && AU::KeptPress() == Sword);
	TestFalse(TEXT("a slot that is not a weapon is refused then, as always (the client is busy)"), Press(ColStone));
	TestEqual(TEXT("and sends nothing"), F.Calls.Num(), 3);
	Swapped(Bow, 0, Shortbow);
	Pass();
	TestTrue(TEXT("the launcher worn: missile mode asked; the kept press waits for the answer"), F.Calls.Num() == 4 && F.Calls.Last() == AskMissile
		&& AU::SwapStep() == AU::ESwapStep::Mode && AU::KeptPress() == Sword);
	W.ConfirmedMode = 0;
	TestTrue(TEXT("a press while the missile request has no answer yet is taken"), Press(ColCrossbow));
	TestTrue(TEXT("it does not take the old path: nothing sent, kept"), F.Calls.Num() == 4 && AU::KeptPress() == Crossbow);
	Pass();
	TestTrue(TEXT("no answer yet: nothing sent, still kept"), F.Calls.Num() == 4 && AU::KeptPress() == Crossbow);
	W.ConfirmedMode = Missile;
	Pass();
	TestEqual(TEXT("the answer: the sequence has ended and the kept press is run: a new sequence, peace first"), F.Calls,
		TArray<FString>({AskPeace, ItemCall(Stone), WieldCall(Shortbow, AsLauncher), AskMissile, AskPeace}));
	TestTrue(TEXT("the new sequence is the kept press's; nothing is kept any more"), AU::SwapStep() == AU::ESwapStep::Peace && AU::KeptPress() == 0);
	W.ConfirmedMode = Peace;
	Pass();
	TestEqual(TEXT("and it goes on: the crossbow wielded"), F.Calls.Last(), WieldCall(Crossbow, AsLauncher));
	// A kept press for a weapon that is no launcher: its slot's use after the sequence, as that slot is used from a launcher (a new
	// sequence, peace first); and a kept press for a slot that then does nothing new is run once.
	Start(Missile, Bow, Arrows);
	Press(ColShortbow);
	TestTrue(TEXT("the wand's slot pressed while the sequence runs is taken"), Press(ColWand));
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, 0, Shortbow);
	Pass();
	W.ConfirmedMode = Missile;
	Pass();
	TestEqual(TEXT("the kept wand press: run after the sequence, peace first"), F.Calls, TArray<FString>({AskPeace, WieldCall(Shortbow, AsLauncher), AskMissile, AskPeace}));
	TestTrue(TEXT("the new sequence is the wand's, nothing kept"), AU::SwapStep() == AU::ESwapStep::Peace && AU::KeptPress() == 0);
	Pass();
	TestEqual(TEXT("the kept press is run once"), F.Calls.Num(), 4);
	// A sequence that stops (peace mode not confirmed in time) has ended too: the kept press is run.
	Start(Missile, Bow, Arrows);
	Press(ColShortbow);
	Press(ColCrossbow);
	SB::SetMacroClockForTests(100.0 + AU::SwapPeaceWaitSeconds + 1.0);
	Pass();
	TestTrue(TEXT("the sequence stopped: the kept press is run (a new sequence for the crossbow)"), F.Calls == TArray<FString>({AskPeace, AskPeace})
		&& AU::SwapStep() == AU::ESwapStep::Peace && AU::KeptPress() == 0);

	// 8. The dropped press: the slot of the launcher the sequence is bringing in.
	Start(Missile, Bow, Arrows);
	Press(ColShortbow);
	TestTrue(TEXT("a second press on the launcher's slot is taken"), Press(ColShortbow));
	TestTrue(TEXT("it sends nothing and nothing is kept"), F.Calls.Num() == 1 && AU::KeptPress() == 0 && AU::SwapStep() == AU::ESwapStep::Peace);
	Press(ColCrossbow);
	TestEqual(TEXT("another weapon slot's press is kept"), AU::KeptPress(), Crossbow);
	TestTrue(TEXT("then the launcher's slot again is taken"), Press(ColShortbow));
	TestEqual(TEXT("the kept press is dropped with it: the last press says which weapon is wanted"), AU::KeptPress(), 0);
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, 0, Shortbow);
	Pass();
	W.ConfirmedMode = 0;
	TestTrue(TEXT("the launcher's slot while the missile request has no answer yet is taken"), Press(ColShortbow));
	TestEqual(TEXT("it sends nothing (the worn launcher is not put away)"), F.Calls, BowToBow);
	W.ConfirmedMode = Missile;
	Pass();
	Pass();
	TestTrue(TEXT("the sequence is over; nothing was run for the dropped presses"), AU::SwapStep() == AU::ESwapStep::None && F.Calls == BowToBow);

	// The waits' limits: a wait that runs out stops the sequence where it is.
	Start(Missile, Bow, Arrows);
	Press(ColCrossbow);
	SB::SetMacroClockForTests(100.0 + AU::SwapPeaceWaitSeconds + 1.0);
	Pass();
	TestTrue(TEXT("peace mode not confirmed in time: the sequence stops, nothing more sent"), AU::SwapStep() == AU::ESwapStep::None && F.Calls == TArray<FString>({AskPeace}));
	W.ConfirmedMode = Peace;
	Pass();
	TestEqual(TEXT("a late confirmation sends nothing"), F.Calls.Num(), 1);
	Start(Missile, Bow, Arrows);
	Press(ColCrossbow);
	W.ConfirmedMode = Peace;
	Pass();
	W.bSwapPending = W.bBusy = true;
	SB::SetMacroClockForTests(100.0 + AU::SwapWieldWaitSeconds + 1.0);
	Pass();
	TestTrue(TEXT("the launcher's wield not ended in time: the sequence stops"), AU::SwapStep() == AU::ESwapStep::None && F.Calls.Num() == 2);
	// A refused wield (no swap pending, the launcher not worn): stops.
	Start(Missile, Bow, Arrows);
	Press(ColCrossbow);
	W.ConfirmedMode = Peace;
	Pass();
	Pass();
	TestTrue(TEXT("the launcher not worn after its swap: the sequence stops, no ammunition, no mode"), AU::SwapStep() == AU::ESwapStep::None && F.Calls.Num() == 2);
	// The missile request without an answer: the sequence ends after its limit, nothing more sent.
	Start(Missile, Bow, Arrows);
	Press(ColShortbow);
	W.ConfirmedMode = Peace;
	Pass();
	Swapped(Bow, 0, Shortbow);
	Pass();
	W.ConfirmedMode = 0;
	SB::SetMacroClockForTests(100.0 + AU::SwapModeWaitSeconds - 1.0);
	Pass();
	TestTrue(TEXT("no answer, the limit not reached: it waits"), AU::SwapStep() == AU::ESwapStep::Mode);
	SB::SetMacroClockForTests(100.0 + AU::SwapModeWaitSeconds + 1.0);
	Pass();
	TestTrue(TEXT("no answer in time: the sequence is over, nothing more sent"), AU::SwapStep() == AU::ESwapStep::None && F.Calls == BowToBow);
	W.ConfirmedMode = Missile;
	Pass();
	TestEqual(TEXT("a late answer sends nothing"), F.Calls, BowToBow);

	// In no case above was ammunition wielded over worn ammunition outside peace mode.
	TestEqual(TEXT("no stow of worn ammunition in a combat mode in any case"), AmmoChangedInCombat, 0);
	AU::Reset();
	SB::SetWorldForTests({});
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// Automation build 3: Buff Sequence

// The slot kind and the macro window's button: Buff Sequence after Wand Spell, in its row and look, with Element Changer on a fourth row
// and the window 38 higher; a click puts the function into the window's slot and closes it; the slot's tooltip, its menu, its place in
// the file per character (the kind and its Autocast row), a drag and Clear Slot as any slot; not available outside magic mode.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffSlotTest, "ACE.Personal.UI.ShortcutBars.AutoBuffSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffSlotTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffSlot"));
	SB::FWorld W = MagicWorld();
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(1, 2);
	TestTrue(TEXT("bound"), SB::BindBuffs(Place, TEXT("test")) && SB::Book().Shown(Place).Kind == EKind::Buffs);
	TestEqual(TEXT("the tooltip"), SB::Book().Shown(Place).Title(), FString(TEXT("Auto Buff")));
	TestEqual(TEXT("the kind's name in the file"), FString(KindName(EKind::Buffs)), FString(TEXT("buffs")));
	// Automation build B: available with a caster held (or one of its Casting Items carried) in peace, magic, melee and missile mode; with
	// none, not available with the notice of no casting item.
	const SB::FReady NoCaster = SB::Ready(SB::Book().Shown(Place));
	TestTrue(TEXT("magic mode, no caster: not available, the notice"), !NoCaster.bReady && NoCaster.Reason == BS::NoCasterLine);
	W.HeldCaster = 0x80000500;
	SB::SetWorldForTests(W);
	TestTrue(TEXT("magic mode, a caster held: available"), SB::Ready(SB::Book().Shown(Place)).bReady);
	for (const int32 Mode : {int32(ACECombatMode::NonCombat), int32(ACECombatMode::Melee), int32(ACECombatMode::Missile)})
	{
		W.ConfirmedMode = Mode;
		SB::SetWorldForTests(W);
		TestTrue(FString::Printf(TEXT("mode %d, a caster: available (build B)"), Mode), SB::Ready(SB::Book().Shown(Place)).bReady);
	}
	W.ConfirmedMode = 0;
	SB::SetWorldForTests(W);
	TestTrue(TEXT("a mode change pending: waiting"), !SB::Ready(SB::Book().Shown(Place)).bReady && SB::Ready(SB::Book().Shown(Place)).bBusy);
	W.ConfirmedMode = int32(ACECombatMode::Magic);
	SB::SetWorldForTests(W);
	// The file: the kind per character; read again it is the same slot. Another character has none.
	SB::SetCharacterForTests(Server, Player);
	TestTrue(TEXT("read again: the slot"), SB::Book().Shown(Place).Kind == EKind::Buffs && SB::Book().Shown(Place) == FSlot::MakeBuffs());
	FBook Back;
	FString Error;
	TArray<FString> Problems;
	const TSharedRef<FJsonObject> Json = ToJson(SB::Book());
	TestTrue(TEXT("the file keeps it, version 1"), Json->GetIntegerField(TEXT("version")) == 1 && FromJson(Json, Back, Error, &Problems) && Back == SB::Book() && Problems.IsEmpty());
	FString Text;
	FFileHelper::LoadFileToString(Text, *SB::FilePath());
	TestTrue(TEXT("the file's text: the kind, no Autocast while off"), Text.Contains(TEXT("\"buffs\"")) && !Text.Contains(TEXT("autocast")));
	SB::SetCharacterForTests(Server, Player + 7);
	TestTrue(TEXT("another character: none"), SB::Book().Shown(Place).IsEmpty());
	SB::SetCharacterForTests(Server, Player);
	// As any slot: the menu, a move, Clear Slot.
	// Automation build B: Edit Macro... first, as every function's slot.
	TestEqual(TEXT("the menu's first rows"), SB::MenuItems(false, Place)[0], FString(TEXT("Edit Macro...")));
	TestTrue(TEXT("the menu has Clear Slot"), SB::MenuItems(false, Place).Contains(TEXT("Clear Slot")));
	TestTrue(TEXT("moved by a drag's swap"), SB::SwapPlaces(Place, PlaceOf(0, 5), TEXT("test")) && SB::Book().Shown(PlaceOf(0, 5)).Kind == EKind::Buffs && SB::Book().Shown(Place).IsEmpty());
	SB::PickMenu(false, PlaceOf(0, 5), TEXT("Clear Slot"), TEXT("test"));
	TestTrue(TEXT("Clear Slot"), SB::Book().Shown(PlaceOf(0, 5)).IsEmpty());
	// The macro window's button.
	if (FSlateApplication::IsInitialized())
	{
		const int32 WindowPlace = PlaceOf(0, 8);
		SB::OpenMacroWindow(WindowPlace, TEXT("test"));
		const TSharedPtr<SPersonalUIShortcutMacroWindow> MacroW = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		// Automation build B: Buff Sequence is a cell of the selector, after Wand Spell; Save Macro puts it in the slot.
		if (TestTrue(TEXT("the Buff Sequence cell"), MacroW.IsValid() && MacroW->GetFunctionCells().Num() == PersonalUIShortcutMacro::NumFunctions))
		{
			const FIntRect* Wand = MacroW->GetPlaced().Find(TEXT("function Wand Spell"));
			const FIntRect* Buffs = MacroW->GetPlaced().Find(TEXT("function Auto Buff"));
			const FIntRect* Heading = MacroW->GetPlaced().Find(TEXT("heading Function Type"));
			TestTrue(TEXT("under the heading, after Wand Spell in the selector's row"), Wand && Buffs && Heading && Buffs->Min.Y > Heading->Max.Y && Buffs->Min.Y == Wand->Min.Y
				&& Buffs->Min.X > Wand->Max.X);
			MacroW->ChooseFunction(PersonalUIShortcutMacro::EFunction::BuffSequence);
			MacroW->GetButton(TEXT("Save"))->Click();
			TestTrue(TEXT("Auto Buff: the window's slot holds it, the window closed"), !SB::IsMacroWindowOpen() && SB::Book().Shown(WindowPlace).Kind == EKind::Buffs);
		}
	}
	SB::SetWorldForTests({});
	return true;
}

namespace PersonalUIShortcutBarsTests
{
	/** Automation build 3: the tests' spells: 101 to 109 self buffs (categories 1 to 9, power 100), 201 a war spell, 202 a debuff, 203 a buff on another. */
	PersonalUIBuffSequence::FSpell BuffTestSpell(int32 Id)
	{
		PersonalUIBuffSequence::FSpell S;
		S.bFound = (Id >= 101 && Id <= 109) || (Id >= 201 && Id <= 203);
		S.School = Id == 201 ? 1 : 4;
		S.Category = Id % 100;
		S.Power = 100;
		S.Flags = Id < 200 ? 0xC : Id == 203 ? 0x4 : 0x0;
		// Automation build 3 changes: the item spells, 30 minutes each: 301 Impenetrability (category 160) and 302 a bane (162), beneficial
		// and not on oneself; 303 a beneficial item spell that takes one chosen item (category 152); 304 a harmful one of the armor's
		// categories (161); 305 a spell of a bane's category in another school.
		if (Id >= 301 && Id <= 305)
		{
			S.bFound = true;
			S.School = Id == 305 ? 4 : 3;
			S.Category = Id == 301 ? 160 : Id == 303 ? 152 : Id == 304 ? 161 : 162;
			S.Flags = Id == 304 ? 0x0 : 0x4;
			S.Duration = 1800.0;
		}
		return S;
	}
}

namespace PersonalUIShortcutBarsTests
{
	/**
	 * Plan 51: the run's spells for the planner: 4301 Creature Enchantment Mastery (power 1) and 4306 (250); 901 Focus; 4901 War Magic
	 * Mastery; 1001 to 1003 Strength (1, 100, 200); 9301 Regeneration (Life); 16001 Impenetrability (cast at the character); 15601
	 * Defender; 7101 Leadership Mastery (an added spell); 3811 Blackmoor's Favor's spell (category 519, the gem's).
	 */
	PersonalUIBuffSequence::FSpell RunSpell(int32 Id)
	{
		struct FRow
		{
			int32 Id, School, Category, Power;
		};
		static const FRow Rows[] = {{4301, 4, 43, 1}, {4306, 4, 43, 250}, {901, 4, 9, 100}, {4901, 4, 49, 100}, {1001, 4, 1, 1}, {1002, 4, 1, 100}, {1003, 4, 1, 200},
			{9301, 2, 93, 100}, {16001, 3, 160, 100}, {15601, 3, 156, 100}, {7101, 4, 71, 100}, {3811, 2, 519, 100}, {1061, 4, 1, 220}};
		PersonalUIBuffSequence::FSpell S;
		for (const FRow& R : Rows)
		{
			if (R.Id == Id)
			{
				S.bFound = true;
				S.School = R.School;
				S.Category = R.Category;
				S.Power = R.Power;
				S.Flags = Id == 16001 ? 0x4 : Id == 3811 ? 0x84 : 0xC;
				// 1061: a heal-like spell of Strength's category with no duration (as Heal Self in Healing Mastery's): never taken at a turn.
				S.Duration = Id == 3811 ? 86400.0 : Id == 1061 ? 0.0 : 1800.0;
			}
		}
		return S;
	}

	constexpr int32 Gem = 0x80000600, GemAway = 0x80000601;

	FACEWorldObject GemItem(int32 Guid)
	{
		FACEWorldObject O = Item(Guid, TEXT("Blackmoor's Favor"), 31000, 1, 0x800);
		O.SpellDID = 3811;
		O.ItemUseable = 0x8;
		O.CooldownId = 50;
		O.CooldownDuration = 30.0;
		return O;
	}
}

// Plan 51: an Auto Buff run from the planner and Additional Spells and Items (no slot is read): the planner's families in their order at
// their level, the added spell whose family the planner casts cast once, an added spell, the gem used (not cast) and one not carried left
// out; the level taken at each spell's turn (the magic group raised it). Auto Buff fixes (gvbz, 2026-12-13): a second press with every
// buff on casts the whole series again and uses the gem; Autocast in that state casts nothing, and with one buff gone that one alone; the
// gem left out while its known cooldown runs, passed over when it starts before its turn.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffRunTest, "ACE.Personal.UI.ShortcutBars.AutoBuffRun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffRunTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	namespace P = PersonalUIAutoBuffPlan;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBuffRun"));
	// The planner's run, not the slots'.
	BS::SetRunsForTests(nullptr);
	BS::SetSpellSourceForTests(&RunSpell);
	P::SetNameSourceForTests([](int32 Id) { return FString::Printf(TEXT("Spell %d"), Id); });
	TMap<int32, P::FSkill> Skills = {{31, P::FSkill{3, 150}}, {32, P::FSkill{2, 200}}, {33, P::FSkill{1, 0}}, {34, P::FSkill{2, 300}}};
	P::SetSkillSourceForTests([&Skills] { return Skills; });
	BS::FFacts Facts;
	Facts.bStill = true;
	BS::SetFactsSourceForTests([&Facts] { return Facts; });
	double Now = 100.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); SB::SetWorldForTests({}); };
	F.Use.CastOnSelf = [&F](int32 Id) { F.Calls.Add(FString::Printf(TEXT("cast at self %d"), Id)); return true; };
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {4301, 4306, 901, 4901, 1001, 1002, 1003, 9301, 16001, 15601, 7101, 1061};
	W.HeldCaster = 0x80000500;
	W.Inventory.Add(GemItem(Gem));
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(0, 0);
	FSlot Slot = FSlot::MakeBuffs();
	Slot.Added.Add(PersonalUIItemList::FromSpell(1002));
	Slot.Added.Add(PersonalUIItemList::FromSpell(7101));
	Slot.Added.Add(PersonalUIItemList::FromObject(GemItem(Gem)));
	Slot.Added.Add(PersonalUIItemList::FromObject(GemItem(GemAway)));
	SB::Bind(Place, Slot, TEXT("test"));
	// The list: Creature Enchantment Mastery at 1 (250 needs 280), Focus, War Magic Mastery, Strength at 100; Life not trained (no
	// Regeneration); Impenetrability; the caster's Defender. Then the added: Strength once only, Leadership Mastery, the two gems.
	TestEqual(TEXT("the run's list"), BS::RunList(SB::Book().Shown(Place), W), TArray<int32>({4301, 901, 4901, 1002, 16001, 15601, 7101, int32(Gem), int32(GemAway)}));
	// A press: the due ones; the gem not carried is left out.
	TestTrue(TEXT("a press: eight to cast or use"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 8"));
	auto Step = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		F.Calls.Reset();
		BS::Advance(W, Now);
		return F.Joined();
	};
	TArray<FString> Sent;
	Sent.Add(Step(0.0));
	BS::Answer(0, Now);
	// Creature Enchantment Mastery's buff raises the skill: the later spells take their level from it.
	Skills[31].Current = 260;
	for (int32 I = 0; I < 7; ++I)
	{
		Sent.Add(Step(0.1));
		BS::Answer(0, Now);
	}
	TestEqual(TEXT("cast in order; Strength at 200 after the magic group; Impenetrability at the character; the gem used"), FString::Join(Sent, TEXT(", ")),
		FString(TEXT("cast 4301, cast 901, cast 4901, cast 1003, cast at self 16001, cast 15601, cast 7101, item 80000600")));
	TestTrue(TEXT("the end: eight cast or used"), !BS::IsRunning() && BS::NumCast() == 8 && BS::NumPassed() == 0);
	TestTrue(TEXT("Impenetrability's own record kept"), SB::Book().ItemEnds.Contains(16001));
	// Auto Buff fixes (gvbz, 2026-12-13): a second press with every buff on (the enchantments, Impenetrability's record, the gem's buff):
	// the whole series again in its order, and the gem used.
	Facts.Enchantments = {{43, 1, 1800.0}, {9, 100, 1800.0}, {49, 100, 1800.0}, {1, 200, 1800.0}, {156, 100, 1800.0}, {71, 100, 1800.0}, {519, 100, 86000.0}};
	TestTrue(TEXT("every buff on: none is due"), BS::DueList(SB::Book(), SB::Book().Shown(Place), W, Facts, BS::LimitSeconds, Now, false).IsEmpty());
	TestTrue(TEXT("a second press, every buff on: the whole series"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 8"));
	Sent.Reset();
	for (int32 I = 0; I < 8; ++I)
	{
		Sent.Add(Step(I ? 0.1 : 0.0));
		BS::Answer(0, Now);
	}
	TestEqual(TEXT("the same spells at the same levels, then the gem used"), FString::Join(Sent, TEXT(", ")),
		FString(TEXT("cast 4301, cast 901, cast 4901, cast 1003, cast at self 16001, cast 15601, cast 7101, item 80000600")));
	TestTrue(TEXT("eight cast or used again"), !BS::IsRunning() && BS::NumCast() == 8 && BS::NumPassed() == 0);
	// Autocast in the same state: nothing.
	SB::SetBuffsAutocast(0, Place, true, TEXT("test"));
	Now += 2.0;
	SB::SetMacroClockForTests(Now);
	F.Calls.Reset();
	SB::RunPassForTests();
	BS::Advance(W, Now);
	TestTrue(TEXT("Autocast, every buff on: nothing cast"), !BS::IsRunning() && F.Calls.IsEmpty());
	// One gone: Autocast casts that one alone.
	Facts.Enchantments.RemoveAt(3);
	Now += 2.0;
	SB::SetMacroClockForTests(Now);
	F.Calls.Reset();
	SB::RunPassForTests();
	BS::Advance(W, Now);
	TestTrue(TEXT("Strength gone: Autocast casts it alone"), BS::IsRunning() && BS::ProgressText() == TEXT("Buffing: 1 of 1") && F.Joined() == TEXT("cast 1003"));
	BS::Stop(TEXT("test"));
	SB::SetBuffsAutocast(0, Place, false, TEXT("test"));
	Facts.Enchantments.Insert({1, 200, 1800.0}, 3);
	// The gem: left out while the client knows its cooldown runs; used when it is over.
	W.Cooldowns.Add(50, Now + 20.0);
	SB::SetWorldForTests(W);
	TestTrue(TEXT("its cooldown running: the spells alone"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 7"));
	BS::Stop(TEXT("test"));
	W.Cooldowns.Reset();
	SB::SetWorldForTests(W);
	TestTrue(TEXT("its cooldown over: the gem too"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 8"));
	// Its cooldown started between the press and its turn: passed over.
	for (int32 I = 0; I < 7; ++I)
	{
		Step(I ? 0.1 : 0.0);
		BS::Answer(0, Now);
	}
	W.Cooldowns.Add(50, Now + 20.0);
	TestEqual(TEXT("its cooldown running at its turn: nothing sent"), Step(0.1), FString());
	TestTrue(TEXT("passed over"), !BS::IsRunning() && BS::NumCast() == 7 && BS::NumPassed() == 1);
	// The added list is the slot's: saved with it.
	SB::SetCharacterForTests(Server, Player);
	TestEqual(TEXT("read again: Additional Spells and Items"), SB::Book().Shown(Place).Added.Num(), 4);
	TestTrue(TEXT("a spell row and an item row"), SB::Book().Shown(Place).Added[1].IsSpell() && SB::Book().Shown(Place).Added[1].Spell == 7101
		&& !SB::Book().Shown(Place).Added[2].IsSpell() && SB::Book().Shown(Place).Added[2].Guid == Gem);
	return true;
}

// Plan 51: saved slots. A Buff Sequence slot of an older file loads as Auto Buff with its Autocast, Buff While Idle and Casting Items; an
// essence slot saved with Autocast or Autofill Spirit loads as a Summon slot with that essence as the default and the same settings
// (Autofill Spirit Below at [Personal.UI] AutofillSpiritBelow); a plain essence slot stays an item slot; Summon's own file.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffFileTest, "ACE.Personal.UI.ShortcutBars.AutoBuffFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffFileTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcuts;
	const FString Old = TEXT("{\"version\":1,\"page\":1,\"pages\":[{\"page\":1,\"slots\":[")
		TEXT("{\"place\":1,\"kind\":\"buffs\",\"autocast\":true,\"idle\":true,\"casting_items\":[{\"guid\":-2147482368,\"class\":2472,\"name\":\"Wand\",\"icon\":100670000,\"item_type\":32768}]},")
		TEXT("{\"place\":2,\"kind\":\"item\",\"guid\":-2147482624,\"class\":48972,\"name\":\"Fire Skeleton Minion Essence (50)\",\"icon\":100668100,\"overlay\":100693026,\"underlay\":100693024,\"item_type\":32,\"autocast\":true,\"autofill\":true},")
		TEXT("{\"place\":3,\"kind\":\"item\",\"guid\":-2147482623,\"class\":48973,\"name\":\"Frost Wisp Essence (50)\",\"icon\":100668101,\"item_type\":32,\"autofill\":true},")
		TEXT("{\"place\":4,\"kind\":\"item\",\"guid\":-2147482622,\"class\":48974,\"name\":\"Acid Zombie Essence (50)\",\"icon\":100668102,\"item_type\":32}")
		TEXT("]}]}");
	TSharedPtr<FJsonObject> Json;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Old), Json);
	SetStartFillBelow(15);
	ON_SCOPE_EXIT { SetStartFillBelow(10); };
	FBook Book;
	FString Error;
	TArray<FString> Problems;
	if (!TestTrue(TEXT("the older file reads"), FromJson(Json, Book, Error, &Problems)))
	{
		return false;
	}
	const FSlot& Buffs = Book.At(0, 0);
	TestTrue(TEXT("Buff Sequence loads as Auto Buff, its Autocast, Buff While Idle and Casting Items kept"), Buffs.Kind == EKind::Buffs && Buffs.Title() == TEXT("Auto Buff")
		&& Buffs.bAutocast && Buffs.bIdle && Buffs.CastingItems.Num() == 1 && Buffs.CastingItems[0].Name == TEXT("Wand") && Buffs.Added.IsEmpty());
	const FSlot& Flagged = Book.At(0, 1);
	TestTrue(TEXT("an essence with Autocast and Autofill Spirit: a Summon slot, the essence its default, the same settings"), Flagged.Kind == EKind::Summon
		&& Flagged.bAutocast && Flagged.bAutofill && Flagged.FillBelow == 15 && Flagged.Essences.Num() == 1 && Flagged.Essences[0].Guid == int32(0x80000400u)
		&& Flagged.Essences[0].Overlay == 100693026 && Flagged.Title() == TEXT("Summon"));
	const FSlot& Fill = Book.At(0, 2);
	TestTrue(TEXT("an essence with Autofill Spirit only: a Summon slot with it"), Fill.Kind == EKind::Summon && !Fill.bAutocast && Fill.bAutofill && Fill.Essences.Num() == 1);
	const FSlot& Plain = Book.At(0, 3);
	TestTrue(TEXT("a plain essence slot: an item slot, no rows"), Plain.Kind == EKind::Item && !Plain.bAutocast && !Plain.bAutofill);
	// Written and read again: the same, with the key buffs, the added list and Summon's fields.
	FSlot WithAdded = Buffs;
	FListItem Spell;
	Spell.Spell = 7101;
	Spell.Name = TEXT("Leadership Mastery Self VII");
	WithAdded.Added = {Spell, Flagged.Essences[0]};
	Book.At(0, 0) = WithAdded;
	Book.At(0, 1).FillBelow = 33;
	FBook Back;
	const TSharedRef<FJsonObject> Out = ToJson(Book);
	TestTrue(TEXT("written and read again: the same"), FromJson(Out, Back, Error) && Back == Book);
	const TSharedPtr<FJsonObject> Slot1 = Out->GetArrayField(TEXT("pages"))[0]->AsObject()->GetArrayField(TEXT("slots"))[0]->AsObject();
	const TSharedPtr<FJsonObject> Slot2 = Out->GetArrayField(TEXT("pages"))[0]->AsObject()->GetArrayField(TEXT("slots"))[1]->AsObject();
	TestTrue(TEXT("the file's words: buffs with added (a spell row), summon with essences and fill_below"), Slot1->GetStringField(TEXT("kind")) == TEXT("buffs")
		&& Slot1->GetArrayField(TEXT("added")).Num() == 2 && Slot1->GetArrayField(TEXT("added"))[0]->AsObject()->GetIntegerField(TEXT("spell")) == 7101
		&& Slot2->GetStringField(TEXT("kind")) == TEXT("summon") && Slot2->GetArrayField(TEXT("essences")).Num() == 1 && Slot2->GetIntegerField(TEXT("fill_below")) == 33);
	// One Autocast of a kind: two old flagged essences keep it on the first only.
	const FString Two = TEXT("{\"version\":1,\"page\":1,\"pages\":[{\"page\":1,\"slots\":[")
		TEXT("{\"place\":1,\"kind\":\"item\",\"guid\":11,\"class\":48972,\"name\":\"A Essence\",\"item_type\":32,\"autocast\":true},")
		TEXT("{\"place\":2,\"kind\":\"item\",\"guid\":12,\"class\":48973,\"name\":\"B Essence\",\"item_type\":32,\"autocast\":true}]}]}");
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Two), Json);
	TestTrue(TEXT("two flagged essences: two Summon slots, Autocast on the first"), FromJson(Json, Book, Error) && Book.At(0, 0).Kind == EKind::Summon && Book.At(0, 1).Kind == EKind::Summon
		&& Book.At(0, 0).bAutocast && !Book.At(0, 1).bAutocast);
	return true;
}

// Plan 51: Summon: a press uses the default essence; the default dropped: the next carried essence with uses becomes the default, kept so,
// and the slot's symbol follows it; carried again, the list does not go back; the default at 0 uses: the next; none left: not available;
// the uses left and the cooldown of the default; Autofill Spirit at the slot's own number; one Autocast of a kind.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsSummonTest, "ACE.Personal.UI.ShortcutBars.Summon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsSummonTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace AU = PersonalUIShortcutAuto;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsSummon"));
	RecordCalls(F);
	double Now = 100.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); SB::SetWorldForTests({}); };
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::Melee));
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(0, 3);
	TestTrue(TEXT("bound"), BindSummon(0, Place, W, {Essence, Essence2}));
	SB::SetWorldForTests(W);
	TestTrue(TEXT("available, the default's uses"), SB::Ready(SB::Book().Shown(Place)).bReady && SB::UsesShownAt(Place) == 20);
	F.Calls.Reset();
	TestTrue(TEXT("a press uses the default"), SB::Use(Place, TEXT("test")) && F.Joined() == TEXT("item 80000400"));
	W.Cooldowns.Add(AU::EssenceCooldown, Now + 40.0);
	SB::SetWorldForTests(W);
	TestTrue(TEXT("the default's cooldown on the slot"), SB::CooldownEndAt(Place) > Now);
	W.Cooldowns.Reset();
	// The default dropped: the next becomes the default, kept so.
	FACEWorldObject Dropped = *Find(W, Essence);
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == Essence; });
	SB::SetWorldForTests(W);
	TestEqual(TEXT("dropped: the next is the default"), SB::Book().Shown(Place).Essences[0].Guid, Essence2);
	TestEqual(TEXT("the old default after it"), SB::Book().Shown(Place).Essences[1].Guid, Essence);
	F.Calls.Reset();
	TestTrue(TEXT("a press uses the new default"), SB::Use(Place, TEXT("test")) && F.Joined() == TEXT("item 80000401"));
	SB::SetCharacterForTests(Server, Player);
	TestEqual(TEXT("kept so in the file"), SB::Book().Shown(Place).Essences[0].Guid, Essence2);
	// Carried again: no going back.
	W.Inventory.Add(Dropped);
	SB::SetWorldForTests(W);
	TestEqual(TEXT("carried again: the default stays"), SB::Book().Shown(Place).Essences[0].Guid, Essence2);
	// The default at 0 uses: the next with uses.
	Find(W, Essence2)->Structure = 0;
	SB::SetWorldForTests(W);
	TestEqual(TEXT("0 uses: the next with uses"), SB::Book().Shown(Place).Essences[0].Guid, Essence);
	// None left with uses: it stays, not available.
	Find(W, Essence)->Structure = 0;
	SB::SetWorldForTests(W);
	TestTrue(TEXT("none left: the default stays, not available, the red 0"), SB::Book().Shown(Place).Essences[0].Guid == Essence && !SB::Ready(SB::Book().Shown(Place)).bReady
		&& SB::UsesShownAt(Place) == 0);
	// Autofill Spirit at the slot's own number, on the default, in peace mode.
	Find(W, Essence)->Structure = 25;
	Find(W, Essence2)->Structure = 20;
	FACEWorldObject S = Item(Spirit, TEXT("Encapsulated Spirit"), AU::SpiritClass, 3);
	W.Inventory.Add(S);
	W.ConfirmedMode = int32(ACECombatMode::NonCombat);
	SB::SetEssenceRow(0, Place, false, true, TEXT("test"));
	auto Pass = [&](double At)
	{
		Now = At;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		return F.Joined();
	};
	TestEqual(TEXT("25 left, below 10: nothing"), Pass(200.0), FString());
	{
		FSlot Thirty = SB::Book().Shown(Place);
		Thirty.FillBelow = 30;
		SB::BindInPlace(Place, Thirty, TEXT("test"), 0);
	}
	TestEqual(TEXT("25 left, below 30: the spirit on the default"), Pass(210.0), FString(TEXT("usewith 80000701 80000400")));
	// One Autocast of a kind: a second Summon slot's row is not available while the first has it.
	SB::SetEssenceRow(0, Place, true, true, TEXT("test"));
	BindSummon(0, PlaceOf(0, 5), W, {Essence2});
	TestTrue(TEXT("one Autocast of a kind"), SB::Book().Shown(Place).bAutocast && !SB::SetEssenceRow(0, PlaceOf(0, 5), true, true, TEXT("test"))
		&& !SB::MenuRowEnabled(PlaceOf(0, 5), TEXT("Autocast")));
	// A plain essence slot keeps its uses left; its menu has no rows (Autocast's test).
	SB::BindItem(PlaceOf(0, 7), Essence2, TEXT("test"));
	SB::SetWorldForTests(W);
	TestEqual(TEXT("a plain essence slot: its uses"), SB::UsesShownAt(PlaceOf(0, 7)), 20);
	// The plain list rule: Rotated keeps the order after the new default.
	TArray<FListItem> L;
	for (const int32 G : {1, 2, 3, 4})
	{
		FListItem E;
		E.Guid = G;
		L.Add(E);
	}
	const TArray<FListItem> Rot = PersonalUISummon::Rotated(L, 2);
	TestTrue(TEXT("the third becomes the default, the first two at the end"), Rot.Num() == 4 && Rot[0].Guid == 3 && Rot[1].Guid == 4 && Rot[2].Guid == 1 && Rot[3].Guid == 2);
	return true;
}

// A use: each spell after the server's answer for the one before; a fizzle (the answer's error, or its line with no error) cast again
// up to three times, then passed over; missing components, not enough mana and any other refusal passed over; a busy character tried
// again shortly, for 5 s; no answer in 10 s passed over; the count Buffing: n of m at the progress text's place; no other slot press
// taken while it runs, a second Buff Sequence neither; a run with no spell does nothing and shows nothing; the end when magic mode is left.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffUseTest, "ACE.Personal.UI.ShortcutBars.AutoBuffUse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffUseTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffUse"));
	BS::SetSpellSourceForTests(&BuffTestSpell);
	double Now = 100.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 102, 103, 201};
	// Automation build B: a run needs a caster held (or one of its Casting Items carried).
	W.HeldCaster = 0x80000500;
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	auto Spell = [](int32 Row, int32 Col, int32 Id) { SB::Bind(PlaceOf(Row, Col), FSlot::MakeSpell(Id, FString::Printf(TEXT("Spell %d"), Id), 0), TEXT("test")); };
	const int32 Place = PlaceOf(1, 0), Second = PlaceOf(0, 0), Lone = PlaceOf(0, 6);
	SB::BindBuffs(Place, TEXT("test"));
	Spell(1, 1, 101);
	Spell(1, 2, 201);
	Spell(1, 3, 102);
	Spell(1, 4, 103);
	SB::BindBuffs(Second, TEXT("test"));
	Spell(0, 1, 101);
	SB::BindBuffs(Lone, TEXT("test"));
	Spell(0, 7, 201);
	auto Step = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		F.Calls.Reset();
		BS::Advance(W, Now);
		return F.Calls;
	};
	const TArray<FString> None;
	// No spell to cast: nothing, no text, no notice.
	F.Notices.Reset();
	TestTrue(TEXT("a run with no spell: nothing"), !SB::Use(Lone, TEXT("test")) && !BS::IsRunning() && BS::ProgressText().IsEmpty() && F.Notices.IsEmpty()
		&& PersonalUIBackpack::ProgressText().IsEmpty());
	// Started: the count; the first cast with the next tick; the next only after the answer.
	TestTrue(TEXT("a use starts it"), SB::Use(Place, TEXT("test")) && BS::IsRunning() && BS::RunPage() == 0 && BS::RunPlace() == Place);
	TestEqual(TEXT("no notice on start"), F.Notices.Num(), 0);
	TestEqual(TEXT("the count at the start"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 3")));
	TestEqual(TEXT("the count at the progress text's place"), PersonalUIBackpack::ProgressText(), FString(TEXT("Buffing: 1 of 3")));
	TestEqual(TEXT("the first spell"), Step(0.0), TArray<FString>({TEXT("cast 101")}));
	TestEqual(TEXT("no answer yet: nothing more"), Step(1.0), None);
	// While it runs: no other slot press, no second sequence.
	TestTrue(TEXT("a spell slot's press is not taken"), !SB::Use(PlaceOf(1, 1), TEXT("test")) && F.Calls.IsEmpty());
	TestTrue(TEXT("a second Buff Sequence is not taken"), !SB::Use(Second, TEXT("test")) && BS::RunPlace() == Place);
	BS::Answer(0, Now);
	TestEqual(TEXT("answered: the count goes on"), BS::ProgressText(), FString(TEXT("Buffing: 2 of 3")));
	TestEqual(TEXT("the second spell (the war spell passed over)"), Step(0.1), TArray<FString>({TEXT("cast 102")}));
	// Fizzles: cast again three times, then passed over.
	for (int32 I = 1; I <= BS::MaxRecasts; ++I)
	{
		BS::Answer(BS::ErrorFizzle, Now);
		TestEqual(FString::Printf(TEXT("fizzle %d: cast again"), I), Step(0.1), TArray<FString>({TEXT("cast 102")}));
		TestEqual(TEXT("the count stays"), BS::ProgressText(), FString(TEXT("Buffing: 2 of 3")));
	}
	BS::Answer(BS::ErrorFizzle, Now);
	TestTrue(TEXT("the fourth fizzle: passed over"), BS::ProgressText() == TEXT("Buffing: 3 of 3") && BS::NumPassed() == 1 && BS::NumCast() == 1);
	TestEqual(TEXT("the third spell"), Step(0.1), TArray<FString>({TEXT("cast 103")}));
	// A fizzle told by its line, with no error in the answer.
	BS::Heard(BS::FizzleLine);
	BS::Answer(0, Now);
	TestEqual(TEXT("the fizzle's line and no error: cast again"), Step(0.1), TArray<FString>({TEXT("cast 103")}));
	// A busy character: again after 0.3 s, not at once.
	BS::Answer(BS::ErrorBusy, Now);
	TestEqual(TEXT("busy: not at once"), Step(0.1), None);
	TestEqual(TEXT("busy: again shortly"), Step(0.3), TArray<FString>({TEXT("cast 103")}));
	// Not enough mana: passed over; it was the last, so the sequence ends with no notice.
	BS::Answer(BS::ErrorMana, Now);
	TestTrue(TEXT("no mana on the last: passed over, ended"), !BS::IsRunning() && BS::ProgressText().IsEmpty() && PersonalUIBackpack::ProgressText().IsEmpty()
		&& BS::NumCast() == 1 && BS::NumPassed() == 2 && F.Notices.IsEmpty());
	TestEqual(TEXT("ended: nothing more is cast"), Step(1.0), None);
	// Missing components and another refusal pass a spell over; the sequence goes on to its end.
	TestTrue(TEXT("started again"), SB::Use(Place, TEXT("test")));
	Step(0.0);
	BS::Answer(BS::ErrorComponents, Now);
	TestEqual(TEXT("missing components: the next spell"), Step(0.1), TArray<FString>({TEXT("cast 102")}));
	BS::Answer(0x0036, Now);
	TestEqual(TEXT("another refusal: the next spell"), Step(0.1), TArray<FString>({TEXT("cast 103")}));
	// Busy for longer than its limit: passed over.
	BS::Answer(BS::ErrorBusy, Now);
	Step(BS::BusyRetrySeconds);
	Step(BS::BusyWaitSeconds);
	BS::Answer(BS::ErrorBusy, Now);
	TestTrue(TEXT("busy past its limit: passed over, ended"), !BS::IsRunning() && BS::NumPassed() == 3 && BS::NumCast() == 0);
	// No answer: passed over after 10 s.
	SB::Use(Second, TEXT("test"));
	TestEqual(TEXT("the second slot's run"), Step(0.0), TArray<FString>({TEXT("cast 101")}));
	Step(BS::AnswerWaitSeconds - 1.0);
	TestTrue(TEXT("no answer, the limit not reached: it waits"), BS::IsRunning());
	Step(2.0);
	TestTrue(TEXT("no answer in time: passed over, ended"), !BS::IsRunning() && BS::NumPassed() == 1);
	// A cast that cannot be sent is passed over.
	F.Use.CastSpell = [](int32) { return false; };
	SB::Use(Second, TEXT("test"));
	Step(0.0);
	TestTrue(TEXT("not sent: passed over, ended"), !BS::IsRunning() && BS::NumPassed() == 1);
	F.Use.CastSpell = [&F](int32 Id) { F.Calls.Add(FString::Printf(TEXT("cast %d"), Id)); return true; };
	// A use under way: the cast waits. Magic mode left: the sequence ends.
	SB::Use(Place, TEXT("test"));
	W.bBusy = true;
	TestEqual(TEXT("a use under way: it waits"), Step(0.0), None);
	W.bBusy = false;
	TestEqual(TEXT("then casts"), Step(0.2), TArray<FString>({TEXT("cast 101")}));
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	Step(0.1);
	TestFalse(TEXT("magic mode left: ended"), BS::IsRunning());
	// Automation build B: in melee mode a use is taken: peace mode first (the caster held is used; its own test is CasterRun). With no
	// caster held and none listed, not taken, with the notice of no casting item.
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	SB::SetWorldForTests(W);
	F.Notices.Reset();
	F.Calls.Reset();
	TestTrue(TEXT("melee mode: taken, on the way to the run"), SB::Use(Place, TEXT("test")) && BS::IsPreparing() && F.Notices.IsEmpty());
	BS::Stop(TEXT("test"));
	W.ConfirmedMode = int32(ACECombatMode::NonCombat);
	BS::AdvanceMode(W, Now);
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	BS::AdvanceMode(W, Now);
	W.HeldCaster = 0;
	SB::SetWorldForTests(W);
	TestTrue(TEXT("no caster: not taken, the notice"), !BS::HasModeWork() && !SB::Use(Place, TEXT("test")) && !BS::IsRunning() && F.Notices.Num() == 1
		&& F.Notices[0] == BS::NoCasterLine);
	SB::SetWorldForTests({});
	return true;
}

// The self buff rule on the game's own spell table: a self buff of each school that has one, a war spell, a debuff, a spell on another,
// and the item spells (the auras cast on oneself, and the ones that take an item).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffRuleTest, "ACE.Personal.UI.ShortcutBars.AutoBuffRule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffRuleTest::RunTest(const FString& Parameters)
{
	namespace BS = PersonalUIBuffSequence;
	FString Dir = TEXT("C:/Turbine/Asheron's Call");
	FParse::Value(FCommandLine::Get(), TEXT("-RetailDatDir="), Dir);
	if (!FPaths::DirectoryExists(Dir))
	{
		AddInfo(TEXT("DAT files not found: skipped."));
		return true;
	}
	UGameInstance* Instance = NewObject<UGameInstance>();
	TStrongObjectPtr<UACEDatSubsystem> Dat(NewObject<UACEDatSubsystem>(Instance));
	if (!TestTrue(TEXT("the DAT files load"), Dat->LoadDatDirectory(Dir)))
	{
		return false;
	}
	// The spells by their names (the table has no gaps that matter below 7000).
	TMap<FString, int32> ByName;
	for (int32 Id = 1; Id < 7000; ++Id)
	{
		FString SpellName;
		uint32 Icon = 0;
		if (Dat->TryGetSpellInfo(uint32(Id), SpellName, Icon) && !ByName.Contains(SpellName))
		{
			ByName.Add(SpellName, Id);
		}
	}
	struct FCase
	{
		const TCHAR* Name;
		bool bSelfBuff;
	};
	const FCase Cases[] = {
		{TEXT("Strength Self I"), true}, {TEXT("Endurance Self I"), true}, {TEXT("Coordination Self I"), true}, {TEXT("Quickness Self I"), true}, {TEXT("Focus Self I"), true},
		{TEXT("Armor Self I"), true}, {TEXT("Regeneration Self I"), true}, {TEXT("Creature Enchantment Mastery Self I"), true},
		{TEXT("Flame Bolt I"), false}, {TEXT("Weakness Other I"), false}, {TEXT("Imperil Other I"), false}, {TEXT("Strength Other I"), false},
		{TEXT("Heal Other I"), false},
	};
	for (const FCase& C : Cases)
	{
		const int32 Id = ByName.FindRef(C.Name);
		const BS::FSpell S = BS::SpellFrom(Dat.Get(), Id);
		AddInfo(FString::Printf(TEXT("BuffRule: '%s' id %d school %d category %d power %d flags 0x%X: %s"), C.Name, Id, S.School, S.Category, S.Power, S.Flags,
			S.IsSelfBuff() ? TEXT("self buff") : TEXT("not a self buff")));
		TestTrue(FString::Printf(TEXT("%s is in the table"), C.Name), Id > 0 && S.bFound);
		TestEqual(FString::Printf(TEXT("%s: a self buff"), C.Name), S.IsSelfBuff(), C.bSelfBuff);
	}
	// The item spells: reported as the table has them.
	for (const TCHAR* ItemSpell : {TEXT("Aura of Blood Drinker Self I"), TEXT("Aura of Hermetic Link Self I"), TEXT("Blood Drinker Self I"), TEXT("Blood Drinker I"),
		TEXT("Impenetrability I"), TEXT("Blade Bane I"), TEXT("Hermetic Link Self I"), TEXT("Strengthen Lock I")})
	{
		const int32 Id = ByName.FindRef(ItemSpell);
		const BS::FSpell S = BS::SpellFrom(Dat.Get(), Id);
		uint32 Bits = 0, Target = 0;
		bool bProjectile = false;
		Dat->TryGetRetailSpellTargeting(uint32(Id), Bits, Target, bProjectile);
		AddInfo(FString::Printf(TEXT("BuffRule item spell: '%s' id %d school %d category %d power %d flags 0x%X target type 0x%X: %s"), ItemSpell, Id, S.School, S.Category,
			S.Power, S.Flags, Target, !Id ? TEXT("not in the table") : S.IsSelfBuff() ? TEXT("self buff") : S.IsArmorBuff() ? TEXT("cast on the worn armor") : TEXT("not cast in a sequence")));
	}
	// Automation build 3 changes: Impenetrability and the seven banes are cast on the worn armor; the item spells for one chosen item,
	// the harmful ones of the same categories and a life spell on another are not.
	for (const TCHAR* Armor : {TEXT("Impenetrability I"), TEXT("Impenetrability VI"), TEXT("Blade Bane I"), TEXT("Piercing Bane I"), TEXT("Bludgeon Bane I"), TEXT("Flame Bane I"),
		TEXT("Frost Bane I"), TEXT("Acid Bane I"), TEXT("Lightning Bane I")})
	{
		const int32 Id = ByName.FindRef(Armor);
		const BS::FSpell S = BS::SpellFrom(Dat.Get(), Id);
		AddInfo(FString::Printf(TEXT("BuffRule armor spell: '%s' id %d school %d category %d flags 0x%X duration %.0f s"), Armor, Id, S.School, S.Category, S.Flags, S.Duration));
		TestTrue(FString::Printf(TEXT("%s: cast on the worn armor, with a duration"), Armor), Id > 0 && S.IsArmorBuff() && !S.IsSelfBuff() && S.Duration > 0.0);
	}
	for (const TCHAR* Not : {TEXT("Strengthen Lock I"), TEXT("Brittlemail I"), TEXT("Blade Lure I"), TEXT("Armor Other I"),
		TEXT("Aura of Blood Drinker Self I")})
	{
		const int32 Id = ByName.FindRef(Not);
		const BS::FSpell S = BS::SpellFrom(Dat.Get(), Id);
		AddInfo(FString::Printf(TEXT("BuffRule not an armor spell: '%s' id %d school %d category %d flags 0x%X"), Not, Id, S.School, S.Category, S.Flags));
		TestTrue(FString::Printf(TEXT("%s: in the table, not cast on the worn armor"), Not), Id > 0 && !S.IsArmorBuff());
	}
	FString SkillName;
	uint32 SkillIcon = 0;
	TestTrue(TEXT("the slot's icon: the Creature Enchantment skill's"), Dat->TryGetSkillInfo(uint32(BS::IconSkill), SkillName, SkillIcon) && SkillName == TEXT("Creature Enchantment")
		&& (SkillIcon >> 24) == 6);
	AddInfo(FString::Printf(TEXT("BuffRule: skill %d '%s' icon 0x%08X"), BS::IconSkill, *SkillName, SkillIcon));
	return true;
}

// The running look and the stops, a running macro's: the green pulse on the Buff Sequence slot while it runs and its page is shown; a
// press stops it at the press with the red shade while held, whether or not it becomes a drag, and the release does not start it; its
// key stops it with the red flash; Escape stops it; a slot cleared, bound over, dropped onto, moved or hidden by Close stops it; the
// cast already sent is not taken back and nothing more is cast; no notice on start, end or stop.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffStopsTest, "ACE.Personal.UI.ShortcutBars.AutoBuffStops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffStopsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffStops"));
	BS::SetSpellSourceForTests(&BuffTestSpell);
	PersonalUIScale::SetTestStep(100);
	double Now = 100.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT
	{
		SB::SetMacroPulseHold({});
		SB::SetMacroClockForTests({});
		PersonalUIScale::SetTestStep(0);
	};
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 102, 103};
	// Automation build B: a run needs a caster held (or one of its Casting Items carried).
	W.HeldCaster = 0x80000500;
	SB::SetWorldForTests(W);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SetRows(3);
	const int32 Place = PlaceOf(0, 0), Empty = PlaceOf(0, 8), Other = PlaceOf(1, 0);
	auto Fill = [&]
	{
		SB::BindBuffs(Place, TEXT("test"));
		for (int32 I = 0; I < 3; ++I)
		{
			SB::Bind(PlaceOf(0, 1 + I), FSlot::MakeSpell(101 + I, FString::Printf(TEXT("Spell %d"), 101 + I), 0), TEXT("test"));
		}
	};
	Fill();
	SB::Bind(Other, FSlot::MakeSelf(), TEXT("test"));
	SB::SyncWindowsForTests();
	PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
	Desk.MoveTo(SB::MainId, FIntPoint(300, 400));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	if (!TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid()))
	{
		return false;
	}
	const FIntPoint Origin = Desk.Rect(SB::MainId).Min;
	auto Center = [&Bar, &Origin](int32 P)
	{
		const PersonalUIShortcutBarsWidgets::FLayoutPx& L = Bar->GetLayout();
		const int32 I = L.Places.IndexOfByKey(P);
		return L.Slots.IsValidIndex(I) ? Origin + (L.Slots[I].Min + L.Slots[I].Max) / 2 : FIntPoint::ZeroValue;
	};
	auto ShadeOf = [&Bar](int32 P, FLinearColor& Out) { const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(P); return S && S->MacroShade(Out); };
	const FLinearColor Green = FLinearColor::FromSRGBColor(FColor(0x3C, 0xC8, 0x50));
	const FLinearColor Red = FLinearColor::FromSRGBColor(FColor(0xD7, 0x32, 0x28));
	auto IsColor = [](const FLinearColor& C, const FLinearColor& Want) { return C.Equals(Want.CopyWithNewOpacity(C.A), 1.e-3f); };
	FLinearColor Shade;
	// Started and one cast sent: what a stop must leave alone.
	auto Begin = [&](const TCHAR* What)
	{
		F.Calls.Reset();
		const bool bStarted = SB::Use(Place, TEXT("test")) && BS::IsRunning();
		BS::Advance(W, Now);
		TestTrue(FString::Printf(TEXT("%s: started, the first cast sent"), What), bStarted && F.Calls == TArray<FString>({TEXT("cast 101")}));
		Scene.Paint();
	};
	// Stopped: nothing more is cast, also not after the sent cast's answer.
	auto Ended = [&](const TCHAR* What)
	{
		F.Calls.Reset();
		BS::Answer(0, Now);
		BS::Advance(W, Now + 1.0);
		TestTrue(FString::Printf(TEXT("%s: stopped, nothing more cast"), What), !BS::IsRunning() && F.Calls.IsEmpty() && BS::ProgressText().IsEmpty());
	};

	TestFalse(TEXT("none runs: no shade"), ShadeOf(Place, Shade));
	const FIntRect Before = Desk.Rect(SB::MainId);
	Begin(TEXT("the look"));
	TestEqual(TEXT("running: the menu's place and size are the same"), Desk.Rect(SB::MainId), Before);
	TestTrue(TEXT("running: the slot of the page shown"), SB::RunningSlotPlace() == Place && SB::IsSlotRunning() && !SB::IsMacroRunning());
	TestTrue(TEXT("its slot: green, 10% to 30%"), ShadeOf(Place, Shade) && IsColor(Shade, Green) && Shade.A >= SB::MacroShadeMin - 1.e-4f && Shade.A <= SB::MacroShadeMax + 1.e-4f);
	TestFalse(TEXT("the run's slots and others: none"), ShadeOf(PlaceOf(0, 1), Shade) || ShadeOf(Other, Shade) || ShadeOf(Empty, Shade));
	SB::SetMacroPulseHold(100);
	TestTrue(TEXT("pulse 100: the strong end"), ShadeOf(Place, Shade) && FMath::IsNearlyEqual(Shade.A, .30f, 1.e-4f));
	SB::SetMacroPulseHold({});
	// Another page: it runs on, nothing shows it; back on its page the slot has it again.
	SB::SetPage(1, TEXT("test"));
	Scene.Paint();
	TestTrue(TEXT("another page: it runs, nothing shows it"), BS::IsRunning() && SB::RunningSlotPlace() == INDEX_NONE && !ShadeOf(Place, Shade));
	SB::SetPage(0, TEXT("test"));
	Scene.Paint();
	TestTrue(TEXT("back on its page: its slot"), SB::RunningSlotPlace() == Place && ShadeOf(Place, Shade));
	// A press stops it at the press, red while held; the release does not start it again.
	Scene.Press(Center(Place));
	Scene.Paint();
	TestFalse(TEXT("pressed: stopped at the press"), BS::IsRunning());
	TestTrue(TEXT("pressed: red at 45% while held"), ShadeOf(Place, Shade) && IsColor(Shade, Red) && FMath::IsNearlyEqual(Shade.A, .45f, 1.e-4f));
	Scene.Release(Center(Place));
	Scene.Paint();
	TestTrue(TEXT("released on it: not started again, no shade"), !BS::IsRunning() && !ShadeOf(Place, Shade) && SB::StopFlashPlace() == INDEX_NONE);
	Ended(TEXT("a press"));
	// A press that becomes a drag stops it too; the drag moves the slot.
	Begin(TEXT("a drag"));
	Scene.Drag(Center(Place), Center(Empty));
	TestTrue(TEXT("a drag: stopped at the press, the slot moved"), !BS::IsRunning() && SB::Book().Shown(Empty).Kind == EKind::Buffs && SB::Book().Shown(Place).IsEmpty());
	Ended(TEXT("a drag"));
	Scene.Drag(Center(Empty), Center(Place));
	TestTrue(TEXT("dragged back: on its place, not started"), !BS::IsRunning() && SB::Book().Shown(Place).Kind == EKind::Buffs);
	// The slot's key stops it with 0.2 s of red; the key again starts it.
	Begin(TEXT("the key"));
	SB::PressCommandForTests(SB::SlotCommand(Place));
	TestTrue(TEXT("its key: stopped, red at once"), !BS::IsRunning() && SB::StopFlashPlace() == Place && ShadeOf(Place, Shade) && IsColor(Shade, Red));
	SB::SetMacroClockForTests(Now + SB::StopFlashSeconds + .05);
	TestTrue(TEXT("after 0.2 s: no red"), SB::StopFlashPlace() == INDEX_NONE && !ShadeOf(Place, Shade));
	Now += 1.0;
	SB::SetMacroClockForTests(Now);
	Ended(TEXT("the key"));
	SB::PressCommandForTests(SB::SlotCommand(Place));
	TestTrue(TEXT("its key again: started"), BS::IsRunning() && SB::RunningSlotPlace() == Place);
	// Escape stops it, before anything else of the Escape order, and is used up.
	TestTrue(TEXT("Escape: taken"), FPersonalNewInterface::HandleEscape(false));
	Ended(TEXT("Escape"));
	TestTrue(TEXT("Escape: no red flash"), SB::StopFlashPlace() == INDEX_NONE);
	// Clear Slot.
	Begin(TEXT("Clear Slot"));
	SB::PickMenu(false, Place, TEXT("Clear Slot"), TEXT("test"));
	Ended(TEXT("Clear Slot"));
	Fill();
	// A new binding on the slot.
	Begin(TEXT("a new binding"));
	SB::Bind(Place, FSlot::MakeSelf(), TEXT("test"));
	Ended(TEXT("a new binding"));
	Fill();
	// Another slot dropped onto it.
	Begin(TEXT("a slot dropped onto it"));
	SB::SwapPlaces(Other, Place, TEXT("test"));
	Ended(TEXT("a slot dropped onto it"));
	SB::SwapPlaces(Other, Place, TEXT("test"));
	// The slot moved away by a swap.
	Begin(TEXT("moved away"));
	SB::SwapPlaces(Place, Empty, TEXT("test"));
	Ended(TEXT("moved away"));
	SB::SwapPlaces(Empty, Place, TEXT("test"));
	// Close hides the menu and stops it.
	Begin(TEXT("Close"));
	SB::SetMenuShown(false, TEXT("test"));
	Ended(TEXT("Close"));
	SB::SetMenuShown(true, TEXT("test"));
	// Only one at a time: a second Buff Sequence slot's use while one runs is not taken; the first runs on.
	SB::BindBuffs(Other, TEXT("test"));
	SB::Bind(PlaceOf(1, 1), FSlot::MakeSpell(103, TEXT("Spell 103"), 0), TEXT("test"));
	Begin(TEXT("one at a time"));
	TestTrue(TEXT("a second sequence is not taken"), !SB::Use(Other, TEXT("test")) && BS::IsRunning() && BS::RunPlace() == Place);
	BS::Stop(TEXT("test"));
	TestEqual(TEXT("no notice on any start, end or stop"), F.Notices.Num(), 0);
	SB::SetWorldForTests({});
	return true;
}

// Autocast of a Buff Sequence: the menu row, the mark green in magic mode with a caster held and red otherwise, kept with the slot;
// nothing looked at while no slot has it, and one look a second; a full set up is not cast; only the spells under 5 minutes or missing
// are cast, in the run's order; the same or a stronger buff counts as up, a weaker one does not, one with no end is never due; the
// 20 minute limit when idle and each part of idle; the waits (red, a fight by each of its four causes and its 10 seconds, a macro, a use
// under way, a vendor, trade or salvage window, the menu closed); the 60 second holds; a use by hand casts the whole sequence.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffAutocastTest, "ACE.Personal.UI.ShortcutBars.AutoBuffAutocast",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffAutocastTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	namespace AU = PersonalUIShortcutAuto;
	namespace CW = PersonalCreatureWatch;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffAutocast"));
	RecordCalls(F);
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	BS::SetSpellSourceForTests(&BuffTestSpell);
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	constexpr int32 Caster = 0x80000500, Monster = 0x70000001;
	CW::Reset();
	CW::SetClockForTests([&Now] { return Now; });
	CW::SetPlayerGuidForTests(Player);
	CW::SetHelpfulSpellForTests([](int32 Id) { return Id < 200; });
	CW::SetObjectSourceForTests([Monster](int32 Guid, FACEWorldObject& Out)
	{
		Out = FACEWorldObject();
		Out.Guid = Guid;
		Out.ItemType = ACEItemType::Creature;
		Out.ObjectDescriptionFlags = ACEObjectDescFlag::Attackable;
		return Guid == Monster;
	});
	ON_SCOPE_EXIT
	{
		SB::SetMacroClockForTests({});
		CW::Reset();
		CW::SetClockForTests(nullptr);
		CW::SetPlayerGuidForTests(0);
		CW::SetHelpfulSpellForTests(nullptr);
		CW::SetObjectSourceForTests(nullptr);
	};
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 102, 103, 201};
	W.HeldCaster = Caster;
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const int32 Place = PlaceOf(1, 0);
	SB::BindBuffs(Place, TEXT("test"));
	for (int32 I = 0; I < 3; ++I)
	{
		SB::Bind(PlaceOf(1, 1 + I), FSlot::MakeSpell(101 + I, FString::Printf(TEXT("Spell %d"), 101 + I), 0), TEXT("test"));
	}
	SB::Bind(PlaceOf(1, 4), FSlot::MakeSpell(201, TEXT("Spell 201"), 0), TEXT("test"));
	// The facts: the three buffs up for an hour.
	BS::FFacts Facts;
	auto Up = [&Facts](double Left1, double Left2, double Left3)
	{
		Facts.Enchantments.Reset();
		const double Left[3] = {Left1, Left2, Left3};
		for (int32 I = 0; I < 3; ++I)
		{
			if (Left[I] != 0.0)
			{
				Facts.Enchantments.Add({1 + I, 100, Left[I]});
			}
		}
	};
	Up(3600.0, 3600.0, 3600.0);
	BS::SetFactsSourceForTests([&Facts] { return Facts; });
	// One look after By seconds, then the sequence's tick: what was sent.
	auto Look = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		BS::Advance(W, Now);
		return F.Calls;
	};
	// The run answered to its end with no error.
	auto Finish = [&]
	{
		for (int32 I = 0; I < 8 && BS::IsRunning(); ++I)
		{
			BS::Answer(0, Now);
			BS::Advance(W, Now);
		}
	};
	const TArray<FString> None;

	// The menu row and the switch; nothing is looked at while no slot has it.
	TestEqual(TEXT("the slot's menu: Edit Macro... first (automation build B), Autocast after the others"), SB::MenuItems(false, Place),
		TArray<FString>({TEXT("Edit Macro..."), TEXT("Set Key..."), TEXT("Clear Slot"), TEXT("Autocast"), TEXT("Buff While Idle")}));
	TestEqual(TEXT("a spell slot's menu: Examine and the three"), SB::MenuItems(false, PlaceOf(1, 1)).Num(), 4);
	bool bOn = true;
	TestTrue(TEXT("Autocast: off at first"), SB::MenuRowSwitch(Place, TEXT("Autocast"), bOn) && !bOn && !SB::EssenceMarksAt(Place).Any());
	Up(0.0, 0.0, 0.0);
	TestTrue(TEXT("off: nothing cast with no buff up, and nothing looked at"), Look(5.0) == None && Look(5.0) == None && BS::NumLooks() == 0);
	Up(3600.0, 3600.0, 3600.0);
	SB::PickMenu(false, Place, TEXT("Autocast"), TEXT("test"));
	TestTrue(TEXT("a click switches it on"), SB::MenuRowSwitch(Place, TEXT("Autocast"), bOn) && bOn && SB::Book().Shown(Place).bAutocast);
	FString Text;
	FFileHelper::LoadFileToString(Text, *SB::FilePath());
	TestTrue(TEXT("kept with the slot in the character's file"), Text.Contains(TEXT("\"autocast\"")));
	SB::SetCharacterForTests(Server, Player);
	TestTrue(TEXT("read again: on"), SB::Book().Shown(Place).Kind == EKind::Buffs && SB::Book().Shown(Place).bAutocast);
	// The mark: green in magic mode with a caster held, red otherwise.
	SB::SetWorldForTests(W);
	TestTrue(TEXT("magic mode with a caster: the green arrow"), SB::EssenceMarksAt(Place).bCast && !SB::EssenceMarksAt(Place).bPaused && !SB::EssenceMarksAt(Place).bFill);
	// A full set up: nothing is cast; one look a second.
	const int32 LooksBefore = BS::NumLooks();
	TestEqual(TEXT("a full set up: nothing"), Look(2.0), None);
	TestEqual(TEXT("again within the second: no second look"), Look(0.2), None);
	TestEqual(TEXT("one look"), BS::NumLooks(), LooksBefore + 1);
	TestFalse(TEXT("not started"), BS::IsRunning());
	// One buff under 5 minutes: that spell and no other.
	Up(3600.0, 299.0, 3600.0);
	TestEqual(TEXT("one under 5 minutes: that spell"), Look(2.0), TArray<FString>({TEXT("cast 102")}));
	TestEqual(TEXT("the count is of the spells it casts"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 1")));
	TestEqual(TEXT("its slot shows it as a run by hand"), SB::RunningSlotPlace(), Place);
	Finish();
	TestTrue(TEXT("ended after the one"), !BS::IsRunning() && BS::NumCast() == 1);
	Up(3600.0, 3600.0, 3600.0);
	TestEqual(TEXT("up again: nothing"), Look(2.0), None);
	// 5 minutes exactly is not under the limit; a missing one and one under it are cast in the run's order.
	Now += 100.0;
	Up(300.0, 3600.0, 3600.0);
	TestEqual(TEXT("5 minutes left: not yet"), Look(2.0), None);
	Up(120.0, 3600.0, 0.0);
	TestEqual(TEXT("one under and one missing: the first of them"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	TestEqual(TEXT("two to cast"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 2")));
	BS::Answer(0, Now);
	F.Calls.Reset();
	BS::Advance(W, Now);
	TestEqual(TEXT("then the missing one"), F.Calls, TArray<FString>({TEXT("cast 103")}));
	Finish();
	Now += 100.0;
	// The same or a stronger buff counts as up; a weaker one does not; one with no end is never due; another category does not count.
	Facts.Enchantments = {{1, 250, 3600.0}, {2, 100, 3600.0}, {3, 100, -1.0}};
	TestEqual(TEXT("a stronger buff and one with no end: up"), Look(2.0), None);
	Facts.Enchantments = {{1, 50, 3600.0}, {2, 100, 3600.0}, {3, 100, -1.0}, {7, 400, 3600.0}};
	TestEqual(TEXT("a weaker buff: cast"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	Finish();
	Now += 100.0;
	Facts.Enchantments = {{1, 100, 100.0}, {1, 300, 3600.0}, {2, 100, 3600.0}, {3, 100, 3600.0}};
	TestEqual(TEXT("its own under the limit but a stronger one up: nothing"), Look(2.0), None);
	TestTrue(TEXT("the time left of the best one"), BS::BuffLeft(BuffTestSpell(101), Facts.Enchantments) == 3600.0 && BS::BuffLeft(BuffTestSpell(104), Facts.Enchantments) < 0.0);
	// Idle, with Buff While Idle on (its own test is BuffIdle): the limit is 20 minutes. Each part: standing still, no fight for 30 s, green.
	SB::SetBuffsIdle(0, Place, true, TEXT("test"));
	Up(3600.0, 1199.0, 1201.0);
	Facts.bStill = false;
	TestEqual(TEXT("moving: 5 minutes, nothing"), Look(2.0), None);
	Facts.bStill = true;
	Facts.HitAt = Now - 20.0;
	TestEqual(TEXT("a fight 20 s ago: not idle, nothing"), Look(2.0), None);
	TestFalse(TEXT("not idle"), BS::IsIdle(W, Facts, Now));
	Facts.HitAt = Now - 31.0;
	TestTrue(TEXT("idle"), BS::IsIdle(W, Facts, Now));
	TestEqual(TEXT("idle: the one under 20 minutes, not the one over"), Look(2.0), TArray<FString>({TEXT("cast 102")}));
	Finish();
	Now += 100.0;
	Facts.HitAt = -1.e9;
	Facts.bStill = false;
	SB::SetBuffsIdle(0, Place, false, TEXT("test"));
	// Automation build B: melee and missile mode with a caster held are green; the way to the run begins with peace mode (its own test is
	// CasterRun). Red: magic or peace mode with no caster held and none of its Casting Items carried; nothing is cast or sent then.
	// Peace mode with a caster held is green (step A; its own test is BuffPeace).
	Up(0.0, 0.0, 0.0);
	for (const int32 Mode : {int32(ACECombatMode::Melee), int32(ACECombatMode::Missile)})
	{
		W.ConfirmedMode = Mode;
		TestEqual(FString::Printf(TEXT("mode %d: peace mode asked first"), Mode), Look(2.0), TArray<FString>({FString::Printf(TEXT("mode %d"), int32(ACECombatMode::NonCombat))}));
		TestTrue(TEXT("the green arrow; on the way to the run"), SB::EssenceMarksAt(Place).bCast && !SB::EssenceMarksAt(Place).bPaused && BS::IsPreparing());
		// Stopped on the way: back to the mode, nothing else sent.
		BS::Stop(TEXT("test"));
		W.ConfirmedMode = int32(ACECombatMode::NonCombat);
		BS::AdvanceMode(W, Now);
		W.ConfirmedMode = Mode;
		BS::AdvanceMode(W, Now);
		TestFalse(TEXT("back in the mode: nothing under way"), BS::HasModeWork());
		Now += 100.0;
	}
	for (const int32 Mode : {int32(ACECombatMode::Magic), int32(ACECombatMode::NonCombat)})
	{
		W.ConfirmedMode = Mode;
		W.HeldCaster = 0;
		// Automation build B: the mode is one to cast from; the slot has no caster, so it is passed over (red).
		TestTrue(FString::Printf(TEXT("mode %d, no caster: nothing, red"), Mode), Look(2.0) == None && SB::EssenceMarksAt(Place).bPaused && !SB::EssenceMarksAt(Place).bCast
			&& !BS::HasModeWork());
		W.HeldCaster = Caster;
	}
	W.ConfirmedMode = int32(ACECombatMode::Magic);
	// A fight, by each of its four causes: it waits 10 seconds from the last event, then starts.
	auto FightCase = [&](const TCHAR* What)
	{
		TestTrue(FString::Printf(TEXT("%s: a fight, it waits"), What), Look(1.0) == None && BS::AutoWait(W, Facts, Now) == BS::EWait::Fight && !BS::IsRunning());
		TestEqual(FString::Printf(TEXT("%s: 9 s after: still waiting"), What), Look(8.0), None);
		TestEqual(FString::Printf(TEXT("%s: 10 s after: it starts"), What), Look(1.5), TArray<FString>({TEXT("cast 101")}));
		BS::Stop(TEXT("test"));
		Now += 100.0;
	};
	TestTrue(TEXT("a melee attack sent at a monster"), CW::OnAttack(Monster, CW::EAttack::Melee, 0));
	Facts.OwnAttackAt = CW::LastAttackAt();
	FightCase(TEXT("the character attacked"));
	TestTrue(TEXT("a war spell cast at a monster"), CW::OnAttack(Monster, CW::EAttack::Spell, 201) && CW::LastAttackAt() == Now);
	TestFalse(TEXT("a helpful spell at it is no attack"), CW::OnAttack(Monster, CW::EAttack::Spell, 101));
	Facts.OwnAttackAt = CW::LastAttackAt();
	FightCase(TEXT("the character cast"));
	Facts.OwnAttackAt = -1.e9;
	Facts.HitAt = Now;
	FightCase(TEXT("a creature hit the character"));
	Facts.HitAt = -1.e9;
	BS::FightHeard(TEXT("You cast Strength Self I on yourself"), Now);
	TestTrue(TEXT("an own cast's line is no fight"), BS::AutoWait(W, Facts, Now) == BS::EWait::None);
	BS::FightHeard(TEXT("You resist the spell cast by Drudge Skulker"), Now);
	FightCase(TEXT("a creature cast at the character"));
	// A buff that runs out during a fight is cast when the fight is over, not before.
	Up(3600.0, 3600.0, 3600.0);
	Facts.HitAt = Now;
	Look(1.0);
	Up(3600.0, 0.0, 3600.0);
	TestEqual(TEXT("run out during the fight: held"), Look(5.0), None);
	TestEqual(TEXT("the fight over: cast"), Look(5.0), TArray<FString>({TEXT("cast 102")}));
	Finish();
	Now += 100.0;
	Facts.HitAt = -1.e9;
	Up(0.0, 3600.0, 3600.0);
	// A macro runs: it waits, and starts when the macro has ended.
	SB::Bind(PlaceOf(0, 0), FSlot::MakeMacro(TEXT("Test"), MainPackIcon, TEXT("/wait 60000\n/loc"), 0), TEXT("test"));
	SB::Use(PlaceOf(0, 0), TEXT("test"));
	TestTrue(TEXT("a macro runs: it waits"), SB::IsMacroRunning() && Look(2.0) == None && BS::AutoWait(W, Facts, Now) == BS::EWait::Running);
	SB::StopMacro(TEXT("test"));
	TestEqual(TEXT("the macro ended: it starts"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	BS::Stop(TEXT("test"));
	// A use or a cast under way; a vendor, trade or salvage window.
	W.bBusy = true;
	TestTrue(TEXT("a use under way: it waits"), Look(2.0) == None && BS::AutoWait(W, Facts, Now) == BS::EWait::UseUnderWay);
	W.bBusy = false;
	Facts.bUseUnderWay = true;
	TestTrue(TEXT("a cast under way: it waits"), Look(2.0) == None && BS::AutoWait(W, Facts, Now) == BS::EWait::UseUnderWay);
	Facts.bUseUnderWay = false;
	Facts.bShopOpen = true;
	TestTrue(TEXT("a vendor, trade or salvage window: it waits"), Look(2.0) == None && BS::AutoWait(W, Facts, Now) == BS::EWait::Shop);
	Facts.bShopOpen = false;
	// The menu closed: nothing. Shown again: it starts.
	SB::SetMenuShown(false, TEXT("test"));
	TestEqual(TEXT("the menu closed: nothing"), Look(5.0), None);
	SB::SetMenuShown(true, TEXT("test"));
	TestEqual(TEXT("shown again: it starts"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	// A run that casts none of its spells: not tried again for 60 seconds.
	BS::Answer(BS::ErrorMana, Now);
	TestTrue(TEXT("none cast: held back 60 s"), !BS::IsRunning() && FMath::IsNearlyEqual(BS::HoldLeft(0, Place, Now), BS::HoldSeconds, .001));
	TestEqual(TEXT("30 s later: not tried"), Look(30.0), None);
	TestEqual(TEXT("59 s later: not tried"), Look(29.0), None);
	TestEqual(TEXT("60 s later: tried again"), Look(1.5), TArray<FString>({TEXT("cast 101")}));
	// A stop by the player (the slot's key) holds it back 60 seconds.
	SB::PressCommandForTests(SB::SlotCommand(Place));
	TestTrue(TEXT("stopped by its key: held back 60 s"), !BS::IsRunning() && FMath::IsNearlyEqual(BS::HoldLeft(0, Place, Now), BS::HoldSeconds, .001));
	TestEqual(TEXT("not started again at once"), Look(2.0), None);
	TestEqual(TEXT("nor after 50 s"), Look(50.0), None);
	TestEqual(TEXT("after 60 s: started"), Look(9.0), TArray<FString>({TEXT("cast 101")}));
	Finish();
	Now += 100.0;
	// Auto Buff fixes (gvbz, 2026-12-13): a use by hand casts the whole run, the buffs up or not; Autocast only what is due.
	Up(3600.0, 3600.0, 3600.0);
	SB::SetWorldForTests(W);
	TestTrue(TEXT("by hand with all up: the whole run"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 3"));
	BS::Stop(TEXT("test"));
	Up(3600.0, 100.0, 3600.0);
	SB::SetWorldForTests(W);
	TestTrue(TEXT("by hand with one due: still the whole run"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 3"));
	BS::Stop(TEXT("test"));
	// Step A (gvbz, 2026-12-06): one Buff Sequence slot with Autocast per character, on any page: page 3's row is not available while
	// page 1's slot has it; an essence's Autocast is another kind and leaves it on.
	SB::SetPage(2, TEXT("test"));
	SB::BindBuffs(PlaceOf(0, 0), TEXT("test"));
	SB::Bind(PlaceOf(0, 1), FSlot::MakeSpell(103, TEXT("Spell 103"), 0), TEXT("test"));
	SB::PickMenu(false, PlaceOf(0, 0), TEXT("Autocast"), TEXT("test"));
	TestTrue(TEXT("page 3's slot: Autocast not available, a click does nothing"), !SB::MenuRowEnabled(PlaceOf(0, 0), TEXT("Autocast"))
		&& !SB::Book().At(2, PlaceOf(0, 0)).bAutocast && SB::IsAutocastTaken(2, PlaceOf(0, 0)));
	W.Inventory.Add(Item(0x80000400, TEXT("Moderate Mana Essence"), 48972));
	W.Inventory.Last().CooldownId = AU::EssenceCooldown;
	// The essence itself waits here (its pet is out): only the sequences' casts are counted below.
	W.bPetOut = true;
	SB::SetWorldForTests(W);
	// Plan 51: the essence's Autocast is a Summon slot's.
	BindSummon(2, PlaceOf(0, 5), W, {int32(0x80000400)});
	SB::SetEssenceRow(2, PlaceOf(0, 5), true, true, TEXT("test"));
	TestTrue(TEXT("one Auto Buff slot and a Summon slot have Autocast"), SB::Book().At(0, Place).bAutocast && !SB::Book().At(2, PlaceOf(0, 0)).bAutocast
		&& SB::Book().At(2, PlaceOf(0, 5)).bAutocast);
	SB::SetPage(0, TEXT("test"));
	Up(3600.0, 3600.0, 0.0);
	Now += 100.0;
	TestEqual(TEXT("due: the slot that has it"), Look(2.0), TArray<FString>({TEXT("cast 103")}));
	TestTrue(TEXT("page 1's slot runs"), BS::RunPage() == 0 && BS::RunPlace() == Place);
	Finish();
	// Off on page 1: page 3's row is available; on there, page 1's is not. The slot of page 3 casts while page 1 is shown.
	SB::SetBuffsAutocast(0, Place, false, TEXT("test"));
	TestFalse(TEXT("off on page 1: page 3's row available"), SB::IsAutocastTaken(2, PlaceOf(0, 0)));
	SB::SetPage(2, TEXT("test"));
	TestTrue(TEXT("available in its menu"), SB::MenuRowEnabled(PlaceOf(0, 0), TEXT("Autocast")));
	SB::PickMenu(false, PlaceOf(0, 0), TEXT("Autocast"), TEXT("test"));
	SB::SetPage(0, TEXT("test"));
	TestTrue(TEXT("on on page 3; page 1's row not available now"), SB::Book().At(2, PlaceOf(0, 0)).bAutocast && !SB::MenuRowEnabled(Place, TEXT("Autocast")));
	Now += 100.0;
	TestEqual(TEXT("the slot on page 3, page 1 shown"), Look(2.0), TArray<FString>({TEXT("cast 103")}));
	TestTrue(TEXT("page 3's slot runs; nothing shows it on page 1"), BS::RunPage() == 2 && SB::RunningSlotPlace() == INDEX_NONE);
	BS::Stop(TEXT("test"));
	SB::SetWorldForTests({});
	return true;
}

// Kill fix (gvbz, 2026-12-13): a run started by Autocast takes every spell of the series due within 5 more minutes. A series of five whose
// spells come under 5 minutes 2 s apart gives one run of five, not five runs; a spell with 30 minutes left is not taken; a press still takes
// the whole series; with Buff While Idle, the two numbers are 20 and 25 minutes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffOneRunTest, "ACE.Personal.UI.ShortcutBars.AutoBuffOneRun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffOneRunTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	namespace CW = PersonalCreatureWatch;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffOneRun"));
	RecordCalls(F);
	BS::SetSpellSourceForTests(&BuffTestSpell);
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	CW::Reset();
	CW::SetClockForTests([&Now] { return Now; });
	CW::SetPlayerGuidForTests(Player);
	ON_SCOPE_EXIT
	{
		SB::SetMacroClockForTests({});
		CW::Reset();
		CW::SetClockForTests(nullptr);
		CW::SetPlayerGuidForTests(0);
	};
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 102, 103, 104, 105};
	W.HeldCaster = 0x80000500;
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const int32 Place = PlaceOf(1, 0);
	SB::BindBuffs(Place, TEXT("test"));
	for (int32 I = 0; I < 5; ++I)
	{
		SB::Bind(PlaceOf(1, 1 + I), FSlot::MakeSpell(101 + I, FString::Printf(TEXT("Spell %d"), 101 + I), 0), TEXT("test"));
	}
	SB::SetBuffsAutocast(0, Place, true, TEXT("test"));
	BS::FFacts Facts;
	Facts.HitAt = -1.e9;
	Facts.OwnAttackAt = -1.e9;
	// The five buffs' seconds left, spells 101 to 105.
	auto Up = [&Facts](std::initializer_list<double> Left)
	{
		Facts.Enchantments.Reset();
		int32 I = 0;
		for (const double L : Left)
		{
			++I;
			if (L != 0.0)
			{
				Facts.Enchantments.Add({I, 100, L});
			}
		}
	};
	BS::SetFactsSourceForTests([&Facts] { return Facts; });
	auto Look = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		BS::Advance(W, Now);
		return F.Calls;
	};
	auto Finish = [&]
	{
		for (int32 I = 0; I < 8 && BS::IsRunning(); ++I)
		{
			BS::Answer(0, Now);
			BS::Advance(W, Now);
		}
	};
	const TArray<FString> None;
	TestEqual(TEXT("the run's limit: 10 minutes"), BS::LimitSeconds + BS::AheadSeconds, 600.0);
	TestEqual(TEXT("with Buff While Idle: 25 minutes"), BS::IdleLimitSeconds + BS::AheadSeconds, 1500.0);

	// A series cast in one pass, 2 s apart: none under 5 minutes yet, then the first comes under it: one run of all five.
	Up({310.0, 312.0, 314.0, 316.0, 318.0});
	TestEqual(TEXT("none under 5 minutes: nothing"), Look(2.0), None);
	Up({299.0, 301.0, 303.0, 305.0, 307.0});
	TestEqual(TEXT("the first under 5 minutes: the run begins with it"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	TestEqual(TEXT("one run of the five"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 5")));
	Finish();
	TestTrue(TEXT("all five cast in that run"), !BS::IsRunning() && BS::NumCast() == 5);
	Up({3600.0, 3600.0, 3600.0, 3600.0, 3600.0});
	TestEqual(TEXT("then no second run"), Look(2.0), None);
	Now += 100.0;

	// A spell with 30 minutes left is not taken; one with 9 minutes is.
	Up({299.0, 540.0, 1800.0, 3600.0, 0.0});
	TestEqual(TEXT("due: the run begins"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	TestEqual(TEXT("under 10 minutes and missing taken, 30 and 60 minutes not"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 3")));
	F.Calls.Reset();
	BS::Answer(0, Now);
	BS::Advance(W, Now);
	BS::Answer(0, Now);
	BS::Advance(W, Now);
	TestEqual(TEXT("in the run's order: 102, then 105"), F.Calls, TArray<FString>({TEXT("cast 102"), TEXT("cast 105")}));
	Finish();
	Now += 100.0;

	// Nothing under 5 minutes: nothing, though some are under 10.
	Up({301.0, 540.0, 560.0, 580.0, 590.0});
	TestEqual(TEXT("none under 5 minutes, all under 10: nothing"), Look(2.0), None);
	Now += 100.0;

	// A press casts the whole series, as built.
	Up({3600.0, 3600.0, 3600.0, 3600.0, 3600.0});
	SB::SetWorldForTests(W);
	TestTrue(TEXT("a press: the whole series"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 5"));
	BS::Stop(TEXT("test"));
	Now += 100.0;

	// Buff While Idle, idle: due under 20 minutes, taken under 25.
	SB::SetBuffsIdle(0, Place, true, TEXT("test"));
	Facts.bStill = true;
	Up({1201.0, 1490.0, 1510.0, 3600.0, 3600.0});
	TestEqual(TEXT("idle, none under 20 minutes: nothing"), Look(2.0), None);
	Up({1199.0, 1490.0, 1510.0, 3600.0, 3600.0});
	TestEqual(TEXT("idle, one under 20 minutes: the run begins"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	TestEqual(TEXT("idle: the one under 25 minutes taken, not the one over"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 2")));
	BS::Stop(TEXT("test"));
	Now += 100.0;
	// Not idle (moving): 5 and 10 minutes.
	Facts.bStill = false;
	Up({299.0, 590.0, 610.0, 3600.0, 3600.0});
	TestEqual(TEXT("moving: the run begins"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	TestEqual(TEXT("moving: 5 and 10 minutes"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 2")));
	BS::Stop(TEXT("test"));
	SB::SetWorldForTests({});
	return true;
}

// Automation build 3 changes: Buff While Idle, the second row of a Buff Sequence slot's menu, under Autocast: off at first; not available
// and not switched while Autocast is off; switched by a click while it is on; turned off with Autocast; kept per character with the
// slot; its mark with and without the arrow's green. The 20 minute limit while idle only for a slot that has it on: a slot with Autocast
// alone uses 5 minutes, idle or not.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffIdleTest, "ACE.Personal.UI.ShortcutBars.AutoBuffIdle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffIdleTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffIdle"));
	RecordCalls(F);
	BS::SetSpellSourceForTests(&BuffTestSpell);
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 102};
	W.HeldCaster = 0x80000500;
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const int32 Place = PlaceOf(1, 0), Other = PlaceOf(2, 0);
	SB::BindBuffs(Place, TEXT("test"));
	SB::Bind(PlaceOf(1, 1), FSlot::MakeSpell(101, TEXT("Spell 101"), 0), TEXT("test"));
	SB::BindBuffs(Other, TEXT("test"));
	SB::Bind(PlaceOf(2, 1), FSlot::MakeSpell(102, TEXT("Spell 102"), 0), TEXT("test"));
	const FString Row = BS::IdleRow;
	TestEqual(TEXT("the row's words"), Row, FString(TEXT("Buff While Idle")));
	// The menu: the row under Autocast; with Autocast off it is off, not available, and a click or the switch does nothing.
	const TArray<FString> Items = SB::MenuItems(false, Place);
	TestTrue(TEXT("the second row, under Autocast"), Items.Num() == 5 && Items[3] == TEXT("Autocast") && Items[4] == Row);
	bool bOn = true;
	TestTrue(TEXT("off at first, a row with a check"), SB::MenuRowSwitch(Place, Row, bOn) && !bOn);
	TestTrue(TEXT("Autocast off: not available; the other rows are"), !SB::MenuRowEnabled(Place, Row) && SB::MenuRowEnabled(Place, TEXT("Autocast")) && SB::MenuRowEnabled(Place, TEXT("Set Key...")));
	SB::PickMenu(false, Place, Row, TEXT("test"));
	TestTrue(TEXT("Autocast off: a click does nothing, nor the switch"), !SB::Book().Shown(Place).bIdle && !SB::SetBuffsIdle(0, Place, true, TEXT("test")) && !SB::Book().Shown(Place).bIdle
		&& !SB::EssenceMarksAt(Place).Any());
	TestFalse(TEXT("a spell slot has no such row"), SB::MenuItems(false, PlaceOf(1, 1)).Contains(Row));
	// Autocast on: available, off; a click turns it on, with the check and the mark; another click turns it off.
	SB::PickMenu(false, Place, TEXT("Autocast"), TEXT("test"));
	TestTrue(TEXT("Autocast on: available, still off"), SB::MenuRowEnabled(Place, Row) && SB::MenuRowSwitch(Place, Row, bOn) && !bOn && !SB::EssenceMarksAt(Place).bIdle);
	SB::PickMenu(false, Place, Row, TEXT("test"));
	TestTrue(TEXT("a click turns it on: the check"), SB::MenuRowSwitch(Place, Row, bOn) && bOn && SB::Book().Shown(Place).bIdle);
	TestTrue(TEXT("the mark with the green arrow"), SB::EssenceMarksAt(Place).bIdle && SB::EssenceMarksAt(Place).bCast && !SB::EssenceMarksAt(Place).bFill);
	// Kept per character with the slot.
	FString Text;
	FFileHelper::LoadFileToString(Text, *SB::FilePath());
	TestTrue(TEXT("in the character's file"), Text.Contains(TEXT("\"idle\"")));
	FBook Back;
	FString Error;
	TestTrue(TEXT("the file's form keeps it"), FromJson(ToJson(SB::Book()), Back, Error) && Back == SB::Book() && Back.Shown(Place).bIdle && !Back.Shown(Other).bIdle);
	SB::SetCharacterForTests(Server, Player + 7);
	TestTrue(TEXT("another character: none"), SB::Book().Shown(Place).IsEmpty());
	SB::SetCharacterForTests(Server, Player);
	TestTrue(TEXT("read again: on"), SB::Book().Shown(Place).bAutocast && SB::Book().Shown(Place).bIdle);
	// A file with the row but no Autocast reads as off.
	{
		const TSharedRef<FJsonObject> Json = ToJson(SB::Book());
		for (const TSharedPtr<FJsonValue>& PV : Json->GetArrayField(TEXT("pages")))
		{
			for (const TSharedPtr<FJsonValue>& SV : PV->AsObject()->GetArrayField(TEXT("slots")))
			{
				SV->AsObject()->RemoveField(TEXT("autocast"));
			}
		}
		TestTrue(TEXT("idle without autocast in a file: off"), FromJson(Json, Back, Error) && !Back.Shown(Place).bIdle && !Back.Shown(Place).bAutocast);
	}
	// With no caster to use the arrow is red and the figure stays (automation build B: melee mode with a caster is green now).
	const int32 HeldBefore = W.HeldCaster;
	W.HeldCaster = 0;
	SB::SetWorldForTests(W);
	SB::RunPassForTests();
	TestTrue(TEXT("no caster: the red arrow, the figure still"), SB::EssenceMarksAt(Place).bIdle && SB::EssenceMarksAt(Place).bPaused && !SB::EssenceMarksAt(Place).bCast);
	W.HeldCaster = HeldBefore;
	SB::SetWorldForTests(W);
	// The limit: Buff While Idle on, then Autocast alone, on the same slot (step A: the other slot cannot have Autocast too). Idle, the
	// buffs between 5 and 20 minutes.
	TestFalse(TEXT("step A: the other slot's Autocast is refused"), SB::SetBuffsAutocast(0, Other, true, TEXT("test")) || SB::Book().Shown(Other).bAutocast);
	BS::FFacts Facts;
	Facts.bStill = true;
	BS::SetFactsSourceForTests([&Facts] { return Facts; });
	auto Look = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		BS::Advance(W, Now);
		return F.Calls;
	};
	auto Finish = [&]
	{
		for (int32 I = 0; I < 8 && BS::IsRunning(); ++I)
		{
			BS::Answer(0, Now);
			BS::Advance(W, Now);
		}
	};
	const TArray<FString> None;
	Facts.Enchantments = {{1, 100, 600.0}, {2, 100, 600.0}};
	TestTrue(TEXT("idle"), BS::IsIdle(W, Facts, Now));
	TestEqual(TEXT("idle, 10 minutes left: the slot with Buff While Idle casts"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	TestTrue(TEXT("its slot runs"), BS::RunPage() == 0 && BS::RunPlace() == Place);
	Finish();
	Now += 100.0;
	// Not idle (moving): 5 minutes with the row on too.
	Facts.bStill = false;
	TestEqual(TEXT("moving: 5 minutes with the row on"), Look(2.0), None);
	Facts.bStill = true;
	SB::SetBuffsIdle(0, Place, false, TEXT("test"));
	TestEqual(TEXT("Autocast alone: nothing at 10 minutes, though idle"), Look(2.0), None);
	Facts.Enchantments = {{1, 100, 299.0}, {2, 100, 600.0}};
	TestEqual(TEXT("Autocast alone: cast under 5 minutes"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	Finish();
	Now += 100.0;
	Facts.Enchantments = {{1, 100, 600.0}, {2, 100, 600.0}};
	SB::SetBuffsIdle(0, Place, true, TEXT("test"));
	// Turned off by its row: 5 minutes while idle.
	SB::PickMenu(false, Place, Row, TEXT("test"));
	TestTrue(TEXT("a click turns it off; Autocast stays"), !SB::Book().Shown(Place).bIdle && SB::Book().Shown(Place).bAutocast && !SB::EssenceMarksAt(Place).bIdle);
	TestEqual(TEXT("off: nothing at 10 minutes while idle"), Look(2.0), None);
	// Turning Autocast off turns it off; Autocast on again leaves it off.
	SB::SetBuffsIdle(0, Place, true, TEXT("test"));
	SB::PickMenu(false, Place, TEXT("Autocast"), TEXT("test"));
	TestTrue(TEXT("Autocast off: Buff While Idle off, no mark, not available"), !SB::Book().Shown(Place).bAutocast && !SB::Book().Shown(Place).bIdle && !SB::EssenceMarksAt(Place).Any()
		&& !SB::MenuRowEnabled(Place, Row));
	FFileHelper::LoadFileToString(Text, *SB::FilePath());
	TestFalse(TEXT("gone from the file"), Text.Contains(TEXT("\"idle\"")));
	SB::PickMenu(false, Place, TEXT("Autocast"), TEXT("test"));
	TestTrue(TEXT("Autocast on again: Buff While Idle stays off"), SB::Book().Shown(Place).bAutocast && !SB::Book().Shown(Place).bIdle);
	BS::Stop(TEXT("test"));
	SB::SetWorldForTests({});
	return true;
}

// Automation build 3 changes: the banes and Impenetrability in a sequence. Which spells: an Item Enchantment spell, beneficial, not on
// oneself, of a category the server puts on the worn armor; an item spell that takes one chosen item, a harmful one and one of another
// school are passed over. They are cast with the character as the target, in their place in the run; by hand the whole sequence.
// Autocast: due by the slot's own last cast, on the character's played clock: never cast, due; up, not cast; under the limit, cast
// alone; a cast that failed is not counted; kept in the character's file across a relog; no time passes while logged off; the file is
// written again once in 60 played seconds while one is tracked.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffItemsTest, "ACE.Personal.UI.ShortcutBars.AutoBuffItems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffItemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffItems"));
	RecordCalls(F);
	F.Use.CastOnSelf = [&F](int32 Spell) { F.Calls.Add(FString::Printf(TEXT("cast on self %d"), Spell)); return true; };
	BS::SetSpellSourceForTests(&BuffTestSpell);
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	// The rule.
	TestTrue(TEXT("Impenetrability and a bane: cast on the worn armor, not self buffs"), BuffTestSpell(301).IsArmorBuff() && BuffTestSpell(302).IsArmorBuff() && !BuffTestSpell(301).IsSelfBuff()
		&& BuffTestSpell(301).IsCast());
	TestTrue(TEXT("an item spell for one chosen item, a harmful one, another school, a self buff: not"), !BuffTestSpell(303).IsCast() && !BuffTestSpell(304).IsCast() && !BuffTestSpell(305).IsCast()
		&& !BuffTestSpell(101).IsArmorBuff() && BuffTestSpell(101).IsCast());
	TestTrue(TEXT("the armor's categories"), BS::IsArmorCategory(160) && BS::IsArmorCategory(189) && BS::IsArmorCategory(458) && BS::IsArmorCategory(503) && !BS::IsArmorCategory(159)
		&& !BS::IsArmorCategory(190) && !BS::IsArmorCategory(391) && !BS::IsArmorCategory(152));
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 301, 302, 303, 304, 305};
	W.HeldCaster = 0x80000500;
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const int32 Place = PlaceOf(1, 0);
	SB::BindBuffs(Place, TEXT("test"));
	const int32 Run[] = {101, 303, 301, 304, 305, 302};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Run); ++I)
	{
		SB::Bind(PlaceOf(1, 1 + I), FSlot::MakeSpell(Run[I], FString::Printf(TEXT("Spell %d"), Run[I]), 0), TEXT("test"));
	}
	TestEqual(TEXT("the run: the self buff and the two armor spells in their places, the others passed over"), BS::RunList(SB::Book().At(0, Place), W), TArray<int32>({101, 301, 302}));
	BS::FFacts Facts;
	BS::SetFactsSourceForTests([&Facts] { return Facts; });
	auto Look = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		BS::Advance(W, Now);
		return F.Calls;
	};
	auto Finish = [&]
	{
		for (int32 I = 0; I < 8 && BS::IsRunning(); ++I)
		{
			BS::Answer(0, Now);
			BS::Advance(W, Now);
		}
	};
	const TArray<FString> None;
	const double Played0 = SB::PlayedSeconds();
	// By hand: the whole sequence, the armor spells with the character as the target; each success is kept with the slot.
	F.Calls.Reset();
	TestTrue(TEXT("by hand: started, three to cast"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 3"));
	BS::Advance(W, Now);
	BS::Answer(0, Now);
	BS::Advance(W, Now);
	TestTrue(TEXT("nothing kept before its answer"), SB::Book().ItemEnds.IsEmpty());
	BS::Answer(0, Now);
	BS::Advance(W, Now);
	BS::Answer(0, Now);
	TestEqual(TEXT("by hand: all three in the run's order, the armor spells on the character"), F.Calls, TArray<FString>({TEXT("cast 101"), TEXT("cast on self 301"), TEXT("cast on self 302")}));
	TestTrue(TEXT("ended, three cast"), !BS::IsRunning() && BS::NumCast() == 3);
	TestTrue(TEXT("kept from the first press"), SB::Book().ItemEnds.FindRef(301) == FMath::RoundToDouble(Played0 + 1800.0));
	// Auto Buff fixes (gvbz, 2026-12-13): a press 10 minutes of play later, the self buff up and the two armor spells kept by their own
	// casts: the whole run again, and the armor spells' times kept from this press, so Autocast afterward knows them.
	Facts.Enchantments = {{1, 100, 3600.0}};
	SB::AdvancePlayed(600.0);
	F.Calls.Reset();
	TestTrue(TEXT("pressed again, all up: the whole run"), SB::Use(Place, TEXT("test")) && BS::ProgressText() == TEXT("Buffing: 1 of 3"));
	Finish();
	TestEqual(TEXT("pressed again: all three cast"), F.Calls, TArray<FString>({TEXT("cast 101"), TEXT("cast on self 301"), TEXT("cast on self 302")}));
	const FBook Kept = SB::Book();
	TestTrue(TEXT("kept for the character: both end one duration of played time from the second press"), Kept.ItemEnds.Num() == 2
		&& Kept.ItemEnds.FindRef(301) == FMath::RoundToDouble(Played0 + 600.0 + 1800.0) && Kept.ItemEnds.FindRef(302) == Kept.ItemEnds.FindRef(301));
	TestTrue(TEXT("the time left"), FMath::IsNearlyEqual(BS::ItemLeft(Kept, 301), 1800.0, 1.0) && BS::ItemLeft(Kept, 303) < 0.0);
	FString Text;
	FFileHelper::LoadFileToString(Text, *SB::FilePath());
	TestTrue(TEXT("in the character's file, with the played clock"), Text.Contains(TEXT("\"item_casts\"")) && Text.Contains(TEXT("\"played\"")));
	FBook Back;
	FString Error;
	TestTrue(TEXT("the file's form keeps them"), FromJson(ToJson(SB::Book()), Back, Error) && Back == SB::Book() && Back.ItemEnds.Num() == 2 && Back.Played == SB::PlayedSeconds());
	// Autocast with the item spells up: not cast again, through 25 minutes of play.
	SB::SetBuffsAutocast(0, Place, true, TEXT("test"));
	TestEqual(TEXT("Autocast, all up: nothing"), Look(2.0), None);
	SB::AdvancePlayed(1490.0);
	TestEqual(TEXT("310 s left: nothing"), Look(2.0), None);
	// One brought under the limit: the other was cast again by the sequence since (kept from its own cast).
	SB::NoteItemCast(302, 1800.0);
	SB::AdvancePlayed(20.0);
	TestEqual(TEXT("290 s left on one: that one alone"), Look(2.0), TArray<FString>({TEXT("cast on self 301")}));
	TestEqual(TEXT("one to cast"), BS::ProgressText(), FString(TEXT("Buffing: 1 of 1")));
	// A cast that failed is not counted: it stays due (after the slot's hold).
	const double Before = SB::Book().ItemEnds.FindRef(301);
	BS::Answer(BS::ErrorMana, Now);
	TestTrue(TEXT("a refused cast: not counted"), !BS::IsRunning() && SB::Book().ItemEnds.FindRef(301) == Before);
	TestEqual(TEXT("due again after the hold"), Look(61.0), TArray<FString>({TEXT("cast on self 301")}));
	Finish();
	TestTrue(TEXT("cast: counted from now"), FMath::IsNearlyEqual(BS::ItemLeft(SB::Book(), 301), 1800.0, 1.0));
	Now += 100.0;
	TestEqual(TEXT("up again: nothing"), Look(2.0), None);
	// The shift verb's stand-in reads the item spells' time as less too.
	BS::SetTestShift(1600.0);
	TestTrue(TEXT("shifted: under the limit"), BS::ItemLeft(SB::Book(), 301) < 300.0 && BS::IsItemDue(BuffTestSpell(301), BS::ItemLeft(SB::Book(), 301), BS::LimitSeconds));
	BS::SetTestShift(0.0);
	// The half-duration rule holds for them: with the 20 minute limit a 30 minute spell is due under 15 minutes.
	TestTrue(TEXT("idle limit: due under half its duration"), !BS::IsItemDue(BuffTestSpell(301), 901.0, BS::IdleLimitSeconds) && BS::IsItemDue(BuffTestSpell(301), 899.0, BS::IdleLimitSeconds)
		&& BS::IsItemDue(BuffTestSpell(301), -1.0, BS::LimitSeconds));
	// The played clock is written again once in 60 played seconds while an item spell is tracked.
	SB::AdvancePlayed(59.0);
	FString Text59, Text61;
	FFileHelper::LoadFileToString(Text59, *SB::FilePath());
	SB::AdvancePlayed(2.0);
	FFileHelper::LoadFileToString(Text61, *SB::FilePath());
	TestTrue(TEXT("59 played seconds: the file as it was; 61: written again"), Text59 != Text61 && Text61.Contains(TEXT("\"played\"")));
	// A relog with everything up: the file read again holds the casts and the clock; nothing is cast, however long the character was away.
	const double PlayedBefore = SB::PlayedSeconds();
	const FBook BeforeRelog = SB::Book();
	SB::SetCharacterForTests(Server, Player + 7);
	TestTrue(TEXT("another character: its own book, record and clock"), SB::Book().Shown(Place).IsEmpty() && SB::Book().ItemEnds.IsEmpty() && SB::PlayedSeconds() == 0.0);
	SB::SetCharacterForTests(Server, Player);
	TestTrue(TEXT("read again: the casts and the played clock"), SB::Book() == BeforeRelog && SB::Book().ItemEnds.Num() == 2 && FMath::IsNearlyEqual(SB::PlayedSeconds(), PlayedBefore, .001));
	TestEqual(TEXT("after a relog a day later: nothing"), Look(86400.0), None);
	// Second changes: the record is the character's, shared by every Buff Sequence slot: another slot with the same bane after it does
	// not cast it while it is up, and casts it when it is under the limit; the record outlives the slot that made it.
	const int32 Other = PlaceOf(2, 0);
	SB::BindBuffs(Other, TEXT("test"));
	SB::Bind(PlaceOf(2, 1), FSlot::MakeSpell(302, TEXT("Spell 302"), 0), TEXT("test"));
	// Step A: one Buff Sequence slot with Autocast: off on the first, on on the other.
	SB::SetBuffsAutocast(0, Place, false, TEXT("test"));
	SB::SetBuffsAutocast(0, Other, true, TEXT("test"));
	Now += 100.0;
	TestEqual(TEXT("cast by another slot and up: not cast by this one"), Look(2.0), None);
	SB::Clear(Place, TEXT("test"));
	TestTrue(TEXT("the first slot cleared: the record stays"), SB::Book().ItemEnds.Num() == 2 && BS::ItemLeft(SB::Book(), 302) > 300.0);
	TestEqual(TEXT("still up for the other slot"), Look(2.0), None);
	SB::NoteItemCast(302, 200.0);
	TestEqual(TEXT("under the limit: the other slot casts it"), Look(2.0), TArray<FString>({TEXT("cast on self 302")}));
	TestTrue(TEXT("its slot runs"), BS::RunPlace() == Other);
	Finish();
	TestTrue(TEXT("counted for the character from that cast"), FMath::IsNearlyEqual(BS::ItemLeft(SB::Book(), 302), 1800.0, 1.0));
	// A record in a slot's entry (a file from before the second changes) is taken over, the later end of a spell kept twice; written
	// again it is the character's alone.
	{
		const TSharedRef<FJsonObject> Old = ToJson(SB::Book());
		Old->RemoveField(TEXT("item_casts"));
		auto Cast = [](int32 Spell, double Ends)
		{
			const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
			C->SetNumberField(TEXT("spell"), Spell);
			C->SetNumberField(TEXT("ends"), Ends);
			return MakeShared<FJsonValueObject>(C);
		};
		int32 Given = 0;
		for (const TSharedPtr<FJsonValue>& PV : Old->GetArrayField(TEXT("pages")))
		{
			for (const TSharedPtr<FJsonValue>& SV : PV->AsObject()->GetArrayField(TEXT("slots")))
			{
				if (SV->AsObject()->GetStringField(TEXT("kind")) == TEXT("buffs"))
				{
					SV->AsObject()->SetArrayField(TEXT("item_casts"), {Cast(301, 5000.0 + Given), Cast(302 + Given, 6000.0)});
					++Given;
				}
			}
		}
		FBook Taken;
		if (TestTrue(TEXT("an older file with the record in a slot reads"), Given >= 1 && FromJson(Old, Taken, Error)))
		{
			TestTrue(TEXT("taken over for the character"), Taken.ItemEnds.FindRef(301) == 5000.0 + (Given - 1) && Taken.ItemEnds.FindRef(302) == 6000.0);
			FString Written;
			const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Written);
			FJsonSerializer::Serialize(ToJson(Taken), Writer);
			int32 Count = 0, From = 0;
			while ((From = Written.Find(TEXT("\"item_casts\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, From)) != INDEX_NONE)
			{
				++Count;
				++From;
			}
			TestEqual(TEXT("written again: once, the character's"), Count, 1);
		}
	}
	BS::Stop(TEXT("test"));
	SB::SetWorldForTests({});
	return true;
}

// The essence's narrower Autocast: used only in a combat mode, with a creature that can be attacked selected, after one own melee or
// missile attack or spell at it since it was selected; a new selection, no selection, the creature's death and leaving the combat mode
// each start the count again; a spell through the held caster counts; everything else of the essence's slot as built.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsEssenceEnemyTest, "ACE.Personal.UI.ShortcutBars.EssenceEnemy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsEssenceEnemyTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace AU = PersonalUIShortcutAuto;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsEssenceEnemy"));
	RecordCalls(F);
	double Now = 100.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	constexpr int32 EnemyA = 0x70000001, EnemyB = 0x70000002;
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::Melee));
	W.Selected = 0;
	W.bSelectedEnemy = false;
	W.SelectedAttackAt = 0.0;
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(0, 0);
	// Plan 51: a Summon slot with the essence.
	BindSummon(0, Place, W, {Essence});
	SB::SetEssenceRow(0, Place, true, true, TEXT("test"));
	// Each pass well after the one before, so the essence's own 3 s between uses never holds it.
	auto Pass = [&]
	{
		Now += 10.0;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		return F.Calls;
	};
	const TArray<FString> Used = {TEXT("item 80000400")}, None;
	// A combat mode with no enemy selected: not used; the mark is the green arrow as built.
	TestEqual(TEXT("a combat mode, nothing selected: not used"), Pass(), None);
	TestTrue(TEXT("the mark: green in a combat mode, as built"), SB::EssenceMarksAt(Place).bCast && !SB::EssenceMarksAt(Place).bPaused);
	// An enemy selected, no action yet: not used.
	W.Selected = EnemyA;
	W.bSelectedEnemy = true;
	TestEqual(TEXT("an enemy selected, no action yet: not used"), Pass(), None);
	// An attack sent before it was selected does not count.
	W.SelectedAttackAt = Now - 50.0;
	TestEqual(TEXT("an attack from before the selection: not used"), Pass(), None);
	// One attack at it: used; and again when the cooldown has ended, with no further action needed.
	W.SelectedAttackAt = Now + 1.0;
	TestEqual(TEXT("one attack at it: used"), Pass(), Used);
	W.Cooldowns.Add(AU::EssenceCooldown, Now + 45.0);
	TestEqual(TEXT("the cooldown running: it waits"), Pass(), None);
	W.Cooldowns.Reset();
	TestEqual(TEXT("the cooldown ended: used again"), Pass(), Used);
	// Something that cannot be attacked selected (a friendly creature, an item): not used, and the count starts again.
	W.bSelectedEnemy = false;
	TestEqual(TEXT("not a creature that can be attacked: not used"), Pass(), None);
	W.bSelectedEnemy = true;
	TestEqual(TEXT("attackable again: its old action does not count"), Pass(), None);
	W.SelectedAttackAt = Now + 1.0;
	TestEqual(TEXT("a new action: used"), Pass(), Used);
	// Another enemy selected: not used until an action at that one.
	W.Selected = EnemyB;
	W.SelectedAttackAt = 0.0;
	TestEqual(TEXT("another enemy selected: not used"), Pass(), None);
	W.SelectedAttackAt = Now + 1.0;
	TestEqual(TEXT("an action at that one: used"), Pass(), Used);
	// The first enemy again: its earlier attack is from before this selection.
	W.Selected = EnemyA;
	W.SelectedAttackAt = Now - 60.0;
	TestEqual(TEXT("the first one selected again: its own first action is needed"), Pass(), None);
	// A spell through the held caster at it counts as the action.
	AU::WandCast(EnemyB, Now + 1.0);
	TestEqual(TEXT("a wand spell at another creature: not used"), Pass(), None);
	AU::WandCast(EnemyA, Now + 1.0);
	TestEqual(TEXT("a wand spell at it: used"), Pass(), Used);
	// No selection: the count starts again.
	W.Selected = 0;
	W.bSelectedEnemy = false;
	TestEqual(TEXT("no selection: not used"), Pass(), None);
	W.Selected = EnemyA;
	W.bSelectedEnemy = true;
	TestEqual(TEXT("selected again: not used until an action"), Pass(), None);
	W.SelectedAttackAt = Now + 1.0;
	TestEqual(TEXT("an action: used"), Pass(), Used);
	// The creature's death: its mark ends (no attack time) and it can no longer be attacked.
	W.bSelectedEnemy = false;
	W.SelectedAttackAt = 0.0;
	TestEqual(TEXT("the creature died: not used"), Pass(), None);
	// Leaving the combat mode starts the count again: back in it, the old action does not count.
	W.bSelectedEnemy = true;
	W.SelectedAttackAt = Now + 1.0;
	TestEqual(TEXT("engaged: used"), Pass(), Used);
	W.ConfirmedMode = int32(ACECombatMode::NonCombat);
	TestEqual(TEXT("peace mode: not used"), Pass(), None);
	TestTrue(TEXT("peace mode: the red arrow, as built"), SB::EssenceMarksAt(Place).bPaused);
	W.ConfirmedMode = int32(ACECombatMode::Magic);
	TestEqual(TEXT("a combat mode again: the action from before does not count"), Pass(), None);
	W.SelectedAttackAt = Now + 1.0;
	TestEqual(TEXT("an action in it: used"), Pass(), Used);
	// The selection's event at its own time: an attack sent right after it counts, though the pass has not read the selection yet.
	AU::SelectionChanged(EnemyB, Now + 2.0);
	W.Selected = EnemyB;
	W.SelectedAttackAt = Now + 2.5;
	TestTrue(TEXT("the selection, then the attack before the next pass: engaged"), AU::IsEngaged(W, Now + 3.0));
	// As built: the pet out, 0 uses and a busy client still hold it.
	W.bPetOut = true;
	TestEqual(TEXT("the pet out: it waits"), Pass(), None);
	W.bPetOut = false;
	TestEqual(TEXT("the pet gone: used"), Pass(), Used);
	AU::Reset();
	SB::SetWorldForTests({});
	return true;
}

// Pictures (-RenderOffscreen), at every step: the Buff Sequence slot ready, not available, running (the pulse at its strongest), held
// while running (red), and with the Autocast mark green and red, each also three times as large; and the slot's menu with Autocast. The
// slot shows the game's own Creature Enchantment skill icon when the game's data is on this computer. No reference: the pictures are
// written (Saved/Automation/PersonalUI/ShortcutBars/<step>/ShortcutBars_AutoBuff_*.png) and the looks are checked on their pixels.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffPicturesTest, "ACE.Personal.UI.ShortcutBars.AutoBuffPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	if (ThemeDir().IsEmpty())
	{
		AddInfo(TEXT("The palette's textures (-PersonalUITheme=) are not on this computer: nothing to draw."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffPictures"));
	BS::SetSpellSourceForTests(&BuffTestSpell);
	SB::SetOpacityLive(100);
	SB::SaveOpacity();
	PersonalUIInterfaceLook::SetBackground(0);
	// The game's own icon for the slot, when its data is here; the other slots keep the tests' plain icon.
	FString Dir = TEXT("C:/Turbine/Asheron's Call");
	FParse::Value(FCommandLine::Get(), TEXT("-RetailDatDir="), Dir);
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UACEDatSubsystem> Dat;
	TStrongObjectPtr<UACEUIResourceResolver> Resources;
	bool bGameIcon = false;
	if (FPaths::DirectoryExists(Dir))
	{
		Dat.Reset(NewObject<UACEDatSubsystem>(Instance.Get()));
		FString SkillName;
		uint32 SkillIcon = 0;
		if (Dat->LoadDatDirectory(Dir) && Dat->TryGetSkillInfo(uint32(BS::IconSkill), SkillName, SkillIcon))
		{
			Resources.Reset(NewObject<UACEUIResourceResolver>());
			Resources->Initialize(Dat.Get());
			BS::SetIconForTests(int32(SkillIcon));
			UACEUIResourceResolver* R = Resources.Get();
			const FPersonalUIBackpackArt Art = PersonalUIBackpack::MakeArt([R] { return R; });
			const FSlateBrush* Plain = &F.IconBrush;
			PersonalUIShortcutBarsWidgets::SetIconsForTests([Art, Plain](const FSlot& S, int32)
			{
				PersonalUIShortcutBarsWidgets::FIcons I;
				if (S.Kind == EKind::Buffs && Art.Item)
				{
					FPersonalUIBackpackItem Item;
					Item.Guid = 1;
					Item.IconId = BS::IconId();
					const FPersonalUIBackpackIcons Icons = Art.Item(Item);
					I.Under = Icons.Under;
					I.Icon = Icons.Icon;
					return I;
				}
				I.Icon = S.IsEmpty() ? nullptr : Plain;
				I.bSpell = S.Kind == EKind::Spell;
				return I;
			});
			bGameIcon = true;
		}
	}
	AddInfo(bGameIcon ? TEXT("The slot is drawn with the game's Creature Enchantment skill icon.") : TEXT("The game's data is not here: the slot is drawn with the tests' plain icon."));
	const FString Out = PictureDir() / TEXT("ShortcutBars");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	constexpr int32 Caster = 0x80000500;
	const int32 Place = PlaceOf(0, 0);
	ON_SCOPE_EXIT
	{
		BS::Stop(TEXT("picture"));
		SB::SetMacroPulseHold({});
		SB::SetMacroClockForTests({});
		SB::SetWorldForTests({});
		if (Dat)
		{
			Dat->Deinitialize();
		}
	};
	struct FLook
	{
		const TCHAR* Name;
		bool bMagic;
		bool bAutocast;
		bool bRunning;
		bool bHeld;
		bool bMenu;
		/** Automation build 3 changes: Buff While Idle on (with Autocast). */
		bool bIdle = false;
	};
	const FLook Looks[] = {
		{TEXT("ShortcutBars_AutoBuff_Ready"), true, false, false, false, false},
		{TEXT("ShortcutBars_AutoBuff_NotAvailable"), false, false, false, false, false},
		{TEXT("ShortcutBars_AutoBuff_Running"), true, false, true, false, false},
		{TEXT("ShortcutBars_AutoBuff_Held"), true, false, true, true, false},
		{TEXT("ShortcutBars_AutoBuff_AutocastGreen"), true, true, false, false, false},
		{TEXT("ShortcutBars_AutoBuff_AutocastRed"), false, true, false, false, false},
		// Automation build 3 changes: both marks, in magic mode (the green arrow) and outside it (the red arrow, the figure still green);
		// the menu with both rows on, and with Autocast off (Buff While Idle not available).
		{TEXT("ShortcutBars_AutoBuff_IdleGreen"), true, true, false, false, false, true},
		{TEXT("ShortcutBars_AutoBuff_IdleRed"), false, true, false, false, false, true},
		{TEXT("ShortcutBars_AutoBuff_Menu"), true, true, false, false, true, true},
		{TEXT("ShortcutBars_AutoBuff_MenuIdleNotAvailable"), true, false, false, false, true},
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1300.f, Step), Css(600.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		const int32 M = Css(24.f, Step);
		// The mean color of a slot's inside (2 css px in from its edge) in a picture.
		auto Mean = [Step](const FPicture& P, const FIntRect& R)
		{
			const int32 In = Css(4.f, Step);
			FVector Sum = FVector::ZeroVector;
			int32 N = 0;
			for (int32 Y = R.Min.Y + In; Y < R.Max.Y - In; ++Y)
			{
				for (int32 X = R.Min.X + In; X < R.Max.X - In; ++X)
				{
					const FColor C = P.At(X, Y);
					Sum += FVector(C.R, C.G, C.B);
					++N;
				}
			}
			return N ? Sum / N : Sum;
		};
		TMap<FString, FVector> Means;
		TMap<FString, FPicture> Slots;
		for (const FLook& Look : Looks)
		{
			BS::Stop(TEXT("picture"));
			SB::SetMacroPulseHold({});
			SB::SetMacroClockForTests(100.0);
			PersonalUIWindows::CloseAll();
			Desk.SetSaved(SB::MainId, nullptr);
			Desk.SetSaved(SB::AuxId, nullptr);
			SB::SetCharacterForTests(Server, Player + 9);
			SB::SetRows(1);
			SB::SetPage(0, TEXT("picture"));
			for (int32 P = 0; P < Places; ++P)
			{
				SB::Clear(P, TEXT("picture"));
			}
			SB::FWorld W = MagicWorld();
			W.KnownSpells = {101, 102, 103, 104};
			// Automation build B: melee mode with a caster is available and green now; not available and the red arrow need no caster held
			// and none of its Casting Items carried.
			W.HeldCaster = Look.bMagic ? Caster : 0;
			W.ConfirmedMode = Look.bMagic ? int32(ACECombatMode::Magic) : int32(ACECombatMode::Melee);
			SB::SetWorldForTests(W);
			SB::BindBuffs(Place, TEXT("picture"));
			for (int32 I = 0; I < 4; ++I)
			{
				SB::Bind(PlaceOf(0, 1 + I), FSlot::MakeSpell(101 + I, TEXT("Spell"), 0), TEXT("picture"));
			}
			SB::SetBuffsAutocast(0, Place, Look.bAutocast, TEXT("picture"));
			SB::SetBuffsIdle(0, Place, Look.bIdle, TEXT("picture"));
			if (Look.bRunning)
			{
				SB::SetMacroPulseHold(100);
				TestTrue(FString::Printf(TEXT("%s: %s: the sequence runs"), *At, Look.Name), SB::Use(Place, TEXT("picture")) && BS::IsRunning());
			}
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[DeskRoot()];
			SB::SetMenuScale(100, TEXT("picture"));
			SB::SyncWindowsForTests();
			PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
			Desk.MoveTo(SB::MainId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			PersonalUIWindows::SetPinned(SB::MainId, false);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
			if (!TestTrue(FString::Printf(TEXT("%s: %s: the Shortcut Menu"), *At, Look.Name), Bar.IsValid()))
			{
				continue;
			}
			Render(Scene, Screen);
			const TSharedPtr<SPersonalUIShortcutSlot> Slot = Bar->GetSlot(Place);
			if (!TestTrue(FString::Printf(TEXT("%s: %s: the slot"), *At, Look.Name), Slot.IsValid() && Slot->IsFilled()))
			{
				continue;
			}
			const FIntRect SlotRect = RectOf(Slot);
			if (Look.bHeld)
			{
				// The press on the running slot: it stops the sequence and the slot is red while the button is held.
				const FIntPoint Center = (SlotRect.Min + SlotRect.Max) / 2;
				Slot->OnMouseButtonDown(Slot->GetCachedGeometry(), FHitScene::Event(Center, EKeys::LeftMouseButton, true));
				TestFalse(FString::Printf(TEXT("%s: %s: stopped at the press"), *At, Look.Name), BS::IsRunning());
			}
			if (Look.bMenu)
			{
				Bar->OpenMenu(Place, FVector2D(SlotRect.Min.X + Css(20.f, Step), SlotRect.Max.Y + Css(6.f, Step)));
				Render(Scene, Screen);
			}
			const FPicture Picture = Render(Scene, Screen);
			FIntRect WindowRect = Desk.Rect(SB::MainId);
			WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
			FIntRect Shown(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
			if (Look.bMenu)
			{
				const TSharedPtr<SWidget> Menu = Bar->GetMenu();
				if (TestTrue(FString::Printf(TEXT("%s: the slot's menu is open"), *At), Menu.IsValid()))
				{
					const FIntRect MenuRect = RectOf(Menu);
					Shown.Max = FIntPoint(FMath::Max(Shown.Max.X, MenuRect.Max.X + M), FMath::Max(Shown.Max.Y, MenuRect.Max.Y + M));
					TestTrue(FString::Printf(TEXT("%s: the menu lies in the picture"), *At), MenuRect.Area() > 0 && MenuRect.Max.X <= Screen.X && MenuRect.Max.Y <= Screen.Y);
				}
				TestEqual(FString::Printf(TEXT("%s: the menu's rows"), *At), SB::MenuItems(false, Place),
					TArray<FString>({TEXT("Edit Macro..."), TEXT("Set Key..."), TEXT("Clear Slot"), TEXT("Autocast"), TEXT("Buff While Idle")}));
				bool bRowOn = false;
				TestTrue(FString::Printf(TEXT("%s: %s: Buff While Idle available only with Autocast, checked when on"), *At, Look.Name),
					SB::MenuRowEnabled(Place, BS::IdleRow) == Look.bAutocast && SB::MenuRowSwitch(Place, BS::IdleRow, bRowOn) && bRowOn == Look.bIdle);
			}
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Look.Name);
			SavePng(Base + TEXT(".png"), Crop(Picture, Shown));
			if (!Look.bMenu)
			{
				// The slot and its two neighbors, enlarged 3 times (each pixel as a 3 by 3 block).
				const TSharedPtr<SPersonalUIShortcutSlot> Third = Bar->GetSlot(PlaceOf(0, 2));
				const int32 Pad = Css(4.f, Step);
				const FPicture Cut = Crop(Picture, FIntRect(SlotRect.Min - FIntPoint(Pad, Pad), (Third ? RectOf(Third).Max : SlotRect.Max) + FIntPoint(Pad, Pad)));
				FPicture Big;
				Big.W = Cut.W * 3;
				Big.H = Cut.H * 3;
				Big.Pixels.SetNumUninitialized(Big.W * Big.H);
				for (int32 Y = 0; Y < Big.H; ++Y)
				{
					for (int32 X = 0; X < Big.W; ++X)
					{
						Big.Pixels[Y * Big.W + X] = Cut.Pixels[(Y / 3) * Cut.W + X / 3];
					}
				}
				SavePng(Base + TEXT("_x3.png"), Big);
				Means.Add(Look.Name, Mean(Picture, SlotRect));
				Slots.Add(Look.Name, Crop(Picture, SlotRect));
			}
			// The looks, as the slot reports them.
			FLinearColor Shade;
			const SB::FEssenceMarks Marks = SB::EssenceMarksAt(Place);
			TestEqual(FString::Printf(TEXT("%s: %s: available"), *At, Look.Name), Slot->IsReadyLook(), Look.bMagic);
			TestEqual(FString::Printf(TEXT("%s: %s: the shade"), *At, Look.Name), Slot->MacroShade(Shade), Look.bRunning);
			TestTrue(FString::Printf(TEXT("%s: %s: the mark"), *At, Look.Name), Marks.bCast == (Look.bAutocast && Look.bMagic) && Marks.bPaused == (Look.bAutocast && !Look.bMagic)
				&& !Marks.bFill && Marks.bIdle == Look.bIdle);
			if (Look.bHeld)
			{
				Slot->OnMouseButtonUp(Slot->GetCachedGeometry(), FHitScene::Event((SlotRect.Min + SlotRect.Max) / 2, EKeys::LeftMouseButton, false));
				TestFalse(FString::Printf(TEXT("%s: the release does not start it again"), *At), BS::IsRunning());
			}
			if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
			{
				A->Close();
			}
		}
		// The pixels: running is greener than ready, held is redder; not available is darker; each mark changes the slot's top left.
		if (Means.Num() == 8)
		{
			const FVector Ready = Means[TEXT("ShortcutBars_AutoBuff_Ready")], Running = Means[TEXT("ShortcutBars_AutoBuff_Running")], Held = Means[TEXT("ShortcutBars_AutoBuff_Held")],
				Off = Means[TEXT("ShortcutBars_AutoBuff_NotAvailable")];
			AddInfo(FString::Printf(TEXT("%s: the slot's mean color: ready %.0f %.0f %.0f, running %.0f %.0f %.0f, held %.0f %.0f %.0f, not available %.0f %.0f %.0f"), *At,
				Ready.X, Ready.Y, Ready.Z, Running.X, Running.Y, Running.Z, Held.X, Held.Y, Held.Z, Off.X, Off.Y, Off.Z));
			TestTrue(At + TEXT(": running: the green shade over the slot"), Running.Y - Running.X > Ready.Y - Ready.X + 8.0 && Running.Y - Running.Z > Ready.Y - Ready.Z + 8.0);
			TestTrue(At + TEXT(": held while running: the red shade over the slot"), Held.X - Held.Y > Ready.X - Ready.Y + 15.0 && Held.X - Held.Z > Ready.X - Ready.Z + 15.0);
			TestTrue(At + TEXT(": not available: darker"), Off.X + Off.Y + Off.Z < (Ready.X + Ready.Y + Ready.Z) * .75);
			// bBottom: the part is the slot's bottom left quarter in place of its top left one.
			auto Differs = [&Slots, Step](const TCHAR* A, const TCHAR* B, bool bTopLeft, bool bBottom = false)
			{
				const FPicture& PA = Slots[A];
				const FPicture& PB = Slots[B];
				int32 N = 0;
				const int32 Half = PA.W / 2;
				for (int32 Y = 0; Y < PA.H; ++Y)
				{
					for (int32 X = 0; X < PA.W; ++X)
					{
						const FColor CA = PA.At(X, Y), CB = PB.At(X, Y);
						const bool bIn = X < Half && (bBottom ? Y >= PA.H - Half : Y < Half);
						if (bIn == bTopLeft && FMath::Abs(int32(CA.R) - CB.R) + FMath::Abs(int32(CA.G) - CB.G) + FMath::Abs(int32(CA.B) - CB.B) > 60)
						{
							++N;
						}
					}
				}
				return N;
			};
			TestTrue(At + TEXT(": the green mark at the slot's top left, nothing else changed"), Differs(TEXT("ShortcutBars_AutoBuff_Ready"), TEXT("ShortcutBars_AutoBuff_AutocastGreen"), true) > 10
				&& Differs(TEXT("ShortcutBars_AutoBuff_Ready"), TEXT("ShortcutBars_AutoBuff_AutocastGreen"), false) == 0);
			TestTrue(At + TEXT(": the red mark at the slot's top left, nothing else changed"), Differs(TEXT("ShortcutBars_AutoBuff_NotAvailable"), TEXT("ShortcutBars_AutoBuff_AutocastRed"), true) > 10
				&& Differs(TEXT("ShortcutBars_AutoBuff_NotAvailable"), TEXT("ShortcutBars_AutoBuff_AutocastRed"), false) == 0);
			TestTrue(At + TEXT(": the two marks differ"), Differs(TEXT("ShortcutBars_AutoBuff_AutocastGreen"), TEXT("ShortcutBars_AutoBuff_AutocastRed"), true) > 10);
			// Automation build 3 changes: the figure at the slot's bottom left, nothing else changed; it is the same green outside magic mode.
			TestTrue(At + TEXT(": the figure at the slot's bottom left, nothing else changed"), Differs(TEXT("ShortcutBars_AutoBuff_AutocastGreen"), TEXT("ShortcutBars_AutoBuff_IdleGreen"), true, true) > 10
				&& Differs(TEXT("ShortcutBars_AutoBuff_AutocastGreen"), TEXT("ShortcutBars_AutoBuff_IdleGreen"), false, true) == 0);
			TestTrue(At + TEXT(": the figure with the red arrow, nothing else changed"), Differs(TEXT("ShortcutBars_AutoBuff_AutocastRed"), TEXT("ShortcutBars_AutoBuff_IdleRed"), true, true) > 10
				&& Differs(TEXT("ShortcutBars_AutoBuff_AutocastRed"), TEXT("ShortcutBars_AutoBuff_IdleRed"), false, true) == 0);
			// The figure's own pixels (where the picture with it differs from the one without) are the same in both modes: not dimmed, not red.
			{
				const FPicture& G0 = Slots[TEXT("ShortcutBars_AutoBuff_AutocastGreen")];
				const FPicture& G1 = Slots[TEXT("ShortcutBars_AutoBuff_IdleGreen")];
				const FPicture& R1 = Slots[TEXT("ShortcutBars_AutoBuff_IdleRed")];
				int32 Figure = 0, Same = 0, Green = 0;
				for (int32 Y = G0.H / 2; Y < G0.H; ++Y)
				{
					for (int32 X = 0; X < G0.W / 2; ++X)
					{
						const FColor A = G0.At(X, Y), B = G1.At(X, Y), C = R1.At(X, Y);
						if (FMath::Abs(int32(A.R) - B.R) + FMath::Abs(int32(A.G) - B.G) + FMath::Abs(int32(A.B) - B.B) > 60)
						{
							// Its green body; the dark edge is soft at the steps other than 100% and lets the icon under it through.
							const bool bGreen = B.G > B.R + 40 && B.G > B.B + 40;
							++Figure;
							Green += bGreen ? 1 : 0;
							Same += bGreen && FMath::Abs(int32(B.R) - C.R) + FMath::Abs(int32(B.G) - C.G) + FMath::Abs(int32(B.B) - C.B) <= 12 ? 1 : 0;
						}
					}
				}
				AddInfo(FString::Printf(TEXT("%s: the figure: %d pixels, %d green, %d of them the same outside magic mode"), *At, Figure, Green, Same));
				TestTrue(At + TEXT(": the figure is the same green outside magic mode"), Figure > 10 && Green > Figure / 5 && Same == Green);
			}
		}
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

// Automation build 3 second changes (gvbz, 2026-12-05): the Buff While Idle figure stands in the Autocast arrow's column: its left
// edge on the arrow's left edge as drawn (the arrow's picture has clear columns at its left, the figure's has none), at every step and
// at the menu's own scales; its height above the slot's bottom line as before (3 css px).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffMarkColumnTest, "ACE.Personal.UI.ShortcutBars.AutoBuffMarkColumn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffMarkColumnTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	namespace BW = PersonalUIShortcutBarsWidgets;
	// The first column of a picture with ink (alpha over 16), or -1.
	auto InkLeft = [](const FPicture& P)
	{
		for (int32 X = 0; X < P.W; ++X)
		{
			for (int32 Y = 0; Y < P.H; ++Y)
			{
				if (P.At(X, Y).A > 16)
				{
					return X;
				}
			}
		}
		return -1;
	};
	FPersonalUIStyle::SetDataDirForTests(FString());
	for (const int32 Step : {80, 100, 120, 140, 160})
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const FString Dir = FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/"), Step);
		FPicture Arrow, Paused, Figure;
		if (!TestTrue(At + TEXT(": the three pictures read"), LoadPng(Dir + TEXT("mark_autocast.png"), Arrow) && LoadPng(Dir + TEXT("mark_autocast_paused.png"), Paused)
			&& LoadPng(Dir + TEXT("mark_buff_idle.png"), Figure)))
		{
			continue;
		}
		TestEqual(At + TEXT(": the green arrow's clear columns"), InkLeft(Arrow), BW::AutocastInkLeftPx(Step));
		TestEqual(At + TEXT(": the red arrow's clear columns"), InkLeft(Paused), BW::AutocastInkLeftPx(Step));
		TestEqual(At + TEXT(": the figure has none"), InkLeft(Figure), 0);
		const int32 SlotPx = PersonalUISlotGrid::PitchPx(Step);
		const FIntPoint Size(SlotPx, SlotPx), FigureSize(Figure.W, Figure.H);
		const int32 LineW = BW::SlotLineWidthPx(Step);
		const FIntPoint ArrowAt = BW::AutocastMarkAtPx(Step), FigureAt = BW::IdleMarkAtPx(Size, FigureSize, LineW, Step);
		TestEqual(At + TEXT(": the arrow 2 css px in"), ArrowAt, FIntPoint(Css(2.f, Step), Css(2.f, Step)));
		TestEqual(At + TEXT(": the figure's left edge on the arrow's left edge as drawn"), FigureAt.X + InkLeft(Figure), ArrowAt.X + InkLeft(Arrow));
		TestEqual(At + TEXT(": the figure's foot 3 css px above the bottom line"), FigureAt.Y + FigureSize.Y, Size.Y - LineW - Css(3.f, Step));
	}
	// An own scale of the menu between and past the steps: the nearest step's picture scaled, its clear columns with it.
	TestTrue(TEXT("the clear columns at the own scales"), BW::AutocastInkLeftPx(90) == 1 && BW::AutocastInkLeftPx(130) >= 1 && BW::AutocastInkLeftPx(200) >= 2);
	return true;
}

// Automation build 3 second changes (gvbz, 2026-12-05): Buff While Idle from peace mode. With the row on, peace mode with a caster held
// is a place Autocast may cast from when the character is idle and a buff is due under the idle limit: magic mode is asked, the run starts
// on the server's answer, and when it ends peace mode is asked again, each change waiting for its answer. Back only if this run made the
// change and the player has not changed the mode since; a stop by the player and a run that ends early still go back. No caster held,
// the row off, moving or a fight: nothing. The arrow is green there for a slot with the row on. No item is used.
// Step A (gvbz, 2026-12-06): the row off casts from peace mode too, under 5 minutes, idle or not, the same way (magic mode, the casts,
// peace mode); the arrow is green there with or without the row. Over 5 minutes, melee mode, no caster held, a fight: nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffPeaceTest, "ACE.Personal.UI.ShortcutBars.AutoBuffPeace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffPeaceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsBuffPeace"));
	RecordCalls(F);
	F.Use.CastOnSelf = [&F](int32 Spell) { F.Calls.Add(FString::Printf(TEXT("cast on self %d"), Spell)); return true; };
	bool bItemTouched = false;
	F.Use.Wield = [&bItemTouched](int32, int64) { bItemTouched = true; };
	F.Use.UseItem = [&bItemTouched](int32) { bItemTouched = true; };
	F.Use.UseWithTarget = [&bItemTouched](int32, int32) { bItemTouched = true; };
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	BS::SetSpellSourceForTests(&BuffTestSpell);
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	const int32 Magic = int32(ACECombatMode::Magic), Peace = int32(ACECombatMode::NonCombat);
	constexpr int32 Caster = 0x80000500;
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 102};
	W.HeldCaster = Caster;
	W.ConfirmedMode = Peace;
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const int32 Place = PlaceOf(1, 0);
	SB::BindBuffs(Place, TEXT("test"));
	SB::Bind(PlaceOf(1, 1), FSlot::MakeSpell(101, TEXT("Spell 101"), 0), TEXT("test"));
	SB::Bind(PlaceOf(1, 2), FSlot::MakeSpell(102, TEXT("Spell 102"), 0), TEXT("test"));
	SB::SetBuffsAutocast(0, Place, true, TEXT("test"));
	BS::FFacts Facts;
	Facts.bStill = true;
	// Both buffs with 10 minutes left: due under the idle limit only.
	Facts.Enchantments = {{1, 100, 600.0}, {2, 100, 600.0}};
	BS::SetFactsSourceForTests([&Facts] { return Facts; });
	// One look, then the sequence's and the mode's steps as the tick runs them.
	auto Look = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		BS::Advance(W, Now);
		BS::AdvanceMode(W, Now);
		return F.Calls;
	};
	auto Step = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		BS::Advance(W, Now);
		BS::AdvanceMode(W, Now);
		return F.Calls;
	};
	const TArray<FString> None;
	const FString AskMagic = FString::Printf(TEXT("mode %d"), Magic), AskPeace = FString::Printf(TEXT("mode %d"), Peace);
	// Step A (gvbz, 2026-12-06): without Buff While Idle peace mode with a caster held is a place to cast from too: the green arrow, no
	// wait for the mode. Its limit stays 5 minutes, idle or not: 10 minutes left, idle: nothing.
	SB::RunPassForTests();
	TestTrue(TEXT("row off: the green arrow in peace mode, no figure"), SB::EssenceMarksAt(Place).bCast && !SB::EssenceMarksAt(Place).bPaused && !SB::EssenceMarksAt(Place).bIdle);
	TestTrue(TEXT("row off: no wait for the mode"), BS::AutoWait(W, Facts, Now) == BS::EWait::None);
	TestEqual(TEXT("row off, idle, due under the idle limit only: nothing"), Look(2.0), None);
	TestTrue(TEXT("row off: nothing under way"), !BS::HasModeWork() && !BS::IsRunning());
	// The row on: the arrow is green in peace mode with a caster held.
	SB::SetBuffsIdle(0, Place, true, TEXT("test"));
	SB::RunPassForTests();
	TestTrue(TEXT("row on: the green arrow in peace mode, with the figure"), SB::EssenceMarksAt(Place).bCast && !SB::EssenceMarksAt(Place).bPaused && SB::EssenceMarksAt(Place).bIdle);
	TestTrue(TEXT("peace mode with a caster held; idle"), BS::IsPeaceCaster(W) && !BS::IsGreen(W) && BS::IsIdle(W, Facts, Now));
	// No caster held: red, nothing; nothing is wielded.
	W.HeldCaster = 0;
	TestEqual(TEXT("no caster held: nothing"), Look(2.0), None);
	TestTrue(TEXT("no caster held: the red arrow, nothing under way"), SB::EssenceMarksAt(Place).bPaused && !BS::HasModeWork());
	W.HeldCaster = Caster;
	// Not idle: moving, or a fight in the last 30 seconds: nothing.
	Facts.bStill = false;
	TestEqual(TEXT("moving: nothing"), Look(2.0), None);
	Facts.bStill = true;
	Facts.HitAt = Now - 20.0;
	TestEqual(TEXT("a fight 20 s ago: nothing"), Look(2.0), None);
	Facts.HitAt = -1.e9;
	// Not due under the idle limit: nothing.
	Facts.Enchantments = {{1, 100, 1300.0}, {2, 100, 1300.0}};
	TestEqual(TEXT("more than 20 minutes left: nothing"), Look(2.0), None);
	TestFalse(TEXT("nothing under way"), BS::HasModeWork());
	// Idle and due: magic mode is asked; nothing is cast before the server's answer.
	Facts.Enchantments = {{1, 100, 600.0}, {2, 100, 600.0}};
	TestEqual(TEXT("idle and due: magic mode asked, nothing else"), Look(2.0), TArray<FString>({AskMagic}));
	TestTrue(TEXT("waiting for the answer"), BS::PeacePhase() == BS::EPeace::ToMagic && !BS::IsRunning());
	W.ConfirmedMode = 0;
	TestEqual(TEXT("the change pending: nothing cast, nothing asked again"), Look(2.0), None);
	TestTrue(TEXT("still waiting"), BS::PeacePhase() == BS::EPeace::ToMagic && !BS::IsRunning());
	// The answer: the run starts, as any Autocast run, with the due spells.
	W.ConfirmedMode = Magic;
	Step(0.5);
	TestTrue(TEXT("magic mode confirmed: the run starts on its slot"), BS::PeacePhase() == BS::EPeace::Running && BS::IsRunning() && BS::RunPlace() == Place
		&& BS::ProgressText() == TEXT("Buffing: 1 of 2"));
	TestEqual(TEXT("the first cast"), Step(0.1), TArray<FString>({TEXT("cast 101")}));
	BS::Answer(0, Now);
	TestEqual(TEXT("the second cast"), Step(0.1), TArray<FString>({TEXT("cast 102")}));
	TestEqual(TEXT("no peace mode before the run ends"), Step(0.1), None);
	BS::Answer(0, Now);
	// The run ended: peace mode is asked, and the phase ends on the server's answer.
	TestEqual(TEXT("the run ended: peace mode asked"), Step(0.1), TArray<FString>({AskPeace}));
	TestTrue(TEXT("two cast; waiting for the answer"), BS::NumCast() == 2 && !BS::IsRunning() && BS::PeacePhase() == BS::EPeace::ToPeace);
	W.ConfirmedMode = 0;
	TestEqual(TEXT("the change pending: nothing asked again"), Step(1.0), None);
	TestTrue(TEXT("still waiting for peace mode"), BS::PeacePhase() == BS::EPeace::ToPeace);
	W.ConfirmedMode = Peace;
	Step(0.5);
	TestTrue(TEXT("peace mode confirmed: done"), !BS::HasModeWork() && BS::NumPeaceReturns() == 1);
	TestFalse(TEXT("no item was wielded, used or swapped"), bItemTouched);
	// The buffs are up: nothing more.
	Facts.Enchantments = {{1, 100, 3600.0}, {2, 100, 3600.0}};
	Now += 100.0;
	TestEqual(TEXT("up: nothing"), Look(2.0), None);
	// A stop by the player during the run still goes back to peace mode.
	Facts.Enchantments = {{1, 100, 600.0}, {2, 100, 600.0}};
	Now += 100.0;
	TestEqual(TEXT("due again: magic mode asked"), Look(2.0), TArray<FString>({AskMagic}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	TestEqual(TEXT("the first cast"), Step(0.1), TArray<FString>({TEXT("cast 101")}));
	BS::Stop(TEXT("its slot, test"), true);
	TestEqual(TEXT("stopped by the player: peace mode asked"), Step(0.1), TArray<FString>({AskPeace}));
	W.ConfirmedMode = Peace;
	Step(0.5);
	TestTrue(TEXT("back in peace mode after the stop"), !BS::HasModeWork() && BS::NumPeaceReturns() == 2);
	TestEqual(TEXT("held back after the stop: nothing"), Look(2.0), None);
	// The player changes the mode during the run: left as it is.
	Now += 100.0;
	TestEqual(TEXT("due again: magic mode asked"), Look(2.0), TArray<FString>({AskMagic}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	TestEqual(TEXT("the first cast"), Step(0.1), TArray<FString>({TEXT("cast 101")}));
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	TestEqual(TEXT("the player took melee mode: the run ends, no mode asked"), Step(0.1), None);
	TestTrue(TEXT("left as it is"), !BS::IsRunning() && !BS::HasModeWork() && BS::NumPeaceReturns() == 2);
	// The player's own change to peace and to magic again during the run (the client's own mode changes at once): not put back.
	W.ConfirmedMode = Peace;
	Now += 100.0;
	TestEqual(TEXT("due again: magic mode asked"), Look(2.0), TArray<FString>({AskMagic}));
	W.ConfirmedMode = Magic;
	W.Mode = Magic;
	Step(0.5);
	TestEqual(TEXT("the first cast"), Step(0.1), TArray<FString>({TEXT("cast 101")}));
	W.Mode = Peace;
	W.ConfirmedMode = 0;
	Step(0.1);
	W.Mode = Magic;
	W.ConfirmedMode = Magic;
	BS::Answer(0, Now);
	TestEqual(TEXT("the run goes on"), Step(0.1), TArray<FString>({TEXT("cast 102")}));
	BS::Answer(0, Now);
	TestEqual(TEXT("the run ended after the player's own change: no mode asked"), Step(0.1), None);
	TestTrue(TEXT("left in magic mode"), !BS::HasModeWork() && BS::NumPeaceReturns() == 2);
	W.Mode = 0;
	// The run ends early (every spell passed over): it still goes back.
	W.ConfirmedMode = Peace;
	Now += 100.0;
	TestEqual(TEXT("due again: magic mode asked"), Look(2.0), TArray<FString>({AskMagic}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	Step(0.1);
	BS::Answer(BS::ErrorMana, Now);
	Step(0.1);
	BS::Answer(BS::ErrorMana, Now);
	TestEqual(TEXT("nothing cast: peace mode asked all the same"), Step(0.1), TArray<FString>({AskPeace}));
	W.ConfirmedMode = Peace;
	Step(0.5);
	TestTrue(TEXT("back in peace mode"), !BS::HasModeWork() && BS::NumPeaceReturns() == 3);
	// Magic mode not answered: given up after the wait, the slot held back, nothing cast.
	Now += 100.0;
	TestEqual(TEXT("due again: magic mode asked"), Look(2.0), TArray<FString>({AskMagic}));
	TestEqual(TEXT("no answer in the wait: given up, nothing asked"), Step(BS::ModeWaitSeconds + 1.0), None);
	TestTrue(TEXT("given up, held back"), !BS::HasModeWork() && !BS::IsRunning() && BS::HoldLeft(0, Place, Now) > 0.0);
	// A run started in magic mode never changes the mode.
	W.ConfirmedMode = Magic;
	Now += 100.0;
	TestEqual(TEXT("in magic mode: cast at once, no mode asked"), Look(2.0), TArray<FString>({TEXT("cast 101")}));
	BS::Answer(0, Now);
	Step(0.1);
	BS::Answer(0, Now);
	TestEqual(TEXT("its end: no mode asked"), Step(0.1), None);
	TestTrue(TEXT("no way back for a run from magic mode"), !BS::HasModeWork() && BS::NumPeaceReturns() == 3);
	// Step A: Autocast alone (Buff While Idle off) from peace mode, not idle: a buff under 5 minutes: magic mode, the cast, peace mode.
	SB::SetBuffsIdle(0, Place, false, TEXT("test"));
	W.ConfirmedMode = Peace;
	Facts.bStill = false;
	Facts.Enchantments = {{1, 100, 299.0}, {2, 100, 3600.0}};
	Now += 100.0;
	TestFalse(TEXT("row off, moving: not idle"), BS::IsIdle(W, Facts, Now + 2.0));
	TestEqual(TEXT("row off, under 5 minutes: magic mode asked"), Look(2.0), TArray<FString>({AskMagic}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	TestTrue(TEXT("row off: the run of the one due spell"), BS::IsRunning() && BS::ProgressText() == TEXT("Buffing: 1 of 1"));
	TestEqual(TEXT("row off: the cast"), Step(0.1), TArray<FString>({TEXT("cast 101")}));
	BS::Answer(0, Now);
	TestEqual(TEXT("row off: the run ended, peace mode asked"), Step(0.1), TArray<FString>({AskPeace}));
	W.ConfirmedMode = Peace;
	Step(0.5);
	TestTrue(TEXT("row off: back in peace mode"), !BS::HasModeWork() && BS::NumPeaceReturns() == 4);
	// All over 5 minutes: nothing. Melee mode: it waits (red).
	Facts.Enchantments = {{1, 100, 3600.0}, {2, 100, 3600.0}};
	Now += 100.0;
	TestEqual(TEXT("row off, all over 5 minutes: nothing"), Look(2.0), None);
	Facts.Enchantments = {{1, 100, 299.0}, {2, 100, 299.0}};
	// Automation build B: melee mode with a caster held, not in a fight: the way to the run begins with peace mode (its own test is
	// CasterRun); stopped on the way, it goes back to melee mode.
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	TestEqual(TEXT("melee mode, due: peace mode asked first"), Look(2.0), TArray<FString>({AskPeace}));
	TestTrue(TEXT("melee mode: green, on the way"), SB::EssenceMarksAt(Place).bCast && BS::AutoWait(W, Facts, Now) == BS::EWait::Running && BS::IsPreparing());
	BS::Stop(TEXT("test"));
	W.ConfirmedMode = Peace;
	Step(0.5);
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	Step(0.5);
	TestTrue(TEXT("back in melee mode, nothing under way"), !BS::HasModeWork() && !BS::IsRunning());
	Now += 100.0;
	// No caster held in peace mode and none of its Casting Items carried: nothing (automation build B: one listed is wielded).
	W.ConfirmedMode = Peace;
	W.HeldCaster = 0;
	TestEqual(TEXT("peace mode, no caster, due: nothing"), Look(2.0), None);
	TestTrue(TEXT("no caster: red"), SB::EssenceMarksAt(Place).bPaused && !BS::HasModeWork());
	W.HeldCaster = Caster;
	// A fight in the last 10 s: it waits in peace mode too.
	Facts.HitAt = Now - 5.0;
	TestEqual(TEXT("peace mode, a fight 5 s ago: nothing"), Look(2.0), None);
	TestTrue(TEXT("the fight wait"), BS::AutoWait(W, Facts, Now) == BS::EWait::Fight);
	Facts.HitAt = -1.e9;
	TestFalse(TEXT("no item was touched in the whole test"), bItemTouched);
	BS::Stop(TEXT("test"));
	SB::SetWorldForTests({});
	return true;
}

// Automation build 3 second changes (gvbz, 2026-12-05): Examine, the first row of a slot's menu, before Set Key...: on a slot that holds
// a spell (the wand spell slot with a spell included) or a carried item, and on an item slot of the Auxiliary Menu. Not on attack, target
// self, macro, element changer and Buff Sequence slots, a wand slot with no spell, an item that is not carried, or a blank slot. The row
// opens the examine window of that kind.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsExamineRowsTest, "ACE.Personal.UI.ShortcutBars.ExamineRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsExamineRowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsExamineRows"));
	F.Use.ExamineItem = [&F](int32 Guid) { F.Calls.Add(FString::Printf(TEXT("examine item %08X"), uint32(Guid))); };
	F.Use.ExamineSpell = [&F](int32 Spell) { F.Calls.Add(FString::Printf(TEXT("examine spell %d"), Spell)); return true; };
	SB::FWorld W = MagicWorld();
	SB::SetWorldForTests(W);
	SB::SetRows(2);
	const FString Row = SB::ExamineRow;
	TestEqual(TEXT("the row's word"), Row, FString(TEXT("Examine")));
	const int32 Spell = PlaceOf(0, 0), Wand = PlaceOf(0, 1), WandNone = PlaceOf(0, 2), Carried = PlaceOf(0, 3), Attack = PlaceOf(0, 4), Self = PlaceOf(0, 5), Macro = PlaceOf(0, 6),
		Changer = PlaceOf(0, 7), Buffs = PlaceOf(0, 8), Blank = PlaceOf(0, 9), Gone = PlaceOf(0, 10);
	SB::Bind(Spell, FSlot::MakeSpell(1790, TEXT("Spell"), 0), TEXT("test"));
	SB::Bind(Wand, FSlot::MakeWand(2054, TEXT("Wand Spell"), 0), TEXT("test"));
	SB::Bind(WandNone, FSlot::MakeWand(), TEXT("test"));
	SB::BindItem(Carried, 0x80000010, TEXT("test"));
	SB::Bind(Attack, FSlot::MakeAttack(false, HeightMedium), TEXT("test"));
	SB::Bind(Self, FSlot::MakeSelf(), TEXT("test"));
	SB::Bind(Macro, FSlot::MakeMacro(TEXT("M"), 0x06001234, TEXT("/say hi"), 0), TEXT("test"));
	SB::Bind(Changer, FSlot::MakeChanger(0), TEXT("test"));
	SB::BindBuffs(Buffs, TEXT("test"));
	SB::BindItem(Gone, 0x80000020, TEXT("test"));
	// With the row: first, before Set Key....
	for (const int32 Place : {Spell, Wand, Carried, Gone})
	{
		const TArray<FString> Items = SB::MenuItems(false, Place);
		// Automation build B changes: Examine first everywhere; on a wand spell slot (a function's) Edit Macro... right after it.
		TestTrue(FString::Printf(TEXT("place %d: Examine first, then Set Key... (Edit Macro... on a wand spell slot)"), Place + 1), Items.Num() == 4 && Items[0] == Row
			&& Items[1] == (Place == Wand ? TEXT("Edit Macro...") : TEXT("Set Key...")));
		TestTrue(FString::Printf(TEXT("place %d: the row can be picked"), Place + 1), SB::MenuRowEnabled(Place, Row));
	}
	// Without it.
	for (const int32 Place : {WandNone, Attack, Self, Macro, Changer, Buffs, Blank})
	{
		TestFalse(FString::Printf(TEXT("place %d: no Examine"), Place + 1), SB::MenuItems(false, Place).Contains(Row));
	}
	TestEqual(TEXT("a Buff Sequence slot's rows: Edit Macro... first (automation build B)"), SB::MenuItems(false, Buffs),
		TArray<FString>({TEXT("Edit Macro..."), TEXT("Set Key..."), TEXT("Clear Slot"), TEXT("Autocast"), TEXT("Buff While Idle")}));
	TestEqual(TEXT("a blank slot's rows as before"), SB::MenuItems(false, Blank), TArray<FString>({TEXT("Set Key..."), TEXT("Add Macro..."), TEXT("Clear Slot")}));
	// The row opens the examine window of that kind.
	F.Calls.Reset();
	SB::PickMenu(false, Spell, Row, TEXT("test"));
	SB::PickMenu(false, Wand, Row, TEXT("test"));
	SB::PickMenu(false, Carried, Row, TEXT("test"));
	TestEqual(TEXT("a spell, the wand's spell, an item"), F.Calls, TArray<FString>({TEXT("examine spell 1790"), TEXT("examine spell 2054"), TEXT("examine item 80000010")}));
	F.Calls.Reset();
	SB::PickMenu(false, Attack, Row, TEXT("test"));
	SB::PickMenu(false, Blank, Row, TEXT("test"));
	TestEqual(TEXT("picked where it is not offered: nothing"), F.Calls.Num(), 0);
	// An item that is no longer carried: no row.
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == 0x80000020; });
	SB::SetWorldForTests(W);
	TestFalse(TEXT("an item that is not carried: no Examine"), SB::MenuItems(false, Gone).Contains(Row));
	TestTrue(TEXT("the carried one keeps it"), SB::MenuItems(false, Carried).Contains(Row));
	// The Auxiliary Menu: an item slot has it, a blank one not.
	F.AuxItems[2] = 0x80000010;
	TestEqual(TEXT("an item slot of the Auxiliary Menu"), SB::MenuItems(true, 2), TArray<FString>({TEXT("Examine"), TEXT("Set Key..."), TEXT("Clear Slot")}));
	TestEqual(TEXT("a blank slot of the Auxiliary Menu"), SB::MenuItems(true, 3), TArray<FString>({TEXT("Set Key..."), TEXT("Clear Slot")}));
	F.Calls.Reset();
	SB::PickMenu(true, 2, Row, TEXT("test"));
	TestEqual(TEXT("the Auxiliary Menu's Examine: the item"), F.Calls, TArray<FString>({TEXT("examine item 80000010")}));
	SB::SetWorldForTests({});
	return true;
}

// Automation build 3 second changes, pictures (-RenderOffscreen): the menu of a spell slot and of an item slot of the Shortcut Menu,
// with Examine first, at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAuto3Fix2PicturesTest, "ACE.Personal.UI.ShortcutBars.Auto3Fix2Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAuto3Fix2PicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAuto3Fix2Pictures"));
	const FString Out = PictureDir() / TEXT("Auto3Fix2");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	struct FLook
	{
		const TCHAR* Name;
		int32 Place;
		TArray<FString> Rows;
	};
	const FLook Looks[] = {
		{TEXT("Auto3Fix2_Menu_SpellSlot"), PlaceOf(0, 0), {TEXT("Examine"), TEXT("Set Key..."), TEXT("Add Macro..."), TEXT("Clear Slot")}},
		{TEXT("Auto3Fix2_Menu_ItemSlot"), PlaceOf(0, 1), {TEXT("Examine"), TEXT("Set Key..."), TEXT("Add Macro..."), TEXT("Clear Slot")}},
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1300.f, Step), Css(600.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		const int32 M = Css(24.f, Step);
		for (const FLook& Look : Looks)
		{
			PersonalUIWindows::CloseAll();
			Desk.SetSaved(SB::MainId, nullptr);
			Desk.SetSaved(SB::AuxId, nullptr);
			SB::SetCharacterForTests(Server, Player + 11);
			SB::SetRows(1);
			SB::SetPage(0, TEXT("picture"));
			for (int32 P = 0; P < Places; ++P)
			{
				SB::Clear(P, TEXT("picture"));
			}
			SB::SetWorldForTests(MagicWorld());
			SB::Bind(PlaceOf(0, 0), FSlot::MakeSpell(1790, TEXT("Spell"), 0), TEXT("picture"));
			SB::BindItem(PlaceOf(0, 1), 0x80000010, TEXT("picture"));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[DeskRoot()];
			SB::SetMenuScale(100, TEXT("picture"));
			SB::SyncWindowsForTests();
			PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
			Desk.MoveTo(SB::MainId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			PersonalUIWindows::SetPinned(SB::MainId, false);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
			if (!TestTrue(FString::Printf(TEXT("%s: %s: the Shortcut Menu"), *At, Look.Name), Bar.IsValid()))
			{
				continue;
			}
			Render(Scene, Screen);
			const TSharedPtr<SPersonalUIShortcutSlot> Slot = Bar->GetSlot(Look.Place);
			if (!TestTrue(FString::Printf(TEXT("%s: %s: the slot"), *At, Look.Name), Slot.IsValid() && Slot->IsFilled()))
			{
				continue;
			}
			const FIntRect SlotRect = RectOf(Slot);
			Bar->OpenMenu(Look.Place, FVector2D(SlotRect.Min.X + Css(20.f, Step), SlotRect.Max.Y + Css(6.f, Step)));
			Render(Scene, Screen);
			const FPicture Picture = Render(Scene, Screen);
			FIntRect WindowRect = Desk.Rect(SB::MainId);
			WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
			FIntRect Shown(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
			const TSharedPtr<SWidget> Menu = Bar->GetMenu();
			if (TestTrue(FString::Printf(TEXT("%s: %s: the slot's menu is open"), *At, Look.Name), Menu.IsValid()))
			{
				const FIntRect MenuRect = RectOf(Menu);
				Shown.Max = FIntPoint(FMath::Max(Shown.Max.X, MenuRect.Max.X + M), FMath::Max(Shown.Max.Y, MenuRect.Max.Y + M));
				TestTrue(FString::Printf(TEXT("%s: %s: the menu lies in the picture"), *At, Look.Name), MenuRect.Area() > 0 && MenuRect.Max.X <= Screen.X && MenuRect.Max.Y <= Screen.Y);
			}
			TestEqual(FString::Printf(TEXT("%s: %s: the menu's rows"), *At, Look.Name), SB::MenuItems(false, Look.Place), Look.Rows);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Look.Name), Crop(Picture, Shown));
			if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
			{
				A->Close();
			}
		}
	}
	SB::SetWorldForTests({});
	PersonalUIScale::SetTestStep(0);
	return true;
}

// Automation build 3 step A (gvbz, 2026-12-06): one Autocast of a kind per character, across all eight pages. While one Buff Sequence slot
// has it, every other Buff Sequence slot's row is not available (and its switch refused) until it is turned off where it is on; the same
// for essence slots; the two kinds are apart. A slot cleared, dragged out or bound over gives the right up; a drag on the bar moves the
// slot with its right; a slot put in a place (a copy) never brings it. A file with more than one of a kind: the first in page order keeps it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsOneAutocastTest, "ACE.Personal.UI.ShortcutBars.OneAutocast",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsOneAutocastTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsOneAutocast"));
	RecordCalls(F);
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::Melee));
	W.bPetOut = true;
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const FString Row = TEXT("Autocast");
	// Buff Sequence slots on page 1 (two) and page 8 (one); essences on page 1 and page 8.
	const int32 A = PlaceOf(0, 0), B = PlaceOf(0, 3), E1 = PlaceOf(1, 0);
	SB::BindBuffs(A, TEXT("test"));
	SB::BindBuffs(B, TEXT("test"));
	// Plan 51: the essences' Autocast is the Summon slots'.
	BindSummon(0, E1, W, {Essence});
	SB::SetPage(7, TEXT("test"));
	SB::BindBuffs(A, TEXT("test"));
	BindSummon(7, E1, W, {Essence2});
	SB::SetPage(0, TEXT("test"));
	// The first Buff Sequence slot on: the others' rows are not available, on its page and on page 8; their switch is refused.
	SB::PickMenu(false, A, Row, TEXT("test"));
	TestTrue(TEXT("on: its own row available, checked"), SB::Book().Shown(A).bAutocast && SB::MenuRowEnabled(A, Row) && !SB::IsAutocastTaken(0, A));
	TestTrue(TEXT("the other slot on its page: not available"), !SB::MenuRowEnabled(B, Row) && SB::IsAutocastTaken(0, B));
	SB::PickMenu(false, B, Row, TEXT("test"));
	TestTrue(TEXT("a click on it does nothing; the switch is refused"), !SB::Book().Shown(B).bAutocast && !SB::SetBuffsAutocast(0, B, true, TEXT("test")) && !SB::Book().Shown(B).bAutocast);
	TestTrue(TEXT("page 8's slot: not available, refused"), SB::IsAutocastTaken(7, A) && !SB::SetBuffsAutocast(7, A, true, TEXT("test")) && !SB::Book().At(7, A).bAutocast);
	// Buff While Idle stays with its own slot's Autocast.
	TestTrue(TEXT("Buff While Idle: on the slot that has Autocast only"), SB::MenuRowEnabled(A, TEXT("Buff While Idle")) && !SB::MenuRowEnabled(B, TEXT("Buff While Idle")));
	// The essence's kind is apart: its row is available and on, the Buff Sequence slot keeps its own.
	TestTrue(TEXT("an essence's row is available"), SB::MenuRowEnabled(E1, Row));
	SB::PickMenu(false, E1, Row, TEXT("test"));
	TestTrue(TEXT("the essence on, the Buff Sequence slot still on"), SB::Book().Shown(E1).bAutocast && SB::Book().Shown(A).bAutocast);
	TestTrue(TEXT("page 8's essence: not available, refused"), SB::IsAutocastTaken(7, E1) && !SB::SetEssenceRow(7, E1, true, true, TEXT("test")) && !SB::Book().At(7, E1).bAutocast);
	// Plan 51: Autofill Spirit is not an Autocast row (a check box of Summon's options): switched on the other Summon slot.
	SB::SetPage(7, TEXT("test"));
	TestTrue(TEXT("the other Summon: Autocast not available, Autofill Spirit can be switched"), !SB::MenuRowEnabled(E1, Row) && SB::SetEssenceRow(7, E1, false, true, TEXT("test")));
	SB::PickMenu(false, E1, Row, TEXT("test"));
	TestTrue(TEXT("a click on page 8's essence row: nothing"), !SB::Book().Shown(E1).bAutocast && SB::Book().At(0, E1).bAutocast);
	SB::SetPage(0, TEXT("test"));
	// Turned off where it is on: the others are available again.
	SB::PickMenu(false, A, Row, TEXT("test"));
	TestTrue(TEXT("off: every Buff Sequence row available"), !SB::IsAutocastTaken(0, B) && !SB::IsAutocastTaken(7, A) && SB::MenuRowEnabled(B, Row));
	SB::PickMenu(false, B, Row, TEXT("test"));
	TestTrue(TEXT("the second slot takes it"), SB::Book().Shown(B).bAutocast && SB::IsAutocastTaken(0, A));
	// A drag on the bar moves the slot and its right with it; the count stays one.
	const int32 C = PlaceOf(0, 7);
	SB::SwapPlaces(B, C, TEXT("drag"));
	TestTrue(TEXT("dragged on the bar: the right moves with the slot"), SB::Book().Shown(C).bAutocast && SB::Book().Shown(B).IsEmpty() && SB::IsAutocastTaken(0, A));
	// Dragged out: the right is given up.
	SB::Clear(C, TEXT("drag out"));
	TestTrue(TEXT("dragged out: available on the others"), !SB::IsAutocastTaken(0, A) && !SB::IsAutocastTaken(7, A));
	// Cleared.
	SB::PickMenu(false, A, Row, TEXT("test"));
	SB::PickMenu(false, A, TEXT("Clear Slot"), TEXT("test"));
	TestTrue(TEXT("cleared: available on page 8"), SB::Book().Shown(A).IsEmpty() && !SB::IsAutocastTaken(7, A));
	// Bound over.
	SB::SetPage(7, TEXT("test"));
	SB::PickMenu(false, A, Row, TEXT("test"));
	TestTrue(TEXT("page 8's slot on"), SB::Book().Shown(A).bAutocast);
	SB::SetPage(0, TEXT("test"));
	SB::BindBuffs(A, TEXT("test"));
	TestTrue(TEXT("a new Buff Sequence slot: off, not available"), !SB::Book().Shown(A).bAutocast && SB::IsAutocastTaken(0, A));
	SB::SetPage(7, TEXT("test"));
	SB::Bind(A, FSlot::MakeSpell(101, TEXT("Spell 101"), 0), TEXT("test"));
	SB::SetPage(0, TEXT("test"));
	TestFalse(TEXT("bound over: available"), SB::IsAutocastTaken(0, A));
	// A copy of a slot with Autocast on, put in a place: it comes with Autocast off (and Buff While Idle).
	SB::PickMenu(false, A, Row, TEXT("test"));
	SB::SetBuffsIdle(0, A, true, TEXT("test"));
	FSlot Copy = SB::Book().Shown(A);
	TestTrue(TEXT("the copy is of a slot with both on"), Copy.bAutocast && Copy.bIdle);
	SB::Bind(PlaceOf(2, 5), Copy, TEXT("drag"));
	TestTrue(TEXT("a copy never carries Autocast on"), SB::Book().Shown(PlaceOf(2, 5)).Kind == EKind::Buffs && !SB::Book().Shown(PlaceOf(2, 5)).bAutocast
		&& !SB::Book().Shown(PlaceOf(2, 5)).bIdle && SB::Book().Shown(A).bAutocast);
	int32 Buffs = 0, Essences = 0;
	for (const FSlot& S : SB::Book().Slots)
	{
		Buffs += S.bAutocast && S.Kind == EKind::Buffs;
		Essences += S.bAutocast && S.Kind == EKind::Summon;
	}
	TestTrue(TEXT("one of each kind in the book"), Buffs == 1 && Essences == 1);
	// The load: a file with more than one of a kind keeps the first in page order of each (Buff While Idle goes with the others).
	{
		FBook Many = SB::Book();
		Many.At(0, PlaceOf(2, 5)).bAutocast = true;
		Many.At(0, PlaceOf(2, 5)).bIdle = true;
		Many.At(7, E1).bAutocast = true;
		FSlot Late = FSlot::MakeBuffs();
		Late.bAutocast = true;
		Many.At(5, PlaceOf(3, 11)) = Late;
		TestEqual(TEXT("the keeper counted"), KeepOneAutocast(Many), 3);
		FBook Many2 = SB::Book();
		Many2.At(0, PlaceOf(2, 5)).bAutocast = true;
		Many2.At(0, PlaceOf(2, 5)).bIdle = true;
		Many2.At(7, E1).bAutocast = true;
		Many2.At(5, PlaceOf(3, 11)) = Late;
		FBook Back;
		FString Error;
		TArray<FString> Problems;
		TestTrue(TEXT("read"), FromJson(ToJson(Many2), Back, Error, &Problems));
		TestTrue(TEXT("page 1's first Buff Sequence slot keeps it (A before row 3)"), Back.At(0, A).bAutocast && Back.At(0, A).bIdle);
		TestTrue(TEXT("the other Buff Sequence slots: off, Buff While Idle with it"), !Back.At(0, PlaceOf(2, 5)).bAutocast && !Back.At(0, PlaceOf(2, 5)).bIdle && !Back.At(5, PlaceOf(3, 11)).bAutocast);
		TestTrue(TEXT("the first essence keeps it, page 8's is off"), Back.At(0, E1).bAutocast && !Back.At(7, E1).bAutocast);
		TestEqual(TEXT("a line for each turned off"), Problems.Num(), 3);
		AddInfo(FString::Join(Problems, TEXT("; ")));
		// Through the character's file, at load.
		TestTrue(TEXT("written"), SaveFile(Many2, SB::FilePath()));
		SB::SetCharacterForTests(Server, Player);
		TestTrue(TEXT("loaded: one of each kind"), SB::Book().At(0, A).bAutocast && !SB::Book().At(0, PlaceOf(2, 5)).bAutocast && !SB::Book().At(5, PlaceOf(3, 11)).bAutocast
			&& SB::Book().At(0, E1).bAutocast && !SB::Book().At(7, E1).bAutocast);
	}
	SB::SetWorldForTests({});
	return true;
}

// Automation build 3 step A, pictures at each test step (-RenderOffscreen): the menu of a Buff Sequence slot and of an essence slot whose Autocast row
// is not available (another slot of its kind, on page 1, has it on).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAuto3APicturesTest, "ACE.Personal.UI.ShortcutBars.Auto3APictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAuto3APicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAuto3APictures"));
	const FString Out = PictureDir() / TEXT("Auto3A");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	struct FLook
	{
		const TCHAR* Name;
		bool bEssence;
	};
	const FLook Looks[] = {{TEXT("Auto3A_Menu_BuffSequence_NotAvailable"), false}, {TEXT("Auto3A_Menu_Essence_NotAvailable"), true}};
	const int32 Holder = PlaceOf(0, 0), Shown = PlaceOf(0, 1);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
	PersonalUIScale::SetTestStep(Step);
	const FIntPoint Screen(Css(1300.f, Step), Css(600.f, Step));
	Desk.SetScreen(Screen, Step);
	Desk.Options = FPersonalUIDeskOptions();
	const int32 M = Css(24.f, Step);
	for (const FLook& Look : Looks)
	{
		PersonalUIWindows::CloseAll();
		Desk.SetSaved(SB::MainId, nullptr);
		Desk.SetSaved(SB::AuxId, nullptr);
		SB::SetCharacterForTests(Server, Player + 12);
		SB::SetRows(1);
		SB::SetPage(0, TEXT("picture"));
		for (int32 P = 0; P < Places; ++P)
		{
			SB::Clear(P, TEXT("picture"));
		}
		SB::FWorld W = Look.bEssence ? EssenceWorld(int32(ACECombatMode::Melee)) : MagicWorld();
		W.bPetOut = true;
		SB::SetWorldForTests(W);
		if (Look.bEssence)
		{
			BindSummon(0, Holder, W, {Essence});
			BindSummon(0, Shown, W, {Essence2});
			SB::SetEssenceRow(0, Holder, true, true, TEXT("picture"));
		}
		else
		{
			SB::BindBuffs(Holder, TEXT("picture"));
			SB::BindBuffs(Shown, TEXT("picture"));
			SB::SetBuffsAutocast(0, Holder, true, TEXT("picture"));
		}
		TestTrue(FString::Printf(TEXT("%s: the shown slot's Autocast is not available"), Look.Name), !SB::MenuRowEnabled(Shown, TEXT("Autocast")) && SB::Book().Shown(Holder).bAutocast);
		const TSharedRef<SWidget> Scene = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		SB::SetMenuScale(100, TEXT("picture"));
		SB::SyncWindowsForTests();
		PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
		Desk.MoveTo(SB::MainId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
		PersonalUIWindows::SetPinned(SB::MainId, false);
		const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
		if (!TestTrue(FString::Printf(TEXT("%s: the Shortcut Menu"), Look.Name), Bar.IsValid()))
		{
			continue;
		}
		Render(Scene, Screen);
		const TSharedPtr<SPersonalUIShortcutSlot> Slot = Bar->GetSlot(Shown);
		if (!TestTrue(FString::Printf(TEXT("%s: the slot"), Look.Name), Slot.IsValid() && Slot->IsFilled()))
		{
			continue;
		}
		const FIntRect SlotRect = RectOf(Slot);
		Bar->OpenMenu(Shown, FVector2D(SlotRect.Min.X + Css(20.f, Step), SlotRect.Max.Y + Css(6.f, Step)));
		Render(Scene, Screen);
		const FPicture Picture = Render(Scene, Screen);
		FIntRect WindowRect = Desk.Rect(SB::MainId);
		WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
		FIntRect Area(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
		const TSharedPtr<SWidget> Menu = Bar->GetMenu();
		if (TestTrue(FString::Printf(TEXT("%s: the slot's menu is open"), Look.Name), Menu.IsValid()))
		{
			const FIntRect MenuRect = RectOf(Menu);
			Area.Max = FIntPoint(FMath::Max(Area.Max.X, MenuRect.Max.X + M), FMath::Max(Area.Max.Y, MenuRect.Max.Y + M));
		}
		SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Look.Name), Crop(Picture, Area));
		if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
		{
			A->Close();
		}
	}
	}
	SB::SetWorldForTests({});
	PersonalUIScale::SetTestStep(0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Automation build B (gvbz, 2026-12-06): the New Macro window's function selector and the one choice

namespace PersonalUIShortcutBarsTests
{
	/** The macro window open for a place of the page shown (null when it did not open). */
	TSharedPtr<SPersonalUIShortcutMacroWindow> OpenMacro(int32 Place)
	{
		SB::OpenMacroWindow(Place, TEXT("test"));
		return StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	}
}

// The window: its title, the heading over the macro part, the ten cells in their order with their names as tooltips, the chosen
// function's name; the one choice (a function empties the macro part, a macro icon or typing clears the function); Save Macro for
// each function and for a macro; a function's slot holds no macro information; the window's height.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMacroFunctionsTest, "ACE.Personal.UI.ShortcutBars.MacroFunctions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMacroFunctionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::EChoice;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMacroFunctions"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	FPersonalUIConfirmForm Asked;
	TFunction<void(const FString&)> Answer;
	SB::SetAskForTests([&Asked, &Answer](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer) { Asked = Form; Answer = MoveTemp(OnAnswer); return true; });
	ON_SCOPE_EXIT { SB::SetAskForTests(nullptr); };
	const int32 Place = PlaceOf(1, 4);
	TSharedPtr<SPersonalUIShortcutMacroWindow> W = OpenMacro(Place);
	if (!TestTrue(TEXT("the window"), W.IsValid()))
	{
		return false;
	}
	FHitScene Scene(SNew(SPersonalUIScaler)[W.ToSharedRef()], FIntPoint(900, 1100));
	Scene.Paint();
	// An empty slot: New Macro, nothing chosen, the main pack's icon as before.
	TestTrue(TEXT("New Macro for an empty slot"), !W->IsEditing() && W->GetChoice() == EChoice::None && !W->GetFunction().IsSet()
		&& W->GetIcon() == uint32(MainPackIcon));
	// Automation build B tabs: no heading over the macro part; the cells on the Function tab under Function Type.
	TestFalse(TEXT("no heading over the macro part"), W->GetPlaced().Contains(TEXT("heading custom")));
	W->ShowTab(PersonalUIShortcutMacro::ETab::Function, TEXT("test"));
	Scene.Paint();
	// The ten cells in one row, in their order, under the heading, the names as tooltips; no red function buttons. Automation build C:
	// thirteen, the three recovery functions after Buff Sequence. Plan 51: fourteen, Auto Buff in Buff Sequence's cell, Summon last.
	const TCHAR* Names[] = {TEXT("Melee High"), TEXT("Melee Medium"), TEXT("Melee Low"), TEXT("Missile High"), TEXT("Missile Medium"), TEXT("Missile Low"),
		TEXT("Target Self"), TEXT("Wand Spell"), TEXT("Element Changer"), TEXT("Auto Buff"), TEXT("Health Recovery"), TEXT("Stamina Recovery"), TEXT("Mana Recovery"),
		TEXT("Summon")};
	TestEqual(TEXT("fourteen cells"), W->GetFunctionCells().Num(), 14);
	const FIntRect Heading = W->GetPlaced().FindRef(TEXT("heading Function Type"));
	for (int32 I = 0; I < 14 && W->GetFunctionCells().Num() == 14; ++I)
	{
		const FIntRect* R = W->GetPlaced().Find(FString::Printf(TEXT("function %s"), Names[I]));
		const FIntRect* Prev = I ? W->GetPlaced().Find(FString::Printf(TEXT("function %s"), Names[I - 1])) : nullptr;
		TestTrue(FString::Printf(TEXT("%s: cell %d, 40 square, under the heading, right of the one before"), Names[I], I + 1), R && R->Width() == 40 && R->Height() == 40
			&& R->Min.Y > Heading.Max.Y && (!Prev || (R->Min.Y == Prev->Min.Y && R->Min.X >= Prev->Max.X)));
		TestEqual(FString::Printf(TEXT("%s: its tooltip"), Names[I]), W->GetFunctionCells()[I]->GetTooltipTitle().ToString(), FString(Names[I]));
		TestFalse(FString::Printf(TEXT("%s: no red button"), Names[I]), W->GetButton(Names[I]).IsValid());
	}
	TestEqual(TEXT("no function: no name under the row"), W->GetFunctionText(), FString());
	TestEqual(TEXT("no options: the body 639 high (one height)"), W->BodyHeightPx(), Css(639.f, 100));
	// A macro typed, then a function chosen: the macro part emptied and its icon cleared.
	W->GetNameInput()->SetText(FText::FromString(TEXT("Home")));
	W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom")));
	W->GetDelayInput()->SetText(FText::FromString(TEXT("250")));
	Scene.Paint();
	TestTrue(TEXT("typing: the macro chosen"), W->GetChoice() == EChoice::Macro);
	Scene.Click(Middle(RectOf(W->GetFunctionCells()[int32(EFunction::MeleeLow)])));
	TestTrue(TEXT("a cell's click: Melee Low chosen, its name under the row"), W->GetFunction() == TOptional<EFunction>(EFunction::MeleeLow) && W->GetFunctionText() == TEXT("Melee Low"));
	TestTrue(TEXT("the macro part emptied: no icon, no name, no commands, the delay 0"), W->GetChoice() == EChoice::Function && W->GetIcon() == 0u
		&& W->GetNameInput()->GetText().IsEmpty() && W->GetCommandsInput()->GetText().IsEmpty() && W->GetDelayInput()->GetText().ToString() == TEXT("0"));
	Scene.Paint();
	bool bAnyIconSelected = false;
	for (const TSharedPtr<SPersonalUIItemSlot>& S : W->GetGridSlots())
	{
		bAnyIconSelected |= S->GetOutlineName() != NAME_None;
	}
	TestFalse(TEXT("no macro icon selected while a function is"), bAnyIconSelected);
	// A macro icon picked (on the Macro tab): the function cleared.
	W->ShowTab(PersonalUIShortcutMacro::ETab::Macro, TEXT("test"));
	Scene.Paint();
	Scene.Click(Middle(RectOf(W->GetGridSlots()[3])));
	TestTrue(TEXT("a macro icon: the function cleared"), W->GetChoice() == EChoice::Macro && !W->GetFunction().IsSet() && W->GetIcon() == uint32(0x06001003)
		&& W->GetFunctionText().IsEmpty());
	// And back: a function, then typing in the name clears it (the icon back to the default).
	W->ChooseFunction(EFunction::TargetSelf);
	TestTrue(TEXT("Target Self chosen"), W->GetFunction() == TOptional<EFunction>(EFunction::TargetSelf) && W->GetIcon() == 0u);
	W->GetNameInput()->SetText(FText::FromString(TEXT("H")));
	TestTrue(TEXT("typing in the name: the function cleared, the default icon"), W->GetChoice() == EChoice::Macro && !W->GetFunction().IsSet()
		&& W->GetIcon() == uint32(MainPackIcon));
	W->ChooseFunction(EFunction::TargetSelf);
	W->GetCommandsInput()->SetText(FText::FromString(TEXT("/a")));
	TestTrue(TEXT("typing in the commands: the function cleared"), W->GetChoice() == EChoice::Macro);
	W->ChooseFunction(EFunction::TargetSelf);
	W->GetDelayInput()->SetText(FText::FromString(TEXT("5")));
	TestTrue(TEXT("typing in the delay: the function cleared"), W->GetChoice() == EChoice::Macro);
	W->ChooseFunction(EFunction::TargetSelf);
	W->SetSearch(TEXT("Mana"));
	W->SetAll(false);
	W->TurnPage(1);
	TestTrue(TEXT("browsing the icons (search, radio, pages) keeps the function"), W->GetFunction() == TOptional<EFunction>(EFunction::TargetSelf));
	W->SetSearch(FString());
	W->SetAll(true);
	W->Cancel(TEXT("test"));
	// Save Macro for each function: the slot holds it, and no macro information.
	SB::FWorld World = MagicWorld();
	World.HeldCaster = 0x80000500;
	World.HeldCasterSpell = 1790;
	SB::SetWorldForTests(World);
	struct FCase
	{
		EFunction Function;
		EKind Kind;
		int32 Height;
	};
	const FCase Cases[] = {{EFunction::MeleeHigh, EKind::Melee, HeightHigh}, {EFunction::MeleeMedium, EKind::Melee, HeightMedium}, {EFunction::MeleeLow, EKind::Melee, HeightLow},
		{EFunction::MissileHigh, EKind::Missile, HeightHigh}, {EFunction::MissileMedium, EKind::Missile, HeightMedium}, {EFunction::MissileLow, EKind::Missile, HeightLow},
		{EFunction::TargetSelf, EKind::Self, 0}, {EFunction::WandSpell, EKind::Wand, 0}, {EFunction::BuffSequence, EKind::Buffs, 0}};
	for (const FCase& C : Cases)
	{
		SB::Clear(Place, TEXT("test"));
		W = OpenMacro(Place);
		W->GetNameInput()->SetText(FText::FromString(TEXT("Leftover")));
		W->ChooseFunction(C.Function);
		const FString Name = PersonalUIShortcutMacro::FunctionName(C.Function);
		TestTrue(Name + TEXT(": saved"), W->Save() && !SB::IsMacroWindowOpen());
		const FSlot& S = SB::Book().Shown(Place);
		TestTrue(Name + TEXT(": the slot holds it"), S.Kind == C.Kind && (C.Height == 0 || S.Height == C.Height) && (C.Kind == EKind::Wand ? S.Spell == 1790 : S.Title() == Name));
		TestTrue(Name + TEXT(": no macro information"), S.MacroText.IsEmpty() && S.MacroDelayMs == 0 && (C.Kind == EKind::Wand || S.Name.IsEmpty()));
		// Edit Macro... on it: Edit Macro, the function chosen, the macro part empty.
		W = OpenMacro(Place);
		Scene.Paint();
		TestTrue(Name + TEXT(": Edit Macro with it chosen and the macro part empty"), W->IsEditing() && W->GetFunction() == TOptional<EFunction>(C.Function)
			&& W->GetIcon() == 0u && W->GetNameInput()->GetText().IsEmpty() && W->GetCommandsInput()->GetText().IsEmpty() && W->GetDelayInput()->GetText().ToString() == TEXT("0"));
		W->Cancel(TEXT("test"));
	}
	// The file of a function's slot holds no macro information.
	{
		const TSharedRef<FJsonObject> Json = ToJson(SB::Book());
		FString Text;
		FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Text));
		TestFalse(TEXT("the file: no macro fields for the functions' slots"), Text.Contains(TEXT("\"macro\"")) || Text.Contains(TEXT("delay_ms")) || Text.Contains(TEXT("Leftover")));
	}
	// Element Changer: its question on Save Macro; No keeps the window; Yes binds the seven and closes it.
	SB::Clear(Place, TEXT("test"));
	W = OpenMacro(Place);
	W->ChooseFunction(EFunction::ElementChanger);
	W->Save();
	TestEqual(TEXT("Element Changer asks on Save Macro"), Asked.Text, FString(TEXT("Replace slots 1 to 7 of the top row on this page?")));
	if (Answer)
	{
		Answer(TEXT("No"));
	}
	TestTrue(TEXT("No: the window stays"), SB::IsMacroWindowOpen());
	W->Save();
	if (Answer)
	{
		Answer(TEXT("Yes"));
	}
	TestTrue(TEXT("Yes: the changers bound, the window closed"), !SB::IsMacroWindowOpen() && SB::Book().Shown(PlaceOf(SB::Rows() - 1, 0)).Kind == EKind::Changer);
	// A macro: saved as before.
	SB::Clear(Place, TEXT("test"));
	W = OpenMacro(Place);
	W->ChooseFunction(EFunction::BuffSequence);
	W->GetNameInput()->SetText(FText::FromString(TEXT("Home")));
	W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom")));
	TestTrue(TEXT("a macro saved"), W->Save() && SB::Book().Shown(Place).Kind == EKind::Macro && SB::Book().Shown(Place).Name == TEXT("Home")
		&& SB::Book().Shown(Place).Icon == MainPackIcon);
	// Neither chosen: as before (the macro's checks).
	SB::Clear(Place, TEXT("test"));
	W = OpenMacro(Place);
	TestFalse(TEXT("nothing chosen: the macro's checks (no name)"), W->Save());
	W->Cancel(TEXT("test"));
	SB::SetWorldForTests({});
	return true;
}

// Edit Macro... (automation build B): the first row of the menu of every function's slot (attack, Target Self, wand spell, Buff Sequence),
// not of an element changer; it opens Edit Macro with that function chosen; Save Macro changes the slot in place and keeps its Autocast
// and Buff While Idle. A Target Self slot shows the Assess Person skill's icon.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMacroEditTest, "ACE.Personal.UI.ShortcutBars.MacroEdit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMacroEditTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMacroEdit"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	SB::FWorld World = MagicWorld();
	World.HeldCaster = 0x80000500;
	World.HeldCasterSpell = 1790;
	SB::SetWorldForTests(World);
	SB::SetRows(3);
	const int32 Attack = PlaceOf(0, 0), Missile = PlaceOf(0, 1), Self = PlaceOf(0, 2), Wand = PlaceOf(0, 3), Buffs = PlaceOf(1, 0), Macro = PlaceOf(0, 5), Spell = PlaceOf(0, 6);
	SB::Bind(Attack, FSlot::MakeAttack(false, HeightLow), TEXT("test"));
	SB::Bind(Missile, FSlot::MakeAttack(true, HeightHigh), TEXT("test"));
	SB::Bind(Self, FSlot::MakeSelf(), TEXT("test"));
	SB::BindWand(Wand, TEXT("test"));
	SB::BindBuffs(Buffs, TEXT("test"));
	SB::Bind(Macro, FSlot::MakeMacro(TEXT("Home"), 0x06001003, TEXT("/hom"), 0), TEXT("test"));
	SB::BindSpell(Spell, 1790, TEXT("test"));
	// The rows.
	for (const int32 Place : {Attack, Missile, Self, Wand, Buffs})
	{
		// Build B changes: after Examine on the wand spell slot (it has a spell here).
		TestEqual(FString::Printf(TEXT("place %d (%s): Edit Macro... first (after Examine where it is)"), Place + 1, *SB::Book().Shown(Place).Title()),
			SB::MenuItems(false, Place)[Place == Wand ? 1 : 0], FString(TEXT("Edit Macro...")));
	}
	TestEqual(TEXT("a macro's slot: as before"), SB::MenuItems(false, Macro), TArray<FString>({TEXT("Set Key..."), TEXT("Edit Macro..."), TEXT("Clear Slot")}));
	TestEqual(TEXT("a spell's slot: Add Macro..., as before"), SB::MenuItems(false, Spell), TArray<FString>({TEXT("Examine"), TEXT("Set Key..."), TEXT("Add Macro..."), TEXT("Clear Slot")}));
	SB::BindChangers(TEXT("test"));
	const int32 Changer = PlaceOf(SB::Rows() - 1, 0);
	TestTrue(TEXT("an element changer: no Edit Macro... (a function makes it; it is not one)"), SB::Book().Shown(Changer).Kind == EKind::Changer
		&& !SB::MenuItems(false, Changer).Contains(TEXT("Edit Macro...")));
	if (FSlateApplication::IsInitialized())
	{
		// Edit Macro... opens Edit Macro with the slot's function chosen.
		const TPair<int32, EFunction> Kinds[] = {{Attack, EFunction::MeleeLow}, {Missile, EFunction::MissileHigh}, {Self, EFunction::TargetSelf}, {Wand, EFunction::WandSpell},
			{Buffs, EFunction::BuffSequence}};
		for (const TPair<int32, EFunction>& K : Kinds)
		{
			SB::PickMenu(false, K.Key, TEXT("Edit Macro..."), TEXT("test"));
			const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
			TestTrue(FString::Printf(TEXT("%s: Edit Macro with it chosen"), PersonalUIShortcutMacro::FunctionName(K.Value)), W && W->IsEditing() && W->GetFunction() == TOptional<EFunction>(K.Value)
				&& W->GetWindow() && W->GetPlace() == K.Key);
			SB::CloseMacroWindow(TEXT("test"));
		}
		// Saved in place: a Buff Sequence keeps its Autocast and Buff While Idle.
		SB::SetBuffsAutocast(0, Buffs, true, TEXT("test"));
		SB::SetBuffsIdle(0, Buffs, true, TEXT("test"));
		SB::PickMenu(false, Buffs, TEXT("Edit Macro..."), TEXT("test"));
		TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		TestTrue(TEXT("Save Macro"), W && W->Save());
		TestTrue(TEXT("Autocast and Buff While Idle kept"), SB::Book().Shown(Buffs).Kind == EKind::Buffs && SB::Book().Shown(Buffs).bAutocast && SB::Book().Shown(Buffs).bIdle);
		// The wand slot keeps its last spell when saved again with no caster held.
		SB::FWorld NoCaster = World;
		NoCaster.HeldCaster = 0;
		NoCaster.HeldCasterSpell = 0;
		SB::SetWorldForTests(NoCaster);
		SB::PickMenu(false, Wand, TEXT("Edit Macro..."), TEXT("test"));
		W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		TestTrue(TEXT("a wand slot saved again keeps its spell"), W && W->Save() && SB::Book().Shown(Wand).Kind == EKind::Wand && SB::Book().Shown(Wand).Spell == 1790);
		SB::SetWorldForTests(World);
		// Another function in its place: a new slot, no Autocast.
		SB::PickMenu(false, Buffs, TEXT("Edit Macro..."), TEXT("test"));
		W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		W->ChooseFunction(EFunction::MeleeHigh);
		TestTrue(TEXT("another function: saved"), W->Save() && SB::Book().Shown(Buffs).Kind == EKind::Melee && !SB::Book().Shown(Buffs).bAutocast && !SB::Book().Shown(Buffs).bIdle);
		// An attack changed in place to another height.
		SB::PickMenu(false, Attack, TEXT("Edit Macro..."), TEXT("test"));
		W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		W->ChooseFunction(EFunction::MeleeHigh);
		TestTrue(TEXT("Melee Low to Melee High in place"), W->Save() && SB::Book().Shown(Attack).Kind == EKind::Melee && SB::Book().Shown(Attack).Height == HeightHigh);
	}
	// The Target Self slot's icon: the Assess Person skill's (the skill table's 19), drawn as a game icon.
	TestEqual(TEXT("the Assess Person skill"), PersonalUIShortcutBarsWidgets::SelfIconSkill, 19);
	PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0x06000123);
	TestEqual(TEXT("its icon"), PersonalUIShortcutBarsWidgets::SelfIconId(), 0x06000123);
	PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
	const PersonalUIShortcutBarsWidgets::FIcons SelfIcons = PersonalUIShortcutBarsWidgets::IconsFor(SB::Book().Shown(Self));
	const PersonalUIShortcutBarsWidgets::FIcons GameIcons = PersonalUIShortcutBarsWidgets::IconsForGameIcon(0x06000123);
	TestTrue(TEXT("a Target Self slot draws it"), SelfIcons.Icon == GameIcons.Icon && SelfIcons.Under == GameIcons.Under);
	PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0);
	SB::SetWorldForTests({});
	return true;
}

namespace PersonalUIShortcutBarsTests
{
	/** Automation build B: a carried magic caster (the item type's caster bit), as a test's world holds it. */
	FACEWorldObject Caster(int32 Guid, const FString& Name, int32 Class)
	{
		FACEWorldObject O = Item(Guid, Name, Class, 1, int32(ACEItemType::Caster));
		O.ValidLocations = ACEEquipMask::Held;
		return O;
	}
}

// The standard item list as Casting Items (automation build B): Add Selected Item (only a caster, at the end, once; not available with
// none selected or another kind), Set as Default, Remove, the top row the default with Default at its right, a listed item that is not
// carried drawn not available; the list kept with the slot through Save Macro, the file and a move; the window's height.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsCastingItemsTest, "ACE.Personal.UI.ShortcutBars.CastingItems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsCastingItemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace IL = PersonalUIItemList;
	using PersonalUIShortcutMacro::EFunction;
	// The model alone.
	{
		TArray<FListItem> L;
		FListItem A, B, C;
		A.Guid = 1; A.Name = TEXT("A");
		B.Guid = 2; B.Name = TEXT("B");
		C.Guid = 3; C.Name = TEXT("C");
		TestTrue(TEXT("added at the end"), IL::Add(L, A) && IL::Add(L, B) && IL::Add(L, C) && L.Num() == 3 && L[2].Guid == 3);
		TestFalse(TEXT("an item is in the list once"), IL::Add(L, B));
		TestTrue(TEXT("Set as Default: to the top"), IL::SetDefault(L, 2) && L[0].Guid == 3 && L[1].Guid == 1 && L[2].Guid == 2);
		TestFalse(TEXT("the default again: nothing"), IL::SetDefault(L, 0));
		TestTrue(TEXT("Remove"), IL::Remove(L, 1) && L.Num() == 2 && L[1].Guid == 2);
		TestEqual(TEXT("the first carried, the default first"), IL::FirstCarried(L, [](int32 G) { return G == 2 || G == 3; }), 0);
		TestEqual(TEXT("the default not carried: the next"), IL::FirstCarried(L, [](int32 G) { return G == 2; }), 1);
		TestEqual(TEXT("none carried"), IL::FirstCarried(L, [](int32) { return false; }), int32(INDEX_NONE));
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsCastingItems"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	SB::FWorld World = MagicWorld();
	World.Inventory.Add(Caster(0x80000501, TEXT("Dragonspine Bow of the Mage"), 501));
	World.Inventory.Add(Caster(0x80000502, TEXT("Training Wand"), 502));
	World.Inventory.Add(Caster(0x80000503, TEXT("Orb"), 503));
	SB::SetWorldForTests(World);
	FACEWorldObject Selected;
	bool bSelected = false;
	IL::SetSelectionForTests([&](FACEWorldObject& Out) { Out = Selected; return bSelected; });
	ON_SCOPE_EXIT { IL::SetSelectionForTests(nullptr); };
	const int32 Place = PlaceOf(0, 3);
	SB::BindBuffs(Place, TEXT("test"));
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the window's part skipped."));
		return true;
	}
	SB::PickMenu(false, Place, TEXT("Edit Macro..."), TEXT("test"));
	TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	if (!TestTrue(TEXT("Edit Macro with Buff Sequence and its options"), W && W->GetFunction() == TOptional<EFunction>(EFunction::BuffSequence) && W->GetCastingList()))
	{
		return false;
	}
	FHitScene Scene(SNew(SPersonalUIScaler)[W.ToSharedRef()], FIntPoint(900, 1100));
	Scene.Paint();
	TestTrue(TEXT("Function Options with Casting Items"), W->GetPlaced().Contains(TEXT("heading options")) && W->GetPlaced().Contains(TEXT("label Casting Items")));
	TestEqual(TEXT("the body 639 high with Buff Sequence's options (one height)"), W->BodyHeightPx(), Css(639.f, 100));
	const int32 WindowH = FMath::RoundToInt(W->GetWindow()->GetDesiredSize().Y);
	AddInfo(FString::Printf(TEXT("the window at 100%%: %d px high (the body %d)"), WindowH, W->BodyHeightPx()));
	TestTrue(TEXT("the window fits a 1080 px high screen at 100%"), WindowH > W->BodyHeightPx() && WindowH <= 1080);
	TSharedPtr<SPersonalUIItemList> L = W->GetCastingList();
	// Nothing selected: Add Selected Item not available.
	TestFalse(TEXT("none selected: not available"), L->CanAdd() || L->GetButton(IL::AddButton)->IsEnabled());
	// Another kind of item: not available.
	Selected = World.Inventory[0];
	bSelected = true;
	TestFalse(TEXT("a mana stone: not available"), L->CanAdd());
	// A caster: added at the end.
	Selected = World.Inventory[3];
	Scene.Paint();
	TestTrue(TEXT("a caster: available"), L->CanAdd() && L->GetButton(IL::AddButton)->IsEnabled());
	Scene.Click(Middle(RectOf(L->GetButton(IL::AddButton))));
	TestTrue(TEXT("Add Selected Item: listed"), L->GetItems().Num() == 1 && L->GetItems()[0].Guid == 0x80000501 && W->GetCastingItems().Num() == 1);
	TestFalse(TEXT("listed already: not available"), L->CanAdd());
	Selected = World.Inventory[4];
	TestTrue(TEXT("a second caster"), L->AddSelected() && L->GetItems().Num() == 2 && L->GetItems()[1].Guid == 0x80000502);
	Scene.Paint();
	TestEqual(TEXT("two rows"), L->GetRows().Num(), 2);
	// Set as Default and Remove.
	L->Select(1);
	TestTrue(TEXT("Set as Default: available for a lower row"), L->CanSetDefault());
	Scene.Paint();
	Scene.Click(Middle(RectOf(L->GetButton(IL::DefaultButton))));
	TestTrue(TEXT("Set as Default: the selected row on top"), L->GetItems()[0].Guid == 0x80000502 && L->GetItems()[1].Guid == 0x80000501 && L->GetSelected() == 0);
	TestFalse(TEXT("the top row: Set as Default not available"), L->CanSetDefault());
	Selected = World.Inventory[5];
	L->AddSelected();
	L->Select(2);
	TestTrue(TEXT("Remove"), L->RemoveSelected() && L->GetItems().Num() == 2);
	L->Select(INDEX_NONE);
	TestFalse(TEXT("no row selected: Remove not available"), L->CanRemove());
	// Saved with the slot.
	TestTrue(TEXT("Save Macro"), W->Save());
	TArray<FListItem> Want = SB::Book().Shown(Place).CastingItems;
	TestTrue(TEXT("the slot keeps its Casting Items, the default first"), Want.Num() == 2 && Want[0].Guid == 0x80000502 && Want[1].Guid == 0x80000501
		&& Want[0].Name == TEXT("Training Wand"));
	// Edit Macro... shows them, the default on top with Default at its right.
	SB::PickMenu(false, Place, TEXT("Edit Macro..."), TEXT("test"));
	W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	L = W ? W->GetCastingList() : nullptr;
	TestTrue(TEXT("Edit Macro... shows them"), L && L->GetItems() == Want);
	if (L && L->GetRows().Num() == 2)
	{
		TestTrue(TEXT("Default at the right of the top row only"), L->GetRows()[0]->GetEndBox().IsValid() && !L->GetRows()[1]->GetEndBox().IsValid());
		// A listed item that is not carried stays, drawn not available.
		SB::FWorld Gone = World;
		Gone.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == 0x80000502; });
		SB::SetWorldForTests(Gone);
		TestTrue(TEXT("not carried: stays, drawn not available"), L->GetItems().Num() == 2 && !L->GetRows()[0]->IsAvailable() && L->GetRows()[1]->IsAvailable());
		SB::SetWorldForTests(World);
	}
	SB::CloseMacroWindow(TEXT("test"));
	// Kept across a save and load (the character's file), and by a moved slot.
	{
		FBook Back;
		FString Error;
		TArray<FString> Problems;
		TestTrue(TEXT("the file keeps them"), FromJson(ToJson(SB::Book()), Back, Error, &Problems) && Back.At(0, Place).CastingItems == Want && Problems.IsEmpty());
		SB::SetCharacterForTests(Server, Player + 3);
		SB::SetCharacterForTests(Server, Player);
		TestTrue(TEXT("read again at a login"), SB::Book().Shown(Place).CastingItems == Want);
	}
	TestTrue(TEXT("a moved slot keeps them"), SB::SwapPlaces(Place, PlaceOf(1, 3), TEXT("test")) && SB::Book().Shown(PlaceOf(1, 3)).CastingItems == Want);
	// Another function on the slot: no Casting Items there.
	SB::PickMenu(false, PlaceOf(1, 3), TEXT("Edit Macro..."), TEXT("test"));
	W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	W->ChooseFunction(EFunction::TargetSelf);
	TestTrue(TEXT("no options for Target Self, the same height"), !W->GetCastingList().IsValid() && W->BodyHeightPx() == Css(639.f, 100));
	W->Save();
	TestTrue(TEXT("a Target Self slot holds none"), SB::Book().Shown(PlaceOf(1, 3)).Kind == EKind::Self && SB::Book().Shown(PlaceOf(1, 3)).CastingItems.IsEmpty());
	SB::SetWorldForTests({});
	return true;
}

// A caster for a run (automation build B): with no caster held a run wields the first listed Casting Item that is carried (the default
// first) and puts back what was held (the weapon, then the shield) and the mode when it ends or is stopped; from peace, melee, missile
// and magic mode; a caster held is used as it is; none to wield: the notice for a press, a red wait for Autocast; the stops (its slot, a
// drag, a fizzle limit, on the way); the player's change during the run leaves things as they are; Autocast in and out of a fight.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsCasterRunTest, "ACE.Personal.UI.ShortcutBars.CasterRun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsCasterRunTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	namespace BS = PersonalUIBuffSequence;
	namespace IL = PersonalUIItemList;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsCasterRun"));
	RecordCalls(F);
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	F.Use.PutInPack = [&F](int32 Guid) { F.Calls.Add(FString::Printf(TEXT("put %08X"), uint32(Guid))); };
	BS::SetSpellSourceForTests(&BuffTestSpell);
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT { SB::SetMacroClockForTests({}); };
	const int32 Peace = int32(ACECombatMode::NonCombat), Melee = int32(ACECombatMode::Melee), Missile = int32(ACECombatMode::Missile), Magic = int32(ACECombatMode::Magic);
	auto AskMode = [](int32 Mode) { return FString::Printf(TEXT("mode %d"), Mode); };
	auto UseOf = [](int32 Guid) { return FString::Printf(TEXT("item %08X"), uint32(Guid)); };
	constexpr int32 Sword = 0x80000601, Shield = 0x80000602, WandA = 0x80000611, WandB = 0x80000612, Bow = 0x80000621, Arrows = 0x80000622, Orb = 0x80000613;
	SB::FWorld W = MagicWorld();
	W.KnownSpells = {101, 102};
	auto Add = [&W](int32 Guid, const TCHAR* Name, int32 Type, int64 Valid)
	{
		FACEWorldObject O = Item(Guid, Name, Guid & 0xFFF, 1, Type);
		O.ValidLocations = Valid;
		W.Inventory.Add(O);
	};
	Add(Sword, TEXT("Sword"), ACEItemType::MeleeWeapon, ACEEquipMask::MeleeWeapon);
	Add(Shield, TEXT("Shield"), 0x2, ACEEquipMask::Shield);
	Add(WandA, TEXT("Training Wand"), ACEItemType::Caster, ACEEquipMask::Held);
	Add(WandB, TEXT("Dragonspine Bow of the Mage"), ACEItemType::Caster, ACEEquipMask::Held);
	Add(Orb, TEXT("Orb"), ACEItemType::Caster, ACEEquipMask::Held);
	Add(Bow, TEXT("Longbow"), ACEItemType::MissileWeapon, ACEEquipMask::MissileWeapon);
	W.Inventory.Last().AmmoType = 1;
	Add(Arrows, TEXT("Arrow"), 0x100, ACEEquipMask::MissileAmmo);
	W.Inventory.Last().AmmoType = 1;
	// Wearing as the server answers: the item at its place (0: in the pack), the held caster read again.
	auto Wear = [&W](int32 Guid, int64 Location)
	{
		for (FACEWorldObject& O : W.Inventory)
		{
			if (O.Guid == Guid)
			{
				O.CurrentWieldedLocation = Location;
				O.WielderId = Location ? Player : 0;
				O.ContainerId = Location ? 0 : Player;
			}
		}
		W.HeldCaster = 0;
		for (const FACEWorldObject& O : W.Inventory)
		{
			W.HeldCaster = (O.ItemType & ACEItemType::Caster) && (O.CurrentWieldedLocation & ACEEquipMask::Held) ? O.Guid : W.HeldCaster;
		}
	};
	auto Worn = [&W](int32 Guid) { const FACEWorldObject* O = W.Inventory.FindByPredicate([Guid](const FACEWorldObject& I) { return I.Guid == Guid; }); return O && O->CurrentWieldedLocation != 0; };
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const int32 Place = PlaceOf(1, 0);
	SB::BindBuffs(Place, TEXT("test"));
	SB::Bind(PlaceOf(1, 1), FSlot::MakeSpell(101, TEXT("Spell 101"), 0), TEXT("test"));
	SB::Bind(PlaceOf(1, 2), FSlot::MakeSpell(102, TEXT("Spell 102"), 0), TEXT("test"));
	// The Casting Items: Wand A the default, then Wand B (by the window's own path).
	auto SetList = [&](const TArray<int32>& Guids)
	{
		FSlot S = SB::Book().Shown(Place);
		S.CastingItems.Reset();
		for (const int32 G : Guids)
		{
			IL::Add(S.CastingItems, IL::FromObject(*W.Inventory.FindByPredicate([G](const FACEWorldObject& O) { return O.Guid == G; })));
		}
		SB::BindInPlace(Place, S, TEXT("test"));
	};
	SetList({WandA, WandB});
	auto Step = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		BS::Advance(W, Now);
		BS::AdvanceMode(W, Now);
		return F.Calls;
	};
	auto Press = [&]
	{
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::Use(Place, TEXT("test"));
		return F.Calls;
	};
	// The run: both casts answered.
	auto Casts = [&]
	{
		TArray<FString> All;
		for (int32 I = 0; I < 4 && BS::IsRunning(); ++I)
		{
			All.Append(Step(0.1));
			BS::Answer(0, Now);
		}
		return All;
	};
	const TArray<FString> None;
	const TArray<FString> BothCasts = {TEXT("cast 101"), TEXT("cast 102")};

	// Peace mode, a sword and a shield held, no caster: the default wielded, magic mode, the casts, peace mode, the sword and the shield back.
	W.ConfirmedMode = Peace;
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	Wear(Shield, ACEEquipMask::Shield);
	TestTrue(TEXT("available: a listed caster carried"), SB::Ready(SB::Book().Shown(Place)).bReady);
	TestEqual(TEXT("peace mode, a press: the default wielded"), Press(), TArray<FString>({UseOf(WandA)}));
	TestTrue(TEXT("on the way: its slot shows it, what was held remembered"), BS::IsPreparing() && SB::RunningSlotPlace() == Place && BS::WieldedCaster() == WandA
		&& BS::HeldBefore().Num() == 2 && BS::HeldBefore()[0].Guid == Sword && BS::HeldBefore()[1].Guid == Shield);
	TestEqual(TEXT("nothing more before the wield ends"), Step(0.5), None);
	Wear(Sword, 0);
	Wear(Shield, 0);
	Wear(WandA, ACEEquipMask::Held);
	TestEqual(TEXT("the wand held: magic mode asked"), Step(0.5), TArray<FString>({AskMode(Magic)}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	TestTrue(TEXT("magic mode: the run"), BS::IsRunning());
	TestEqual(TEXT("the casts"), Casts(), BothCasts);
	TestEqual(TEXT("the run ended: peace mode asked"), Step(0.1), TArray<FString>({AskMode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("peace mode: the sword back"), Step(0.5), TArray<FString>({UseOf(Sword)}));
	TestEqual(TEXT("waiting for the sword"), Step(0.5), None);
	Wear(WandA, 0);
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	TestEqual(TEXT("the shield back"), Step(0.5), TArray<FString>({UseOf(Shield)}));
	Wear(Shield, ACEEquipMask::Shield);
	TestEqual(TEXT("all back in peace mode: nothing more"), Step(0.5), None);
	TestTrue(TEXT("done: as before the press"), !BS::HasModeWork() && BS::NumRestores() == 1 && Worn(Sword) && Worn(Shield) && !Worn(WandA) && W.ConfirmedMode == Peace);
	// Melee mode, the sword and the shield: peace mode first, then the same, then melee mode again; the ammunition is not touched.
	W.ConfirmedMode = Melee;
	TestEqual(TEXT("melee mode, a press: peace mode first"), Press(), TArray<FString>({AskMode(Peace)}));
	TestEqual(TEXT("the change pending: nothing"), Step(0.5), None);
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("peace mode: the default wielded"), Step(0.5), TArray<FString>({UseOf(WandA)}));
	Wear(Sword, 0);
	Wear(Shield, 0);
	Wear(WandA, ACEEquipMask::Held);
	TestEqual(TEXT("magic mode asked"), Step(0.5), TArray<FString>({AskMode(Magic)}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	TestEqual(TEXT("the casts"), Casts(), BothCasts);
	TestEqual(TEXT("peace mode asked"), Step(0.1), TArray<FString>({AskMode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("the sword back"), Step(0.5), TArray<FString>({UseOf(Sword)}));
	Wear(WandA, 0);
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	TestEqual(TEXT("the shield back"), Step(0.5), TArray<FString>({UseOf(Shield)}));
	Wear(Shield, ACEEquipMask::Shield);
	TestEqual(TEXT("melee mode asked again"), Step(0.5), TArray<FString>({AskMode(Melee)}));
	W.ConfirmedMode = Melee;
	Step(0.5);
	TestTrue(TEXT("back in melee mode with the sword and the shield"), !BS::HasModeWork() && Worn(Sword) && Worn(Shield) && !Worn(WandA));
	// Missile mode, the bow and its arrows: the bow wielded back at its place, the arrows never touched.
	Wear(Sword, 0);
	Wear(Shield, 0);
	Wear(Bow, ACEEquipMask::MissileWeapon);
	Wear(Arrows, ACEEquipMask::MissileAmmo);
	W.ConfirmedMode = Missile;
	TestEqual(TEXT("missile mode: peace mode first"), Press(), TArray<FString>({AskMode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("the default wielded"), Step(0.5), TArray<FString>({UseOf(WandA)}));
	Wear(Bow, 0);
	Wear(WandA, ACEEquipMask::Held);
	Step(0.5);
	W.ConfirmedMode = Magic;
	Step(0.5);
	Casts();
	Step(0.1);
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("the bow wielded at its place"), Step(0.5), TArray<FString>({FString::Printf(TEXT("wield %08X %X"), uint32(Bow), uint32(ACEEquipMask::MissileWeapon))}));
	Wear(WandA, 0);
	Wear(Bow, ACEEquipMask::MissileWeapon);
	TestEqual(TEXT("missile mode again"), Step(0.5), TArray<FString>({AskMode(Missile)}));
	W.ConfirmedMode = Missile;
	Step(0.5);
	TestTrue(TEXT("back in missile mode; the arrows worn all along"), !BS::HasModeWork() && Worn(Bow) && Worn(Arrows));
	Wear(Bow, 0);
	// Magic mode with a caster held: used as it is, at once, listed or not; nothing changed after.
	W.ConfirmedMode = Magic;
	Wear(Orb, ACEEquipMask::Held);
	TestEqual(TEXT("magic mode, an unlisted caster held: cast at once"), Press(), None);
	TestTrue(TEXT("running, no way to it"), BS::IsRunning() && !BS::HasModeWork());
	Casts();
	TestEqual(TEXT("its end: nothing asked"), Step(0.1), None);
	// Peace mode with a caster held: magic mode, the casts, peace mode; no item touched.
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("peace mode, a caster held: magic mode asked"), Press(), TArray<FString>({AskMode(Magic)}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	Casts();
	TestEqual(TEXT("peace mode asked"), Step(0.1), TArray<FString>({AskMode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("back: nothing put back"), Step(0.5), None);
	TestTrue(TEXT("the orb still held"), !BS::HasModeWork() && W.HeldCaster == Orb);
	Wear(Orb, 0);
	// Magic mode with no caster held (nothing held): peace mode, the wield, magic mode, the casts, peace mode, the wand into the pack,
	// magic mode again.
	W.ConfirmedMode = Magic;
	TestEqual(TEXT("magic mode, no caster: peace mode first"), Press(), TArray<FString>({AskMode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("the default wielded"), Step(0.5), TArray<FString>({UseOf(WandA)}));
	Wear(WandA, ACEEquipMask::Held);
	Step(0.5);
	W.ConfirmedMode = Magic;
	Step(0.5);
	Casts();
	Step(0.1);
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("nothing was held: the wand into the pack"), Step(0.5), TArray<FString>({FString::Printf(TEXT("put %08X"), uint32(WandA))}));
	Wear(WandA, 0);
	TestEqual(TEXT("magic mode again"), Step(0.5), TArray<FString>({AskMode(Magic)}));
	W.ConfirmedMode = Magic;
	Step(0.5);
	TestFalse(TEXT("done"), BS::HasModeWork());
	// The default not carried: the next one.
	W.ConfirmedMode = Peace;
	FACEWorldObject Away = *W.Inventory.FindByPredicate([](const FACEWorldObject& O) { return O.Guid == WandA; });
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == WandA; });
	TestEqual(TEXT("the default not carried: the second wielded"), Press(), TArray<FString>({UseOf(WandB)}));
	BS::Stop(TEXT("test"), true);
	TestTrue(TEXT("stopped on the way: going back, the slot no longer shows it"), BS::HasModeWork() && !BS::IsPreparing() && SB::RunningSlotPlace() == INDEX_NONE);
	Wear(WandB, ACEEquipMask::Held);
	TestEqual(TEXT("the wield ended: into the pack (nothing was held)"), Step(0.5), TArray<FString>({FString::Printf(TEXT("put %08X"), uint32(WandB))}));
	Wear(WandB, 0);
	Step(0.5);
	TestTrue(TEXT("back as before, nothing cast"), !BS::HasModeWork() && !BS::IsRunning() && !Worn(WandB));
	// None carried, and an empty list: a press shows the notice and does nothing; Autocast waits, red.
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == WandB; });
	F.Notices.Reset();
	TestEqual(TEXT("none carried: nothing sent"), Press(), None);
	TestEqual(TEXT("the notice"), F.Notices, TArray<FString>({BS::NoCasterLine}));
	SetList({});
	F.Notices.Reset();
	TestTrue(TEXT("an empty list: the notice, nothing"), Press() == None && F.Notices == TArray<FString>({BS::NoCasterLine}));
	W.Inventory.Add(Away);
	W.Inventory.Add(Item(WandB, TEXT("Dragonspine Bow of the Mage"), WandB & 0xFFF, 1, ACEItemType::Caster));
	W.Inventory.Last().ValidLocations = ACEEquipMask::Held;
	SetList({WandA, WandB});
	// The stops: its slot (a click's press), a drag away, a fizzle limit; what was held goes back each time.
	auto ToRun = [&]
	{
		W.ConfirmedMode = Peace;
		Wear(Sword, ACEEquipMask::MeleeWeapon);
		Press();
		Wear(Sword, 0);
		Wear(WandA, ACEEquipMask::Held);
		Step(0.5);
		W.ConfirmedMode = Magic;
		Step(0.5);
		Step(0.1);
		return BS::IsRunning();
	};
	auto Back = [&](const TCHAR* What)
	{
		TestEqual(FString::Printf(TEXT("%s: peace mode asked"), What), Step(0.1), TArray<FString>({AskMode(Peace)}));
		W.ConfirmedMode = Peace;
		TestEqual(FString::Printf(TEXT("%s: the sword back"), What), Step(0.5), TArray<FString>({UseOf(Sword)}));
		Wear(WandA, 0);
		Wear(Sword, ACEEquipMask::MeleeWeapon);
		Step(0.5);
		TestTrue(FString::Printf(TEXT("%s: as before"), What), !BS::HasModeWork() && Worn(Sword) && !Worn(WandA));
		Now += 100.0;
	};
	TestTrue(TEXT("a run"), ToRun());
	SB::StopRunningSlot(TEXT("click"));
	Back(TEXT("a click on its slot"));
	TestTrue(TEXT("a run again"), ToRun());
	SB::SwapPlaces(Place, PlaceOf(2, 0), TEXT("drag"));
	Back(TEXT("a drag away"));
	SB::SwapPlaces(PlaceOf(2, 0), Place, TEXT("test"));
	TestTrue(TEXT("a run again"), ToRun());
	for (int32 I = 0; I < 8 && BS::IsRunning(); ++I)
	{
		BS::Answer(BS::ErrorFizzle, Now);
		Step(0.1);
	}
	TestFalse(TEXT("every spell fizzled four times: the run ended"), BS::IsRunning());
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("a fizzle limit: the sword back"), Step(0.5), TArray<FString>({UseOf(Sword)}));
	Wear(WandA, 0);
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	Step(0.5);
	TestFalse(TEXT("a fizzle limit: done"), BS::HasModeWork());
	// The player's change during the run: another mode, or another item held: nothing is put back.
	TestTrue(TEXT("a run"), ToRun());
	W.ConfirmedMode = Melee;
	TestEqual(TEXT("the player took melee mode: nothing asked"), Step(0.1), None);
	TestTrue(TEXT("left as it is"), !BS::HasModeWork() && Worn(WandA) && !Worn(Sword));
	Wear(WandA, 0);
	Now += 100.0;
	TestTrue(TEXT("a run"), ToRun());
	Wear(WandA, 0);
	Wear(WandB, ACEEquipMask::Held);
	Step(0.1);
	BS::Answer(0, Now);
	Step(0.1);
	BS::Answer(0, Now);
	TestEqual(TEXT("the player held another caster: nothing asked"), Step(0.1), None);
	TestTrue(TEXT("left as it is"), !BS::HasModeWork() && Worn(WandB));
	Wear(WandB, 0);
	Now += 100.0;
	// Autocast: from melee mode with no caster held, only out of a fight; the arrow green whenever a run could start.
	SB::SetBuffsAutocast(0, Place, true, TEXT("test"));
	BS::FFacts Facts;
	BS::SetFactsSourceForTests([&Facts] { return Facts; });
	W.ConfirmedMode = Melee;
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	auto Look = [&](double By)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		SB::RunPassForTests();
		BS::AdvanceMode(W, Now);
		return F.Calls;
	};
	Facts.HitAt = Now;
	TestEqual(TEXT("melee mode, a fight: it waits"), Look(2.0), None);
	TestTrue(TEXT("the arrow green, the fight wait"), SB::EssenceMarksAt(Place).bCast && BS::AutoWait(W, Facts, Now) == BS::EWait::Fight);
	Facts.HitAt = -1.e9;
	TestEqual(TEXT("melee mode, no fight: peace mode first"), Look(2.0), TArray<FString>({AskMode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("Autocast: the default wielded"), Look(0.5), TArray<FString>({UseOf(WandA)}));
	BS::Stop(TEXT("test"));
	Wear(Sword, 0);
	Wear(WandA, ACEEquipMask::Held);
	Look(0.5);
	Wear(WandA, 0);
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	Look(0.5);
	W.ConfirmedMode = Melee;
	Look(0.5);
	TestFalse(TEXT("stopped: back in melee mode"), BS::HasModeWork());
	// None to wield: red, nothing.
	SetList({});
	SB::SetBuffsAutocast(0, Place, true, TEXT("test"));
	Now += 200.0;
	TestTrue(TEXT("none to wield: red, nothing"), Look(2.0) == None && SB::EssenceMarksAt(Place).bPaused && !SB::EssenceMarksAt(Place).bCast);
	BS::SetFactsSourceForTests(nullptr);
	BS::Stop(TEXT("test"));
	SB::SetWorldForTests({});
	return true;
}

// Automation build B: the pictures of the window and the bar (every step; the prompt's run is at 100%): Buff Sequence chosen with two
// Casting Items, the window titled Edit Macro (an attack slot's), a function slot's menu with Edit Macro... first, a Target Self slot.
// The game's icons are flat stand-ins here (no game data in the tests); the run on ace-test shows the real ones.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBPicturesTest, "ACE.Personal.UI.ShortcutBars.AutoBPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBPictures"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	// Flat stand-ins for the game's icons, one shade per icon id.
	static TArray<TUniquePtr<FSlateColorBrush>> Flat;
	if (Flat.IsEmpty())
	{
		for (int32 I = 0; I < 8; ++I)
		{
			Flat.Add(MakeUnique<FSlateColorBrush>(FLinearColor::MakeFromHSV8(uint8(I * 32), 140, 170)));
		}
	}
	FPersonalUIBackpackArt Art;
	Art.Item = [](const FPersonalUIBackpackItem& Item)
	{
		FPersonalUIBackpackIcons I;
		I.Icon = Item.IconId ? Flat[uint32(Item.IconId) % 8].Get() : nullptr;
		return I;
	};
	PersonalUIBackpack::SetArtForTests(&Art);
	PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0x06000102);
	PersonalUIBuffSequence::SetIconForTests(0x06000105);
	ON_SCOPE_EXIT
	{
		PersonalUIBackpack::SetArtForTests(nullptr);
		PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0);
		PersonalUIBuffSequence::SetIconForTests(0);
		PersonalUIItemList::SetSelectionForTests(nullptr);
	};
	const FString Out = PictureDir() / TEXT("AutoB");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	SB::FWorld World = MagicWorld();
	World.Inventory.Add(Caster(0x80000501, TEXT("Dragonspine Bow of the Mage"), 501));
	World.Inventory.Add(Caster(0x80000502, TEXT("Training Wand"), 502));
	FACEWorldObject Selected;
	PersonalUIItemList::SetSelectionForTests([&Selected](FACEWorldObject& Out) { Out = Selected; return Selected.Guid != 0; });
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(24.f, Step);
		// --- The window ---
		auto Window = [&](const TCHAR* Name, TFunction<void(SPersonalUIShortcutMacroWindow&)> Setup, int32 Place)
		{
			SB::SetWorldForTests(World);
			SB::OpenMacroWindow(Place, TEXT("picture"));
			const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
			if (!TestTrue(At + TEXT(": the window ") + Name, W.IsValid()))
			{
				return;
			}
			Setup(*W);
			const FIntPoint Screen(Css(700.f, Step), Css(1150.f, Step));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(M), PersonalUIScale::Units(M), 0.f, 0.f)[SNew(SPersonalUIScaler)[W.ToSharedRef()]];
			Render(Scene, Screen);
			const FPicture Picture = Render(Scene, Screen);
			const FIntRect R = RectOf(W);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, FIntRect(R.Min - FIntPoint(M, M), R.Max + FIntPoint(M, M))));
			if (Step == 100)
			{
				AddInfo(FString::Printf(TEXT("%s at 100%%: the window %d x %d px"), Name, R.Width(), R.Height()));
			}
			SB::CloseMacroWindow(TEXT("picture"));
		};
		SB::SetCharacterForTests(Server, Player + 21);
		for (int32 P = 0; P < Places; ++P)
		{
			SB::Clear(P, TEXT("picture"));
		}
		const int32 Place = PlaceOf(2, 5);
		Window(TEXT("AutoB_Macro_AutoBuff"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ChooseFunction(EFunction::BuffSequence);
			W.ShowTab(PersonalUIShortcutMacro::ETab::Function, TEXT("picture"));
			if (const TSharedPtr<SPersonalUIItemList> L = W.GetCastingList())
			{
				Selected = World.Inventory[World.Inventory.Num() - 2];
				L->AddSelected();
				Selected = World.Inventory.Last();
				L->AddSelected();
				Selected = FACEWorldObject();
				L->Select(0);
			}
		}, Place);
		SB::Bind(Place, FSlot::MakeAttack(false, HeightHigh), TEXT("picture"));
		Window(TEXT("AutoB_Macro_Edit"), [](SPersonalUIShortcutMacroWindow& W) {}, Place);
		SB::Clear(Place, TEXT("picture"));
		// --- The bar: a function slot's menu, and a Target Self slot (the game's icon path, not the bars' test icons) ---
		PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
		const FIntPoint Screen(Css(900.f, Step), Css(420.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		for (const TCHAR* Name : {TEXT("AutoB_Menu_Function"), TEXT("AutoB_TargetSelf")})
		{
			const bool bMenu = FString(Name) == TEXT("AutoB_Menu_Function");
			PersonalUIWindows::CloseAll();
			Desk.SetSaved(SB::MainId, nullptr);
			Desk.SetSaved(SB::AuxId, nullptr);
			SB::SetRows(1);
			SB::SetPage(0, TEXT("picture"));
			for (int32 P = 0; P < Places; ++P)
			{
				SB::Clear(P, TEXT("picture"));
			}
			SB::Bind(PlaceOf(0, 0), FSlot::MakeAttack(false, HeightHigh), TEXT("picture"));
			SB::Bind(PlaceOf(0, 1), FSlot::MakeSelf(), TEXT("picture"));
			SB::BindBuffs(PlaceOf(0, 2), TEXT("picture"));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[DeskRoot()];
			SB::SetMenuScale(100, TEXT("picture"));
			SB::SyncWindowsForTests();
			PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
			Desk.MoveTo(SB::MainId, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
			PersonalUIWindows::SetPinned(SB::MainId, false);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
			if (!TestTrue(At + TEXT(": the Shortcut Menu"), Bar.IsValid()))
			{
				continue;
			}
			Render(Scene, Screen);
			FIntRect WindowRect = Desk.Rect(SB::MainId);
			WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
			FIntRect Area(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
			if (bMenu)
			{
				const TSharedPtr<SPersonalUIShortcutSlot> Slot = Bar->GetSlot(PlaceOf(0, 0));
				const FIntRect SlotRect = RectOf(Slot);
				Bar->OpenMenu(PlaceOf(0, 0), FVector2D(SlotRect.Min.X + Css(20.f, Step), SlotRect.Max.Y + Css(6.f, Step)));
				Render(Scene, Screen);
				if (const TSharedPtr<SWidget> Menu = Bar->GetMenu(); TestTrue(At + TEXT(": the function slot's menu is open"), Menu.IsValid()))
				{
					const FIntRect MenuRect = RectOf(Menu);
					Area.Max = FIntPoint(FMath::Max(Area.Max.X, MenuRect.Max.X + M), FMath::Max(Area.Max.Y, MenuRect.Max.Y + M));
					TestEqual(At + TEXT(": its first row"), SB::MenuItems(false, PlaceOf(0, 0))[0], FString(TEXT("Edit Macro...")));
				}
			}
			const FPicture Picture = Render(Scene, Screen);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, Area));
			if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
			{
				A->Close();
			}
		}
	}
	SB::SetWorldForTests({});
	return true;
}

// Automation build B changes (gvbz, 2026-12-06): the Wand Spell cell of the function selector draws the plain Wand item's icon (weenie
// class 2472, icon 0x06001578), asked from the item art as an item's icon, with nothing drawn over it; a wand spell slot on the bar draws
// as before (its spell's symbol, or PaintWand with no spell: no icon of its own).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsWandCellTest, "ACE.Personal.UI.ShortcutBars.WandCell",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsWandCellTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	TestEqual(TEXT("the plain Wand's class"), PersonalUIShortcutBarsWidgets::WandItemClass, 2472);
	TestEqual(TEXT("its icon"), PersonalUIShortcutBarsWidgets::WandItemIconId, 0x06001578);
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the window's part skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsWandCell"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	static const FSlateColorBrush WandBrush(FLinearColor(0.4f, 0.2f, 0.1f));
	static const FSlateColorBrush OtherBrush(FLinearColor(0.1f, 0.1f, 0.4f));
	TArray<int32> Asked;
	FPersonalUIBackpackArt Art;
	Art.Item = [&Asked](const FPersonalUIBackpackItem& Item)
	{
		Asked.Add(Item.IconId);
		FPersonalUIBackpackIcons I;
		I.Icon = Item.IconId == PersonalUIShortcutBarsWidgets::WandItemIconId ? &WandBrush : Item.IconId ? &OtherBrush : nullptr;
		return I;
	};
	// The test art is drawn while a made-up snapshot shows.
	const FPersonalUIBackpackSnapshot Snapshot;
	PersonalUIBackpack::SetArtForTests(&Art);
	PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
	ON_SCOPE_EXIT
	{
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIBackpack::SetArtForTests(nullptr);
	};
	const int32 Place = PlaceOf(1, 4);
	TSharedPtr<SPersonalUIShortcutMacroWindow> W = OpenMacro(Place);
	if (!TestTrue(TEXT("the window"), W.IsValid() && W->GetFunctionCells().Num() == PersonalUIShortcutMacro::NumFunctions))
	{
		return false;
	}
	FHitScene Scene(SNew(SPersonalUIScaler)[W.ToSharedRef()], FIntPoint(900, 1100));
	Scene.Paint();
	TestTrue(TEXT("the cell asks the item art for the plain Wand's icon"), Asked.Contains(PersonalUIShortcutBarsWidgets::WandItemIconId));
	TestTrue(TEXT("the Wand Spell cell draws it"), W->GetFunctionCells()[int32(EFunction::WandSpell)]->GetIcon() == &WandBrush);
	TestEqual(TEXT("no other cell draws it"), W->GetFunctionCells().FilterByPredicate([](const TSharedPtr<SPersonalUIItemSlot>& C) { return C && C->GetIcon() == &WandBrush; }).Num(), 1);
	W->Cancel(TEXT("test"));
	// A wand spell slot on the bar: as before. No caster held: no icon of its own (the slot paints the plain wand symbol, PaintWand).
	SB::FWorld World = MagicWorld();
	World.HeldCaster = 0;
	World.HeldCasterSpell = 0;
	SB::SetWorldForTests(World);
	PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
	SB::BindWand(Place, TEXT("test"));
	const PersonalUIShortcutBarsWidgets::FIcons Slot = PersonalUIShortcutBarsWidgets::IconsFor(SB::Book().Shown(Place));
	TestTrue(TEXT("a wand spell slot with no spell: no icon (PaintWand), not the Wand item's"), SB::Book().Shown(Place).Kind == EKind::Wand && SB::Book().Shown(Place).Spell == 0
		&& Slot.Icon == nullptr && Slot.bSpell);
	SB::SetWorldForTests({});
	return true;
}

// Automation build B tabs (gvbz, 2026-12-07; replaces the layer with holes of build B changes): the macro window blocks nothing. It is an
// ordinary own window on the desk: moved by its tab row, not sized, its place kept, stacked with the other windows and closed by Escape in
// their order. While it is open the Backpack page, the main pack's window, the main menu window whole (its tabs, moving, sizing) and the
// Shortcut Menu's slots and keys work as usual; a slot key with one of its fields holding the keyboard types into the field and uses no
// slot. Save writes to the place it was opened for, whatever happened to that slot; a second opening moves the one window to the new place.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMacroBackpackTest, "ACE.Personal.UI.ShortcutBars.MacroBackpack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMacroBackpackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::ETab;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the window's part skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMacroBackpack"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	const FString BackpackFile = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIShortcutBarsMacroBackpack.backpack.json");
	IFileManager::Get().Delete(*BackpackFile, false, true, true);
	PersonalUIBackpack::SetSavePathForTests(BackpackFile);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
	// Gvbz's items: a wand, an orb (casters) and a mana stone, in the main pack.
	constexpr int32 WandGuid = 0x80000601, OrbGuid = 0x80000602, StoneGuid = 0x80000603;
	SB::FWorld World = MagicWorld();
	World.Inventory.Add(Caster(WandGuid, TEXT("Wand"), 2472));
	World.Inventory.Add(Caster(OrbGuid, TEXT("Orb"), 2366));
	World.Inventory.Add(Item(StoneGuid, TEXT("Mana Stone"), 2434, 1, 0));
	SB::SetWorldForTests(World);
	FPersonalUIBackpackSnapshot Snapshot;
	Snapshot.bValid = true;
	Snapshot.Server = TEXT("test");
	Snapshot.Character = TEXT("macrobackpack");
	Snapshot.PlayerGuid = Player;
	Snapshot.Worn.SetNum(PersonalUIBackpack::Places().Num());
	{
		FPersonalUIBackpackPack& Main = Snapshot.Packs.AddDefaulted_GetRef();
		Main.Guid = Player;
		Main.bMain = true;
		Main.Name = TEXT("Backpack");
		Main.Slots = 102;
		for (const TPair<int32, int32>& Each : {TPair<int32, int32>(WandGuid, 0x06001578), TPair<int32, int32>(OrbGuid, 0x060011F4), TPair<int32, int32>(StoneGuid, 0x060032D4)})
		{
			FPersonalUIBackpackItem& I = Main.Items.AddDefaulted_GetRef();
			I.Guid = Each.Key;
			I.IconId = Each.Value;
			I.Count = 1;
		}
	}
	static const FSlateColorBrush Flat(FLinearColor(0.5f, 0.3f, 0.2f));
	FPersonalUIBackpackArt Art;
	Art.Item = [](const FPersonalUIBackpackItem& I) { FPersonalUIBackpackIcons Out; Out.Icon = I.IconId ? &Flat : nullptr; return Out; };
	PersonalUIBackpack::SetArtForTests(&Art);
	PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
	// The list reads the Backpack's real selection (one item, from the test's world in place of the client).
	PersonalUIItemList::SetSelectionForTests([&World](FACEWorldObject& Out)
	{
		const PersonalUIBackpack::FSelection& Sel = PersonalUIBackpack::Selection();
		const FACEWorldObject* Found = Sel.Num() == 1 ? World.Inventory.FindByPredicate([&Sel](const FACEWorldObject& O) { return O.Guid == Sel.Get()[0]; }) : nullptr;
		if (Found)
		{
			Out = *Found;
		}
		return Found != nullptr;
	});
	ON_SCOPE_EXIT
	{
		SB::SetKeyboardFocusForTests(nullptr);
		SB::CloseMacroWindow(TEXT("test"));
		PersonalUIItemList::SetSelectionForTests(nullptr);
		PersonalUIBackpack::ClearSelection(TEXT("test"));
		PersonalUIPackWindows::Close(Player, TEXT("test"));
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIBackpack::SetArtForTests(nullptr);
		PersonalUIBackpack::SetSavePathForTests(FString());
		SB::SetWorldForTests({});
	};
	// The desk: the main menu window on Backpack at the left, the macro window beside it, the main pack's window at the right, the
	// Shortcut Menu at the bottom right.
	const FIntPoint Screen(2600, 1200);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Desk.SetScreen(Screen, 100);
	SB::SetRows(1);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(1700, 1080));
	PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
	const FString MenuId = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	Desk.MoveTo(MenuId, FIntPoint(20, 20));
	TestTrue(TEXT("the main pack's window"), PersonalUIPackWindows::Open(Player));
	Desk.MoveTo(PersonalUIPackWindows::IdFor(Player), FIntPoint(1900, 20));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	// A drag of a window's frame as Slate delivers it (the scene has no mouse capture): the press on the frame, then the desk's move.
	auto DeskDrag = [&Scene, &Desk](FIntPoint From, FIntPoint By)
	{
		Scene.Press(From);
		const bool bFrame = !Desk.GetDragging().IsEmpty();
		for (int32 I = 1; bFrame && I <= 6; ++I)
		{
			Desk.DragTo(FIntPoint(By.X * I / 6, By.Y * I / 6), false);
		}
		if (bFrame)
		{
			Desk.EndDrag();
		}
		Scene.Release(From + By);
		Scene.Paint();
		return bFrame;
	};
	const TArray<TSharedRef<SPersonalUIBackpackPage>> OpenPages = PersonalUIBackpack::Pages();
	const TSharedPtr<SPersonalUIBackpackPage> Page = OpenPages.Num() ? OpenPages.Last() : TSharedPtr<SPersonalUIBackpackPage>();
	const TArray<TSharedRef<SPersonalUIPackWindow>> PackWindows = PersonalUIPackWindows::Windows();
	const TSharedPtr<SPersonalUIPackWindow> PackWindow = PackWindows.Num() ? PackWindows.Last() : TSharedPtr<SPersonalUIPackWindow>();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	const TSharedPtr<SPersonalUIMenuWindow> MenuWindow = PersonalUIMenu::FindWidget(MenuId);
	if (!TestTrue(TEXT("the page, the main pack's window, the Shortcut Menu"), Page && PackWindow && Bar && MenuWindow && Page->FindItemSlot(WandGuid) && PackWindow->FindItemSlot(OrbGuid)))
	{
		return false;
	}
	// A slot of the Shortcut Menu with a spell (a click on it casts).
	const int32 SpellPlace = PlaceOf(0, 0);
	SB::BindSpell(SpellPlace, 1790, TEXT("test"));
	// New Macro on a slot, Buff Sequence chosen: an own window on the desk, in front, and no modal layer.
	const int32 Place = PlaceOf(0, 5);
	const int32 ModalBefore = SPersonalUIModal::NumOpen();
	SB::OpenMacroWindow(Place, TEXT("test"));
	const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(SB::MacroWindowId);
	if (!TestTrue(TEXT("the window on the desk"), W && Frame && Frame->GetContent() == W && PersonalUIWindows::IsOpen(SB::MacroWindowId)))
	{
		return false;
	}
	TestEqual(TEXT("no modal layer"), SPersonalUIModal::NumOpen(), ModalBefore);
	TestEqual(TEXT("in front of the other windows"), Desk.Order().Last(), FString(SB::MacroWindowId));
	Desk.MoveTo(SB::MacroWindowId, FIntPoint(950, 60));
	W->ChooseFunction(EFunction::BuffSequence);
	W->ShowTab(ETab::Function, TEXT("test"));
	Scene.Paint();
	const TSharedPtr<SPersonalUIItemList> L = W->GetCastingList();
	if (!TestTrue(TEXT("Casting Items"), L.IsValid()))
	{
		return false;
	}
	const FIntRect WindowRect = Desk.Rect(SB::MacroWindowId);
	TestTrue(TEXT("the window 612 x 647 at 100%, its look drawn whole at its place"), WindowRect.Size() == FIntPoint(612, 647) && RectOf(W->GetWindow()) == WindowRect);
	TestTrue(TEXT("the test's layout: the macro window over none of the others"), !WindowRect.Intersect(RectOf(MenuWindow)) && !WindowRect.Intersect(RectOf(PackWindow)) && !WindowRect.Intersect(RectOf(Bar)));
	// A real click on the wand in the Backpack page: selected; Add Selected Item available at once.
	PersonalUIBackpack::ClearSelection(TEXT("test"));
	TestFalse(TEXT("nothing selected: Add Selected Item not available"), L->GetButton(PersonalUIItemList::AddButton)->IsEnabled());
	Scene.Click(Middle(RectOf(Page->FindItemSlot(WandGuid))));
	TestEqual(TEXT("the wand selected"), PersonalUIBackpack::Selection().Get(), TArray<int32>({WandGuid}));
	Scene.Paint();
	TestTrue(TEXT("Add Selected Item available"), L->GetButton(PersonalUIItemList::AddButton)->IsEnabled());
	Scene.Click(Middle(RectOf(L->GetButton(PersonalUIItemList::AddButton))));
	TestTrue(TEXT("the wand added"), L->GetItems().Num() == 1 && L->GetItems()[0].Guid == WandGuid);
	// Then the orb, in the main pack's window.
	Scene.Click(Middle(RectOf(PackWindow->FindItemSlot(OrbGuid))));
	TestEqual(TEXT("the orb selected in the main pack's window"), PersonalUIBackpack::Selection().Get(), TArray<int32>({OrbGuid}));
	Scene.Paint();
	Scene.Click(Middle(RectOf(L->GetButton(PersonalUIItemList::AddButton))));
	TestTrue(TEXT("the orb added after it"), L->GetItems().Num() == 2 && L->GetItems()[1].Guid == OrbGuid);
	// The Shortcut Menu: a click on a slot and the slot's key cast its spell; the window stays open.
	F.Calls.Reset();
	Scene.Click(Middle(RectOf(Bar->GetSlot(SpellPlace))));
	TestTrue(TEXT("a Shortcut Menu slot's click casts, the window stays"), F.Calls.Contains(TEXT("cast 1790")) && SB::IsMacroWindowOpen());
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(SpellPlace));
	TestTrue(TEXT("the slot's key casts, the window stays"), F.Calls.Contains(TEXT("cast 1790")) && SB::IsMacroWindowOpen());
	// A field of the window holding the keyboard: the slot's key types into it and uses no slot.
	W->ShowTab(ETab::Macro, TEXT("test"));
	Scene.Paint();
	const TSharedPtr<SWidget> NameField = W->GetNameInput()->GetEditable();
	SB::SetKeyboardFocusForTests([NameField] { return NameField; });
	TestTrue(TEXT("Macro Name has the keyboard"), SB::TextFieldHasKeyboard());
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(SpellPlace));
	if (NameField)
	{
		NameField->OnKeyChar(NameField->GetPaintSpaceGeometry(), FCharacterEvent(TEXT('1'), FModifierKeysState(), 0, false));
	}
	TestTrue(TEXT("the key types into the field, no slot used"), F.Calls.IsEmpty() && W->GetNameInput()->GetText().ToString() == TEXT("1"));
	SB::SetKeyboardFocusForTests([] { return TSharedPtr<SWidget>(); });
	TestFalse(TEXT("the keyboard back with the game"), SB::TextFieldHasKeyboard());
	SB::PressCommandForTests(SB::SlotCommand(SpellPlace));
	TestTrue(TEXT("then the key uses the slot again"), F.Calls.Contains(TEXT("cast 1790")));
	SB::SetKeyboardFocusForTests(nullptr);
	// Buff Sequence again (typing chose the macro).
	W->ShowTab(ETab::Function, TEXT("test"));
	W->ChooseFunction(EFunction::BuffSequence);
	Scene.Paint();
	// The main menu window whole: a press on it brings it in front, a section tab works, its bottom edge sizes the Backpack page, its
	// head moves it.
	Desk.Options.bUiLocked = false;
	const FIntRect MenuBefore = Desk.Rect(MenuId);
	Scene.Click(Middle(RectOf(Page->FindItemSlot(StoneGuid))));
	TestTrue(TEXT("a press on the main menu window brings it in front of the macro window"), Desk.ZOf(MenuId) > Desk.ZOf(SB::MacroWindowId));
	{
		const FIntPoint Edge(MenuBefore.Min.X + MenuBefore.Width() / 2, MenuBefore.Max.Y - 2);
		TestEqual(TEXT("the main menu window's bottom edge on the Backpack page sizes it"), int32(Desk.ZoneAt(MenuId, Edge - MenuBefore.Min)), int32(EPersonalUIZone::Bottom));
		DeskDrag(Edge, FIntPoint(0, 60));
		TestTrue(TEXT("sized with the macro window open"), Desk.Rect(MenuId).Height() > MenuBefore.Height() && SB::IsMacroWindowOpen());
	}
	{
		// Its head: the section row's empty part right of the last section tab.
		const FIntRect Now = Desk.Rect(MenuId);
		FIntPoint Head(INDEX_NONE, INDEX_NONE);
		for (int32 X = Now.Max.X - 80; X > Now.Min.X + 40 && Head.X == INDEX_NONE; X -= 4)
		{
			const FIntPoint P(X, Now.Min.Y + 12);
			Head = Desk.ZoneAt(MenuId, P - Now.Min) == EPersonalUIZone::Move ? P : Head;
		}
		if (TestTrue(TEXT("the main menu window's head"), Head.X != INDEX_NONE))
		{
			DeskDrag(Head, FIntPoint(40, 30));
			TestTrue(TEXT("moved by its head with the macro window open"), Desk.Rect(MenuId).Min == Now.Min + FIntPoint(40, 30));
		}
	}
	const int32 Spells = PersonalUIMenu::FindSection(TEXT("Spells"));
	const TSharedPtr<SPersonalUIMenuWindow> MenuNow = PersonalUIMenu::FindWidget(MenuId);
	if (MenuNow && MenuNow->GetSectionTabs() && MenuNow->GetSectionTabs()->GetTabs().IsValidIndex(Spells))
	{
		Scene.Click(Middle(RectOf(MenuNow->GetSectionTabs()->GetTabs()[Spells])));
		TestEqual(TEXT("a section tab works: Spells"), PersonalUIMenu::SectionOf(MenuId), Spells);
		Scene.Paint();
		if (const TSharedPtr<SPersonalUIMenuWindow> MenuAfter = PersonalUIMenu::FindWidget(MenuId); MenuAfter && MenuAfter->GetSectionTabs())
		{
			Scene.Click(Middle(RectOf(MenuAfter->GetSectionTabs()->GetTabs()[PersonalUIMenu::FindSection(TEXT("Backpack"))])));
		}
	}
	else
	{
		AddError(TEXT("the main menu window's section tabs"));
	}
	TestTrue(TEXT("the macro window stays open, its choice kept"), SB::IsMacroWindowOpen() && W->GetFunction() == TOptional<EFunction>(EFunction::BuffSequence) && L->GetItems().Num() == 2);
	// The macro window moves by its head (the tab row's empty part) and does not size; a press on it brings it in front.
	{
		const FIntRect Before = Desk.Rect(SB::MacroWindowId);
		const FIntPoint Head(FMath::RoundToInt(float(RectOf(W->GetTabRow()->GetTabs()[1]).Max.X + RectOf(W->GetCloseButton()).Min.X) / 2.f), Before.Min.Y + 18);
		TestEqual(TEXT("the macro window's head"), int32(Desk.ZoneAt(SB::MacroWindowId, Head - Before.Min)), int32(EPersonalUIZone::Move));
		DeskDrag(Head, FIntPoint(50, 40));
		const FIntRect Moved = Desk.Rect(SB::MacroWindowId);
		TestTrue(TEXT("moved by its head, its size kept"), Moved.Min == Before.Min + FIntPoint(50, 40) && Moved.Size() == Before.Size());
		TestEqual(TEXT("in front after the press"), Desk.Order().Last(), FString(SB::MacroWindowId));
		bool bAnyResize = false;
		for (const FIntPoint P : {FIntPoint(Moved.Width() - 1, Moved.Height() / 2), FIntPoint(Moved.Width() / 2, Moved.Height() - 1), FIntPoint(0, Moved.Height() / 2),
			FIntPoint(Moved.Width() - 1, Moved.Height() - 1), FIntPoint(Moved.Width() / 2, 0)})
		{
			const EPersonalUIZone Z = Desk.ZoneAt(SB::MacroWindowId, P);
			bAnyResize |= Z != EPersonalUIZone::None && Z != EPersonalUIZone::Body && Z != EPersonalUIZone::Move;
		}
		TestFalse(TEXT("no edge or corner sizes it"), bAnyResize);
		const FIntPoint Corner(Moved.Max.X - 1, Moved.Max.Y - 1);
		TestFalse(TEXT("a press at its corner starts no sizing"), DeskDrag(Corner, FIntPoint(60, 60)) && Desk.Rect(SB::MacroWindowId).Size() != Moved.Size());
		TestEqual(TEXT("a drag at its corner: its size kept"), Desk.Rect(SB::MacroWindowId).Size(), Moved.Size());
	}
	// Its place is kept: closed and opened again, it opens where it was (saved with the windows).
	const FIntPoint KeptAt = Desk.Rect(SB::MacroWindowId).Min;
	W->Cancel(TEXT("test"));
	TestTrue(TEXT("Cancel: closed, nothing saved, off the desk"), !SB::IsMacroWindowOpen() && SB::Book().Shown(Place).IsEmpty() && !PersonalUIWindows::IsOpen(SB::MacroWindowId)
		&& Desk.FindSaved(SB::MacroWindowId));
	SB::OpenMacroWindow(Place, TEXT("test"));
	TestEqual(TEXT("opened again where it was"), Desk.Rect(SB::MacroWindowId).Min, KeptAt);
	// A second New Macro or Edit Macro...: the one window moves to the new place, where it is.
	const int32 Other = PlaceOf(0, 7);
	TSharedPtr<SPersonalUIShortcutMacroWindow> W2 = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	SB::OpenMacroWindow(Other, TEXT("test"));
	const TSharedPtr<SPersonalUIShortcutMacroWindow> W3 = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	TestTrue(TEXT("a second opening: one window, for the new place, where it was"), W3 && W3 != W2 && SB::MacroWindowPlace() == Other && PersonalUIWindows::Find(SB::MacroWindowId)
		&& PersonalUIWindows::Find(SB::MacroWindowId)->GetContent() == W3 && Desk.Rect(SB::MacroWindowId).Min == KeptAt
		&& Desk.Order().FilterByPredicate([](const FString& Id) { return Id == SB::MacroWindowId; }).Num() == 1);
	// The slot changed from outside while it is open: Save writes to the place it was opened for.
	W3->ChooseFunction(EFunction::TargetSelf);
	SB::BindSpell(Other, 1790, TEXT("test"));
	TestTrue(TEXT("bound over from outside: Save writes to the same place"), W3->Save() && SB::Book().Shown(Other).Kind == EKind::Self);
	SB::OpenMacroWindow(Other, TEXT("test"));
	TSharedPtr<SPersonalUIShortcutMacroWindow> W4 = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	W4->ChooseFunction(EFunction::MeleeHigh);
	SB::Clear(Other, TEXT("test"));
	TestTrue(TEXT("cleared from outside: Save writes to the same place"), W4->Save() && SB::Book().Shown(Other).Kind == EKind::Melee);
	SB::OpenMacroWindow(Other, TEXT("test"));
	W4 = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	W4->ChooseFunction(EFunction::BuffSequence);
	TestTrue(TEXT("dragged away from outside"), SB::SwapPlaces(Other, PlaceOf(0, 9), TEXT("test")) && SB::Book().Shown(PlaceOf(0, 9)).Kind == EKind::Melee);
	TestTrue(TEXT("dragged away: Save writes to the same place"), W4->Save() && SB::Book().Shown(Other).Kind == EKind::Buffs && SB::Book().Shown(PlaceOf(0, 9)).Kind == EKind::Melee);
	// Escape in the stack's order: the window opened last first. The main menu window opened before the macro window: the macro window
	// closes first, then the main menu window.
	PersonalUIBackpack::ClearSelection(TEXT("test"));
	SB::OpenMacroWindow(Place, TEXT("test"));
	TestTrue(TEXT("Escape: the macro window (opened last) closes first, nothing saved"), FPersonalNewInterface::HandleEscape(false) && !SB::IsMacroWindowOpen()
		&& PersonalUIMenu::IsOpen(MenuId) && SB::Book().Shown(Place).IsEmpty());
	// A main menu window opened after it closes first.
	SB::OpenMacroWindow(Place, TEXT("test"));
	const FString SecondMenu = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Spells")), INDEX_NONE, FString(), TEXT("test"));
	TestTrue(TEXT("Escape: the main menu window opened after it closes first"), FPersonalNewInterface::HandleEscape(false) && !PersonalUIMenu::IsOpen(SecondMenu) && SB::IsMacroWindowOpen());
	TestTrue(TEXT("Escape again: the macro window"), FPersonalNewInterface::HandleEscape(false) && !SB::IsMacroWindowOpen() && PersonalUIMenu::IsOpen(MenuId));
	return true;
}

// Automation build B changes (gvbz, 2026-12-06): the menu order on each kind of function slot. Examine stays the first row where the slot
// has it (a wand spell slot with a spell), Edit Macro... right after it; with no Examine (attacks, Target Self, Buff Sequence, a wand spell
// slot with no spell yet) Edit Macro... is first. A macro's and a spell's slot are as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMenuOrderTest, "ACE.Personal.UI.ShortcutBars.MenuOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMenuOrderTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMenuOrder"));
	SB::SetWorldForTests(MagicWorld());
	const TCHAR* Edit = TEXT("Edit Macro...");
	const TCHAR* Key = TEXT("Set Key...");
	const TCHAR* Clear = TEXT("Clear Slot");
	struct FCase
	{
		const TCHAR* Name;
		FSlot Slot;
		TArray<FString> Rows;
	};
	const TArray<FCase> Cases = {
		{TEXT("melee attack"), FSlot::MakeAttack(false, HeightHigh), {Edit, Key, Clear}},
		{TEXT("missile attack"), FSlot::MakeAttack(true, HeightLow), {Edit, Key, Clear}},
		{TEXT("Target Self"), FSlot::MakeSelf(), {Edit, Key, Clear}},
		{TEXT("Auto Buff"), FSlot::MakeBuffs(), {Edit, Key, Clear, PersonalUIBuffSequence::AutocastRow, PersonalUIBuffSequence::IdleRow}},
		{TEXT("Summon"), FSlot::MakeSummon(), {Edit, Key, Clear, PersonalUIShortcutAuto::AutocastRow}},
		{TEXT("wand spell with a spell"), FSlot::MakeWand(2054, TEXT("Wand Spell"), 0), {SB::ExamineRow, Edit, Key, Clear}},
		{TEXT("wand spell with no spell yet"), FSlot::MakeWand(), {Edit, Key, Clear}},
		{TEXT("macro (as before)"), FSlot::MakeMacro(TEXT("M"), 0x06001234, TEXT("/say hi"), 0), {Key, Edit, Clear}},
		{TEXT("spell (as before)"), FSlot::MakeSpell(1790, TEXT("Spell"), 0), {SB::ExamineRow, Key, TEXT("Add Macro..."), Clear}},
	};
	for (int32 I = 0; I < Cases.Num(); ++I)
	{
		const int32 Place = PlaceOf(0, I);
		SB::Bind(Place, Cases[I].Slot, TEXT("test"));
		TestEqual(FString::Printf(TEXT("%s: its rows"), Cases[I].Name), FString::Join(SB::MenuItems(false, Place), TEXT(", ")), FString::Join(Cases[I].Rows, TEXT(", ")));
	}
	SB::SetWorldForTests({});
	return true;
}

// Automation build B changes: pictures (every step) of the function slots' menus with the new order: a wand spell slot's (Examine, then
// Edit Macro...), Target Self's and Buff Sequence's (Edit Macro... first). The attack's is AutoB_Menu_Function. The window with the
// Wand Spell cell is AutoB_Macro_BuffSequence and AutoB_Macro_Edit.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBFixPicturesTest, "ACE.Personal.UI.ShortcutBars.AutoBFixPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBFixPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBFixPictures"));
	PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0x06000102);
	PersonalUIBuffSequence::SetIconForTests(0x06000105);
	ON_SCOPE_EXIT
	{
		PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0);
		PersonalUIBuffSequence::SetIconForTests(0);
		SB::SetWorldForTests({});
	};
	SB::SetWorldForTests(MagicWorld());
	const FString Out = PictureDir() / TEXT("AutoBFix");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	struct FMenuCase
	{
		const TCHAR* Name;
		int32 Column;
		const TCHAR* First;
	};
	const FMenuCase Cases[] = {{TEXT("AutoBFix_Menu_Wand"), 0, SB::ExamineRow}, {TEXT("AutoBFix_Menu_TargetSelf"), 1, TEXT("Edit Macro...")},
		{TEXT("AutoBFix_Menu_AutoBuff"), 2, TEXT("Edit Macro...")}};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(24.f, Step);
		PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
		const FIntPoint Screen(Css(900.f, Step), Css(420.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		for (const FMenuCase& Case : Cases)
		{
			PersonalUIWindows::CloseAll();
			Desk.SetSaved(SB::MainId, nullptr);
			Desk.SetSaved(SB::AuxId, nullptr);
			SB::SetRows(1);
			SB::SetPage(0, TEXT("picture"));
			for (int32 P = 0; P < Places; ++P)
			{
				SB::Clear(P, TEXT("picture"));
			}
			SB::Bind(PlaceOf(0, 0), FSlot::MakeWand(2054, TEXT("Wand Spell"), 0), TEXT("picture"));
			SB::Bind(PlaceOf(0, 1), FSlot::MakeSelf(), TEXT("picture"));
			SB::BindBuffs(PlaceOf(0, 2), TEXT("picture"));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[DeskRoot()];
			SB::SetMenuScale(100, TEXT("picture"));
			SB::SyncWindowsForTests();
			PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
			Desk.MoveTo(SB::MainId, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
			PersonalUIWindows::SetPinned(SB::MainId, false);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
			if (!TestTrue(At + TEXT(": the Shortcut Menu"), Bar.IsValid()))
			{
				continue;
			}
			Render(Scene, Screen);
			FIntRect WindowRect = Desk.Rect(SB::MainId);
			WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
			FIntRect Area(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
			const int32 Place = PlaceOf(0, Case.Column);
			const FIntRect SlotRect = RectOf(Bar->GetSlot(Place));
			Bar->OpenMenu(Place, FVector2D(SlotRect.Min.X + Css(20.f, Step), SlotRect.Max.Y + Css(6.f, Step)));
			Render(Scene, Screen);
			if (const TSharedPtr<SWidget> Menu = Bar->GetMenu(); TestTrue(At + TEXT(": ") + Case.Name + TEXT(": the menu is open"), Menu.IsValid()))
			{
				const FIntRect MenuRect = RectOf(Menu);
				Area.Max = FIntPoint(FMath::Max(Area.Max.X, MenuRect.Max.X + M), FMath::Max(Area.Max.Y, MenuRect.Max.Y + M));
				TestEqual(At + TEXT(": ") + Case.Name + TEXT(": its first row"), SB::MenuItems(false, Place)[0], FString(Case.First));
			}
			const FPicture Picture = Render(Scene, Screen);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Case.Name), Crop(Picture, Area));
			if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
			{
				A->Close();
			}
		}
	}
	return true;
}

// Automation build B tabs (gvbz, 2026-12-07; mock-up Mockups\MacroTabs_Window.png): the macro window's folder tabs, Macro then Function, in
// the title line with Close at the right and no title text; what each tab shows (no headings over the parts; Function Type on the Function
// tab; Function Options only for a function that has options); the opening tab per slot kind, not kept between openings; a tab change
// builds nothing; the one choice across the tabs; Save and Cancel in one place on both tabs, Save saving the one chosen whatever tab shows;
// Element Changer's question on Save; one height on both tabs whatever function is chosen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsMacroTabsTest, "ACE.Personal.UI.ShortcutBars.MacroTabs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsMacroTabsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EChoice;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::ETab;
	TestEqual(TEXT("the tabs' names"), FString(PersonalUIShortcutMacro::TabName(ETab::Macro)) + TEXT(", ") + PersonalUIShortcutMacro::TabName(ETab::Function), FString(TEXT("Macro, Function")));
	TestTrue(TEXT("the opening tab: Function for a function's slot, Macro for an empty one or a macro's"),
		PersonalUIShortcutMacro::TabFor(FSlot()) == ETab::Macro && PersonalUIShortcutMacro::TabFor(FSlot::MakeMacro(TEXT("M"), 0x06001003, TEXT("/a"), 0)) == ETab::Macro
		&& PersonalUIShortcutMacro::TabFor(FSlot::MakeSelf()) == ETab::Function && PersonalUIShortcutMacro::TabFor(FSlot::MakeBuffs()) == ETab::Function
		&& PersonalUIShortcutMacro::TabFor(FSlot::MakeAttack(true, HeightLow)) == ETab::Function && PersonalUIShortcutMacro::TabFor(FSlot::MakeWand()) == ETab::Function);
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the window's part skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsMacroTabs"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	SB::FWorld World = MagicWorld();
	World.HeldCaster = 0x80000500;
	World.HeldCasterSpell = 1790;
	SB::SetWorldForTests(World);
	FPersonalUIConfirmForm Asked;
	TFunction<void(const FString&)> Answer;
	SB::SetAskForTests([&Asked, &Answer](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer) { Asked = Form; Answer = MoveTemp(OnAnswer); return true; });
	ON_SCOPE_EXIT
	{
		SB::SetAskForTests(nullptr);
		SB::SetWorldForTests({});
	};
	SB::SetRows(2);
	const int32 Empty = PlaceOf(0, 0), MacroPlace = PlaceOf(0, 1), Attack = PlaceOf(0, 2), Self = PlaceOf(0, 3), Wand = PlaceOf(0, 4), Buffs = PlaceOf(0, 5), Spell = PlaceOf(0, 6);
	SB::Bind(MacroPlace, FSlot::MakeMacro(TEXT("Home"), 0x06001003, TEXT("/hom"), 0), TEXT("test"));
	SB::Bind(Attack, FSlot::MakeAttack(false, HeightLow), TEXT("test"));
	SB::Bind(Self, FSlot::MakeSelf(), TEXT("test"));
	SB::BindWand(Wand, TEXT("test"));
	SB::BindBuffs(Buffs, TEXT("test"));
	SB::BindSpell(Spell, 1790, TEXT("test"));
	// The opening tab per slot kind (New Macro, Add Macro... or Edit Macro... on it).
	const struct
	{
		int32 Place;
		ETab Tab;
		const TCHAR* Name;
	} Opens[] = {{Empty, ETab::Macro, TEXT("an empty slot")}, {MacroPlace, ETab::Macro, TEXT("a macro's slot")}, {Spell, ETab::Macro, TEXT("a spell's slot (Add Macro...)")},
		{Attack, ETab::Function, TEXT("an attack's slot")}, {Self, ETab::Function, TEXT("a Target Self slot")}, {Wand, ETab::Function, TEXT("a wand spell slot")},
		{Buffs, ETab::Function, TEXT("a Buff Sequence slot")}};
	for (const auto& O : Opens)
	{
		const TSharedPtr<SPersonalUIShortcutMacroWindow> W = OpenMacro(O.Place);
		TestTrue(FString::Printf(TEXT("%s: opens on %s"), O.Name, PersonalUIShortcutMacro::TabName(O.Tab)), W && W->GetTab() == O.Tab && W->GetTabRow()
			&& W->GetTabRow()->GetSelected() == int32(O.Tab) && W->GetPage(O.Tab)->GetVisibility() != EVisibility::Collapsed
			&& W->GetPage(O.Tab == ETab::Macro ? ETab::Function : ETab::Macro)->GetVisibility() == EVisibility::Collapsed);
		SB::CloseMacroWindow(TEXT("test"));
	}
	{
		SB::PickMenu(false, Buffs, TEXT("Edit Macro..."), TEXT("test"));
		TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		TestTrue(TEXT("Edit Macro... on a function's slot: the Function tab"), W && W->GetTab() == ETab::Function);
		if (W)
		{
			W->ShowTab(ETab::Macro, TEXT("test"));
			W->Cancel(TEXT("test"));
		}
		SB::PickMenu(false, Buffs, TEXT("Edit Macro..."), TEXT("test"));
		W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		TestTrue(TEXT("the tab is not kept between openings: Function again"), W && W->GetTab() == ETab::Function);
		if (W)
		{
			W->Cancel(TEXT("test"));
		}
		W = OpenMacro(Empty);
		TestTrue(TEXT("an empty slot after that: Macro"), W && W->GetTab() == ETab::Macro);
		SB::CloseMacroWindow(TEXT("test"));
	}
	// The window: the tab row in the title line, no title text, Close at the right.
	TSharedPtr<SPersonalUIShortcutMacroWindow> W = OpenMacro(Empty);
	if (!TestTrue(TEXT("the window"), W && W->GetTabRow() && W->GetTabRow()->GetTabs().Num() == 2 && W->GetCloseButton()))
	{
		return false;
	}
	FHitScene Scene(SNew(SPersonalUIScaler)[SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top)[W.ToSharedRef()]], FIntPoint(900, 900));
	Scene.Paint();
	const TArray<TSharedPtr<SPersonalUITab>> Tabs = W->GetTabRow()->GetTabs();
	const FIntRect WindowR = RectOf(W->GetWindow()), BodyR = RectOf(W->GetBody()), MacroTabR = RectOf(Tabs[0]), FunctionTabR = RectOf(Tabs[1]), CloseR = RectOf(W->GetCloseButton());
	TestFalse(TEXT("no title text (no New Macro, no Edit Macro)"), W->GetWindow()->GetTitleBar().IsValid());
	// Long check fixes (plan 46): the tabs 8 css px under the body's top and Close 7 down, 9 from the right, as the main menu window's.
	TestTrue(FString::Printf(TEXT("the tabs at the top left (%d down), Macro then Function, Close at the right of the same line (%d down, %d from the right)"),
		MacroTabR.Min.Y - BodyR.Min.Y, CloseR.Min.Y - BodyR.Min.Y, BodyR.Max.X - CloseR.Max.X), MacroTabR.Min.Y - BodyR.Min.Y == Css(8.f, 100)
		&& MacroTabR.Max.X <= FunctionTabR.Min.X && FunctionTabR.Min.Y == MacroTabR.Min.Y && CloseR.Min.X > FunctionTabR.Max.X && BodyR.Max.X - CloseR.Max.X == Css(9.f, 100)
		&& CloseR.Min.Y - BodyR.Min.Y == Css(7.f, 100));
	TestTrue(TEXT("the tabs are the main menu window's section tab piece"), Tabs[0]->GetPieceName().ToString().Contains(TEXT("section")));
	// One height: 647 css px outside the frame at 100% (the inside 639), on both tabs, whatever function is chosen.
	const int32 WindowH = WindowR.Height();
	AddInfo(FString::Printf(TEXT("the window at 100%%: %d x %d px (inside %d x %d)"), WindowR.Width(), WindowH, BodyR.Width(), BodyR.Height()));
	TestTrue(TEXT("the window 612 x 647 at 100% (inside 604 x 639)"), WindowR.Width() == 612 && WindowH == 647 && W->BodyHeightPx() == Css(639.f, 100));
	// The Macro tab: the macro part, no heading over it; the Function tab's page collapsed.
	TestTrue(TEXT("Macro: the macro part shows"), RectOf(W->GetNameInput()).Width() > 0 && W->GetPage(ETab::Function)->GetVisibility() == EVisibility::Collapsed);
	TestTrue(TEXT("no heading over either part (Assign Custom Macro to Slot, Assign Function to Slot)"), !W->GetPlaced().Contains(TEXT("heading custom")) && !W->GetPlaced().Contains(TEXT("heading")));
	const FIntRect SaveOnMacro = RectOf(W->GetButton(TEXT("Save"))), CancelOnMacro = RectOf(W->GetButton(TEXT("Cancel")));
	TestTrue(TEXT("Save and Cancel at the bottom right (Save Macro is gone)"), !W->GetButton(TEXT("Save Macro")) && SaveOnMacro.Max.X < CancelOnMacro.Min.X
		&& CancelOnMacro.Max.X == BodyR.Max.X - Css(16.f, 100) && CancelOnMacro.Max.Y == BodyR.Max.Y - Css(16.f, 100));
	// The Function tab by a click: Function Type, the cells, nothing built.
	const TSharedPtr<SPersonalUIItemSlot> FirstCell = W->GetFunctionCells()[0];
	const TSharedPtr<SPersonalUITextInput> NameBefore = W->GetNameInput();
	Scene.Click(Middle(FunctionTabR));
	TestTrue(TEXT("a click on Function: that tab"), W->GetTab() == ETab::Function && W->GetTabRow()->GetSelected() == 1 && W->GetPage(ETab::Macro)->GetVisibility() == EVisibility::Collapsed);
	TestTrue(TEXT("a tab change builds nothing"), W->GetFunctionCells()[0] == FirstCell && W->GetNameInput() == NameBefore);
	const FIntRect* Heading = W->GetPlaced().Find(TEXT("heading Function Type"));
	TestTrue(TEXT("Function: the heading Function Type, the cells under it"), Heading && RectOf(FirstCell).Width() == 40 && RectOf(FirstCell).Min.Y > BodyR.Min.Y + Heading->Max.Y);
	TestTrue(TEXT("Function, none chosen: no name, no Function Options"), W->GetFunctionText().IsEmpty() && !W->GetPlaced().Contains(TEXT("heading options")));
	TestTrue(TEXT("Save and Cancel in the same place on both tabs"), RectOf(W->GetButton(TEXT("Save"))) == SaveOnMacro && RectOf(W->GetButton(TEXT("Cancel"))) == CancelOnMacro);
	TestEqual(TEXT("the same height on Function"), RectOf(W->GetWindow()).Height(), WindowH);
	// Buff Sequence: Function Options with its Casting Items; an attack: none; the height stays.
	Scene.Click(Middle(RectOf(W->GetFunctionCells()[int32(EFunction::BuffSequence)])));
	TestTrue(TEXT("Auto Buff: its name, Function Options, Casting Items"), W->GetFunctionText() == TEXT("Auto Buff") && W->GetPlaced().Contains(TEXT("heading options")) && W->GetCastingList());
	TestEqual(TEXT("Auto Buff: the same height"), RectOf(W->GetWindow()).Height(), WindowH);
	TestTrue(TEXT("its options above Save"), RectOf(W->GetCastingList()).Max.Y < RectOf(W->GetButton(TEXT("Save"))).Min.Y);
	Scene.Click(Middle(RectOf(W->GetFunctionCells()[int32(EFunction::MissileHigh)])));
	TestTrue(TEXT("an attack: no Function Options"), W->GetFunctionText() == TEXT("Missile High") && !W->GetPlaced().Contains(TEXT("heading options")) && !W->GetCastingList());
	TestEqual(TEXT("an attack: the same height"), RectOf(W->GetWindow()).Height(), WindowH);
	// The one choice across the tabs: the function chosen emptied the Macro tab; typing there clears the function.
	Scene.Click(Middle(RectOf(Tabs[0])));
	TestTrue(TEXT("Macro tab after a function: emptied, no icon"), W->GetTab() == ETab::Macro && W->GetNameInput()->GetText().IsEmpty() && W->GetIcon() == 0u);
	W->GetNameInput()->SetText(FText::FromString(TEXT("Home")));
	TestTrue(TEXT("typing on the Macro tab clears the function"), W->GetChoice() == EChoice::Macro && !W->GetFunction().IsSet());
	Scene.Click(Middle(RectOf(Tabs[1])));
	TestTrue(TEXT("the Function tab then: none chosen, no name"), W->GetFunctionText().IsEmpty() && !W->GetFunctionCells().ContainsByPredicate([](const TSharedPtr<SPersonalUIItemSlot>& C) { return C->GetOutlineName() != NAME_None; }));
	// Save saves the one chosen, whatever tab shows: a macro from the Function tab.
	W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom")));
	Scene.Click(Middle(RectOf(W->GetButton(TEXT("Save")))));
	TestTrue(TEXT("Save on the Function tab with a macro chosen: the macro saved"), !SB::IsMacroWindowOpen() && SB::Book().Shown(Empty).Kind == EKind::Macro && SB::Book().Shown(Empty).Name == TEXT("Home"));
	// A function from the Macro tab.
	SB::Clear(Empty, TEXT("test"));
	W = OpenMacro(Empty);
	FHitScene Scene2(SNew(SPersonalUIScaler)[SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top)[W.ToSharedRef()]], FIntPoint(900, 900));
	Scene2.Paint();
	W->ShowTab(ETab::Function, TEXT("test"));
	Scene2.Paint();
	Scene2.Click(Middle(RectOf(W->GetFunctionCells()[int32(EFunction::BuffSequence)])));
	W->ShowTab(ETab::Macro, TEXT("test"));
	Scene2.Paint();
	Scene2.Click(Middle(RectOf(W->GetButton(TEXT("Save")))));
	TestTrue(TEXT("Save on the Macro tab with Buff Sequence chosen: Buff Sequence saved"), !SB::IsMacroWindowOpen() && SB::Book().Shown(Empty).Kind == EKind::Buffs);
	// Nothing chosen, Save on the Function tab: not saved, the Macro tab shown with the line why.
	SB::Clear(Empty, TEXT("test"));
	W = OpenMacro(Empty);
	W->ShowTab(ETab::Function, TEXT("test"));
	TestTrue(TEXT("nothing chosen: not saved, the Macro tab shows the line"), !W->Save() && !W->GetError().IsEmpty() && W->GetTab() == ETab::Macro && SB::IsMacroWindowOpen());
	// Cancel on the Function tab: closed, nothing saved.
	W->ShowTab(ETab::Function, TEXT("test"));
	W->ChooseFunction(EFunction::TargetSelf);
	FHitScene Scene3(SNew(SPersonalUIScaler)[SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top)[W.ToSharedRef()]], FIntPoint(900, 900));
	Scene3.Paint();
	Scene3.Click(Middle(RectOf(W->GetButton(TEXT("Cancel")))));
	TestTrue(TEXT("Cancel: closed, the slot blank"), !SB::IsMacroWindowOpen() && SB::Book().Shown(Empty).IsEmpty());
	// Close at the right of the tab row: as Cancel.
	W = OpenMacro(Empty);
	FHitScene Scene4(SNew(SPersonalUIScaler)[SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top)[W.ToSharedRef()]], FIntPoint(900, 900));
	Scene4.Paint();
	Scene4.Click(Middle(RectOf(W->GetCloseButton())));
	TestTrue(TEXT("Close: closed, nothing saved"), !SB::IsMacroWindowOpen() && SB::Book().Shown(Empty).IsEmpty());
	// Element Changer still asks its question on Save.
	W = OpenMacro(Empty);
	W->ShowTab(ETab::Function, TEXT("test"));
	W->ChooseFunction(EFunction::ElementChanger);
	Asked = FPersonalUIConfirmForm();
	W->GetButton(TEXT("Save"))->Click();
	TestEqual(TEXT("Element Changer asks on Save"), Asked.Text, FString(TEXT("Replace slots 1 to 7 of the top row on this page?")));
	if (Answer)
	{
		Answer(TEXT("No"));
	}
	TestTrue(TEXT("No: the window stays"), SB::IsMacroWindowOpen());
	SB::CloseMacroWindow(TEXT("test"));
	return true;
}

// Automation build B tabs: pictures (every step) of the macro window's tabs: the Macro tab (an empty slot), the Function tab with no
// function, with Buff Sequence and two Casting Items, and with an attack (Missile Medium). The game's icons are flat stand-ins here.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBTabsPicturesTest, "ACE.Personal.UI.ShortcutBars.AutoBTabsPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBTabsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::ETab;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBTabsPictures"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	static TArray<TUniquePtr<FSlateColorBrush>> Flat;
	if (Flat.IsEmpty())
	{
		for (int32 I = 0; I < 8; ++I)
		{
			Flat.Add(MakeUnique<FSlateColorBrush>(FLinearColor::MakeFromHSV8(uint8(I * 32), 140, 170)));
		}
	}
	FPersonalUIBackpackArt Art;
	Art.Item = [](const FPersonalUIBackpackItem& Item)
	{
		FPersonalUIBackpackIcons I;
		I.Icon = Item.IconId ? Flat[uint32(Item.IconId) % 8].Get() : nullptr;
		return I;
	};
	PersonalUIBackpack::SetArtForTests(&Art);
	PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0x06000102);
	PersonalUIBuffSequence::SetIconForTests(0x06000105);
	ON_SCOPE_EXIT
	{
		PersonalUIBackpack::SetArtForTests(nullptr);
		PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0);
		PersonalUIBuffSequence::SetIconForTests(0);
		PersonalUIItemList::SetSelectionForTests(nullptr);
		SB::SetWorldForTests({});
	};
	const FString Out = PictureDir() / TEXT("AutoBTabs");
	SB::FWorld World = MagicWorld();
	World.Inventory.Add(Caster(0x80000501, TEXT("Dragonspine Bow of the Mage"), 501));
	World.Inventory.Add(Caster(0x80000502, TEXT("Training Wand"), 502));
	FACEWorldObject Selected;
	PersonalUIItemList::SetSelectionForTests([&Selected](FACEWorldObject& Out) { Out = Selected; return Selected.Guid != 0; });
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(24.f, Step);
		SB::SetWorldForTests(World);
		SB::SetCharacterForTests(Server, Player + 23);
		for (int32 P = 0; P < Places; ++P)
		{
			SB::Clear(P, TEXT("picture"));
		}
		const int32 Place = PlaceOf(2, 5);
		auto Window = [&](const TCHAR* Name, TFunction<void(SPersonalUIShortcutMacroWindow&)> Setup)
		{
			SB::OpenMacroWindow(Place, TEXT("picture"));
			const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
			if (!TestTrue(At + TEXT(": the window ") + Name, W.IsValid()))
			{
				return;
			}
			Setup(*W);
			const FIntPoint Screen(Css(700.f, Step), Css(750.f, Step));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(M), PersonalUIScale::Units(M), 0.f, 0.f)[SNew(SPersonalUIScaler)[W.ToSharedRef()]];
			Render(Scene, Screen);
			const FPicture Picture = Render(Scene, Screen);
			const FIntRect R = RectOf(W);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, FIntRect(R.Min - FIntPoint(M, M), R.Max + FIntPoint(M, M))));
			TestEqual(At + TEXT(": ") + Name + TEXT(": one height"), R.Height(), Css(PersonalUIShortcutMacro::BodyHeightCss, Step) + 2 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step));
			if (Step == 100)
			{
				AddInfo(FString::Printf(TEXT("%s at 100%%: the window %d x %d px"), Name, R.Width(), R.Height()));
			}
			SB::CloseMacroWindow(TEXT("picture"));
		};
		Window(TEXT("AutoBTabs_Macro"), [](SPersonalUIShortcutMacroWindow& W) {});
		Window(TEXT("AutoBTabs_Function_None"), [](SPersonalUIShortcutMacroWindow& W) { W.ShowTab(ETab::Function, TEXT("picture")); });
		Window(TEXT("AutoBTabs_Function_AutoBuff"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::BuffSequence);
			if (const TSharedPtr<SPersonalUIItemList> L = W.GetCastingList())
			{
				Selected = World.Inventory[World.Inventory.Num() - 2];
				L->AddSelected();
				Selected = World.Inventory.Last();
				L->AddSelected();
				Selected = FACEWorldObject();
				L->Select(0);
			}
		});
		Window(TEXT("AutoBTabs_Function_Attack"), [](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::MissileMedium);
		});
	}
	return true;
}

// Automation build B thumb keys (gvbz, 2026-12-06): a mouse button that is not the left, right or middle one is never taken by an own
// window or piece. With the Shortcut Menu's page keys on the thumb buttons, a thumb press over the Shortcut Menu, a Backpack slot, a list
// row, a window's head and a text field reaches the bindings (the page changes); left, right, middle and the wheel over the same pieces
// stay with Slate as before. The scene has no game viewport: the test's delivery stands for the game's input (a player controller).
// Page lock (2026-12-06): while the macro window is open the page stays; the pieces outside it are checked again with it closed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsThumbButtonsTest, "ACE.Personal.UI.ShortcutBars.ThumbButtons",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsThumbButtonsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::ETab;
	namespace KB = PersonalUIKeybinds;
	namespace TB = PersonalUIThumbButtons;
	// The rule alone.
	TestTrue(TEXT("thumb 1 is a thumb button"), TB::IsThumb(EKeys::ThumbMouseButton));
	TestTrue(TEXT("thumb 2 is a thumb button"), TB::IsThumb(EKeys::ThumbMouseButton2));
	for (const FKey Other : {EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::MiddleMouseButton, EKeys::MouseScrollUp, EKeys::MouseScrollDown, EKeys::MouseWheelAxis, EKeys::PageUp})
	{
		TestFalse(FString::Printf(TEXT("%s is not"), *Other.ToString()), TB::IsThumb(Other));
		TestEqual(FString::Printf(TEXT("%s stays with Slate over an own piece"), *Other.ToString()), int32(TB::RouteOf(Other, false, true)), int32(TB::ERoute::Slate));
	}
	TestEqual(TEXT("thumb over an own piece: to the game as over the world"), int32(TB::RouteOf(EKeys::ThumbMouseButton, false, true)), int32(TB::ERoute::Viewport));
	TestEqual(TEXT("thumb while an own piece holds the mouse: straight to the game"), int32(TB::RouteOf(EKeys::ThumbMouseButton, true, true)), int32(TB::ERoute::Game));
	TestEqual(TEXT("thumb over the world: Slate as before"), int32(TB::RouteOf(EKeys::ThumbMouseButton, false, false)), int32(TB::ERoute::Slate));
	TestEqual(TEXT("thumb while the world holds the mouse: Slate as before"), int32(TB::RouteOf(EKeys::ThumbMouseButton2, true, false)), int32(TB::ERoute::Slate));
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the scene's part skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsThumbButtons"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	const FString BackpackFile = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIShortcutBarsThumbButtons.backpack.json");
	IFileManager::Get().Delete(*BackpackFile, false, true, true);
	PersonalUIBackpack::SetSavePathForTests(BackpackFile);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
	constexpr int32 WandGuid = 0x80000701, OrbGuid = 0x80000702;
	SB::FWorld World = MagicWorld();
	World.Inventory.Add(Caster(WandGuid, TEXT("Wand"), 2472));
	World.Inventory.Add(Caster(OrbGuid, TEXT("Orb"), 2366));
	SB::SetWorldForTests(World);
	FPersonalUIBackpackSnapshot Snapshot;
	Snapshot.bValid = true;
	Snapshot.Server = TEXT("test");
	Snapshot.Character = TEXT("thumbbuttons");
	Snapshot.PlayerGuid = Player;
	Snapshot.Worn.SetNum(PersonalUIBackpack::Places().Num());
	{
		FPersonalUIBackpackPack& Main = Snapshot.Packs.AddDefaulted_GetRef();
		Main.Guid = Player;
		Main.bMain = true;
		Main.Name = TEXT("Backpack");
		Main.Slots = 102;
		for (const TPair<int32, int32>& Each : {TPair<int32, int32>(WandGuid, 0x06001578), TPair<int32, int32>(OrbGuid, 0x060011F4)})
		{
			FPersonalUIBackpackItem& I = Main.Items.AddDefaulted_GetRef();
			I.Guid = Each.Key;
			I.IconId = Each.Value;
			I.Count = 1;
		}
	}
	static const FSlateColorBrush Flat(FLinearColor(0.5f, 0.3f, 0.2f));
	FPersonalUIBackpackArt Art;
	Art.Item = [](const FPersonalUIBackpackItem& I) { FPersonalUIBackpackIcons Out; Out.Icon = I.IconId ? &Flat : nullptr; return Out; };
	PersonalUIBackpack::SetArtForTests(&Art);
	PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
	PersonalUIItemList::SetSelectionForTests([&World](FACEWorldObject& Out)
	{
		const PersonalUIBackpack::FSelection& Sel = PersonalUIBackpack::Selection();
		const FACEWorldObject* Found = Sel.Num() == 1 ? World.Inventory.FindByPredicate([&Sel](const FACEWorldObject& O) { return O.Guid == Sel.Get()[0]; }) : nullptr;
		if (Found)
		{
			Out = *Found;
		}
		return Found != nullptr;
	});
	// The page keys on the thumb buttons, as gvbz has them: Next Page on thumb 2, Previous Page on thumb 1.
	KB::FKeySet Keys = KB::DefaultSet();
	Keys.Bindings.FindOrAdd(SB::PageCommand(true)).SetNum(ACEInputBindings::BindingSlots);
	Keys.Bindings.FindOrAdd(SB::PageCommand(false)).SetNum(ACEInputBindings::BindingSlots);
	Keys.Bindings[SB::PageCommand(true)][0] = {FInputChord(EKeys::ThumbMouseButton2), {}};
	Keys.Bindings[SB::PageCommand(false)][0] = {FInputChord(EKeys::ThumbMouseButton), {}};
	TestTrue(TEXT("the page keys on the thumb buttons"), PersonalNewInterfaceKeys::ApplyActive(Keys));
	// The game's input: a player controller of its own world.
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* GameWorld = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	APlayerController* PC = GameWorld->SpawnActor<APlayerController>();
	PC->PlayerInput = NewObject<UPlayerInput>(PC);
	auto GameKey = [PC](FKey K, EInputEvent E)
	{
		const FInputKeyEventArgs Event = FInputKeyEventArgs::CreateSimulated(K, E, E == IE_Released ? 0.f : 1.f);
		PC->InputKey(Event);
		PC->PlayerInput->InputKey(Event);
		PC->PlayerInput->ProcessInputStack({}, 1.f / 90.f, false);
	};
	TArray<FString> Delivered;
	TB::FEnv Env;
	bool bForceCaptor = false;
	TOptional<bool> ForceOwn;
	TFunction<bool(FIntPoint)> OwnAt;
	Env.Where = [&OwnAt, &bForceCaptor, &ForceOwn](const FPointerEvent& Event, bool& bCaptor, bool& bOwn)
	{
		bCaptor = bForceCaptor;
		bOwn = ForceOwn.IsSet() ? ForceOwn.GetValue() : OwnAt(FIntPoint(FMath::FloorToInt(Event.GetScreenSpacePosition().X), FMath::FloorToInt(Event.GetScreenSpacePosition().Y)));
	};
	Env.Deliver = [&Delivered, &GameKey](TB::ERoute Route, const FPointerEvent& Event, EInputEvent Kind)
	{
		Delivered.Add(FString::Printf(TEXT("%s %s %d"), Route == TB::ERoute::Game ? TEXT("game") : TEXT("viewport"), *Event.GetEffectingButton().ToString(), int32(Kind)));
		GameKey(Event.GetEffectingButton(), Route == TB::ERoute::Game && Kind == IE_DoubleClick ? IE_Pressed : Kind);
	};
	TB::SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		TB::SetEnvForTests(nullptr);
		GameWorld->DestroyWorld(false);
		PersonalNewInterfaceKeys::ApplyActive(KB::DefaultSet());
		SB::SetKeyboardFocusForTests(nullptr);
		SB::CloseMacroWindow(TEXT("test"));
		PersonalUIItemList::SetSelectionForTests(nullptr);
		PersonalUIBackpack::ClearSelection(TEXT("test"));
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIBackpack::SetArtForTests(nullptr);
		PersonalUIBackpack::SetSavePathForTests(FString());
		SB::SetWorldForTests({});
	};
	// The desk: the main menu window on Backpack at the left, the macro window beside it, the Shortcut Menu at the bottom right.
	const FIntPoint Screen(2600, 1200);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Desk.SetScreen(Screen, 100);
	// Unlocked, a window's head is its move band.
	const bool bWasLocked = Desk.Options.bUiLocked;
	Desk.Options.bUiLocked = false;
	ON_SCOPE_EXIT { PersonalUIWindows::Desk().Options.bUiLocked = bWasLocked; };
	SB::SetRows(1);
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(1700, 1080));
	PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
	const FString MenuId = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	Desk.MoveTo(MenuId, FIntPoint(20, 20));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	OwnAt = [&Scene](FIntPoint P)
	{
		Scene.Paint();
		TArray<FWidgetAndPointer> Path = Scene.Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
		return TB::IsOwnPath(FWidgetPath(Path));
	};
	const TArray<TSharedRef<SPersonalUIBackpackPage>> OpenPages = PersonalUIBackpack::Pages();
	const TSharedPtr<SPersonalUIBackpackPage> Page = OpenPages.Num() ? OpenPages.Last() : TSharedPtr<SPersonalUIBackpackPage>();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	const TSharedPtr<SPersonalUIMenuWindow> MenuWindow = PersonalUIMenu::FindWidget(MenuId);
	if (!TestTrue(TEXT("the page, the Shortcut Menu, the main menu window"), Page && Bar && MenuWindow && Page->FindItemSlot(WandGuid) && SB::IsMenuShown()))
	{
		return false;
	}
	// Page lock: the page is set before the macro window opens (it cannot change while it is open).
	SB::SetPage(2, TEXT("test"));
	SB::OpenMacroWindow(PlaceOf(0, 5), TEXT("test"));
	const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	if (!TestTrue(TEXT("the macro window"), W.IsValid()))
	{
		return false;
	}
	Desk.MoveTo(SB::MacroWindowId, FIntPoint(950, 60));
	W->ChooseFunction(EFunction::BuffSequence);
	W->ShowTab(ETab::Function, TEXT("test"));
	Scene.Paint();
	const TSharedPtr<SPersonalUIItemList> L = W->GetCastingList();
	if (!TestTrue(TEXT("Casting Items"), L.IsValid()))
	{
		return false;
	}
	// Two rows in the list: the wand, then the orb.
	for (const int32 Guid : {WandGuid, OrbGuid})
	{
		Scene.Click(Middle(RectOf(Page->FindItemSlot(Guid))));
		Scene.Paint();
		Scene.Click(Middle(RectOf(L->GetButton(PersonalUIItemList::AddButton))));
		Scene.Paint();
	}
	if (!TestTrue(TEXT("two list rows"), L->GetItems().Num() == 2 && L->GetRows().Num() >= 2 && L->GetRows()[0].IsValid()))
	{
		return false;
	}
	// The spots, the text field last (on the Macro tab).
	struct FSpot
	{
		FString Name;
		FIntPoint At;
		/** Page lock: a piece of the macro window (checked only while it is open). */
		bool bInWindow = false;
	};
	TArray<FSpot> Spots;
	Spots.Add({TEXT("a Shortcut Menu slot"), Middle(RectOf(Bar->GetSlot(PlaceOf(0, 0))))});
	Spots.Add({TEXT("a Shortcut Menu arrow"), Middle(RectOf(Bar->GetArrow(0)))});
	Spots.Add({TEXT("a Backpack slot"), Middle(RectOf(Page->FindItemSlot(OrbGuid)))});
	Spots.Add({TEXT("a list row"), Middle(RectOf(L->GetRows()[0])), true});
	{
		const FIntRect Rect = Desk.Rect(SB::MacroWindowId);
		const FIntPoint Head(FMath::RoundToInt(float(RectOf(W->GetTabRow()->GetTabs()[1]).Max.X + RectOf(W->GetCloseButton()).Min.X) / 2.f), Rect.Min.Y + 18);
		TestEqual(TEXT("the macro window's head"), int32(Desk.ZoneAt(SB::MacroWindowId, Head - Rect.Min)), int32(EPersonalUIZone::Move));
		Spots.Add({TEXT("the macro window's head"), Head, true});
	}
	{
		const FIntRect Now = Desk.Rect(MenuId);
		FIntPoint Head(INDEX_NONE, INDEX_NONE);
		for (int32 X = Now.Max.X - 80; X > Now.Min.X + 40 && Head.X == INDEX_NONE; X -= 4)
		{
			const FIntPoint P(X, Now.Min.Y + 12);
			Head = Desk.ZoneAt(MenuId, P - Now.Min) == EPersonalUIZone::Move ? P : Head;
		}
		if (TestTrue(TEXT("the main menu window's head"), Head.X != INDEX_NONE))
		{
			Spots.Add({TEXT("the main menu window's head"), Head});
		}
	}
	const int32 FieldSpot = Spots.Num();
	Spots.Add({TEXT("a text field (Macro Name)"), FIntPoint::ZeroValue, true});
	auto Event = [](FIntPoint P, FKey Button, bool bDown)
	{
		const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
		TSet<FKey> Pressed;
		if (bDown)
		{
			Pressed.Add(Button);
		}
		return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
	};
	FSlateApplication& App = FSlateApplication::Get();
	// A thumb button's press and release through the preprocessor's handling; then the bars' poll (the game's tick).
	auto Thumb = [&](FIntPoint P, FKey Button, EInputEvent Kind = IE_Pressed)
	{
		const bool bTaken = TB::Handle(App, nullptr, Event(P, Button, true), Kind);
		SB::Poll(PC);
		const bool bTakenUp = TB::Handle(App, nullptr, Event(P, Button, false), IE_Released);
		SB::Poll(PC);
		return bTaken && bTakenUp;
	};
	// Page lock (gvbz, 2026-12-06): while the macro window is open the thumb still goes to the game, and the page stays; closed, the same
	// presses turn it (checked again below over the pieces outside the window).
	auto CheckSpot = [&](int32 S)
	{
		if (S == FieldSpot)
		{
			W->ShowTab(ETab::Macro, TEXT("test"));
			Scene.Paint();
			Spots[S].At = Middle(RectOf(W->GetNameInput()->GetEditable()));
		}
		const bool bLocked = SB::IsMacroWindowOpen();
		const FString Name = Spots[S].Name + (bLocked ? TEXT(" (macro window open)") : TEXT(" (macro window closed)"));
		const FIntPoint At = Spots[S].At;
		// What takes the press in Slate's own route (the widgets are not changed by the fix): the cause, for the report.
		const TSharedPtr<SWidget> Taker = Scene.Press(At, EKeys::ThumbMouseButton);
		Scene.Release(At, EKeys::ThumbMouseButton);
		AddInfo(FString::Printf(TEXT("%s: in Slate's route a thumb press is taken by %s"), *Name, Taker ? *Taker->GetTypeAsString() : TEXT("nothing (it would reach the game)")));
		TestTrue(Name + TEXT(": own"), OwnAt(At));
		// Thumb 2 (Next Page), thumb 1 (Previous Page), and a double click of thumb 2.
		SB::SetPage(2, TEXT("test"));
		const int32 Next = bLocked ? 2 : 3;
		Delivered.Reset();
		TestTrue(Name + TEXT(": thumb 2 goes to the game"), Thumb(At, EKeys::ThumbMouseButton2));
		TestEqual(Name + (bLocked ? TEXT(": Next Page, the page stays") : TEXT(": Next Page")), SB::Book().Page, Next);
		TestTrue(Name + TEXT(": thumb 1 goes to the game"), Thumb(At, EKeys::ThumbMouseButton));
		TestEqual(Name + TEXT(": Previous Page"), SB::Book().Page, 2);
		TestTrue(Name + TEXT(": a double click of thumb 2 goes to the game"), Thumb(At, EKeys::ThumbMouseButton2, IE_DoubleClick));
		TestEqual(Name + (bLocked ? TEXT(": the double click, the page stays") : TEXT(": the double click turns the page as over the world")), SB::Book().Page, Next);
		TestTrue(Name + TEXT(": along the viewport's path"), Delivered.Num() == 6 && Delivered[0].StartsWith(TEXT("viewport ")));
		// Left, right and middle stay with Slate: nothing goes to the game, the page stays.
		Delivered.Reset();
		for (const FKey Button : {EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::MiddleMouseButton})
		{
			TestFalse(Name + TEXT(": ") + Button.ToString() + TEXT(" stays with Slate"), TB::Handle(App, nullptr, Event(At, Button, true), IE_Pressed)
				|| TB::Handle(App, nullptr, Event(At, Button, true), IE_DoubleClick) || TB::Handle(App, nullptr, Event(At, Button, false), IE_Released));
		}
		TestTrue(Name + TEXT(": nothing delivered for left, right, middle"), Delivered.IsEmpty());
		TestEqual(Name + TEXT(": the page stays"), SB::Book().Page, Next);
	};
	for (int32 S = 0; S < Spots.Num(); ++S)
	{
		CheckSpot(S);
	}
	// The text field holding the keyboard: the thumb acts as over the world in that state (the bars' keys wait while a field has it).
	{
		const TSharedPtr<SWidget> Field = W->GetNameInput()->GetEditable();
		SB::SetKeyboardFocusForTests([Field] { return Field; });
		SB::SetPage(2, TEXT("test"));
		const FIntPoint At = Spots[FieldSpot].At;
		TestTrue(TEXT("field with the keyboard: the thumb over it goes to the game"), Thumb(At, EKeys::ThumbMouseButton2));
		const int32 OverField = SB::Book().Page;
		SB::SetPage(2, TEXT("test"));
		ForceOwn = false;
		TestFalse(TEXT("field with the keyboard: over the world Slate routes it (the game takes it)"), Thumb(FIntPoint(1300, 1000), EKeys::ThumbMouseButton2));
		ForceOwn.Reset();
		GameKey(EKeys::ThumbMouseButton2, IE_Pressed);
		SB::Poll(PC);
		GameKey(EKeys::ThumbMouseButton2, IE_Released);
		TestEqual(TEXT("field with the keyboard: the same result over the field as over the world"), OverField, SB::Book().Page);
		SB::SetKeyboardFocusForTests(nullptr);
	}
	// Page lock: the macro window closed, the thumb turns the page again over the pieces outside it.
	SB::CloseMacroWindow(TEXT("test"));
	Scene.Paint();
	for (int32 S = 0; S < Spots.Num(); ++S)
	{
		if (!Spots[S].bInWindow)
		{
			CheckSpot(S);
		}
	}
	// An own piece holding the mouse (a held press, a drag): straight to the game, the piece keeps the mouse.
	{
		SB::SetPage(2, TEXT("test"));
		bForceCaptor = true;
		ForceOwn = true;
		Delivered.Reset();
		TestTrue(TEXT("an own captor: the thumb goes to the game"), Thumb(Spots[0].At, EKeys::ThumbMouseButton2));
		TestTrue(TEXT("an own captor: straight to the game"), Delivered.Num() == 2 && Delivered[0].StartsWith(TEXT("game ")));
		TestEqual(TEXT("an own captor: Next Page"), SB::Book().Page, 3);
		ForceOwn = false;
		Delivered.Reset();
		TestFalse(TEXT("the world holds the mouse: Slate as before"), Thumb(Spots[0].At, EKeys::ThumbMouseButton2));
		TestTrue(TEXT("the world holds the mouse: nothing delivered by the preprocessor"), Delivered.IsEmpty());
		bForceCaptor = false;
		ForceOwn.Reset();
	}
	// While keys are being bound (retail's keymap window, the Keybinds page): Slate as before, so a key capture sees the button.
	{
		ACEInputBindings::BeginEdit();
		Delivered.Reset();
		const bool bTaken = TB::Handle(App, nullptr, Event(Spots[0].At, EKeys::ThumbMouseButton2, true), IE_Pressed)
			|| TB::Handle(App, nullptr, Event(Spots[0].At, EKeys::ThumbMouseButton2, false), IE_Released);
		ACEInputBindings::Cancel();
		TestFalse(TEXT("keys being bound: the thumb stays with Slate"), bTaken);
		TestTrue(TEXT("keys being bound: nothing delivered"), Delivered.IsEmpty());
	}
	// Over the world (no own piece under the pointer): Slate as before.
	TestFalse(TEXT("an empty spot of the screen is not own"), OwnAt(FIntPoint(1300, 1000)));
	Delivered.Reset();
	TestFalse(TEXT("over the world: Slate as before"), Thumb(FIntPoint(1300, 1000), EKeys::ThumbMouseButton2));
	TestTrue(TEXT("over the world: nothing delivered by the preprocessor"), Delivered.IsEmpty());
	return true;
}

// Automation build B thumb keys fix (gvbz, 2026-12-07): the delivery's guards. The key goes straight to the game viewport client, with no
// Slate routing (the crash: a path built to the viewport widget has no pointer positions). With no viewport client, no viewport or no
// player controller nothing is sent: the button is left to Slate, one log line says so, nothing crashes. An empty path is never own.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsThumbButtonGuardsTest, "ACE.Personal.UI.ShortcutBars.ThumbButtonGuards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsThumbButtonGuardsTest::RunTest(const FString& Parameters)
{
	namespace TB = PersonalUIThumbButtons;
	TestFalse(TEXT("an empty path is not own"), TB::IsOwnPath(FWidgetPath()));
	const TB::FGameTarget None = TB::GameTargetOf(nullptr);
	TestTrue(TEXT("no viewport client: no target"), !None.Client && !None.Viewport && !None.Player);
	if (!FSlateApplication::IsInitialized() || !GEngine)
	{
		AddInfo(TEXT("No Slate application or engine: the delivery's part skipped."));
		return true;
	}
	FSlateApplication& App = FSlateApplication::Get();
	auto Event = [](FKey Button, bool bDown)
	{
		const FVector2D At(10.5, 10.5);
		TSet<FKey> Pressed;
		if (bDown)
		{
			Pressed.Add(Button);
		}
		return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
	};
	const TStrongObjectPtr<UGameViewportClient> Client(NewObject<UGameViewportClient>(GEngine));
	const TB::FGameTarget Bare = TB::GameTargetOf(Client.Get());
	TestTrue(TEXT("a viewport client with no viewport and no world: no viewport, no player controller"), Bare.Client == Client.Get() && !Bare.Viewport && !Bare.Player);
	const TUniquePtr<FDummyViewport> Viewport = FDummyViewport::Create(TSharedPtr<FViewportClient>());
	TB::FGameTarget NoPlayer = Bare;
	NoPlayer.Viewport = Viewport.Get();
	// Three targets with a piece missing, three kinds, two routes: 18 deliveries refused, then 3 through Handle.
	AddExpectedMessagePlain(TEXT("left to Slate: no "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 21);
	for (const TPair<const TCHAR*, TB::FGameTarget>& Target : {TPair<const TCHAR*, TB::FGameTarget>(TEXT("no viewport client"), None),
		TPair<const TCHAR*, TB::FGameTarget>(TEXT("no viewport"), Bare), TPair<const TCHAR*, TB::FGameTarget>(TEXT("no player controller"), NoPlayer)})
	{
		for (const TB::ERoute Route : {TB::ERoute::Viewport, TB::ERoute::Game})
		{
			for (const EInputEvent Kind : {IE_Pressed, IE_DoubleClick, IE_Released})
			{
				TestFalse(FString::Printf(TEXT("%s, route %d, event %d: nothing sent"), Target.Key, int32(Route), int32(Kind)),
					TB::Deliver(App, Target.Value, Route, Event(EKeys::ThumbMouseButton2, Kind != IE_Released), Kind));
			}
		}
	}
	// Through the preprocessor's handling with the real delivery: over an own piece, nothing can be delivered, the button stays with Slate.
	TB::FEnv Env;
	Env.Where = [](const FPointerEvent&, bool& bCaptor, bool& bOwn) { bCaptor = false; bOwn = true; };
	TB::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { TB::SetEnvForTests(nullptr); };
	TestFalse(TEXT("no viewport client: the press stays with Slate"), TB::Handle(App, nullptr, Event(EKeys::ThumbMouseButton, true), IE_Pressed));
	TestFalse(TEXT("no viewport: the double click stays with Slate"), TB::Handle(App, Client.Get(), Event(EKeys::ThumbMouseButton, true), IE_DoubleClick));
	TestFalse(TEXT("no viewport: the release stays with Slate"), TB::Handle(App, Client.Get(), Event(EKeys::ThumbMouseButton, false), IE_Released));
	// An empty path where the event would go is not own: Slate as before, nothing delivered.
	bool bDelivered = false;
	Env.Where = [](const FPointerEvent&, bool& bCaptor, bool& bOwn) { bCaptor = false; bOwn = TB::IsOwnPath(FWidgetPath()); };
	Env.Deliver = [&bDelivered](TB::ERoute, const FPointerEvent&, EInputEvent) { bDelivered = true; };
	TestFalse(TEXT("an empty path: Slate as before"), TB::Handle(App, Client.Get(), Event(EKeys::ThumbMouseButton2, true), IE_Pressed));
	TestFalse(TEXT("an empty path: nothing delivered"), bDelivered);
	return true;
}

// Automation build B page lock (gvbz, 2026-12-06): while the macro window is open the Shortcut Menu's page cannot change, by any way: the
// page keys, a click on either arrow (which cannot act), the console verb, the bars' own calls. Each way turns the page again after Save,
// Cancel, Close and Escape. Save writes to the page and place the window was opened for, even when the page shown is another one (forced
// here by loading the character's file again with another page): a macro, a function, the element changers.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsPageLockTest, "ACE.Personal.UI.ShortcutBars.PageLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsPageLockTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsPageLock"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	SB::SetWorldForTests(MagicWorld());
	ON_SCOPE_EXIT
	{
		SB::CloseMacroWindow(TEXT("test"));
		SB::SetAskForTests(nullptr);
		PersonalUIMenu::CloseAll(TEXT("test"));
		SB::SetWorldForTests({});
	};
	// The desk: the Shortcut Menu (one row: the arrows left and right of the page number) at the right, the macro window at the left.
	const FIntPoint Screen(1600, 900);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	Desk.SetScreen(Screen, 100);
	SB::SetRows(1);
	SB::SetMenuShown(true, TEXT("test"));
	SB::SyncWindowsForTests();
	Desk.MoveTo(SB::MainId, FIntPoint(820, 780));
	PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	auto Arrow = [](int32 I) { const TSharedPtr<SPersonalUIShortcutBar> B = BarOf(SB::MainId); return B ? B->GetArrow(I) : TSharedPtr<SPersonalUIShortcutArrow>(); };
	if (!TestTrue(TEXT("the Shortcut Menu with its two arrows"), Arrow(0) && Arrow(1)))
	{
		return false;
	}
	constexpr int32 Eight = 7;
	auto Console = [](const TCHAR* Line) { IConsoleManager::Get().ProcessUserConsoleInput(Line, *GLog, nullptr); };
	auto ClickArrow = [&Scene, &Arrow](int32 I)
	{
		Scene.Paint();
		if (const TSharedPtr<SPersonalUIShortcutArrow> A = Arrow(I))
		{
			Scene.Click(Middle(RectOf(A)));
		}
	};
	struct FWay
	{
		const TCHAR* Name;
		TFunction<void()> Do;
	};
	const TArray<FWay> Ways = {
		{TEXT("the Next Page key"), [] { SB::PressCommandForTests(SB::PageCommand(true)); }},
		{TEXT("the Previous Page key"), [] { SB::PressCommandForTests(SB::PageCommand(false)); }},
		{TEXT("a click on the left arrow"), [&ClickArrow] { ClickArrow(0); }},
		{TEXT("a click on the right arrow"), [&ClickArrow] { ClickArrow(1); }},
		{TEXT("personal.UI.Shortcuts page next"), [&Console] { Console(TEXT("personal.UI.Shortcuts page next")); }},
		{TEXT("personal.UI.Shortcuts page previous"), [&Console] { Console(TEXT("personal.UI.Shortcuts page previous")); }},
		{TEXT("personal.UI.Shortcuts page 3"), [&Console] { Console(TEXT("personal.UI.Shortcuts page 3")); }},
		{TEXT("TurnPage"), [] { SB::TurnPage(1, TEXT("test")); }},
		{TEXT("SetPage"), [] { SB::SetPage(1, TEXT("test")); }},
	};
	auto CheckLocked = [&](const FString& When)
	{
		TestTrue(When + TEXT(": locked"), SB::IsPageLocked() && SB::MacroWindowPage() == Eight);
		TestTrue(When + TEXT(": the arrows cannot act"), !Arrow(0)->CanAct() && !Arrow(1)->CanAct());
		for (const FWay& Way : Ways)
		{
			Way.Do();
			TestEqual(When + TEXT(": ") + Way.Name + TEXT(": the page stays 8"), SB::Book().Page, Eight);
		}
		TestTrue(When + TEXT(": still open"), SB::IsMacroWindowOpen());
	};
	auto CheckFree = [&](const FString& When)
	{
		TestTrue(When + TEXT(": not locked"), !SB::IsPageLocked() && SB::MacroWindowPage() == INDEX_NONE);
		TestTrue(When + TEXT(": the arrows can act"), Arrow(0)->CanAct() && Arrow(1)->CanAct());
		for (const FWay& Way : Ways)
		{
			SB::SetPage(Eight, TEXT("test"));
			Way.Do();
			TestNotEqual(When + TEXT(": ") + Way.Name + TEXT(": the page turns"), SB::Book().Page, Eight);
		}
		SB::SetPage(Eight, TEXT("test"));
	};
	auto Open = [&](int32 Place) -> TSharedPtr<SPersonalUIShortcutMacroWindow>
	{
		SB::OpenMacroWindow(Place, TEXT("test"));
		Desk.MoveTo(SB::MacroWindowId, FIntPoint(20, 20));
		Scene.Paint();
		return StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	};
	const int32 Place = PlaceOf(0, 4);
	SB::SetPage(Eight, TEXT("test"));
	CheckFree(TEXT("closed at the start"));
	// Save.
	TSharedPtr<SPersonalUIShortcutMacroWindow> W = Open(Place);
	if (!TestTrue(TEXT("the macro window on page 8"), W.IsValid() && W->GetSlotPage() == Eight && SB::MacroWindowPage() == Eight))
	{
		return false;
	}
	CheckLocked(TEXT("open"));
	W->GetNameInput()->SetText(FText::FromString(TEXT("Lock")));
	W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom")));
	W->GetButton(TEXT("Save"))->Click();
	TestTrue(TEXT("Save: closed, the macro on page 8 at its place"), !SB::IsMacroWindowOpen() && SB::Book().At(Eight, Place).Kind == EKind::Macro
		&& SB::Book().At(Eight, Place).Name == TEXT("Lock"));
	CheckFree(TEXT("after Save"));
	// Cancel.
	W = Open(Place);
	CheckLocked(TEXT("open again (Cancel)"));
	W->GetButton(TEXT("Cancel"))->Click();
	TestFalse(TEXT("Cancel: closed"), SB::IsMacroWindowOpen());
	CheckFree(TEXT("after Cancel"));
	// Close.
	W = Open(Place);
	CheckLocked(TEXT("open again (Close)"));
	W->GetCloseButton()->Click();
	TestFalse(TEXT("Close: closed"), SB::IsMacroWindowOpen());
	CheckFree(TEXT("after Close"));
	// Escape.
	W = Open(Place);
	CheckLocked(TEXT("open again (Escape)"));
	TestTrue(TEXT("Escape: taken, closed"), FPersonalNewInterface::HandleEscape(false) && !SB::IsMacroWindowOpen());
	CheckFree(TEXT("after Escape"));
	TestTrue(TEXT("Cancel, Close and Escape saved nothing"), SB::Book().At(Eight, Place).Name == TEXT("Lock"));
	SB::Clear(Place, TEXT("test"));
	// Save writes to the window's page and place when the page shown is another one: the character's file loaded again with page 3.
	constexpr int32 Three = 2;
	auto ForcePage = [&](int32 Page)
	{
		FBook Copy = SB::Book();
		Copy.Page = Page;
		TestTrue(TEXT("the file written with another page"), PersonalUIShortcuts::SaveFile(Copy, SB::FilePath()));
		SB::SetCharacterForTests(Server, Player);
		TestEqual(TEXT("the page forced"), SB::Book().Page, Page);
	};
	W = Open(Place);
	W->GetNameInput()->SetText(FText::FromString(TEXT("Forced")));
	W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom")));
	ForcePage(Three);
	TestTrue(TEXT("forced: the window still open for page 8"), SB::IsMacroWindowOpen() && SB::MacroWindowPage() == Eight);
	W->GetButton(TEXT("Save"))->Click();
	TestTrue(TEXT("forced, a macro: on page 8 at the window's place"), SB::Book().At(Eight, Place).Name == TEXT("Forced"));
	TestTrue(TEXT("forced, a macro: nothing on page 3"), SB::Book().At(Three, Place).IsEmpty());
	SB::SetPage(Eight, TEXT("test"));
	const int32 FunctionPlace = PlaceOf(0, 9);
	W = Open(FunctionPlace);
	W->ChooseFunction(EFunction::TargetSelf);
	ForcePage(Three);
	W->GetButton(TEXT("Save"))->Click();
	TestTrue(TEXT("forced, a function: Target Self on page 8 at the window's place, nothing on page 3"), SB::Book().At(Eight, FunctionPlace).Kind == EKind::Self
		&& SB::Book().At(Three, FunctionPlace).IsEmpty());
	SB::SetPage(Eight, TEXT("test"));
	SB::SetAskForTests([](const FPersonalUIConfirmForm&, TFunction<void(const FString&)> OnAnswer) { OnAnswer(TEXT("Yes")); return true; });
	W = Open(FunctionPlace);
	W->ChooseFunction(EFunction::ElementChanger);
	ForcePage(Three);
	W->GetButton(TEXT("Save"))->Click();
	TestTrue(TEXT("forced, Element Changer: the seven changers on page 8, nothing on page 3"), !SB::IsMacroWindowOpen() && SB::Book().At(Eight, PlaceOf(0, 0)).Kind == EKind::Changer
		&& SB::Book().At(Eight, PlaceOf(0, 6)).Kind == EKind::Changer && SB::Book().At(Three, PlaceOf(0, 0)).IsEmpty());
	return true;
}

// Automation build B page lock: the Shortcut Menu (one row, page 8) with the macro window open: both page arrows drawn not available (the
// rest look at half brightness). Every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsPageLockPicturesTest, "ACE.Personal.UI.ShortcutBars.PageLockPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsPageLockPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsPageLockPictures"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	ON_SCOPE_EXIT
	{
		SB::CloseMacroWindow(TEXT("picture"));
		SB::SetWorldForTests({});
	};
	SB::SetWorldForTests(MagicWorld());
	const FString Out = PictureDir() / TEXT("PageLock");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(24.f, Step);
		PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
		const FIntPoint Screen(Css(1500.f, Step), Css(900.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		SB::CloseMacroWindow(TEXT("picture"));
		PersonalUIWindows::CloseAll();
		Desk.SetSaved(SB::MainId, nullptr);
		Desk.SetSaved(SB::AuxId, nullptr);
		SB::SetRows(1);
		SB::SetPage(7, TEXT("picture"));
		for (int32 P = 0; P < Places; ++P)
		{
			SB::Clear(P, TEXT("picture"));
		}
		SB::Bind(PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("picture"));
		const TSharedRef<SWidget> Scene = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		SB::SetMenuScale(100, TEXT("picture"));
		SB::SyncWindowsForTests();
		PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
		Desk.MoveTo(SB::MainId, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
		PersonalUIWindows::SetPinned(SB::MainId, false);
		SB::OpenMacroWindow(PlaceOf(0, 5), TEXT("picture"));
		Desk.MoveTo(SB::MacroWindowId, FIntPoint(Css(820.f, Step), Css(20.f, Step)));
		const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
		if (!TestTrue(At + TEXT(": the Shortcut Menu and the macro window"), Bar.IsValid() && SB::IsMacroWindowOpen() && Bar->GetArrow(0) && Bar->GetArrow(1)))
		{
			continue;
		}
		Render(Scene, Screen);
		const FPicture Picture = Render(Scene, Screen);
		TestTrue(At + TEXT(": the arrows not available"), !Bar->GetArrow(0)->CanAct() && !Bar->GetArrow(1)->CanAct());
		FIntRect WindowRect = Desk.Rect(SB::MainId);
		WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
		TestFalse(At + TEXT(": the macro window clear of the Shortcut Menu"), Desk.Rect(SB::MacroWindowId).Intersect(WindowRect));
		SavePng(Out / FString::Printf(TEXT("%d/PageLock_Arrows.png"), Step), Crop(Picture, FIntRect(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M))));
		SB::CloseMacroWindow(TEXT("picture"));
	}
	return true;
}

// --- Automation build C: the recovery functions ------------------------------------------------------------------------------------------

namespace PersonalUIRecoveryTests
{
	using namespace PersonalUIShortcutBarsTests;
	namespace RC = PersonalUIRecovery;
	namespace BS = PersonalUIBuffSequence;

	// The items of the tests: kits, food and casters with the game's classes of the client run (the kits' and food's vital from an
	// appraisal, here from the boost source).
	constexpr int32 KitH = 0x80000701, KitS = 0x80000702, KitM = 0x80000703, KitH2 = 0x80000704;
	constexpr int32 FoodH = 0x80000711, FoodS = 0x80000712, FoodM = 0x80000713, FoodH2 = 0x80000714, Bread = 0x80000715;
	constexpr int32 Wand = 0x80000721, Orb = 0x80000722, Sword = 0x80000731, Shield = 0x80000732;

	/** The test spells: 401 Stamina to Health Self I, 402 VI, 407 the level VII name, 405 another spell of its category (not of the
	 *  family, as Stamina to Mana in the game's table), 409 Stamina to Health Other VI;
	 *  411 Mana to Health Self I, 421 Heal Self I, 431 Revitalize Self I, 441 Stamina to Mana Self I; the rest as the buffs' tests. */
	FString RecName(int32 Id)
	{
		switch (Id)
		{
		case 401: return TEXT("Stamina to Health Self I");
		case 402: return TEXT("Stamina to Health Self VI");
		case 407: return TEXT("Rushed Recovery");
		case 405: return TEXT("Endless Stamina");
		case 409: return TEXT("Stamina to Health Other VI");
		case 411: return TEXT("Mana to Health Self I");
		case 421: return TEXT("Heal Self I");
		case 431: return TEXT("Revitalize Self I");
		case 441: return TEXT("Stamina to Mana Self I");
		default: return FString::Printf(TEXT("Spell %d"), Id);
		}
	}

	BS::FSpell RecSpell(int32 Id)
	{
		if (Id < 401 || Id > 449)
		{
			return BuffTestSpell(Id);
		}
		BS::FSpell S;
		S.bFound = true;
		S.School = 2;
		S.Category = 40 + (Id - 400) / 10 + 1;
		S.Power = Id == 401 ? 50 : Id == 402 ? 250 : Id == 407 ? 300 : Id == 405 ? 350 : 100;
		S.Flags = Id == 409 ? 0x4 : 0xC;
		return S;
	}

	FACEWorldObject Kit(int32 Guid, const TCHAR* Name, int32 Class)
	{
		FACEWorldObject O = Item(Guid, Name, Class, 1, 0x80);
		O.ObjectDescriptionFlags = RC::HealerFlag;
		O.Structure = 40;
		return O;
	}

	/** A potion as the server makes the elixirs: the Misc item type (ace-test, 2026-12-07); food is the Food type. */
	FACEWorldObject Food(int32 Guid, const TCHAR* Name, int32 Class, int32 Stack = 10, int32 Type = ACEItemType::Misc)
	{
		return Item(Guid, Name, Class, Stack, Type);
	}

	FACEWorldObject Held(int32 Guid, const TCHAR* Name, int32 Class, int32 Type, int64 Valid)
	{
		FACEWorldObject O = Item(Guid, Name, Class, 1, Type);
		O.ValidLocations = Valid;
		return O;
	}

	TOptional<RC::FBoost> TestBoost(const FACEWorldObject& O)
	{
		// BoosterEnum: 2 health, 4 stamina, 6 mana; Bread's is not known (no appraisal reply).
		switch (O.WeenieClassId)
		{
		case 632: return RC::FBoost{2, 20};
		case 44714: return RC::FBoost{4, 200};
		case 44712: return RC::FBoost{6, 200};
		case 2458: return RC::FBoost{2, 65};
		case 2470: return RC::FBoost{4, 65};
		case 2461: return RC::FBoost{6, 65};
		default: return {};
		}
	}

	SB::FWorld RecoveryWorld()
	{
		SB::FWorld W = MagicWorld();
		W.ConfirmedMode = int32(ACECombatMode::NonCombat);
		W.KnownSpells = {101, 102, 401, 402, 405, 407, 409, 411, 421, 431, 441};
		W.Inventory = {Kit(KitH, TEXT("Peerless Healing Kit"), 632), Kit(KitS, TEXT("Greater Stamina Kit"), 44714), Kit(KitM, TEXT("Greater Mana Kit"), 44712),
			Kit(KitH2, TEXT("Peerless Healing Kit"), 632), Food(FoodH, TEXT("Health Elixir"), 2458), Food(FoodS, TEXT("Stamina Elixir"), 2470),
			Food(FoodM, TEXT("Mana Elixir"), 2461), Food(FoodH2, TEXT("Health Elixir"), 2458, 5), Food(Bread, TEXT("Bread"), 259, 10, ACEItemType::Food),
			Held(Wand, TEXT("Wand"), 2472, ACEItemType::Caster, ACEEquipMask::Held), Held(Orb, TEXT("Orb"), 2366, ACEItemType::Caster, ACEEquipMask::Held),
			Held(Sword, TEXT("Long Sword"), 351, ACEItemType::MeleeWeapon, ACEEquipMask::MeleeWeapon), Held(Shield, TEXT("Kite Shield"), 92, 0x2, ACEEquipMask::Shield)};
		return W;
	}

	const FACEWorldObject& ObjectIn(const SB::FWorld& W, int32 Guid)
	{
		return *W.Inventory.FindByPredicate([Guid](const FACEWorldObject& O) { return O.Guid == Guid; });
	}

	/** A recovery slot with the given items (their entries as the list makes them). */
	PersonalUIShortcuts::FSlot RecoverySlot(RC::EVital V, const SB::FWorld& W, const TArray<int32>& Items)
	{
		PersonalUIShortcuts::FSlot S = PersonalUIShortcuts::FSlot::MakeRecovery(V);
		for (const int32 G : Items)
		{
			S.RecoveryItems.Add(RC::EntryFor(ObjectIn(W, G), V));
		}
		return S;
	}

	RC::FFacts FullFacts()
	{
		RC::FFacts F;
		for (int32 I = 0; I < RC::NumVitals; ++I)
		{
			F.Current[I] = 1000;
			F.Max[I] = 1000;
		}
		return F;
	}
}

// The options of a recovery function: the first values, the lists, the three buttons, the file and its checks.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRecoveryOptionsTest, "ACE.Personal.UI.ShortcutBars.RecoveryOptions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRecoveryOptionsTest::RunTest(const FString& Parameters)
{
	namespace RC = PersonalUIRecovery;
	using RC::EMethod;
	using RC::EVital;
	auto Methods = [](const TArray<RC::FMethodState>& L)
	{
		FString Out;
		for (const RC::FMethodState& S : L)
		{
			Out += FString::Printf(TEXT("%s%s%s"), Out.IsEmpty() ? TEXT("") : TEXT(", "), RC::MethodKey(S.Method), S.bOn ? TEXT("") : TEXT(" off"));
		}
		return Out;
	};
	const RC::FOptions H = RC::Defaults(EVital::Health), St = RC::Defaults(EVital::Stamina), M = RC::Defaults(EVital::Mana);
	TestTrue(TEXT("first values: health 45, 45, 15; stamina 45, 45; mana 30, 45"), H.Combat == 45 && H.NonCombat == 45 && H.Emergency == 15 && St.Combat == 45 && St.NonCombat == 45
		&& St.Emergency == 0 && M.Combat == 30 && M.NonCombat == 45 && M.Emergency == 0);
	TestEqual(TEXT("health, Normal"), Methods(H.Normal), FString(TEXT("kit, stamina_to_health, mana_to_health, heal_self, food")));
	TestEqual(TEXT("health, Emergency: the kit last and off"), Methods(H.Urgent), FString(TEXT("stamina_to_health, mana_to_health, heal_self, food, kit off")));
	TestEqual(TEXT("stamina"), Methods(St.Normal), FString(TEXT("kit, revitalize_self, food")));
	TestEqual(TEXT("mana"), Methods(M.Normal), FString(TEXT("kit, stamina_to_mana, food")));
	TestTrue(TEXT("stamina and mana: one list"), St.Urgent.IsEmpty() && M.Urgent.IsEmpty() && !RC::HasEmergency(EVital::Stamina) && RC::HasEmergency(EVital::Health));
	TestEqual(TEXT("names by the vital"), FString(RC::MethodName(EMethod::Kit, EVital::Health)) + TEXT("/") + RC::MethodName(EMethod::Kit, EVital::Stamina) + TEXT("/")
		+ RC::MethodName(EMethod::Kit, EVital::Mana) + TEXT("/") + RC::MethodName(EMethod::Food, EVital::Mana), FString(TEXT("Healing Kit/Stamina Kit/Mana Kit/Food or Potion")));
	// The thresholds' ranges and steps.
	TestTrue(TEXT("5 to 95 in steps of 5; Emergency Below from 0"), RC::SnapThreshold(0, false) == 5 && RC::SnapThreshold(97, false) == 95 && RC::SnapThreshold(43, false) == 45
		&& RC::SnapThreshold(0, true) == 0 && RC::SnapThreshold(2, true) == 0 && RC::SnapThreshold(99, true) == 95);
	// The three buttons.
	TArray<RC::FMethodState> L = H.Normal;
	TestTrue(TEXT("the top row cannot move up, the last cannot move down"), !RC::CanMoveUp(L, 0) && RC::CanMoveDown(L, 0) && RC::CanMoveUp(L, 4) && !RC::CanMoveDown(L, 4)
		&& !RC::CanMoveUp(L, INDEX_NONE) && !RC::CanMoveDown(L, INDEX_NONE));
	TestTrue(TEXT("Move Down, Move Up, Turn On or Off"), RC::MoveDown(L, 0) && RC::MoveUp(L, 3) && RC::Toggle(L, 2) && !RC::Toggle(L, 7));
	TestEqual(TEXT("the order after them"), Methods(L), FString(TEXT("stamina_to_health, kit, heal_self off, mana_to_health, food")));
	// The file: written and read; a damaged one put right.
	RC::FOptions O = H;
	O.Combat = 60;
	O.Emergency = 0;
	O.Normal = L;
	RC::Toggle(O.Urgent, 4);
	const RC::FOptions Back = RC::FromJson(RC::ToJson(O, EVital::Health), EVital::Health);
	TestTrue(TEXT("written and read: the same"), Back == O);
	TestFalse(TEXT("the two lists are not the same"), Back.Normal == Back.Urgent);
	TSharedRef<FJsonObject> Bad = RC::ToJson(O, EVital::Health);
	Bad->SetNumberField(TEXT("combat"), 63);
	Bad->SetNumberField(TEXT("non_combat"), 2);
	TArray<TSharedPtr<FJsonValue>> Short;
	for (const TCHAR* K : {TEXT("food"), TEXT("food"), TEXT("revitalize_self"), TEXT("nothing")})
	{
		TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("method"), K);
		E->SetBoolField(TEXT("on"), false);
		Short.Add(MakeShared<FJsonValueObject>(E));
	}
	Bad->SetArrayField(TEXT("normal"), Short);
	TArray<FString> Problems;
	const RC::FOptions Fixed = RC::FromJson(Bad, EVital::Health, &Problems);
	TestTrue(TEXT("snapped: 65 and 5"), Fixed.Combat == 65 && Fixed.NonCombat == 5);
	TestEqual(TEXT("each method once, the missing ones added on"), Methods(Fixed.Normal), FString(TEXT("food off, kit, stamina_to_health, mana_to_health, heal_self")));
	TestTrue(TEXT("the changes are told"), Problems.Num() >= 5);
	const RC::FOptions Stam = RC::FromJson(RC::ToJson(O, EVital::Health), EVital::Stamina);
	TestTrue(TEXT("a health list read for stamina: its own methods, no second list, no Emergency Below"), Methods(Stam.Normal) == TEXT("kit, food, revitalize_self") && Stam.Urgent.IsEmpty()
		&& Stam.Emergency == 0);
	return true;
}

// The three cells, their slots (icon, tooltip, menu), the options kept with the slot across a save and load and by a moved slot, Edit
// Macro..., one Autocast per recovery function, the window's one height.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRecoverySlotsTest, "ACE.Personal.UI.ShortcutBars.RecoverySlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRecoverySlotsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRecoveryTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	FBarsFixture F(TEXT("PersonalUIRecoverySlots"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	RC::SetBoostSourceForTests(&TestBoost);
	SB::FWorld W = RecoveryWorld();
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	ON_SCOPE_EXIT { SB::SetWorldForTests({}); };
	const int32 Place = PlaceOf(1, 3);
	SB::OpenMacroWindow(Place, TEXT("test"));
	TSharedPtr<SPersonalUIShortcutMacroWindow> Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	if (!TestTrue(TEXT("the window"), Win.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("fourteen cells (plan 51: Summon last)"), Win->GetFunctionCells().Num(), 14);
	TestEqual(TEXT("after Auto Buff: the three"), FString(PersonalUIShortcutMacro::FunctionName(EFunction::HealthRecovery)) + TEXT("/") + PersonalUIShortcutMacro::FunctionName(EFunction::StaminaRecovery)
		+ TEXT("/") + PersonalUIShortcutMacro::FunctionName(EFunction::ManaRecovery), FString(TEXT("Health Recovery/Stamina Recovery/Mana Recovery")));
	TestTrue(TEXT("the cells in their order"), int32(EFunction::HealthRecovery) == int32(EFunction::BuffSequence) + 1 && int32(EFunction::ManaRecovery) == PersonalUIShortcutMacro::NumFunctions - 2
		&& int32(EFunction::Summon) == PersonalUIShortcutMacro::NumFunctions - 1);
	TestTrue(TEXT("the icons: the Character section's vital icons"), PersonalUIShortcutBarsWidgets::RecoveryIconId(RC::EVital::Health) == 0x06004C3B
		&& PersonalUIShortcutBarsWidgets::RecoveryIconId(RC::EVital::Stamina) == 0x06004C3C && PersonalUIShortcutBarsWidgets::RecoveryIconId(RC::EVital::Mana) == 0x06004C3D);
	const int32 OneHeight = Win->BodyHeightPx();
	for (const EFunction Fn : {EFunction::HealthRecovery, EFunction::StaminaRecovery, EFunction::ManaRecovery})
	{
		Win->ChooseFunction(Fn);
		const TSharedPtr<SPersonalUIRecoveryOptions> O = Win->GetRecoveryOptions();
		TestTrue(FString::Printf(TEXT("%s: its options"), PersonalUIShortcutMacro::FunctionName(Fn)), O.IsValid() && Win->GetCastingList() == nullptr);
		TestEqual(FString::Printf(TEXT("%s: the window keeps its height"), PersonalUIShortcutMacro::FunctionName(Fn)), Win->BodyHeightPx(), OneHeight);
		if (O)
		{
			const bool bHealth = Fn == EFunction::HealthRecovery;
			TestEqual(FString::Printf(TEXT("%s: sliders"), PersonalUIShortcutMacro::FunctionName(Fn)), O->GetSlider(PersonalUIRecoveryLayout::EmergencyLabel).IsValid(), bHealth);
			TestEqual(FString::Printf(TEXT("%s: radio buttons"), PersonalUIShortcutMacro::FunctionName(Fn)), O->GetRadio(RC::EList::Emergency).IsValid(), bHealth);
			// The options' bottom is above Save (the 647 px window).
			const FIntRect Opts = Win->GetPlaced().FindRef(TEXT("recovery options"));
			const FIntRect Save = Win->GetPlaced().FindRef(TEXT("button Save"));
			TestTrue(FString::Printf(TEXT("%s: the options end above Save"), PersonalUIShortcutMacro::FunctionName(Fn)), Opts.Height() > 0 && Opts.Max.Y <= Save.Min.Y);
		}
	}
	TestEqual(TEXT("the window's height: 639 inside at 100%"), OneHeight, PersonalUISizes::CssPx(PersonalUIShortcutMacro::BodyHeightCss, 100));
	// Health Recovery chosen, options changed, saved.
	Win->ChooseFunction(EFunction::HealthRecovery);
	TSharedPtr<SPersonalUIRecoveryOptions> O = Win->GetRecoveryOptions();
	O->SetThreshold(PersonalUIRecoveryLayout::CombatLabel, 61.f);
	O->SetThreshold(PersonalUIRecoveryLayout::EmergencyLabel, 0.f);
	O->ShowList(RC::EList::Emergency);
	O->SelectRow(4);
	TestTrue(TEXT("Emergency: Healing Kit turned on and moved up"), O->Toggle() && O->MoveUp());
	O->ShowList(RC::EList::Normal);
	O->SelectRow(0);
	TestTrue(TEXT("Normal: the kit moved down"), O->MoveDown());
	FACEWorldObject Selected = ObjectIn(W, Wand);
	PersonalUIItemList::SetSelectionForTests([&Selected](FACEWorldObject& Out) { Out = Selected; return Selected.Guid != 0; });
	ON_SCOPE_EXIT { PersonalUIItemList::SetSelectionForTests(nullptr); };
	TestTrue(TEXT("the wand added"), O->GetItemList()->AddSelected());
	Selected = ObjectIn(W, KitH);
	TestTrue(TEXT("the kit added"), O->GetItemList()->AddSelected());
	TestTrue(TEXT("Save"), Win->Save());
	const FSlot Saved = SB::Book().Shown(Place);
	TestTrue(TEXT("a Health Recovery slot"), Saved.Kind == EKind::HealthRecovery && Saved.Title() == TEXT("Health Recovery"));
	TestTrue(TEXT("its options: 60, Emergency Below 0, the two lists"), Saved.Recovery.Combat == 60 && Saved.Recovery.Emergency == 0 && Saved.Recovery.Normal[1].Method == RC::EMethod::Kit
		&& Saved.Recovery.Urgent[3].Method == RC::EMethod::Kit && Saved.Recovery.Urgent[3].bOn);
	TestTrue(TEXT("its items: the wand a caster, the kit a health kit"), Saved.RecoveryItems.Num() == 2 && Saved.RecoveryItems[0].Role == int32(RC::ERole::Caster)
		&& Saved.RecoveryItems[1].Role == int32(RC::ERole::Kit) && Saved.RecoveryItems[1].Vital == 1);
	TestEqual(TEXT("its menu: Edit Macro..., Autocast, then the usual rows; no Examine"), SB::MenuItems(false, Place),
		TArray<FString>({TEXT("Edit Macro..."), TEXT("Autocast"), TEXT("Set Key..."), TEXT("Clear Slot")}));
	// Kept across a save and a load (another character and back reads the file again).
	SB::SetCharacterForTests(Server, Player + 1);
	SB::SetCharacterForTests(Server, Player);
	TestTrue(TEXT("read again from the file: the same slot"), SB::Book().Shown(Place) == Saved);
	// A moved slot keeps them, and Edit Macro... shows them.
	const int32 To = PlaceOf(0, 8);
	TestTrue(TEXT("moved"), SB::SwapPlaces(Place, To, TEXT("test")));
	TestTrue(TEXT("the moved slot: the same options and items"), SB::Book().Shown(To) == Saved);
	SB::OpenMacroWindow(To, TEXT("test"));
	Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	TestTrue(TEXT("Edit Macro: on Function, Health Recovery chosen"), Win && Win->IsEditing() && Win->GetTab() == PersonalUIShortcutMacro::ETab::Function
		&& Win->GetFunction().Get(EFunction::Count) == EFunction::HealthRecovery);
	O = Win ? Win->GetRecoveryOptions() : nullptr;
	TestTrue(TEXT("Edit Macro: its options and items shown"), O && O->GetOptions() == Saved.Recovery && O->GetItems() == Saved.RecoveryItems);
	SB::CloseMacroWindow(TEXT("test"));
	// One Autocast per recovery function.
	const int32 H2 = PlaceOf(0, 9), S1 = PlaceOf(0, 10), M1 = PlaceOf(0, 11);
	SB::Bind(H2, FSlot::MakeRecovery(RC::EVital::Health), TEXT("test"));
	SB::Bind(S1, FSlot::MakeRecovery(RC::EVital::Stamina), TEXT("test"));
	SB::Bind(M1, FSlot::MakeRecovery(RC::EVital::Mana), TEXT("test"));
	TestTrue(TEXT("Autocast on the first Health Recovery"), SB::SetBuffsAutocast(0, To, true, TEXT("test")));
	TestFalse(TEXT("not on the second"), SB::SetBuffsAutocast(0, H2, true, TEXT("test")));
	TestFalse(TEXT("its row not available"), SB::MenuRowEnabled(H2, TEXT("Autocast")));
	TestTrue(TEXT("Stamina and Mana Recovery: each its own"), SB::SetBuffsAutocast(0, S1, true, TEXT("test")) && SB::SetBuffsAutocast(0, M1, true, TEXT("test")));
	TestTrue(TEXT("the mark: the turning arrow, green"), SB::EssenceMarksAt(To).bCast && !SB::EssenceMarksAt(To).bPaused && !SB::EssenceMarksAt(H2).bCast);
	W.ConfirmedMode = int32(ACECombatMode::Melee);
	SB::SetWorldForTests(W);
	TestTrue(TEXT("always green (melee mode)"), SB::EssenceMarksAt(To).bCast);
	SB::Clear(To, TEXT("test"));
	TestTrue(TEXT("cleared: the second may have it"), SB::MenuRowEnabled(H2, TEXT("Autocast")) && SB::SetBuffsAutocast(0, H2, true, TEXT("test")));
	SB::Bind(To, FSlot::MakeRecovery(RC::EVital::Health), TEXT("test"));
	FSlot Copy = SB::Book().Shown(H2);
	SB::Bind(PlaceOf(0, 7), Copy, TEXT("test"));
	TestTrue(TEXT("a slot put in a place brings no Autocast"), !SB::Book().Shown(PlaceOf(0, 7)).bAutocast && SB::Book().Shown(H2).bAutocast);
	// Saving in place keeps Autocast.
	SB::OpenMacroWindow(H2, TEXT("test"));
	Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	TestTrue(TEXT("Save in place keeps Autocast"), Win && Win->Save() && SB::Book().Shown(H2).bAutocast);
	TestEqual(TEXT("a Buff Sequence's menu as before"), SB::BindBuffs(PlaceOf(2, 0), TEXT("test")) ? SB::MenuItems(false, PlaceOf(2, 0)).Num() : 0, 5);
	return true;
}

// Recovery Items: what may be added per function, once; a class row standing for another stack; remove; not carried.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRecoveryItemsTest, "ACE.Personal.UI.ShortcutBars.RecoveryItems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRecoveryItemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRecoveryTests;
	using PersonalUIShortcutMacro::EFunction;
	FBarsFixture F(TEXT("PersonalUIRecoveryItems"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	RC::SetBoostSourceForTests(&TestBoost);
	SB::FWorld W = RecoveryWorld();
	SB::SetWorldForTests(W);
	FACEWorldObject Selected;
	PersonalUIItemList::SetSelectionForTests([&Selected](FACEWorldObject& Out) { Out = Selected; return Selected.Guid != 0; });
	ON_SCOPE_EXIT
	{
		PersonalUIItemList::SetSelectionForTests(nullptr);
		SB::SetWorldForTests({});
	};
	struct FCase
	{
		EFunction Fn;
		TArray<int32> Yes;
		TArray<int32> No;
	};
	const FCase Cases[] = {
		{EFunction::HealthRecovery, {Wand, Orb, KitH, FoodH}, {KitS, KitM, FoodS, FoodM, Bread, Sword, Shield}},
		{EFunction::StaminaRecovery, {Wand, KitS, FoodS}, {KitH, KitM, FoodH, FoodM, Bread, Sword}},
		{EFunction::ManaRecovery, {Orb, KitM, FoodM}, {KitH, KitS, FoodH, FoodS, Bread, Shield}},
	};
	for (const FCase& C : Cases)
	{
		SB::OpenMacroWindow(PersonalUIShortcuts::PlaceOf(1, 1), TEXT("test"));
		const TSharedPtr<SPersonalUIShortcutMacroWindow> Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
		Win->ChooseFunction(C.Fn);
		const TSharedPtr<SPersonalUIItemList> L = Win->GetRecoveryOptions() ? Win->GetRecoveryOptions()->GetItemList() : nullptr;
		if (!TestTrue(TEXT("the list"), L.IsValid()))
		{
			return false;
		}
		const FString Name = PersonalUIShortcutMacro::FunctionName(C.Fn);
		TestTrue(Name + TEXT(": two buttons, no Set as Default"), L->GetButton(PersonalUIItemList::AddButton).IsValid() && L->GetButton(PersonalUIItemList::RemoveButton).IsValid()
			&& !L->GetButton(PersonalUIItemList::DefaultButton).IsValid() && !L->CanSetDefault());
		for (const int32 G : C.No)
		{
			Selected = ObjectIn(W, G);
			TestFalse(FString::Printf(TEXT("%s: '%s' may not be added"), *Name, *Selected.Name), L->CanAdd());
		}
		for (const int32 G : C.Yes)
		{
			Selected = ObjectIn(W, G);
			TestTrue(FString::Printf(TEXT("%s: '%s' added"), *Name, *Selected.Name), L->CanAdd() && L->AddSelected());
			TestFalse(FString::Printf(TEXT("%s: '%s' only once"), *Name, *Selected.Name), L->CanAdd());
		}
		TestEqual(Name + TEXT(": the kinds"), [&]
		{
			FString Out;
			for (const PersonalUIShortcuts::FListItem& E : L->GetItems())
			{
				Out += FString::Printf(TEXT("%s%s"), Out.IsEmpty() ? TEXT("") : TEXT(", "), RC::RoleName(RC::ERole(E.Role)));
			}
			return Out;
		}(), C.Fn == EFunction::HealthRecovery ? FString(TEXT("Caster, Caster, Kit, Food or Potion")) : FString(TEXT("Caster, Kit, Food or Potion")));
		if (C.Fn == EFunction::HealthRecovery)
		{
			// A kit row stands for its class: another stack of it is not added; a caster row is that one item.
			Selected = ObjectIn(W, KitH2);
			TestFalse(TEXT("another healing kit: its row is there"), L->CanAdd());
			Selected = ObjectIn(W, FoodH2);
			TestFalse(TEXT("another stack of the elixir: its row is there"), L->CanAdd());
			// Remove: the selected row.
			L->Select(1);
			TestTrue(TEXT("Remove"), L->RemoveSelected() && L->GetItems().Num() == 3);
			// Not carried: the row stays, drawn not available; a kit row is carried while any of its class is.
			SB::FWorld Less = W;
			Less.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == Wand || O.Guid == KitH; });
			SB::SetWorldForTests(Less);
			TestTrue(TEXT("the wand not carried: drawn not available, kept"), !L->IsEntryCarried(L->GetItems()[0]) && L->GetItems().Num() == 3);
			TestTrue(TEXT("the kit row: another of its class carried"), L->IsEntryCarried(L->GetItems()[1]) && RC::CarriedFor(L->GetItems()[1], Less)->Guid == KitH2);
			SB::SetWorldForTests(W);
		}
		SB::CloseMacroWindow(TEXT("test"));
	}
	// An item whose vital is not known yet: not added (a quiet appraisal is asked in the game).
	RC::SetBoostSourceForTests([](const FACEWorldObject&) { return TOptional<RC::FBoost>(); });
	TestTrue(TEXT("no boost known: a kit or food is not added; a caster is"), RC::RoleFor(ObjectIn(W, KitH), RC::EVital::Health) == RC::ERole::None
		&& RC::RoleFor(ObjectIn(W, Wand), RC::EVital::Health) == RC::ERole::Caster);
	// The reply of an appraisal fills it in (by the item and its class).
	RC::SetBoostSourceForTests(nullptr);
	FACEAppraisalInfo Info;
	Info.ObjectGuid = KitS;
	Info.IntProperties.Add(89, 4);
	Info.IntProperties.Add(90, 200);
	RC::NoteAppraisal(Info);
	TestTrue(TEXT("an appraisal reply: the stamina kit is one"), RC::RoleFor(ObjectIn(W, KitS), RC::EVital::Stamina) == RC::ERole::Kit && RC::RoleFor(ObjectIn(W, KitS), RC::EVital::Health) == RC::ERole::None);
	return true;
}

// The rule: the thresholds in and out of a fight, Emergency Below, each method's cannot-act cases, the order, the caster's way and the
// player's change, a press, the warning and its repeat, the waits, the queue with a Buff Sequence running.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRecoveryRuleTest, "ACE.Personal.UI.ShortcutBars.RecoveryRule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRecoveryRuleTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRecoveryTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIRecoveryRule"));
	RecordCalls(F);
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	F.Use.PutInPack = [&F](int32 Guid) { F.Calls.Add(FString::Printf(TEXT("put %08X"), uint32(Guid))); };
	F.Use.UseOnSelf = [&F](int32 Guid) { F.Calls.Add(FString::Printf(TEXT("kit %08X"), uint32(Guid))); return true; };
	BS::SetSpellSourceForTests(&RecSpell);
	RC::SetSpellNamesForTests(&RecName);
	RC::SetBoostSourceForTests(&TestBoost);
	TSet<int32> Protected;
	RC::SetProtectedForTests([&Protected](int32 Guid) { return Protected.Contains(Guid); });
	RC::FFacts Facts = FullFacts();
	RC::SetFactsSourceForTests([&Facts] { return Facts; });
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT
	{
		SB::SetMacroClockForTests({});
		SB::SetWorldForTests({});
	};
	const int32 Peace = int32(ACECombatMode::NonCombat), Melee = int32(ACECombatMode::Melee), Magic = int32(ACECombatMode::Magic);
	auto Mode = [](int32 M) { return FString::Printf(TEXT("mode %d"), M); };
	auto KitOf = [](int32 G) { return FString::Printf(TEXT("kit %08X"), uint32(G)); };
	auto UseOf = [](int32 G) { return FString::Printf(TEXT("item %08X"), uint32(G)); };
	auto Cast = [](int32 S) { return FString::Printf(TEXT("cast %d"), S); };
	const TArray<FString> None;
	SB::FWorld W = RecoveryWorld();
	auto Wear = [&W](int32 Guid, int64 Location)
	{
		for (FACEWorldObject& O : W.Inventory)
		{
			if (O.Guid == Guid)
			{
				O.CurrentWieldedLocation = Location;
				O.WielderId = Location ? Player : 0;
				O.ContainerId = Location ? 0 : Player;
			}
		}
		W.HeldCaster = 0;
		for (const FACEWorldObject& O : W.Inventory)
		{
			W.HeldCaster = (O.ItemType & ACEItemType::Caster) && (O.CurrentWieldedLocation & ACEEquipMask::Held) ? O.Guid : W.HeldCaster;
		}
	};
	auto Pct = [&Facts](RC::EVital V, int32 P) { Facts.Current[int32(V)] = P * 10; };
	SB::SetWorldForTests(W);
	SB::SetRows(3);
	const int32 HP = PlaceOf(1, 0), SP = PlaceOf(1, 1), MP = PlaceOf(1, 2);
	SB::Bind(HP, RecoverySlot(RC::EVital::Health, W, {Wand, KitH, FoodH}), TEXT("test"));
	SB::Bind(SP, RecoverySlot(RC::EVital::Stamina, W, {KitS, FoodS, Wand}), TEXT("test"));
	SB::Bind(MP, RecoverySlot(RC::EVital::Mana, W, {KitM, FoodM, Wand}), TEXT("test"));
	auto Options = [&](int32 Place, TFunction<void(FSlot&)> Change)
	{
		FSlot S = SB::Book().Shown(Place);
		Change(S);
		SB::BindInPlace(Place, S, TEXT("test"));
	};
	auto Turn = [&](int32 Place, RC::EList L, RC::EMethod M, bool bOn)
	{
		Options(Place, [&](FSlot& S) { for (RC::FMethodState& E : S.Recovery.ListOf(L)) { E.bOn = E.Method == M ? bOn : E.bOn; } });
	};
	// One look (at least half a second after the one before) and the frame's advance.
	auto Look = [&](double By = 0.6)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		RC::Look(SB::Book(), W, Now);
		RC::Advance(W, Now);
		return F.Calls;
	};
	auto Step = [&](double By = 0.1)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		RC::Advance(W, Now);
		return F.Calls;
	};
	auto Done = [&] { RC::Answer(0, Now); };

	// The spells: the highest level known of each Self spell, the level VII by its own name; never the Other spell, nor another spell of
	// the same category.
	TestEqual(TEXT("Stamina to Health: the level VII spell (by its name), not Other, not another of its category"), RC::SpellFor(RC::EMethod::StaminaToHealth, W.KnownSpells), 407);
	TestTrue(TEXT("the other four"), RC::SpellFor(RC::EMethod::ManaToHealth, W.KnownSpells) == 411 && RC::SpellFor(RC::EMethod::HealSelf, W.KnownSpells) == 421
		&& RC::SpellFor(RC::EMethod::RevitalizeSelf, W.KnownSpells) == 431 && RC::SpellFor(RC::EMethod::StaminaToMana, W.KnownSpells) == 441);
	TestEqual(TEXT("not known: none"), RC::SpellFor(RC::EMethod::HealSelf, {101, 401}), 0);

	// No Autocast: nothing is looked at.
	Pct(RC::EVital::Health, 10);
	TestEqual(TEXT("no Autocast: nothing"), Look(), None);
	TestEqual(TEXT("no look at all"), RC::NumLooks(), 0);
	SB::SetBuffsAutocast(0, HP, true, TEXT("test"));
	SB::SetBuffsAutocast(0, SP, true, TEXT("test"));
	SB::SetBuffsAutocast(0, MP, true, TEXT("test"));

	// The thresholds: 45 both; out of a fight 50% is over, 44% under.
	Pct(RC::EVital::Health, 50);
	TestEqual(TEXT("50%: over 45, nothing"), Look(), None);
	TestEqual(TEXT("the pace: no second look within half a second"), [&] { const int32 N = RC::NumLooks(); Look(0.2); return RC::NumLooks() - N; }(), 0);
	Pct(RC::EVital::Health, 44);
	TestEqual(TEXT("44%: the kit on the character, peace mode"), Look(), TArray<FString>({KitOf(KitH)}));
	TestTrue(TEXT("one action at a time: busy, the queue held"), RC::IsBusy() && RC::HoldsQueue());
	TestEqual(TEXT("no second action before the answer"), Look(), None);
	Done();
	TestFalse(TEXT("answered: idle"), RC::IsBusy());
	// In a fight Combat Threshold, out of one Non-Combat Threshold.
	Options(HP, [](FSlot& S) { S.Recovery.Combat = 30; S.Recovery.NonCombat = 60; });
	Pct(RC::EVital::Health, 40);
	Facts.bFight = true;
	TestEqual(TEXT("a fight, 40%: over Combat Threshold 30, nothing"), Look(), None);
	Facts.bFight = false;
	TestEqual(TEXT("no fight, 40%: under Non-Combat Threshold 60: the kit"), Look(), TArray<FString>({KitOf(KitH)}));
	Done();
	Facts.bFight = true;
	Pct(RC::EVital::Health, 25);
	TestEqual(TEXT("a fight, 25%: under 30: the kit"), Look(), TArray<FString>({KitOf(KitH)}));
	Done();
	Facts.bFight = false;
	Options(HP, [](FSlot& S) { S.Recovery.Combat = 45; S.Recovery.NonCombat = 45; });

	// The kit off: Stamina to Health with no caster held: the wand wielded, magic mode, the cast; back when health is over its threshold.
	Turn(HP, RC::EList::Normal, RC::EMethod::Kit, false);
	Pct(RC::EVital::Health, 40);
	TestEqual(TEXT("no caster held, peace mode: the listed wand wielded"), Look(), TArray<FString>({UseOf(Wand)}));
	TestEqual(TEXT("the wield pending: nothing"), Step(), None);
	Wear(Wand, ACEEquipMask::Held);
	TestEqual(TEXT("held: magic mode asked"), Step(), TArray<FString>({Mode(Magic)}));
	W.ConfirmedMode = Magic;
	TestEqual(TEXT("magic mode: Stamina to Health (its highest level known)"), Step(), TArray<FString>({Cast(407)}));
	// A fizzle: cast again, four times in all.
	for (int32 I = 0; I < 3; ++I)
	{
		RC::Answer(BS::ErrorFizzle, Now);
		TestEqual(FString::Printf(TEXT("fizzle %d: cast again"), I + 1), Step(), TArray<FString>({Cast(407)}));
	}
	RC::Answer(BS::ErrorFizzle, Now);
	TestEqual(TEXT("the fourth fizzle: done, nothing sent"), Step(), None);
	TestEqual(TEXT("holding the caster in magic mode"), RC::Phase(), RC::EPhase::Holding);
	TestEqual(TEXT("still under: cast again with the caster held, no change"), Look(), TArray<FString>({Cast(407)}));
	Done();
	Pct(RC::EVital::Health, 60);
	TestEqual(TEXT("over its threshold: the way back, peace mode"), Look(), TArray<FString>({Mode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("peace mode: the wand into the pack (nothing was held)"), Step(), TArray<FString>({TEXT("put 80000721")}));
	Wear(Wand, 0);
	Step();
	TestTrue(TEXT("back as before: idle, peace mode, nothing held, one restore"), !RC::IsBusy() && W.HeldCaster == 0 && RC::NumRestores() == 1);

	// From melee mode with a sword and a shield: the kit as it is (no change of mode); the spell through peace mode and back.
	Turn(HP, RC::EList::Normal, RC::EMethod::Kit, true);
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	Wear(Shield, ACEEquipMask::Shield);
	W.ConfirmedMode = Melee;
	Pct(RC::EVital::Health, 30);
	TestEqual(TEXT("melee mode: the kit, no change of mode"), Look(), TArray<FString>({KitOf(KitH)}));
	Done();
	Turn(HP, RC::EList::Normal, RC::EMethod::Kit, false);
	TestEqual(TEXT("melee mode, the spell: peace mode first"), Look(), TArray<FString>({Mode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("peace: the wand"), Step(), TArray<FString>({UseOf(Wand)}));
	Wear(Sword, 0);
	Wear(Shield, 0);
	Wear(Wand, ACEEquipMask::Held);
	TestEqual(TEXT("magic mode"), Step(), TArray<FString>({Mode(Magic)}));
	W.ConfirmedMode = Magic;
	TestEqual(TEXT("the cast"), Step(), TArray<FString>({Cast(407)}));
	Done();
	Pct(RC::EVital::Health, 90);
	TestEqual(TEXT("done: peace mode"), Look(), TArray<FString>({Mode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("the sword back"), Step(), TArray<FString>({UseOf(Sword)}));
	Wear(Wand, 0);
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	TestEqual(TEXT("the shield back"), Step(), TArray<FString>({UseOf(Shield)}));
	Wear(Shield, ACEEquipMask::Shield);
	TestEqual(TEXT("melee mode again"), Step(), TArray<FString>({Mode(Melee)}));
	W.ConfirmedMode = Melee;
	Step();
	TestTrue(TEXT("as before: melee mode, sword and shield"), !RC::IsBusy() && RC::NumRestores() == 2);

	// The player's change meanwhile: nothing is put back.
	Pct(RC::EVital::Health, 30);
	Look();
	W.ConfirmedMode = Peace;
	Step();
	Wear(Sword, 0);
	Wear(Shield, 0);
	Wear(Wand, ACEEquipMask::Held);
	Step();
	W.ConfirmedMode = Magic;
	Step();
	Done();
	W.ConfirmedMode = Melee;
	TestEqual(TEXT("the player took melee mode while it held the caster: left as it is"), Look(), None);
	TestTrue(TEXT("idle, nothing put back"), !RC::IsBusy() && RC::NumRestores() == 2);
	Wear(Wand, 0);
	Wear(Sword, ACEEquipMask::MeleeWeapon);
	Wear(Shield, ACEEquipMask::Shield);
	Pct(RC::EVital::Health, 100);
	W.ConfirmedMode = Peace;
	Wear(Sword, 0);
	Wear(Shield, 0);
	Look(31.0);

	// The cannot-act cases, in the list's order: a spell's floors, missing components, not known, no caster; the food's cooldown; then
	// protected items, used as any other. Stamina and Mana Recovery's Autocast off meanwhile (their vitals are low for the floors).
	SB::SetBuffsAutocast(0, SP, false, TEXT("test"));
	SB::SetBuffsAutocast(0, MP, false, TEXT("test"));
	Wear(Wand, ACEEquipMask::Held);
	W.ConfirmedMode = Magic;
	Pct(RC::EVital::Health, 30);
	Pct(RC::EVital::Stamina, 15);
	TestEqual(TEXT("stamina under 20%: Stamina to Health passed over, Mana to Health"), Look(), TArray<FString>({Cast(411)}));
	Done();
	Pct(RC::EVital::Mana, 10);
	TestEqual(TEXT("mana under 20% too: Heal Self"), Look(), TArray<FString>({Cast(421)}));
	RC::Answer(BS::ErrorComponents, Now);
	TestEqual(TEXT("missing components: Heal Self held back; Food or Potion"), Look(), TArray<FString>({UseOf(FoodH)}));
	Done();
	Turn(HP, RC::EList::Normal, RC::EMethod::HealSelf, false);
	W.Inventory.FindByPredicate([](const FACEWorldObject& O) { return O.Guid == FoodH; })->CooldownId = 7;
	W.Inventory.FindByPredicate([](const FACEWorldObject& O) { return O.Guid == FoodH2; })->CooldownId = 7;
	W.Cooldowns.Add(7, Now + 60.0);
	const int32 Warnings = RC::NumWarnings();
	TestEqual(TEXT("the elixirs' cooldown running: nothing can act"), Look(), None);
	TestTrue(TEXT("the warning with the vital's name"), RC::NumWarnings() == Warnings + 1 && F.Notices.Num() && F.Notices.Last() == TEXT("Warning: could not find a way to regain vital 'Health'"));
	TestEqual(TEXT("in that state: no warning again within 30 s"), [&] { Look(); Look(10.0); return RC::NumWarnings(); }(), Warnings + 1);
	Look(25.0);
	TestEqual(TEXT("again after 30 s"), RC::NumWarnings(), Warnings + 2);
	W.Cooldowns.Reset();
	TestEqual(TEXT("the cooldown over: Food or Potion"), Look(31.0), TArray<FString>({UseOf(FoodH)}));
	Done();
	Turn(HP, RC::EList::Normal, RC::EMethod::HealSelf, true);
	SB::SetBuffsAutocast(0, SP, true, TEXT("test"));
	SB::SetBuffsAutocast(0, MP, true, TEXT("test"));
	// Protected items are used as any other (gvbz, 2026-12-07: protection is for the automation that moves items): the kit, the elixir,
	// the caster wielded and put back.
	Turn(HP, RC::EList::Normal, RC::EMethod::Kit, true);
	Protected = {KitH, KitH2, FoodH, FoodH2, Wand};
	Pct(RC::EVital::Stamina, 100);
	Pct(RC::EVital::Mana, 100);
	TestEqual(TEXT("a protected kit: used"), Look(31.0), TArray<FString>({KitOf(KitH)}));
	Done();
	Turn(HP, RC::EList::Normal, RC::EMethod::Kit, false);
	Turn(HP, RC::EList::Normal, RC::EMethod::StaminaToHealth, false);
	Turn(HP, RC::EList::Normal, RC::EMethod::ManaToHealth, false);
	Turn(HP, RC::EList::Normal, RC::EMethod::HealSelf, false);
	TestEqual(TEXT("a protected elixir: used"), Look(), TArray<FString>({UseOf(FoodH)}));
	Done();
	Turn(HP, RC::EList::Normal, RC::EMethod::Food, false);
	Turn(HP, RC::EList::Normal, RC::EMethod::StaminaToHealth, true);
	Wear(Wand, 0);
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("a protected caster, none held, peace mode: wielded"), Look(), TArray<FString>({UseOf(Wand)}));
	Wear(Wand, ACEEquipMask::Held);
	TestEqual(TEXT("held: magic mode"), Step(), TArray<FString>({Mode(Magic)}));
	W.ConfirmedMode = Magic;
	TestEqual(TEXT("the cast with the protected caster"), Step(), TArray<FString>({Cast(407)}));
	Done();
	Pct(RC::EVital::Health, 100);
	TestEqual(TEXT("done: peace mode"), Look(), TArray<FString>({Mode(Peace)}));
	W.ConfirmedMode = Peace;
	TestEqual(TEXT("the protected caster put back into the pack"), Step(), TArray<FString>({TEXT("put 80000721")}));
	Wear(Wand, 0);
	Step();
	TestFalse(TEXT("back as before: idle"), RC::IsBusy());
	for (const RC::EMethod M : {RC::EMethod::ManaToHealth, RC::EMethod::HealSelf, RC::EMethod::Food})
	{
		Turn(HP, RC::EList::Normal, M, true);
	}
	Pct(RC::EVital::Health, 30);
	Protected.Reset();
	// No caster held and none listed carried: a spell cannot act.
	Wear(Wand, 0);
	W.ConfirmedMode = Peace;
	Turn(HP, RC::EList::Normal, RC::EMethod::Kit, false);
	Turn(HP, RC::EList::Normal, RC::EMethod::Food, false);
	Options(HP, [](FSlot& S) { S.RecoveryItems.RemoveAll([](const FListItem& E) { return E.Guid == Wand; }); });
	TestEqual(TEXT("no caster held and none listed: nothing"), Look(), None);
	Options(HP, [&](FSlot& S) { S.RecoveryItems.Insert(RC::EntryFor(ObjectIn(W, Wand), RC::EVital::Health), 0); });

	// Emergency Below: under 15% the Emergency list (its own order); at 0 the Normal list always.
	Turn(HP, RC::EList::Normal, RC::EMethod::Kit, true);
	Turn(HP, RC::EList::Normal, RC::EMethod::Food, true);
	Wear(Wand, ACEEquipMask::Held);
	W.ConfirmedMode = Magic;
	Pct(RC::EVital::Health, 14);
	TestEqual(TEXT("under 15%: the Emergency list, Stamina to Health first"), Look(), TArray<FString>({Cast(407)}));
	Done();
	Pct(RC::EVital::Health, 16);
	TestEqual(TEXT("over 15%: the Normal list, the kit first"), Look(), TArray<FString>({KitOf(KitH)}));
	Done();
	Options(HP, [](FSlot& S) { S.Recovery.Emergency = 0; });
	Pct(RC::EVital::Health, 3);
	TestEqual(TEXT("Emergency Below 0: off, the Normal list"), Look(), TArray<FString>({KitOf(KitH)}));
	Done();
	Options(HP, [](FSlot& S) { S.Recovery.Emergency = 15; });

	// The order: health, then stamina, then mana, one action each after the answer.
	Pct(RC::EVital::Health, 20);
	Pct(RC::EVital::Stamina, 20);
	Pct(RC::EVital::Mana, 20);
	TestEqual(TEXT("all three low: health first"), Look(), TArray<FString>({KitOf(KitH)}));
	Done();
	Pct(RC::EVital::Health, 100);
	TestEqual(TEXT("then stamina"), Look(), TArray<FString>({KitOf(KitS)}));
	Done();
	Pct(RC::EVital::Stamina, 100);
	TestEqual(TEXT("then mana"), Look(), TArray<FString>({KitOf(KitM)}));
	Done();
	Pct(RC::EVital::Mana, 100);
	TestEqual(TEXT("all full: nothing"), Look(), None);
	Turn(MP, RC::EList::Normal, RC::EMethod::Kit, false);
	Pct(RC::EVital::Mana, 20);
	TestEqual(TEXT("mana's kit off: Stamina to Mana"), Look(), TArray<FString>({Cast(441)}));
	Done();
	Turn(SP, RC::EList::Normal, RC::EMethod::Kit, false);
	Pct(RC::EVital::Mana, 100);
	Pct(RC::EVital::Stamina, 20);
	TestEqual(TEXT("stamina's kit off: Revitalize Self"), Look(), TArray<FString>({Cast(431)}));
	Done();
	Pct(RC::EVital::Stamina, 100);

	// A press by hand: one action whatever the thresholds, unless the vital is full; in the nothing state the warning at once.
	SB::SetBuffsAutocast(0, HP, false, TEXT("test"));
	Pct(RC::EVital::Health, 90);
	Now += 1.0;
	SB::SetMacroClockForTests(Now);
	SB::SetWorldForTests(W);
	F.Calls.Reset();
	TestTrue(TEXT("a press over the threshold, not full: taken"), SB::Use(HP, TEXT("test")));
	TestEqual(TEXT("one action at once"), F.Calls, TArray<FString>({KitOf(KitH)}));
	Done();
	TestEqual(TEXT("one only"), Look(), None);
	Pct(RC::EVital::Health, 100);
	F.Calls.Reset();
	SB::Use(HP, TEXT("test"));
	TestEqual(TEXT("full: nothing"), F.Calls, None);
	Pct(RC::EVital::Health, 90);
	for (const RC::EMethod M : {RC::EMethod::Kit, RC::EMethod::Food, RC::EMethod::StaminaToHealth, RC::EMethod::ManaToHealth, RC::EMethod::HealSelf})
	{
		Turn(HP, RC::EList::Normal, M, false);
	}
	const int32 Before = RC::NumWarnings();
	SB::Use(HP, TEXT("test"));
	TestTrue(TEXT("a press with nothing that can act: the warning at once"), RC::NumWarnings() == Before + 1);
	SB::Use(HP, TEXT("test"));
	TestTrue(TEXT("and again for the next press"), RC::NumWarnings() == Before + 2);
	for (const RC::EMethod M : {RC::EMethod::Kit, RC::EMethod::Food, RC::EMethod::StaminaToHealth, RC::EMethod::ManaToHealth, RC::EMethod::HealSelf})
	{
		Turn(HP, RC::EList::Normal, M, true);
	}
	SB::SetBuffsAutocast(0, HP, true, TEXT("test"));

	// The waits: dragging, a use pending, a series, a vendor window, an action under way, out of the world; then it acts.
	Pct(RC::EVital::Health, 20);
	for (const TCHAR* Wait : {TEXT("drag"), TEXT("use"), TEXT("series"), TEXT("shop"), TEXT("underway"), TEXT("dead"), TEXT("out")})
	{
		const FString Wt = Wait;
		Facts.bDragging = Wt == TEXT("drag");
		Facts.bUsePending = Wt == TEXT("use");
		Facts.bSeries = Wt == TEXT("series");
		Facts.bShopOpen = Wt == TEXT("shop");
		Facts.bUseUnderWay = Wt == TEXT("underway");
		W.bDead = Wt == TEXT("dead");
		W.bInWorld = Wt != TEXT("out");
		TestEqual(FString::Printf(TEXT("waits: %s"), Wait), Look(), None);
	}
	Facts.bUseUnderWay = false;
	W.bDead = false;
	W.bInWorld = true;
	TestEqual(TEXT("the vendor window closed: it acts"), Look(), TArray<FString>({KitOf(KitH)}));
	Done();
	Pct(RC::EVital::Health, 100);

	// The queue with a Buff Sequence running: recovery acts between its spells; the sequence waits for it.
	const int32 BuffPlace = PlaceOf(2, 0);
	SB::BindBuffs(BuffPlace, TEXT("test"));
	SB::Bind(PlaceOf(2, 1), FSlot::MakeSpell(101, TEXT("Spell 101"), 0), TEXT("test"));
	SB::Bind(PlaceOf(2, 2), FSlot::MakeSpell(102, TEXT("Spell 102"), 0), TEXT("test"));
	SB::SetWorldForTests(W);
	TestTrue(TEXT("the sequence starts"), BS::Start(0, BuffPlace, {101, 102}, Now));
	F.Calls.Reset();
	BS::Advance(W, Now);
	TestEqual(TEXT("its first spell"), F.Calls, TArray<FString>({Cast(101)}));
	Pct(RC::EVital::Health, 20);
	TestEqual(TEXT("its spell out: recovery waits, and holds the queue"), Look(), None);
	TestTrue(TEXT("the queue held"), RC::HoldsQueue() && !RC::IsBusy());
	BS::Answer(0, Now);
	F.Calls.Reset();
	BS::Advance(W, Now);
	TestEqual(TEXT("answered: the sequence does not send its next spell"), F.Calls, None);
	TestEqual(TEXT("recovery's turn: the kit"), Look(), TArray<FString>({KitOf(KitH)}));
	F.Calls.Reset();
	BS::Advance(W, Now);
	TestEqual(TEXT("the kit out: the sequence still waits"), F.Calls, None);
	Done();
	Pct(RC::EVital::Health, 100);
	Look();
	F.Calls.Reset();
	BS::Advance(W, Now);
	TestEqual(TEXT("then its next spell"), F.Calls, TArray<FString>({Cast(102)}));
	BS::Answer(0, Now);
	BS::Advance(W, Now);
	TestFalse(TEXT("the sequence ended"), BS::IsRunning());
	// A Buff Sequence's Autocast waits while recovery holds the queue.
	BS::FFacts BuffFacts;
	BS::SetFactsSourceForTests([&BuffFacts] { return BuffFacts; });
	Pct(RC::EVital::Health, 20);
	Look();
	TestTrue(TEXT("recovery busy: the buffs' Autocast waits (Running)"), BS::AutoWait(W, BuffFacts, Now) == BS::EWait::Running);
	Done();
	BS::SetFactsSourceForTests(nullptr);
	return true;
}

// The game's spell table: the five Self spells of the recovery functions, each level, its id, category, power, flags and base mana.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRecoverySpellDataTest, "ACE.Personal.UI.ShortcutBars.RecoverySpellData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRecoverySpellDataTest::RunTest(const FString& Parameters)
{
	namespace BS = PersonalUIBuffSequence;
	namespace RC = PersonalUIRecovery;
	FString Dir = TEXT("C:/Turbine/Asheron's Call");
	FParse::Value(FCommandLine::Get(), TEXT("-RetailDatDir="), Dir);
	if (!FPaths::DirectoryExists(Dir))
	{
		AddInfo(TEXT("DAT files not found: skipped."));
		return true;
	}
	UGameInstance* Instance = NewObject<UGameInstance>();
	TStrongObjectPtr<UACEDatSubsystem> Dat(NewObject<UACEDatSubsystem>(Instance));
	if (!TestTrue(TEXT("the DAT files load"), Dat->LoadDatDirectory(Dir)))
	{
		return false;
	}
	TMap<int32, FString> Names;
	TArray<int32> All;
	for (int32 Id = 1; Id < 7000; ++Id)
	{
		FString SpellName;
		uint32 Icon = 0;
		if (Dat->TryGetSpellInfo(uint32(Id), SpellName, Icon))
		{
			Names.Add(Id, SpellName);
			All.Add(Id);
		}
	}
	RC::SetSpellNamesForTests([&Names](int32 Id) { return Names.FindRef(Id); });
	BS::SetSpellSourceForTests([&Dat](int32 Id) { return BS::SpellFrom(Dat.Get(), Id); });
	ON_SCOPE_EXIT
	{
		RC::SetSpellNamesForTests(nullptr);
		BS::SetSpellSourceForTests(nullptr);
	};
	for (const RC::EMethod M : {RC::EMethod::StaminaToHealth, RC::EMethod::ManaToHealth, RC::EMethod::HealSelf, RC::EMethod::RevitalizeSelf, RC::EMethod::StaminaToMana})
	{
		// Every spell of the table taken as known: the family's members, and the highest.
		const int32 Best = RC::SpellFor(M, All);
		FString Members;
		TArray<int32> Known;
		for (const int32 Id : All)
		{
			Known = {Id};
			if (RC::SpellFor(M, Known) == Id)
			{
				FString Details;
				Dat->TryGetSpellExamination(uint32(Id), Details);
				int32 Mana = 0;
				const int32 At = Details.Find(TEXT("Base mana: "));
				if (At != INDEX_NONE)
				{
					Mana = FCString::Atoi(*Details.Mid(At + 11));
				}
				const BS::FSpell S = BS::SpellFrom(Dat.Get(), Id);
				Members += FString::Printf(TEXT(" %d '%s' (category %d, power %d, flags 0x%X, base mana %d);"), Id, *Names[Id], S.Category, S.Power, S.Flags, Mana);
			}
		}
		AddInfo(FString::Printf(TEXT("RecoverySpells %s: highest %d '%s'; members:%s"), RC::SpellFamily(M), Best, *Names.FindRef(Best), *Members));
		TestTrue(FString::Printf(TEXT("%s: found in the table"), RC::SpellFamily(M)), Best > 0);
		// Eight levels: I to VI, the level VII name, Incantation of (VIII), each a power above the one before.
		int32 Count = 0;
		for (const int32 Id : All)
		{
			Known = {Id};
			Count += RC::SpellFor(M, Known) == Id ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%s: eight levels"), RC::SpellFamily(M)), Count, 8);
		TestTrue(FString::Printf(TEXT("%s: the highest is Incantation of it"), RC::SpellFamily(M)), Names.FindRef(Best) == FString(TEXT("Incantation of ")) + RC::SpellFamily(M));
	}
	return true;
}

// Automation build C (gvbz, 2026-12-07: no one-time instructions on window pages): the hint under Casting Items and "/wait 1000 pauses for
// one second." on the Macro tab are gone; the list, its three buttons and the Macro tab's pieces stay where they are; the line why a macro
// cannot be saved still shows there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRecoveryHelpTextTest, "ACE.Personal.UI.ShortcutBars.RecoveryHelpText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRecoveryHelpTextTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using PersonalUIShortcutMacro::EFunction;
	FBarsFixture F(TEXT("PersonalUIRecoveryHelpText"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	PersonalUIScale::SetTestStep(100);
	// Every text the window shows (its text blocks, the hidden tab's too).
	TFunction<void(const TSharedRef<SWidget>&, TArray<FString>&)> Texts = [&Texts](const TSharedRef<SWidget>& W, TArray<FString>& Out)
	{
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			Out.Add(StaticCastSharedRef<STextBlock>(W)->GetText().ToString());
		}
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			Texts(Children->GetChildAt(I), Out);
		}
	};
	auto Shown = [&](const TSharedPtr<SPersonalUIShortcutMacroWindow>& W)
	{
		TArray<FString> Out;
		Texts(W.ToSharedRef(), Out);
		return FString::Join(Out, TEXT(" | "));
	};
	SB::OpenMacroWindow(PersonalUIShortcuts::PlaceOf(1, 2), TEXT("test"));
	TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	if (!TestTrue(TEXT("the window"), W.IsValid()))
	{
		return false;
	}
	FString All = Shown(W);
	TestFalse(TEXT("the Macro tab: no /wait hint"), All.Contains(TEXT("pauses for one second")));
	TestTrue(TEXT("the Macro tab: its pieces where they were"), W->GetPlaced().FindRef(TEXT("input Commands")) == FIntRect(16, 404, 588, 508)
		&& W->GetPlaced().FindRef(TEXT("input Delay")) == FIntRect(478, 543, 588, 575) && W->GetPlaced().FindRef(TEXT("hint")) == FIntRect(16, 512, 588, 533));
	TestFalse(TEXT("an empty macro: not saved"), W->Save());
	TestTrue(TEXT("the line why shows in the hint's place"), !W->GetError().IsEmpty() && Shown(W).Contains(W->GetError()));
	W->ShowTab(PersonalUIShortcutMacro::ETab::Function, TEXT("test"));
	W->ChooseFunction(EFunction::BuffSequence);
	All = Shown(W);
	TestFalse(TEXT("Casting Items: no hint"), All.Contains(TEXT("Select a casting item")) || All.Contains(TEXT("The Default item is used first")));
	const TSharedPtr<SPersonalUIItemList> L = W->GetCastingList();
	TestTrue(TEXT("the list and its three buttons where they were (the hint's place kept, empty)"), L && L->GetPlaced().FindRef(TEXT("list box")) == FIntRect(0, 0, 572, 96)
		&& L->GetPlaced().FindRef(TEXT("button Add Selected Item")).Min == FIntPoint(0, 104) && L->GetPlaced().FindRef(TEXT("button Remove")).Min.Y == 104
		&& !L->GetPlaced().Contains(TEXT("hint")) && W->GetPlaced().FindRef(TEXT("casting items")).Height() == PersonalUISizes::CssPx(PersonalUIItemList::HeightCss, 100));
	for (const EFunction Fn : {EFunction::HealthRecovery, EFunction::StaminaRecovery, EFunction::ManaRecovery})
	{
		W->ChooseFunction(Fn);
		TestEqual(FString::Printf(TEXT("%s: only the options' own words"), PersonalUIShortcutMacro::FunctionName(Fn)), Shown(W).Contains(TEXT("Backpack")) || Shown(W).Contains(TEXT("Select a")), false);
	}
	return true;
}

// Automation build C, pictures at each test step (-RenderOffscreen): the Function tab with Health Recovery's options on Normal and on
// Emergency, Stamina Recovery's and Mana Recovery's, Buff Sequence's options and the Macro tab without their help text; the Shortcut Menu
// with the three recovery slots, Health Recovery's with Autocast on, and its menu.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoCPicturesTest, "ACE.Personal.UI.ShortcutBars.AutoCPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoCPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRecoveryTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::ETab;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoCPictures"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	RC::SetBoostSourceForTests(&TestBoost);
	static TArray<TUniquePtr<FSlateColorBrush>> Flat;
	if (Flat.IsEmpty())
	{
		for (int32 I = 0; I < 8; ++I)
		{
			Flat.Add(MakeUnique<FSlateColorBrush>(FLinearColor::MakeFromHSV8(uint8(I * 32), 140, 170)));
		}
	}
	FPersonalUIBackpackArt Art;
	Art.Item = [](const FPersonalUIBackpackItem& Item)
	{
		FPersonalUIBackpackIcons I;
		I.Icon = Item.IconId ? Flat[uint32(Item.IconId) % 8].Get() : nullptr;
		return I;
	};
	PersonalUIBackpack::SetArtForTests(&Art);
	PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0x06000102);
	PersonalUIBuffSequence::SetIconForTests(0x06000105);
	FACEWorldObject Selected;
	PersonalUIItemList::SetSelectionForTests([&Selected](FACEWorldObject& Out) { Out = Selected; return Selected.Guid != 0; });
	ON_SCOPE_EXIT
	{
		PersonalUIBackpack::SetArtForTests(nullptr);
		PersonalUIShortcutBarsWidgets::SetSelfIconForTests(0);
		PersonalUIBuffSequence::SetIconForTests(0);
		PersonalUIItemList::SetSelectionForTests(nullptr);
		SB::SetWorldForTests({});
	};
	const FString Out = PictureDir() / TEXT("AutoC");
	const SB::FWorld World = RecoveryWorld();
	auto AddItems = [&](SPersonalUIShortcutMacroWindow& W, const TArray<int32>& Guids)
	{
		const TSharedPtr<SPersonalUIItemList> L = W.GetRecoveryOptions() ? W.GetRecoveryOptions()->GetItemList() : W.GetCastingList();
		for (const int32 G : Guids)
		{
			Selected = ObjectIn(World, G);
			if (L)
			{
				L->AddSelected();
			}
		}
		Selected = FACEWorldObject();
		if (L)
		{
			L->Select(0);
		}
	};
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(24.f, Step);
		SB::SetWorldForTests(World);
		SB::SetCharacterForTests(Server, Player + 31);
		for (int32 P = 0; P < Places; ++P)
		{
			SB::Clear(P, TEXT("picture"));
		}
		auto Window = [&](const TCHAR* Name, TFunction<void(SPersonalUIShortcutMacroWindow&)> Setup)
		{
			SB::OpenMacroWindow(PlaceOf(2, 5), TEXT("picture"));
			const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
			if (!TestTrue(At + TEXT(": the window ") + Name, W.IsValid()))
			{
				return;
			}
			Setup(*W);
			const FIntPoint Screen(Css(700.f, Step), Css(750.f, Step));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(M), PersonalUIScale::Units(M), 0.f, 0.f)[SNew(SPersonalUIScaler)[W.ToSharedRef()]];
			Render(Scene, Screen);
			const FPicture Picture = Render(Scene, Screen);
			const FIntRect R = RectOf(W);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, FIntRect(R.Min - FIntPoint(M, M), R.Max + FIntPoint(M, M))));
			TestEqual(At + TEXT(": ") + Name + TEXT(": one height"), R.Height(), Css(PersonalUIShortcutMacro::BodyHeightCss, Step) + 2 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step));
			if (Step == 100)
			{
				AddInfo(FString::Printf(TEXT("%s at 100%%: the window %d x %d px"), Name, R.Width(), R.Height()));
			}
			SB::CloseMacroWindow(TEXT("picture"));
		};
		Window(TEXT("AutoC_Function_Health_Normal"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::HealthRecovery);
			AddItems(W, {Wand, KitH, FoodH});
		});
		Window(TEXT("AutoC_Function_Health_Emergency"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::HealthRecovery);
			AddItems(W, {Wand, KitH, FoodH});
			W.GetRecoveryOptions()->ShowList(RC::EList::Emergency);
		});
		Window(TEXT("AutoC_Function_Stamina"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::StaminaRecovery);
			AddItems(W, {Wand, KitS, FoodS});
		});
		Window(TEXT("AutoC_Function_Mana"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::ManaRecovery);
			AddItems(W, {Wand, KitM, FoodM});
		});
		Window(TEXT("AutoC_Function_AutoBuff"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::BuffSequence);
			AddItems(W, {Wand, Orb});
		});
		Window(TEXT("AutoC_Macro"), [](SPersonalUIShortcutMacroWindow& W) {});
		// The Shortcut Menu: Health, Stamina and Mana Recovery on slots 1 to 3 of row 1, Health Recovery's Autocast on; then its menu.
		const FIntPoint Screen(Css(1300.f, Step), Css(600.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		for (const bool bMenu : {false, true})
		{
			PersonalUIWindows::CloseAll();
			Desk.SetSaved(SB::MainId, nullptr);
			Desk.SetSaved(SB::AuxId, nullptr);
			SB::SetRows(1);
			SB::SetPage(0, TEXT("picture"));
			SB::Bind(PlaceOf(0, 0), FSlot::MakeRecovery(RC::EVital::Health), TEXT("picture"));
			SB::Bind(PlaceOf(0, 1), FSlot::MakeRecovery(RC::EVital::Stamina), TEXT("picture"));
			SB::Bind(PlaceOf(0, 2), FSlot::MakeRecovery(RC::EVital::Mana), TEXT("picture"));
			SB::SetBuffsAutocast(0, PlaceOf(0, 0), true, TEXT("picture"));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[DeskRoot()];
			SB::SetMenuScale(100, TEXT("picture"));
			SB::SyncWindowsForTests();
			PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
			Desk.MoveTo(SB::MainId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			PersonalUIWindows::SetPinned(SB::MainId, false);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
			if (!TestTrue(At + TEXT(": the Shortcut Menu"), Bar.IsValid()))
			{
				continue;
			}
			Render(Scene, Screen);
			FIntRect WindowRect = Desk.Rect(SB::MainId);
			WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
			FIntRect Area(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
			if (bMenu)
			{
				const FIntRect SlotRect = RectOf(Bar->GetSlot(PlaceOf(0, 0)));
				Bar->OpenMenu(PlaceOf(0, 0), FVector2D(SlotRect.Min.X + Css(20.f, Step), SlotRect.Max.Y + Css(6.f, Step)));
				Render(Scene, Screen);
				if (const TSharedPtr<SWidget> Menu = Bar->GetMenu(); TestTrue(At + TEXT(": the slot's menu is open"), Menu.IsValid()))
				{
					const FIntRect MenuRect = RectOf(Menu);
					Area.Max = FIntPoint(FMath::Max(Area.Max.X, MenuRect.Max.X + M), FMath::Max(Area.Max.Y, MenuRect.Max.Y + M));
				}
			}
			const FPicture Picture = Render(Scene, Screen);
			TestTrue(At + TEXT(": the arrow on Health Recovery's slot"), SB::EssenceMarksAt(PlaceOf(0, 0)).bCast && !SB::EssenceMarksAt(PlaceOf(0, 1)).bCast);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, bMenu ? TEXT("AutoC_Slot_Menu") : TEXT("AutoC_Slot_Autocast")), Crop(Picture, Area));
			if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
			{
				A->Close();
			}
		}
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

// Hide UI (2026-12-08): while the interface is hidden the slot and page keys act on the page shown, Toggle Shortcut Menu does nothing,
// the menu counts as shown for the recovery rule (its saved state is not changed), and nothing of it is built again; one closed by
// Close still does not count, as built. With the new set's keys: Backpack's, Find Target's and Escape's keys are eaten, a slot's is not.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsHideUITest, "ACE.Personal.UI.ShortcutBars.HideUI",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsHideUITest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsHideUI"));
	PersonalUIScale::SetTestStep(100);
	bool bHidden = false;
	PersonalUIHide::SetStateForTests([&bHidden] { return bHidden; }, [&bHidden](bool bOn) { bHidden = bOn; });
	ON_SCOPE_EXIT { PersonalUIHide::SetStateForTests(nullptr, nullptr); PersonalUIScale::SetTestStep(0); };
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	Desk.SetScreen(Screen, 100);
	SB::SetRows(2);
	SB::SyncWindowsForTests();
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
	if (!TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid()))
	{
		return false;
	}
	SB::SetPage(7, TEXT("test"));
	SB::Bind(0, FSlot::MakeSelf(), TEXT("test"));
	const FIntRect Before = Desk.Rect(SB::MainId);
	PersonalUIHide::Toggle(TEXT("test"));
	TestTrue(TEXT("hidden"), PersonalUIHide::IsHidden());
	F.Calls.Reset();
	SB::PressCommandForTests(SB::SlotCommand(0));
	TestEqual(TEXT("hidden: a slot key acts (Target Self)"), F.Joined(), FString(TEXT("self")));
	SB::PressCommandForTests(SB::PageCommand(false));
	TestEqual(TEXT("hidden: a page key turns the page"), SB::Book().Page, 6);
	SB::PressCommandForTests(SB::PageCommand(true));
	SB::PressCommandForTests(SB::ToggleCommand());
	TestTrue(TEXT("hidden: Toggle Shortcut Menu does nothing"), SB::IsMenuShown());
	TestTrue(TEXT("hidden: the menu counts as shown for the recovery rule (its saved state)"), SB::IsMenuShown() && !(Desk.FindSaved(SB::MainId) && Desk.FindSaved(SB::MainId)->bHidden));
	// The keys of the new set while hidden.
	const FInputChord SlotKey = ACEInputBindings::Get(SB::SlotCommand(0), 0);
	const FInputChord Backpack = ACEInputBindings::Get(PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack")), 0);
	const FInputChord Find = ACEInputBindings::Get(ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand), 0);
	TestTrue(TEXT("hidden: the slot's key is not eaten"), SlotKey.Key.IsValid() && !PersonalUIHide::EatsChordForTests(SlotKey));
	TestTrue(TEXT("hidden: Backpack's key (B) is eaten"), Backpack.Key.IsValid() && PersonalUIHide::EatsChordForTests(Backpack));
	TestTrue(TEXT("hidden: Find Target's key (Ctrl+F) is eaten"), Find.Key.IsValid() && PersonalUIHide::EatsChordForTests(Find));
	TestTrue(TEXT("hidden: Escape is eaten"), PersonalUIHide::EatsChordForTests(FInputChord(EKeys::Escape)));
	TestFalse(TEXT("hidden: Pick up selected object (F) acts"), PersonalUIHide::EatsChordForTests(FInputChord(EKeys::F)));
	PersonalUIHide::Toggle(TEXT("test"));
	SB::SyncWindowsForTests();
	Scene.Paint();
	TestTrue(TEXT("shown: the same Shortcut Menu (nothing built), its place, the page turned while hidden"), BarOf(SB::MainId) == Bar && Desk.Rect(SB::MainId) == Before && SB::Book().Page == 7);
	// Closed by its Close: not shown, as built.
	SB::SetMenuShown(false, TEXT("test"));
	TestFalse(TEXT("closed by Close: does not count as shown"), SB::IsMenuShown());
	SB::SetMenuShown(true, TEXT("test"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Plan 50 (gvbz, 2026-12-12): out-of-range shading on the Shortcut Menu's attack slots (PersonalUIRange.h). The slots' flags in each mode,
// the option Shortcut Range Indicator, and the picture of a row with a spell, a wand spell, a melee and a missile slot, shaded and not.

namespace PersonalUIShortcutRangeTests
{
	using namespace PersonalUIShortcutBarsTests;
	namespace R = PersonalUIRange;

	constexpr int32 RangeSpell = 9901;
	constexpr int32 UnknownSpell = 9902;
	constexpr int32 BuffSpell = 9903;
	constexpr int32 Caster = 0x80000300;
	constexpr int32 Enemy = 0x80000400;
	constexpr int32 Launcher = 0x80000500;

	/** The test's spells: an attack spell of 30 m + 0.2 m a point (two: one known, one not) and a buff with the same range. */
	void SetSpells()
	{
		R::FSpell S;
		S.bRead = S.bHasRange = S.bAttack = true;
		S.Base = 30.f;
		S.PerPoint = .2f;
		S.School = 1;
		R::SetSpellForTests(RangeSpell, S);
		R::SetSpellForTests(UnknownSpell, S);
		S.bAttack = false;
		R::SetSpellForTests(BuffSpell, S);
	}

	/**
	 * A world in a mode with the enemy at a distance (every distance the same): the limits are 50 m for the spell (skill 100), 50 m for the
	 * wand (no spellcraft, buffed 100), 15 m for melee (Use Charge Attack on) and 40.8 m for missile (no velocity). The facts are active as
	 * the client's read makes them: in a combat mode with an enemy selected.
	 */
	SB::FWorld World(int32 Mode, float Meters, bool bEnemy = true)
	{
		SB::FWorld W = MagicWorld();
		W.ConfirmedMode = Mode;
		W.KnownSpells.Add(RangeSpell);
		W.KnownSpells.Add(BuffSpell);
		W.HeldCaster = Caster;
		W.HeldCasterSpell = RangeSpell;
		W.Selected = Enemy;
		W.bSelectedEnemy = bEnemy;
		const bool bCombat = Mode == int32(ACECombatMode::Magic) || Mode == int32(ACECombatMode::Melee) || Mode == int32(ACECombatMode::Missile);
		R::FFacts& F = W.Range;
		F.bActive = bEnemy && bCombat;
		F.Mode = Mode;
		F.Target = Enemy;
		F.Flat = F.Full = F.Cylinder = Meters;
		// Missile slots (fix 2026-12-13): both setup heights known, flat ground.
		F.SelfHeight = 1.835f;
		F.TargetHeight = 2.085f;
		F.bCharge = true;
		F.Spellbook.Add(34, 100);
		F.Buffed.Add(34, 100);
		F.Caster = Caster;
		F.CasterSpell = RangeSpell;
		F.CasterItem.bKnown = true;
		F.Launcher = Launcher;
		F.LauncherItem.bKnown = true;
		return W;
	}

	/** The mode a slot kind is used in. */
	int32 ModeOf(EKind Kind)
	{
		return Kind == EKind::Melee ? int32(ACECombatMode::Melee) : Kind == EKind::Missile ? int32(ACECombatMode::Missile) : int32(ACECombatMode::Magic);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutRangeSlotsTest, "ACE.Personal.UI.ShortcutBars.RangeSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutRangeSlotsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutRangeTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutRangeSlots"));
	SetSpells();
	TestTrue(TEXT("Shortcut Range Indicator: on at first"), SB::RangeIndicator());
	// Row 1: a spell, a wand spell, melee, missile, Target Self, a buff with a range, an attack spell not known.
	const int32 PSpell = PlaceOf(0, 0), PWand = PlaceOf(0, 1), PMelee = PlaceOf(0, 2), PMissile = PlaceOf(0, 3), PSelf = PlaceOf(0, 4), PBuff = PlaceOf(0, 5), PUnknown = PlaceOf(0, 6);
	SB::Bind(PSpell, FSlot::MakeSpell(RangeSpell, TEXT("Test Bolt"), 0), TEXT("test"));
	SB::BindWand(PWand, TEXT("test"));
	SB::Bind(PMelee, FSlot::MakeAttack(false, HeightMedium), TEXT("test"));
	SB::Bind(PMissile, FSlot::MakeAttack(true, HeightMedium), TEXT("test"));
	SB::Bind(PSelf, FSlot::MakeSelf(), TEXT("test"));
	SB::Bind(PBuff, FSlot::MakeSpell(BuffSpell, TEXT("Test Buff"), 0), TEXT("test"));
	SB::Bind(PUnknown, FSlot::MakeSpell(UnknownSpell, TEXT("Test Unknown"), 0), TEXT("test"));
	const int32 Attacks[] = {PSpell, PWand, PMelee, PMissile};
	auto Flags = [](const TArray<int32>& List)
	{
		FString Out;
		for (const int32 P : List)
		{
			Out += SB::IsRangeOutAt(P) ? TEXT("1") : TEXT("0");
		}
		return Out;
	};
	// Each slot kind in each mode, with and without an enemy, inside (10 m) and outside (60 m) its limit.
	for (const int32 Mode : {int32(ACECombatMode::NonCombat), int32(ACECombatMode::Magic), int32(ACECombatMode::Melee), int32(ACECombatMode::Missile)})
	{
		for (const bool bEnemy : {false, true})
		{
			for (const float Meters : {10.f, 60.f})
			{
				SB::SetWorldForTests(World(Mode, Meters, bEnemy));
				FString Want;
				for (const int32 P : Attacks)
				{
					const bool bCombat = Mode != int32(ACECombatMode::NonCombat);
					Want += bCombat && bEnemy && Meters > 50.f && ModeOf(SB::Book().Shown(P).Kind) == Mode ? TEXT("1") : TEXT("0");
				}
				TestEqual(FString::Printf(TEXT("mode %d, enemy %d, %.0f m: spell, wand, melee, missile"), Mode, bEnemy, Meters), Flags({PSpell, PWand, PMelee, PMissile}), Want);
				TestEqual(FString::Printf(TEXT("mode %d, enemy %d, %.0f m: Target Self, a buff, a spell not known: never"), Mode, bEnemy, Meters), Flags({PSelf, PBuff, PUnknown}), FString(TEXT("000")));
			}
		}
	}
	// Exactly at the server's limit: in; just past it: out.
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 50.f));
	TestEqual(TEXT("at 50 m (the limit): clear"), Flags({PSpell, PWand}), FString(TEXT("00")));
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 50.05f));
	TestEqual(TEXT("at 50.05 m: red"), Flags({PSpell, PWand}), FString(TEXT("11")));
	// An unknown velocity or spellcraft: no shade.
	{
		SB::FWorld W = World(int32(ACECombatMode::Magic), 60.f);
		W.Range.CasterItem.bKnown = false;
		SB::SetWorldForTests(W);
		TestEqual(TEXT("the caster not appraised yet: the wand slot not shaded, the spell slot shaded"), Flags({PSpell, PWand}), FString(TEXT("10")));
		W = World(int32(ACECombatMode::Missile), 60.f);
		W.Range.LauncherItem.bKnown = false;
		SB::SetWorldForTests(W);
		TestEqual(TEXT("the launcher not appraised yet: not shaded"), Flags({PMissile}), FString(TEXT("0")));
	}
	// Melee without Use Charge Attack: never.
	{
		SB::FWorld W = World(int32(ACECombatMode::Melee), 60.f);
		W.Range.bCharge = false;
		SB::SetWorldForTests(W);
		TestEqual(TEXT("melee without Use Charge Attack at 60 m: clear"), Flags({PMelee}), FString(TEXT("0")));
	}
	// A slot drawn not available (busy): no shade.
	{
		SB::FWorld W = World(int32(ACECombatMode::Magic), 60.f);
		W.bBusy = true;
		SB::SetWorldForTests(W);
		TestEqual(TEXT("busy (drawn not available): clear"), Flags({PSpell, PWand}), FString(TEXT("00")));
	}
	// Another page: the flags are for the page shown.
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 60.f));
	TestTrue(TEXT("magic at 60 m: the spell red"), SB::IsRangeOutAt(PSpell));
	SB::SetPage(1, TEXT("test"));
	TestFalse(TEXT("another page: not red"), SB::IsRangeOutAt(PSpell));
	SB::SetPage(0, TEXT("test"));

	// A pass with unchanged distances repaints no slot; a change repaints only the slots whose flag changed.
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 60.f));
	int32 Repaints = SB::RangeRepaintsForTests();
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 61.f));
	SB::RunPassForTests();
	SB::RunPassForTests();
	TestEqual(TEXT("unchanged flags: no slot repainted"), SB::RangeRepaintsForTests(), Repaints);
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 10.f));
	TestEqual(TEXT("in range again: the two slots repainted"), SB::RangeRepaintsForTests(), Repaints + 2);

	// The option: off clears every flag at once and the pass does no range work; on again shades at the next pass.
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 60.f));
	TestEqual(TEXT("on: red"), Flags({PSpell, PWand}), FString(TEXT("11")));
	Repaints = SB::RangeRepaintsForTests();
	SB::SetRangeIndicator(false);
	TestEqual(TEXT("off: clear at once"), Flags({PSpell, PWand}), FString(TEXT("00")));
	TestEqual(TEXT("off: the two slots repainted"), SB::RangeRepaintsForTests(), Repaints + 2);
	const int32 Work = SB::RangeWorkForTests();
	SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 60.f));
	SB::RunPassForTests();
	TestEqual(TEXT("off: the pass does no range work"), SB::RangeWorkForTests(), Work);
	TestEqual(TEXT("off: clear"), Flags({PSpell, PWand}), FString(TEXT("00")));
	bool bSaved = true;
	TestTrue(TEXT("off: saved"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("ShortcutRangeIndicator"), bSaved, GGameUserSettingsIni) && !bSaved);
	SB::SetRangeIndicator(true);
	TestEqual(TEXT("on again: not before the next pass"), Flags({PSpell, PWand}), FString(TEXT("00")));
	SB::RunPassForTests();
	TestEqual(TEXT("on again: red at the next pass"), Flags({PSpell, PWand}), FString(TEXT("11")));
	TestTrue(TEXT("on: saved"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("ShortcutRangeIndicator"), bSaved, GGameUserSettingsIni) && bSaved);
	// Config's Defaults: on.
	SB::SetRangeIndicator(false);
	TestTrue(TEXT("Defaults: turned on"), SB::SetRangeDefault() && SB::RangeIndicator());
	TestFalse(TEXT("Defaults again: no change"), SB::SetRangeDefault());
	// Read back from the settings file (a write empties the options' cache: the next read is the file's).
	SB::SetRangeIndicator(false);
	TestFalse(TEXT("read back: off"), SB::RangeIndicator());
	SB::SetRangeIndicator(true);
	// Config: the check box last in Shortcut Menu Options, on.
	if (FSlateApplication::IsInitialized())
	{
		const TSharedRef<SPersonalUISettingsPage> Page = SNew(SPersonalUISettingsPage).Page(EPersonalUISettingsPage::Config);
		// Plan 51: Autofill Spirit Below's row is gone: after Cooldown Timers.
		const FIntRect* Timers = Page->GetPlaced().Find(TEXT("content:toggle Cooldown Timers"));
		const FIntRect* Range = Page->GetPlaced().Find(TEXT("content:toggle Shortcut Range Indicator"));
		TestTrue(TEXT("Config: Shortcut Range Indicator after Cooldown Timers (32 under its line)"), Timers && Range && Range->Min.Y - Timers->Min.Y == 22 + 10);
		TestTrue(TEXT("Config: on"), Page->GetCheck(TEXT("Shortcut Range Indicator")) && Page->GetCheck(TEXT("Shortcut Range Indicator"))->IsChecked());
	}
	return true;
}

// Pictures (-RenderOffscreen): a row with two spell slots, two wand spell slots, two melee and two missile slots, the first of each pair in
// range and the second out of range, each drawn in its own mode (put together in one picture), against Reference/<step>/ShortcutBars_Range.png.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutRangePicturesTest, "ACE.Personal.UI.ShortcutBars.RangePictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutRangePicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutRangeTests;
	using namespace PersonalUIShortcuts;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutRangePictures"));
	SetSpells();
	SB::SetOpacityLive(100);
	SB::SaveOpacity();
	PersonalUIInterfaceLook::SetBackground(0);
	const FString Out = PictureDir() / TEXT("ShortcutBars");
	const TCHAR* Name = TEXT("ShortcutBars_Range");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const EKind Kinds[] = {EKind::Spell, EKind::Spell, EKind::Wand, EKind::Wand, EKind::Melee, EKind::Melee, EKind::Missile, EKind::Missile};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(900.f, Step), Css(300.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		Desk.SetSaved(SB::MainId, nullptr);
		Desk.SetSaved(SB::AuxId, nullptr);
		SB::SetRows(1);
		SB::SetPage(0, TEXT("picture"));
		for (int32 P = 0; P < Places; ++P)
		{
			SB::Clear(P, TEXT("picture"));
		}
		for (int32 C = 0; C < UE_ARRAY_COUNT(Kinds); ++C)
		{
			const int32 P = PlaceOf(0, C);
			switch (Kinds[C])
			{
			case EKind::Spell: SB::Bind(P, FSlot::MakeSpell(RangeSpell, TEXT("Test Bolt"), 0), TEXT("picture")); break;
			case EKind::Wand: SB::BindWand(P, TEXT("picture")); break;
			default: SB::Bind(P, FSlot::MakeAttack(Kinds[C] == EKind::Missile, HeightMedium), TEXT("picture")); break;
			}
		}
		SB::SetWorldForTests(World(int32(ACECombatMode::Magic), 10.f));
		SB::SyncWindowsForTests();
		PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
		Desk.MoveTo(SB::MainId, FIntPoint(Css(24.f, Step), Css(24.f, Step)));
		PersonalUIWindows::SetPinned(SB::MainId, false);
		const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
		if (!TestTrue(At + TEXT(": the Shortcut Menu is there"), Bar.IsValid()))
		{
			continue;
		}
		const TSharedRef<SWidget> Scene = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		Render(Scene, Screen);
		FPicture Whole = Render(Scene, Screen);
		// Each slot as its own mode draws it: in range (the first of a pair) at 10 m, out of range (the second) at 60 m.
		for (const int32 Mode : {int32(ACECombatMode::Magic), int32(ACECombatMode::Melee), int32(ACECombatMode::Missile)})
		{
			for (const bool bOut : {false, true})
			{
				SB::SetWorldForTests(World(Mode, bOut ? 60.f : 10.f));
				Render(Scene, Screen);
				const FPicture Shot = Render(Scene, Screen);
				for (int32 C = 0; C < UE_ARRAY_COUNT(Kinds); ++C)
				{
					if (ModeOf(Kinds[C]) != Mode || (C % 2 == 1) != bOut)
					{
						continue;
					}
					const TSharedPtr<SPersonalUIShortcutSlot> S = Bar->GetSlot(PlaceOf(0, C));
					if (!TestTrue(FString::Printf(TEXT("%s: slot %d is there and available"), *At, C + 1), S.IsValid() && S->IsReadyLook()))
					{
						continue;
					}
					TestEqual(FString::Printf(TEXT("%s: slot %d %s"), *At, C + 1, bOut ? TEXT("shaded") : TEXT("clear")), SB::IsRangeOutAt(PlaceOf(0, C)), bOut);
					const FIntRect Rc = RectOf(S);
					for (int32 Y = FMath::Max(0, Rc.Min.Y); Y < FMath::Min(Whole.H, Rc.Max.Y); ++Y)
					{
						for (int32 X = FMath::Max(0, Rc.Min.X); X < FMath::Min(Whole.W, Rc.Max.X); ++X)
						{
							Whole.Pixels[Y * Whole.W + X] = Shot.Pixels[Y * Shot.W + X];
						}
					}
				}
			}
		}
		const int32 M = Css(24.f, Step);
		const FIntRect Box = Desk.Rect(SB::MainId);
		const FPicture Client = Crop(Whole, FIntRect(Box.Min - FIntPoint(M, M), Box.Max + FIntPoint(M, M)));
		const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Name);
		TestTrue(At + TEXT(": the picture saved"), SavePng(Base + TEXT(".png"), Client));
		PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Client, Base);
		SB::SetWorldForTests({});
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// Plan 51: Auto Buff and Summon in the macro window, recovery during a run, pictures

// The Function tab (mock-up AutoBuff_Summon_Function_Tab_Sheet): Auto Buff's Casting Items, then Additional Spells and Items 16 under its
// buttons with Add Selected Item, Add Selected Spell and Remove (no default), both in the window as it is; Add Selected Spell only for a
// known spell cast on the character, Add Selected Item only for a usable item with a spell; Spell, Item, Not Carried at a row's right;
// saved with the slot. Summon's Essences (essences only), Autofill Spirit, Autofill Spirit Below; saved with the slot and filled in again.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffOptionsTest, "ACE.Personal.UI.ShortcutBars.AutoBuffOptions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::ETab;
	namespace BS = PersonalUIBuffSequence;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("Slate not initialized: skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBuffOptions"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	BS::SetSpellSourceForTests(&RunSpell);
	FACEWorldObject Selected;
	int32 SelectedSpell = 0;
	PersonalUIItemList::SetSelectionForTests([&Selected](FACEWorldObject& Out) { Out = Selected; return Selected.Guid != 0; });
	PersonalUIItemList::SetSpellSelectionForTests([&SelectedSpell] { return SelectedSpell; });
	ON_SCOPE_EXIT
	{
		PersonalUIItemList::SetSelectionForTests(nullptr);
		PersonalUIItemList::SetSpellSelectionForTests(nullptr);
		SB::SetWorldForTests({});
	};
	SB::FWorld W = EssenceWorld(int32(ACECombatMode::Magic));
	W.KnownSpells = {7101, 16001, 1790};
	W.Inventory.Add(GemItem(Gem));
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(1, 1);
	SB::OpenMacroWindow(Place, TEXT("test"));
	TSharedPtr<SPersonalUIShortcutMacroWindow> Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	if (!TestTrue(TEXT("the window"), Win.IsValid()))
	{
		return false;
	}
	const int32 WindowH = Win->BodyHeightPx();
	Win->ShowTab(ETab::Function, TEXT("test"));
	Win->ChooseFunction(EFunction::BuffSequence);
	auto Y = [&](const TCHAR* Name) { const FIntRect* R = Win->GetPlaced().Find(Name); return R ? R->Min.Y : -1; };
	TestEqual(TEXT("Auto Buff: its name under the row"), Win->GetFunctionText(), FString(TEXT("Auto Buff")));
	TestTrue(TEXT("Additional Spells and Items 16 under Casting Items' buttons, its list 4 under its label"), Y(TEXT("label Additional Spells and Items")) == 360
		&& Y(TEXT("added spells and items")) == 385 && Y(TEXT("casting items")) == 208);
	const TSharedPtr<SPersonalUIItemList> Added = Win->GetAddedList();
	if (!TestTrue(TEXT("the list"), Added.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("its buttons: Add Selected Item, Add Selected Spell, Remove; no Set as Default"), Added->GetButton(TEXT("Add Selected Item")) && Added->GetButton(TEXT("Add Selected Spell"))
		&& Added->GetButton(TEXT("Remove")) && !Added->GetButton(TEXT("Set as Default")));
	const FIntRect ListR = Win->GetPlaced().FindRef(TEXT("added spells and items"));
	const FIntRect SaveR = Win->GetPlaced().FindRef(TEXT("button Save"));
	TestTrue(TEXT("it fits over Save in the window as it is"), ListR.Max.Y <= SaveR.Min.Y && Win->BodyHeightPx() == WindowH);
	// Add Selected Spell: a known spell cast on the character only.
	SelectedSpell = 0;
	TestFalse(TEXT("no spell selected: not available"), Added->CanAddSpell());
	SelectedSpell = 1790;
	TestFalse(TEXT("a known spell not cast on oneself: not available"), Added->CanAddSpell());
	SelectedSpell = 4301;
	TestFalse(TEXT("a self buff not known: not available"), Added->CanAddSpell());
	SelectedSpell = 7101;
	TestTrue(TEXT("a known self buff: added"), Added->CanAddSpell() && Added->AddSelectedSpell() && Added->GetItems().Last().IsSpell() && Added->GetItems().Last().Spell == 7101);
	TestFalse(TEXT("listed once"), Added->CanAddSpell());
	SelectedSpell = 16001;
	TestTrue(TEXT("Impenetrability (cast at the character): added"), Added->AddSelectedSpell());
	// Add Selected Item: a usable item with a spell only.
	Selected = *Find(W, 0x80000010);
	TestFalse(TEXT("a mana stone: not available"), Added->CanAdd());
	Selected = *Find(W, Gem);
	TestTrue(TEXT("the gem: added"), Added->CanAdd() && Added->AddSelected());
	Selected = GemItem(GemAway);
	Added->AddSelected();
	Selected = FACEWorldObject();
	TestEqual(TEXT("four rows; three shown, the rest scroll"), Added->GetRows().Num(), 4);
	// The words at a row's right.
	W.Inventory.RemoveAll([](const FACEWorldObject& O) { return O.Guid == GemAway; });
	SB::SetWorldForTests(W);
	FHitScene Scene(SNew(SPersonalUIScaler)[Win.ToSharedRef()], FIntPoint(900, 1100));
	Scene.Paint();
	const TArray<PersonalUIShortcuts::FListItem>& Rows = Added->GetItems();
	TestTrue(TEXT("Spell, Item, Not Carried"), PersonalUIItemList::AddedWordOf(Rows[0]) == TEXT("Spell") && PersonalUIItemList::AddedWordOf(Rows[2]) == TEXT("Item")
		&& PersonalUIItemList::AddedWordOf(Rows[3]) == TEXT("Not Carried"));
	Added->Select(1);
	TestTrue(TEXT("Remove"), Added->RemoveSelected() && Added->GetItems().Num() == 3);
	TestTrue(TEXT("Save"), Win->Save());
	TestTrue(TEXT("the slot: Auto Buff with its three"), SB::Book().Shown(Place).Kind == EKind::Buffs && SB::Book().Shown(Place).Added.Num() == 3
		&& SB::Book().Shown(Place).Added[0].Spell == 7101 && SB::Book().Shown(Place).Added[1].Guid == Gem);
	// Summon.
	const int32 SummonPlace = PlaceOf(1, 2);
	SB::OpenMacroWindow(SummonPlace, TEXT("test"));
	Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	Win->ShowTab(ETab::Function, TEXT("test"));
	Win->ChooseFunction(EFunction::Summon);
	FHitScene Scene2(SNew(SPersonalUIScaler)[Win.ToSharedRef()], FIntPoint(900, 1100));
	Scene2.Paint();
	TestEqual(TEXT("Summon: its name under the row"), Win->GetFunctionText(), FString(TEXT("Summon")));
	TestTrue(TEXT("Summon: Function Options; no Casting Items, no Additional Spells and Items"), Win->GetPlaced().Contains(TEXT("heading options")) && !Win->GetCastingList() && !Win->GetAddedList() && !Win->GetPlaced().Contains(TEXT("label Casting Items")));
	TestTrue(TEXT("Essences, Autofill Spirit 20 under its buttons, Autofill Spirit Below 40 under that, its track 23 under the label"), Y(TEXT("label Essences")) == 183
		&& Y(TEXT("essences")) == 208 && Y(TEXT("check Autofill Spirit")) == 364 && Y(TEXT("label Autofill Spirit Below")) == 404 && Y(TEXT("slider Autofill Spirit Below")) == 427);
	const TSharedPtr<SPersonalUIItemList> Essences = Win->GetEssenceList();
	TestTrue(TEXT("Essences: Add Selected Item, Set as Default, Remove"), Essences && Essences->GetButton(TEXT("Add Selected Item")) && Essences->GetButton(TEXT("Set as Default"))
		&& !Essences->GetButton(TEXT("Add Selected Spell")));
	Selected = *Find(W, Gem);
	TestFalse(TEXT("the gem is not an essence"), Essences->CanAdd());
	Selected = *Find(W, Essence);
	Essences->AddSelected();
	Selected = *Find(W, Essence2);
	Essences->AddSelected();
	Selected = FACEWorldObject();
	TestTrue(TEXT("Autofill Spirit off and 10 at first"), !Win->GetAutofillDraft() && Win->GetFillBelowDraft() == 10 && FMath::RoundToInt(Win->GetFillBelowSlider()->GetValue()) == 10);
	Scene2.Click(Middle(RectOf(Win->GetAutofillCheck())));
	TestTrue(TEXT("a click: Autofill Spirit on"), Win->GetAutofillDraft() && Win->GetAutofillCheck()->IsChecked());
	// The slider moved ten steps (its keys' step; a drag in the game is the client run's): the number follows, 1 to 49.
	for (int32 I = 0; I < 10; ++I)
	{
		Win->GetFillBelowSlider()->StepBy(1);
	}
	TestEqual(TEXT("ten steps up: 20"), Win->GetFillBelowDraft(), 20);
	for (int32 I = 0; I < 60; ++I)
	{
		Win->GetFillBelowSlider()->StepBy(1);
	}
	TestEqual(TEXT("at its end: 49"), Win->GetFillBelowDraft(), 49);
	for (int32 I = 0; I < 20; ++I)
	{
		Win->GetFillBelowSlider()->StepBy(-1);
	}
	const int32 Below = Win->GetFillBelowDraft();
	TestTrue(TEXT("Save"), Win->Save());
	const FSlot& Summon = SB::Book().Shown(SummonPlace);
	TestTrue(TEXT("the slot: Summon, two essences, Autofill Spirit on, its number"), Summon.Kind == EKind::Summon && Summon.Essences.Num() == 2 && Summon.Essences[0].Guid == Essence
		&& Summon.bAutofill && Summon.FillBelow == Below);
	SB::PickMenu(false, SummonPlace, TEXT("Edit Macro..."), TEXT("test"));
	Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
	TestTrue(TEXT("Edit Macro...: Summon chosen, filled in"), Win && Win->GetTab() == ETab::Function && Win->GetFunction() == TOptional<EFunction>(EFunction::Summon)
		&& Win->GetEssences().Num() == 2 && Win->GetAutofillDraft() && Win->GetFillBelowDraft() == Below);
	SB::CloseMacroWindow(TEXT("test"));
	return true;
}

// Recovery during an Auto Buff run (plan 51): with no recovery slot, mana and stamina act between the spells by the first values, the
// casters from Casting Items; with a Mana Recovery slot whose Autocast is off, by its options; with one on, as before; health not; outside
// a run nothing changes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffRecoveryTest, "ACE.Personal.UI.ShortcutBars.AutoBuffRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffRecoveryTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRecoveryTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBuffRecovery"));
	RecordCalls(F);
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	F.Use.UseOnSelf = [&F](int32 Guid) { F.Calls.Add(FString::Printf(TEXT("kit %08X"), uint32(Guid))); return true; };
	BS::SetSpellSourceForTests(&RecSpell);
	RC::SetSpellNamesForTests(&RecName);
	RC::SetBoostSourceForTests(&TestBoost);
	RC::FFacts Facts = FullFacts();
	RC::SetFactsSourceForTests([&Facts] { return Facts; });
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT
	{
		SB::SetMacroClockForTests({});
		SB::SetWorldForTests({});
	};
	SB::FWorld W = RecoveryWorld();
	W.ConfirmedMode = int32(ACECombatMode::Magic);
	for (FACEWorldObject& O : W.Inventory)
	{
		if (O.Guid == Wand)
		{
			O.CurrentWieldedLocation = ACEEquipMask::Held;
			O.WielderId = Player;
			O.ContainerId = 0;
		}
	}
	W.HeldCaster = Wand;
	SB::SetWorldForTests(W);
	auto Look = [&](double By = 0.6)
	{
		Now += By;
		SB::SetMacroClockForTests(Now);
		SB::SetWorldForTests(W);
		F.Calls.Reset();
		RC::Look(SB::Book(), W, Now);
		RC::Advance(W, Now);
		return F.Joined();
	};
	auto Pct = [&Facts](RC::EVital V, int32 P) { Facts.Current[int32(V)] = P * 10; };
	const int32 Place = PlaceOf(0, 0);
	FSlot Buffs = FSlot::MakeBuffs();
	Buffs.CastingItems.Add(PersonalUIItemList::FromObject(ObjectIn(W, Wand)));
	SB::Bind(Place, Buffs, TEXT("test"));
	// Outside a run, no recovery slot: nothing.
	Pct(RC::EVital::Mana, 20);
	TestEqual(TEXT("no run, no slot: nothing"), Look(), FString());
	// A run under way, between its spells: mana by the first values (30 and 45%): Stamina to Mana (no kit is listed; the run's caster).
	TestTrue(TEXT("a run"), BS::Start(0, Place, {101, 102}, Now) && BS::IsRunning());
	const FString Mana = Look();
	TestEqual(TEXT("mana at 20% during the run: Stamina to Mana"), Mana, FString(TEXT("cast 441")));
	RC::Answer(0, Now);
	Pct(RC::EVital::Mana, 100);
	Pct(RC::EVital::Stamina, 20);
	TestEqual(TEXT("stamina at 20% during the run: Revitalize Self"), Look(), FString(TEXT("cast 431")));
	RC::Answer(0, Now);
	Pct(RC::EVital::Stamina, 100);
	Pct(RC::EVital::Health, 20);
	TestEqual(TEXT("health at 20% during the run: nothing (health does not change)"), Look(), FString());
	Pct(RC::EVital::Health, 100);
	// A Mana Recovery slot with Autocast off: its options (non-combat 10%).
	FSlot ManaSlot = RecoverySlot(RC::EVital::Mana, W, {Wand});
	ManaSlot.Recovery.NonCombat = 10;
	SB::Bind(PlaceOf(2, 0), ManaSlot, TEXT("test"));
	Pct(RC::EVital::Mana, 20);
	TestEqual(TEXT("a slot with Autocast off, under 10%: 20% is not"), Look(), FString());
	Pct(RC::EVital::Mana, 5);
	TestEqual(TEXT("5%: by the slot"), Look(), FString(TEXT("cast 441")));
	RC::Answer(0, Now);
	// With Autocast on: as before (also with no run).
	SB::SetBuffsAutocast(0, PlaceOf(2, 0), true, TEXT("test"));
	BS::Stop(TEXT("test"));
	Pct(RC::EVital::Mana, 5);
	TestEqual(TEXT("Autocast on, no run: as before"), Look(), FString(TEXT("cast 441")));
	return true;
}

// Kill fix (gvbz, 2026-12-13): recovery casts before the buffs do. A run of five with mana and stamina under their Non-Combat Threshold:
// every recovery cast comes before the first buff, none between two buffs (Stamina to Mana drains stamina; Revitalize follows it, not a
// buff). A run begun in a fight uses the Non-Combat Threshold; outside a run the fight's Combat Threshold, as before. A function with nothing
// left to act with ends and the buffs go on.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffRecoveryFirstTest, "ACE.Personal.UI.ShortcutBars.AutoBuffRecoveryFirst",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffRecoveryFirstTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRecoveryTests;
	using namespace PersonalUIShortcuts;
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBuffRecoveryFirst"));
	RecordCalls(F);
	F.Use.SetCombatMode = [&F](int32 Mode) { F.Calls.Add(FString::Printf(TEXT("mode %d"), Mode)); };
	F.Use.UseOnSelf = [&F](int32 Guid) { F.Calls.Add(FString::Printf(TEXT("kit %08X"), uint32(Guid))); return true; };
	BS::SetSpellSourceForTests(&RecSpell);
	RC::SetSpellNamesForTests(&RecName);
	RC::SetBoostSourceForTests(&TestBoost);
	RC::FFacts Facts = FullFacts();
	RC::SetFactsSourceForTests([&Facts] { return Facts; });
	double Now = 1000.0;
	SB::SetMacroClockForTests(Now);
	ON_SCOPE_EXIT
	{
		SB::SetMacroClockForTests({});
		SB::SetWorldForTests({});
	};
	SB::FWorld W = RecoveryWorld();
	W.ConfirmedMode = int32(ACECombatMode::Magic);
	W.KnownSpells.Append({103, 104, 105});
	for (FACEWorldObject& O : W.Inventory)
	{
		if (O.Guid == Wand)
		{
			O.CurrentWieldedLocation = ACEEquipMask::Held;
			O.WielderId = Player;
			O.ContainerId = 0;
		}
	}
	W.HeldCaster = Wand;
	SB::SetWorldForTests(W);
	const int32 Place = PlaceOf(0, 0);
	FSlot Buffs = FSlot::MakeBuffs();
	Buffs.CastingItems.Add(PersonalUIItemList::FromObject(ObjectIn(W, Wand)));
	SB::Bind(Place, Buffs, TEXT("test"));
	auto Pct = [&Facts](RC::EVital V, int32 P) { Facts.Current[int32(V)] = P * 10; };
	auto Add = [&Facts](RC::EVital V, int32 P) { Facts.Current[int32(V)] = FMath::Clamp(Facts.Current[int32(V)] + P * 10, 0, 1000); };
	// The frames of a run: each sends what it sends; the server answers at once. Stamina to Mana: mana +30%, stamina -10%; Revitalize:
	// stamina +30%, mana -5%.
	TArray<FString> Order;
	auto Run = [&]
	{
		Order.Reset();
		TestTrue(TEXT("a run of five"), BS::Start(0, Place, {101, 102, 103, 104, 105}, Now) && BS::IsRunning());
		for (int32 I = 0; I < 400 && (BS::IsRunning() || RC::IsBusy()); ++I)
		{
			Now += .05;
			SB::SetMacroClockForTests(Now);
			SB::SetWorldForTests(W);
			F.Calls.Reset();
			// As the Shortcut Menu's pass: recovery's paced look, its action's answers, then the run.
			RC::Look(SB::Book(), W, Now);
			if (RC::IsBusy())
			{
				RC::Advance(W, Now);
			}
			if (BS::IsRunning())
			{
				BS::Advance(W, Now);
			}
			const TArray<FString> Sent = F.Calls;
			for (const FString& C : Sent)
			{
				Order.Add(C);
				if (C == TEXT("cast 441"))
				{
					Add(RC::EVital::Mana, 30);
					Add(RC::EVital::Stamina, -10);
					RC::Answer(0, Now);
				}
				else if (C == TEXT("cast 431"))
				{
					Add(RC::EVital::Stamina, 30);
					Add(RC::EVital::Mana, -5);
					RC::Answer(0, Now);
				}
				else if (C.StartsWith(TEXT("cast 10")))
				{
					BS::Answer(0, Now);
				}
			}
		}
		return FString::Join(Order, TEXT(", "));
	};

	// No recovery slot (the first values: stamina 45%, mana 45% out of a fight). Mana at 20%, stamina at 50%: Stamina to Mana takes stamina
	// under 45%, so Revitalize comes next; both before the first buff, none between two buffs.
	Pct(RC::EVital::Mana, 20);
	Pct(RC::EVital::Stamina, 50);
	TestEqual(TEXT("recovery first, then the five buffs"), Run(),
		FString(TEXT("cast 441, cast 431, cast 101, cast 102, cast 103, cast 104, cast 105")));
	TestTrue(TEXT("each over its threshold before the first buff"), !RC::IsUnder(Facts, RC::EVital::Mana, 45) && !RC::IsUnder(Facts, RC::EVital::Stamina, 45));

	// A run begun in a fight: the Non-Combat Threshold (mana 45%), not the fight's (30%). Outside a run, as before: the fight's.
	FSlot ManaSlot = RecoverySlot(RC::EVital::Mana, W, {Wand});
	SB::Bind(PlaceOf(2, 0), ManaSlot, TEXT("test"));
	SB::SetBuffsAutocast(0, PlaceOf(2, 0), true, TEXT("test"));
	Facts.bFight = true;
	Pct(RC::EVital::Mana, 40);
	Pct(RC::EVital::Stamina, 100);
	TestFalse(TEXT("outside a run, in a fight, 40% is over the Combat Threshold"), RC::NeedsAuto(SB::Book().At(0, PlaceOf(2, 0)), RC::EVital::Mana, Facts));
	F.Calls.Reset();
	RC::Look(SB::Book(), W, Now, true);
	TestTrue(TEXT("outside a run, in a fight: nothing"), F.Calls.IsEmpty() && !RC::IsBusy());
	TestEqual(TEXT("a run in a fight: Stamina to Mana first, by the Non-Combat Threshold"), Run(),
		FString(TEXT("cast 441, cast 101, cast 102, cast 103, cast 104, cast 105")));
	Facts.bFight = false;
	Pct(RC::EVital::Mana, 40);
	F.Calls.Reset();
	Now += 1.0;
	RC::Look(SB::Book(), W, Now, true);
	TestEqual(TEXT("outside a run, no fight: by the Non-Combat Threshold, as before"), F.Joined(), FString(TEXT("cast 441")));
	RC::Answer(0, Now);
	Pct(RC::EVital::Mana, 100);
	SB::SetBuffsAutocast(0, PlaceOf(2, 0), false, TEXT("test"));
	SB::Clear(PlaceOf(2, 0), TEXT("test"));

	// Nothing left to act with: stamina at 10%, Revitalize not known, no stamina kit or food listed. That function ends; the buffs go on.
	W.KnownSpells.Remove(431);
	Pct(RC::EVital::Stamina, 10);
	const int32 Warnings = RC::NumWarnings();
	TestEqual(TEXT("nothing to act with: the buffs go on"), Run(), FString(TEXT("cast 101, cast 102, cast 103, cast 104, cast 105")));
	TestTrue(TEXT("and its notice shown"), RC::NumWarnings() > Warnings);
	return true;
}

// Pictures at every test step (-RenderOffscreen): Auto Buff's and Summon's options, the Shortcut Menu with an Auto Buff slot (Autocast on),
// a Summon slot (Autocast and Autofill Spirit, its uses), one at 0 uses and one with no essence, and the right-click menus of Summon and
// Auto Buff. Written to Saved/Automation/PersonalUI/AutoBuffSummon/<step>/.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsAutoBuffSummonPicturesTest, "ACE.Personal.UI.ShortcutBars.AutoBuffSummonPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsAutoBuffSummonPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIShortcutBarsTests;
	using namespace PersonalUIShortcuts;
	using PersonalUIShortcutMacro::EFunction;
	using PersonalUIShortcutMacro::ETab;
	namespace BS = PersonalUIBuffSequence;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarsFixture F(TEXT("PersonalUIShortcutBarsAutoBuffSummonPictures"));
	PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll) { return TestIcons(bAll); });
	BS::SetSpellSourceForTests(&RunSpell);
	static TArray<TUniquePtr<FSlateColorBrush>> Flat;
	if (Flat.IsEmpty())
	{
		for (int32 I = 0; I < 8; ++I)
		{
			Flat.Add(MakeUnique<FSlateColorBrush>(FLinearColor::MakeFromHSV8(uint8(I * 32), 140, 170)));
		}
	}
	FPersonalUIBackpackArt Art;
	Art.Item = [](const FPersonalUIBackpackItem& Item)
	{
		FPersonalUIBackpackIcons I;
		I.Icon = Item.IconId ? Flat[uint32(Item.IconId) % 8].Get() : nullptr;
		return I;
	};
	PersonalUIBackpack::SetArtForTests(&Art);
	PersonalUIBuffSequence::SetIconForTests(0x06000105);
	FACEWorldObject Selected;
	int32 SelectedSpell = 0;
	PersonalUIItemList::SetSelectionForTests([&Selected](FACEWorldObject& Out) { Out = Selected; return Selected.Guid != 0; });
	PersonalUIItemList::SetSpellSelectionForTests([&SelectedSpell] { return SelectedSpell; });
	ON_SCOPE_EXIT
	{
		PersonalUIBackpack::SetArtForTests(nullptr);
		PersonalUIBuffSequence::SetIconForTests(0);
		PersonalUIItemList::SetSelectionForTests(nullptr);
		PersonalUIItemList::SetSpellSelectionForTests(nullptr);
		SB::SetWorldForTests({});
	};
	const FString Out = PictureDir() / TEXT("AutoBuffSummon");
	SB::FWorld World = EssenceWorld(int32(ACECombatMode::Magic));
	World.KnownSpells = {7101, 16001};
	World.HeldCaster = 0x80000500;
	World.Inventory.Add(GemItem(Gem));
	World.Inventory.Add(Item(0x80000500, TEXT("Wand"), 2472, 1, ACEItemType::Caster));
	World.Inventory.Add(Item(0x80000501, TEXT("Orb"), 2366, 1, ACEItemType::Caster));
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(24.f, Step);
		SB::SetWorldForTests(World);
		SB::SetCharacterForTests(Server, Player + 51);
		for (int32 P = 0; P < Places; ++P)
		{
			SB::Clear(P, TEXT("picture"));
		}
		auto Window = [&](const TCHAR* Name, TFunction<void(SPersonalUIShortcutMacroWindow&)> Setup)
		{
			SB::OpenMacroWindow(PlaceOf(2, 5), TEXT("picture"));
			const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
			if (!TestTrue(At + TEXT(": the window ") + Name, W.IsValid()))
			{
				return;
			}
			Setup(*W);
			const FIntPoint Screen(Css(700.f, Step), Css(750.f, Step));
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(M), PersonalUIScale::Units(M), 0.f, 0.f)[SNew(SPersonalUIScaler)[W.ToSharedRef()]];
			Render(Scene, Screen);
			const FPicture Picture = Render(Scene, Screen);
			const FIntRect R = RectOf(W);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, FIntRect(R.Min - FIntPoint(M, M), R.Max + FIntPoint(M, M))));
			TestEqual(At + TEXT(": ") + Name + TEXT(": one height"), R.Height(), Css(PersonalUIShortcutMacro::BodyHeightCss, Step) + 2 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step));
			SB::CloseMacroWindow(TEXT("picture"));
		};
		Window(TEXT("AutoBuffSummon_Function_AutoBuff"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.ChooseFunction(EFunction::BuffSequence);
			for (const int32 G : {int32(0x80000500), int32(0x80000501)})
			{
				Selected = *Find(World, G);
				W.GetCastingList()->AddSelected();
			}
			Selected = *Find(World, Gem);
			W.GetAddedList()->AddSelected();
			Selected = GemItem(GemAway);
			W.GetAddedList()->AddSelected();
			SelectedSpell = 7101;
			W.GetAddedList()->AddSelectedSpell();
			Selected = FACEWorldObject();
			SelectedSpell = 0;
			W.GetCastingList()->Select(0);
			W.GetAddedList()->Select(0);
		});
		// Summon's options as its slot's Edit Macro... opens them: two essences, Autofill Spirit on, 10.
		BindSummon(0, PlaceOf(2, 5), World, {Essence, Essence2});
		SB::SetEssenceRow(0, PlaceOf(2, 5), false, true, TEXT("picture"));
		Window(TEXT("AutoBuffSummon_Function_Summon"), [&](SPersonalUIShortcutMacroWindow& W)
		{
			W.ShowTab(ETab::Function, TEXT("picture"));
			W.GetEssenceList()->Select(0);
		});
		SB::Clear(PlaceOf(2, 5), TEXT("picture"));
		// The Shortcut Menu: Auto Buff (Autocast on), Summon (Autocast and Autofill Spirit), Summon at 0 uses, Summon with no essence.
		const FIntPoint Screen(Css(1300.f, Step), Css(600.f, Step));
		Desk.SetScreen(Screen, Step);
		Desk.Options = FPersonalUIDeskOptions();
		for (const int32 MenuOn : {-1, 1, 0})
		{
			PersonalUIWindows::CloseAll();
			Desk.SetSaved(SB::MainId, nullptr);
			Desk.SetSaved(SB::AuxId, nullptr);
			SB::SetRows(1);
			SB::SetPage(0, TEXT("picture"));
			SB::FWorld W2 = World;
			W2.Inventory.Add(Item(0x80000402, TEXT("Moderate Light Essence"), 48974));
			W2.Inventory.Last().CooldownId = PersonalUIShortcutAuto::EssenceCooldown;
			W2.Inventory.Last().Structure = 0;
			W2.Inventory.Last().MaxStructure = 50;
			SB::SetWorldForTests(W2);
			SB::Bind(PlaceOf(0, 0), FSlot::MakeBuffs(), TEXT("picture"));
			SB::SetBuffsAutocast(0, PlaceOf(0, 0), true, TEXT("picture"));
			BindSummon(0, PlaceOf(0, 1), W2, {Essence, Essence2});
			SB::SetEssenceRow(0, PlaceOf(0, 1), true, true, TEXT("picture"));
			SB::SetEssenceRow(0, PlaceOf(0, 1), false, true, TEXT("picture"));
			BindSummon(0, PlaceOf(0, 2), W2, {int32(0x80000402)});
			SB::Bind(PlaceOf(0, 3), FSlot::MakeSummon(), TEXT("picture"));
			SB::SetWorldForTests(W2);
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[DeskRoot()];
			SB::SetMenuScale(100, TEXT("picture"));
			SB::SyncWindowsForTests();
			PersonalUIWindows::Close(SB::AuxId, TEXT("picture"));
			Desk.MoveTo(SB::MainId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			PersonalUIWindows::SetPinned(SB::MainId, false);
			const TSharedPtr<SPersonalUIShortcutBar> Bar = BarOf(SB::MainId);
			if (!TestTrue(At + TEXT(": the Shortcut Menu"), Bar.IsValid()))
			{
				continue;
			}
			Render(Scene, Screen);
			FIntRect WindowRect = Desk.Rect(SB::MainId);
			WindowRect = FIntRect(WindowRect.Min + Bar->GetLayout().Box.Min, WindowRect.Min + Bar->GetLayout().Box.Max);
			FIntRect Area(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
			if (MenuOn >= 0)
			{
				const FIntRect SlotRect = RectOf(Bar->GetSlot(PlaceOf(0, MenuOn)));
				Bar->OpenMenu(PlaceOf(0, MenuOn), FVector2D(SlotRect.Min.X + Css(20.f, Step), SlotRect.Max.Y + Css(6.f, Step)));
				Render(Scene, Screen);
				if (const TSharedPtr<SWidget> Menu = Bar->GetMenu(); TestTrue(At + TEXT(": the slot's menu is open"), Menu.IsValid()))
				{
					const FIntRect MenuRect = RectOf(Menu);
					Area.Max = FIntPoint(FMath::Max(Area.Max.X, MenuRect.Max.X + M), FMath::Max(Area.Max.Y, MenuRect.Max.Y + M));
				}
			}
			const FPicture Picture = Render(Scene, Screen);
			TestTrue(At + TEXT(": Summon's marks, its uses; the one at 0 uses not available"), SB::EssenceMarksAt(PlaceOf(0, 1)).bFill && SB::UsesShownAt(PlaceOf(0, 1)) == 20
				&& SB::UsesShownAt(PlaceOf(0, 2)) == 0 && !SB::Ready(SB::Book().Shown(PlaceOf(0, 2))).bReady);
			const TCHAR* Name = MenuOn == 1 ? TEXT("AutoBuffSummon_Menu_Summon") : MenuOn == 0 ? TEXT("AutoBuffSummon_Menu_AutoBuff") : TEXT("AutoBuffSummon_Slots");
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, Area));
			if (TSharedPtr<SPersonalUIPopupAnchor> A = Bar->GetAnchor())
			{
				A->Close();
			}
		}
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

// Auto Buff fixes (2026-12-13): the item list piece (Casting Items, Recovery Items, Essences, Additional Spells and Items) holds its three
// rows whole at every step: with three rows no scrollbar, with four the bar; its box as high as its rows when they round taller than it
// (80%: box 77, rows 3 x 26), and nothing under it moved. With the buttons under the box and at its right.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutBarsItemListRowsTest, "ACE.Personal.UI.ShortcutBars.ItemListRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutBarsItemListRowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemList;
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	auto Items = [](int32 Count)
	{
		TArray<PersonalUIShortcuts::FListItem> Out;
		for (int32 I = 0; I < Count; ++I)
		{
			PersonalUIShortcuts::FListItem Item;
			Item.Guid = 0x80000700 + I;
			Item.Name = FString::Printf(TEXT("Item %d"), I + 1);
			Out.Add(Item);
		}
		return Out;
	};
	for (const int32 Step : {80, 90, 100, 110, 120})
	{
		PersonalUIScale::SetTestStep(Step);
		const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
		for (const bool bRight : {false, true})
		{
			const FString At = FString::Printf(TEXT("%d%%%s: "), Step, bRight ? TEXT(", buttons at the right") : TEXT(""));
			for (const int32 Count : {3, 4})
			{
				TSharedRef<SPersonalUIItemList> L = SNew(SPersonalUIItemList).Items(Items(Count)).WidthCss(572).bButtonsRight(bRight).bDefault(!bRight);
				L->SlatePrepass(1.f);
				const TSharedPtr<SPersonalUIScrollBox> Box = L->GetScrollBox();
				if (!TestTrue(At + TEXT("the scroll box"), Box.IsValid() && Box->IsMeasured()))
				{
					continue;
				}
				const FIntRect BoxRect = L->GetPlaced().FindRef(TEXT("list box"));
				TestEqual(At + FString::Printf(TEXT("%d rows: the box shows its height"), Count), Box->ViewPx(), BoxRect.Height());
				TestTrue(At + FString::Printf(TEXT("%d rows: the box holds three rows whole"), Count), BoxRect.Height() >= 3 * RowPx
					&& BoxRect.Height() == FMath::Max(PersonalUISizes::CssPx(BoxCss, Step), 3 * RowPx));
				if (Count == 3)
				{
					TestFalse(At + TEXT("three rows: no scrollbar"), Box->IsNeeded());
				}
				else
				{
					TestTrue(At + TEXT("four rows: the scrollbar"), Box->IsNeeded());
				}
				if (!bRight)
				{
					TestEqual(At + TEXT("the buttons where they were"), L->GetPlaced().FindRef(TEXT("button Add Selected Item")).Min.Y, PersonalUISizes::CssPx(BoxCss + GapCss, Step));
				}
			}
		}
	}
	return true;
}

#endif
