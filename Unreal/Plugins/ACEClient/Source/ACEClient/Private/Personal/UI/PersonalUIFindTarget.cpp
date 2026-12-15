// New interface, automation build 4: Find Target's rules and state (PersonalUIFindTarget.h).
#include "Personal/UI/PersonalUIFindTarget.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "HAL/IConsoleManager.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIFindTargetAlerts.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWorld.h"

namespace PersonalUIFindTargetData
{
	using namespace PersonalUIFindTarget;
	const TCHAR* const SectionName = TEXT("FindTarget");

	struct FHub
	{
		FState State;
		/** The character the state is for (the HUD's serial when it was read); -1: not read. */
		int32 ReadSerial = -1;
		bool bMemoryOnly = false;
		int32 Serial = 0;
		int32 ListSerial = 0;
		FDetector Detector;
		FLook Last;
		int32 TargetsSerial = 0;
		double NextLook = 0.0;
		/** Chat lines waiting for their second (at most 8). */
		TArray<FString> ChatQueue;
		double NextChat = 0.0;
		TOptional<FTestWorld> TestWorld;
		TOptional<double> TestNow;
		TFunction<void(const FString&)> TestOutput;
	};

	FHub& Hub()
	{
		static FHub H;
		return H;
	}

	double Now()
	{
		const FHub& H = Hub();
		return H.TestNow.IsSet() ? H.TestNow.GetValue() : FPlatformTime::Seconds();
	}

	/** The current character's state, read when the character changes (or the HUD's file is read again). */
	FState& Current()
	{
		FHub& H = Hub();
		if (H.bMemoryOnly)
		{
			return H.State;
		}
		const int32 Serial = PersonalUIHud::ChatStateSerial();
		if (H.ReadSerial != Serial)
		{
			H.ReadSerial = Serial;
			H.State = FromJson(PersonalUIHud::CharacterSection(SectionName));
			++H.Serial;
			++H.ListSerial;
			H.Detector.Reset();
			H.Last = FLook();
			++H.TargetsSerial;
			H.ChatQueue.Reset();
			PersonalUIFindTargetAlerts::SetWorldMarks({});
		}
		return H.State;
	}

	void Changed(bool bList, const FString& What, const TCHAR* Why)
	{
		FHub& H = Hub();
		++H.Serial;
		if (bList)
		{
			++H.ListSerial;
		}
		if (!H.bMemoryOnly)
		{
			PersonalUIHud::SetCharacterSection(SectionName, ToJson(H.State));
		}
		Log(FString::Printf(TEXT("%s (%s)"), *What, Why ? Why : TEXT("")));
	}

	void Output(const FString& What)
	{
		if (Hub().TestOutput)
		{
			Hub().TestOutput(What);
		}
	}

	/** Same area as the host's (ACEPluginCompanion.cpp:39): the same landblock, or both outdoors. */
	bool SameArea(const FACEPosition& A, const FACEPosition& B)
	{
		return A.IsValid() && B.IsValid() && ((uint32(A.CellId) >> 16 == uint32(B.CellId) >> 16) || ((A.CellId & 0xFFFF) < 0x100 && (B.CellId & 0xFFFF) < 0x100));
	}

