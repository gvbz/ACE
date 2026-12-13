#include "Personal/UI/PersonalUIAtlas.h"
#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Mods/ACEWaypointAtlas.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace PersonalUIAtlasData
{
	/** The whole list, made from the bundled places and the imported ones not among them. */
	struct FComposed
	{
		TArray<FACEWaypointLandmark> All;
		TArray<FACEWaypointLandmark> Imported;
		TArray<FString> Types;
		int32 Bundled = 0;
	};

	struct FLoaded
	{
		FComposed Composed;
		double WorkerMs = 0.0;
		FString Note;
	};

	struct FState
	{
		bool bStarted = false;
		bool bLoaded = false;
		TFuture<FLoaded> Pending;
		TArray<FACEWaypointLandmark> Imported;
		TArray<FACEWaypointLandmark> All;
		TArray<FString> TypeList;
		int32 Bundled = 0;
		int32 Serial = 0;
		double WorkerMs = 0.0;
		double GameThreadMs = 0.0;
		FString TestBundled;
		FString TestSaved;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	bool Same(const FACEWaypointLandmark& A, const FACEWaypointLandmark& B)
	{
		return A.Name == B.Name && A.Type == B.Type && A.Coordinates.Equals(B.Coordinates, 1e-6);
	}

	bool Before(const FACEWaypointLandmark& A, const FACEWaypointLandmark& B)
	{
		if (const int32 ByName = A.Name.Compare(B.Name, ESearchCase::IgnoreCase))
		{
			return ByName < 0;
		}
		if (const int32 ByType = A.Type.Compare(B.Type, ESearchCase::IgnoreCase))
		{
			return ByType < 0;
		}
		return A.Coordinates.Y != B.Coordinates.Y ? A.Coordinates.Y > B.Coordinates.Y : A.Coordinates.X < B.Coordinates.X;
	}

	/** A key that is the same for places that count as one. */
	FString KeyOf(const FACEWaypointLandmark& P)
	{
		return FString::Printf(TEXT("%s|%s|%.5f|%.5f"), *P.Name, *P.Type, P.Coordinates.X, P.Coordinates.Y);
	}

	bool ReadSaved(const FString& Path, TArray<FACEWaypointLandmark>& Out)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
		{
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>* Places = nullptr;
		if (!Root->TryGetArrayField(TEXT("places"), Places))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Places)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			double East = 0.0, North = 0.0;
			FACEWaypointLandmark P;
			if (!Value->TryGetObject(Obj) || !(*Obj)->TryGetStringField(TEXT("name"), P.Name) || !(*Obj)->TryGetNumberField(TEXT("east"), East)
				|| !(*Obj)->TryGetNumberField(TEXT("north"), North) || !FMath::IsFinite(East) || !FMath::IsFinite(North) || FMath::Abs(East) > 102.0 || FMath::Abs(North) > 102.0)
			{
				continue;
			}
			(*Obj)->TryGetStringField(TEXT("type"), P.Type);
			P.Coordinates = FVector2D(East, North);
			double ExitEast = 0.0, ExitNorth = 0.0;
			if ((*Obj)->TryGetNumberField(TEXT("exit_east"), ExitEast) && (*Obj)->TryGetNumberField(TEXT("exit_north"), ExitNorth))
			{
				P.TravelExit = FVector2D(ExitEast, ExitNorth);
			}
			Out.Add(MoveTemp(P));
		}
		return true;
	}

	bool WriteSaved(const FString& Path, const TArray<FACEWaypointLandmark>& Places)
	{
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetNumberField(TEXT("version"), 1);
		Root->SetStringField(TEXT("units"), TEXT("places imported on the Atlas page, added to the bundled ones: name, type, east and north in map coordinates (south and west negative); exit_east and exit_north where the file gave a travel exit"));
		TArray<TSharedPtr<FJsonValue>> List;
		List.Reserve(Places.Num());
		for (const FACEWaypointLandmark& P : Places)
		{
			TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("name"), P.Name);
			Obj->SetStringField(TEXT("type"), P.Type);
			Obj->SetNumberField(TEXT("east"), P.Coordinates.X);
			Obj->SetNumberField(TEXT("north"), P.Coordinates.Y);
			if (P.TravelExit.IsSet())
			{
				Obj->SetNumberField(TEXT("exit_east"), P.TravelExit->X);
				Obj->SetNumberField(TEXT("exit_north"), P.TravelExit->Y);
			}
			List.Add(MakeShared<FJsonValueObject>(Obj));
		}
		Root->SetArrayField(TEXT("places"), List);
		FString Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveStringToFile(Text, *Path);
	}

	/** In order, with the types. Runs on the load's worker (it sorts 5,066 names), and on the game thread after an import. */
	FComposed Compose(TArray<FACEWaypointLandmark> Bundled, TArray<FACEWaypointLandmark> Imported)
	{
		FComposed Out;
		TSet<FString> Keys;
		Keys.Reserve(Bundled.Num() + Imported.Num());
		Out.All = MoveTemp(Bundled);
		for (const FACEWaypointLandmark& P : Out.All)
		{
			Keys.Add(KeyOf(P));
		}
		Out.Bundled = Out.All.Num();
		for (FACEWaypointLandmark& P : Imported)
		{
			bool bKnown = false;
			Keys.Add(KeyOf(P), &bKnown);
			if (!bKnown)
			{
				Out.All.Add(P);
				Out.Imported.Add(MoveTemp(P));
			}
		}
		Out.All.StableSort(&Before);
		TSet<FString> Types;
		for (const FACEWaypointLandmark& P : Out.All)
		{
			if (!P.Type.IsEmpty())
			{
				Types.Add(P.Type);
			}
		}
		Out.Types = Types.Array();
		Out.Types.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::IgnoreCase) < 0; });
		return Out;
	}

	FLoaded LoadFiles(const FString& Bundled, const FString& Saved)
	{
		const double Start = FPlatformTime::Seconds();
		FLoaded Out;
		FString Xml, Error;
		ACEWaypointAtlas::FImportResult Parsed;
		if (!FFileHelper::LoadFileToString(Xml, *Bundled))
		{
			Out.Note = FString::Printf(TEXT("the bundled atlas '%s' is not there"), *Bundled);
		}
		else if (!ACEWaypointAtlas::ParseLocations(Xml, Parsed, Error))
		{
			Out.Note = FString::Printf(TEXT("the bundled atlas cannot be read: %s"), *Error);
		}
		TArray<FACEWaypointLandmark> Imported;
		ReadSaved(Saved, Imported);
		Out.Composed = Compose(MoveTemp(Parsed.Locations), MoveTemp(Imported));
		Out.WorkerMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		return Out;
	}

	void Use(FComposed Composed)
	{
		FState& S = State();
		S.All = MoveTemp(Composed.All);
		S.Imported = MoveTemp(Composed.Imported);
		S.TypeList = MoveTemp(Composed.Types);
		S.Bundled = Composed.Bundled;
		++S.Serial;
	}

	void Take(FLoaded Loaded)
	{
		const double Start = FPlatformTime::Seconds();
		FState& S = State();
		Use(MoveTemp(Loaded.Composed));
		S.bLoaded = true;
		S.WorkerMs = Loaded.WorkerMs;
		S.GameThreadMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		if (!Loaded.Note.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("PersonalUIMap: atlas: %s"), *Loaded.Note);
		}
		UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: atlas: %d bundled places and %d imported, %d types (read in %.1f ms on a worker, taken in %.3f ms)"), S.Bundled, S.Imported.Num(),
			S.TypeList.Num(), S.WorkerMs, S.GameThreadMs);
	}
}

