#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Personal/PersonalDatKey.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalFarTerrainDetail.h"
#include "Personal/PersonalHorizon.h"
#include "Personal/PersonalWorldIndex.h"
#include "Personal/PersonalWorldPack.h"
#include "Personal/PersonalWorldPackSubsystem.h"
#include "Async/ParallelFor.h"
#include "Async/TaskGraphInterfaces.h"
#include "Dat/ACEDatDatabase.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Tests/ACETestDatDirectory.h"
#include "UObject/StrongObjectPtr.h"

namespace PersonalWorldPackTests
{
	using ELayer = EPersonalWorldLayer;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	const TCHAR* const CellName = TEXT("client_cell_1.dat");
	const TCHAR* const PortalName = TEXT("client_portal.dat");

	/** A new folder for one test, deleted with it. */
	struct FTestFolder
	{
		FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/WorldPack_") + FGuid::NewGuid().ToString());
		FTestFolder() { IFileManager::Get().MakeDirectory(*Path, true); }
		~FTestFolder() { IFileManager::Get().DeleteDirectory(*Path, false, true); }
		TArray<FString> Files() const
		{
			TArray<FString> Names;
			IFileManager::Get().FindFiles(Names, *(Path / TEXT("*")), true, false);
			Names.Sort();
			return Names;
		}
	};

	/** Adds one to the date of the first entry in a DAT's root directory node. Only for copies. */
	bool ChangeOneEntry(const FString& Path)
	{
		const TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, true, true));
		if (!File) return false;
		auto Word = [&](int64 At)
		{
			uint32 Value = 0;
			File->Seek(At);
			File->Read(reinterpret_cast<uint8*>(&Value), sizeof(Value));
			return Value;
		};
		const uint32 BlockSize = Word(FACEDatDatabase::HeaderOffset + 4);
		uint32 Sector = Word(FACEDatDatabase::HeaderOffset + 8 * 4);
		// 62 branches, the entry count, then the entry: flags, id, offset, size, date, iteration. A sector starts with the next one's address.
		uint32 Offset = 62 * 4 + 4 + 4 * 4;
		while (BlockSize > 8 && Offset >= BlockSize - 4)
		{
			Sector = Word(Sector);
			Offset -= BlockSize - 4;
		}
		const int64 At = int64(Sector) + 4 + Offset;
		const uint32 Date = Word(At) + 1;
		return File->Seek(At) && File->Write(reinterpret_cast<const uint8*>(&Date), sizeof(Date));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalWorldPackKeyTest, "ACE.Personal.WorldPack.Key", PersonalWorldPackTests::Flags)
