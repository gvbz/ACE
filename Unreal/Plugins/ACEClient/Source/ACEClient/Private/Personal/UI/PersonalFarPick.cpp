#include "Personal/UI/PersonalFarPick.h"

namespace PersonalFarPick
{
namespace
{
	int32 PickedGuid = 0;
}

void Pick(int32 Guid)
{
	PickedGuid = Guid;
}

bool Keeps(int32 SelectedGuid)
{
	if (PickedGuid != SelectedGuid)
	{
		PickedGuid = 0;
	}
	return PickedGuid != 0;
}
}