namespace PersonalUIAtlas
{
using namespace PersonalUIAtlasData;

FString BundledPath()
{
	const FState& S = State();
	if (!S.TestBundled.IsEmpty())
	{
		return S.TestBundled;
	}
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
	return (Plugin ? Plugin->GetBaseDir() : FPaths::ProjectPluginsDir() / TEXT("ACEClient")) / TEXT("Data/Personal/Atlas/locations.xml");
}

FString SavedPath()
{
	const FState& S = State();
	return !S.TestSaved.IsEmpty() ? S.TestSaved : FPaths::ProjectSavedDir() / TEXT("Personal/Atlas.json");
}

void EnsureLoaded()
{
	FState& S = State();
	if (S.bStarted)
	{
		return;
	}
	S.bStarted = true;
	// 5,066 places take far more than 2 ms to read and put in order: always on a worker; the game thread only takes the lists.
	S.Pending = Async(EAsyncExecution::ThreadPool, [Bundled = BundledPath(), Saved = SavedPath()] { return LoadFiles(Bundled, Saved); });
}

bool IsLoaded()
{
	return State().bLoaded;
}

void Tick()
{
	FState& S = State();
	if (S.Pending.IsValid() && S.Pending.IsReady())
	{
		FLoaded Loaded = S.Pending.Get();
		S.Pending = TFuture<FLoaded>();
		Take(MoveTemp(Loaded));
	}
}

int32 Serial()
{
	return State().Serial;
}

const TArray<FACEWaypointLandmark>& Places()
{
	return State().All;
}

const TArray<FString>& Types()
{
	return State().TypeList;
}

int32 BundledCount()
{
	return State().Bundled;
}

int32 ImportedCount()
{
	return State().Imported.Num();
}

bool ImportText(const FString& Xml, int32& OutAdded, FString& OutError)
{
	OutAdded = 0;
	FState& S = State();
	if (!S.bLoaded)
	{
		OutError = TEXT("The atlas is still loading.");
		return false;
	}
	ACEWaypointAtlas::FImportResult Parsed;
	if (!ACEWaypointAtlas::ParseLocations(Xml, Parsed, OutError))
	{
		return false;
	}
	TSet<FString> Keys;
	Keys.Reserve(S.All.Num() + Parsed.Locations.Num());
	for (const FACEWaypointLandmark& P : S.All)
	{
		Keys.Add(KeyOf(P));
	}
	TArray<FACEWaypointLandmark> Imported = S.Imported;
	for (const FACEWaypointLandmark& P : Parsed.Locations)
	{
		bool bKnown = false;
		Keys.Add(KeyOf(P), &bKnown);
		if (!bKnown)
		{
			Imported.Add(P);
			++OutAdded;
		}
	}
	if (OutAdded > 0)
	{
		// The bundled places are the ones not among the imported: taken back out of the whole list.
		TSet<FString> ImportedKeys;
		for (const FACEWaypointLandmark& P : S.Imported)
		{
			ImportedKeys.Add(KeyOf(P));
		}
		TArray<FACEWaypointLandmark> Bundled;
		Bundled.Reserve(S.Bundled);
		for (FACEWaypointLandmark& P : S.All)
		{
			if (!ImportedKeys.Contains(KeyOf(P)))
			{
				Bundled.Add(MoveTemp(P));
			}
		}
		Use(Compose(MoveTemp(Bundled), MoveTemp(Imported)));
		if (!WriteSaved(SavedPath(), S.Imported))
		{
			OutError = FString::Printf(TEXT("The places could not be saved to %s."), *SavedPath());
			return false;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: atlas: import read %d places, %d new (%d not valid, %d retired); %d places now"), Parsed.Locations.Num(), OutAdded,
		Parsed.InvalidLocations, Parsed.RetiredLocations, S.All.Num());
	return true;
}

bool ImportFile(const FString& Path, int32& OutAdded, FString& OutError)
{
	OutAdded = 0;
	FString Xml;
	// Waypoint's own bound for an atlas file (16 MB).
	if (IFileManager::Get().FileSize(*Path) > 16 * 1024 * 1024)
	{
		OutError = TEXT("The file is larger than 16 MB.");
		return false;
	}
	if (!FFileHelper::LoadFileToString(Xml, *Path))
	{
		OutError = TEXT("The file could not be read.");
		return false;
	}
	return ImportText(Xml, OutAdded, OutError);
}

bool IsPortalType(const FString& Type)
{
	return Type.Contains(TEXT("Portal")) || Type == TEXT("Dungeon");
}

bool IsTownType(const FString& Type)
{
	return Type == TEXT("Town");
}

void SetPathsForTests(const FString& Bundled, const FString& Saved)
{
	FState& S = State();
	if (S.Pending.IsValid())
	{
		S.Pending.Wait();
	}
	const int32 Serial = S.Serial;
	S = FState();
	S.Serial = Serial + 1;
	S.TestBundled = Bundled;
	S.TestSaved = Saved;
}

void WaitForTests()
{
	EnsureLoaded();
	FState& S = State();
	if (S.Pending.IsValid())
	{
		S.Pending.Wait();
	}
	Tick();
}

double LastLoadWorkerMs()
{
	return State().WorkerMs;
}

double LastLoadGameThreadMs()
{
	return State().GameThreadMs;
}
}
