#include "Personal/PersonalDatKey.h"
#include "Algo/Sort.h"
#include "Dat/ACEDatDatabase.h"
#include "HAL/FileManager.h"
#include "Hash/xxhash.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

namespace PersonalDatKey
{
namespace
{
	constexpr uint32 IterationFileId = 0xFFFF0001u;

	struct FSeen
	{
		int64 Size = 0;
		FDateTime Time;
		uint64 Key = 0;
	};
	FCriticalSection SeenLock;
	TMap<FString, FSeen> Seen;
	/** Held while a DAT is opened only for its key, so a second caller waits and then finds it. Never taken inside SeenLock. */
	FCriticalSection OpenLock;

	FString SeenName(const FString& Path) { return FPaths::ConvertRelativePathToFull(Path).ToLower(); }

	uint64 FindSeen(const FString& Path, const FFileStatData& Stat)
	{
		FScopeLock Lock(&SeenLock);
		const FSeen* Found = Seen.Find(SeenName(Path));
		return Found && Found->Size == Stat.FileSize && Found->Time == Stat.ModificationTime ? Found->Key : 0;
	}

	bool IsHex16(const FString& Text)
	{
		if (Text.Len() != 16) return false;
		for (const TCHAR C : Text) if (!FChar::IsHexDigit(C)) return false;
		return true;
	}

	/** Splits a FileName into its prefix and one or two keys. */
	bool Split(const FString& Name, FString& Prefix, FString& Artwork)
	{
		TArray<FString> Parts;
		if (!Name.EndsWith(TEXT(".bin"))) return false;
		Name.LeftChop(4).ParseIntoArray(Parts, TEXT("_"), false);
		if (Parts.Num() < 2 || Parts.Num() > 3 || !IsHex16(Parts[1]) || (Parts.Num() == 3 && !IsHex16(Parts[2]))) return false;
		Prefix = Parts[0];
		Artwork = Parts.Num() == 3 ? Parts[2] : FString();
		return true;
	}
}

uint64 OfTable(uint32 Iteration, const TMap<uint32, FACEDatFileEntry>& Files)
{
	TArray<const FACEDatFileEntry*> Entries;
	Entries.Reserve(Files.Num());
	for (const auto& Pair : Files) Entries.Add(&Pair.Value);
	Algo::SortBy(Entries, [](const FACEDatFileEntry* Entry) { return Entry->ObjectId; });
	TArray<uint32> Words;
	Words.Reserve(Entries.Num() * 4 + 2);
	Words.Add(Iteration);
	Words.Add(uint32(Entries.Num()));
	for (const FACEDatFileEntry* Entry : Entries) Words.Append({Entry->ObjectId, Entry->FileSize, Entry->Date, Entry->Iteration});
	return FMath::Max<uint64>(FXxHash64::HashBuffer(Words.GetData(), Words.Num() * sizeof(uint32)).Hash, 1);
}

uint64 OfDatabase(const FACEDatDatabase& Database, const TMap<uint32, FACEDatFileEntry>& Files)
{
	const double Start = FPlatformTime::Seconds();
	uint32 Iteration = 0;
	TArray<uint8> Bytes;
	if (Database.ReadFile(IterationFileId, Bytes) && Bytes.Num() >= int32(sizeof(Iteration))) FMemory::Memcpy(&Iteration, Bytes.GetData(), sizeof(Iteration));
	const uint64 Key = OfTable(Iteration, Files);
	const FFileStatData Stat = IFileManager::Get().GetStatData(*Database.GetFilePath());
	{
		FScopeLock Lock(&SeenLock);
		Seen.Add(SeenName(Database.GetFilePath()), {Stat.FileSize, Stat.ModificationTime, Key});
	}
	UE_LOG(LogTemp, Log, TEXT("PersonalDatKey: %s is %016llX (iteration %u, %d files, %.1f ms)"), *FPaths::GetCleanFilename(Database.GetFilePath()),
		Key, Iteration, Files.Num(), (FPlatformTime::Seconds() - Start) * 1000.);
	return Key;
}

uint64 OfFile(const FString& Path)
{
	const FFileStatData Stat = IFileManager::Get().GetStatData(*Path);
	if (!Stat.bIsValid || Stat.FileSize <= 0) return 0;
	if (const uint64 Key = FindSeen(Path, Stat)) return Key;
	FScopeLock Lock(&OpenLock);
	if (const uint64 Key = FindSeen(Path, Stat)) return Key;
	FACEDatDatabase Database;
	return Database.Open(Path) ? Database.GetSourceFingerprint() : 0;
}

uint64 OfWorld(const FString& DatDirectory)
{
	const uint64 Cell = OfFile(DatDirectory / TEXT("client_cell_1.dat"));
	const uint64 Portal = Cell ? OfFile(DatDirectory / TEXT("client_portal.dat")) : 0;
	if (!Portal) return 0;
	const uint64 Parts[3] = {Version, Cell, Portal};
	return FMath::Max<uint64>(FXxHash64::HashBuffer(Parts, sizeof(Parts)).Hash, 1);
}

FString SavedFolder() { return FPaths::ProjectSavedDir() / TEXT("Personal"); }

FString FileName(const TCHAR* Prefix, uint64 Key, TOptional<uint64> Artwork)
{
	return Artwork.IsSet() ? FString::Printf(TEXT("%s_%016llX_%016llX.bin"), Prefix, Key, *Artwork) : FString::Printf(TEXT("%s_%016llX.bin"), Prefix, Key);
}

int32 RemoveOlder(const FString& Path)
{
	const FString Folder = FPaths::GetPath(Path), Own = FPaths::GetCleanFilename(Path);
	FString OwnPrefix, OwnArtwork;
	if (!Split(Own, OwnPrefix, OwnArtwork)) return 0;
	TArray<FString> Names;
	IFileManager::Get().FindFiles(Names, *(Folder / OwnPrefix + TEXT("_*.bin")), true, false);
	int32 Removed = 0;
	int64 Bytes = 0;
	for (const FString& Name : Names)
	{
		FString Prefix, Artwork;
		if (Name.Equals(Own, ESearchCase::IgnoreCase) || !Split(Name, Prefix, Artwork) || Prefix != OwnPrefix) continue;
		if (!Artwork.IsEmpty() && !Artwork.Equals(OwnArtwork, ESearchCase::IgnoreCase)) continue;
		const int64 Size = IFileManager::Get().FileSize(*(Folder / Name));
		if (!IFileManager::Get().Delete(*(Folder / Name), false, true, true)) continue;
		++Removed;
		Bytes += FMath::Max<int64>(Size, 0);
	}
	if (Removed > 0) UE_LOG(LogTemp, Log, TEXT("PersonalDatKey: removed %d older %s files (%.1f MB)"), Removed, *OwnPrefix, Bytes / 1048576.);
	return Removed;
}
}
