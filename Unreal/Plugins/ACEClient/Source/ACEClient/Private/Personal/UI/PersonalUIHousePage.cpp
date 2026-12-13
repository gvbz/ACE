// Housing windows (plan 45, 2026-12-09): the World section's House page, the house's facts, the map mark and House Recall
// (PersonalUIHousePage.h).
#include "Personal/UI/PersonalUIHousePage.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUICoordinateLink.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "ACEClientSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIHousingData
{
	struct FState
	{
		TOptional<PersonalUIHousing::FFacts> TestFacts;
		TOptional<int64> TestNow;
		PersonalUIHousing::FFacts Cached;
		bool bCached = false;
		uint32 Hash = 0;
		int32 Serial = 0;
		double NextRead = 0.0;
		bool bWasInWorld = false;
		int32 Queries = 0;
		int32 Recalls = 0;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: house page %s"), *Text);
	}

	FString Num(int64 Value)
	{
		return FText::AsNumber(Value).ToString();
	}

	/** A payment's name as retail writes it (RefreshWorldHousePage): singular for one, else the plural (or the name with an s). */
	FString PayName(const FACEHousePayment& P)
	{
		return P.Required == 1 ? P.Name : P.PluralName.IsEmpty() ? P.Name + TEXT("s") : P.PluralName;
	}

	uint32 HashOf(const PersonalUIHousing::FFacts& F)
	{
		uint32 H = GetTypeHash(F.bQueried) ^ (GetTypeHash(F.bOwned) << 1);
		for (const int64 V : {int64(F.Type), F.BuyTime, F.RentTime, int64(F.bMaintenanceFree), F.Purchased, int64(F.bHasLocation)})
		{
			H = HashCombine(H, GetTypeHash(V));
		}
		H = HashCombine(H, GetTypeHash(F.LocationText));
		for (const TArray<FACEHousePayment>* List : {&F.Buy, &F.Rent})
		{
			for (const FACEHousePayment& P : *List)
			{
				H = HashCombine(H, HashCombine(GetTypeHash(P.Required), HashCombine(GetTypeHash(P.Paid), HashCombine(GetTypeHash(P.Wcid), GetTypeHash(P.Name)))));
			}
			H = HashCombine(H, GetTypeHash(List->Num()));
		}
		return H;
	}

	PersonalUIHousing::FFacts ReadClient()
	{
		UACEClientSubsystem* C = PersonalUIServerWindows::Client();
		if (!C)
		{
			return PersonalUIHousing::FFacts();
		}
		return PersonalUIHousing::FactsFrom(C->GetHouseInfo(), C->GetPlayerVitalsView().StatQualityInts.FindRef(199));
	}

	/** Takes the facts in; true when they changed (the serial goes up). */
	bool Take(const PersonalUIHousing::FFacts& Facts)
	{
		FState& St = S();
		const uint32 Hash = HashOf(Facts);
		St.Cached = Facts;
		const bool bChanged = !St.bCached || Hash != St.Hash;
		St.bCached = true;
		St.Hash = Hash;
		if (bChanged)
		{
			++St.Serial;
		}
		return bChanged;
	}
}

