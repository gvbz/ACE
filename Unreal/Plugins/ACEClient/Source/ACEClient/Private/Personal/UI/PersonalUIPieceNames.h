#pragma once

#include "CoreMinimal.h"

/**
 * Frame cost (2026-12-03): a piece's name joined from literal parts (TEXT("...") strings, which live as long as the program), made
 * once. The parts are told apart by their address, so the same parts find the name made the first time, with no text joined and no
 * name looked up: the pieces ask for their name on every paint. Only for literal parts; a name from a text that can change is made
 * by its owner once (the gem's symbol).
 */
namespace PersonalUIPieceNames
{
	FName Join(const TCHAR* A, const TCHAR* B, const TCHAR* C = nullptr, const TCHAR* D = nullptr, const TCHAR* E = nullptr,
		const TCHAR* F = nullptr, const TCHAR* G = nullptr);
	/** Tests: how many names have been made (each set of parts once). */
	int32 MadeForTests();
}
