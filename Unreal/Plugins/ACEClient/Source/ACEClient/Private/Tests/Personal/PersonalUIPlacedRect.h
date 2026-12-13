#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackPage.h"

namespace PersonalUIPlacedRect
{
	/** Where a pixel canvas places one of its children, in the canvas's pixels (no paint needed). Empty when the widget is not on one. */
	inline FIntRect Of(const TSharedPtr<SWidget>& Widget)
	{
		static const FName CanvasType(TEXT("SPersonalUIPxCanvas"));
		const TSharedPtr<SWidget> Parent = Widget ? Widget->GetParentWidget() : nullptr;
		if (!Parent || Parent->GetType() != CanvasType)
		{
			return FIntRect();
		}
		const TSharedPtr<SPersonalUIPxCanvas> Canvas = StaticCastSharedPtr<SPersonalUIPxCanvas>(Parent);
		FChildren* Children = Canvas->GetChildren();
		for (int32 I = 0; I < Children->Num(); ++I)
		{
			if (Children->GetChildAt(I) == Widget)
			{
				return Canvas->RectAtWidth(I, Canvas->GetSizePx().X);
			}
		}
		return FIntRect();
	}
}
