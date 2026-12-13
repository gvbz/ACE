#include "Personal/UI/PersonalUIQuestsModel.h"
#include "ACETypes.h"
#include "Mods/ACEWaypoint.h"
#include "Dom/JsonObject.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonSerializer.h"

const FPersonalUIContract* FPersonalUIQuestsSnapshot::FindContract(int32 Id) const
{
	return Contracts.FindByPredicate([Id](const FPersonalUIContract& C) { return C.Id == Id; });
}

const FPersonalUIBookItem* FPersonalUIQuestsSnapshot::FindBook(int32 Guid) const
{
	return Books.FindByPredicate([Guid](const FPersonalUIBookItem& B) { return B.Guid == Guid; });
}

namespace PersonalUIQuestsModel
{
// --- Contracts ---------------------------------------------------------------------------------------------------------------

FString RepeatTime(double Seconds)
{
	// Retail ClientUISystem::DeltaTimeToString (ACEUIGameplayBinder_Social.cpp ContractRepeatTime).
	uint32 Remaining = static_cast<uint32>(FMath::Clamp(Seconds, 0.0, double(MAX_uint32)));
	FString Text;
	const uint32 Units[] = {2592000, 86400, 3600, 60};
	const TCHAR* Suffixes[] = {TEXT("mo"), TEXT("d"), TEXT("h"), TEXT("m")};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Units); ++I)
	{
		if (Remaining >= Units[I])
		{
			Text += FString::Printf(TEXT("%u%s "), Remaining / Units[I], Suffixes[I]);
		}
		Remaining %= Units[I];
	}
	return Text + FString::Printf(TEXT("%us"), Remaining);
}

FString Countdown(double Seconds)
{
	const int32 S = FMath::CeilToInt(FMath::Clamp(Seconds, 0.0, double(MAX_int32)));
	return FString::Printf(TEXT("%dd %02d:%02d:%02d"), S / 86400, (S / 3600) % 24, (S / 60) % 60, S % 60);
}

bool Place(uint32 Cell, const FVector3f& Origin, FVector2D& OutPoint, uint32& OutDungeon)
{
	if (Cell == 0)
	{
		return false;
	}
	FACEPosition Position;
	Position.CellId = int32(Cell);
	Position.Location = FVector(Origin);
	OutPoint = ACEWaypoint::Coordinates(Position);
	OutDungeon = (Cell & 0xFFFFu) >= 0x100u ? (Cell & 0xFFFF0000u) : 0u;
	return true;
}

FString Coordinates(uint32 Cell, const FVector3f& Origin)
{
	FVector2D Point;
	uint32 Dungeon = 0;
	return Place(Cell, Origin, Point, Dungeon) ? ACEWaypoint::Format(Point) : FString(TEXT("-"));
}

namespace
{
	double RepeatLeft(const FPersonalUIContractSource& S)
	{
		return FMath::Max(0.0, S.TimeWhenRepeats - FMath::Max(0.0, S.Elapsed));
	}
}

FString StatusText(const FPersonalUIContractSource& S)
{
	if (S.Stage == 1)
	{
		return TEXT("Available");
	}
	if (S.Stage == 3)
	{
		if (S.TimeWhenRepeats > 0.0)
		{
			const double Left = RepeatLeft(S);
			return Left > 0.0 ? FString::Printf(TEXT("Done (%s to Repeat)"), *RepeatTime(Left)) : FString(TEXT("Available"));
		}
		return S.bInfo && !S.QuestFlagRepeatTime.IsEmpty() ? TEXT("Available") : TEXT("Done");
	}
	// Retail gmContractsUI::FillProgressString: stage - 4 put into the DAT's progress text (5/30 Armoredillos).
	if (S.Stage >= 4 && S.bInfo && !S.DescriptionProgress.IsEmpty())
	{
		FString Text;
		const FString& Format = S.DescriptionProgress;
		for (int32 I = 0; I < Format.Len(); ++I)
		{
			if (Format[I] == '%' && I + 1 < Format.Len())
			{
				if (Format[I + 1] == '%')
				{
					Text.AppendChar('%');
					++I;
					continue;
				}
				if (Format[I + 1] == 'd' || Format[I + 1] == 'u' || Format[I + 1] == 'i')
				{
					Text += FString::FromInt(S.Stage - 4);
					++I;
					continue;
				}
			}
			Text.AppendChar(Format[I]);
		}
		return Text;
	}
	return S.Stage >= 2 ? TEXT("In Progress") : TEXT("");
}

EPersonalUIContractTone Tone(const FString& Status, int32 Stage)
{
	if (Status == TEXT("In Progress"))
	{
		return EPersonalUIContractTone::Progress;
	}
	if (Status == TEXT("Available") || Status.StartsWith(TEXT("Done")))
	{
		return EPersonalUIContractTone::Muted;
	}
	return EPersonalUIContractTone::Ink;
}

