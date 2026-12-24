#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Personal/PersonalStressRoute.h"

namespace PersonalStressRouteTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	/** East along the middle of landblock 0A14, over two borders, then north over one. */
	const TCHAR* const Sample = TEXT("# a comment\npoint\t2000\t3900\t10.5\tflat\npoint\t2400\t3900\t12\thills\npoint\t2400\t4100\t20\thills\n\npen\tpen-a\t0xF1E70024\t118\t88\t0.005\t30\n");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalStressRouteFileTest, "ACE.Personal.StressRoute.File", PersonalStressRouteTests::Flags)
bool FPersonalStressRouteFileTest::RunTest(const FString&)
{
	using namespace PersonalStressRoute;
	FRoute Route;
	FString Error;
	if (!TestTrue(TEXT("The route reads"), Read(PersonalStressRouteTests::Sample, Route, Error))) return false;
	TestEqual(TEXT("Points"), Route.Points.Num(), 3);
	TestEqual(TEXT("Its length"), Route.Length(), 600.);
	TestEqual(TEXT("Its crossings: two borders east, one north"), Route.Crossings(), 3);
	TestTrue(TEXT("The pen"), Route.Pens.Num() == 1 && Route.Pens[0].Name == TEXT("pen-a") && Route.Pens[0].Cell == 0xF1E70024u && Route.Pens[0].Place.Equals(FVector(118., 88., .005)) && Route.Pens[0].Seconds == 30.);
	TestTrue(TEXT("A place on the way"), Route.PlaceAt(500.).Equals(FVector2D(2400., 4000.)) && Route.PlaceAt(-5.).Equals(FVector2D(2000., 3900.)) && Route.PlaceAt(900.).Equals(FVector2D(2400., 4100.)));
	TestTrue(TEXT("The stretch of a place"), Route.StretchAt(0.) == TEXT("flat") && Route.StretchAt(399.) == TEXT("flat") && Route.StretchAt(401.) == TEXT("hills") && Route.StretchAt(600.) == TEXT("hills"));
	double Away = 0.;
	TestEqual(TEXT("The nearest place, past a corner"), Route.Nearest(FVector2D(2403., 3950.), 390., 100., Away), 450.);
	TestEqual(TEXT("and how far off it is"), Away, 3.);
	TestEqual(TEXT("It never goes back"), Route.Nearest(FVector2D(2100., 3900.), 200., 50., Away), 200.);
	TestEqual(TEXT("nor further than it looks"), Route.Nearest(FVector2D(2390., 3900.), 200., 50., Away), 250.);

	for (const TCHAR* Bad : {TEXT(""), TEXT("point\t1\t2\t3\tflat\n"), TEXT("point\t1\t2\t3\tflat\npoint\t1\t2\t3\tflat\n"), TEXT("point\t1\tx\t3\tflat\npoint\t4\t5\t6\tflat\n"), TEXT("point\t1\t2\t3\npoint\t4\t5\t6\n"), TEXT("road\t1\t2\n")})
	{
		Error.Reset();
		TestTrue(FString::Printf(TEXT("Refused with a reason: '%s'"), Bad), !Read(Bad, Route, Error) && !Error.IsEmpty());
	}
	TestEqual(TEXT("The client's line to a place, facing east"), Teleloc(FVector2D(192. * 0xF1 + 118., 192. * 0xE7 + 88.), .005, 90.), FString(TEXT("@teleloc 0xF1E70024 118.00 88.00 0.005 0.70711 0 0 -0.70711")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalStressRouteTurnTest, "ACE.Personal.StressRoute.Turn", PersonalStressRouteTests::Flags)
bool FPersonalStressRouteTurnTest::RunTest(const FString&)
{
	using namespace PersonalStressRoute;
	TestTrue(TEXT("Headings are clockwise from north"), FMath::IsNearlyEqual(Heading(FVector2D(1., 0.)), 90.) && FMath::IsNearlyEqual(Heading(FVector2D(0., 1.)), 0.) && FMath::IsNearlyEqual(Heading(FVector2D(-1., 0.)), -90.));
	TestEqual(TEXT("A small error is left alone"), Turn(0, 3., .6), 0);
	TestEqual(TEXT("A larger one is turned to, right"), Turn(0, 10., .6), 1);
	TestEqual(TEXT("and left, over the north"), Turn(0, 350., .6), -1);
	// At every frame time from 2 to 50 ms a turn ends near the heading and stays there.
	for (const double Ms : {2., 5., 16., 33., 50.})
		for (const double From : {-170., -40., -5., 5., 90., 179.})
		{
			const double Step = FMath::RadiansToDegrees(2.25) * Ms / 1000.;
			double Error = From;
			int32 Now = 0, Changes = 0;
			for (int32 I = 0; I < int32(3000. / Ms); ++I)
			{
				const int32 Next = Turn(Now, Error, Step);
				Changes += Next != Now;
				Now = Next;
				Error = FRotator::NormalizeAxis(Error - Now * Step);
			}
			TestTrue(FString::Printf(TEXT("From %.0f degrees at %.0f ms: %.2f left after %d key changes"), From, Ms, Error, Changes), FMath::Abs(Error) <= FMath::Max(4., Step * .5 + .01) && Now == 0 && Changes <= 2);
		}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalStressRouteTableTest, "ACE.Personal.StressRoute.Table", PersonalStressRouteTests::Flags)
bool FPersonalStressRouteTableTest::RunTest(const FString&)
{
	using namespace PersonalStressRoute;
	// 1,000 frames of 5.001 to 6.000 ms in a mixed order; 5 of them are hitches, and 3 more are in a loading screen.
	TArray<FFrameTimes> Frames;
	for (int32 I = 0; I < 1000; ++I)
	{
		FFrameTimes Frame;
		Frame.Ms = 5.f + float((I * 617) % 1000 + 1) / 1000.f;
		Frame.Game = 2.f;
		Frame.Render = 3.f;
		Frame.Gpu = 4.f;
		Frame.Leg = I < 600 ? 0 : 1;
		Frames.Add(Frame);
	}
	const TPair<int32, float> Hitches[] = {{100, 11.f}, {250, 25.f}, {251, 21.f}, {700, 80.f}, {999, 12.5f}};
	for (const auto& Hitch : Hitches) Frames[Hitch.Key].Ms = Hitch.Value;
	for (const int32 I : {400, 401, 402})
	{
		Frames[I].Kind = EFrame::Loading;
		Frames[I].Ms = 500.f;
	}
	const FNumbers All = Measure(Frames, [](const FFrameTimes&) { return true; });
	TestEqual(TEXT("Frames of play"), All.Frames, 997);
	TestTrue(TEXT("Loading is counted apart"), All.LoadingFrames == 3 && FMath::IsNearlyEqual(All.LoadingSeconds, 1.5, 1e-6));
	TestTrue(FString::Printf(TEXT("The median: %.3f"), All.Median), FMath::IsNearlyEqual(All.Median, 5.5, .006));
	TestTrue(FString::Printf(TEXT("The 99th percentile, under the hitches: %.3f"), All.P99), All.P99 > 5.98 && All.P99 <= 6.);
	TestEqual(TEXT("The 99.9th percentile of 997 frames is the longest"), All.P999, 80.);
	TestEqual(TEXT("The longest"), All.Worst, 80.);
	TestTrue(TEXT("Over 20 ms, over 50 ms and over twice the median"), All.Over20 == 3 && All.Over50 == 1 && All.OverTwice == 4);
	TestTrue(TEXT("The threads and the graphics card"), All.MedianGame == 2. && All.MedianRender == 3. && All.MedianGpu == 4.);
	TestTrue(TEXT("The worst frames, longest first"), All.WorstFrames.Num() == 10 && All.WorstFrames[0] == 700 && All.WorstFrames[1] == 250 && All.WorstFrames[2] == 251 && All.WorstFrames[3] == 999 && All.WorstFrames[4] == 100);
	const FNumbers First = Measure(Frames, [](const FFrameTimes& Frame) { return Frame.Leg == 0; });
	TestTrue(TEXT("One leg alone"), First.Frames == 597 && First.Over20 == 2 && First.Over50 == 0 && First.LoadingFrames == 3);
	const FNumbers None = Measure(Frames, [](const FFrameTimes&) { return false; });
	TestTrue(TEXT("Nothing measured is all zero"), None.Frames == 0 && None.Median == 0. && None.P999 == 0. && None.WorstFrames.IsEmpty());
	TArray<float> Four = {4.f, 1.f, 3.f, 2.f};
	TestTrue(TEXT("Ranks"), AtRank(Four, .5) == 2. && AtRank(Four, .75) == 3. && AtRank(Four, .76) == 4. && AtRank(Four, 1.) == 4. && AtRank(Four, 0.) == 1.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalStressRouteMarksTest, "ACE.Personal.StressRoute.Marks", PersonalStressRouteTests::Flags)
bool FPersonalStressRouteMarksTest::RunTest(const FString&)
{
	using namespace PersonalStressRoute;
	const TArray<FMark> Marks = {{0, TEXT("start")}, {100, TEXT("crossing 1")}, {300, TEXT("crossing 2")}};
	auto Is = [&](int32 Frame, const TCHAR* Id) { const FMark* Found = NearestMark(Marks, Frame); return Found && Found->Id == Id; };
	TestTrue(TEXT("The nearest mark, before or after"), Is(0, TEXT("start")) && Is(49, TEXT("start")) && Is(51, TEXT("crossing 1")) && Is(199, TEXT("crossing 1")) && Is(201, TEXT("crossing 2")) && Is(9000, TEXT("crossing 2")));
	TestNull(TEXT("No marks, none"), NearestMark({}, 5));
	TestEqual(TEXT("The landblock of a place"), BlockOf(FVector2D(192. * 0xCF + 1., 192. * 0x90 + 191.)), FIntPoint(0xCF, 0x90));
	return true;
}
#endif