	/** The client's set, as the host gives it to Third Eye (ACEPluginCompanion.cpp:225-245): nearest first, at most 512. */
	TArray<FSeenObject> Collect()
	{
		FHub& H = Hub();
		if (H.TestWorld.IsSet())
		{
			TArray<FSeenObject> Out = H.TestWorld->Set;
			Out.Sort([](const FSeenObject& A, const FSeenObject& B) { return A.Meters != B.Meters ? A.Meters < B.Meters : A.Guid < B.Guid; });
			return Out;
		}
		TArray<FSeenObject> Out;
		UACEClientSubsystem* Client = PersonalUITargetBar::Client();
		const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
		const FACEPosition Player = PersonalUIWorld::Player();
		if (!Session.IsValid() || !Player.IsValid())
		{
			return Out;
		}
		const int32 Self = Client->GetPlayerGuid();
		const FVector From = Player.ToUnrealLocation();
		for (const TPair<int32, FACEWorldObject>& Pair : Session->GetWorldObjects())
		{
			const FACEWorldObject& O = Pair.Value;
			if (O.Guid == Self || !O.IsSelectableWorldObject() || !SameArea(Player, O.Position))
			{
				continue;
			}
			const double DistSq = FVector::DistSquared(From, O.Position.ToUnrealLocation());
			if (DistSq > FMath::Square(SetMeters * 100.0))
			{
				continue;
			}
			FSeenObject S;
			S.Guid = O.Guid;
			S.Name = O.Name.Left(MaxNameChars);
			S.ClassId = O.WeenieClassId;
			S.Position = O.Position;
			S.bDead = O.bDying;
			S.Meters = FMath::Sqrt(DistSq) / 100.0;
			Out.Add(MoveTemp(S));
		}
		Out.Sort([](const FSeenObject& A, const FSeenObject& B) { return A.Meters != B.Meters ? A.Meters < B.Meters : A.Guid < B.Guid; });
		if (Out.Num() > SetCap)
		{
			Out.SetNum(SetCap);
		}
		return Out;
	}

	bool IsChatWindowOpen(int32 Window)
	{
		const FHub& H = Hub();
		return H.TestWorld.IsSet() ? H.TestWorld->OpenChatWindows.Contains(Window) : PersonalUIChat::IsWindowOpen(Window);
	}

	void SendChat(const FString& Text)
	{
		const EChat Target = ChatTarget(Current().Options.Chat, [](int32 W) { return IsChatWindowOpen(W); });
		Output(FString::Printf(TEXT("chat %d %s"), int32(Target), *Text));
		Log(FString::Printf(TEXT("chat line to %s: '%s'"), ChatName(Target), *Text));
		if (Hub().TestOutput)
		{
			return;
		}
		if (UACEClientSubsystem* Client = PersonalUITargetBar::Client())
		{
			// A local line, nothing is sent to the server. Forced into the one window (bit 0 the main chat, bits 1 to 4 chat windows 1 to 4,
			// as the host's notice with a window, ACEPluginChat.cpp:61) under a filter type no window takes by itself, so it shows only there.
			constexpr int32 OnlyForced = 63;
			Client->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System, OnlyForced, uint8(1u << int32(Target)), FLinearColor::FromSRGBColor(FColor(121, 210, 121)));
		}
	}

	void PlaySound(const TCHAR* Why)
	{
		const FOptions& O = Current().Options;
		const FString File = O.IsDefaultSound() ? PersonalUIFindTargetAlerts::DefaultSoundPath() : O.SoundFile;
		Output(FString::Printf(TEXT("sound %s %d"), O.IsDefaultSound() ? TEXT("default") : *O.SoundName, O.VolumePercent));
		Log(FString::Printf(TEXT("sound asked: '%s' at %d%% (%s)"), *O.SoundLabel(), O.VolumePercent, Why));
		if (!Hub().TestOutput)
		{
			PersonalUIFindTargetAlerts::Play(File, float(O.VolumePercent) / 100.f);
		}
	}

	void ApplyMarks()
	{
		FHub& H = Hub();
		TArray<int32> Ids;
		if (Current().Options.bMarkWorld)
		{
			for (int32 I = 0; I < H.Last.Targets.Num() && I < MarkCap; ++I)
			{
				Ids.Add(H.Last.Targets[I].Guid);
			}
		}
		if (H.TestOutput)
		{
			Output(FString::Printf(TEXT("marks %d"), Ids.Num()));
			return;
		}
		PersonalUIFindTargetAlerts::SetWorldMarks(Ids);
	}

	void DoLook(const TCHAR* Why)
	{
		FHub& H = Hub();
		// Autopack (plan 41): nothing is looked at while Enable Find Target is off.
		if (!PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::FindTarget))
		{
			return;
		}
		FState& S = Current();
		const TArray<FSeenObject> Set = S.Options.bWatch ? Collect() : TArray<FSeenObject>();
		FLook Look = H.Detector.Look(Set, S.Names, H.ListSerial, S.Options, Now());
		bool bSame = Look.Targets.Num() == H.Last.Targets.Num();
		for (int32 I = 0; bSame && I < Look.Targets.Num(); ++I)
		{
			bSame = Look.Targets[I].Guid == H.Last.Targets[I].Guid && Look.Targets[I].Name == H.Last.Targets[I].Name;
		}
		H.Last = MoveTemp(Look);
		if (!bSame)
		{
			++H.TargetsSerial;
		}
		if (H.Last.New.Num() > 0)
		{
			Log(FString::Printf(TEXT("look (%s): %d targets, %d new"), Why, H.Last.Targets.Num(), H.Last.New.Num()));
			if (S.Options.bChat)
			{
				H.ChatQueue.Add(ChatLine(H.Last.New));
				if (H.ChatQueue.Num() > 8)
				{
					H.ChatQueue.RemoveAt(0);
				}
			}
			if (S.Options.bSound)
			{
				PlaySound(TEXT("new targets"));
			}
		}
		if (!S.Options.bWatch || !S.Options.bChat)
		{
			H.ChatQueue.Reset();
		}
		ApplyMarks();
	}
}

