#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "ACEDatSubsystem.h"
#include "Dat/ACEDiskTileCache.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"

/** Reaches the DAT subsystem's private fingerprint and unload without a friend line in the client's header. */
template <auto Fingerprint, auto Unload> struct TPersonalDatSubsystemAccess
{
	friend uint64& PersonalTestFingerprintOf(UACEDatSubsystem& Dat) { return Dat.*Fingerprint; }
	friend void PersonalTestUnload(UACEDatSubsystem& Dat) { (Dat.*Unload)(); }
};
uint64& PersonalTestFingerprintOf(UACEDatSubsystem& Dat);
void PersonalTestUnload(UACEDatSubsystem& Dat);
template struct TPersonalDatSubsystemAccess<&UACEDatSubsystem::CachedDatFingerprint, &UACEDatSubsystem::ClearLoadedState>;

/**
 * Gives a loaded DAT subsystem a fingerprint of its own, so a test neither reads nor adds to the player's disk tiles,
 * as the client's terrain arrival test does. Clean unloads the subsystem and deletes the tiles the test made.
 */
class FPersonalTestDatFingerprint
{
public:
	/** After LoadDatDirectory, which clears the fingerprint. */
	explicit FPersonalTestDatFingerprint(UACEDatSubsystem& InDat)
		: Dat(&InDat), Fingerprint((uint64(GetTypeHash(FGuid::NewGuid())) << 32) | 0x50574F52)
	{
		Before = TileCount();
		PersonalTestFingerprintOf(InDat) = Fingerprint;
	}

	/** Returns how many tiles the test made; Left is how many more files there are than at the start. */
	int32 Clean(int32& Left)
	{
		if (UACEDatSubsystem* Loaded = Dat.Get()) PersonalTestUnload(*Loaded); // waits for its workers
		int32 Deleted = 0;
		const FString Own = FString::Printf(TEXT("_%016llX"), Fingerprint);
		for (const FString& Folder : Folders())
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*")), true, false);
			for (const FString& Name : Files) if (Name.Contains(Own)) Deleted += IFileManager::Get().Delete(*(Folder / Name), false, true) ? 1 : 0;
		}
		Left = TileCount() - Before;
		return Deleted;
	}

private:
	static TArray<FString> Folders()
	{
		return {ACEDiskTileCache::GetLandblocksDir(), ACEDiskTileCache::GetEnvCellsDir(), ACEDiskTileCache::GetPCodesDir(), ACEDiskTileCache::GetSceneryDir()};
	}
	static int32 TileCount()
	{
		int32 Count = 0;
		for (const FString& Folder : Folders())
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*")), true, false);
			Count += Files.Num();
		}
		return Count;
	}
	TWeakObjectPtr<UACEDatSubsystem> Dat;
	uint64 Fingerprint = 0;
	int32 Before = 0;
};
#endif
