#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestTextures.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Brushes/SlateColorBrush.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/ContentWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Protocol/ACEBinaryWriter.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIResourceResolver.h"
#include "UI/ACEVideoSettingsWidget.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"

namespace PersonalHealthBarsTests
{
	/** The option is read from a settings file of the test's own (never saved), never the developer's. */
	struct FSettingsFixture
	{
		FString Previous;
		FConfigFile File;
		explicit FSettingsFixture(const TCHAR* Name)
		{
			Previous = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
		}
		~FSettingsFixture()
		{
			GGameUserSettingsIni = Previous;
			PersonalHealthBars::SetNewInterfaceForTests(TOptional<bool>());
		}
	};

	/** A world of test objects, a test clock and a test player for the service; everything put back after. */
	struct FWorldFixture
	{
		TMap<int32, FACEWorldObject> Objects;
		double Clock = 100.0;
		TSet<int32> HelpfulSpells;

		FWorldFixture()
		{
			PersonalCreatureWatch::Reset();
			PersonalCreatureWatch::SetObjectSourceForTests([this](int32 Guid, FACEWorldObject& Out)
			{
				const FACEWorldObject* Found = Objects.Find(Guid);
				if (Found)
				{
					Out = *Found;
				}
				return Found != nullptr;
			});
			PersonalCreatureWatch::SetHelpfulSpellForTests([this](int32 Spell) { return HelpfulSpells.Contains(Spell); });
			PersonalCreatureWatch::SetClockForTests([this] { return Clock; });
			PersonalCreatureWatch::SetPlayerGuidForTests(Player);
		}
		~FWorldFixture()
		{
			PersonalCreatureWatch::Reset();
			PersonalCreatureWatch::SetObjectSourceForTests(nullptr);
			PersonalCreatureWatch::SetHelpfulSpellForTests(nullptr);
			PersonalCreatureWatch::SetClockForTests(nullptr);
			PersonalCreatureWatch::SetPlayerGuidForTests(0);
		}

		static constexpr int32 Player = 0x50000001;

		FACEWorldObject& Add(int32 Guid, const TCHAR* Name, bool bCreature, bool bAttackable)
		{
			FACEWorldObject& O = Objects.Add(Guid);
			O.Guid = Guid;
			O.Name = Name;
			O.ItemType = bCreature ? ACEItemType::Creature : ACEItemType::MeleeWeapon;
			O.ObjectDescriptionFlags = bAttackable ? ACEObjectDescFlag::Attackable : 0;
			return O;
		}
	};

	TArray<uint8> Targeted(int32 Guid, uint32 Second, float Third)
	{
		FACEBinaryWriter W;
		W.WriteUInt32(uint32(Guid));
		W.WriteUInt32(Second);
		W.WriteFloat(Third);
		return W.GetData();
	}

	TArray<uint8> Spell(int32 Guid, int32 SpellId)
	{
		FACEBinaryWriter W;
		W.WriteUInt32(uint32(Guid));
		W.WriteUInt32(uint32(SpellId));
		return W.GetData();
	}

	/** The service's marks as candidates, as the bar layer builds them (drawn, near, alive, unless changed). */
	TArray<PersonalHealthBars::FCandidate> Candidates(float DistanceM = 10.f, int32 Selected = 0)
	{
		TArray<PersonalHealthBars::FCandidate> Out;
		for (const TPair<int32, PersonalCreatureWatch::FMark>& Pair : PersonalCreatureWatch::Marks())
		{
			PersonalHealthBars::FCandidate& C = Out.AddDefaulted_GetRef();
			C.Guid = Pair.Key;
			C.bHealthKnown = Pair.Value.bHealthKnown;
			C.Health = Pair.Value.Health;
			C.LastAttack = Pair.Value.LastAttack;
			C.LastHealthChange = Pair.Value.LastHealthChange;
			C.DistanceM = DistanceM;
			C.bSelected = Pair.Key == Selected;
		}
		return Out;
	}

