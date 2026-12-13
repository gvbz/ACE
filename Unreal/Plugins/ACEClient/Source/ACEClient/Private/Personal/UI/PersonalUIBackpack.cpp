#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIBackpackBlink.h"
#include "Personal/UI/PersonalUIBackpackRig.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACECharacterAppearanceComponent.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "Mods/ACEActionDeckSubsystem.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "UI/ACEUIGameplayBinder.h"
#include "ACETypes.h"
#include "UI/ACEUIResourceResolver.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "Dat/ACEDatTextureResolver.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Personal/UI/PersonalUIStyle.h"

namespace PersonalUIBackpack
{
namespace
{
	/** How often the inventory is read while a page is open. */
	constexpr double ReadEvery = 0.2;
	/** A pack missing from the column is dropped from the saved open packs only this long after entering the world. */
	constexpr double SettleSeconds = 8.0;

	struct FBrushEntry
	{
		FSlateBrush Brush;
		TStrongObjectPtr<UTexture2D> Texture;
	};

	struct FModel
	{
		PersonalUIBackpackRig::FRig Rig;
		FSlateBrush Brush;
		uint32 AppliedHash = 0;
		bool bHasPicture = false;
		/** Captures again a few times after a change: newly streamed render resources can leave a stale first picture. */
		double RecaptureUntil = 0.0;
		double NextCapture = 0.0;
		/** Automation build 1: the materials of the blinking item's parts while its blink runs (PersonalUIBackpackBlink). */
		PersonalUIBackpackBlink::FPartShade Shade;
	};

	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		/** Tests: the live inventory from here instead of the client. */
		TFunction<bool(FPersonalUIBackpackSnapshot&)> LiveForTests;
		TArray<TWeakPtr<SPersonalUIBackpackPage>> Pages;
		FPersonalUIBackpackSnapshot Snapshot;
		/** After-merge build 1: grows with every new snapshot (what is worked out from it is kept until it changes). */
		uint64 SnapshotRevision = 0;
		FOpenPacks Open;
		bool bLoaded = false;
		FString TestSavePath;
		bool bTestSnapshot = false;
		bool bEmptyPagesForTests = false;
		TOptional<FPersonalUIBackpackArt> TestArt;
		double NextRead = 0.0;
		double InWorldSince = -1.0;
		TMap<FString, TSharedPtr<FBrushEntry>> Brushes;
		FModel Model;
		int32 LastPages = 0;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void EnsureLoaded()
	{
		FState& S = State();
		if (!S.bLoaded)
		{
			S.bLoaded = true;
			S.Open.Load(SavePath());
		}
	}

	UACEClientSubsystem* Client()
	{
		const FState& S = State();
		return S.ClientSource ? S.ClientSource() : nullptr;
	}

	UACEUIResourceResolver* Resolver()
	{
		UACEClientSubsystem* C = Client();
		return C ? C->GetUIResourceResolver() : nullptr;
	}

	const FSlateBrush* BrushFor(const FString& Key, TFunctionRef<UTexture2D*()> Make)
	{
		FState& S = State();
		if (const TSharedPtr<FBrushEntry>* Found = S.Brushes.Find(Key))
		{
			return (*Found)->Texture ? &(*Found)->Brush : nullptr;
		}
		const TSharedPtr<FBrushEntry> Entry = MakeShared<FBrushEntry>();
		if (UTexture2D* Texture = Make())
		{
			Entry->Texture.Reset(Texture);
			Entry->Brush.SetResourceObject(Texture);
			Entry->Brush.DrawAs = ESlateBrushDrawType::Image;
			Entry->Brush.Tiling = ESlateBrushTileType::NoTile;
			Entry->Brush.ImageSize = FVector2D(32.f, 32.f);
		}
		S.Brushes.Add(Key, Entry);
		return Entry->Texture ? &Entry->Brush : nullptr;
	}

	FPersonalUIBackpackIcons ItemIcons(UACEUIResourceResolver* R, const FPersonalUIBackpackItem& Item)
	{
		FPersonalUIBackpackIcons Out;
		if (!R || Item.Guid == 0)
		{
			return Out;
		}
		// As the retail panel (UACEUIGameplayBinder::SetItemSlotBackground and SetItemSlotForeground): the underlay for the
		// item's type, then the icon with its overlay, its effects and its wear.
		Out.Under = BrushFor(FString::Printf(TEXT("u%d_%d"), Item.ItemType, Item.UnderlayId),
			[R, &Item] { return R->ResolveItemBackground(uint32(Item.ItemType), uint32(Item.UnderlayId)); });
		// Server windows run 2: an offered item with retail's offered overlay (SetItemSlotForeground's bOffered).
		Out.Icon = BrushFor(FString::Printf(TEXT("i%d_%d_%d_%d_%d_%d"), Item.IconId, Item.OverlayId, Item.Effects, Item.Structure, Item.MaxStructure, Item.bOffered ? 1 : 0),
			[R, &Item] { return R->ResolveItemForeground(uint32(Item.IconId), uint32(Item.OverlayId), uint32(Item.Effects), Item.bOffered, Item.Structure, Item.MaxStructure); });
		return Out;
	}

	const FSlateBrush* EmptyPlaceIcon(UACEUIResourceResolver* R, int32 Place)
	{
		if (!R || !Places().IsValidIndex(Place))
		{
			return nullptr;
		}
		const uint32 Did = Places()[Place].EmptyIconDid;
		return BrushFor(FString::Printf(TEXT("d%u"), Did), [R, Did] { return R->ResolveIconTexture(Did); });
	}

	/**
	 * 2026-11-28: the main pack's own symbol (Data/Personal/UI/Icons/mainpack_closed.png, mainpack_open.png: 32 by 32 with alpha, one
	 * size for every step), made into a texture as the game makes its item icons (FACEDatTextureResolver::CreateTransientRgbaUiIcon).
	 */
	UTexture2D* LoadMainPackIcon(bool bOpen)
	{
		const FString Path = FPersonalUIStyle::DataDir() / TEXT("Icons") / (bOpen ? TEXT("mainpack_open.png") : TEXT("mainpack_closed.png"));
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			UE_LOG(LogTemp, Warning, TEXT("PersonalUI: Backpack: the main pack's picture is missing: %s"), *Path);
			return nullptr;
		}
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || Decoder->GetWidth() != 32 || Decoder->GetHeight() != 32
			|| !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw) || Raw.Num() != 32 * 32 * 4)
		{
			UE_LOG(LogTemp, Warning, TEXT("PersonalUI: Backpack: the main pack's picture is not a 32 by 32 PNG: %s"), *Path);
			return nullptr;
		}
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(32 * 32);
		FMemory::Memcpy(Pixels.GetData(), Raw.GetData(), Raw.Num());
		return FACEDatTextureResolver::CreateTransientRgbaUiIcon(32, 32, Pixels);
	}

	FPersonalUIBackpackIcons MainPackIcons(UACEUIResourceResolver* R, bool bOpen)
	{
		FPersonalUIBackpackIcons Out;
		if (!R)
		{
			return Out;
		}
		// 2026-11-28: drawn exactly as a side pack's icon: the game's pack ground (as ItemIcons gives a pack, ItemType Container with no
		// underlay), the main pack's own symbol over it, closed or open with its block.
		Out.Under = BrushFor(FString::Printf(TEXT("u%d_%d"), int32(ACEItemType::Container), 0), [R] { return R->ResolveItemBackground(uint32(ACEItemType::Container), 0); });
		Out.Icon = BrushFor(bOpen ? TEXT("mainpack_open") : TEXT("mainpack_closed"), [bOpen] { return LoadMainPackIcon(bOpen); });
		return Out;
	}

}