namespace PersonalUIFindTarget
{
using namespace PersonalUIFindTargetData;

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Find Target %s"), *Text);
}

// --- The watch list ---------------------------------------------------------------------------------------------------------------

EAddRefusal CanAdd(const TArray<FWatchName>& List, const FString& InText, bool bExact)
{
	const FString Text = InText.TrimStartAndEnd();
	if (Text.IsEmpty())
	{
		return EAddRefusal::Empty;
	}
	if (Text.Len() > MaxNameChars)
	{
		return EAddRefusal::TooLong;
	}
	for (const FWatchName& N : List)
	{
		if (N.bExact == bExact && N.Text.Equals(Text, ESearchCase::IgnoreCase))
		{
			return EAddRefusal::Duplicate;
		}
	}
	return List.Num() >= MaxNames ? EAddRefusal::Full : EAddRefusal::None;
}

bool Add(TArray<FWatchName>& List, const FString& Text, bool bExact)
{
	if (CanAdd(List, Text, bExact) != EAddRefusal::None)
	{
		return false;
	}
	FWatchName N;
	N.Text = Text.TrimStartAndEnd();
	N.bExact = bExact;
	N.bOn = true;
	List.Add(MoveTemp(N));
	return true;
}

const TCHAR* KindName(bool bExact)
{
	return bExact ? TEXT("Exact") : TEXT("Contains");
}

bool NameMatches(const FWatchName& Name, const FString& ObjectName)
{
	return Name.bExact ? ObjectName.Equals(Name.Text, ESearchCase::IgnoreCase) : ObjectName.Contains(Name.Text, ESearchCase::IgnoreCase);
}

// --- The options --------------------------------------------------------------------------------------------------------------------

const TCHAR* ChatName(EChat Chat)
{
	static const TCHAR* const Names[NumChats] = {TEXT("Main Chat"), TEXT("Chat Window 1"), TEXT("Chat Window 2"), TEXT("Chat Window 3"), TEXT("Chat Window 4")};
	return Names[FMath::Clamp(int32(Chat), 0, NumChats - 1)];
}

FString FOptions::SoundLabel() const
{
	return IsDefaultSound() || SoundName.IsEmpty() ? FString(DefaultSoundName) : SoundName;
}

int32 SnapRange(int32 Meters)
{
	return FMath::Clamp(FMath::RoundToInt(float(Meters) / RangeStep) * RangeStep, RangeMin, RangeMax);
}