	const PersonalHealthBars::FChosen* FindChosen(const TArray<PersonalHealthBars::FChosen>& Chosen, int32 Guid)
	{
		return Chosen.FindByPredicate([Guid](const PersonalHealthBars::FChosen& C) { return C.Guid == Guid; });
	}

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[Y * W + X]; }
	};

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

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	/** Offscreen at scale 1 (one Slate unit is one pixel), as the other picture tests draw. */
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

	FString LabelOf(UWidget* Widget)
	{
		if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			return Text->GetText().ToString();
		}
		if (const UContentWidget* Content = Cast<UContentWidget>(Widget))
		{
			return LabelOf(Content->GetContent());
		}
		return FString();
	}
}

// The option: off by default, saved and read under [Personal.UI] HealthBarsAboveMobs; in effect only with the new interface on; the
// row is on Settings, Game Play (stage E5), no longer on the retail Config page.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalHealthBarsOptionTest, "ACE.Personal.UI.HealthBars.Option",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalHealthBarsOptionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalHealthBarsTests;
	FSettingsFixture Settings(TEXT("HealthBarsSettings.ini"));
	TestFalse(TEXT("Off by default"), PersonalHealthBars::IsOn());
	PersonalHealthBars::SetOn(true);
	TestTrue(TEXT("Saved on"), PersonalHealthBars::IsOn());
	bool bStored = false;
	TestTrue(TEXT("Stored under [Personal.UI] HealthBarsAboveMobs"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("HealthBarsAboveMobs"), bStored, GGameUserSettingsIni) && bStored);
	PersonalHealthBars::SetNewInterfaceForTests(false);
	TestFalse(TEXT("Not in effect with the new interface off"), PersonalHealthBars::IsInEffect());
	TestFalse(TEXT("The row is not available with the new interface off"), PersonalHealthBars::IsRowAvailable());
	PersonalHealthBars::SetNewInterfaceForTests(true);
	TestTrue(TEXT("In effect with the option and the new interface on"), PersonalHealthBars::IsInEffect());
	TestTrue(TEXT("The row is available with the new interface on"), PersonalHealthBars::IsRowAvailable());
	PersonalHealthBars::SetOn(false);
	TestFalse(TEXT("Saved off"), PersonalHealthBars::IsOn());
	TestFalse(TEXT("Not in effect with the option off"), PersonalHealthBars::IsInEffect());

	// The row in the options window (the Config page's settings window).
	auto* GI = NewObject<UGameInstance>(GEngine);
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	auto* Resources = NewObject<UACEUIResourceResolver>();
	Resources->Initialize(nullptr);
	auto* Canvas = NewObject<UACEUICanvasWidget>();
	Canvas->Initialize();
	Canvas->SetResourceResolver(Resources);
	auto* Options = NewObject<UACEVideoSettingsWidget>(Canvas);
	Options->Initialize();
	Options->TakeWidget();
	// Stage E5 (item 5): the row moved to Settings, Game Play; the retail Config page no longer has it.
	TestNull(TEXT("No Health Bars Above Mobs row on the retail Config page"), Options->WidgetTree->FindWidget(TEXT("HealthBarsAboveMobs")));
	return true;
}