FPersonalUIBackpackArt MakeArt(TFunction<UACEUIResourceResolver*()> Source)
{
	FPersonalUIBackpackArt Art;
	Art.Item = [Source](const FPersonalUIBackpackItem& Item) { return ItemIcons(Source(), Item); };
	Art.EmptyPlace = [Source](int32 Place) { return EmptyPlaceIcon(Source(), Place); };
	Art.MainPack = [Source](bool bOpen) { return MainPackIcons(Source(), bOpen); };
	Art.EmptyPack = [Source]() -> const FSlateBrush*
	{
		UACEUIResourceResolver* R = Source();
		const uint32 Did = EmptyPackIconDid;
		return R ? BrushFor(FString::Printf(TEXT("d%u"), Did), [R, Did] { return R->ResolveIconTexture(Did); }) : nullptr;
	};
	return Art;
}

namespace
{
	const FSlateBrush* ModelBrush()
	{
		const FModel& Model = State().Model;
		return Model.bHasPicture && Model.Rig.GetTarget() ? &Model.Brush : nullptr;
	}

	FPersonalUIBackpackArt GameArt()
	{
		FPersonalUIBackpackArt Art = MakeArt([] { return Resolver(); });
		Art.Model = [] { return ModelBrush(); };
		return Art;
	}

	TArray<int32> OpenIds()
	{
		return State().Open.Blocks(State().Snapshot);
	}

	void ShowAll()
	{
		// Stage D4: the pack windows show the same snapshot.
		PersonalUIPackWindows::ShowAll();
		FState& S = State();
		const TArray<int32> Open = OpenIds();
		for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
		{
			Page->Show(S.Snapshot, Open);
		}
	}

	// --- The character model ------------------------------------------------------------------------------------------------

	void ReleaseRig()
	{
		FModel& Model = State().Model;
		// Automation build 1: a running blink ends with the rig.
		PersonalUIBackpackBlink::Stop();
		Model.Shade.Restore();
		Model.Rig.Release();
		Model.Brush = FSlateBrush();
		Model.AppliedHash = 0;
		Model.bHasPicture = false;
		Model.RecaptureUntil = Model.NextCapture = 0.0;
	}

	/** Puts the character on the rig again (what it wears changed). False when it cannot be drawn now. */
	bool ApplyModel(UACEClientSubsystem* C)
	{
		FModel& Model = State().Model;
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
		FACEWorldObject Player;
		if (!Session || !GI || !R || !Session->GetWorldObject(Session->GetPlayerGuid(), Player) || Player.SetupId == 0 || !Model.Rig.Ensure(GI->GetWorld()))
		{
			return false;
		}
		// Automation build 1: a running blink ends before the parts get the new character's materials.
		PersonalUIBackpackBlink::Stop();
		// The retail paper doll's look, its pose for the heritage, the camera fitted to the figure (PersonalUIBackpackRig).
		if (!Model.Rig.Apply(Player, R->ResolvePaperDollAnimation(Session->GetPlayerVitals().HeritageGroup)))
		{
			return false;
		}
		if (Model.Brush.GetResourceObject() != Model.Rig.GetTarget())
		{
			Model.Brush = FSlateBrush();
			Model.Brush.SetResourceObject(Model.Rig.GetTarget());
			Model.Brush.DrawAs = ESlateBrushDrawType::Image;
			Model.Brush.ImageSize = FVector2D(float(PersonalUIBackpackRig::TargetW), float(PersonalUIBackpackRig::TargetH));
		}
		Model.bHasPicture = true;
		const double Now = FPlatformTime::Seconds();
		Model.RecaptureUntil = Now + 2.0;
		Model.NextCapture = Now + 0.25;
		return true;
	}

