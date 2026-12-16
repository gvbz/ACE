#pragma once

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Personal/UI/PersonalUISizes.h"

/**
 * The Interface Scale steps a test runs its checks and pictures at: 80, 90, 100, 110 and 120 since the Interface Scale build (2026-12-11; Interface Scale
 * is any whole percent from 80 to 120, with made steps at 80, 100 and 120). All five by default. With -PersonalUITestSteps=100 on the
 * command line: only that one; with a list (-PersonalUITestSteps=81,93,117): those. Build runs since 2026-11-30 use 100 only (the
 * picture tests at 100%); the full run before a merge gives no switch and runs every step.
 */
namespace PersonalUITestSteps
{
	inline constexpr int32 NumSteps = 5;
	inline constexpr int32 AllSteps[NumSteps] = {80, 90, 100, 110, 120};

	inline TArray<int32> Steps()
	{
		TArray<int32> Out;
		FString List;
		if (FParse::Value(FCommandLine::Get(), TEXT("PersonalUITestSteps="), List, false))
		{
			// Not stopped at a comma, the value is the rest of the line: up to the first space.
			int32 End = INDEX_NONE;
			if (List.FindChar(TEXT(' '), End))
			{
				List.LeftInline(End);
			}
			TArray<FString> Parts;
			List.ParseIntoArray(Parts, TEXT(","), true);
			for (const FString& Part : Parts)
			{
				const int32 Wanted = FCString::Atoi(*Part);
				// Any step from 80 to 120 (the five above have references).
				if (PersonalUISizes::IsStep(Wanted))
				{
					Out.AddUnique(Wanted);
				}
			}
		}
		if (Out.Num() == 0)
		{
			for (const int32 Step : AllSteps)
			{
				Out.Add(Step);
			}
		}
		return Out;
	}
}