FString TimingText(const FPersonalUIContractSource& S)
{
	const double Elapsed = FMath::Max(0.0, S.Elapsed);
	if (S.TimeWhenDone > 0.0)
	{
		return TEXT("Time left: ") + Countdown(S.TimeWhenDone - Elapsed);
	}
	if (S.TimeWhenRepeats > 0.0)
	{
		return TEXT("Available in: ") + Countdown(S.TimeWhenRepeats - Elapsed);
	}
	// The card's words (retail: Not timed).
	return TEXT("Not Timed");
}

FPersonalUIContract MakeContract(const FPersonalUIContractSource& S)
{
	FPersonalUIContract C;
	C.Id = S.Id;
	C.Name = S.bInfo && !S.Name.IsEmpty() ? S.Name : FString::Printf(TEXT("Contract %d"), S.Id);
	C.Status = StatusText(S);
	C.Tone = Tone(C.Status, S.Stage);
	C.Contact = S.bInfo && !S.NameNPCStart.IsEmpty() ? S.NameNPCStart : FString(TEXT("-"));
	C.ContactLocation = S.bInfo ? Coordinates(S.CellNPCStart, S.OriginNPCStart) : FString(TEXT("-"));
	C.QuestArea = S.bInfo ? Coordinates(S.CellQuestArea, S.OriginQuestArea) : FString(TEXT("-"));
	C.bContactPoint = S.bInfo && Place(S.CellNPCStart, S.OriginNPCStart, C.ContactPoint, C.ContactDungeon);
	C.bAreaPoint = S.bInfo && Place(S.CellQuestArea, S.OriginQuestArea, C.AreaPoint, C.AreaDungeon);
	C.Timing = TimingText(S);
	C.Text = S.bInfo ? S.Description : FString();
	C.RepeatLeft = S.Stage == 3 ? RepeatLeft(S) : 0.0;
	C.SortStatus = C.RepeatLeft > 0.0 ? FString(TEXT("Done")) : C.Status;
	return C;
}

void Sort(TArray<FPersonalUIContract>& Contracts, EPersonalUIContractSort By, bool bReverse)
{
	// Retail: the status text (a running repeat timer as Done, then the time left), then the name ignoring case, then the id.
	Contracts.Sort([By, bReverse](const FPersonalUIContract& A, const FPersonalUIContract& B)
	{
		int32 Order = 0;
		if (By == EPersonalUIContractSort::Status)
		{
			Order = A.SortStatus.Compare(B.SortStatus, ESearchCase::IgnoreCase);
			if (Order == 0 && A.RepeatLeft != B.RepeatLeft)
			{
				Order = A.RepeatLeft < B.RepeatLeft ? -1 : 1;
			}
		}
		if (Order == 0)
		{
			Order = A.Name.Compare(B.Name, ESearchCase::IgnoreCase);
		}
		if (Order == 0 && A.Id != B.Id)
		{
			Order = A.Id < B.Id ? -1 : 1;
		}
		return bReverse ? Order > 0 : Order < 0;
	});
}

void ClickHead(EPersonalUIContractSort Column, EPersonalUIContractSort& By, bool& bReverse)
{
	bReverse = By == Column ? !bReverse : false;
	By = Column;
}

FString AbandonText(const FString& Name)
{
	return FString::Printf(TEXT("Abandon %s?"), *Name);
}

// --- Journal -----------------------------------------------------------------------------------------------------------------

FString JournalFileName(const FString& ServerName, int32 PlayerGuid)
{
	return FMD5::HashAnsiString(*FString::Printf(TEXT("%s:%08X"), *ServerName, PlayerGuid)) + TEXT(".json");
}

bool ParseJournal(const FString& Json, TArray<FPersonalUIJournalPage>& Out)
{
	Out.Reset();
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root)
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Pages = nullptr;
	if (Root->TryGetArrayField(TEXT("pages"), Pages))
	{
		for (const TSharedPtr<FJsonValue>& V : *Pages)
		{
			const TSharedPtr<FJsonObject> O = V ? V->AsObject() : nullptr;
			if (!O)
			{
				continue;
			}
			FPersonalUIJournalPage& P = Out.AddDefaulted_GetRef();
			O->TryGetStringField(TEXT("label"), P.Label);
			O->TryGetStringField(TEXT("title"), P.Title);
			O->TryGetStringField(TEXT("notes"), P.Notes);
			O->TryGetStringField(TEXT("location"), P.Location);
			O->TryGetNumberField(TEXT("days"), P.Days);
			O->TryGetNumberField(TEXT("hours"), P.Hours);
			O->TryGetNumberField(TEXT("minutes"), P.Minutes);
			O->TryGetNumberField(TEXT("timerEnd"), P.TimerEnd);
		}
	}
	return true;
}