// Which actions mark and which do not, the health feed, every way a mark or a bar ends, the 15 s rule, 16 nearest, the server without
// the extension, and the subscription bits.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalHealthBarsLogicTest, "ACE.Personal.UI.HealthBars.Logic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalHealthBarsLogicTest::RunTest(const FString& Parameters)
{
	using namespace PersonalHealthBarsTests;
	using PersonalCreatureWatch::FindMark;
	FWorldFixture W;
	const int32 Drudge = 0x80000101, Skulker = 0x80000102, Rat = 0x80000103, Mosswart = 0x80000104;
	const int32 OtherPlayer = 0x50000002, Pet = 0x80000201, Friendly = 0x80000202, Sword = 0x80000203;
	W.Add(Drudge, TEXT("Drudge Prowler"), true, true);
	W.Add(Skulker, TEXT("Drudge Skulker"), true, true);
	W.Add(Rat, TEXT("Rat"), true, true);
	W.Add(Mosswart, TEXT("Mosswart"), true, true);
	FACEWorldObject& Me = W.Add(FWorldFixture::Player, TEXT("Me"), true, true);
	Me.bIsPlayer = true;
	W.Add(OtherPlayer, TEXT("Someone"), true, true).bIsPlayer = true;
	W.Add(Pet, TEXT("Summoned Wisp"), true, true).PetOwnerId = FWorldFixture::Player;
	W.Add(Friendly, TEXT("Town Crier"), true, false);
	W.Add(Sword, TEXT("Sword"), false, true);
	const int32 Helpful = 2001, Harmful = 2002;
	W.HelpfulSpells.Add(Helpful);

	// Parsing.
	int32 Guid = 0, SpellId = 0;
	PersonalCreatureWatch::EAttack Attack;
	TestTrue(TEXT("Melee parsed"), PersonalCreatureWatch::ParseAttack(ACEGameAction::TargetedMeleeAttack, Targeted(Drudge, 2, .5f), Guid, Attack, SpellId)
		&& Guid == Drudge && Attack == PersonalCreatureWatch::EAttack::Melee);
	TestTrue(TEXT("Missile parsed"), PersonalCreatureWatch::ParseAttack(ACEGameAction::TargetedMissileAttack, Targeted(Rat, 1, 1.f), Guid, Attack, SpellId)
		&& Guid == Rat && Attack == PersonalCreatureWatch::EAttack::Missile);
	TestTrue(TEXT("Targeted spell parsed"), PersonalCreatureWatch::ParseAttack(ACEGameAction::CastTargetedSpell, Spell(Skulker, Harmful), Guid, Attack, SpellId)
		&& Guid == Skulker && SpellId == Harmful && Attack == PersonalCreatureWatch::EAttack::Spell);
	FACEBinaryWriter Untargeted;
	Untargeted.WriteUInt32(uint32(Harmful));
	TestFalse(TEXT("An untargeted spell names no monster"), PersonalCreatureWatch::ParseAttack(ACEGameAction::CastUntargetedSpell, Untargeted.GetData(), Guid, Attack, SpellId));
	TestFalse(TEXT("Use is not an attack"), PersonalCreatureWatch::ParseAttack(ACEGameAction::Use, Spell(Drudge, 0), Guid, Attack, SpellId));
	TestFalse(TEXT("A short payload is no attack"), PersonalCreatureWatch::ParseAttack(ACEGameAction::CastTargetedSpell, TArray<uint8>{1, 2, 3, 4}, Guid, Attack, SpellId));

	// What marks: the three actions as the session sends them.
	PersonalCreatureWatch::OnActionSent(ACEGameAction::TargetedMeleeAttack, Targeted(Drudge, 2, .5f));
	TestNotNull(TEXT("A melee attack marks the monster"), FindMark(Drudge));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::CastTargetedSpell, Spell(Skulker, Helpful));
	TestNull(TEXT("A helpful spell marks nothing"), FindMark(Skulker));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::CastTargetedSpell, Spell(Skulker, Harmful));
	TestNotNull(TEXT("A harmful targeted spell marks"), FindMark(Skulker));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::CastUntargetedSpell, Untargeted.GetData());
	PersonalCreatureWatch::OnActionSent(ACEGameAction::TargetedMeleeAttack, Targeted(OtherPlayer, 2, .5f));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::TargetedMeleeAttack, Targeted(FWorldFixture::Player, 2, .5f));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::TargetedMissileAttack, Targeted(Pet, 2, .5f));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::CastTargetedSpell, Spell(Friendly, Harmful));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::TargetedMeleeAttack, Targeted(Sword, 2, .5f));
	PersonalCreatureWatch::OnActionSent(ACEGameAction::TargetedMeleeAttack, Targeted(0x7FFFFFFF, 2, .5f));
	TestNull(TEXT("A player marks nothing"), FindMark(OtherPlayer));
	TestNull(TEXT("The character itself marks nothing"), FindMark(FWorldFixture::Player));
	TestNull(TEXT("A pet marks nothing"), FindMark(Pet));
	TestNull(TEXT("A friendly creature marks nothing"), FindMark(Friendly));
	TestNull(TEXT("An item marks nothing"), FindMark(Sword));
	TestNull(TEXT("An unknown guid marks nothing"), FindMark(0x7FFFFFFF));
	TestEqual(TEXT("Two marks"), PersonalCreatureWatch::Marks().Num(), 2);

	// A miss: nothing is known, the bar is full at once.
	TArray<PersonalHealthBars::FChosen> Chosen = PersonalHealthBars::Choose(Candidates(), W.Clock, true);
	const PersonalHealthBars::FChosen* DrudgeBar = FindChosen(Chosen, Drudge);
	TestTrue(TEXT("A miss (no health known) gives a full bar at once"), DrudgeBar && DrudgeBar->Share == 1.f);
	TestEqual(TEXT("Both marked monsters have a bar"), Chosen.Num(), 2);

	// Updates move it.
	W.Clock = 102.0;
	PersonalCreatureWatch::OnHealth(Drudge, .62f);
	Chosen = PersonalHealthBars::Choose(Candidates(), W.Clock, true);
	DrudgeBar = FindChosen(Chosen, Drudge);
	TestTrue(TEXT("62% after an update"), DrudgeBar && FMath::IsNearlyEqual(DrudgeBar->Share, .62f));
	PersonalCreatureWatch::OnHealth(Drudge, .18f);
	Chosen = PersonalHealthBars::Choose(Candidates(), W.Clock, true);
	DrudgeBar = FindChosen(Chosen, Drudge);
	TestTrue(TEXT("18% after the next"), DrudgeBar && FMath::IsNearlyEqual(DrudgeBar->Share, .18f));
	// A health known before the mark (the subscription sends every creature's) starts the bar.
	PersonalCreatureWatch::OnHealth(Rat, .5f);
	TestNull(TEXT("A health update marks nothing"), FindMark(Rat));
	PersonalCreatureWatch::OnAttack(Rat, PersonalCreatureWatch::EAttack::Missile, 0);
	TestTrue(TEXT("Marked after another's hit: its known health"), FindMark(Rat) && FindMark(Rat)->bHealthKnown && FMath::IsNearlyEqual(FindMark(Rat)->Health, .5f));

	// The 15 s rule, restarted by an attack and by a change of health.
	W.Clock = 100.0;
	PersonalCreatureWatch::Clear(TEXT("test"));
	PersonalCreatureWatch::OnAttack(Mosswart, PersonalCreatureWatch::EAttack::Melee, 0);
	W.Clock = 114.9;
	TestEqual(TEXT("Shown 14.9 s after the attack"), PersonalHealthBars::Choose(Candidates(), W.Clock, true).Num(), 1);
	W.Clock = 115.0;
	TestEqual(TEXT("Gone 15 s after the attack"), PersonalHealthBars::Choose(Candidates(), W.Clock, true).Num(), 0);
	TestNotNull(TEXT("The mark stays"), FindMark(Mosswart));
	W.Clock = 120.0;
	PersonalCreatureWatch::OnAttack(Mosswart, PersonalCreatureWatch::EAttack::Melee, 0);
	TestEqual(TEXT("Back on a new attack"), PersonalHealthBars::Choose(Candidates(), W.Clock, true).Num(), 1);
	W.Clock = 130.0;
	PersonalCreatureWatch::OnHealth(Mosswart, .9f);
	W.Clock = 140.0;
	TestEqual(TEXT("A change of health keeps it 15 s more"), PersonalHealthBars::Choose(Candidates(), W.Clock, true).Num(), 1);
	PersonalCreatureWatch::OnHealth(Mosswart, .9f);
	W.Clock = 145.0;
	TestEqual(TEXT("The same health again is no change"), PersonalHealthBars::Choose(Candidates(), W.Clock, true).Num(), 0);

	// Every way a bar ends.
	W.Clock = 200.0;
	for (const int32 Each : {Drudge, Skulker, Rat, Mosswart})
	{
		PersonalCreatureWatch::OnAttack(Each, PersonalCreatureWatch::EAttack::Melee, 0);
	}
	PersonalCreatureWatch::OnHealth(Drudge, 0.f);
	TestNull(TEXT("Death (health 0): the mark ends at once"), FindMark(Drudge));
	TestNull(TEXT("No empty bar on a corpse"), FindChosen(PersonalHealthBars::Choose(Candidates(), W.Clock, true), Drudge));
	PersonalCreatureWatch::OnDeleted(Skulker);
	TestNull(TEXT("Deleted: the mark ends"), FindMark(Skulker));
	W.Objects[Rat].bDying = true;
	PersonalCreatureWatch::Tick();
	TestNull(TEXT("The dying motion: the mark ends"), FindMark(Rat));
	W.Objects.Remove(Mosswart);
	PersonalCreatureWatch::Tick();
	TestNull(TEXT("Gone from the client: the mark ends"), FindMark(Mosswart));
	W.Objects[Rat].bDying = false;
	W.Add(Mosswart, TEXT("Mosswart"), true, true);
	PersonalCreatureWatch::OnAttack(Rat, PersonalCreatureWatch::EAttack::Melee, 0);
	PersonalCreatureWatch::OnAttack(Mosswart, PersonalCreatureWatch::EAttack::Melee, 0);
	PersonalCreatureWatch::Clear(TEXT("portal"));
	TestEqual(TEXT("A portal or world change, logout or a character change: every mark ends"), PersonalCreatureWatch::Marks().Num(), 0);

	// Hidden while not drawn, beyond 50 m, or dead on the client.
	PersonalHealthBars::FCandidate Base;
	Base.Guid = Rat;
	Base.LastAttack = W.Clock;
	Base.DistanceM = 10.f;
	auto Shows = [&](const PersonalHealthBars::FCandidate& C, bool bAll = true) { return PersonalHealthBars::Choose(MakeArrayView(&C, 1), W.Clock, bAll).Num() == 1; };
	TestTrue(TEXT("Shown near and drawn"), Shows(Base));
	PersonalHealthBars::FCandidate C = Base;
	C.bDrawn = false;
	TestFalse(TEXT("Hidden when not drawn (hidden, or its cell not visible)"), Shows(C));
	C = Base;
	C.DistanceM = 50.f;
	TestTrue(TEXT("Shown at 50 m"), Shows(C));
	C.DistanceM = 50.1f;
	TestFalse(TEXT("Hidden beyond 50 m"), Shows(C));
	C = Base;
	C.bDead = true;
	TestFalse(TEXT("Hidden when dying or a corpse"), Shows(C));
	C = Base;
	C.bHealthKnown = true;
	C.Health = 0.f;
	TestFalse(TEXT("Never an empty bar"), Shows(C));

	// Without the extension: only the selected monster, if it is marked.
	C = Base;
	TestFalse(TEXT("Without the extension: a marked monster not selected has no bar"), Shows(C, false));
	C.bSelected = true;
	TestTrue(TEXT("Without the extension: the selected and marked monster has its bar"), Shows(C, false));
	W.Clock = 300.0;
	PersonalCreatureWatch::OnAttack(Rat, PersonalCreatureWatch::EAttack::Melee, 0);
	PersonalCreatureWatch::OnAttack(Mosswart, PersonalCreatureWatch::EAttack::Melee, 0);
	TArray<PersonalHealthBars::FCandidate> Two = Candidates(10.f, Mosswart);
	TArray<PersonalHealthBars::FChosen> OnlySelected = PersonalHealthBars::Choose(Two, W.Clock, false);
	TestTrue(TEXT("Without the extension: one bar, the selected one"), OnlySelected.Num() == 1 && OnlySelected[0].Guid == Mosswart);
	TestTrue(TEXT("A selected monster that is not marked is no candidate"), !Candidates(10.f, Drudge).ContainsByPredicate([&](const PersonalHealthBars::FCandidate& X) { return X.Guid == Drudge; }));
	TestEqual(TEXT("With the extension: both"), PersonalHealthBars::Choose(Two, W.Clock, true).Num(), 2);

	// 16 nearest of 20.
	TArray<PersonalHealthBars::FCandidate> Many;
	for (int32 I = 0; I < 20; ++I)
	{
		PersonalHealthBars::FCandidate& M = Many.AddDefaulted_GetRef();
		M.Guid = 1000 + I;
		M.LastAttack = W.Clock;
		M.DistanceM = float((I * 7) % 20) + 1.f;
	}
	const TArray<PersonalHealthBars::FChosen> Nearest = PersonalHealthBars::Choose(Many, W.Clock, true);
	TestEqual(TEXT("At most 16"), Nearest.Num(), 16);
	bool bSorted = true;
	for (int32 I = 1; I < Nearest.Num(); ++I)
	{
		bSorted &= Nearest[I - 1].DistanceM <= Nearest[I].DistanceM;
	}
	TestTrue(TEXT("The nearest first"), bSorted);
	TestTrue(TEXT("The 16 nearest (1 to 16 m)"), Nearest.Num() == 16 && Nearest.Last().DistanceM == 16.f);

	// The subscription bits.
	const uint32 Extension = 65535u, Stock = 0u, NoBars = 65535u & ~8192u;
	TestEqual(TEXT("Option and new interface on, the extension: bit 8"), PersonalHealthBars::SubscriptionBits(false, Extension, true), 8u);
	TestEqual(TEXT("Option off: nothing"), PersonalHealthBars::SubscriptionBits(false, Extension, false), 0u);
	TestEqual(TEXT("A server without the extension: nothing"), PersonalHealthBars::SubscriptionBits(false, Stock, true), 0u);
	TestEqual(TEXT("A server without the health-bar flag: nothing"), PersonalHealthBars::SubscriptionBits(false, NoBars, true), 0u);
	TestEqual(TEXT("A headset: nothing added (its own bits as today)"), PersonalHealthBars::SubscriptionBits(true, Extension, true), 0u);
	TestTrue(TEXT("Every marked monster current with the extension"), PersonalHealthBars::AllCurrent(Extension));
	TestFalse(TEXT("Only the selected one without it"), PersonalHealthBars::AllCurrent(Stock));
	{
		FSettingsFixture Settings(TEXT("HealthBarsSubscription.ini"));
		PersonalHealthBars::SetOn(true);
		PersonalHealthBars::SetNewInterfaceForTests(true);
		TestEqual(TEXT("The session's hook: bit 8 with the option in effect"), PersonalHealthBarsSubscription(false, Extension), 8u);
		TestEqual(TEXT("The session's hook: a headset unchanged"), PersonalHealthBarsSubscription(true, Extension), 0u);
		PersonalHealthBars::SetNewInterfaceForTests(false);
		TestEqual(TEXT("The session's hook: nothing with the new interface off"), PersonalHealthBarsSubscription(false, Extension), 0u);
	}
	return true;
}