	void UpdateModel(UACEClientSubsystem* C, bool bShowing)
	{
		FState& S = State();
		FModel& Model = S.Model;
		if (!bShowing || !S.Snapshot.bValid)
		{
			return;
		}
		UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		if (Model.AppliedHash != S.Snapshot.ModelHash || !Model.Rig.IsIn(GI ? GI->GetWorld() : nullptr))
		{
			if (ApplyModel(C))
			{
				Model.AppliedHash = S.Snapshot.ModelHash;
				for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
				{
					Page->NoteModelChanged();
				}
				const PersonalUIBackpackRig::FFit& Fit = Model.Rig.GetFit();
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack model drawn for '%s' (camera %.0f,%.0f,%.0f%s)"), *S.Snapshot.Character,
					Fit.Camera.X, Fit.Camera.Y, Fit.Camera.Z, Fit.bWidthLimited ? TEXT(", limited by its width") : TEXT(""));
			}
			return;
		}
		const double Now = FPlatformTime::Seconds();
		if (Now < Model.RecaptureUntil && Now >= Model.NextCapture)
		{
			Model.NextCapture = Now + 0.25;
			Model.Rig.CaptureAgain();
		}
	}

	/** Automation build 1: a look of the blink on the rig's figure, and the model drawn again for it (only then). */
	void ShowBlink(TConstArrayView<int32> Parts, PersonalUIBackpackBlink::EPhase Phase)
	{
		FModel& Model = State().Model;
		if (!Model.bHasPicture || !Model.Rig.GetActor())
		{
			Model.Shade.Restore();
			return;
		}
		Model.Shade.Show(Model.Rig.GetActor(), Parts, Phase);
		Model.Rig.CaptureAgain();
		for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
		{
			Page->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}

	/** The center of a page's piece in desktop pixels (where a drag from it or onto it is), or unset. */
	TOptional<FVector2D> CenterOf(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return TOptional<FVector2D>();
		}
		const FGeometry& G = Widget->GetPaintSpaceGeometry();
		return FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
	}

	/**
	 * A piece of the page from the console's words at Args[At]: slot <n> <slot> (a slot of the nth pack's open block), pack <n>
	 * (the nth pack of the column), place <Name> (an equipment place), model. Advances At past the words.
	 */
	TOptional<FVector2D> PieceFromArgs(const TArray<FString>& Args, int32& At, FString& Said)
	{
		const TArray<TSharedRef<SPersonalUIBackpackPage>> Live = Pages();
		if (Live.Num() == 0 || !Args.IsValidIndex(At))
		{
			return TOptional<FVector2D>();
		}
		const TSharedRef<SPersonalUIBackpackPage> Page = Live[0];
		const FPersonalUIBackpackSnapshot& Snap = Current();
		const FString Word = Args[At++].ToLower();
		if (Word == TEXT("slot") && Args.IsValidIndex(At + 1))
		{
			const int32 N = FCString::Atoi(*Args[At++]) - 1, Slot = FCString::Atoi(*Args[At++]) - 1;
			Said = FString::Printf(TEXT("slot %d of pack %d"), Slot + 1, N + 1);
			return Snap.Packs.IsValidIndex(N) ? CenterOf(Page->GetBlockSlot(Snap.Packs[N].Guid, Slot)) : TOptional<FVector2D>();
		}
		if (Word == TEXT("pack") && Args.IsValidIndex(At))
		{
			const int32 N = FCString::Atoi(*Args[At++]) - 1;
			Said = FString::Printf(TEXT("pack %d"), N + 1);
			return CenterOf(Page->GetPackSlot(N));
		}
		if (Word == TEXT("place") && Args.IsValidIndex(At))
		{
			Said = FString::Printf(TEXT("place %s"), *Args[At]);
			return CenterOf(Page->GetPlace(FindPlace(*Args[At++])));
		}
		if (Word == TEXT("model"))
		{
			Said = TEXT("the model");
			return CenterOf(Page->GetModelBox());
		}
		// Stage D5 1b: a place of the packs column (1: the main backpack; past the packs: an empty place), and a point on screen.
		if (Word == TEXT("column") && Args.IsValidIndex(At))
		{
			const int32 N = FCString::Atoi(*Args[At++]) - 1;
			Said = FString::Printf(TEXT("place %d of the packs column"), N + 1);
			return CenterOf(Page->GetColumnPlace(N));
		}
		if (Word == TEXT("at") && Args.IsValidIndex(At + 1))
		{
			const FVector2D Point(FCString::Atof(*Args[At]), FCString::Atof(*Args[At + 1]));
			At += 2;
			Said = FString::Printf(TEXT("the point %.0f,%.0f"), Point.X, Point.Y);
			return Point;
		}
		// Stage D5 1c: an item named by its id (item <hex id>, retaildrag only): the drag starts at the pointer.
		if (Word == TEXT("item") && Args.IsValidIndex(At))
		{
			Said = FString::Printf(TEXT("item %s"), *Args[At++]);
			return FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : FVector2D(1.0, 1.0);
		}
		// Stage D3 1b: a retail element by name (InventoryButton: the toolbar's backpack button).
		if (Word == TEXT("retail") && Args.IsValidIndex(At))
		{
			Said = FString::Printf(TEXT("retail's %s"), *Args[At]);
			UACEClientSubsystem* C = Client();
			const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
			AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
			FVector2D Point;
			if (FPersonalNewInterface::RetailElementCenter(PC ? PC->GetActionDeckBinder() : nullptr, Args[At++], Point))
			{
				return Point;
			}
			return TOptional<FVector2D>();
		}
		return TOptional<FVector2D>();
	}

	UACEUIGameplayBinder* GameBinder()
	{
		UACEClientSubsystem* C = Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
		return PC ? PC->GetActionDeckBinder() : nullptr;
	}

	/** The item at a piece (a pack slot or an equipment place), or 0. */
	int32 ItemFromArgs(const TArray<FString>& Args, int32& At)
	{
		const FPersonalUIBackpackSnapshot& Snap = Current();
		if (!Args.IsValidIndex(At))
		{
			return 0;
		}
		const FString Word = Args[At++].ToLower();
		if (Word == TEXT("slot") && Args.IsValidIndex(At + 1))
		{
			const int32 N = FCString::Atoi(*Args[At++]) - 1, Slot = FCString::Atoi(*Args[At++]) - 1;
			return Snap.Packs.IsValidIndex(N) && Snap.Packs[N].Items.IsValidIndex(Slot) ? Snap.Packs[N].Items[Slot].Guid : 0;
		}
		if (Word == TEXT("place") && Args.IsValidIndex(At))
		{
			const int32 Place = FindPlace(*Args[At++]);
			return Snap.Worn.IsValidIndex(Place) ? Snap.Worn[Place].Guid : 0;
		}
		// Stage D5 1c: any item the client knows by its id (an item in an open chest, for retaildrag).
		if (Word == TEXT("item") && Args.IsValidIndex(At))
		{
			return int32(uint32(FCString::Strtoui64(*Args[At++], nullptr, 16)));
		}
		return 0;
	}

	/** The inventory as one log line per pack and the worn items (before and after a test run). */
	void LogInventory()
	{
		const FPersonalUIBackpackSnapshot& Snap = Current();
		for (const FPersonalUIBackpackPack& Pack : Snap.Packs)
		{
			TArray<FString> Items;
			for (int32 I = 0; I < Pack.Items.Num(); ++I)
			{
				Items.Add(FString::Printf(TEXT("%d '%s' %08X"), I + 1, *Pack.Items[I].Tip, uint32(Pack.Items[I].Guid)));
			}
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack inventory '%s' %08X: %s"), *Pack.Name, uint32(Pack.Guid), Items.Num() ? *FString::Join(Items, TEXT("; ")) : TEXT("empty"));
		}
		TArray<FString> Worn;
		for (int32 P = 0; P < Snap.Worn.Num(); ++P)
		{
			if (Snap.Worn[P].Guid != 0)
			{
				Worn.Add(FString::Printf(TEXT("%s '%s' %08X"), Places()[P].Name, *Snap.Worn[P].Tip, uint32(Snap.Worn[P].Guid)));
			}
		}
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack inventory worn: %s"), Worn.Num() ? *FString::Join(Worn, TEXT("; ")) : TEXT("none"));
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Backpack"),
		TEXT("New interface, the Backpack page. pack <n> [0|1]: opens, closes (or without 0 or 1 toggles) the nth pack of the packs column ")
		TEXT("(1 is the main backpack), as a click on it. retail: opens the retail inventory panel with the new interface off; with it on, says it is hidden (stage D5) and opens the new Backpack. log: writes the page's state to the log. ")
		TEXT("Stage D3 test commands (as the mouse does them on the page): select slot <n> <slot> [ctrl] [shift]; use slot <n> <slot>; ")
		TEXT("menu slot <n> <slot> (the right-click menu there); menupick <row text> [pack name]; menuclose; drag <from> <to> (from: slot <n> <slot> or place <Name>; ")
		TEXT("to: slot <n> <slot>, pack <n>, place <Name>, model); protectpack <n> [0|1]; showprotected [0|1]; rows <n> (the window's bottom edge, n slot rows taller); ")
		TEXT("clear; escape; inventory (every pack's items and the worn items to the log). Stage D5 1b: movepack <from> <to> (a pack of the column dragged onto another place of it); ")
		TEXT("emptyclick (a click on an empty slot); usepack <n> (the nth pack of the column used, as a double click); deck [clear <n>] (the Action Deck's slots that hold something, or one cleared); ")
		TEXT("the places column <n> (a place of the packs column) and at <x> <y> (a point, desktop pixels) for drag. Stage D5 1c: retaildrag item <hex id> <to> ")
		TEXT("(an item the client knows, such as one in an open chest, dragged as retail does from the pointer's place). Stage D5 1d: target <x> <y> (what takes an item let go there). ")
		TEXT("After-merge build 3: progress <n> <m> (the progress text Moving Items: n of m at the pointer for 5 seconds). ")
		TEXT("Automation build 3 second changes, for a test run: droppack <n> [<x> <y>] (the nth pack let go at a point, or at one found over the ground: dropped on the ground); answer <button> (the open question); ")
		TEXT("packmenu <n> [row] (a pack's menu rows, or one picked); intopack <n> <wcid> ... (one item of each class from the main backpack into the nth pack; n may be w<wcid>, the side pack of that class); pickup <wcid>|0x<id> (an object of that class, or that object, in the world picked up). ")
		TEXT("Automation build B changes, for a test run: where <hex id> (the item's slot on the Backpack page or a pack window, desktop pixels, for a real click)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const TArray<TSharedRef<SPersonalUIBackpackPage>> Live = Pages();
			const TSharedPtr<SPersonalUIBackpackPage> Page = Live.Num() ? TSharedPtr<SPersonalUIBackpackPage>(Live[0]) : nullptr;
			if (Verb == TEXT("inventory"))
			{
				LogInventory();
				return;
			}
			if (Verb == TEXT("where") && Args.Num() > 2 && Args[1].Equals(TEXT("column"), ESearchCase::IgnoreCase))
			{
				// Hide UI, for a test run: the middle of the nth place of the packs column (1: the main backpack), for a real drag of a pack.
				const int32 N = FCString::Atoi(*Args[2]) - 1;
				const TSharedPtr<SWidget> Place = Page ? Page->GetColumnPlace(N) : nullptr;
				if (!Place)
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack where column %d: not shown"), N + 1);
					return;
				}
				const FVector2D Mid = FVector2D(Place->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack where column %d: middle %.0f %.0f"), N + 1, Mid.X, Mid.Y);
				return;
			}
			if (Verb == TEXT("where") && Args.Num() > 1)
			{
				// Automation build B changes, for a test run: the item's slot (the page first, then the pack windows), its middle for a click.
				const int32 Guid = int32(FParse::HexNumber(*Args[1]));
				TSharedPtr<SPersonalUIItemSlot> Slot = Page ? Page->FindItemSlot(Guid) : nullptr;
				const TCHAR* Where = TEXT("the Backpack page");
				for (const TSharedRef<SPersonalUIPackWindow>& Window : PersonalUIPackWindows::Windows())
				{
					if (!Slot && (Slot = Window->FindItemSlot(Guid)))
					{
						Where = TEXT("a pack window");
					}
				}
				if (!Slot)
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack where 0x%08X: not shown"), uint32(Guid));
					return;
				}
				const FGeometry& G = Slot->GetPaintSpaceGeometry();
				const FVector2D Min = FVector2D(G.GetAbsolutePosition()), Size = FVector2D(G.GetAbsoluteSize()), Mid = Min + Size * 0.5;
				// Automation build B tabs: the macro window blocks nothing, so where a press goes is no longer logged.
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack where 0x%08X: on %s at %.0f,%.0f, %.0f x %.0f px, middle %.0f %.0f"), uint32(Guid), Where,
					Min.X, Min.Y, Size.X, Size.Y, Mid.X, Mid.Y);
				return;
			}
			if (Verb == TEXT("progress") && Args.Num() > 2)
			{
				// After-merge build 3, for the check screening: the text a series of moves shows, long enough for a picture.
				ShowProgressFor(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2]), 5.0);
				return;
			}
			if (Verb == TEXT("select") || Verb == TEXT("use") || Verb == TEXT("menu"))
			{
				int32 At = 1;
				TArray<FString> Rest = Args;
				const int32 Guid = ItemFromArgs(Rest, At);
				bool bCtrl = false, bShift = false;
				for (int32 I = At; I < Args.Num(); ++I)
				{
					bCtrl |= Args[I].Equals(TEXT("ctrl"), ESearchCase::IgnoreCase);
					bShift |= Args[I].Equals(TEXT("shift"), ESearchCase::IgnoreCase);
				}
				if (Guid == 0 || !Page)
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack %s: no item there (or no Backpack page)"), *Verb);
					return;
				}
				if (Verb == TEXT("select"))
				{
					Page->PressItemForTests(Guid, bCtrl, bShift);
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack %s (console)"), *DescribeActions());
				}
				else if (Verb == TEXT("use"))
				{
					ItemDoubleClicked(Guid);
				}
				else
				{
					int32 PieceAt = 1;
					FString Said;
					const TOptional<FVector2D> Point = PieceFromArgs(Args, PieceAt, Said);
					Page->OpenMenuFor(Guid, Point.Get(FVector2D::ZeroVector));
				}
				return;
			}
			if (Verb == TEXT("menupick") && Args.Num() >= 2 && Page)
			{
				// The row by its text (Move to Pack: the pack's name after it).
				const FString Joined = FString::Join(TArrayView<const FString>(Args).Slice(1, Args.Num() - 1), TEXT(" "));
				const TSharedPtr<SPersonalUIMenu> Menu = Page->GetMenu();
				if (!Menu)
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack menupick: no menu open"));
					return;
				}
				for (int32 I = 0; I < Menu->GetItems().Num(); ++I)
				{
					const FPersonalUIMenuItem& Item = Menu->GetItems()[I];
					if (Item.Sub.Num() && Joined.StartsWith(Item.Text, ESearchCase::IgnoreCase))
					{
						const FString PackName = Joined.RightChop(Item.Text.Len()).TrimStartAndEnd();
						Menu->Pick(I);
						if (const TSharedPtr<SPersonalUIMenu> Sub = Menu->GetSub())
						{
							for (int32 J = 0; J < Sub->GetItems().Num(); ++J)
							{
								if (Sub->GetItems()[J].Text.Equals(PackName, ESearchCase::IgnoreCase))
								{
									UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack menu row '%s' > '%s' (console)"), *Item.Text, *PackName);
									Sub->Pick(J);
									return;
								}
							}
						}
						UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack menupick: no pack '%s'"), *PackName);
						return;
					}
					if (Item.Text.Equals(Joined, ESearchCase::IgnoreCase))
					{
						UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack menu row '%s' (console)%s"), *Item.Text, Item.bEnabled ? TEXT("") : TEXT(": not available"));
						if (Item.bEnabled)
						{
							Menu->Pick(I);
						}
						return;
					}
				}
				UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack menupick: no row '%s'"), *Joined);
				return;
			}
			if (Verb == TEXT("menuclose") && Page)
			{
				Page->CloseTip();
				return;
			}
			if (Verb == TEXT("drag") && Page)
			{
				int32 At = 1;
				FString From, To;
				const int32 ItemAt = At;
				int32 ItemCursor = ItemAt;
				const int32 Guid = ItemFromArgs(Args, ItemCursor);
				const TOptional<FVector2D> Start = PieceFromArgs(Args, At, From);
				const TOptional<FVector2D> End = PieceFromArgs(Args, At, To);
				if (Guid == 0 || !Start.IsSet() || !End.IsSet())
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack drag <from> <to>: no item or no place there"));
					return;
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack drag from %s to %s (console)"), *From, *To);
				if (BeginDrag(Guid, *Start))
				{
					DragTo(*End);
					DropAt(*End);
				}
				return;
			}
			// Stage D3 1b: retail's own drag of an item onto the page (begun at the item's piece, the pointer held at the other until
			// retaildrop), and a tooltip on a slot.
			if (Verb == TEXT("retaildrag"))
			{
				int32 At = 1, ItemCursor = 1;
				FString From, To;
				const int32 Guid = ItemFromArgs(Args, ItemCursor);
				const TOptional<FVector2D> Start = PieceFromArgs(Args, At, From);
				const TOptional<FVector2D> End = PieceFromArgs(Args, At, To);
				if (Guid == 0 || !Start.IsSet() || !End.IsSet() || !FPersonalNewInterface::BeginRetailDrag(GameBinder(), Guid, *Start))
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack retaildrag <from> <to>: no item or no place there"));
					return;
				}
				SetPointerForTests(*End);
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack retail drag of 0x%08X from %s held over %s (console)"), uint32(Guid), *From, *To);
				return;
			}
			if (Verb == TEXT("retaildrop"))
			{
				const TOptional<FVector2D> Point = PersonalUIBackpack::PointerForTestsNow();
				const bool bTaken = Point.IsSet() && HandleRetailRelease(*Point);
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack retail drag let go (console): %s"), bTaken ? TEXT("taken by the page") : TEXT("not taken"));
				if (!bTaken)
				{
					FPersonalNewInterface::CancelRetailDrag(GameBinder());
				}
				SetPointerForTests(TOptional<FVector2D>());
				return;
			}
			if (Verb == TEXT("tip") && Page)
			{
				int32 At = 1;
				FString Said;
				const FPersonalUIBackpackSnapshot& Snap = Current();
				if (Args.IsValidIndex(3) && Args[1].Equals(TEXT("slot"), ESearchCase::IgnoreCase))
				{
					const int32 N = FCString::Atoi(*Args[2]) - 1, Slot = FCString::Atoi(*Args[3]) - 1;
					if (Snap.Packs.IsValidIndex(N))
					{
						UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack tooltip '%s' (console)"), Page->ShowTipFor(Page->GetBlockSlot(Snap.Packs[N].Guid, Slot)) ? *Page->GetOpenTipText() : TEXT("none"));
					}
				}
				return;
			}
			if (Verb == TEXT("protectpack") && Args.Num() >= 2)
			{
				const int32 N = FCString::Atoi(*Args[1]) - 1;
				const FPersonalUIBackpackSnapshot& Snap = Current();
				if (Snap.Packs.IsValidIndex(N))
				{
					const int32 Guid = Snap.Packs[N].Guid;
					SetPackProtected(Guid, Args.Num() >= 3 ? Args[2] != TEXT("0") : !IsPackProtected(Guid));
				}
				return;
			}
			if (Verb == TEXT("showprotected"))
			{
				SetShowProtected(Args.Num() >= 2 ? Args[1] != TEXT("0") : !IsShowProtected());
				return;
			}
			// Stage D5 1d: what takes an item let go at a point (desktop pixels), to check a drop target before an item step.
			if (Verb == TEXT("target") && Args.Num() >= 3)
			{
				const FVector2D Point(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]));
				const FDropTarget T = TargetAt(Point);
				static const TCHAR* Kinds[] = {TEXT("nothing"), TEXT("pack slot"), TEXT("pack"), TEXT("equip"), TEXT("ground"), TEXT("creature"), TEXT("world object"), TEXT("retail")};
				static const TCHAR* RetailKinds[] = {TEXT("none"), TEXT("vendor sell"), TEXT("trade"), TEXT("container"), TEXT("inventory"), TEXT("doll"), TEXT("shortcut"), TEXT("other")};
				const int32 K = FMath::Clamp(int32(T.Kind), 0, int32(UE_ARRAY_COUNT(Kinds)) - 1), R = FMath::Clamp(int32(T.RetailKind), 0, int32(UE_ARRAY_COUNT(RetailKinds)) - 1);
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack target at %.0f,%.0f: %s (retail %s, container 0x%08X, pack 0x%08X, slot %d)"),
					Point.X, Point.Y, Kinds[K], RetailKinds[R], uint32(T.Container), uint32(T.Pack), T.Slot);
				return;
			}
			// Stage D5 1b: a click on an empty slot of the page (the selection cleared; the client's selected object follows).
			if (Verb == TEXT("emptyclick"))
			{
				EmptyClicked();
				return;
			}
			if (Verb == TEXT("clear"))
			{
				Selection().Clear();
				for (const TSharedRef<SPersonalUIBackpackPage>& Each : Live)
				{
					Each->Invalidate(EInvalidateWidgetReason::Paint);
				}
				return;
			}
			if (Verb == TEXT("escape"))
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack Escape (console): %s"), FPersonalNewInterface::HandleEscape(false) ? TEXT("taken") : TEXT("not taken"));
				return;
			}
			if (Verb == TEXT("rows") && Args.Num() >= 2)
			{
				// As a drag of the window's bottom edge by n slot rows (from its normal height), with Quick-show held for the drag.
				const FString Id = PersonalUIMenu::FindShowing(0, INDEX_NONE);
				FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
				if (Id.IsEmpty())
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack rows: no Backpack window"));
					return;
				}
				const bool bQuick = Desk.Options.bQuickShow;
				Desk.Options.bQuickShow = true;
				const int32 Row = RowStepPx(Desk.GetStep());
				const int32 Base = PersonalUISizes::CssPx(PersonalUIMenu::InsideHeightCss, Desk.GetStep());
				if (Desk.BeginDrag(Id, EPersonalUIZone::Bottom))
				{
					Desk.DragTo(FIntPoint(0, Base + FCString::Atoi(*Args[1]) * Row - Desk.InsidePx(Id).Y), false);
					Desk.EndDrag();
				}
				Desk.Options.bQuickShow = bQuick;
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack window %s"), *PersonalUIWindows::Describe(Id));
				return;
			}
			// Stage D5 1b: a pack of the column dragged onto another place of it (movepack <from> <to>, 1: the main backpack).
			if (Verb == TEXT("movepack") && Args.Num() >= 3 && Page)
			{
				const int32 From = FCString::Atoi(*Args[1]) - 1;
				const FPersonalUIBackpackSnapshot& Snap = Current();
				const TOptional<FVector2D> Start = CenterOf(Page->GetColumnPlace(From));
				const TOptional<FVector2D> End = CenterOf(Page->GetColumnPlace(FCString::Atoi(*Args[2]) - 1));
				if (!Snap.Packs.IsValidIndex(From) || !Start.IsSet() || !End.IsSet())
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack movepack <from> <to>: no pack or no place there"));
					return;
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack movepack: '%s' from place %s to place %s (console)"), *Snap.Packs[From].Name, *Args[1], *Args[2]);
				if (BeginPackDrag(Snap.Packs[From].Guid, *Start))
				{
					DragTo(*End);
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack movepack: the drop outline %s"), DragTarget().Kind == EDropKind::Pack ? *FString::Printf(TEXT("on place %d"), DragTarget().Slot + 1) : TEXT("on nothing"));
					DropAt(*End);
				}
				else
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack movepack: not dragged (the main backpack does not move)"));
				}
				return;
			}
			// Stage D5 1b: a pack of the column used as retail uses it (a double click, the use key and a shortcut all go there).
			if (Verb == TEXT("usepack") && Args.Num() >= 2)
			{
				const int32 N = FCString::Atoi(*Args[1]) - 1;
				const FPersonalUIBackpackSnapshot& Snap = Current();
				UACEUIGameplayBinder* Binder = GameBinder();
				if (!Snap.Packs.IsValidIndex(N) || !Binder)
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack usepack <n>: no pack %s"), *Args[1]);
					return;
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack usepack: '%s' used (console)"), *Snap.Packs[N].Name);
				Binder->UseActionDeckItem(Snap.Packs[N].Guid);
				return;
			}
			// Stage D5 1b: the Action Deck's slots that hold something (deck), or one cleared (deck clear <n>, 1 the first).
			if (Verb == TEXT("deck"))
			{
				UACEClientSubsystem* C = Client();
				UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
				UACEActionDeckSubsystem* Deck = GI ? GI->GetSubsystem<UACEActionDeckSubsystem>() : nullptr;
				if (!Deck)
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack deck: no Action Deck"));
					return;
				}
				if (Args.Num() >= 3 && Args[1].Equals(TEXT("clear"), ESearchCase::IgnoreCase))
				{
					const int32 N = FCString::Atoi(*Args[2]) - 1;
					if (N >= 0 && N < UACEActionDeckSubsystem::SlotCount)
					{
						Deck->ClearSlot(N);
						UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack deck: slot %d cleared (console)"), N + 1);
					}
					return;
				}
				TArray<FString> Held;
				for (int32 I = 0; I < UACEActionDeckSubsystem::SlotCount; ++I)
				{
					const FACEDeckSlot& Slot = Deck->Slot(I);
					if (Slot.Action != EACEDeckAction::Empty)
					{
						Held.Add(FString::Printf(TEXT("%d: action %d, item 0x%08X, spell %d"), I + 1, int32(Slot.Action), uint32(Slot.Guid), Slot.Spell));
					}
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack deck: %d slots hold something%s%s"), Held.Num(), Held.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Held, TEXT("; ")));
				return;
			}
			// Stage D5: the retail inventory key's action (its key, F12 by default, as pressed).
			// Automation build 3 second changes, for a test run: droppack <n> <x> <y> (the nth pack of the column, 1 the main backpack,
			// dragged and let go at a point of the screen: over the world it is dropped on the ground, with its question when it holds
			// anything); answer <button> (the open question answered); packmenu <n> [row] (the rows of a pack's menu, or one picked);
			// intopack <n> <count> (the main backpack's first items moved into the nth pack); pickup <wcid> (an object of that class
			// lying in the world picked up into the main backpack).
			// <n> may be w<wcid> (the first side pack of the column of that weenie class, so a run never names another pack by its
			// place). droppack without a point looks for one that is over the ground.
			auto PackArg = [&Args](int32 I)
			{
				if (!Args.IsValidIndex(I))
				{
					return int32(INDEX_NONE);
				}
				if (Args[I].StartsWith(TEXT("w"), ESearchCase::IgnoreCase))
				{
					UACEClientSubsystem* C = Client();
					const TSharedPtr<FACESession> S = C ? C->GetSession() : nullptr;
					const int32 Wcid = FCString::Atoi(*Args[I].Mid(1));
					for (int32 P = 1; S && P < Current().Packs.Num(); ++P)
					{
						const FACEWorldObject* O = S->GetWorldObjects().Find(Current().Packs[P].Guid);
						if (O && O->WeenieClassId == Wcid)
						{
							return P;
						}
					}
					return int32(INDEX_NONE);
				}
				return FCString::Atoi(*Args[I]) - 1;
			};
			if (Verb == TEXT("droppack") && Args.Num() >= 2)
			{
				const int32 N = PackArg(1);
				const FPersonalUIBackpackSnapshot& Snap = Current();
				FVector2D At(Args.Num() >= 4 ? FCString::Atod(*Args[2]) : 0.0, Args.Num() >= 4 ? FCString::Atod(*Args[3]) : 0.0);
				if (!Snap.Packs.IsValidIndex(N))
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack droppack <n> [<x> <y>]: no pack %s"), *Args[1]);
					return;
				}
				if (Args.Num() < 4 && GEngine && GEngine->GameViewport)
				{
					FVector2D Size;
					GEngine->GameViewport->GetViewportSize(Size);
					for (const FVector2D F : {FVector2D(.3, .3), FVector2D(.7, .3), FVector2D(.5, .2), FVector2D(.3, .6), FVector2D(.7, .6), FVector2D(.2, .45), FVector2D(.8, .45)})
					{
						At = Size * F;
						if (TargetAt(At).Kind == EDropKind::Ground)
						{
							break;
						}
					}
				}
				const FDropTarget Under = TargetAt(At);
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack droppack: '%s' %08X (%d items) let go at %.0f,%.0f: %s (console)"), *Snap.Packs[N].Name, uint32(Snap.Packs[N].Guid),
					Snap.Packs[N].Items.Num(), At.X, At.Y, Under.Kind == EDropKind::Ground ? TEXT("the ground") : TEXT("not the ground"));
				if (BeginPackDrag(Snap.Packs[N].Guid, At))
				{
					DropAt(At);
				}
				const TSharedPtr<SPersonalUIConfirm> Question = PersonalUIQuestion::Current();
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack droppack: %s"), Question ? *FString::Printf(TEXT("question '%s', buttons %s"), *Question->GetForm().Text,
					*FString::Join(Question->GetForm().Buttons, TEXT(", "))) : IsBusy() ? TEXT("no question, sent") : TEXT("no question, nothing sent"));
				return;
			}
			if (Verb == TEXT("answer") && Args.Num() >= 2)
			{
				if (const TSharedPtr<SPersonalUIConfirm> Question = PersonalUIQuestion::Current())
				{
					Question->Answer(Args[1], TEXT("console"));
				}
				else
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack answer: no question is open"));
				}
				return;
			}
			if (Verb == TEXT("packmenu") && Args.Num() >= 2)
			{
				const int32 N = PackArg(1);
				const FPersonalUIBackpackSnapshot& Snap = Current();
				if (!Snap.Packs.IsValidIndex(N))
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack packmenu <n> [row]: no pack %s"), *Args[1]);
					return;
				}
				FString Row;
				for (int32 I = 2; I < Args.Num(); ++I)
				{
					Row += (I > 2 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				const TArray<FString> Rows = PackMenuRows(Snap.Packs[N].Guid);
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack packmenu: '%s' %08X%s: %s (console)"), *Snap.Packs[N].Name, uint32(Snap.Packs[N].Guid), Snap.Packs[N].bFocus ? TEXT(" (a focus)") : TEXT(""),
					Rows.Num() ? *FString::Join(Rows, TEXT(", ")) : TEXT("no menu"));
				if (!Row.IsEmpty() && Rows.Contains(Row))
				{
					PickPackMenuRow(Snap.Packs[N].Guid, Row);
				}
				return;
			}
			if (Verb == TEXT("intopack") && Args.Num() >= 3)
			{
				const int32 N = PackArg(1);
				const FPersonalUIBackpackSnapshot& Snap = Current();
				UACEClientSubsystem* C = Client();
				const TSharedPtr<FACESession> S = C ? C->GetSession() : nullptr;
				if (!Snap.Packs.IsValidIndex(N) || N == 0 || Snap.Packs[N].bFocus || !S)
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack intopack <n> <wcid> ...: no side pack %s"), *Args[1]);
					return;
				}
				// One item of the main backpack of each class named.
				for (int32 I = 2; I < Args.Num(); ++I)
				{
					const int32 Wcid = FCString::Atoi(*Args[I]);
					int32 Guid = 0;
					for (const TPair<int32, FACEWorldObject>& Pair : S->GetWorldObjects())
					{
						if (Pair.Value.WeenieClassId == Wcid && Pair.Value.ContainerId == C->GetPlayerGuid() && Pair.Value.CurrentWieldedLocation == 0)
						{
							Guid = Pair.Key;
						}
					}
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack intopack: class %d %08X into '%s' (console)"), Wcid, uint32(Guid), *Snap.Packs[N].Name);
					if (Guid)
					{
						C->SendPutItemInContainer(Guid, Snap.Packs[N].Guid, 0, false);
					}
				}
				return;
			}
			if (Verb == TEXT("pickup") && Args.Num() >= 2)
			{
				UACEClientSubsystem* C = Client();
				const TSharedPtr<FACESession> S = C ? C->GetSession() : nullptr;
				// <wcid>, or 0x<id>: that object itself.
				const bool bById = Args[1].StartsWith(TEXT("0x"), ESearchCase::IgnoreCase);
				const int32 Wcid = bById ? 0 : FCString::Atoi(*Args[1]);
				const int32 Wanted = bById ? int32(FParse::HexNumber(*Args[1])) : 0;
				int32 Guid = 0;
				if (S)
				{
					for (const TPair<int32, FACEWorldObject>& Pair : S->GetWorldObjects())
					{
						if ((bById ? Pair.Key == Wanted : Pair.Value.WeenieClassId == Wcid) && Pair.Value.ContainerId == 0 && Pair.Value.WielderId == 0 && Pair.Value.ParentGuid == 0)
						{
							Guid = Pair.Key;
						}
					}
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack pickup %s: %s (console)"), *Args[1], Guid ? *FString::Printf(TEXT("%08X asked into the main backpack"), uint32(Guid)) : TEXT("none lies in the world"));
				if (Guid)
				{
					C->SendPutItemInContainer(Guid, C->GetPlayerGuid(), 0, false);
				}
				return;
			}
			if (Verb == TEXT("inventorykey"))
			{
				if (UACEUIGameplayBinder* Binder = GameBinder())
				{
					Binder->ToggleGameplayPanel(TEXT("InventoryPanel_Field"));
					const FString Showing = PersonalUIMenu::FindShowing(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE);
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack: the inventory key (console): the new Backpack %s"), Showing.IsEmpty() ? TEXT("is not open") : *FString::Printf(TEXT("shows in '%s'"), *Showing));
				}
				return;
			}
			if (Args.Num() >= 1 && Args[0].Equals(TEXT("retail"), ESearchCase::IgnoreCase) && FPersonalNewInterface::IsActive())
			{
				// Stage D5: with the new interface on the retail inventory is hidden (its page opens the new Backpack).
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack: the retail inventory is hidden while the new interface is on (stage D5); the new Backpack opens"));
				FPersonalNewInterface::OpenSection(TEXT("Backpack"));
				return;
			}
			if (Args.Num() >= 1 && Args[0].Equals(TEXT("retail"), ESearchCase::IgnoreCase))
			{
				AACEPlayerController* PC = World ? Cast<AACEPlayerController>(World->GetFirstPlayerController()) : nullptr;
				if (UACEUIGameplayBinder* Binder = PC ? PC->GetActionDeckBinder() : nullptr)
				{
					Binder->OpenGameplayPanel(TEXT("InventoryPanel_Field"));
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack: the retail inventory panel opened (console)"));
				}
				return;
			}
			if (Args.Num() >= 2 && Args[0].Equals(TEXT("pack"), ESearchCase::IgnoreCase))
			{
				const int32 N = FCString::Atoi(*Args[1]);
				const FPersonalUIBackpackSnapshot& Snap = Current();
				if (!Snap.Packs.IsValidIndex(N - 1))
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Backpack pack %s: the column has %d packs"), *Args[1], Snap.Packs.Num());
					return;
				}
				const int32 Guid = Snap.Packs[N - 1].Guid;
				// Stage D5 1b: as a click on the column, the selection is cleared first.
				ClearSelection(TEXT("a click on the packs column (console)"));
				if (Args.Num() >= 3)
				{
					SetPackOpen(Guid, Args[2] != TEXT("0"));
				}
				else
				{
					TogglePack(Guid);
				}
				return;
			}
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack %s"), *Describe());
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack %s"), *DescribeActions());
		}));
}