int32 SnapVolume(int32 Percent)
{
	return FMath::Clamp(FMath::RoundToInt(float(Percent) / VolumeStep) * VolumeStep, 0, 100);
}

TSharedRef<FJsonObject> ToJson(const FState& S)
{
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Names;
	for (const FWatchName& N : S.Names)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("text"), N.Text);
		O->SetBoolField(TEXT("exact"), N.bExact);
		O->SetBoolField(TEXT("on"), N.bOn);
		Names.Add(MakeShared<FJsonValueObject>(O));
	}
	J->SetArrayField(TEXT("names"), Names);
	const FOptions& O = S.Options;
	J->SetBoolField(TEXT("watch"), O.bWatch);
	J->SetBoolField(TEXT("markWorld"), O.bMarkWorld);
	J->SetNumberField(TEXT("range"), O.RangeMeters);
	J->SetBoolField(TEXT("chat"), O.bChat);
	J->SetNumberField(TEXT("chatWindow"), int32(O.Chat));
	J->SetBoolField(TEXT("sound"), O.bSound);
	if (!O.IsDefaultSound())
	{
		J->SetStringField(TEXT("soundFile"), O.SoundFile);
		J->SetStringField(TEXT("soundName"), O.SoundName);
	}
	J->SetNumberField(TEXT("volume"), O.VolumePercent);
	J->SetNumberField(TEXT("nearbySort"), O.NearbySort);
	J->SetBoolField(TEXT("nearbyExpand"), O.bNearbyExpand);
	J->SetBoolField(TEXT("nearbyPlayers"), O.bNearbyPlayers);
	J->SetBoolField(TEXT("nearbyMonsters"), O.bNearbyMonsters);
	J->SetBoolField(TEXT("nearbyOther"), O.bNearbyOther);
	return J;
}

FState FromJson(const TSharedPtr<FJsonObject>& J)
{
	FState S;
	if (!J.IsValid())
	{
		return S;
	}
	const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
	if (J->TryGetArrayField(TEXT("names"), Names))
	{
		for (const TSharedPtr<FJsonValue>& V : *Names)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			FString Text;
			bool bExact = false, bOn = true;
			if (V.IsValid() && V->TryGetObject(O) && (*O)->TryGetStringField(TEXT("text"), Text))
			{
				(*O)->TryGetBoolField(TEXT("exact"), bExact);
				(*O)->TryGetBoolField(TEXT("on"), bOn);
				// A hand-edited file gets the list's rules.
				if (Add(S.Names, Text, bExact))
				{
					S.Names.Last().bOn = bOn;
				}
			}
		}
	}
	FOptions& O = S.Options;
	int32 Number = 0;
	J->TryGetBoolField(TEXT("watch"), O.bWatch);
	J->TryGetBoolField(TEXT("markWorld"), O.bMarkWorld);
	if (J->TryGetNumberField(TEXT("range"), Number))
	{
		O.RangeMeters = SnapRange(Number);
	}
	J->TryGetBoolField(TEXT("chat"), O.bChat);
	if (J->TryGetNumberField(TEXT("chatWindow"), Number))
	{
		O.Chat = EChat(FMath::Clamp(Number, 0, NumChats - 1));
	}
	J->TryGetBoolField(TEXT("sound"), O.bSound);
	J->TryGetStringField(TEXT("soundFile"), O.SoundFile);
	J->TryGetStringField(TEXT("soundName"), O.SoundName);
	if (J->TryGetNumberField(TEXT("volume"), Number))
	{
		O.VolumePercent = SnapVolume(Number);
	}
	if (J->TryGetNumberField(TEXT("nearbySort"), Number))
	{
		O.NearbySort = FMath::Clamp(Number, 0, 3);
	}
	J->TryGetBoolField(TEXT("nearbyExpand"), O.bNearbyExpand);
	J->TryGetBoolField(TEXT("nearbyPlayers"), O.bNearbyPlayers);
	J->TryGetBoolField(TEXT("nearbyMonsters"), O.bNearbyMonsters);
	J->TryGetBoolField(TEXT("nearbyOther"), O.bNearbyOther);
	return S;
}

