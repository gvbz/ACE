#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsTable.h"

/**
 * Untuned Halo Strength and Size: on the halo of the kinds not tuned by hand, and of no other; in a kind's own values from the
 * moment a kind slider changes it, with no jump; kept in the file beside the others. The live values are put back at the end.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsUntunedTest, "ACE.Personal.FarLights.Untuned",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalFarLightsUntunedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLights;
	using namespace PersonalFarLightsTable;
	constexpr uint32 Hand = 0x020005D8, Plain = 0x02000469, Room = 0x02000AAA;

	// Three kinds, a light each: one tuned by hand and an effect flame's outdoors, and a room light at an opening.
	TArray<PersonalWorldIndex::FLight> Lights;
	TMap<uint64, FFact> Facts;
	for (const uint32 Setup : {Hand, Plain})
	{
		PersonalWorldIndex::FLight& Light = Lights.AddDefaulted_GetRef();
		Light.Landblock = 0x6464;
		Light.Source = PersonalWorldIndex::ESource::StaticObject;
		Light.Place = FVector3f(Setup == Hand ? 10.f : 50.f, 20.f, 3.f);
		Light.Color = 0xFFFF9650;
		Light.Intensity = 100.f;
		Light.Falloff = 6.f;
		FFact& Fact = Facts.Add(PersonalFarLightsReach::Key(Light.Landblock, Light.Place, Light.Color));
		Fact.Setup = Setup;
		Fact.bFlame = true;
		Fact.bEffect = Setup == Plain;
		Fact.Flame.Base = Fact.Flame.Core = Light.Place;
		Fact.Flame.Height = 1.f;
		Fact.Flame.Width = .5f;
	}
	TArray<PersonalFarLightsReach::FOpening> Openings;
	PersonalFarLightsReach::FOpening& Opening = Openings.AddDefaulted_GetRef();
	Opening.Landblock = 0x6C64;
	Opening.Normal = FVector3f(1.f, 0.f, 0.f);
	for (auto& Lit : Opening.Lit)
	{
		Lit.Brightness = 1.f;
		Lit.Color = FLinearColor(1.f, .6f, .2f);
		Lit.Setup = Room;
		Lit.Falloff = 6.f;
		Lit.Lights = 1;
	}
	FIndex Index;
	MakeIndex(MoveTemp(Lights), &Facts, Index, MoveTemp(Openings));
	if (!TestEqual(TEXT("Three kinds"), Index.Kinds.Num(), 3)) return false;

	FTable Kinds;
	FKindValues Tuned1, Start1, Start2;
	Tuned1.Strength = .3f;
	Tuned1.HaloStrength = .2f;
	Tuned1.HaloSize = 1.5f;
	Start1.bTuned = Start2.bTuned = false;
	Start1.Strength = .46f;
	Start1.CoreStrength = 4.f;
	Start1.CoreSize = .75f;
	Kinds.Kinds.Add(Key(Hand, false), Tuned1);
	Kinds.Kinds.Add(Key(Plain, false), Start1);
	Kinds.Kinds.Add(Key(Room, true), Start2);

	TArray<FString> Names = {TEXT("KindStrength"), TEXT("KindSize"), TEXT("KindHeight"), TEXT("KindTwinkle"), TEXT("KindCoreStrength"), TEXT("KindCoreSize"), TEXT("KindHaloStrength"), TEXT("KindHaloSize")};
	for (const TCHAR* Name : GlobalNames()) Names.Add(Name);
	TArray<TPair<IConsoleVariable*, FString>> Saved;
	auto Variable = [](const TCHAR* Name) { return IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("personal.FarLights.")) + Name)); };
	for (const FString& Name : Names)
	{
		IConsoleVariable* Found = Variable(*Name);
		if (!TestNotNull(*Name, Found)) return false;
		Saved.Emplace(Found, Found->GetString());
	}
	const FTable TableBefore = *Current();
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalFarLightsUntuned.json");
	ON_SCOPE_EXIT
	{
		Untune();
		Replace(FTable(TableBefore));
		for (const auto& S : Saved) S.Key->Set(*S.Value, ECVF_SetByConsole);
		IFileManager::Get().Delete(*Path);
	};
	auto Set = [&](const TCHAR* Name, const TCHAR* Value) { Variable(Name)->Set(Value, ECVF_SetByConsole); };
	TestTrue(TEXT("Untuned Halo Strength starts at 0.5, Untuned Halo Size at 1"), FCString::Atof(*Variable(TEXT("UntunedHaloStrength"))->GetDefaultValue()) == .5f && FCString::Atof(*Variable(TEXT("UntunedHaloSize"))->GetDefaultValue()) == 1.f);
	Untune();
	Replace(FTable(Kinds));

	// Drawn as the client does it: the live rules, the sprites, by their kind.
	auto Draw = [&]()
	{
		FSettings With = Settings();
		With.RoomLights = 2;
		With.RoomStrength = 1.f;
		TArray<FSprite> Sprites;
		Build(Index, FIntPoint(100, 100), Rules(With), Sprites);
		TMap<uint32, FSprite> By;
		for (const FSprite& Sprite : Sprites) By.Add(Sprite.bRoom ? Room : Sprite.Setup, Sprite);
		return By;
	};
	auto SameButHalo = [](const FSprite& A, const FSprite& B)
	{
		return A.Brightness == B.Brightness && A.Radius == B.Radius && A.Width == B.Width && A.Height == B.Height && A.CoreStrength == B.CoreStrength && A.CoreSize == B.CoreSize && A.bTwinkle == B.bTwinkle;
	};
	Set(TEXT("UntunedHaloStrength"), TEXT("1"));
	Set(TEXT("UntunedHaloSize"), TEXT("1"));
	const TMap<uint32, FSprite> Whole = Draw();
	if (!TestEqual(TEXT("A sprite of each kind"), Whole.Num(), 3)) return false;
	Set(TEXT("UntunedHaloStrength"), TEXT("0.35"));
	Set(TEXT("UntunedHaloSize"), TEXT("0.1"));
	const TMap<uint32, FSprite> Less = Draw();
	if (!TestEqual(TEXT("and with the untuned values"), Less.Num(), 3)) return false;
	TestTrue(TEXT("The tuned kind's halo is its own"), Less[Hand].HaloStrength == .2f && Less[Hand].HaloSize == 1.5f && Whole[Hand].HaloStrength == .2f && Whole[Hand].HaloSize == 1.5f);
	for (const uint32 Setup : {Plain, Room})
	{
		TestEqual(FString::Printf(TEXT("%08X, not tuned: its halo at 0.35"), Setup), Less[Setup].HaloStrength, .35f * Whole[Setup].HaloStrength, 1e-6f);
		TestEqual(TEXT("and a tenth as wide"), Less[Setup].HaloSize, .1f * Whole[Setup].HaloSize, 1e-6f);
	}
	for (const uint32 Setup : {Hand, Plain, Room}) TestTrue(TEXT("Nothing else of a kind changes"), SameButHalo(Less[Setup], Whole[Setup]));
	TestTrue(TEXT("The table keeps the kind's own values"), Current()->Of(Plain, false).HaloStrength == 1.f && Current()->Of(Plain, false).HaloSize == 1.f);

	// Chosen but not changed: still not tuned; its sliders have the halo as it is drawn.
	const FString Text = TEXT("Yellow Flame 02000469 (outdoor, 1), effect flame");
	Tune(Plain, false, Text);
	const FTablePtr Before = Current();
	Sync();
	TestTrue(TEXT("Choosing a kind changes nothing"), Current() == Before && !Current()->Of(Plain, false).bTuned);
	TestEqual(TEXT("Its line says untuned"), Variable(TEXT("Tuned"))->GetString(), Text + TEXT(", untuned"));
	TestEqual(TEXT("Kind Halo Strength shows what is drawn"), Variable(TEXT("KindHaloStrength"))->GetFloat(), .35f, 1e-6f);
	// An untuned slider moved meanwhile: the kind follows, and is not tuned by it.
	Set(TEXT("UntunedHaloStrength"), TEXT("0.55"));
	Set(TEXT("UntunedHaloSize"), TEXT("0.35"));
	Sync();
	TestTrue(TEXT("An untuned slider does not tune the kind"), Current() == Before);
	TestTrue(TEXT("its sliders follow"), FMath::IsNearlyEqual(Variable(TEXT("KindHaloStrength"))->GetFloat(), .55f, 1e-6f) && FMath::IsNearlyEqual(Variable(TEXT("KindHaloSize"))->GetFloat(), .35f, 1e-6f));
	const TMap<uint32, FSprite> Chosen = Draw();

	// Tuned: a slider that is not the halo's. The untuned values are in its own now, and its halo does not jump.
	Set(TEXT("KindStrength"), TEXT("0.4"));
	Sync();
	const FKindValues Mine = Current()->Of(Plain, false);
	TestTrue(TEXT("A kind slider tunes it"), Mine.bTuned && Mine.Strength == .4f);
	TestTrue(TEXT("with the untuned values in its own"), FMath::IsNearlyEqual(Mine.HaloStrength, .55f, 1e-6f) && FMath::IsNearlyEqual(Mine.HaloSize, .35f, 1e-6f));
	TestTrue(TEXT("The rest as it was"), Mine.Size == Start1.Size && Mine.CoreStrength == Start1.CoreStrength && Mine.CoreSize == Start1.CoreSize && Mine.Height == Start1.Height && Mine.bTwinkle);
	TestEqual(TEXT("Its line no longer says untuned"), Variable(TEXT("Tuned"))->GetString(), Text);
	const TMap<uint32, FSprite> After = Draw();
	TestEqual(TEXT("The halo looks the same: its strength"), After[Plain].HaloStrength, Chosen[Plain].HaloStrength, 1e-6f);
	TestEqual(TEXT("and its size"), After[Plain].HaloSize, Chosen[Plain].HaloSize, 1e-6f);
	Set(TEXT("UntunedHaloStrength"), TEXT("2"));
	Sync();
	TestEqual(TEXT("The untuned values no longer act on it"), Draw()[Plain].HaloStrength, After[Plain].HaloStrength);
	TestEqual(TEXT("but on the other one still"), Draw()[Room].HaloStrength, 2.f);

	// Tuned by the halo's own slider: the value set is the value drawn.
	Tune(Room, true, TEXT("Yellow Room Light 02000AAA (room, 1)"));
	TestTrue(TEXT("The room kind is untuned"), Variable(TEXT("Tuned"))->GetString().EndsWith(TEXT("(room, 1), untuned")));
	Set(TEXT("KindHaloStrength"), TEXT("1.9"));
	Sync();
	TestTrue(TEXT("Kind Halo Strength 1.9 is drawn at 1.9"), Draw()[Room].HaloStrength == 1.9f && Current()->Of(Room, true).bTuned);

	// Kept: the untuned values beside the others, a kind not tuned with its own values. An older file: the defaults.
	Replace(FTable(Kinds));
	Set(TEXT("UntunedHaloStrength"), TEXT("0.35"));
	FFile File;
	if (!TestTrue(TEXT("Saved and read"), Save(Path, [](uint32, bool) { return FString(); }) && Read(Path, File))) return false;
	TestTrue(TEXT("The file has both"), FMath::IsNearlyEqual(File.Global.FindRef(TEXT("UntunedHaloStrength")), .35, 1e-6) && FMath::IsNearlyEqual(File.Global.FindRef(TEXT("UntunedHaloSize")), .35, 1e-6));
	TestEqual(TEXT("and the same kinds"), File.Table.Kinds.Num(), Kinds.Kinds.Num());
	for (const auto& Pair : Kinds.Kinds)
		TestTrue(TEXT("each with its own values, tuned or not as it was"), File.Table.Kinds.Contains(Pair.Key) && File.Table.Kinds[Pair.Key].SameValues(Pair.Value) && File.Table.Kinds[Pair.Key].bTuned == Pair.Value.bTuned);
	File.Global.Remove(TEXT("UntunedHaloStrength"));
	File.Global.Remove(TEXT("UntunedHaloSize"));
	if (!TestTrue(TEXT("A file without them loads"), Write(Path, File) && Load(Path))) return false;
	TestTrue(TEXT("They are at their defaults"), Untuned().HaloStrength == .5f && Untuned().HaloSize == 1.f);

	// Out of range.
	Set(TEXT("UntunedHaloStrength"), TEXT("9"));
	Set(TEXT("UntunedHaloSize"), TEXT("0"));
	TestTrue(TEXT("0 to 2 and 0.1 to 2"), Rules(Settings()).Untuned == FUntuned{2.f, .1f});
	return !HasAnyErrors();
}
#endif