int32 ModelPartAt(FVector2D UV)
{
	const FModel& Model = State().Model;
	return Model.bHasPicture ? Model.Rig.PartAt(UV) : INDEX_NONE;
}

void SetClientSource(TFunction<UACEClientSubsystem*()> Source)
{
	State().ClientSource = MoveTemp(Source);
	// Stage D3: the actions send and read through the same client.
	SetEnv(MakeGameEnv(State().ClientSource));
	// Automation build 2: the automatic features send and read through the same client.
	PersonalUIAuto::SetEnv(PersonalUIAuto::MakeGameEnv(State().ClientSource));
	// Automation build 1: the blink shows on the page's rig.
	PersonalUIBackpackBlink::SetShow(State().ClientSource ? PersonalUIBackpackBlink::FShow([](TConstArrayView<int32> Parts, PersonalUIBackpackBlink::EPhase Phase) { ShowBlink(Parts, Phase); }) : PersonalUIBackpackBlink::FShow());
	if (!State().ClientSource)
	{
		ResetActions();
		ReleaseRig();
	}
}

TArray<TSharedRef<SPersonalUIBackpackPage>> Pages()
{
	TArray<TSharedRef<SPersonalUIBackpackPage>> Out;
	State().Pages.RemoveAll([&Out](const TWeakPtr<SPersonalUIBackpackPage>& Weak)
	{
		const TSharedPtr<SPersonalUIBackpackPage> Page = Weak.Pin();
		if (Page)
		{
			Out.Add(Page.ToSharedRef());
		}
		return !Page;
	});
	return Out;
}

