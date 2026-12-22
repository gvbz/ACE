#include "Personal/PersonalFarLightsTable.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace PersonalFarLightsTable
{
namespace
{
	const TCHAR* const NoneText = TEXT("None. Choose a kind, or use Select Nearest.");
	const TCHAR* const Names[] = {TEXT("Strength"), TEXT("Size"), TEXT("CoreStrength"), TEXT("CoreSize"), TEXT("HaloStrength"), TEXT("HaloSize"), TEXT("UntunedHaloStrength"), TEXT("UntunedHaloSize"),
		TEXT("LowestSize"), TEXT("Handoff"), TEXT("HandoffBand"), TEXT("HandoffTime"), TEXT("NearLightDistance"), TEXT("NearLightCount"), TEXT("DoorLightDistance"), TEXT("DayStrength"), TEXT("DayHalo"), TEXT("FogDimming"), TEXT("FogHalo"), TEXT("FarDimming"),
		TEXT("FarDimmingStart"), TEXT("FarDimmingEnd"), TEXT("Twinkle"), TEXT("TwinkleSpeed"), TEXT("TwinkleShare"), TEXT("FlameHeight"), TEXT("RoomLights"),
		TEXT("RoomLightStrength"), TEXT("RoomLightHalo"), TEXT("RoomLightDay"), TEXT("TwinkleFull"), TEXT("PinFade"), TEXT("PinStrength")};

	TAutoConsoleVariable<float> CVarUntunedHaloStrength(TEXT("personal.FarLights.UntunedHaloStrength"), .5f, TEXT("0 to 2: the strength of the glow around the center of every kind not tuned by hand, on top of Halo Strength and the kind's own."));
	TAutoConsoleVariable<float> CVarUntunedHaloSize(TEXT("personal.FarLights.UntunedHaloSize"), 1.f, TEXT("0.1 to 2: the size of the glow around the center of every kind not tuned by hand, on top of Halo Size and the kind's own."));
	TAutoConsoleVariable<float> CVarKindStrength(TEXT("personal.FarLights.KindStrength"), 1.f, TEXT("0 to 2: the tuned kind's strength. 0 leaves its lights out."));
	TAutoConsoleVariable<float> CVarKindSize(TEXT("personal.FarLights.KindSize"), 1.f, TEXT("0.25 to 4: the tuned kind's size."));
	TAutoConsoleVariable<float> CVarKindCoreStrength(TEXT("personal.FarLights.KindCoreStrength"), 1.f, TEXT("0 to 10: the strength of the tuned kind's bright center, on top of Core Strength."));
	TAutoConsoleVariable<float> CVarKindCoreSize(TEXT("personal.FarLights.KindCoreSize"), 1.f, TEXT("0.1 to 4: the size of the tuned kind's bright center, on top of Core Size."));
	TAutoConsoleVariable<float> CVarKindHaloStrength(TEXT("personal.FarLights.KindHaloStrength"), 1.f, TEXT("0 to 4: the strength of the glow around the tuned kind's center, on top of Halo Strength."));
	TAutoConsoleVariable<float> CVarKindHaloSize(TEXT("personal.FarLights.KindHaloSize"), 1.f, TEXT("0.1 to 4: the size of the glow around the tuned kind's center, on top of Halo Size."));
	TAutoConsoleVariable<float> CVarKindHeight(TEXT("personal.FarLights.KindHeight"), 1.f, TEXT("0.25 to 2: the height of the tuned kind's flames."));
	TAutoConsoleVariable<int32> CVarKindTwinkle(TEXT("personal.FarLights.KindTwinkle"), 1, TEXT("1 the tuned kind's flames twinkle; 0 they never do."));
	TAutoConsoleVariable<FString> CVarTuned(TEXT("personal.FarLights.Tuned"), NoneText,
		TEXT("Read only: the kind the kind sliders act on: its name, setup, outdoor or room, count, whether it has flames (effect flame: of an object with no light), and untuned until it is tuned by hand."), ECVF_ReadOnly);
	TAutoConsoleVariable<FString> CVarDrawn(TEXT("personal.FarLights.TunedDrawn"), TEXT(""),
		TEXT("Read only: how the nearest light of the tuned kind is drawn now: far light, client's flame, or both (handoff), and how far away it is."), ECVF_ReadOnly);
	TAutoConsoleVariable<FString> CVarKinds(TEXT("personal.FarLights.Kinds"), TEXT(""),
		TEXT("Read only: every kind of far light, a line each, largest light first. personal.FarLights.Select tunes one by its number."), ECVF_ReadOnly);

	FTablePtr Live = MakeShared<FTable, ESPMode::ThreadSafe>();
	FTuned Now;
	/** The tuned kind's line without its state; what the kind variables were set to, and the untuned values in that. */
	FString Line;
	FKindValues Shown;
	FUntuned ShownWith;
	bool bLoaded = false;
	int32 Version = FileVersion;

	IConsoleVariable* Variable(const TCHAR* Name) { return IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("personal.FarLights.")) + Name)); }
	double Rounded(double Value) { return FMath::RoundToDouble(Value * 10000.) / 10000.; }
	FKindValues Clamped(FKindValues Values)
	{
		Values.Strength = FMath::Clamp(Values.Strength, 0.f, StrengthHigh);
		Values.Size = FMath::Clamp(Values.Size, SizeLow, SizeHigh);
		Values.Height = FMath::Clamp(Values.Height, HeightLow, HeightHigh);
		Values.CoreStrength = FMath::Clamp(Values.CoreStrength, 0.f, CoreStrengthHigh);
		Values.CoreSize = FMath::Clamp(Values.CoreSize, CoreSizeLow, CoreSizeHigh);
		Values.HaloStrength = FMath::Clamp(Values.HaloStrength, 0.f, PartStrengthHigh);
		Values.HaloSize = FMath::Clamp(Values.HaloSize, KindHaloSizeLow, HaloSizeHigh);
		Values.Lift = FMath::Clamp(Values.Lift, -LiftHigh, LiftHigh);
		Values.Tint = FLinearColor(FMath::Clamp(Values.Tint.R, 0.f, TintHigh), FMath::Clamp(Values.Tint.G, 0.f, TintHigh), FMath::Clamp(Values.Tint.B, 0.f, TintHigh));
		return Values;
	}
	FKindValues FromVariables(FKindValues Values)
	{
		Values.Strength = CVarKindStrength.GetValueOnGameThread();
		Values.Size = CVarKindSize.GetValueOnGameThread();
		Values.Height = CVarKindHeight.GetValueOnGameThread();
		Values.CoreStrength = CVarKindCoreStrength.GetValueOnGameThread();
		Values.CoreSize = CVarKindCoreSize.GetValueOnGameThread();
		Values.HaloStrength = CVarKindHaloStrength.GetValueOnGameThread();
		Values.HaloSize = CVarKindHaloSize.GetValueOnGameThread();
		Values.bTwinkle = CVarKindTwinkle.GetValueOnGameThread() != 0;
		return Clamped(Values);
	}
	// The tuned kind's values as it is drawn, and its line. As the dashboard sets them, so its later changes still apply.
	void ShowKind(const FKindValues& Own)
	{
		ShownWith = Untuned();
		const FKindValues Values = Drawn(Own, ShownWith);
		CVarKindStrength->Set(*FString::SanitizeFloat(Values.Strength), ECVF_SetByConsole);
		CVarKindSize->Set(*FString::SanitizeFloat(Values.Size), ECVF_SetByConsole);
		CVarKindHeight->Set(*FString::SanitizeFloat(Values.Height), ECVF_SetByConsole);
		CVarKindCoreStrength->Set(*FString::SanitizeFloat(Values.CoreStrength), ECVF_SetByConsole);
		CVarKindCoreSize->Set(*FString::SanitizeFloat(Values.CoreSize), ECVF_SetByConsole);
		CVarKindHaloStrength->Set(*FString::SanitizeFloat(Values.HaloStrength), ECVF_SetByConsole);
		CVarKindHaloSize->Set(*FString::SanitizeFloat(Values.HaloSize), ECVF_SetByConsole);
		CVarKindTwinkle->Set(Values.bTwinkle ? TEXT("1") : TEXT("0"), ECVF_SetByConsole);
		// Read back: a variable's text has fewer digits.
		Shown = FromVariables(Own);
		CVarTuned->Set(*(Own.bTuned ? Line : Line + TEXT(", untuned")), ECVF_SetByCode);
	}
}