bool FPersonalWorldPackKeyTest::RunTest(const FString& Parameters)
{
	using namespace PersonalWorldPackTests;
	const FString Retail = ACETestDatDirectory();
	double Start = FPlatformTime::Seconds();
	const uint64 Key = PersonalDatKey::OfWorld(Retail);
	AddInfo(FString::Printf(TEXT("World key %016llX in %.2f s"), Key, FPlatformTime::Seconds() - Start));
	if (!TestTrue(TEXT("The retail DAT files have a key"), Key != 0)) return false;
	Start = FPlatformTime::Seconds();
	TestEqual(TEXT("The key is stable"), PersonalDatKey::OfWorld(Retail), Key);
	TestTrue(TEXT("A second question does not open the DAT files"), FPlatformTime::Seconds() - Start < .05);
	TestEqual(TEXT("No key without DAT files"), PersonalDatKey::OfWorld(Retail / TEXT("NoSuchFolder")), uint64(0));

	// A copy in another folder, with other times.
	FTestFolder Folder;
	const FString Cell = Folder.Path / CellName, Portal = Folder.Path / PortalName;
	const bool bCopied = IFileManager::Get().Copy(*Cell, *(Retail / CellName), true, true) == COPY_OK && IFileManager::Get().Copy(*Portal, *(Retail / PortalName), true, true) == COPY_OK;
	if (!TestTrue(TEXT("The DAT files are copied"), bCopied)) return false;
	IFileManager::Get().SetTimeStamp(*Cell, FDateTime(2003, 2, 1));
	IFileManager::Get().SetTimeStamp(*Portal, FDateTime(2004, 3, 2));
	TestTrue(TEXT("The copy has another time"), IFileManager::Get().GetTimeStamp(*Cell) != IFileManager::Get().GetTimeStamp(*(Retail / CellName)));
	TestEqual(TEXT("A copy in another folder with another time has the same key"), PersonalDatKey::OfWorld(Folder.Path), Key);
	uint64 Before = 0, Again = 0;
	{
		FACEDatDatabase One, Two;
		if (!TestTrue(TEXT("Both cell DATs open"), One.Open(Retail / CellName) && Two.Open(Cell))) return false;
		Before = One.GetSourceFingerprint();
		Again = Two.GetSourceFingerprint();
	}
	TestEqual(TEXT("The client's fingerprint is the same for the copy"), Again, Before);
	TestEqual(TEXT("It is the number the world key is made of"), PersonalDatKey::OfFile(Cell), Before);

	// One entry of the copy's file table changed.
	if (!TestTrue(TEXT("The copy's file table is changed"), ChangeOneEntry(Cell))) return false;
	IFileManager::Get().SetTimeStamp(*Cell, FDateTime(2005, 4, 3));
	const uint64 Changed = PersonalDatKey::OfFile(Cell);
	TestTrue(TEXT("A changed entry gives another fingerprint"), Changed != 0 && Changed != Before);
	TestTrue(TEXT("A changed entry gives another world key"), PersonalDatKey::OfWorld(Folder.Path) != Key);

	// Each thing the table's hash is made of, and what it is not made of.
	TMap<uint32, FACEDatFileEntry> Table, Reversed;
	for (uint32 I = 1; I <= 100; ++I) Table.Add(I, {I, I * 1024, I * 10, I * 100, I});
	for (uint32 I = 100; I >= 1; --I) Reversed.Add(I, Table[I]);
	const uint64 Own = PersonalDatKey::OfTable(7, Table);
	TestEqual(TEXT("The order of the table does not matter"), PersonalDatKey::OfTable(7, Reversed), Own);
	Reversed[50].FileOffset += 1024;
	TestEqual(TEXT("A file's place in the DAT does not matter"), PersonalDatKey::OfTable(7, Reversed), Own);
	TestTrue(TEXT("The iteration matters"), PersonalDatKey::OfTable(8, Table) != Own);
	auto Differs = [&](TFunctionRef<void(TMap<uint32, FACEDatFileEntry>&)> Change) { auto Other = Table; Change(Other); return PersonalDatKey::OfTable(7, Other) != Own; };
	TestTrue(TEXT("A size matters"), Differs([](auto& T) { ++T[50].FileSize; }));
	TestTrue(TEXT("A date matters"), Differs([](auto& T) { ++T[50].Date; }));
	TestTrue(TEXT("A file's iteration matters"), Differs([](auto& T) { ++T[50].Iteration; }));
	TestTrue(TEXT("A missing file matters"), Differs([](auto& T) { T.Remove(50); }));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalWorldPackOldFilesTest, "ACE.Personal.WorldPack.OldFiles", PersonalWorldPackTests::Flags)
bool FPersonalWorldPackOldFilesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalWorldPackTests;
	FTestFolder Folder;
	auto Put = [&](const FString& Name) { FFileHelper::SaveStringToFile(TEXT("x"), *(Folder.Path / Name)); return Name; };
	constexpr uint64 Now = 0xAAAA, Old = 0xBBBB, Art = 0x1111, OtherArt = 0x2222;
	TArray<FString> Stay;
	const FString Bake = Put(PersonalDatKey::FileName(TEXT("FarTerrain"), Now, Art));
	Stay.Add(Bake);
	Stay.Add(Put(PersonalDatKey::FileName(TEXT("FarTerrain"), Now, OtherArt)));
	Stay.Add(Put(TEXT("FarTerrain_notes.bin")));
	Stay.Add(Put(TEXT("UI_0123456789ABCDEF.bin")));
	Put(PersonalDatKey::FileName(TEXT("FarTerrain"), Old, Art));
	Put(TEXT("FarTerrain_FAA78ABA72D42C75.bin")); // the name from before the content key
	const FString Tiles = Put(PersonalDatKey::FileName(TEXT("FarTerrainTiles"), Now, Art)), OldTiles = Put(PersonalDatKey::FileName(TEXT("FarTerrainTiles"), Old, Art));
	const FString Pack = Put(PersonalDatKey::FileName(TEXT("WorldPack"), Now)), OldPack = Put(PersonalDatKey::FileName(TEXT("WorldPack"), Old));

	TestEqual(TEXT("The older bake and the old name go"), PersonalDatKey::RemoveOlder(Folder.Path / Bake), 2);
	TArray<FString> Left = Stay;
	Left.Append({Tiles, OldTiles, Pack, OldPack});
	Left.Sort();
	TestTrue(TEXT("Another artwork, the tiles, the pack and other files stay"), Folder.Files() == Left);
	TestEqual(TEXT("The older tiles go"), PersonalDatKey::RemoveOlder(Folder.Path / Tiles), 1);
	TestEqual(TEXT("The older pack goes"), PersonalDatKey::RemoveOlder(Folder.Path / Pack), 1);
	Left.Remove(OldTiles);
	Left.Remove(OldPack);
	TestTrue(TEXT("Nothing else goes"), Folder.Files() == Left);
	TestEqual(TEXT("A name without a key removes nothing"), PersonalDatKey::RemoveOlder(Folder.Path / TEXT("FarTerrain_notes.bin")), 0);
	return !HasAnyErrors();
}

