// New interface: the pieces only in the world (PersonalUIWorldGate.h).
#include "Personal/UI/PersonalUIWorldGate.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace PersonalUIWorldGate
{
EVisibility LayerVisibility(EACESessionState State, bool bDesktopHidden)
{
	// Empty, a canvas takes no clicks: SelfHitTestInvisible lets them through to the retail interface and the world.
	return State == EACESessionState::InWorld && !bDesktopHidden ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
}

TSharedRef<SConstraintCanvas> MakeLayer(const TCHAR* Tag, TFunction<EACESessionState()> State, TFunction<bool()> DesktopHidden)
{
	return SNew(SConstraintCanvas).Tag(Tag)
		.Visibility(TAttribute<EVisibility>::CreateLambda([State = MoveTemp(State), DesktopHidden = MoveTemp(DesktopHidden)]
		{
			return LayerVisibility(State ? State() : EACESessionState::Disconnected, !DesktopHidden || DesktopHidden());
		}));
}
}
