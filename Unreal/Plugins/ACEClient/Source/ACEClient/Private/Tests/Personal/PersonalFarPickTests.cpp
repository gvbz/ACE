#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalFarPick.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUINearby.h"
#include "UI/ACEUIGameplayBinder.h"

// A target picked on the Compass or in Find Target is not looked at by his range rule (TickSelectionRange) until the selection changes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarPickTest, "ACE.Personal.FarPick",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalFarPickTest::RunTest(const FString& Parameters)
{
	constexpr int32 Far = 0x50000001;
	constexpr int32 Other = 0x50000002;
	ON_SCOPE_EXIT { PersonalFarPick::Pick(0); };
	UACEUIGameplayBinder* Binder = NewObject<UACEUIGameplayBinder>();
	auto Looked = [Binder](int32 Selected) { return FPersonalNewInterface::IsRangeRuleLookingForTests(Binder, Selected); };

	PersonalFarPick::Pick(0);
	TestTrue(TEXT("a selection made in the world follows his rule"), Looked(Far));
	PersonalFarPick::Pick(Far);
	TestFalse(TEXT("a picked target is kept"), Looked(Far));
	TestFalse(TEXT("and stays kept"), Looked(Far));
	TestTrue(TEXT("another selection follows his rule"), Looked(Other));
	TestTrue(TEXT("the first target selected again in the world follows his rule"), Looked(Far));
	PersonalFarPick::Pick(Far);
	Looked(0);
	TestTrue(TEXT("a cleared selection (by the player, or the object gone) ends the pick"), Looked(Far));

	// The Nearby page: a click on a row picks its object. Its position is not set, so no destination is.
	PersonalUINearby::FObject Row;
	Row.Guid = Far;
	Row.Name = TEXT("Far Creature");
	PersonalUIFindTarget::SetOutputForTests([](const FString&) {});
	PersonalUINearby::SetObjectsForTests(TArray<PersonalUINearby::FObject>{Row});
	ON_SCOPE_EXIT
	{
		PersonalUINearby::SetObjectsForTests({});
		PersonalUINearby::ResetForTests();
		PersonalUIFindTarget::SetOutputForTests(nullptr);
	};
	PersonalUINearby::Build(TEXT("far pick test"));
	PersonalUINearby::SelectAndSetDestination(Far, TEXT("Nearby row"));
	TestFalse(TEXT("a target picked on the Nearby page is kept"), Looked(Far));
	TestTrue(TEXT("until another selection"), Looked(Other));
	return true;
}
#endif