FString WriteJournal(const TArray<FPersonalUIJournalPage>& Pages)
{
	// As retail's SaveJournal: the same fields in the same order, with the same writer.
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const FPersonalUIJournalPage& P : Pages)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("label"), P.Label);
		O->SetStringField(TEXT("title"), P.Title);
		O->SetStringField(TEXT("notes"), P.Notes);
		O->SetStringField(TEXT("location"), P.Location);
		O->SetNumberField(TEXT("days"), P.Days);
		O->SetNumberField(TEXT("hours"), P.Hours);
		O->SetNumberField(TEXT("minutes"), P.Minutes);
		O->SetNumberField(TEXT("timerEnd"), P.TimerEnd);
		Values.Add(MakeShared<FJsonValueObject>(O));
	}
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetArrayField(TEXT("pages"), Values);
	FString Text;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Text));
	return Text;
}

bool Matches(const FPersonalUIJournalPage& Page, const FString& Search)
{
	return Search.IsEmpty() || Page.Title.Contains(Search, ESearchCase::IgnoreCase) || Page.Notes.Contains(Search, ESearchCase::IgnoreCase)
		|| Page.Label.Contains(Search, ESearchCase::IgnoreCase);
}

TArray<int32> Filter(const TArray<FPersonalUIJournalPage>& Pages, const FString& Search)
{
	TArray<int32> Out;
	for (int32 I = 0; I < Pages.Num(); ++I)
	{
		if (Matches(Pages[I], Search))
		{
			Out.Add(I);
		}
	}
	return Out;
}

FString RecordText(uint32 Cell, const FVector3f& Location)
{
	// Retail's journal Add (AddLocationButton): its own formula and form.
	const double NS = (((Cell >> 16) & 255) * 192. + Location.Y) / 240. - 102.4;
	const double EW = (((Cell >> 24) & 255) * 192. + Location.X) / 240. - 102.4;
	return FString::Printf(TEXT("%.1f%s %.1f%s"), FMath::Abs(NS), NS >= 0 ? TEXT("N") : TEXT("S"), FMath::Abs(EW), EW >= 0 ? TEXT("E") : TEXT("W"));
}

int32 AddPage(TArray<FPersonalUIJournalPage>& Pages)
{
	Pages.AddDefaulted();
	return Pages.Num() - 1;
}

void DeletePage(TArray<FPersonalUIJournalPage>& Pages, int32& Index)
{
	if (Pages.IsValidIndex(Index))
	{
		Pages.RemoveAt(Index);
	}
	if (Pages.IsEmpty())
	{
		Pages.AddDefaulted();
	}
	Index = FMath::Clamp(Index, 0, Pages.Num() - 1);
}

bool CanMove(const TArray<FPersonalUIJournalPage>& Pages, int32 Index, int32 Delta)
{
	return Pages.IsValidIndex(Index) && Pages.IsValidIndex(Index + Delta) && Delta != 0;
}

bool MovePage(TArray<FPersonalUIJournalPage>& Pages, int32& Index, int32 Delta)
{
	if (!CanMove(Pages, Index, Delta))
	{
		return false;
	}
	Pages.Swap(Index, Index + Delta);
	Index += Delta;
	return true;
}

FString DeletePageText(const FPersonalUIJournalPage& Page, int32 Index)
{
	return Page.Title.IsEmpty() ? FString::Printf(TEXT("Delete Page %d?"), Index + 1) : FString::Printf(TEXT("Delete %s?"), *Page.Title);
}

// --- Books -------------------------------------------------------------------------------------------------------------------

bool IsBook(int32 ObjectDescriptionFlags)
{
	return (ObjectDescriptionFlags & 0x100) != 0;
}

TArray<FString> PageOptions(const FPersonalUIOpenBook& Book)
{
	TArray<FString> Out;
	if (Book.bOpen)
	{
		for (int32 I = 0; I < Book.NumPages; ++I)
		{
			Out.Add(FString::Printf(TEXT("Page %d of %d"), I + 1, Book.NumPages));
		}
	}
	return Out;
}

bool CanAddPage(const FPersonalUIOpenBook& Book)
{
	// A write or the book's refresh after an add does not make it unavailable: the click waits for the server's answer (the press
	// itself sends the typed page, so the button must not go grey between press and release).
	return Book.bOpen && Book.NumPages < Book.MaxPages;
}

int32 TextLength(const FString& Text)
{
	int32 N = 0;
	for (const TCHAR C : Text)
	{
		N += C == TEXT('\r') ? 0 : 1;
	}
	return N;
}

FString LimitText(const FString& Text, int32 MaxChars)
{
	if (MaxChars < 0 || TextLength(Text) <= MaxChars)
	{
		return Text;
	}
	FString Out;
	int32 N = 0;
	for (const TCHAR C : Text)
	{
		if (C == TEXT('\r'))
		{
			Out.AppendChar(C);
			continue;
		}
		if (N >= MaxChars)
		{
			break;
		}
		Out.AppendChar(C);
		++N;
	}
	if (Out.EndsWith(TEXT("\r")))
	{
		Out.LeftChopInline(1);
	}
	return Out;
}

FString AuthorText(const FString& Author)
{
	return Author.IsEmpty() ? FString(TEXT("Unknown")) : Author;
}

FString DeleteBookPageText(int32 PageIndex)
{
	return FString::Printf(TEXT("Delete Page %d?"), PageIndex + 1);
}
}