uint64 SnapshotRevision()
{
	return State().SnapshotRevision;
}

const FPersonalUIBackpackSnapshot& Current()
{
	return State().Snapshot;
}

FOpenPacks& OpenPacks()
{
	EnsureLoaded();
	return State().Open;
}

FString SavePath()
{
	const FString& Test = State().TestSavePath;
	return Test.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("Personal/UIBackpack.json") : Test;
}

void SetSavePathForTests(const FString& Path)
{
	FState& S = State();
	S.TestSavePath = Path;
	S.Open = FOpenPacks();
	S.bLoaded = false;
	EnsureLoaded();
}

void SetSnapshotForTests(const FPersonalUIBackpackSnapshot* Snapshot)
{
	FState& S = State();
	S.bTestSnapshot = Snapshot != nullptr;
	S.Snapshot = Snapshot ? *Snapshot : FPersonalUIBackpackSnapshot();
	++S.SnapshotRevision;
	EnsureLoaded();
	if (Snapshot)
	{
		S.Open.SetCharacter(FOpenPacks::Key(Snapshot->Server, Snapshot->Character));
		// Stage D4: the names given to packs.
		S.Open.ApplyNames(S.Snapshot);
	}
	OnSnapshotChanged();
	ShowAll();
}

void SetArtForTests(const FPersonalUIBackpackArt* Art)
{
	State().TestArt = Art ? TOptional<FPersonalUIBackpackArt>(*Art) : TOptional<FPersonalUIBackpackArt>();
}

