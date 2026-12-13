// Stage E5: the Settings pages' access to retail's options panel, through the binder's friend line (FPersonalNewInterface).
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "ACECharacterOptions.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEVideoSettingsWidget.h"
#include "Components/TextBlock.h"

namespace
{
	TFunction<bool(UACEUIGameplayBinder*, const FString&)>& RetailOptionStub()
	{
		static TFunction<bool(UACEUIGameplayBinder*, const FString&)> Stub;
		return Stub;
	}
}

bool FPersonalNewInterface::ClickRetailOption(UACEUIGameplayBinder* Binder, const FString& Name)
{
	if (!Binder)
	{
		return false;
	}
	// Settings fixes (2026-11-28): retail's handler takes its Game Play buttons only while its options panel is the open page
	// (ActivePanelPage, ACEUIGameplayBinder_Options.cpp). With the new interface that panel is taken over and never open, so a
	// click on the Settings page's buttons did nothing. The handler now runs as if the panel were open; the open page is put back
	// after (the action may close panels itself, as Leave World does).
	TGuardValue<FString> OpenPanel(Binder->ActivePanelPage, TEXT("OptionsPanel_Field"));
	// Tests: a stub takes the names whose action cannot run in a test (it returns true when it took the name).
	if (RetailOptionStub() && RetailOptionStub()(Binder, Name))
	{
		return true;
	}
	return Binder->HandleOptionsNamedClick(Name);
}

void FPersonalNewInterface::SetRetailOptionStubForTests(TFunction<bool(UACEUIGameplayBinder* Binder, const FString& Name)> Stub)
{
	RetailOptionStub() = MoveTemp(Stub);
}

bool FPersonalNewInterface::IsRetailOptionsPageOpenForTests(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->ActivePanelPage == TEXT("OptionsPanel_Field");
}

FString FPersonalNewInterface::RetailNoticeForTests(const UACEUIGameplayBinder* Binder)
{
	// Stage F: with the new interface on, retail's notices are drawn by the own notices (the marked line in ShowTransientInfo).
	if (bActive)
	{
		return PersonalUIHud::TopNotice();
	}
	return Binder && Binder->TransientInfoText ? Binder->TransientInfoText->GetText().ToString() : FString();
}

void FPersonalNewInterface::SyncRetailCharacterOption(UACEUIGameplayBinder* Binder, int32 Option, bool bOn)
{
	const FACECharacterOptionDesc* Desc = ACECharacterOptions::Find(Option);
	if (!Binder || !Desc)
	{
		return;
	}
	// Retail's Character tab draws its draft and its Apply writes every bit from it: both follow the own write.
	auto Set = [Desc, bOn](uint32& Word) { Word = bOn ? (Word | Desc->Flag) : (Word & ~Desc->Flag); };
	Set(Desc->bInOptions2 ? Binder->OptionsDraft2 : Binder->OptionsDraft1);
	Set(Desc->bInOptions2 ? Binder->OptionsSnapshot2 : Binder->OptionsSnapshot1);
	Binder->RefreshOptionsOverlays();
}

uint64 FPersonalNewInterface::RetailChatFilter(const UACEUIGameplayBinder* Binder, int32 Window)
{
	if (!Binder)
	{
		return 0;
	}
	if (Window == 0)
	{
		return Binder->MainChatTypeFilter;
	}
	return Binder->FloatyChatFilters.IsValidIndex(Window - 1) ? Binder->FloatyChatFilters[Window - 1] : 0;
}

void FPersonalNewInterface::SetRetailChatFilters(UACEUIGameplayBinder* Binder, const TArray<uint64>& Masks)
{
	if (!Binder || Masks.Num() < 1)
	{
		return;
	}
	Binder->MainChatTypeFilter = Masks[0];
	for (int32 W = 1; W < Masks.Num() && Binder->FloatyChatFilters.IsValidIndex(W - 1); ++W)
	{
		Binder->FloatyChatFilters[W - 1] = Masks[W];
	}
	// Retail's Reset on its Chat tab goes back to these, not to what was there before.
	Binder->MainChatFilterSnapshot = Binder->MainChatTypeFilter;
	Binder->FloatyChatFilterSnapshot = Binder->FloatyChatFilters;
	Binder->SaveFloatyChatSettings();
	Binder->RefreshOptionsOverlays();
}

FVector2D FPersonalNewInterface::RetailChatOpacity(const UACEUIGameplayBinder* Binder)
{
	return Binder ? FVector2D(Binder->ChatInactiveOpacity, Binder->ChatActiveOpacity) : FVector2D(.5f, 1.f);
}

void FPersonalNewInterface::SetRetailChatOpacity(UACEUIGameplayBinder* Binder, float Inactive, float Active)
{
	if (!Binder)
	{
		return;
	}
	// Retail's own setters: each saves and draws the chat windows again; the two stay linked.
	Binder->ChangeActiveChatOpacity(Active);
	Binder->ChangeInactiveChatOpacity(Inactive);
	Binder->ChatOpacitySnapshot = FVector2D(Binder->ChatInactiveOpacity, Binder->ChatActiveOpacity);
	Binder->RefreshOptionsOverlays();
}

void FPersonalNewInterface::ResetRetailConfig(UACEUIGameplayBinder* Binder)
{
	if (!Binder)
	{
		return;
	}
	if (UACEVideoSettingsWidget* Video = Cast<UACEVideoSettingsWidget>(Binder->VideoSettings))
	{
		Video->ResetVideo();
	}
	Binder->RefreshOptionsOverlays();
}

int32 FPersonalNewInterface::RetailOptionsRowCount(UACEUIGameplayBinder* Binder, const FString& Tab)
{
	if (!Binder)
	{
		return 0;
	}
	TGuardValue<FString> Shown(Binder->ActiveOptionsTab, Tab);
	return Binder->GetOptionsRowCount();
}

void FPersonalNewInterface::RetailCharacterDraftForTests(const UACEUIGameplayBinder* Binder, uint32& OutDraft1, uint32& OutDraft2, uint32& OutSnap1, uint32& OutSnap2)
{
	OutDraft1 = Binder ? Binder->OptionsDraft1 : 0;
	OutDraft2 = Binder ? Binder->OptionsDraft2 : 0;
	OutSnap1 = Binder ? Binder->OptionsSnapshot1 : 0;
	OutSnap2 = Binder ? Binder->OptionsSnapshot2 : 0;
}

TArray<uint64> FPersonalNewInterface::RetailChatSnapshotForTests(const UACEUIGameplayBinder* Binder)
{
	TArray<uint64> Out;
	if (Binder)
	{
		Out.Add(Binder->MainChatFilterSnapshot);
		Out.Append(Binder->FloatyChatFilterSnapshot);
	}
	return Out;
}
