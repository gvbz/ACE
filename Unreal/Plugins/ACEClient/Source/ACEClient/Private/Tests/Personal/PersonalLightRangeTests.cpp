#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Dat/ACEDatDatabase.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalWorldIndex.h"
#include "Tests/ACETestDatDirectory.h"
#include "Tests/Personal/PersonalLightRange.h"

namespace PersonalLightRangeTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	FString Scratch(const TCHAR* Name) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation") / Name); }
	/** The compare script, local to this fork's working copy (Personal\Tools); empty when it is not there. */
	FString CompareScript()
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Personal/Tools/Compare-LightRange.py"));
		return FPaths::FileExists(Path) ? Path : FString();
	}
}

/**
 * The light range itself (plan 67): every kind near and far, the towns, the table, the header and the crops, into the folder given by
 * -LightRangeOut=. Run by Personal\Tools\Run-LightRange.ps1, offscreen; without -LightRangeOut it does nothing. Not part of ACE.Personal.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLightRangeRunTest, "ACE.Measure.LightRange", PersonalLightRangeTests::Flags)
bool FPersonalLightRangeRunTest::RunTest(const FString& Parameters)
{
	const PersonalLightRange::FOptions Options = PersonalLightRange::OptionsFromCommandLine();
	if (Options.Out.IsEmpty())
	{
		AddInfo(TEXT("No -LightRangeOut=<folder>: nothing is run (Personal\\Tools\\Run-LightRange.ps1 gives it)"));
		return true;
	}
	PersonalLightRange::Run(*this, Options);
	return !HasAnyErrors();
}

/** Every kind of the far lights' table has a host in the range, or is listed with the reason it has none. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLightRangePlanTest, "ACE.Personal.LightRange.Plan", PersonalLightRangeTests::Flags)
bool FPersonalLightRangePlanTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLights;
	using namespace PersonalLightRange;
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	TArray<PersonalFarLightsReach::FOpening> Openings;
	PersonalWorldIndex::FIndex Pack;
	if (!TestTrue(TEXT("The lights are read"), PersonalFarLightsReach::Run(Cell, Portal, Ways, nullptr, nullptr, &Openings) && PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	MakeIndex(MoveTemp(Pack.Lights), &Facts, Index, MoveTemp(Openings), Ways);
	const TArray<FPlanned> Planned = Plan(Index, 2);
	TestEqual(TEXT("A plan for every kind"), Planned.Num(), Index.Kinds.Num());
	int32 Objects = 0, Rooms = 0, Flames = 0;
	for (int32 I = 0; I < Planned.Num(); ++I)
	{
		const FPlanned& P = Planned[I];
		TestEqual(TEXT("In the index's order"), P.Kind, I);
		const FKindInfo& Kind = Index.Kinds[P.Kind];
		if (P.Host == EHost::None)
		{
			TestFalse(FString::Printf(TEXT("%08X is listed with a reason"), Kind.Setup), P.Reason.IsEmpty());
			AddInfo(FString::Printf(TEXT("Not hosted: %08X%s %s: %s"), Kind.Setup, Kind.bRoom ? TEXT(" room") : TEXT(""), *Kind.Name, *P.Reason));
			continue;
		}
		TestEqual(FString::Printf(TEXT("%08X: a room kind at an opening, an outdoor kind as an object"), Kind.Setup), P.Host == EHost::Room, Kind.bRoom);
		if (P.Host == EHost::Room)
		{
			++Rooms;
			TestTrue(TEXT("Its opening is lit by it"), Index.Openings.IsValidIndex(P.Item) && Index.OpeningKind[1][P.Item] == P.Kind);
		}
		else
		{
			++Objects;
			Flames += Kind.bFlame;
			TestTrue(TEXT("Its light is of the kind"), Index.Lights.IsValidIndex(P.Item) && Index.Kind[P.Item] == P.Kind);
		}
	}
	AddInfo(FString::Printf(TEXT("Light range plan: %d kinds, %d as objects (%d with a flame), %d at openings, %d not hosted"), Planned.Num(), Objects, Flames, Rooms, Planned.Num() - Objects - Rooms));
	TestTrue(TEXT("Most kinds are hosted"), Objects + Rooms >= Planned.Num() * 9 / 10);
	TestTrue(TEXT("Room kinds are hosted at openings"), Rooms > 0);
	return !HasAnyErrors();
}

/** The range on one kind of each host: the scene builds, the table has a row per kind and view, every crop and the header are written. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLightRangeTableTest, "ACE.Personal.LightRange.Table", PersonalLightRangeTests::Flags)
bool FPersonalLightRangeTableTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLightRange;
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: the range is not drawn"));
		return true;
	}
	FOptions Options;
	Options.Out = PersonalLightRangeTests::Scratch(TEXT("LightRangeTable"));
	IFileManager::Get().DeleteDirectory(*Options.Out, false, true);
	Options.bSample = true;
	Options.bTowns = false;
	Options.Commit = TEXT("test");
	if (!TestTrue(TEXT("The scene builds"), Run(*this, Options))) return false;
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(Options.Out / TEXT("kinds.tsv")));
	if (!TestEqual(TEXT("A header line and a row per kind and view"), Lines.Num(), 1 + 3 * Views)) return false;
	TSet<FString> Hosts;
	for (int32 I = 1; I < Lines.Num(); ++I)
	{
		TArray<FString> Cells;
		Lines[I].ParseIntoArray(Cells, TEXT("\t"), false);
		if (!TestEqual(TEXT("Every column"), Cells.Num(), 27)) continue;
		Hosts.Add(Cells[6]);
		TestFalse(FString::Printf(TEXT("%s %s has its numbers"), *Cells[1], *Cells[7]), Cells[9].IsEmpty());
		TestTrue(FString::Printf(TEXT("and its crop %s"), *Cells[24]), FPaths::FileExists(Options.Out / Cells[24]));
		TestTrue(FString::Printf(TEXT("%s: how its far light hands off"), *Cells[1]), Cells[6] == TEXT("object") ? (Cells[26] == TEXT("binds") || Cells[26].StartsWith(TEXT("no:"))) : Cells[26].StartsWith(TEXT("by distance")));
	}
	TestTrue(TEXT("An object with a flame, one without and a room"), Hosts.Contains(TEXT("object")) && Hosts.Contains(TEXT("object, no flame")) && Hosts.Contains(TEXT("room")));
	FString Header;
	TestTrue(TEXT("The header is written, with the fog and the far lights' values"), FFileHelper::LoadFileToString(Header, *(Options.Out / TEXT("header.tsv"))) && Header.Contains(TEXT("\nfog\t")) && Header.Contains(TEXT("personal.FarLights.Strength\t")));
	// The near view of a flame shows the client's flame, and its far view the far light.
	for (int32 I = 1; I < Lines.Num(); ++I)
	{
		TArray<FString> Cells;
		Lines[I].ParseIntoArray(Cells, TEXT("\t"), false);
		if (Cells.Num() == 27 && Cells[6] == TEXT("object") && (Cells[7] == TEXT("near") || Cells[7] == TEXT("past_cut")))
			TestTrue(FString::Printf(TEXT("The flame's %s view has light"), *Cells[7]), FCString::Atof(*Cells[9]) > .01f);
	}
	return !HasAnyErrors();
}

/**
 * The client's additive flames are drawn as the game shows them: Yellow Fire 020005B2, a single glow particle, was almost dark when the
 * range captured linear light (0.019 at its near view; the client's particle pass only runs for SCS_FinalColorLDR). Its near view has
 * its light now, and its far light hands off at its real place.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLightRangeParticlesTest, "ACE.Personal.LightRange.Particles", PersonalLightRangeTests::Flags)
bool FPersonalLightRangeParticlesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLightRange;
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: the range is not drawn"));
		return true;
	}
	FOptions Options;
	Options.Out = PersonalLightRangeTests::Scratch(TEXT("LightRangeParticles"));
	IFileManager::Get().DeleteDirectory(*Options.Out, false, true);
	Options.Probe = {0x020005B2};
	Options.bTowns = false;
	Options.Commit = TEXT("test");
	if (!TestTrue(TEXT("The scene builds"), Run(*this, Options))) return false;
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(Options.Out / TEXT("kinds.tsv")));
	bool bFound = false;
	for (int32 I = 1; I < Lines.Num(); ++I)
	{
		TArray<FString> Cells;
		Lines[I].ParseIntoArray(Cells, TEXT("\t"), false);
		if (Cells.Num() != 27 || Cells[1] != TEXT("020005B2") || Cells[7] != TEXT("near")) continue;
		bFound = true;
		AddInfo(FString::Printf(TEXT("Yellow Fire near: peak %s, handoff %s"), *Cells[9], *Cells[26]));
		TestTrue(TEXT("Its near view has the client's flame (0.019 before)"), FCString::Atof(*Cells[9]) > .08f);
		TestEqual(TEXT("Its far light hands off at its real place"), Cells[26], FString(TEXT("binds")));
	}
	TestTrue(TEXT("Its near view is in the table"), bFound);
	FString Header;
	TestTrue(TEXT("The header names the capture"), FFileHelper::LoadFileToString(Header, *(Options.Out / TEXT("header.tsv"))) && Header.Contains(TEXT("SCS_FinalColorLDR")));
	return !HasAnyErrors();
}

/** The compare (Personal\Tools\Compare-LightRange.py) lists a kind whose far light changed, and no other. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLightRangeCompareTest, "ACE.Personal.LightRange.Compare", PersonalLightRangeTests::Flags)
bool FPersonalLightRangeCompareTest::RunTest(const FString& Parameters)
{
	const FString Script = PersonalLightRangeTests::CompareScript();
	if (Script.IsEmpty())
	{
		AddInfo(TEXT("Personal\\Tools\\Compare-LightRange.py is not in this working copy: nothing to check"));
		return true;
	}
	const FString Root = PersonalLightRangeTests::Scratch(TEXT("LightRangeCompare"));
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	const FString Head = TEXT("kind\tsetup\troom\tname\tlights\ttuned\thost\tview\tdistance_m\tpeak\tr_half_m\tr_tenth_m\tr_30_m\thalo_level\tsum\tcolor\tstrength\tsize\theight\tcore_strength\tcore_size\thalo_strength\thalo_size\ttwinkle\tcrop\tnote\n");
	auto Write = [&](const TCHAR* Name, float ChangedPeak)
	{
		FString Tsv = Head;
		const TCHAR* Views[] = {TEXT("near"), TEXT("past_cut"), TEXT("300m"), TEXT("1km")};
		for (int32 Kind = 0; Kind < 3; ++Kind)
			for (int32 V = 0; V < 4; ++V)
			{
				const float Peak = (Kind == 1 && V > 0) ? ChangedPeak : .5f;
				Tsv += FString::Printf(TEXT("%d\t0200%04X\tno\tKind %d\t10\tno\tobject\t%s\t100.0\t%.5f\t0.300\t0.600\t1.000\t0.05000\t12.0000\tFFAA55\t1\t1\t1\t1\t1\t1\t1\tyes\t\t\n"), Kind, Kind, Kind, Views[V], Peak);
			}
		const FString Folder = Root / Name;
		FFileHelper::SaveStringToFile(Tsv, *(Folder / TEXT("kinds.tsv")));
		FFileHelper::SaveStringToFile(TEXT("commit\ttest\n"), *(Folder / TEXT("header.tsv")));
		FFileHelper::SaveStringToFile(TEXT("town\ttime\tmean\tbright_points\tbright_light\tsprites\teye\tyaw\tpicture\n"), *(Folder / TEXT("towns.tsv")));
		return Folder;
	};
	const FString A = Write(TEXT("a"), .5f), B = Write(TEXT("b"), .8f), Out = Root / TEXT("compare.md");
	int32 Code = -1;
	FString StdOut, StdErr;
	FPlatformProcess::ExecProcess(TEXT("python"), *FString::Printf(TEXT("-I \"%s\" \"%s\" \"%s\" --out \"%s\" --no-sheet"), *Script, *A, *B, *Out), &Code, &StdOut, &StdErr);
	if (!TestEqual(TEXT("The compare runs"), Code, 0)) { AddInfo(StdOut + StdErr); return false; }
	FString Report;
	if (!TestTrue(TEXT("It writes its report"), FFileHelper::LoadFileToString(Report, *Out))) return false;
	TestTrue(TEXT("The changed kind is listed"), Report.Contains(TEXT("02000001")));
	TestFalse(TEXT("and the unchanged ones are not"), Report.Contains(TEXT("02000000")) || Report.Contains(TEXT("02000002")));
	TestTrue(TEXT("with what moved: the far view's brightness"), Report.Contains(TEXT("brightness")));
	return !HasAnyErrors();
}
#endif