void SetEmptyPagesForTests(bool bEmpty)
{
	State().bEmptyPagesForTests = bEmpty;
}

bool AreEmptyPagesForTests()
{
	return State().bEmptyPagesForTests;
}

namespace
{
	/** Whether the inventory can be read now: a client (or a test source) and no made-up snapshot. */
	bool CanRead()
	{
		const FState& S = State();
		return !S.bTestSnapshot && (S.LiveForTests || Client());
	}

	/** Reads the inventory now and shows it on every page when it differs from what they show. */
	void ReadNow()
	{
		FState& S = State();
		EnsureLoaded();
		const double Now = FPlatformTime::Seconds();
		S.NextRead = Now + ReadEvery;
		FPersonalUIBackpackSnapshot Snap;
		const bool bValid = S.LiveForTests ? S.LiveForTests(Snap) : ReadLive(Client(), Snap);
		if (!bValid)
		{
			Snap = FPersonalUIBackpackSnapshot();
			Snap.Worn.SetNum(Places().Num());
			S.InWorldSince = -1.0;
		}
		else if (S.InWorldSince < 0.0)
		{
			S.InWorldSince = Now;
		}
		bool bOpenChanged = false;
		if (bValid && S.Open.SetCharacter(FOpenPacks::Key(Snap.Server, Snap.Character)))
		{
			bOpenChanged = true;
		}
		// Stage D4: names given to packs, and pack windows and names of packs the character no longer has (once settled).
		if (bValid && Now - S.InWorldSince > SettleSeconds && S.Open.DropMissingPackState(Snap))
		{
			S.Open.Save(SavePath());
		}
		if (bValid)
		{
			S.Open.ApplyNames(Snap);
		}
		if (bValid && Now - S.InWorldSince > SettleSeconds && S.Open.DropMissing(Snap))
		{
			S.Open.Save(SavePath());
			bOpenChanged = true;
		}
		// Stage D3: protection marks for items the character no longer has go from the file, once the inventory has settled.
		if (bValid && Now - S.InWorldSince > SettleSeconds && S.Open.DropMissingProtection(Snap))
		{
			S.Open.Save(SavePath());
		}
		const bool bCharacterChanged = Snap.Character != S.Snapshot.Character || Snap.Server != S.Snapshot.Server;
		if (bOpenChanged || PersonalUIBackpack::Diff(S.Snapshot, Snap).Any() || bCharacterChanged)
		{
			S.Snapshot = MoveTemp(Snap);
			++S.SnapshotRevision;
			if (bCharacterChanged)
			{
				ResetActions();
			}
			OnSnapshotChanged();
			ShowAll();
		}
	}
}

