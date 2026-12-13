#pragma once

#include "CoreMinimal.h"

/**
 * New interface: retail's own texts from the string table in client_local_English.dat (table 0x23000001, the one the retail
 * allegiance panel reads), looked up by their ids. Used where a question must read as retail's (2026-11-28: Swear and Kick).
 * When the DAT files are not there (tests), the same words are taken from a copy here.
 */
namespace PersonalUIRetailText
{
	/** "Do you wish to swear to <name>?" */
	inline constexpr uint32 SwearQuestion = 0x048B3F2E;
	/** "Are you sure you wish to kick <name> from your allegiance?" */
	inline constexpr uint32 KickQuestion = 0x09692CBE;
	/** The table the texts are in. */
	inline constexpr uint32 Table = 0x23000001;

	/** Reads the table once from the DAT folder; true when it is read (now or before). */
	bool Load(const FString& DatDirectory);
	/** The text with its one variable (the name) filled in, as the DAT has it; empty when the table is not read or has no such id. */
	FString FromDat(uint32 Id, const FString& Name);
	/** The copy of the same words (used without the DAT files). */
	FString Copy(uint32 Id, const FString& Name);
	/** FromDat, else Copy. bFromDat: where it came from. */
	FString Question(uint32 Id, const FString& Name, bool* bFromDat = nullptr);
	/** Tests: the table forgotten. */
	void ResetForTests();
}
