#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Widgets/SCompoundWidget.h"
#include "Personal/UI/PersonalUIPageArea.h"

class SPersonalUIPxCanvas;
class SPersonalUIButton;
class SPersonalUICoordinateLink;
class SPersonalUICharacterRow;

/**
 * Housing windows (plan 45, 2026-12-09): the World section's House page, the house mark of the Map page and House Recall.
 * - The house's facts: the server's HouseData (a house owned, also for another character of the account) or HouseStatus (none), the
 *   purchase time (the player's quality 199). The page asks the server (SendHouseQuery) when it opens, as retail; the client also asks once
 *   on entering the world, for the map mark; the server sends the data again itself after a buy or a payment.
 * - The rows (as retail's page works them out, RefreshWorldHousePage): the period 30 days, 90 for an apartment; paid when every
 *   maintenance item is paid, or maintenance free; Period Ends, Next Due (paid) or Pay By (not paid); Next Purchase.
 * - Dates in local time, as the Information page's Born.
 * - The location: the house's outdoor cell as retail resolves it (gmHouseUI::GetHouseLocation, as HouseMapLocation in Thwargle's
 *   ACEUIGameplayBinder_World.cpp); none for an apartment.
 */
namespace PersonalUIHousing
{
	/** Retail's maintenance period (House.RentInterval), three times for an apartment; and the wait before another landscape house. */
	inline constexpr int64 PeriodSeconds = 30 * 24 * 60 * 60;

	/** What the page and the map need of the house. */
	struct FFacts
	{
		/** The server answered (HouseData or HouseStatus). */
		bool bQueried = false;
		bool bOwned = false;
		/** 1 cottage, 2 villa, 3 mansion, 4 apartment. */
		int32 Type = 0;
		int64 BuyTime = 0;
		int64 RentTime = 0;
		bool bMaintenanceFree = false;
		TArray<FACEHousePayment> Buy;
		TArray<FACEHousePayment> Rent;
		/** The house's outdoor cell is known (a landscape house): its map coordinates and their text. */
		bool bHasLocation = false;
		FVector2D Coordinates = FVector2D::ZeroVector;
		FString LocationText;
		/** The character's HousePurchaseTimestamp (quality 199), 0 when none. */
		int64 Purchased = 0;
	};
	/** From the client's house information and the purchase time. */
	FFacts FactsFrom(const FACEHouseInfo& Info, int64 Purchased);
	/**
	 * Retail's outdoor cell of the house (24 m cells across Dereth), as HouseMapLocation: none for an apartment, an unknown position or
	 * one off the map. Its coordinates as retail writes them: 48.0N, 29.1E.
	 */
	bool OutdoorCell(const FACEHouseInfo& Info, FIntPoint& Cell);
	FVector2D CellCoordinates(FIntPoint Cell);
	FString CellText(FIntPoint Cell);

	/** One value row: the label, the value (its parts, each with a color), a link (Location), a date's time (0 for none). */
	struct FPart
	{
		FString Text;
		FLinearColor Color;
	};
	struct FRow
	{
		FString Label;
		TArray<FPart> Value;
		bool bLink = false;
		int64 Time = 0;
		FString ValueText() const;
	};
	struct FGroup
	{
		FString Heading;
		TArray<FRow> Rows;
	};
	struct FPage
	{
		TArray<FGroup> Left;
		TArray<FGroup> Right;
		/** House Recall can be used (a house owned). */
		bool bRecall = false;
	};
	/** The colors: values green, a shortfall yellow (the mock-ups' and the House window's). */
	FLinearColor Green();
	FLinearColor Yellow();
	/** The type's name: Cottage, Villa, Mansion, Apartment. */
	FString TypeName(int32 Type);
	/** The page for these facts at Now (Unix seconds); Date writes a time (the page's: local time as Born). */
	FPage PageFor(const FFacts& Facts, int64 Now, const TFunction<FString(int64)>& Date);
	/** Local time, as the Information page's Born (12/9/2026 6:11 PM). */
	FString DateText(int64 UnixSeconds);

	/** The facts now (the client's, or a test's). */
	FFacts Facts();
	/** Goes up when the facts change (the server's answers, the purchase time). */
	int32 Serial();
	/** The house mark of the Map page: a landscape house owned, at its outdoor cell. */
	bool MapMark(FVector2D& OutCoordinates);
	/** The page opened: the server is asked (as retail's page asks when its tab opens). */
	void QueryForPage(const TCHAR* Why);
	/** House Recall: the client's house recall (the server does the rest and answers in chat). */
	void Recall(const TCHAR* Why);
	/** How often the server was asked, and the recalls sent (tests and the log). */
	int32 QueriesSent();
	int32 RecallsSent();
	/** Once a frame while the new interface is on: the one query on entering the world, the serial. */
	void Tick();
	FString Describe();
	/** Tests: facts and a time in place of the client's (unset: the client's), and no query or recall sent to a client. */
	void SetFactsForTests(TOptional<FFacts> Facts);
	void SetNowForTests(TOptional<int64> Now);
	int64 Now();
}

/**
 * The House page (mock-ups World_House_Page_*.png): two boxes in the Information page's look (the left as its left box, the right as its
 * right box), headings, value rows of 30 css px, every second one shaded, labels in the body color, values bold at the right; House Recall
 * at the left box's foot. No scrollbars (it fits).
 */
class SPersonalUIHousePage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIHousePage) {}
		SLATE_ARGUMENT(FString, WindowId)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The page's frame work (Tick calls it; tests too): built again when the facts change. */
	void Refresh(bool bForce = false);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	// What is shown (tests and the console's where).
	const PersonalUIHousing::FPage& Shown() const { return ShownPage; }
	/** A row's value as shown (its parts joined) by heading and label; empty when there is none. */
	FString ValueOf(const FString& Heading, const FString& Label) const;
	TSharedPtr<SPersonalUIButton> GetRecall() const { return RecallButton; }
	TSharedPtr<SPersonalUICoordinateLink> GetLink() const { return Link; }
	TSharedPtr<SWidget> Piece(const FString& What) const;
	int32 GetBuildCount() const { return BuildCount; }

private:
	void Build();
	void BuildBox(int32 Index, const FIntRect& BoxRect, const TArray<PersonalUIHousing::FGroup>& Groups);

	FString WindowId;
	int32 Step = 100;
	FPersonalUIPageArea Area;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIButton> RecallButton;
	TSharedPtr<SPersonalUICoordinateLink> Link;
	PersonalUIHousing::FPage ShownPage;
	int32 BuiltSerial = -1;
	int32 BuiltStep = 0;
	int64 BuiltMinute = -1;
	int32 BuildCount = 0;
};
