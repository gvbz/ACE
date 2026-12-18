#pragma once

#include "CoreMinimal.h"

class FACEDatDatabase;
struct FACEDatFileEntry;

/**
 * The content key of the DAT files: what is in them, not where they are or when they were written. Two PCs with
 * the same DAT content have the same key. A DAT edited in place with the same sizes, dates and iterations is not
 * noticed. The world pack, the far terrain's files and the client's own caches (FACEDatDatabase::GetSourceFingerprint)
 * all use it.
 */
namespace PersonalDatKey
{
	/** Raise it to give every file keyed to the world a new key. */
	constexpr uint32 Version = 1;

	/** One DAT: its iteration, the file count and the file table (id, size, date, iteration, sorted by id). Never 0. */
	uint64 OfTable(uint32 Iteration, const TMap<uint32, FACEDatFileEntry>& Files);

	/** OfTable for an open DAT. Remembered, so OfFile does not open the file again. */
	uint64 OfDatabase(const FACEDatDatabase& Database, const TMap<uint32, FACEDatFileEntry>& Files);

	/**
	 * The same number for a DAT by its path: as remembered from a reader that had it open, while size and time on disk
	 * are the same, otherwise the file is opened for it (2.5 s for the cell DAT: call off the game thread). 0 when it cannot be read.
	 */
	uint64 OfFile(const FString& Path);

	/** The world: Version, the cell DAT and the portal DAT. 0 when one cannot be read. */
	uint64 OfWorld(const FString& DatDirectory);

	/** Saved/Personal. */
	FString SavedFolder();

	/** "<Prefix>_<key>.bin", or "<Prefix>_<key>_<artwork>.bin" for a file that also depends on the artwork. */
	FString FileName(const TCHAR* Prefix, uint64 Key, TOptional<uint64> Artwork = {});

	/**
	 * After Path (a FileName) is saved: deletes the files of the same prefix next to it that it replaces. Files of another
	 * artwork stay. Names from before the content key, "<Prefix>_<key>.bin", go. Returns the number deleted.
	 */
	int32 RemoveOlder(const FString& Path);
}