namespace PersonalUIHousing
{
using namespace PersonalUIHousingData;

FString FRow::ValueText() const
{
	FString Out;
	for (const FPart& P : Value)
	{
		Out += P.Text;
	}
	return Out;
}

FLinearColor Green()
{
	// The Character pages' value green (ink-value).
	return FLinearColor(FColor(0x79, 0xD2, 0x79));
}

FLinearColor Yellow()
{
	// The mock-ups' yellow (Mockups_2026-12-10_housing.py, YELLOW), as the House window's amount that is short.
	return FLinearColor(FColor(230, 200, 90));
}

bool OutdoorCell(const FACEHouseInfo& Info, FIntPoint& Cell)
{
	// As HouseMapLocation (ACEUIGameplayBinder_World.cpp): gmHouseUI::GetHouseLocation resolves the outside cell before showing the
	// coordinates; a landscape house can be in a building cell. 24 m cells across Dereth's 48,960 m.
	const FACEPosition& Pos = Info.Position;
	const uint32 Local = uint32(Pos.CellId) & 0xFFFF;
	if (!Info.bOwned || Info.HouseType == 4 || !Pos.IsValid()
		|| !((Local >= 1 && Local <= 64) || (Local >= 0x100 && Local <= 0xFFFD) || Local == 0xFFFF)
		|| !FMath::IsFinite(Pos.Location.X) || !FMath::IsFinite(Pos.Location.Y))
	{
		return false;
	}
	double X = Pos.Location.X, Y = Pos.Location.Y;
	X = FMath::Abs(X) < 0.0002 ? 0.0 : X;
	Y = FMath::Abs(Y) < 0.0002 ? 0.0 : Y;
	const uint32 Id = uint32(Pos.CellId);
	const double GX = ((Id >> 24) & 0xFF) * 192.0 + X, GY = ((Id >> 16) & 0xFF) * 192.0 + Y;
	if (GX < 0.0 || GY < 0.0 || GX >= 48960.0 || GY >= 48960.0)
	{
		return false;
	}
	Cell = FIntPoint(FMath::FloorToInt(GX / 24.0), FMath::FloorToInt(GY / 24.0));
	return true;
}

FVector2D CellCoordinates(FIntPoint Cell)
{
	// Retail's numbers for the cell (its text: the value's size, S or W below 1024), signed as the text reads.
	const double NS = FMath::Abs((Cell.Y - 1024) * .1 + .5), EW = FMath::Abs((Cell.X - 1024) * .1 + .5);
	return FVector2D(Cell.X < 1024 ? -EW : EW, Cell.Y < 1024 ? -NS : NS);
}

FString CellText(FIntPoint Cell)
{
	return FString::Printf(TEXT("%.1f%s, %.1f%s"), FMath::Abs((Cell.Y - 1024) * .1 + .5), Cell.Y < 1024 ? TEXT("S") : TEXT("N"),
		FMath::Abs((Cell.X - 1024) * .1 + .5), Cell.X < 1024 ? TEXT("W") : TEXT("E"));
}

FFacts FactsFrom(const FACEHouseInfo& Info, int64 Purchased)
{
	FFacts F;
	F.bQueried = Info.bQueried;
	F.bOwned = Info.bOwned;
	F.Type = Info.HouseType;
	F.BuyTime = Info.BuyTime;
	F.RentTime = Info.RentTime;
	F.bMaintenanceFree = Info.bMaintenanceFree;
	F.Buy = Info.Buy;
	F.Rent = Info.Rent;
	F.Purchased = Purchased;
	FIntPoint Cell;
	if (OutdoorCell(Info, Cell))
	{
		F.bHasLocation = true;
		F.Coordinates = CellCoordinates(Cell);
		F.LocationText = CellText(Cell);
	}
	return F;
}

FString TypeName(int32 Type)
{
	switch (Type)
	{
	case 1: return TEXT("Cottage");
	case 2: return TEXT("Villa");
	case 3: return TEXT("Mansion");
	case 4: return TEXT("Apartment");
	default: return TEXT("Unknown");
	}
}

FString DateText(int64 UnixSeconds)
{
	return PersonalUICharacterModel::BornText(UnixSeconds);
}

FPage PageFor(const FFacts& F, int64 NowSeconds, const TFunction<FString(int64)>& Date)
{
	FPage Page;
	// Before the server answers the boxes are empty (it answers at once).
	if (!F.bQueried)
	{
		return Page;
	}
	auto One = [](const FString& Text, FLinearColor Color) { return TArray<FPart>{{Text, Color}}; };
	auto When = [&Date](int64 Time, FLinearColor Color)
	{
		FRow R;
		R.Value = {{Date ? Date(Time) : FString::Printf(TEXT("%lld"), Time), Color}};
		R.Time = Time;
		return R;
	};
	// The wait after a landscape house was bought (retail: the purchase time plus 30 days; apartments are not held).
	const int64 NextLandscape = F.Purchased > 0 ? F.Purchased + PeriodSeconds : 0;
	const bool bWaiting = NextLandscape > NowSeconds;
	if (!F.bOwned)
	{
		FRow Line;
		Line.Label = TEXT("You do not own a house.");
		Page.Left.Add({TEXT("House"), {Line}});
		FRow Landscape = bWaiting ? When(NextLandscape, Green()) : FRow();
		Landscape.Label = TEXT("Landscape House");
		if (!bWaiting)
		{
			Landscape.Value = One(TEXT("Now"), Green());
		}
		FRow Apartment;
		Apartment.Label = TEXT("Apartment");
		Apartment.Value = One(TEXT("Now"), Green());
		Page.Right.Add({TEXT("Next Purchase"), {Landscape, Apartment}});
		return Page;
	}
	// Left: the house and its purchase price.
	{
		FGroup House;
		House.Heading = TEXT("House");
		FRow Type;
		Type.Label = TEXT("Type");
		Type.Value = One(TypeName(F.Type), Green());
		House.Rows.Add(Type);
		if (F.Type != 4 && F.bHasLocation)
		{
			FRow Location;
			Location.Label = TEXT("Location");
			Location.Value = One(F.LocationText, Green());
			Location.bLink = true;
			House.Rows.Add(Location);
		}
		FRow Bought = When(F.BuyTime, Green());
		Bought.Label = TEXT("Bought");
		House.Rows.Add(Bought);
		Page.Left.Add(House);
		FGroup Price;
		Price.Heading = TEXT("Purchase Price");
		for (const FACEHousePayment& P : F.Buy)
		{
			FRow Row;
			Row.Label = PayName(P);
			Row.Value = One(Num(P.Required), Green());
			Price.Rows.Add(Row);
		}
		Page.Left.Add(Price);
	}
	// Right: the maintenance and the next purchase.
	{
		FGroup Rent;
		Rent.Heading = TEXT("Maintenance");
		bool bPaid = true;
		for (const FACEHousePayment& P : F.Rent)
		{
			FRow Row;
			Row.Label = PayName(P);
			if (P.Paid >= P.Required)
			{
				Row.Value = One(FString::Printf(TEXT("%s / %s"), *Num(P.Paid), *Num(P.Required)), Green());
			}
			else
			{
				Row.Value = {{Num(P.Paid), Yellow()}, {FString::Printf(TEXT(" / %s"), *Num(P.Required)), Green()}};
				bPaid = false;
			}
			Rent.Rows.Add(Row);
		}
		FRow Status;
		Status.Label = TEXT("Status");
		if (F.bMaintenanceFree)
		{
			// A house that needs no maintenance: no date rows.
			Status.Value = One(TEXT("Maintenance Free"), Green());
			Rent.Rows.Add(Status);
		}
		else
		{
			Status.Value = bPaid ? One(TEXT("Paid for This Period"), Green()) : One(TEXT("Not Paid"), Yellow());
			Rent.Rows.Add(Status);
			const int64 Period = F.Type == 4 ? 3 * PeriodSeconds : PeriodSeconds;
			FRow Ends = When(F.RentTime + Period, Green());
			Ends.Label = TEXT("Period Ends");
			Rent.Rows.Add(Ends);
			if (bPaid)
			{
				FRow Next = When(F.RentTime + 2 * Period, Green());
				Next.Label = TEXT("Next Due");
				Rent.Rows.Add(Next);
			}
			else
			{
				FRow PayBy = When(F.RentTime + Period, Yellow());
				PayBy.Label = TEXT("Pay By");
				Rent.Rows.Add(PayBy);
			}
		}
		Page.Right.Add(Rent);
		FRow Landscape = bWaiting ? When(NextLandscape, Green()) : FRow();
		Landscape.Label = TEXT("Landscape House");
		if (!bWaiting)
		{
			Landscape.Value = One(TEXT("After Abandoning"), Green());
		}
		FRow Apartment;
		Apartment.Label = TEXT("Apartment");
		Apartment.Value = One(TEXT("After Abandoning"), Green());
		Page.Right.Add({TEXT("Next Purchase"), {Landscape, Apartment}});
	}
	Page.bRecall = true;
	return Page;
}

FFacts Facts()
{
	FState& St = S();
	if (St.TestFacts.IsSet())
	{
		return St.TestFacts.GetValue();
	}
	if (!St.bCached)
	{
		Take(ReadClient());
	}
	return St.Cached;
}

int32 Serial()
{
	return S().Serial;
}

bool MapMark(FVector2D& Out)
{
	const FFacts F = Facts();
	if (!F.bOwned || F.Type == 4 || !F.bHasLocation)
	{
		return false;
	}
	Out = F.Coordinates;
	return true;
}

void QueryForPage(const TCHAR* Why)
{
	FState& St = S();
	++St.Queries;
	if (St.TestFacts.IsSet())
	{
		Log(FString::Printf(TEXT("query (%s; tests: not sent)"), Why));
		return;
	}
	if (UACEClientSubsystem* C = PersonalUIServerWindows::Client(); C && C->GetSessionState() == EACESessionState::InWorld)
	{
		C->SendHouseQuery();
		Log(FString::Printf(TEXT("query sent (%s)"), Why));
	}
}

void Recall(const TCHAR* Why)
{
	FState& St = S();
	if (!PageFor(Facts(), Now(), nullptr).bRecall)
	{
		Log(FString::Printf(TEXT("House Recall (%s): not available"), Why));
		return;
	}
	++St.Recalls;
	if (St.TestFacts.IsSet())
	{
		Log(FString::Printf(TEXT("House Recall (%s; tests: not sent)"), Why));
		return;
	}
	if (UACEClientSubsystem* C = PersonalUIServerWindows::Client(); C && C->GetSessionState() == EACESessionState::InWorld)
	{
		C->SendTeleToHouse();
		Log(FString::Printf(TEXT("House Recall sent (%s)"), Why));
	}
}

int32 QueriesSent()
{
	return S().Queries;
}

int32 RecallsSent()
{
	return S().Recalls;
}

void Tick()
{
	FState& St = S();
	if (St.TestFacts.IsSet())
	{
		return;
	}
	UACEClientSubsystem* C = PersonalUIServerWindows::Client();
	const bool bInWorld = C && C->GetSessionState() == EACESessionState::InWorld;
	if (bInWorld && !St.bWasInWorld)
	{
		// Once on entering the world, for the map's house mark (retail asks only when its House page opens).
		QueryForPage(TEXT("entering the world"));
	}
	St.bWasInWorld = bInWorld;
	// The facts change only with the server's answers: read four times a second.
	const double At = FPlatformTime::Seconds();
	if (At >= St.NextRead)
	{
		St.NextRead = At + 0.25;
		if (Take(bInWorld ? ReadClient() : FFacts()))
		{
			Log(FString::Printf(TEXT("facts changed: %s"), *Describe()));
		}
	}
}

FString Describe()
{
	const FFacts F = Facts();
	if (!F.bQueried)
	{
		return TEXT("not answered yet");
	}
	if (!F.bOwned)
	{
		return FString::Printf(TEXT("no house; purchased %lld"), F.Purchased);
	}
	return FString::Printf(TEXT("%s%s%s, bought %lld, rent time %lld, maintenance free %d, %d buy and %d maintenance items; purchased %lld"),
		*TypeName(F.Type), F.bHasLocation ? TEXT(" at ") : TEXT(""), *F.LocationText, F.BuyTime, F.RentTime, F.bMaintenanceFree ? 1 : 0, F.Buy.Num(), F.Rent.Num(), F.Purchased);
}

void SetFactsForTests(TOptional<FFacts> InFacts)
{
	FState& St = S();
	St.TestFacts = InFacts;
	Take(InFacts.IsSet() ? InFacts.GetValue() : FFacts());
	if (!InFacts.IsSet())
	{
		St.bCached = false;
	}
}

void SetNowForTests(TOptional<int64> InNow)
{
	S().TestNow = InNow;
	++S().Serial;
}

int64 Now()
{
	return S().TestNow.IsSet() ? S().TestNow.GetValue() : FDateTime::UtcNow().ToUnixTimestamp();
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.HousePage"),
		TEXT("Housing windows: the House page's facts. log; query (asks the server, as the page does when it opens); recall (House Recall)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			if (Verb == TEXT("query")) QueryForPage(TEXT("console"));
			else if (Verb == TEXT("recall")) Recall(TEXT("console"));
			const FPage Page = PageFor(Facts(), Now(), [](int64 T) { return DateText(T); });
			FString Rows;
			for (const TArray<FGroup>* Side : {&Page.Left, &Page.Right})
			{
				for (const FGroup& G : *Side)
				{
					Rows += FString::Printf(TEXT(" [%s]"), *G.Heading);
					for (const FRow& R : G.Rows)
					{
						Rows += FString::Printf(TEXT(" %s=%s;"), *R.Label, *R.ValueText());
					}
				}
			}
			Log(FString::Printf(TEXT("(console): %s; queries %d, recalls %d;%s"), *Describe(), QueriesSent(), RecallsSent(), *Rows));
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page

namespace PersonalUIHousePageData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FText Txt(const FString& S)
	{
		return FText::FromString(S);
	}
}

void SPersonalUIHousePage::Construct(const FArguments& InArgs)
{
	WindowId = InArgs._WindowId;
	// As retail's page when its tab opens: the server is asked.
	PersonalUIHousing::QueryForPage(TEXT("page opened"));
	Build();
}

void SPersonalUIHousePage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Refresh();
}

void SPersonalUIHousePage::Refresh(bool bForce)
{
	// Built again when the facts change, at another step, and once a minute (a date of the next purchase passes).
	const int64 Minute = PersonalUIHousing::Now() / 60;
	if (bForce || BuiltSerial != PersonalUIHousing::Serial() || BuiltStep != PersonalUIScale::Step() || BuiltMinute != Minute)
	{
		Build();
	}
}

FString SPersonalUIHousePage::ValueOf(const FString& Heading, const FString& Label) const
{
	for (const TArray<PersonalUIHousing::FGroup>* Side : {&ShownPage.Left, &ShownPage.Right})
	{
		for (const PersonalUIHousing::FGroup& G : *Side)
		{
			if (G.Heading != Heading)
			{
				continue;
			}
			for (const PersonalUIHousing::FRow& R : G.Rows)
			{
				if (R.Label == Label)
				{
					return R.ValueText();
				}
			}
		}
	}
	return FString();
}

TSharedPtr<SWidget> SPersonalUIHousePage::Piece(const FString& What) const
{
	const FString W = What.ToLower();
	if (W == TEXT("recall"))
	{
		return RecallButton;
	}
	if (W == TEXT("location") || W == TEXT("link"))
	{
		return Link;
	}
	return nullptr;
}

void SPersonalUIHousePage::Build()
{
	using namespace PersonalUIHousePageData;
	Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltSerial = PersonalUIHousing::Serial();
	BuiltMinute = PersonalUIHousing::Now() / 60;
	++BuildCount;
	ShownPage = PersonalUIHousing::PageFor(PersonalUIHousing::Facts(), PersonalUIHousing::Now(), [](int64 T) { return PersonalUIHousing::DateText(T); });
	Link.Reset();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("World"));
	const FIntPoint SizePx(Css(PersonalUIMenu::InsideWidthCss, Step), Css(PersonalUIMenu::InsideHeightCss, Step) - PersonalUIMenu::RowsPx(Section, Step));
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(SizePx);
	Area = FPersonalUIPageArea::ForSection(Section, Step);
	// The Information page's two boxes: 1fr and 1.25fr of the content area's width with a 24 css px gap, both down to the bottom line.
	const float LeftW = (Area.Width() - 24.f) / 2.25f;
	const float BoxH = Area.FillTo(16.f);
	const FIntRect LeftRect(Css(16.f, Step), Css(16.f, Step), Css(16.f + LeftW, Step), Css(16.f + BoxH, Step));
	const FIntRect RightRect(Css(16.f + LeftW, Step) + Css(24.f, Step), Css(16.f, Step), Css(Area.Right(), Step), Css(Area.Bottom(), Step));
	BuildBox(0, LeftRect, ShownPage.Left);
	BuildBox(1, RightRect, ShownPage.Right);
	// House Recall at the left box's foot, 16 css px in (the mock-up's place), 140 css px wide.
	const bool bRecall = ShownPage.bRecall;
	RecallButton = SNew(SPersonalUIButton).Text(Txt(TEXT("House Recall"))).Color(EPersonalUIButtonColor::Red).FixedWidthPx(Css(140.f, Step))
		.bWaiting(!bRecall)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIHousing::Recall(TEXT("House Recall")); }));
	const int32 ButtonH = Css(32.f, Step);
	const int32 ButtonX = LeftRect.Min.X + Css(16.f, Step);
	const int32 ButtonY = LeftRect.Max.Y - Css(16.f, Step) - ButtonH;
	Canvas->Add(RecallButton.ToSharedRef(), FIntRect(ButtonX, ButtonY, ButtonX + Css(140.f, Step), ButtonY + ButtonH));
	ChildSlot[Canvas.ToSharedRef()];
}

