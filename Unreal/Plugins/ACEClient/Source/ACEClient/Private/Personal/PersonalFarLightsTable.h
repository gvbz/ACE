#pragma once

#include "CoreMinimal.h"

/**
 * Far lights: the kind table and the kept values. A kind is an object's setup, outdoors or in a room; each has a strength, a
 * size, a height (flames), a tint, whether it twinkles, and a strength and size for its core and its halo. The table and the far lights' global values are kept in the client's
 * Data/Personal/FarLights.json: read at start, written by Save on the Development Dashboard. A kind not in the file takes
 * the values worked out from its near light (PersonalFarLights::Fill) once the kinds are known, and 1 for all of them before. A kind is
 * tuned once the dashboard's kind sliders changed it; the file keeps that. A kind not tuned has the untuned values (FUntuned) over its
 * halo as well; its sliders show the halo with them, so they are in its own values once it is tuned and its look does not change. The
 * tuned kind (Tuned) is the one those sliders act on, tuned by hand yet or not.
 * The live table is the game thread's; a table handed out does not change.
 */
namespace PersonalFarLightsTable
{
	constexpr float StrengthHigh = 2.f, SizeLow = .25f, SizeHigh = 4.f, HeightLow = .25f, HeightHigh = 2.f;
	/** The core's and the halo's own values, the global ones and a kind's. */
	constexpr float CoreStrengthHigh = 10.f, PartStrengthHigh = 4.f, CoreSizeLow = .1f, CoreSizeHigh = 4.f, HaloSizeLow = .25f, HaloSizeHigh = 4.f;
	/** A kind's halo goes smaller than the global one: as far as the untuned values take it. */
	constexpr float KindHaloSizeLow = .1f, UntunedStrengthHigh = 2.f, UntunedSizeLow = .1f, UntunedSizeHigh = 2.f;
	/** How far a kind's far light is moved up or down from the flame's own middle, at most, in meters. */
	constexpr float LiftHigh = 12.f;
	/** A tint's channel, at most. */
	constexpr float TintHigh = 100.f;
	/** A file of this version is written; one of version 1 has kinds from before a core and a halo had values of their own. */
	constexpr int32 FileVersion = 2;

	struct FKindValues
	{
		/** Shares: 1 is as worked out from the data. Height acts on flames only. */
		float Strength = 1.f, Size = 1.f, Height = 1.f;
		/** On top of the global values of the same name, with Strength and Size over both parts. */
		float CoreStrength = 1.f, CoreSize = 1.f, HaloStrength = 1.f, HaloSize = 1.f;
		/** On the light's own color, a share for each channel, the brightest part kept: what brings the far light's color, as shown, to the near light's. */
		FLinearColor Tint = FLinearColor::White;
		/** Meters up from where the flame's data puts its middle to where the client's flame has it, as seen. Flames only. */
		float Lift = 0.f;
		bool bTwinkle = true;
		/** Set by hand on the dashboard; false for values worked out from the near light. */
		bool bTuned = true;
		/** The file's name for the kind; empty: the name read from the data. */
		FString Name;
		bool SameValues(const FKindValues& Other) const
		{
			return Strength == Other.Strength && Size == Other.Size && Height == Other.Height && bTwinkle == Other.bTwinkle
				&& CoreStrength == Other.CoreStrength && CoreSize == Other.CoreSize && HaloStrength == Other.HaloStrength && HaloSize == Other.HaloSize && Tint == Other.Tint && Lift == Other.Lift;
		}
	};
	/** On the halo of every kind that is not tuned, on top of the global and the kind's own values. 1 changes nothing. */
	struct FUntuned
	{
		float HaloStrength = 1.f, HaloSize = 1.f;
		bool operator==(const FUntuned&) const = default;
	};
	/** A kind's values as it is drawn: a tuned kind's own; another's with the untuned values over its halo, within a kind's range. */
	FKindValues Drawn(const FKindValues& Values, const FUntuned& With);
	/** A light's color with a kind's tint: as bright as before. A channel the color hardly has counts as a hundredth of its brightest, so a tint can add it. */
	inline FLinearColor Tinted(const FLinearColor& Color, const FLinearColor& Tint)
	{
		if (Tint.R == 1.f && Tint.G == 1.f && Tint.B == 1.f) return Color;
		const float Before = FMath::Max3(Color.R, Color.G, Color.B), Least = .01f * Before;
		const FLinearColor Now(FMath::Max(Color.R, Least) * Tint.R, FMath::Max(Color.G, Least) * Tint.G, FMath::Max(Color.B, Least) * Tint.B, Color.A);
		const float After = FMath::Max3(Now.R, Now.G, Now.B);
		return After > 1.e-6f ? FLinearColor(Now.R * Before / After, Now.G * Before / After, Now.B * Before / After, Color.A) : Color;
	}
	inline uint64 Key(uint32 Setup, bool bRoom) { return uint64(Setup) | (bRoom ? 1ull << 32 : 0ull); }

