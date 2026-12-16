#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "ACEWorldEntityActor.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Protocol/ACEBinaryWriter.h"
#include "Rendering/DrawElements.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace PersonalHealthBarsData
{
	struct FState
	{
		TOptional<bool> TestNewInterface;
		TSharedPtr<SPersonalHealthBars> Widget;
		TWeakPtr<SConstraintCanvas> Layer;
		TWeakPtr<FACESession> Session;
		/** The bit last asked for through this code (the session's own answer to the server's capabilities asks too). */
		uint32 Asked = 0;
		bool bLoggedState = false;
		bool bLastInEffect = false;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: health bars: %s"), *Line);
	}

	AACEPlayerController* PlayerController()
	{
		UACEClientSubsystem* C = PersonalCreatureWatch::Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		return GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
	}

	TSharedPtr<FACESession> Session()
	{
		UACEClientSubsystem* C = PersonalCreatureWatch::Client();
		return C ? C->GetSession() : nullptr;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The session's friend: what the subscription needs from it.

uint32 FPersonalNewInterface::VRCapabilitiesOf(const FACESession& Session)
{
	return Session.VRCapabilities;
}

bool FPersonalNewInterface::HasHeadsetFeedback(const FACESession& Session)
{
	return Session.bLocalVRFeedback;
}

void FPersonalNewInterface::ResendVRSubscriptions(FACESession& Session, bool bClearWhenNone)
{
	if (Session.State != EACESessionState::InWorld || Session.bLocalVRFeedback)
	{
		return; // A headset's bits stay as they are.
	}
	const uint32 Before = Session.NextGameActionSequence;
	Session.SendVRSubscriptions();
	if (Session.NextGameActionSequence == Before && bClearWhenNone && Session.VRCapabilities != 0)
	{
		// SendVRSubscriptions sends nothing without a bit; the server keeps the last request's bits until a new one comes.
		FACEBinaryWriter W;
		W.WriteUInt32(1);
		W.WriteUInt32(4);
		W.WriteUInt32(0);
		Session.SendGameAction(0xF7D0, W.GetData(), ACEQueue::WeenieQueue);
	}
}

float FPersonalNewInterface::SelectionCornerPx(const UACEUIGameplayBinder* Binder, float ViewportScale)
{
	const float Retail = Binder && Binder->Canvas ? float(Binder->Canvas->GetLastScale2D().Y) : 1.f;
	return 12.f * Retail * FMath::Max(ViewportScale, .01f);
}

bool FPersonalNewInterface::OpenRetailConfigPage(UACEUIGameplayBinder* Binder, bool bScrollToEnd)
{
	if (!Binder)
	{
		return false;
	}
	if (!bScrollToEnd)
	{
		Binder->ShowPanelPage(TEXT("OptionsPanel_Field"));
		Binder->SyncOptionsPanelTab(TEXT("ConfigPage"));
	}
	UScrollBox* Scroll = Binder->VideoSettings && Binder->VideoSettings->WidgetTree ? Cast<UScrollBox>(Binder->VideoSettings->WidgetTree->RootWidget) : nullptr;
	if (Scroll && bScrollToEnd)
	{
		Scroll->ScrollToEnd();
	}
	return Scroll != nullptr;
}

void FPersonalNewInterface::CloseRetailPanel(UACEUIGameplayBinder* Binder)
{
	if (Binder)
	{
		Binder->HidePanel();
	}
}

uint32 PersonalHealthBarsSubscription(bool bHeadset, uint32 ServerCapabilities)
{
	// Scrolling Combat Text asks for its bit (1, the health change message) through the same hook.
	return PersonalHealthBars::SubscriptionBits(bHeadset, ServerCapabilities, PersonalHealthBars::IsInEffect())
		| PersonalCombatText::SubscriptionBits(bHeadset, ServerCapabilities, PersonalCombatText::IsInEffect());
}

namespace PersonalHealthBars
{
bool IsOn()
{
	// On: gvbz's default (2026-12-16).
	bool bOn = PersonalUIDefaultLayout::IsEnabled();
	if (GConfig)
	{
		GConfig->GetBool(SettingsSection, SettingsKey, bOn, GGameUserSettingsIni);
	}
	return bOn;
}

void SetOn(bool bOn)
{
	using namespace PersonalHealthBarsData;
	if (!GConfig)
	{
		return;
	}
	GConfig->SetBool(SettingsSection, SettingsKey, bOn, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	PersonalUIInterfaceLook::BumpOptionsRevision();
	Log(FString::Printf(TEXT("option %s (saved)"), bOn ? TEXT("on") : TEXT("off")));
}

bool IsRowAvailable()
{
	using namespace PersonalHealthBarsData;
	return State().TestNewInterface.IsSet() ? State().TestNewInterface.GetValue() : UPersonalNewInterfaceSubsystem::IsWanted();
}

bool IsInEffect()
{
	using namespace PersonalHealthBarsData;
	const bool bNewInterface = State().TestNewInterface.IsSet() ? State().TestNewInterface.GetValue() : FPersonalNewInterface::IsActive();
	return bNewInterface && IsOn();
}

void SetNewInterfaceForTests(TOptional<bool> bOn)
{
	using namespace PersonalHealthBarsData;
	State().TestNewInterface = bOn;
}

uint32 SubscriptionBits(bool bHeadset, uint32 ServerCapabilities, bool bInEffect)
{
	// With a headset the VR code asks for its own bits (bit 8 among them); nothing is added or taken away here.
	return !bHeadset && bInEffect && (ServerCapabilities & ServerFlag) != 0 ? SubscriptionBit : 0u;
}

bool AllCurrent(uint32 ServerCapabilities)
{
	return (ServerCapabilities & ServerFlag) != 0;
}

FString WhyHidden(const FCandidate& C, double Now, bool bAllCurrent)
{
	if (C.bDead || (C.bHealthKnown && C.Health <= 0.f))
	{
		return TEXT("dead");
	}
	if (!C.bDrawn)
	{
		return TEXT("not drawn");
	}
	if (C.DistanceM > MaxDistanceM)
	{
		return TEXT("beyond 50 m");
	}
	if (Now >= FMath::Max(C.LastAttack, C.LastHealthChange) + ShowSeconds)
	{
		return TEXT("15 s since the last attack or health change");
	}
	if (!bAllCurrent && !C.bSelected)
	{
		return TEXT("not selected (server without the extension)");
	}
	return FString();
}

TArray<FChosen> Choose(TArrayView<const FCandidate> Candidates, double Now, bool bAllCurrent)
{
	TArray<FChosen> Out;
	for (const FCandidate& C : Candidates)
	{
		if (WhyHidden(C, Now, bAllCurrent).IsEmpty())
		{
			Out.Add({C.Guid, C.bHealthKnown ? FMath::Clamp(C.Health, 0.f, 1.f) : 1.f, C.DistanceM});
		}
	}
	Out.StableSort([](const FChosen& A, const FChosen& B) { return A.DistanceM < B.DistanceM; });
	if (Out.Num() > MaxBars)
	{
		Out.SetNum(MaxBars);
	}
	return Out;
}

FIntPoint ImageSizePx(int32 Step)
{
	// The size the picture has at the step (its own box and its pad), also between the made steps.
	const FIntPoint Size = FPersonalUIStyle::Get().ManifestSizeAt(TEXT("worldbar_health_empty"), Step);
	return Size.X > 0 ? Size : FIntPoint(PersonalUISizes::CssPx(66.f, Step), PersonalUISizes::CssPx(10.f, Step));
}

FIntPoint ImageTopLeftPx(FVector2D AnchorPx, int32 Step, int32 BracketPx)
{
	const FIntPoint Size = ImageSizePx(Step);
	const int32 Pad = FMath::Max(1, FMath::RoundToInt(Step / 100.f));
	// The bar (inside its 1 css px black edge) ends a gap above the top of the selection brackets.
	const int32 BarBottom = FMath::RoundToInt(AnchorPx.Y - float(BracketPx) - GapCss * Step / 100.f);
	return FIntPoint(FMath::RoundToInt(AnchorPx.X - Size.X * .5f), BarBottom + Pad - Size.Y);
}

int32 FillClipPx(float Share, int32 Step, int32 ImageWidth)
{
	if (!(Share > 0.f))
	{
		return 0;
	}
	if (Share >= 1.f)
	{
		return ImageWidth;
	}
	// The fill's room: 62 css px, 2 css px in from the image's edge. Clipped on a whole pixel; any share above 0 keeps one.
	const float S = Step / 100.f;
	const float Left = 2.f * S;
	const int32 Clip = FMath::Max(FMath::RoundToInt(Left + Share * 62.f * S), FMath::CeilToInt(Left) + 1);
	return FMath::Min(Clip, ImageWidth);
}

TSharedRef<SPersonalHealthBars> Widget()
{
	using namespace PersonalHealthBarsData;
	if (!State().Widget)
	{
		SAssignNew(State().Widget, SPersonalHealthBars);
	}
	return State().Widget.ToSharedRef();
}

void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer)
{
	using namespace PersonalHealthBarsData;
	PersonalHealthBarsData::FState& S = State();
	if (const TSharedPtr<SConstraintCanvas> Old = S.Layer.Pin(); Old && S.Widget && Old != Layer)
	{
		Old->RemoveSlot(S.Widget.ToSharedRef());
	}
	if (!Layer)
	{
		S.Layer.Reset();
		return;
	}
	if (S.Layer.Pin() == Layer)
	{
		return;
	}
	// Under the target bar (-1) and the windows (the desk is at 0), over the world.
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(-2)[Widget()];
	S.Layer = Layer;
}

void Tick()
{
	using namespace PersonalHealthBarsData;
	PersonalHealthBarsData::FState& S = State();
	PersonalCreatureWatch::Tick();
	const TSharedPtr<FACESession> Live = Session();
	if (Live != S.Session.Pin())
	{
		S.Session = Live;
		S.Asked = 0;
	}
	const bool bInEffect = IsInEffect();
	if (bInEffect != S.bLastInEffect || !S.bLoggedState)
	{
		S.bLastInEffect = bInEffect;
		S.bLoggedState = true;
		Log(FString::Printf(TEXT("%s (option %s, new interface %s)"), bInEffect ? TEXT("in effect") : TEXT("not in effect"),
			IsOn() ? TEXT("on") : TEXT("off"), FPersonalNewInterface::IsActive() ? TEXT("on") : TEXT("off")));
	}
	if (!Live || Live->GetState() != EACESessionState::InWorld)
	{
		S.Asked = 0;
		return;
	}
	if (FPersonalNewInterface::HasHeadsetFeedback(*Live))
	{
		return;
	}
	const uint32 Caps = FPersonalNewInterface::VRCapabilitiesOf(*Live);
	const uint32 Want = SubscriptionBits(false, Caps, bInEffect);
	if (Want != S.Asked)
	{
		// Asked for when it comes into effect (and at world entry with it on), dropped when it leaves it.
		const bool bDrop = S.Asked != 0 && Want == 0;
		FPersonalNewInterface::ResendVRSubscriptions(*Live, bDrop);
		Log(FString::Printf(TEXT("subscription %s (server flags %u)"), Want ? TEXT("asked for (bit 8)") : TEXT("dropped"), Caps));
		S.Asked = Want;
	}
}

void Reset()
{
	using namespace PersonalHealthBarsData;
	PersonalHealthBarsData::FState& S = State();
	S.Session.Reset();
	S.Asked = 0;
	S.bLoggedState = false;
	if (S.Widget)
	{
		S.Widget->SetBarsForTests(TOptional<TArray<SPersonalHealthBars::FShown>>());
	}
}

FString Describe()
{
	using namespace PersonalHealthBarsData;
	PersonalHealthBarsData::FState& S = State();
	const TSharedPtr<FACESession> Live = Session();
	const uint32 Caps = Live ? FPersonalNewInterface::VRCapabilitiesOf(*Live) : 0u;
	FString Text = FString::Printf(TEXT("option %s, row %s, %s; server flags %u (%s), subscription bit %u%s"),
		IsOn() ? TEXT("on") : TEXT("off"), IsRowAvailable() ? TEXT("available") : TEXT("not available"),
		IsInEffect() ? TEXT("in effect") : TEXT("not in effect"), Caps, AllCurrent(Caps) ? TEXT("every marked monster current") : TEXT("selected monster only"),
		S.Asked, Live && FPersonalNewInterface::HasHeadsetFeedback(*Live) ? TEXT(", headset") : TEXT(""));
	if (S.Widget)
	{
		const TArray<SPersonalHealthBars::FShown>& Shown = S.Widget->GetShown();
		Text += FString::Printf(TEXT("; %d bars (%.1f us a frame)"), Shown.Num(), S.Widget->GetAverageMicroseconds());
		for (const SPersonalHealthBars::FShown& Bar : Shown)
		{
			Text += FString::Printf(TEXT("; 0x%08X %.0f%% at %d,%d (anchor %.1f,%.1f) %.1f m"), uint32(Bar.Guid), Bar.Share * 100.f,
				Bar.TopLeft.X, Bar.TopLeft.Y, Bar.Anchor.X, Bar.Anchor.Y, Bar.DistanceM);
		}
	}
	if (S.Widget)
	{
		// Every marked monster as the last frame saw it: why it has no bar.
		for (const FCandidate& C : S.Widget->GetCandidates())
		{
			const FString Why = WhyHidden(C, S.Widget->GetCandidatesTime(), S.Widget->GetCandidatesAllCurrent());
			Text += FString::Printf(TEXT("; candidate 0x%08X %.1f m%s: %s"), uint32(C.Guid), C.DistanceM, C.bSelected ? TEXT(" selected") : TEXT(""),
				Why.IsEmpty() ? TEXT("bar") : *Why);
		}
	}
	return Text + TEXT("; ") + PersonalCreatureWatch::Describe();
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The widget

void SPersonalHealthBars::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(true);
}

void SPersonalHealthBars::SetBarsForTests(TOptional<TArray<FShown>> Bars)
{
	TestBars = MoveTemp(Bars);
	Shown = TestBars.IsSet() ? TestBars.GetValue() : TArray<FShown>();
}

void SPersonalHealthBars::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	const double Start = FPlatformTime::Seconds();
	if (TestBars.IsSet())
	{
		Shown = TestBars.GetValue();
	}
	else
	{
		Collect();
	}
	SpentSeconds += FPlatformTime::Seconds() - Start;
	++WindowFrames;
	if (InCurrentTime - WindowStart >= 1.0)
	{
		AverageMicroseconds = WindowFrames ? SpentSeconds * 1e6 / WindowFrames : 0.0;
		SpentSeconds = 0.0;
		WindowFrames = 0;
		WindowStart = InCurrentTime;
	}
}

void SPersonalHealthBars::Collect()
{
	using namespace PersonalHealthBarsData;
	Shown.Reset();
	LastCandidates.Reset();
	AACEPlayerController* PC = PlayerController();
	UACEClientSubsystem* C = PersonalCreatureWatch::Client();
	const TSharedPtr<FACESession> Live = Session();
	if (PersonalHealthBars::IsInEffect() && PC && C && Live && Live->GetState() == EACESessionState::InWorld
		&& !PC->IsWorldTransitionActive() && PersonalCreatureWatch::Marks().Num())
	{
		using namespace PersonalHealthBarsData;
		UWorld* World = PC->GetWorld();
		const int32 Selected = C->GetSelectedObject().bValid ? C->GetSelectedObject().Guid : 0;
		const bool bAllCurrent = PersonalHealthBars::AllCurrent(FPersonalNewInterface::VRCapabilitiesOf(*Live));
		FVector ViewLoc;
		FRotator ViewRot;
		PC->GetPlayerViewPoint(ViewLoc, ViewRot);
		const AACEWorldEntityActor* Player = PersonalCreatureWatch::FindActor(World, C->GetPlayerGuid());
		const FVector From = Player ? Player->GetActorLocation() : ViewLoc;
		const float Metre = FMath::Max(PC->WorldScale, 1.f);
		TArray<PersonalHealthBars::FCandidate> Candidates;
		for (const TPair<int32, PersonalCreatureWatch::FMark>& Pair : PersonalCreatureWatch::Marks())
		{
			const PersonalCreatureWatch::FMark& M = Pair.Value;
			const AACEWorldEntityActor* Actor = PersonalCreatureWatch::FindActor(World, M.Guid);
			FACEWorldObject Object;
			const bool bKnown = PersonalCreatureWatch::FindObject(M.Guid, Object);
			PersonalHealthBars::FCandidate& Cand = Candidates.AddDefaulted_GetRef();
			Cand.Guid = M.Guid;
			Cand.bHealthKnown = M.bHealthKnown;
			Cand.Health = M.Health;
			Cand.LastAttack = M.LastAttack;
			Cand.LastHealthChange = M.LastHealthChange;
			Cand.DistanceM = Actor ? float(FVector::Dist(Actor->GetActorLocation(), From)) / Metre : TNumericLimits<float>::Max();
			Cand.bDrawn = Actor && !Actor->IsHidden() && Actor->IsCellVisible();
			Cand.bDead = !bKnown || Object.bDying || Object.IsCorpse() || (Actor && Actor->IsCorpse());
			Cand.bSelected = M.Guid == Selected;
		}
		LastCandidates = Candidates;
		LastCandidatesTime = PersonalCreatureWatch::Now();
		bLastAllCurrent = bAllCurrent;
		const int32 Step = PersonalHealthBars::DrawStep;
		const float Bracket = FPersonalNewInterface::SelectionCornerPx(PC->GetActionDeckBinder(), UWidgetLayoutLibrary::GetViewportScale(PC));
		for (const PersonalHealthBars::FChosen& Each : PersonalHealthBars::Choose(Candidates, PersonalCreatureWatch::Now(), bAllCurrent))
		{
			FVector2D Anchor;
			if (!PersonalCreatureWatch::ScreenTopPx(PC, Each.Guid, Anchor))
			{
				continue;
			}
			FShown& Bar = Shown.AddDefaulted_GetRef();
			Bar.Guid = Each.Guid;
			Bar.Share = Each.Share;
			Bar.Anchor = Anchor;
			Bar.DistanceM = Each.DistanceM;
			Bar.TopLeft = PersonalHealthBars::ImageTopLeftPx(Anchor, Step, FMath::RoundToInt(Bracket));
		}
	}
	// One line when the set of bars changes (not for every share).
	TSet<int32> Guids;
	for (const FShown& Bar : Shown)
	{
		Guids.Add(Bar.Guid);
	}
	if (Guids.Num() != LastGuids.Num() || Guids.Difference(LastGuids).Num())
	{
		FString Line = FString::Printf(TEXT("%d shown"), Shown.Num());
		for (const FShown& Bar : Shown)
		{
			Line += FString::Printf(TEXT("; 0x%08X %.0f%% %.1f m"), uint32(Bar.Guid), Bar.Share * 100.f, Bar.DistanceM);
		}
		Log(Line);
		LastGuids = MoveTemp(Guids);
	}
}

int32 SPersonalHealthBars::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Shown.IsEmpty())
	{
		return LayerId;
	}
	const double Start = FPlatformTime::Seconds();
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	Style.SyncStep();
	// Not scaled with the interface: the 100% set's pictures at every Interface Scale.
	const int32 Step = PersonalHealthBars::DrawStep;
	const FIntPoint Size = PersonalHealthBars::ImageSizePx(Step);
	const FSlateBrush* Empty = Style.GetBrushAt(TEXT("worldbar_health_empty"), Step);
	const FSlateBrush* Full = Style.GetBrushAt(TEXT("worldbar_health_full"), Step);
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	auto Absolute = [&AllottedGeometry, Scale](int32 X, int32 Y)
	{
		return FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(X, Y) / Scale));
	};
	for (const FShown& Bar : Shown)
	{
		// The empty bar, then the full one over it clipped from the right at the share; never stretched.
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(Bar.TopLeft.X), float(Bar.TopLeft.Y), float(Size.X), float(Size.Y)), Empty);
		const int32 Clip = PersonalHealthBars::FillClipPx(Bar.Share, Step, Size.X);
		if (Clip > 0)
		{
			OutDrawElements.PushClip(FSlateClippingZone(FSlateRect(Absolute(Bar.TopLeft.X, Bar.TopLeft.Y), Absolute(Bar.TopLeft.X + Clip, Bar.TopLeft.Y + Size.Y))));
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, PersonalUIPaint::Px(AllottedGeometry, float(Bar.TopLeft.X), float(Bar.TopLeft.Y), float(Size.X), float(Size.Y)), Full);
			OutDrawElements.PopClip();
		}
	}
	SpentSeconds += FPlatformTime::Seconds() - Start;
	return LayerId + 1;
}