// --- The detection ------------------------------------------------------------------------------------------------------------------

FString MetersText(double Meters)
{
	return FString::Printf(TEXT("%d m"), FMath::Max(0, FMath::FloorToInt32(Meters)));
}

void FDetector::Reset()
{
	Matches.Reset();
	MatchesSerial = -1;
	Seen.Reset();
}

FLook FDetector::Look(const TArray<FSeenObject>& Set, const TArray<FWatchName>& Names, int32 ListSerial, const FOptions& Options, double Now)
{
	FLook Out;
	if (MatchesSerial != ListSerial || Matches.Num() > 4096)
	{
		MatchesSerial = ListSerial;
		Matches.Reset();
	}
	// What was detected in the last 30 seconds stays known; older is forgotten.
	for (auto It = Seen.CreateIterator(); It; ++It)
	{
		if (Now - It->Value.Time >= NewSeconds)
		{
			It.RemoveCurrent();
		}
	}
	if (!Options.bWatch)
	{
		return Out;
	}
	for (const FSeenObject& O : Set)
	{
		if (O.bDead || O.Meters > double(Options.RangeMeters))
		{
			continue;
		}
		const FString Key = O.Name.ToLower();
		bool bMatch = false;
		if (const bool* Kept = Matches.Find(Key))
		{
			bMatch = *Kept;
		}
		else
		{
			++Worked;
			for (const FWatchName& N : Names)
			{
				if (N.bOn && NameMatches(N, O.Name))
				{
					bMatch = true;
					break;
				}
			}
			Matches.Add(Key, bMatch);
		}
		if (!bMatch)
		{
			continue;
		}
		FTarget T;
		T.Guid = O.Guid;
		T.Name = O.Name;
		T.ClassId = O.ClassId;
		T.Meters = O.Meters;
		T.Position = O.Position;
		const FSeen* Before = Seen.Find(O.Guid);
		if (!Before || Before->Name != O.Name || Before->ClassId != O.ClassId)
		{
			Out.New.Add(T);
		}
		Seen.Add(O.Guid, {O.Name, O.ClassId, Now});
		Out.Targets.Add(MoveTemp(T));
	}
	Out.Targets.StableSort([](const FTarget& A, const FTarget& B) { return A.Meters < B.Meters; });
	Out.New.StableSort([](const FTarget& A, const FTarget& B) { return A.Meters < B.Meters; });
	return Out;
}

// --- The alerts ---------------------------------------------------------------------------------------------------------------------

FString ChatLine(const TArray<FTarget>& New)
{
	FString Text = TEXT("Target Detected: ");
	for (int32 I = 0; I < New.Num() && I < ChatNames; ++I)
	{
		Text += FString::Printf(TEXT("%s%s (%s)"), I > 0 ? TEXT(", ") : TEXT(""), *New[I].Name, *MetersText(New[I].Meters));
	}
	if (New.Num() > ChatNames)
	{
		Text += FString::Printf(TEXT(", +%d More"), New.Num() - ChatNames);
	}
	return Text;
}

EChat ChatTarget(EChat Chosen, TFunctionRef<bool(int32 Window)> IsWindowOpen)
{
	return Chosen == EChat::Main || IsWindowOpen(int32(Chosen)) ? Chosen : EChat::Main;
}

// --- The hub ------------------------------------------------------------------------------------------------------------------------

const FState& State()
{
	return Current();
}

const FOptions& Options()
{
	return Current().Options;
}

const TArray<FWatchName>& Names()
{
	return Current().Names;
}

int32 Serial()
{
	Current();
	return Hub().Serial;
}

int32 ListSerial()
{
	Current();
	return Hub().ListSerial;
}

EAddRefusal CanAddName(const FString& Text, bool bExact)
{
	return CanAdd(Current().Names, Text, bExact);
}