void ReadIfPossible()
{
	if (CanRead())
	{
		ReadNow();
	}
}

TSharedRef<SPersonalUIBackpackPage> MakePage()
{
	EnsureLoaded();
	FState& S = State();
	// Read before the page is made (stage D2 check): it shows the inventory as it is now from its first frame, whatever opened it
	// and wherever in the frame, not what an earlier page showed.
	if (CanRead())
	{
		ReadNow();
	}
	const TSharedRef<SPersonalUIBackpackPage> Page = SNew(SPersonalUIBackpackPage)
		.Art(S.bTestSnapshot ? S.TestArt.Get(FPersonalUIBackpackArt()) : GameArt())
		.OnPackClicked(FOnPersonalUIPack::CreateLambda([](int32 Guid) { TogglePack(Guid); }));
	S.Pages.Add(Page);
	Page->Show(S.Snapshot, OpenIds());
	return Page;
}

void SetLiveSourceForTests(TFunction<bool(FPersonalUIBackpackSnapshot&)> Source)
{
	FState& S = State();
	S.LiveForTests = MoveTemp(Source);
	S.NextRead = 0.0;
	S.InWorldSince = -1.0;
	if (!S.LiveForTests)
	{
		S.Snapshot = FPersonalUIBackpackSnapshot();
		++S.SnapshotRevision;
	}
}