TConstArrayView<const TCHAR*> GlobalNames() { return Names; }

FString FilePath()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
	return (Plugin ? Plugin->GetBaseDir() : FPaths::ProjectPluginsDir() / TEXT("ACEClient")) / TEXT("Data/Personal/FarLights.json");
}

bool Read(const FString& Path, FFile& Out)
{
	Out = FFile();
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return false;
	Out.Version = 1;
	Root->TryGetNumberField(TEXT("version"), Out.Version);
	const TSharedPtr<FJsonObject>* Global = nullptr;
	if (Root->TryGetObjectField(TEXT("global"), Global))
		for (const TCHAR* Name : Names)
			if (double Value = 0.; (*Global)->TryGetNumberField(Name, Value)) Out.Global.Add(Name, Value);
	const TArray<TSharedPtr<FJsonValue>>* Kinds = nullptr;
	if (Root->TryGetArrayField(TEXT("kinds"), Kinds))
		for (const TSharedPtr<FJsonValue>& Entry : *Kinds)
		{
			const TSharedPtr<FJsonObject>* Kind = nullptr;
			FString Setup;
			if (!Entry.IsValid() || !Entry->TryGetObject(Kind) || !(*Kind)->TryGetStringField(TEXT("setup"), Setup) || Setup.Len() != 8) continue;
			bool bRoom = false;
			(*Kind)->TryGetBoolField(TEXT("room"), bRoom);
			FKindValues Values;
			double Number = 0.;
			if ((*Kind)->TryGetNumberField(TEXT("strength"), Number)) Values.Strength = float(Number);
			if ((*Kind)->TryGetNumberField(TEXT("size"), Number)) Values.Size = float(Number);
			if ((*Kind)->TryGetNumberField(TEXT("height"), Number)) Values.Height = float(Number);
			if ((*Kind)->TryGetNumberField(TEXT("coreStrength"), Number)) Values.CoreStrength = float(Number);
			if ((*Kind)->TryGetNumberField(TEXT("coreSize"), Number)) Values.CoreSize = float(Number);
			if ((*Kind)->TryGetNumberField(TEXT("haloStrength"), Number)) Values.HaloStrength = float(Number);
			if ((*Kind)->TryGetNumberField(TEXT("haloSize"), Number)) Values.HaloSize = float(Number);
			const TArray<TSharedPtr<FJsonValue>>* Tint = nullptr;
			if ((*Kind)->TryGetArrayField(TEXT("tint"), Tint) && Tint->Num() == 3)
				Values.Tint = FLinearColor(float((*Tint)[0]->AsNumber()), float((*Tint)[1]->AsNumber()), float((*Tint)[2]->AsNumber()));
			if ((*Kind)->TryGetNumberField(TEXT("lift"), Number)) Values.Lift = float(Number);
			(*Kind)->TryGetBoolField(TEXT("twinkle"), Values.bTwinkle);
			(*Kind)->TryGetBoolField(TEXT("tuned"), Values.bTuned);
			(*Kind)->TryGetStringField(TEXT("name"), Values.Name);
			Out.Table.Kinds.Add(Key(FParse::HexNumber(*Setup), bRoom), Clamped(Values));
		}
	return true;
}

