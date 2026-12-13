#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Types/ISlateMetaData.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Views/STableViewBase.h"

namespace PersonalUIWheel
{
namespace
{
	class FUsesWheelMetaData final : public ISlateMetaData
	{
	public:
		SLATE_METADATA_TYPE(FUsesWheelMetaData, ISlateMetaData)
	};

	const FName MapSurfaceTag(TEXT("Waypoint.MapSurface"));

	bool IsWheelPiece(const SWidget& Widget)
	{
		if (UsesWheel(Widget) || Widget.GetTag() == MapSurfaceTag)
		{
			return true;
		}
		static const FName ScrollBoxType(TEXT("SScrollBox")), ScrollBarType(TEXT("SScrollBar"));
		static const FName WaypointMapType(TEXT("SWaypointMap")), WaypointWheelType(TEXT("SWaypointWheelArea"));
		const FName Type = Widget.GetType();
		if (Type == WaypointMapType || Type == WaypointWheelType)
		{
			return true;
		}
		// A list or window with a scroll bar: only while there is something to scroll.
		if (Type == ScrollBoxType)
		{
			return static_cast<const SScrollBox&>(Widget).GetScrollOffsetOfEnd() > 0.f;
		}
		if (Type == ScrollBarType)
		{
			return static_cast<const SScrollBar&>(Widget).IsNeeded();
		}
		const FString TypeName = Widget.GetTypeAsString();
		if (TypeName.StartsWith(TEXT("SListView")) || TypeName.StartsWith(TEXT("STileView")) || TypeName.StartsWith(TEXT("STreeView")))
		{
			return static_cast<const STableViewBase&>(Widget).IsScrollbarNeeded();
		}
		return false;
	}
}

void MarkUsesWheel(const TSharedRef<SWidget>& Widget)
{
	if (!UsesWheel(*Widget))
	{
		Widget->AddMetadata(MakeShared<FUsesWheelMetaData>());
	}
}

void SetUsesWheel(const TSharedRef<SWidget>& Widget, bool bUses)
{
	if (bUses)
	{
		MarkUsesWheel(Widget);
	}
	else if (const TSharedPtr<FUsesWheelMetaData> Mark = Widget->GetMetaData<FUsesWheelMetaData>())
	{
		Widget->RemoveMetaData(Mark.ToSharedRef());
	}
}

bool UsesWheel(const SWidget& Widget)
{
	return Widget.GetMetaData<FUsesWheelMetaData>().IsValid();
}

bool IsOverWheelPiece(const FWidgetPath& Path)
{
	for (int32 I = Path.Widgets.Num() - 1; I >= 0; --I)
	{
		if (IsWheelPiece(*Path.Widgets[I].Widget))
		{
			return true;
		}
	}
	return false;
}

bool IsOverWheelPieceAt(FVector2D Absolute)
{
	if (!FSlateApplication::IsInitialized())
	{
		return false;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	// A map pan still owns the gesture after the cursor leaves the map.
	if (const TSharedPtr<FSlateUser> User = Slate.GetCursorUser())
	{
		if (const TSharedPtr<SWidget> Captor = User->GetCursorCaptor(); Captor && Captor->GetTag() == MapSurfaceTag)
		{
			return true;
		}
	}
	return IsOverWheelPiece(Slate.LocateWindowUnderMouse(Absolute, Slate.GetInteractiveTopLevelWindows(), false));
}

bool OverUIForZoom(bool bOverUI)
{
	if (!FPersonalNewInterface::IsActive() || !FSlateApplication::IsInitialized())
	{
		return bOverUI;
	}
	return IsOverWheelPieceAt(FSlateApplication::Get().GetCursorPos());
}
}