namespace PersonalHealthBarsConsole
{
	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.HealthBars"),
		TEXT("New interface: Health Bars Above Mobs. log; on|off (the option, saved); select <hex id>|nearest [n] (the n-th nearest attackable monster, 1 the nearest); ")
		TEXT("melee [power] | missile [accuracy] (an attack at the selected object, as the combat bar sends it); cast <spell id> (the spell at the selected object, as a spell bar); ")
		TEXT("mark <hex id> (as a melee attack sent at it, without sending); marknearest <n> (the n nearest monsters so); clear (every mark ends); config [end|close] (test runs: the retail Config page; end: scrolled to its end; close: the side panel closed); ")
		TEXT("mode <peace|melee|missile|magic> (test runs: the combat mode); gear (test runs: the combat mode and what is wielded)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			using namespace PersonalHealthBarsData;
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("log"));
			auto Hex = [](const FString& Word) { return int32(uint32(FCString::Strtoui64(*Word, nullptr, 16))); };
			UACEClientSubsystem* C = PersonalCreatureWatch::Client();
			const int32 Selected = C && C->GetSelectedObject().bValid ? C->GetSelectedObject().Guid : 0;
			if (Verb == TEXT("on") || Verb == TEXT("off"))
			{
				PersonalHealthBars::SetOn(Verb == TEXT("on"));
			}
			else if (Verb == TEXT("select") && Args.Num() >= 2 && C)
			{
				int32 Guid = 0;
				if (Args[1].Equals(TEXT("nearest"), ESearchCase::IgnoreCase))
				{
					// The n-th nearest attackable monster the client knows.
					const int32 Nth = Args.Num() >= 3 ? FMath::Max(1, FCString::Atoi(*Args[2])) : 1;
					const TSharedPtr<FACESession> Live = Session();
					TArray<TPair<float, int32>> Found;
					if (Live)
					{
						using namespace PersonalHealthBarsData;
						const FVector Me = Live->GetPlayerPosition().ToUnrealLocation(1.f);
						for (const TPair<int32, FACEWorldObject>& Pair : Live->GetWorldObjects())
						{
							if (PersonalCreatureWatch::IsMonster(Pair.Value, Live->GetPlayerGuid()) && Pair.Value.bHasPosition && Pair.Value.ContainerId == 0)
							{
								Found.Emplace(float(FVector::Dist(Pair.Value.Position.ToUnrealLocation(1.f), Me)), Pair.Key);
							}
						}
					}
					Found.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
					Guid = Found.IsValidIndex(Nth - 1) ? Found[Nth - 1].Value : 0;
					Log(FString::Printf(TEXT("(console): nearest %d of %d: 0x%08X at %.1f m"), Nth, Found.Num(), uint32(Guid), Found.IsValidIndex(Nth - 1) ? Found[Nth - 1].Key : 0.f));
				}
				else
				{
					Guid = Hex(Args[1]);
				}
				if (Guid)
				{
					C->SelectObject(Guid);
				}
			}
			else if ((Verb == TEXT("melee") || Verb == TEXT("missile")) && C && Selected)
			{
				const float Power = Args.Num() >= 2 ? FCString::Atof(*Args[1]) : .5f;
				Verb == TEXT("melee") ? C->SendTargetedMeleeAttack(Selected, 2, Power) : C->SendTargetedMissileAttack(Selected, 2, Power);
				Log(FString::Printf(TEXT("(console): %s at 0x%08X"), *Verb, uint32(Selected)));
			}
			else if (Verb == TEXT("cast") && Args.Num() >= 2 && C)
			{
				const bool bSent = C->SendCastSpell(FCString::Atoi(*Args[1]));
				Log(FString::Printf(TEXT("(console): cast %s at 0x%08X: %s"), *Args[1], uint32(Selected), bSent ? TEXT("sent") : TEXT("not sent")));
			}
			else if (Verb == TEXT("marknearest") && Args.Num() >= 2)
			{
				// Test runs: the n nearest attackable monsters marked as if attacked (nothing is sent).
				const TSharedPtr<FACESession> Live = Session();
				TArray<TPair<float, int32>> Found;
				if (Live)
				{
					using namespace PersonalHealthBarsData;
					const FVector Me = Live->GetPlayerPosition().ToUnrealLocation(1.f);
					for (const TPair<int32, FACEWorldObject>& Pair : Live->GetWorldObjects())
					{
						if (PersonalCreatureWatch::IsMonster(Pair.Value, Live->GetPlayerGuid()) && Pair.Value.bHasPosition && Pair.Value.ContainerId == 0)
						{
							Found.Emplace(float(FVector::Dist(Pair.Value.Position.ToUnrealLocation(1.f), Me)), Pair.Key);
						}
					}
				}
				Found.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
				const int32 N = FMath::Min(FCString::Atoi(*Args[1]), Found.Num());
				for (int32 I = 0; I < N; ++I)
				{
					PersonalCreatureWatch::OnAttack(Found[I].Value, PersonalCreatureWatch::EAttack::Melee, 0);
				}
				Log(FString::Printf(TEXT("(console): marknearest: %d of %d marked"), N, Found.Num()));
			}
			else if (Verb == TEXT("mark") && Args.Num() >= 2)
			{
				const bool bMarked = PersonalCreatureWatch::OnAttack(Hex(Args[1]), PersonalCreatureWatch::EAttack::Melee, 0);
				Log(FString::Printf(TEXT("(console): mark %s: %s"), *Args[1], bMarked ? TEXT("marked") : TEXT("not an attackable monster")));
			}
			else if (Verb == TEXT("mode") && Args.Num() >= 2 && C)
			{
				// Test runs: the combat mode, as the combat bar's buttons send it (1 peace, 2 melee, 4 missile, 8 magic).
				const FString Mode = Args[1].ToLower();
				const int32 Value = Mode == TEXT("melee") ? 2 : Mode == TEXT("missile") ? 4 : Mode == TEXT("magic") ? 8 : 1;
				C->SendChangeCombatMode(Value);
				Log(FString::Printf(TEXT("(console): combat mode %d sent"), Value));
			}
			else if (Verb == TEXT("gear") && C)
			{
				// Test runs: what the character wields and its combat mode now.
				FString Line = FString::Printf(TEXT("(console): combat mode %d; wielded:"), C->GetPlayerVitalsView().CombatMode);
				for (const FACEWorldObject& Item : C->GetEquippedItems())
				{
					Line += FString::Printf(TEXT(" '%s'%s"), *Item.Name, (Item.ItemType & ACEItemType::Caster) ? TEXT(" (caster)") : TEXT(""));
				}
				Log(Line);
			}
			else if (Verb == TEXT("config"))
			{
				// Test runs: the retail Config page; "config end" scrolls its settings to the Interface section.
				AACEPlayerController* PC = PlayerController();
				if (Args.Num() >= 2 && Args[1].Equals(TEXT("close"), ESearchCase::IgnoreCase))
				{
					FPersonalNewInterface::CloseRetailPanel(PC ? PC->GetActionDeckBinder() : nullptr);
					Log(TEXT("(console): config close"));
					return;
				}
				const bool bEnd = Args.Num() >= 2 && Args[1].Equals(TEXT("end"), ESearchCase::IgnoreCase);
				const bool bOpen = FPersonalNewInterface::OpenRetailConfigPage(PC ? PC->GetActionDeckBinder() : nullptr, bEnd);
				Log(FString::Printf(TEXT("(console): config%s: %s"), bEnd ? TEXT(" end") : TEXT(""), bOpen ? TEXT("the settings window is there") : TEXT("no settings window yet")));
			}
			else if (Verb == TEXT("clear"))
			{
				PersonalCreatureWatch::Clear(TEXT("console"));
			}
			Log(PersonalHealthBars::Describe());
		}));
}