	struct FTable
	{
		TMap<uint64, FKindValues> Kinds;
		FKindValues Of(uint32 Setup, bool bRoom) const
		{
			const FKindValues* Found = Kinds.Find(Key(Setup, bRoom));
			return Found ? *Found : FKindValues();
		}
	};
	using FTablePtr = TSharedPtr<const FTable, ESPMode::ThreadSafe>;

	/** The file: the global values by their variable's name (personal.FarLights.<name>), and the table. */
	struct FFile
	{
		int32 Version = FileVersion;
		TMap<FString, double> Global;
		FTable Table;
	};
	/** The variables the file keeps. */
	TConstArrayView<const TCHAR*> GlobalNames();
	/** The client's Data/Personal/FarLights.json: the source's in game mode, the package's in a package. */
	FString FilePath();
	bool Read(const FString& Path, FFile& Out);
	bool Write(const FString& Path, const FFile& In);

	// The live values. Game thread.
	FTablePtr Current();
	/** personal.FarLights.UntunedHaloStrength and UntunedHaloSize. */
	FUntuned Untuned();
	void SetKind(uint32 Setup, bool bRoom, const FKindValues& Values);
	/** Another table in place of the live one. */
	void Replace(FTable&& Table);
	/** The file's values into the variables and the table; a value the file does not have goes to the code's default. False when the file cannot be read: nothing changes. */
	bool Load(const FString& Path);
	/** The variables and the table into the file. NameOf: a kind's name from the data, for entries with none. */
	bool Save(const FString& Path, TFunctionRef<FString(uint32 Setup, bool bRoom)> NameOf);
	/** Loads FilePath() the first time it is called. */
	void EnsureLoaded();
	/** The version of the file the live table was last loaded from; FileVersion when none was. */
	int32 LoadedVersion();
	/** The tuned kind's core and halo values into every kind of its sort (outdoor or room) that is not tuned. Returns how many; -1 when no kind is tuned. */
	int32 ApplyToUntuned();

	struct FTuned
	{
		bool bSet = false;
		uint32 Setup = 0;
		bool bRoom = false;
	};
	const FTuned& Tuned();
	/** Makes a kind the tuned one: its values go into the kind variables, Text into personal.FarLights.Tuned, with ", untuned" after it until the kind is tuned by hand. */
	void Tune(uint32 Setup, bool bRoom, const FString& Text);
	void Untune();
	/** How the nearest light of the tuned kind is drawn now (personal.FarLights.TunedDrawn); empty with no tuned kind. */
	void ShowDrawn(const FString& Text);
	/** The dashboard's list of kinds, a line each (personal.FarLights.Kinds). */
	void ShowKinds(const FString& Lines);
	/** The kind variables into the tuned kind's entry, when a slider changed them; from then on it is tuned by hand. The untuned values' changes into the variables of one that is not. */
	void Sync();
}