void SetPackOpen(int32 PackGuid, bool bOpen)

{
	FState& S = State();
	EnsureLoaded();
	const FPersonalUIBackpackPack* Pack = S.Snapshot.FindPack(PackGuid);
	if (!Pack || !S.Open.SetOpen(*Pack, bOpen))
	{
		return;
	}
	S.Open.Save(SavePath());
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack pack '%s' %s"), *Pack->Name, bOpen ? TEXT("opened") : TEXT("closed"));
	ShowAll();
}

void OpenUsedPack(int32 PackGuid)
{
	const FPersonalUIBackpackPack* Pack = State().Snapshot.FindPack(PackGuid);
	if (!Pack || Pack->bMain || Pack->bFocus)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack used 0x%08X: %s"), uint32(PackGuid), !Pack ? TEXT("no pack of the column") : Pack->bFocus ? TEXT("a focus, no block") : TEXT("the main backpack"));
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack pack '%s' used: its block opens"), *Pack->Name);
	SetPackOpen(PackGuid, true);
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
	{
		Page->ScrollToBlock(PackGuid);
	}
}

void TogglePack(int32 PackGuid)
{
	const FPersonalUIBackpackPack* Pack = State().Snapshot.FindPack(PackGuid);
	if (Pack)
	{
		SetPackOpen(PackGuid, !OpenPacks().IsOpen(*Pack));
	}
}

void Tick(float)
{
	FState& S = State();
	const TArray<TSharedRef<SPersonalUIBackpackPage>> Live = Pages();
	// Stage D3: the series, the hourglass and the drag go on whether or not a page shows.
	if (Live.Num() != S.LastPages)
	{
		S.LastPages = Live.Num();
		OnPagesChanged();
	}
	TickActions();
	// Automation build 2: the automatic features; nothing with every toggle off, and a look at most twice a second.
	PersonalUIAuto::Tick(FPlatformTime::Seconds());
	// Automation build 1: the model's blink; nothing with none running.
	PersonalUIBackpackBlink::Tick();
	// Stage D4: the pack windows (kept per character) need the inventory with no page open too.
	PersonalUIPackWindows::Tick();
	const bool bWindows = PersonalUIPackWindows::Windows().Num() > 0 || S.Open.HasAnyPackWindows();
	if ((Live.Num() == 0 && !bWindows) || !CanRead())
	{
		if (Live.Num() == 0 && S.Model.Rig.GetActor())
		{
			// No page: the rig goes, and is made again when a page opens.
			ReleaseRig();
		}
		return;
	}
	if (FPlatformTime::Seconds() >= S.NextRead)
	{
		ReadNow();
	}
	if (Live.Num() == 0)
	{
		// Only pack windows: no model.
		if (S.Model.Rig.GetActor())
		{
			ReleaseRig();
		}
		return;
	}
	// The model is kept up to date only while a page was painted in the last second (an open window, not pinned off screen).
	bool bShowing = false;
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Live)
	{
		bShowing |= FApp::GetCurrentTime() - Page->GetLastPaintTime() < 1.0 || Page->GetLastPaintTime() == 0.0;
	}
	UpdateModel(Client(), bShowing);
}

FPersonalUIBackpackArt ArtNow()
{
	const FState& S = State();
	return S.bTestSnapshot ? S.TestArt.Get(FPersonalUIBackpackArt()) : GameArt();
}

void RedrawPagesAndWindows()
{
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
	{
		Page->Invalidate(EInvalidateWidgetReason::Paint);
	}
	PersonalUIPackWindows::RedrawAll();
}

void RebuildHeadings()
{
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
	{
		Page->RebuildHeadings();
	}
}

void RenamePack(int32 PackGuid, const FString& Name)
{
	FState& S = State();
	EnsureLoaded();
	if (S.Open.SetPackName(PackGuid, Name))
	{
		S.Open.Save(SavePath());
	}
	S.Open.ApplyNames(S.Snapshot);
	ShowAll();
	RebuildHeadings();
}

FString Describe()

{
	const FState& S = State();
	const FPersonalUIBackpackSnapshot& Snap = S.Snapshot;
	if (!Snap.bValid)
	{
		return TEXT("no character in the world");
	}
	TArray<FString> Open, Column;
	for (const FPersonalUIBackpackPack& Pack : Snap.Packs)
	{
		Column.Add(FString::Printf(TEXT("'%s' %d of %d"), *Pack.Name, Pack.Items.Num(), Pack.Slots));
		if (S.Open.IsOpen(Pack))
		{
			Open.Add(FString::Printf(TEXT("'%s' (%d of %d)"), *Pack.Name, Pack.Items.Num(), Pack.Slots));
		}
	}
	int32 Worn = 0;
	for (const FPersonalUIBackpackItem& Item : Snap.Worn)
	{
		Worn += Item.Guid != 0 ? 1 : 0;
	}
	// The pictures it could not get from the game (a missing one is cached as missing).
	TArray<FString> Missing;
	for (const TPair<FString, TSharedPtr<FBrushEntry>>& Each : S.Brushes)
	{
		if (!Each.Value->Texture)
		{
			Missing.Add(Each.Key);
		}
	}
	return FString::Printf(TEXT("'%s': %d packs (%s), open %s; %d places worn; burden %s; %d pages; pictures %d, missing %s"), *Snap.Character, Snap.Packs.Num(), *FString::Join(Column, TEXT(", ")),
		Open.Num() ? *FString::Join(Open, TEXT(", ")) : TEXT("none"), Worn,
		*BurdenText(BurdenRatio(Snap.Burden, Snap.Capacity)), S.Pages.Num(), S.Brushes.Num(), Missing.Num() ? *FString::Join(Missing, TEXT(" ")) : TEXT("none"));
}
}