bool AddName(const FString& Text, bool bExact, const TCHAR* Why)
{
	if (!Add(Current().Names, Text, bExact))
	{
		return false;
	}
	Changed(true, FString::Printf(TEXT("name '%s' added (%s)"), *Current().Names.Last().Text, KindName(bExact)), Why);
	return true;
}

bool RemoveName(int32 Index, const TCHAR* Why)
{
	TArray<FWatchName>& List = Current().Names;
	if (!List.IsValidIndex(Index))
	{
		return false;
	}
	const FString Text = List[Index].Text;
	List.RemoveAt(Index);
	Changed(true, FString::Printf(TEXT("name '%s' removed"), *Text), Why);
	return true;
}

bool SetNameOn(int32 Index, bool bOn, const TCHAR* Why)
{
	TArray<FWatchName>& List = Current().Names;
	if (!List.IsValidIndex(Index) || List[Index].bOn == bOn)
	{
		return false;
	}
	List[Index].bOn = bOn;
	Changed(true, FString::Printf(TEXT("name '%s' %s"), *List[Index].Text, bOn ? TEXT("on") : TEXT("off")), Why);
	return true;
}

void SetWatch(bool bOn, const TCHAR* Why)
{
	if (Current().Options.bWatch != bOn)
	{
		Current().Options.bWatch = bOn;
		Changed(false, FString::Printf(TEXT("Watch for Targets %s"), bOn ? TEXT("on") : TEXT("off")), Why);
		// Off: the list is empty at once and no alert comes.
		LookNow(TEXT("Watch for Targets"));
	}
}

void SetMarkWorld(bool bOn, const TCHAR* Why)
{
	if (Current().Options.bMarkWorld != bOn)
	{
		Current().Options.bMarkWorld = bOn;
		Changed(false, FString::Printf(TEXT("Mark Targets in the World %s"), bOn ? TEXT("on") : TEXT("off")), Why);
		ApplyMarks();
	}
}

void SetRange(int32 Meters, const TCHAR* Why)
{
	const int32 Snapped = SnapRange(Meters);
	if (Current().Options.RangeMeters != Snapped)
	{
		Current().Options.RangeMeters = Snapped;
		Changed(false, FString::Printf(TEXT("Detection Range %d m"), Snapped), Why);
	}
}

void SetChat(bool bOn, const TCHAR* Why)
{
	if (Current().Options.bChat != bOn)
	{
		Current().Options.bChat = bOn;
		Changed(false, FString::Printf(TEXT("Chat Alert %s"), bOn ? TEXT("on") : TEXT("off")), Why);
	}
}

void SetChatWindow(EChat Chat, const TCHAR* Why)
{
	if (Current().Options.Chat != Chat)
	{
		Current().Options.Chat = Chat;
		Changed(false, FString::Printf(TEXT("chat alerts to %s"), ChatName(Chat)), Why);
	}
}

void SetSound(bool bOn, const TCHAR* Why)
{
	if (Current().Options.bSound != bOn)
	{
		Current().Options.bSound = bOn;
		Changed(false, FString::Printf(TEXT("Sound Alert %s"), bOn ? TEXT("on") : TEXT("off")), Why);
	}
}

void SetVolume(int32 Percent, const TCHAR* Why)
{
	const int32 Snapped = SnapVolume(Percent);
	if (Current().Options.VolumePercent != Snapped)
	{
		Current().Options.VolumePercent = Snapped;
		Changed(false, FString::Printf(TEXT("Alert Volume %d%%"), Snapped), Why);
	}
}

void SetSoundFile(const FString& File, const FString& Name, const TCHAR* Why)
{
	FOptions& O = Current().Options;
	if (File.IsEmpty() || (O.SoundFile == File && O.SoundName == Name))
	{
		return;
	}
	O.SoundFile = File;
	O.SoundName = Name;
	Changed(false, FString::Printf(TEXT("sound '%s'"), *Name), Why);
}