bool Write(const FString& Path, const FFile& In)
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>(), Global = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), In.Version);
	for (const TCHAR* Name : Names)
		if (const double* Value = In.Global.Find(Name)) Global->SetNumberField(Name, Rounded(*Value));
	Root->SetObjectField(TEXT("global"), Global);
	TArray<uint64> Keys;
	In.Table.Kinds.GetKeys(Keys);
	Keys.Sort();
	TArray<TSharedPtr<FJsonValue>> Kinds;
	for (const uint64 KindKey : Keys)
	{
		const FKindValues& Values = In.Table.Kinds[KindKey];
		const TSharedRef<FJsonObject> Kind = MakeShared<FJsonObject>();
		Kind->SetStringField(TEXT("setup"), FString::Printf(TEXT("%08X"), uint32(KindKey)));
		Kind->SetBoolField(TEXT("room"), (KindKey >> 32) != 0);
		Kind->SetStringField(TEXT("name"), Values.Name);
		Kind->SetNumberField(TEXT("strength"), Rounded(Values.Strength));
		Kind->SetNumberField(TEXT("size"), Rounded(Values.Size));
		Kind->SetNumberField(TEXT("height"), Rounded(Values.Height));
		Kind->SetNumberField(TEXT("coreStrength"), Rounded(Values.CoreStrength));
		Kind->SetNumberField(TEXT("coreSize"), Rounded(Values.CoreSize));
		Kind->SetNumberField(TEXT("haloStrength"), Rounded(Values.HaloStrength));
		Kind->SetNumberField(TEXT("haloSize"), Rounded(Values.HaloSize));
		if (!Values.Tint.Equals(FLinearColor::White, 1.e-4f))
			Kind->SetArrayField(TEXT("tint"), {MakeShared<FJsonValueNumber>(Rounded(Values.Tint.R)), MakeShared<FJsonValueNumber>(Rounded(Values.Tint.G)), MakeShared<FJsonValueNumber>(Rounded(Values.Tint.B))});
		if (Values.Lift != 0.f) Kind->SetNumberField(TEXT("lift"), Rounded(Values.Lift));
		Kind->SetBoolField(TEXT("twinkle"), Values.bTwinkle);
		Kind->SetBoolField(TEXT("tuned"), Values.bTuned);
		Kinds.Add(MakeShared<FJsonValueObject>(Kind));
	}
	Root->SetArrayField(TEXT("kinds"), Kinds);
	FString Text;
	return FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Text)) && FFileHelper::SaveStringToFile(Text + LINE_TERMINATOR, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

FTablePtr Current() { return Live; }

FUntuned Untuned()
{
	return {FMath::Clamp(CVarUntunedHaloStrength.GetValueOnGameThread(), 0.f, UntunedStrengthHigh), FMath::Clamp(CVarUntunedHaloSize.GetValueOnGameThread(), UntunedSizeLow, UntunedSizeHigh)};
}

FKindValues Drawn(const FKindValues& Values, const FUntuned& With)
{
	if (Values.bTuned) return Values;
	FKindValues Look = Values;
	Look.HaloStrength *= With.HaloStrength;
	Look.HaloSize *= With.HaloSize;
	return Clamped(Look);
}

void SetKind(uint32 Setup, bool bRoom, const FKindValues& Values)
{
	const TSharedRef<FTable, ESPMode::ThreadSafe> Made = MakeShared<FTable, ESPMode::ThreadSafe>(*Live);
	Made->Kinds.Add(Key(Setup, bRoom), Clamped(Values));
	Live = Made;
}

void Replace(FTable&& Table)
{
	Live = MakeShared<FTable, ESPMode::ThreadSafe>(MoveTemp(Table));
	if (Now.bSet) ShowKind(Live->Of(Now.Setup, Now.bRoom));
}

bool Load(const FString& Path)
{
	FFile File;
	if (!Read(Path, File)) return false;
	for (const TCHAR* Name : Names)
		if (IConsoleVariable* Found = Variable(Name))
		{
			const double* Value = File.Global.Find(Name);
			const FString Text = !Value ? Found->GetDefaultValue() : Found->IsVariableInt() ? FString::FromInt(FMath::RoundToInt32(*Value)) : FString::SanitizeFloat(*Value);
			Found->Set(*Text, ECVF_SetByConsole);
		}
	Version = File.Version;
	Replace(MoveTemp(File.Table));
	return true;
}

bool Save(const FString& Path, TFunctionRef<FString(uint32 Setup, bool bRoom)> NameOf)
{
	Sync();
	FFile File;
	File.Version = FileVersion;
	for (const TCHAR* Name : Names)
		if (const IConsoleVariable* Found = Variable(Name)) File.Global.Add(Name, Found->IsVariableInt() ? double(Found->GetInt()) : double(Found->GetFloat()));
	File.Table = *Live;
	for (auto& Pair : File.Table.Kinds)
		if (Pair.Value.Name.IsEmpty()) Pair.Value.Name = NameOf(uint32(Pair.Key), (Pair.Key >> 32) != 0);
	return Write(Path, File);
}

void EnsureLoaded()
{
	if (bLoaded) return;
	bLoaded = true;
	if (!Load(FilePath())) UE_LOG(LogTemp, Warning, TEXT("PersonalFarLights: %s cannot be read; the far lights use the code's values and every kind is at 1"), *FilePath());
}

int32 LoadedVersion() { return Version; }

int32 ApplyToUntuned()
{
	if (!Now.bSet) return -1;
	Sync();
	const FKindValues From = Live->Of(Now.Setup, Now.bRoom);
	const TSharedRef<FTable, ESPMode::ThreadSafe> Made = MakeShared<FTable, ESPMode::ThreadSafe>(*Live);
	int32 Changed = 0;
	for (auto& Pair : Made->Kinds)
	{
		if (Pair.Value.bTuned || ((Pair.Key >> 32) != 0) != Now.bRoom || Pair.Key == Key(Now.Setup, Now.bRoom)) continue;
		Pair.Value.CoreStrength = From.CoreStrength;
		Pair.Value.CoreSize = From.CoreSize;
		Pair.Value.HaloStrength = From.HaloStrength;
		Pair.Value.HaloSize = From.HaloSize;
		++Changed;
	}
	Live = Made;
	return Changed;
}

const FTuned& Tuned() { return Now; }

void Tune(uint32 Setup, bool bRoom, const FString& Text)
{
	Sync();
	Now = {true, Setup, bRoom};
	Line = Text;
	ShowKind(Live->Of(Setup, bRoom));
}

void Untune()
{
	Now = FTuned();
	CVarTuned->Set(NoneText, ECVF_SetByCode);
	ShowDrawn(FString());
}

void ShowKinds(const FString& Lines) { CVarKinds->Set(*Lines, ECVF_SetByCode); }

void ShowDrawn(const FString& Text)
{
	if (CVarDrawn->GetString() != Text) CVarDrawn->Set(*Text, ECVF_SetByCode);
}

void Sync()
{
	if (!Now.bSet) return;
	const FKindValues Before = Live->Of(Now.Setup, Now.bRoom);
	FKindValues Values = FromVariables(Before);
	if (Values.SameValues(Before.bTuned ? Before : Shown))
	{
		// No kind slider moved; the untuned ones may have, under a kind not tuned by hand.
		if (!Before.bTuned && Untuned() != ShownWith) ShowKind(Before);
		return;
	}
	// The variables have the halo as it was drawn, so the untuned values are in the kind's own from here on.
	Values.bTuned = true;
	SetKind(Now.Setup, Now.bRoom, Values);
	if (!Before.bTuned) ShowKind(Values);
}
}
