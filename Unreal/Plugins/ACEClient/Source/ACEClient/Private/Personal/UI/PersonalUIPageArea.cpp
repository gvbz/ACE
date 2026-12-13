#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUISizes.h"

FPersonalUIPageArea FPersonalUIPageArea::ForBody(float InBodyWidthCss, float InBodyHeightCss)
{
	FPersonalUIPageArea Area;
	Area.BodyWidthCss = InBodyWidthCss;
	Area.BodyHeightCss = InBodyHeightCss;
	return Area;
}

FPersonalUIPageArea FPersonalUIPageArea::ForBodyPx(FIntPoint BodyPx, int32 Step)
{
	const float K = 100.f / float(FMath::Max(1, Step));
	return ForBody(float(BodyPx.X) * K, float(BodyPx.Y) * K);
}

FIntPoint FPersonalUIPageArea::SectionBodyPx(int32 Section, int32 Step)
{
	return FIntPoint(PersonalUISizes::CssPx(PersonalUIMenu::InsideWidthCss, Step),
		PersonalUISizes::CssPx(PersonalUIMenu::InsideHeightCss, Step) - PersonalUIMenu::RowsPx(Section, Step));
}

FPersonalUIPageArea FPersonalUIPageArea::ForSection(int32 Section, int32 Step)
{
	// The width is the inside's own css width (the pages lay out across in css px); the height is what is left in pixels under the
	// rows, so the bottom line lands 16 css px (rounded) above the body's bottom pixel at every step.
	const float K = 100.f / float(FMath::Max(1, Step));
	return ForBody(PersonalUIMenu::InsideWidthCss, float(SectionBodyPx(Section, Step).Y) * K);
}