void UseDefaultSound(const TCHAR* Why)
{
	FOptions& O = Current().Options;
	if (O.IsDefaultSound())
	{
		return;
	}
	O.SoundFile.Reset();
	O.SoundName.Reset();
	Changed(false, TEXT("the default sound"), Why);
}

void SetNearbySort(int32 Sort, const TCHAR* Why)
{
	const int32 Clamped = FMath::Clamp(Sort, 0, 3);
	if (Current().Options.NearbySort != Clamped)
	{
		Current().Options.NearbySort = Clamped;
		Changed(false, FString::Printf(TEXT("Nearby order %d"), Clamped), Why);
	}
}

void SetNearbyExpand(bool bOn, const TCHAR* Why)
{
	if (Current().Options.bNearbyExpand != bOn)
	{
		Current().Options.bNearbyExpand = bOn;
		Changed(false, FString::Printf(TEXT("Nearby Expand All %s"), bOn ? TEXT("on") : TEXT("off")), Why);
	}
}

void SetNearbyShow(int32 Which, bool bOn, const TCHAR* Why)
{
	FOptions& O = Current().Options;
	bool* Box = Which == 0 ? &O.bNearbyPlayers : Which == 1 ? &O.bNearbyMonsters : Which == 2 ? &O.bNearbyOther : nullptr;
	if (Box && *Box != bOn)
	{
		*Box = bOn;
		static const TCHAR* const Names[] = {TEXT("Players"), TEXT("Monsters"), TEXT("Other")};
		Changed(false, FString::Printf(TEXT("Nearby %s %s"), Names[Which], bOn ? TEXT("on") : TEXT("off")), Why);
	}
}

void TestSound(const TCHAR* Why)
{
	PlaySound(Why);
}

const FLook& LastLook()
{
	Current();
	return Hub().Last;
}

int32 TargetsSerial()
{
	Current();
	return Hub().TargetsSerial;
}

bool PositionOf(int32 Guid, FACEPosition& Out)
{
	const FHub& H = Hub();
	if (H.TestWorld.IsSet())
	{
		const FSeenObject* O = H.TestWorld->Set.FindByPredicate([Guid](const FSeenObject& S) { return S.Guid == Guid; });
		if (O)
		{
			Out = O->Position;
		}
		return O != nullptr;
	}
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	const FACEWorldObject* Object = Session.IsValid() ? Session->GetWorldObjects().Find(Guid) : nullptr;
	if (Object)
	{
		Out = Object->Position;
	}
	return Object != nullptr;
}

void LookNow(const TCHAR* Why)
{
	Hub().NextLook = Now() + LookSeconds;
	DoLook(Why);
}

void Tick()
{
	FHub& H = Hub();
	if (!H.TestWorld.IsSet() && (!FPersonalNewInterface::IsActive() || PersonalUIHud::CharacterKey().IsEmpty()))
	{
		if (H.Last.Targets.Num() > 0)
		{
			H.Last = FLook();
			++H.TargetsSerial;
			PersonalUIFindTargetAlerts::SetWorldMarks({});
		}
		return;
	}
	// Autopack (plan 41): Enable Find Target off stops the looks, the alerts and the marks (NoteSwitched dropped what was shown).
	if (!PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::FindTarget))
	{
		return;
	}
	Current();
	const double T = Now();
	if (T >= H.NextLook)
	{
		H.NextLook = T + LookSeconds;
		DoLook(TEXT("tick"));
	}
	if (H.ChatQueue.Num() > 0 && T >= H.NextChat)
	{
		H.NextChat = T + ChatSeconds;
		const FString Line = H.ChatQueue[0];
		H.ChatQueue.RemoveAt(0);
		SendChat(Line);
	}
	PersonalUIFindTargetAlerts::Tick();
}