void SPersonalUIHousePage::BuildBox(int32 Index, const FIntRect& BoxRect, const TArray<PersonalUIHousing::FGroup>& Groups)
{
	using namespace PersonalUIHousePageData;
	// The Information page's box (BuildInfoBox): inside, padding 10 10 0; each group a heading (20, then 4 and 2), its rows (28, 2
	// apart, every second one shaded), 14 css px after the group. The rows fill the box (no scrollbar's room: it fits).
	const int32 ContentW = BoxRect.Width();
	const float RowCss = float(PersonalUISizes::ValueRowCss);
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	PersonalUIFonts::FSpec Bold = PersonalUIFonts::Body();
	Bold.bBold = true;
	const FSlateFontInfo BoldFont = PersonalUIFonts::Font(Bold);
	const int32 LineH = PersonalUIFonts::LineHeightPx(Bold, Step);
	float Y = 10.f;
	for (const PersonalUIHousing::FGroup& Group : Groups)
	{
		Content->Add(SNew(SPersonalUIHeading).Text(Txt(Group.Heading)).WidthCss(300), FIntRect(Css(10.f, Step), Css(Y, Step), ContentW - Css(10.f, Step), Css(Y + 20.f, Step)));
		Y += 20.f + 4.f + 2.f;
		for (int32 R = 0; R < Group.Rows.Num(); ++R)
		{
			const PersonalUIHousing::FRow& Row = Group.Rows[R];
			// One part: the row's own value; a link or two colors: the row's value is empty and the value is drawn over it where the row
			// draws its value (right, 8 css px in, on the row's text line), as the Contracts page's links.
			const bool bOwnValue = !Row.bLink && Row.Value.Num() <= 1;
			const FLinearColor Color = Row.Value.Num() ? Row.Value[0].Color : PersonalUIHousing::Green();
			TSharedRef<SPersonalUICharacterRow> RowWidget = SNew(SPersonalUICharacterRow)
				.bBand((R % 2) == 1)
				.BandAlpha(SPersonalUICharacterRow::CharacterBandAlpha)
				.Label(Txt(Row.Label))
				.Value(Txt(bOwnValue ? Row.ValueText() : FString()))
				.ValueColor(FSlateColor(Color))
				.Visibility(EVisibility::HitTestInvisible);
			const FIntRect RowRect(Css(10.f, Step), Css(Y, Step), ContentW - Css(10.f, Step), Css(Y + RowCss, Step));
			Content->Add(RowWidget, RowRect);
			if (!bOwnValue)
			{
				const int32 Top = RowRect.Min.Y + (RowRect.Height() - LineH) / 2;
				const FIntRect ValueRect(RowRect.Min.X + Css(120.f, Step), Top, RowRect.Max.X - Css(8.f, Step), Top + LineH);
				if (Row.bLink)
				{
					// The location: a coordinate link (5.18): it sets the destination and centers the Map page; the Map page is not opened.
					const FVector2D Coordinates = PersonalUIHousing::Facts().Coordinates;
					SAssignNew(Link, SPersonalUICoordinateLink).Text(Txt(Row.ValueText()))
						.OnClicked(FSimpleDelegate::CreateLambda([Coordinates] { PersonalUIWorld::GoTo(Coordinates, TEXT("House"), 0, TEXT("House page link")); }));
					Content->Add(SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible).HAlign(HAlign_Right)[Link.ToSharedRef()], ValueRect);
				}
				else
				{
					TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox).Visibility(EVisibility::HitTestInvisible);
					for (const PersonalUIHousing::FPart& Part : Row.Value)
					{
						Parts->AddSlot().AutoWidth()[SNew(STextBlock).Text(Txt(Part.Text)).Font(BoldFont).ColorAndOpacity(FSlateColor(Part.Color))];
					}
					Content->Add(SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Right).VAlign(VAlign_Top)
						.Padding(0.f, PersonalUIScale::Units(PersonalUIFonts::LineTopPx(LineH, Bold, Step)), 0.f, 0.f)[Parts], ValueRect);
				}
			}
			Y += RowCss + (R + 1 < Group.Rows.Num() ? 2.f : 0.f);
		}
		Y += 14.f;
	}
	Content->SetSizePx(FIntPoint(ContentW, Css(Y, Step)));
	const float BoxWCss = float(BoxRect.Width()) * 100.f / float(Step);
	const float BoxHCss = float(BoxRect.Height()) * 100.f / float(Step);
	TSharedRef<SPersonalUIScrollBox> Box = SNew(SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(BoxWCss)).HeightCss(FMath::RoundToInt(BoxHCss)).StepCss(28)[Content];
	Box->SetViewHeightPx(BoxRect.Height());
	Canvas->Add(Box, BoxRect);
	(void)Index;
}