/** The pack from nothing, from its file, with one layer of another version, and through the subsystem. Its folder is its own. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalWorldPackFileTest, "ACE.Personal.WorldPack.File", PersonalWorldPackTests::Flags)
bool FPersonalWorldPackFileTest::RunTest(const FString& Parameters)
{
	using namespace PersonalWorldPackTests;
	FTestFolder Folder;
	PersonalWorldPack::FSource Source;
	Source.DatDirectory = ACETestDatDirectory();
	Source.Folder = Folder.Path;
	Source.Artwork = ACELegionsSky::ActiveEnvironment();
	const uint64 Key = PersonalDatKey::OfWorld(Source.DatDirectory);
	if (!TestTrue(TEXT("The DAT files are there"), Key != 0)) return false;
	const FString File = PersonalWorldPack::Path(Folder.Path, Key), Old = PersonalWorldPack::Path(Folder.Path, Key + 1);
	FFileHelper::SaveStringToFile(TEXT("old"), *Old);

	double Start = FPlatformTime::Seconds();
	const PersonalWorldPack::FPackPtr Built = PersonalWorldPack::LoadOrBuild(Source);
	const double First = FPlatformTime::Seconds() - Start;
	if (!TestTrue(TEXT("The pack is built"), Built && Built->IsComplete())) return false;
	TestTrue(TEXT("Its file is saved"), IFileManager::Get().FileExists(*File));
	TestFalse(TEXT("The older pack file is removed"), IFileManager::Get().FileExists(*Old));
	Start = FPlatformTime::Seconds();
	const PersonalWorldPack::FPackPtr Loaded = PersonalWorldPack::LoadOrBuild(Source);
	const double Second = FPlatformTime::Seconds() - Start;
	if (!TestTrue(TEXT("The pack loads"), Loaded && Loaded->IsComplete())) return false;
	AddInfo(FString::Printf(TEXT("World pack: first start %.2f s, second %.3f s, file %lld bytes"), First, Second, IFileManager::Get().FileSize(*File)));

	auto Same = [](const FPersonalWorldPack& A, const FPersonalWorldPack& B, ELayer Layer)
	{
		TArray<uint8> One, Two;
		if (A.Parts(Layer) != B.Parts(Layer)) return false;
		for (int32 I = 0; I < A.Parts(Layer); ++I) if (!A.Read(Layer, I, One) || !B.Read(Layer, I, Two) || One != Two || One.IsEmpty()) return false;
		return true;
	};
	for (int32 L = 0; L < FPersonalWorldPack::LayerCount; ++L)
	{
		const ELayer Layer = ELayer(L);
		TestTrue(FString::Printf(TEXT("The file gives the same %s"), FPersonalWorldPack::Name(Layer)), Same(*Built, *Loaded, Layer));
		AddInfo(FString::Printf(TEXT("Layer %s: %d parts, %lld bytes raw, %lld compressed"), FPersonalWorldPack::Name(Layer), Built->Parts(Layer), Built->RawBytes(Layer), Built->PackedBytes(Layer)));
	}
	TArray<uint8> Plane;
	Start = FPlatformTime::Seconds();
	TestTrue(TEXT("A direction unpacks to one byte a corner"), Loaded->Read(ELayer::Horizon, 5, Plane) && Plane.Num() == PersonalHorizon::PlaneBytes);
	AddInfo(FString::Printf(TEXT("One direction unpacks in %.1f ms"), (FPlatformTime::Seconds() - Start) * 1000.));
	TestFalse(TEXT("There is no direction 16"), Loaded->Read(ELayer::Horizon, 16, Plane));

	// What the indexes hold, as measured on these DAT files (Data Pack measurement, steps 10 to 13).
	{
		TArray<PersonalWorldIndex::FBuilding> Buildings;
		TArray<PersonalWorldIndex::FModel> Models;
		TArray<PersonalWorldIndex::FLight> Lights;
		TestTrue(TEXT("The records read"), Loaded->ReadAs(ELayer::Buildings, 0, Buildings) && Loaded->ReadAs(ELayer::Buildings, 1, Models) && Loaded->ReadAs(ELayer::Lights, 0, Lights));
		int32 BySource[int32(PersonalWorldIndex::ESource::Count)] = {}, NoModel = 0, NoBounds = 0;
		for (const auto& Light : Lights) if (Light.Source < PersonalWorldIndex::ESource::Count) ++BySource[int32(Light.Source)];
		for (const auto& Building : Buildings) NoModel += Models.IsValidIndex(Building.Model) ? 0 : 1;
		for (const auto& Model : Models) NoBounds += Model.High.Z > Model.Low.Z ? 0 : 1;
		AddInfo(FString::Printf(TEXT("Buildings %d of %d models (%d without bounds); lights %d: static objects %d, building models %d, open rooms %d, flagged rooms %d, inner rooms %d"),
			Buildings.Num(), Models.Num(), NoBounds, Lights.Num(), BySource[0], BySource[1], BySource[2], BySource[3], BySource[4]));
		TestEqual(TEXT("Buildings"), Buildings.Num(), 6979);
		TestEqual(TEXT("Building models"), Models.Num(), 398);
		TestEqual(TEXT("Buildings without a model"), NoModel, 0);
		TestEqual(TEXT("Lights on static objects"), BySource[0], 2257);
		TestEqual(TEXT("Lights in rooms with an opening"), BySource[2], 305);
		TestEqual(TEXT("Lights in other rooms seen from outside"), BySource[3], 37460);
		TestEqual(TEXT("Lights in inner rooms"), BySource[4], 1958);
	}
	{
		TArray<uint8> Low, High;
		TArray<float> Table;
		FPersonalFarTerrainBake Bake;
		TestTrue(TEXT("The height summary reads"), Loaded->Read(ELayer::Heights, 0, Low) && Loaded->Read(ELayer::Heights, 1, High) && Loaded->ReadAs(ELayer::Heights, 2, Table)
			&& Low.Num() == 255 * 255 && High.Num() == 255 * 255 && Table.Num() == 256);
		if (TestTrue(TEXT("The bake is in the test's folder"), PersonalFarTerrainBake::LoadOrBuild(Source.DatDirectory, Bake, Source.Artwork, Folder.Path)) && Table.Num() == 256)
		{
			int32 Wrong = 0;
			for (int32 BX = 0; BX < 255; BX += 7)
				for (int32 BY = 0; BY < 255; BY += 5)
				{
					float Lowest = MAX_flt, Highest = -MAX_flt;
					for (int32 V = 0; V < 81; ++V)
					{
						const float Height = Bake.HeightAt(BX * 8 + V / 9, BY * 8 + V % 9);
						Lowest = FMath::Min(Lowest, Height);
						Highest = FMath::Max(Highest, Height);
					}
					Wrong += Table[Low[BX * 255 + BY]] != Lowest || Table[High[BX * 255 + BY]] != Highest ? 1 : 0;
				}
			TestEqual(TEXT("Landblocks with a wrong lowest or highest corner"), Wrong, 0);

			// The planes are in texture order: Y (north) * Dim + X (east).
			using namespace PersonalHorizon;
			TArray<uint8> Ground;
			int32 WrongGround = 0;
			if (TestTrue(TEXT("The ground has one byte a corner"), Loaded->Read(ELayer::Ground, 0, Ground) && Ground.Num() == PlaneBytes))
				for (int32 X = 0; X < Dim; ++X)
					for (int32 Y = 0; Y < Dim; ++Y) WrongGround += Table[Ground[Y * Dim + X]] != Bake.HeightAt(X, Y) ? 1 : 0;
			TestEqual(TEXT("Corners with another ground height than the bake"), WrongGround, 0);
			Bake.BuildLevels();
			const FHeights Heights(Bake);
			FRandomStream Random(60);
			TArray<uint8> Angles, Distances;
			int32 WrongAngle = 0, WrongDistance = 0;
			for (int32 D = 0; D < Directions; ++D)
			{
				Loaded->Read(ELayer::Horizon, D, Angles);
				Loaded->Read(ELayer::HorizonDistance, D, Distances);
				if (!TestTrue(TEXT("Both planes of a direction are there"), Angles.Num() == PlaneBytes && Distances.Num() == PlaneBytes)) break;
				for (int32 I = 0; I < 500; ++I)
				{
					const int32 X = Random.RandRange(0, Dim - 1), Y = Random.RandRange(0, Dim - 1);
					const FPoint Point = Heights.Horizon(X, Y, D);
					WrongAngle += Angles[Y * Dim + X] != EncodeTangent(Point.Tangent) ? 1 : 0;
					WrongDistance += Distances[Y * Dim + X] != EncodeDistance(Point) ? 1 : 0;
				}
			}
			TestEqual(TEXT("Corners with another angle than the march"), WrongAngle, 0);
			TestEqual(TEXT("Corners with another distance than the march"), WrongDistance, 0);
		}
	}

	// One layer of another version: only that one is made again. Every other layer gets bytes of the test's, so a rebuild would show.
	for (const ELayer Changed : {ELayer::Sky, ELayer::HorizonDistance, ELayer::Lights})
	{
		FPersonalWorldPack Marked = *Loaded;
		const TArray<uint8> Mark = {1, 2, 3};
		for (const ELayer Layer : {ELayer::Buildings, ELayer::Lights, ELayer::Sky})
			if (Layer != Changed) Marked.Set(Layer, MakeArrayView(TArray<TConstArrayView<uint8>>{Mark}));
		// The sky layer is made from the 256 heights, so these stay.
		TArray<uint8> Table;
		Loaded->Read(ELayer::Heights, 2, Table);
		Marked.Set(ELayer::Heights, MakeArrayView(TArray<TConstArrayView<uint8>>{Mark, Mark, Table}));
		Marked.Layers[int32(Changed)].Version += 1000;
		if (!TestTrue(TEXT("The changed pack saves"), Marked.Save(File, Key))) return false;
		FPersonalWorldPack Read;
		TestTrue(TEXT("It loads"), Read.Load(File, Key));
		for (int32 L = 0; L < FPersonalWorldPack::LayerCount; ++L) TestEqual(TEXT("Only the layer of another version is left out"), Read.Has(ELayer(L)), ELayer(L) != Changed);
		const PersonalWorldPack::FPackPtr Again = PersonalWorldPack::LoadOrBuild(Source);
		if (!TestTrue(TEXT("The pack is complete again"), Again && Again->IsComplete())) return false;
		TestTrue(FString::Printf(TEXT("%s is made again, the same as before"), FPersonalWorldPack::Name(Changed)), Same(*Again, *Loaded, Changed));
		for (int32 L = 0; L < FPersonalWorldPack::LayerCount; ++L)
			if (ELayer(L) != Changed) TestTrue(FString::Printf(TEXT("%s is not made again"), FPersonalWorldPack::Name(ELayer(L))), Same(*Again, Marked, ELayer(L)));
		TestTrue(TEXT("The file has the new layer"), Read.Load(File, Key) && Read.IsComplete());
	}

	// A file from before this change: distances of version 1 and no ground. Only these two are made.
	{
		FPersonalWorldPack Older = *Loaded;
		const TArray<uint8> Mark = {1, 2, 3};
		for (const ELayer Layer : {ELayer::Heights, ELayer::Horizon, ELayer::HorizonDistance, ELayer::Sky, ELayer::Buildings, ELayer::Lights})
			Older.Set(Layer, MakeArrayView(TArray<TConstArrayView<uint8>>{Mark}));
		Older.Layers[int32(ELayer::HorizonDistance)].Version = 1;
		Older.Layers[int32(ELayer::Ground)] = {};
		if (!TestTrue(TEXT("The older pack saves"), Older.Save(File, Key))) return false;
		const PersonalWorldPack::FPackPtr Again = PersonalWorldPack::LoadOrBuild(Source);
		if (!TestTrue(TEXT("The older pack is completed"), Again && Again->IsComplete())) return false;
		for (const ELayer Layer : {ELayer::HorizonDistance, ELayer::Ground})
			TestTrue(FString::Printf(TEXT("%s is made for the older file"), FPersonalWorldPack::Name(Layer)), Same(*Again, *Loaded, Layer));
		for (const ELayer Layer : {ELayer::Heights, ELayer::Horizon, ELayer::Sky, ELayer::Buildings, ELayer::Lights})
			TestTrue(FString::Printf(TEXT("%s of the older file stays"), FPersonalWorldPack::Name(Layer)), Same(*Again, Older, Layer));
	}

	// Files that must not be used.
	{
		TestTrue(TEXT("The good pack saves"), Loaded->Save(File, Key));
		FPersonalWorldPack Read;
		TestFalse(TEXT("A pack of other DAT files is refused"), Read.Load(File, Key + 1));
		TArray<uint8> Bytes;
		FFileHelper::LoadFileToArray(Bytes, *File);
		TArray<uint8> Damaged = Bytes;
		Damaged[Damaged.Num() / 2] ^= 1;
		FFileHelper::SaveArrayToFile(Damaged, *File);
		TestFalse(TEXT("A damaged pack is refused"), Read.Load(File, Key));
		Damaged = Bytes;
		Damaged.SetNum(Damaged.Num() - 100);
		FFileHelper::SaveArrayToFile(Damaged, *File);
		TestFalse(TEXT("A pack cut short is refused"), Read.Load(File, Key));
		TestFalse(TEXT("Nothing of it is kept"), Read.Has(ELayer::Heights));
		FFileHelper::SaveArrayToFile(Bytes, *File);
	}

	// The subsystem: ready and its delegate, on the game thread; a stopped one hands over nothing.
	{
		const TStrongObjectPtr<UGameInstance> Game(NewObject<UGameInstance>(GEngine));
		const TStrongObjectPtr<UPersonalWorldPackSubsystem> Subsystem(NewObject<UPersonalWorldPackSubsystem>(Game.Get()));
		int32 Calls = 0;
		Subsystem->OnReady.AddLambda([&] { Calls += IsInGameThread() && Subsystem->IsReady() ? 1 : 100; });
		auto Wait = [&](double Seconds)
		{
			const double Until = FPlatformTime::Seconds() + Seconds;
			while (!Subsystem->IsReady() && FPlatformTime::Seconds() < Until)
			{
				FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
				FPlatformProcess::Sleep(.002f);
			}
		};
		TestFalse(TEXT("Not ready before the start"), Subsystem->IsReady());
		Start = FPlatformTime::Seconds();
		Subsystem->Start(Source.DatDirectory, Folder.Path);
		TestTrue(TEXT("The start does not wait"), FPlatformTime::Seconds() - Start < .05 && !Subsystem->IsReady());
		Wait(60.);
		TestTrue(TEXT("The subsystem gets the pack"), Subsystem->IsReady() && Subsystem->GetPack()->IsComplete());
		TestEqual(TEXT("The delegate is called once"), Calls, 1);
		Subsystem->Start(Source.DatDirectory, Folder.Path);
		Subsystem->Stop();
		Wait(1.);
		TestFalse(TEXT("A stopped start gives no pack"), Subsystem->IsReady());
		TestEqual(TEXT("And no call"), Calls, 1);
	}
	return !HasAnyErrors();
}

/** Step 3 of the plan's stage 2: "in terrain shadow" from the stored angle and distance, for points on and above the ground, against an exact march from the same point. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalWorldPackHorizonTest, "ACE.Personal.WorldPack.Horizon", PersonalWorldPackTests::Flags)
bool FPersonalWorldPackHorizonTest::RunTest(const FString& Parameters)
{
	using namespace PersonalHorizon;
	const FString Directory = ACETestDatDirectory();
	FPersonalFarTerrainBake Bake;
	FACEDatDatabase Cell;
	if (!TestTrue(TEXT("The world bake and the cell DAT are there"), PersonalFarTerrainBake::LoadOrBuild(Directory, Bake) && Cell.Open(Directory / TEXT("client_cell_1.dat")))) return false;
	Bake.BuildLevels();
	const FHeights Heights(Bake);

	// The two scales.
	TestEqual(TEXT("Tangent 2 is the top of the scale"), EncodeTangent(2.f), uint8(255));
	TestEqual(TEXT("A steeper one stays there"), EncodeTangent(5.f), uint8(255));
	TestEqual(TEXT("No horizon has no distance"), DecodeInverseDistance(EncodeDistance(FPoint())), 0.f);
	// Half a step is 0.4% at 24 m and 9% at the end of the range.
	for (const float Distance : {24.f, 100.f, 1000.f, 11520.f})
		TestEqual(FString::Printf(TEXT("The distance %.0f m comes back within half a step"), Distance), Distance * DecodeInverseDistance(EncodeDistance({.1f, Distance})), 1.f,
			1.1f / (255.f * FMath::Sqrt(24.f / Distance)));

	constexpr int32 Corners = 20000, Bearings = 16, SunCount = 4, AboveCount = 4;
	const double Suns[SunCount] = {2., 10., 25., 45.};
	const double Aboves[AboveCount] = {0., 10., 30., 60.};
	struct FCorner { int32 X, Y; double Phase; };
	TArray<FCorner> Sample;
	FRandomStream Random(20261218);
	while (Sample.Num() < Corners)
	{
		const int32 X = Random.RandRange(0, Dim - 1), Y = Random.RandRange(0, Dim - 1);
		const uint8 Type = (Bake.TerrainRaw[X * Dim + Y] >> 2) & 0x1F; // 16 to 20 are water
		if ((Type >= 16 && Type <= 20) || !Cell.Contains((uint32(FMath::Min(X / 8, 254)) << 24) | (uint32(FMath::Min(Y / 8, 254)) << 16) | 0xFFFFu)) continue;
		Sample.Add({X, Y, Random.FRand()});
	}

	// Wrong in percent, as measured on 2026-12-18 with some room.
	const double Limits[AboveCount][SunCount] = {{5.6, 3.9, 1.4, .5}, {14.5, 7., 1.6, .5}, {9.9, 3.4, .8, .4}, {18., 3.9, .9, .3}};
	// Ground: the trial's rule, which gives a point the shadow of the ground below it.
	struct FCounts { int32 Shadow[AboveCount][SunCount] = {}, Missed[AboveCount][SunCount] = {}, False[AboveCount][SunCount] = {}, Ground[AboveCount][SunCount] = {}; };
	TArray<FCounts> Counts;
	Counts.SetNum(Corners);
	const double Start = FPlatformTime::Seconds();
	ParallelFor(Corners, [&](int32 I)
	{
		const FCorner& C = Sample[I];
		FCounts& Own = Counts[I];
		double Tangent[Directions], Inverse[Directions];
		for (int32 D = 0; D < Directions; ++D)
		{
			const FPoint Point = Heights.Horizon(C.X, C.Y, D);
			Tangent[D] = DecodeTangent(EncodeTangent(Point.Tangent));
			Inverse[D] = DecodeInverseDistance(EncodeDistance(Point));
		}
		for (int32 B = 0; B < Bearings; ++B)
		{
			const double At = (B + C.Phase) / Bearings * Directions, Blend = FMath::Frac(At);
			const int32 D0 = FMath::FloorToInt32(At) % Directions, D1 = (D0 + 1) % Directions;
			const double OnGround = FMath::Lerp(Tangent[D0], Tangent[D1], Blend);
			for (int32 H = 0; H < AboveCount; ++H)
			{
				// Seen from higher up, the horizon is lower by height / distance.
				const double Stored = FMath::Lerp(Tangent[D0] - Aboves[H] * Inverse[D0], Tangent[D1] - Aboves[H] * Inverse[D1], Blend);
				const double Exact = Heights.Exact(C.X, C.Y, UE_DOUBLE_TWO_PI * At / Directions, Aboves[H], FMath::Tan(FMath::DegreesToRadians(1.4)));
				for (int32 S = 0; S < SunCount; ++S)
				{
					const double Sun = FMath::Tan(FMath::DegreesToRadians(Suns[S]));
					const bool bTrue = Exact > Sun;
					Own.Shadow[H][S] += bTrue ? 1 : 0;
					Own.Missed[H][S] += bTrue && Stored <= Sun ? 1 : 0;
					Own.False[H][S] += !bTrue && Stored > Sun ? 1 : 0;
					Own.Ground[H][S] += bTrue != (OnGround > Sun) ? 1 : 0;
				}
			}
		}
	});
	const double Percent = 100. / (double(Corners) * Bearings);
	for (int32 H = 0; H < AboveCount; ++H)
		for (int32 S = 0; S < SunCount; ++S)
		{
			int64 Shadow = 0, Missed = 0, False = 0, Ground = 0;
			for (const FCounts& Own : Counts)
			{
				Shadow += Own.Shadow[H][S];
				Missed += Own.Missed[H][S];
				False += Own.False[H][S];
				Ground += Own.Ground[H][S];
			}
			const double Wrong = (Missed + False) * Percent;
			AddInfo(FString::Printf(TEXT("HORIZON %2.0f m above the ground, sun %2.0f: in shadow %.1f, wrong %.2f (missed %.2f, false %.2f); by the ground's value alone %.2f"),
				Aboves[H], Suns[S], Shadow * Percent, Wrong, Missed * Percent, False * Percent, Ground * Percent));
			TestTrue(FString::Printf(TEXT("%.0f m above the ground, sun at %.0f degrees: at most %.1f%% wrong"), Aboves[H], Suns[S], Limits[H][S]), Wrong <= Limits[H][S]);
		}
	AddInfo(FString::Printf(TEXT("HORIZON %d corners x %d bearings in %.1f s"), Corners, Bearings, FPlatformTime::Seconds() - Start));
	return !HasAnyErrors();
}
#endif