void NoteSwitched(bool bOn)
{
	FHub& H = Hub();
	if (!bOn)
	{
		H.Last = FLook();
		++H.TargetsSerial;
		H.ChatQueue.Reset();
		H.Detector.Reset();
		if (H.TestOutput)
		{
			Output(TEXT("marks 0"));
		}
		else
		{
			PersonalUIFindTargetAlerts::SetWorldMarks({});
		}
		Log(TEXT("stopped: Enable Find Target off"));
		return;
	}
	// As after a login: the state read again (a test's memory-only state is kept), every target new again, a look at once.
	if (!H.bMemoryOnly)
	{
		H.ReadSerial = -1;
	}
	H.Detector.Reset();
	H.NextLook = 0.0;
	Log(TEXT("started: Enable Find Target on"));
}

void SelectInWorld(int32 Guid, const TCHAR* Why)
{
	Log(FString::Printf(TEXT("%08X selected in the world (%s)"), uint32(Guid), Why));
	if (Hub().TestOutput)
	{
		Output(FString::Printf(TEXT("select %d"), Guid));
		return;
	}
	if (UACEClientSubsystem* Client = PersonalUITargetBar::Client())
	{
		Client->SelectObject(Guid);
	}
}

bool SetAsDestination(int32 Guid, const TCHAR* Why)
{
	FACEPosition At;
	if (!PositionOf(Guid, At) || !At.IsValid())
	{
		return false;
	}
	FString Name;
	for (const FTarget& T : LastLook().Targets)
	{
		if (T.Guid == Guid)
		{
			Name = T.Name;
		}
	}
	// Where the object is now; the destination does not follow it.
	return PersonalUIMapDestination::Set(ACEWaypoint::Coordinates(At), Name, PersonalUIMapDestination::DungeonOf(At), Why);
}

FString SelectedName()
{
	const FHub& H = Hub();
	if (H.TestWorld.IsSet())
	{
		const FSeenObject* O = H.TestWorld->Set.FindByPredicate([&H](const FSeenObject& S) { return S.Guid == H.TestWorld->Selected; });
		return O ? O->Name : FString();
	}
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	if (!Client || Client->GetSelectedObject().Guid == 0)
	{
		return FString();
	}
	FACEWorldObject O;
	return Client->GetWorldObject(Client->GetSelectedObject().Guid, O) ? O.Name.Left(MaxNameChars) : FString();
}

void SetWorldForTests(TOptional<FTestWorld> World)
{
	Hub().TestWorld = MoveTemp(World);
}

void SetNowForTests(TOptional<double> InNow)
{
	Hub().TestNow = InNow;
}

void SetOutputForTests(TFunction<void(const FString& What)> InOutput)
{
	Hub().TestOutput = MoveTemp(InOutput);
}

void ResetForTests()
{
	FHub& H = Hub();
	const int32 Serial = H.Serial + 1, List = H.ListSerial + 1, Targets = H.TargetsSerial + 1;
	H = FHub();
	H.bMemoryOnly = true;
	H.Serial = Serial;
	H.ListSerial = List;
	H.TargetsSerial = Targets;
}

void ReloadState()
{
	FHub& H = Hub();
	H.bMemoryOnly = false;
	H.ReadSerial = -1;
	Current();
}

FString Describe()
{
	const FState& S = Current();
	const FOptions& O = S.Options;
	return FString::Printf(TEXT("%d names; Watch for Targets %s, Mark Targets in the World %s, Detection Range %d m, Chat Alert %s to %s, Sound Alert %s ('%s'), Alert Volume %d%%; %d targets, %d new in the last look"),
		S.Names.Num(), O.bWatch ? TEXT("on") : TEXT("off"), O.bMarkWorld ? TEXT("on") : TEXT("off"), O.RangeMeters, O.bChat ? TEXT("on") : TEXT("off"), ChatName(O.Chat),
		O.bSound ? TEXT("on") : TEXT("off"), *O.SoundLabel(), O.VolumePercent, Hub().Last.Targets.Num(), Hub().Last.New.Num());
}
}