// The bar against the pieces at every step: 100%, 62%, 18% and just above 0; the fill clipped from the right (never stretched), the line
// untouched; the image centred on the projected point within 1 px and its foot a gap above the selection brackets. The bar does not scale
// with the interface (pre-merge): at every Interface Scale it is the 100% set's pictures (DrawStep).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalHealthBarsPicturesTest, "ACE.Personal.UI.HealthBars.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalHealthBarsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalHealthBarsTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };

	// The rules first (no renderer needed).
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FIntPoint Size = PersonalHealthBars::ImageSizePx(Step);
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		for (const FVector2D Anchor : {FVector2D(400.0, 300.0), FVector2D(400.5, 300.5), FVector2D(401.3, 299.7), FVector2D(10.49, 50.51)})
		{
			const FIntPoint TopLeft = PersonalHealthBars::ImageTopLeftPx(Anchor, Step, 12);
			TestTrue(At + FString::Printf(TEXT(": centred on %.2f within 1 px"), Anchor.X), FMath::Abs(TopLeft.X + Size.X * .5 - Anchor.X) <= 1.0);
			const int32 Pad = FMath::Max(1, FMath::RoundToInt(Step / 100.f));
			const double Gap = (Anchor.Y - 12.0) - (TopLeft.Y + Size.Y - Pad);
			TestTrue(At + FString::Printf(TEXT(": the bar's foot %.1f px above the brackets (gap 4 css px)"), Gap), FMath::Abs(Gap - 4.0 * Step / 100.0) <= 1.0);
		}
		TestEqual(At + TEXT(": nothing at 0"), PersonalHealthBars::FillClipPx(0.f, Step, Size.X), 0);
		TestEqual(At + TEXT(": the whole image at 100%"), PersonalHealthBars::FillClipPx(1.f, Step, Size.X), Size.X);
		TestTrue(At + TEXT(": one pixel of fill just above 0"), PersonalHealthBars::FillClipPx(.001f, Step, Size.X) == FMath::CeilToInt(2.f * Step / 100.f) + 1);
	}
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: the bars' pixels are left to the -RenderOffscreen run."));
		return true;
	}
	const FColor Ground(0x30, 0x30, 0x34);
	const FColor ThinLine(0x90, 0x78, 0x54);
	TArray<FString> Summary = {TEXT("step | share | clip px | pixels like the pieces | line pixels kept | centre - anchor")};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		// The pictures drawn at every step: the 100% set's.
		const int32 Draw = PersonalHealthBars::DrawStep;
		FPicture Empty, Full;
		if (!TestTrue(FString::Printf(TEXT("Pieces at %d%% read"), Draw), LoadPng(PersonalUITestTextures::Png(TEXT("worldbar_health_empty"), Draw), Empty)
			&& LoadPng(PersonalUITestTextures::Png(TEXT("worldbar_health_full"), Draw), Full)))
		{
			continue;
		}
		const FIntPoint Size = PersonalHealthBars::ImageSizePx(Draw);
		TestTrue(FString::Printf(TEXT("%d%%: the baked size %dx%d"), Step, Size.X, Size.Y), Empty.W == Size.X && Empty.H == Size.Y && Full.W == Size.X && Full.H == Size.Y);
		for (const float Share : {1.f, .62f, .18f, .001f})
		{
			const FString At = FString::Printf(TEXT("%d%%, %.1f%%"), Step, Share * 100.f);
			const FVector2D Anchor(100.4, 60.6);
			SPersonalHealthBars::FShown Bar;
			Bar.Guid = 1;
			Bar.Share = Share;
			Bar.Anchor = Anchor;
			Bar.TopLeft = PersonalHealthBars::ImageTopLeftPx(Anchor, Draw, 12);
			const TSharedRef<SPersonalHealthBars> Bars = SNew(SPersonalHealthBars);
			Bars->SetBarsForTests(TArray<SPersonalHealthBars::FShown>{Bar});
			static const FSlateColorBrush GroundBrush(FLinearColor(FColor(0x30, 0x30, 0x34)));
			const FIntPoint Canvas(200, 100);
			const FPicture Pic = Render(SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&GroundBrush).Padding(0.f)]
				+ SOverlay::Slot()[Bars], Canvas);
			SavePng(PictureDir() / FString::Printf(TEXT("HealthBars/%d_%03d.png"), Step, FMath::RoundToInt(Share * 1000.f)), Pic);
			const int32 Clip = PersonalHealthBars::FillClipPx(Share, Draw, Size.X);
			// Every pixel: the full piece left of the clip, the empty one from it on, over the ground (alpha blended).
			int32 Like = 0, Line = 0, LineKept = 0;
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				for (int32 X = 0; X < Size.X; ++X)
				{
					const FColor Piece = X < Clip ? Full.At(X, Y) : Empty.At(X, Y);
					const float A = Piece.A / 255.f;
					const FColor Want(uint8(FMath::RoundToInt(Piece.R * A + Ground.R * (1 - A))), uint8(FMath::RoundToInt(Piece.G * A + Ground.G * (1 - A))),
						uint8(FMath::RoundToInt(Piece.B * A + Ground.B * (1 - A))));
					const FColor Got = Pic.At(Bar.TopLeft.X + X, Bar.TopLeft.Y + Y);
					// Opaque pixels exactly (within 2); see-through ones (the black edge) between the piece and the ground, as the blend's
					// space is the renderer's.
					auto Between = [](int32 V, int32 P, int32 G) { return V >= FMath::Min(P, G) - 3 && V <= FMath::Max(P, G) + 3; };
					Like += Piece.A == 255
						? (FMath::Abs(Got.R - Want.R) <= 2 && FMath::Abs(Got.G - Want.G) <= 2 && FMath::Abs(Got.B - Want.B) <= 2 ? 1 : 0)
						: (Between(Got.R, Piece.R, Ground.R) && Between(Got.G, Piece.G, Ground.G) && Between(Got.B, Piece.B, Ground.B) ? 1 : 0);
					if (Empty.At(X, Y) == FColor(ThinLine.R, ThinLine.G, ThinLine.B, 255) && Full.At(X, Y) == Empty.At(X, Y))
					{
						++Line;
						LineKept += FMath::Abs(Got.R - ThinLine.R) <= 2 && FMath::Abs(Got.G - ThinLine.G) <= 2 && FMath::Abs(Got.B - ThinLine.B) <= 2 ? 1 : 0;
					}
				}
			}
			TestEqual(At + TEXT(": every pixel as the pieces, clipped (never stretched)"), Like, Size.X * Size.Y);
			TestEqual(At + TEXT(": the line untouched"), LineKept, Line);
			// Nothing drawn outside the image.
			int32 Outside = 0;
			for (int32 Y = 0; Y < Canvas.Y; ++Y)
			{
				for (int32 X = 0; X < Canvas.X; ++X)
				{
					const bool bIn = X >= Bar.TopLeft.X && X < Bar.TopLeft.X + Size.X && Y >= Bar.TopLeft.Y && Y < Bar.TopLeft.Y + Size.Y;
					const FColor P = Pic.At(X, Y);
					Outside += !bIn && (FMath::Abs(P.R - Ground.R) > 2 || FMath::Abs(P.G - Ground.G) > 2 || FMath::Abs(P.B - Ground.B) > 2) ? 1 : 0;
				}
			}
			TestEqual(At + TEXT(": nothing drawn outside the image"), Outside, 0);
			// Centred on the anchor: the drawn image's columns.
			int32 MinX = MAX_int32, MaxX = MIN_int32;
			const int32 MidY = Bar.TopLeft.Y + Size.Y / 2;
			for (int32 X = 0; X < Canvas.X; ++X)
			{
				const FColor P = Pic.At(X, MidY);
				if (FMath::Abs(P.R - Ground.R) > 2 || FMath::Abs(P.G - Ground.G) > 2 || FMath::Abs(P.B - Ground.B) > 2)
				{
					MinX = FMath::Min(MinX, X);
					MaxX = FMath::Max(MaxX, X);
				}
			}
			const double Centre = (MinX + MaxX + 1) / 2.0;
			TestTrue(At + FString::Printf(TEXT(": centred on the projected point within 1 px (%.2f against %.2f)"), Centre, Anchor.X), FMath::Abs(Centre - Anchor.X) <= 1.0);
			Summary.Add(FString::Printf(TEXT("%d | %.1f%% | %d | %d of %d | %d of %d | %+.2f"), Step, Share * 100.f, Clip, Like, Size.X * Size.Y, LineKept, Line, Centre - Anchor.X));
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(PictureDir() / TEXT("HealthBars/Summary.txt")));
	AddInfo(FString::Join(Summary, TEXT("\n")));
	return true;
}
#endif
