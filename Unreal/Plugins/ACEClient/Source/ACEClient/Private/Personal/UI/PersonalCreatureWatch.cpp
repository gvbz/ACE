#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalSwapTrace.h"
#include "ACEClientSubsystem.h"
#include "ACECharacterAppearanceComponent.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "ACEWorldEntityActor.h"
#include "ACEWorldPresenterComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"

namespace PersonalCreatureWatchData
{
	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		TFunction<bool(int32, FACEWorldObject&)> ObjectSource;
		TFunction<bool(int32)> HelpfulSource;
		TFunction<double()> Clock;
		int32 TestPlayerGuid = 0;
		TMap<int32, PersonalCreatureWatch::FMark> Marks;
		/** Automation build 3: the last attack at a monster (LastAttackAt). */
		double LastAttackAt = 0.0;
		/** Scrolling Combat Text: the monster of the last attack (LastAttackGuid). */
		int32 LastAttackGuid = 0;
		/** Shares of monsters not marked yet (the subscription sends every nearby creature's): a mark starts from it. */
		TMap<int32, float> Health;
		TArray<FString> Ends;
		TWeakPtr<FACESession> Session;
		FDelegateHandle HealthHandle;
		FDelegateHandle DeletedHandle;
		int32 SeenPlayer = 0;
		int32 SeenTeleport = -1;
		bool bSeenInWorld = false;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: creature watch: %s"), *Line);
	}

	FString NameOf(int32 Guid)
	{
		FACEWorldObject Object;
		return PersonalCreatureWatch::FindObject(Guid, Object) ? Object.Name : FString(TEXT("?"));
	}

	void Unbind()
	{
		FState& S = State();
		if (const TSharedPtr<FACESession> Old = S.Session.Pin())
		{
			Old->OnObjectHealth.Remove(S.HealthHandle);
			Old->OnObjectDeleted.Remove(S.DeletedHandle);
		}
		S.Session.Reset();
		S.HealthHandle.Reset();
		S.DeletedHandle.Reset();
	}
}

/** The marked line in FACESession::SendGameAction declares and calls this (no include line in Thwargle's file). */
namespace PersonalCreatureWatchSentData
{
	TFunction<void(uint32, const TArray<uint8>&)>& SentSink()
	{
		static TFunction<void(uint32, const TArray<uint8>&)> Sink;
		return Sink;
	}
}

void PersonalCreatureWatchSent(uint32 ActionType, const TArray<uint8>& Payload)
{
	if (PersonalCreatureWatchSentData::SentSink())
	{
		PersonalCreatureWatchSentData::SentSink()(ActionType, Payload);
	}
	PersonalCreatureWatch::OnActionSent(ActionType, Payload);
	// Scrolling Combat Text: the attacks and casts sent (selected mode).
	PersonalCombatText::OnActionSent(ActionType, Payload);
	// Research into the weapon swap: the trace's sent lines (nothing while it is off).
	PersonalSwapTrace::Sent(ActionType, Payload);
}

namespace PersonalCreatureWatch
{
void SetSentSinkForTests(TFunction<void(uint32 ActionType, const TArray<uint8>& Payload)> Sink)
{
	PersonalCreatureWatchSentData::SentSink() = MoveTemp(Sink);
}
}

namespace PersonalCreatureWatch
{
const TCHAR* AttackName(EAttack Attack)
{
	switch (Attack)
	{
	case EAttack::Melee: return TEXT("melee");
	case EAttack::Missile: return TEXT("missile");
	default: return TEXT("spell");
	}
}

bool ParseAttack(uint32 ActionType, const TArray<uint8>& Payload, int32& OutGuid, EAttack& OutAttack, int32& OutSpell)
{
	auto U32 = [&Payload](int32 At)
	{
		return uint32(Payload[At]) | (uint32(Payload[At + 1]) << 8) | (uint32(Payload[At + 2]) << 16) | (uint32(Payload[At + 3]) << 24);
	};
	OutSpell = 0;
	if (ActionType == ACEGameAction::TargetedMeleeAttack || ActionType == ACEGameAction::TargetedMissileAttack)
	{
		if (Payload.Num() < 4)
		{
			return false;
		}
		OutGuid = int32(U32(0));
		OutAttack = ActionType == ACEGameAction::TargetedMeleeAttack ? EAttack::Melee : EAttack::Missile;
		return OutGuid != 0;
	}
	if (ActionType == ACEGameAction::CastTargetedSpell)
	{
		if (Payload.Num() < 8)
		{
			return false;
		}
		OutGuid = int32(U32(0));
		OutSpell = int32(U32(4));
		OutAttack = EAttack::Spell;
		return OutGuid != 0;
	}
	return false;
}

bool IsMonster(const FACEWorldObject& Object, int32 Player)
{
	return Object.Guid != 0 && Object.Guid != Player && (Object.ItemType & ACEItemType::Creature) != 0 && !Object.bIsPlayer
		&& Object.PetOwnerId == 0 && Object.IsAttackable();
}

bool IsHelpfulSpell(int32 SpellId)
{
	using namespace PersonalCreatureWatchData;
	if (State().HelpfulSource)
	{
		return State().HelpfulSource(SpellId);
	}
	UACEClientSubsystem* C = Client();
	UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	uint32 Bitfield = 0, Target = 0;
	// The spell table's SpellFlags: 0x4 Beneficial (as the client's enchantment list reads it).
	return Dat && SpellId > 0 && Dat->TryGetSpellTargeting(uint32(SpellId), Bitfield, Target) && (Bitfield & 4u) != 0;
}

void SetClientSource(TFunction<UACEClientSubsystem*()> Source)
{
	using namespace PersonalCreatureWatchData;
	State().ClientSource = MoveTemp(Source);
	if (!State().ClientSource)
	{
		Reset();
	}
}

UACEClientSubsystem* Client()
{
	using namespace PersonalCreatureWatchData;
	return State().ClientSource ? State().ClientSource() : nullptr;
}

void SetObjectSourceForTests(TFunction<bool(int32, FACEWorldObject&)> Source)
{
	using namespace PersonalCreatureWatchData;
	State().ObjectSource = MoveTemp(Source);
}

void SetHelpfulSpellForTests(TFunction<bool(int32)> Source)
{
	using namespace PersonalCreatureWatchData;
	State().HelpfulSource = MoveTemp(Source);
}

void SetClockForTests(TFunction<double()> Clock)
{
	using namespace PersonalCreatureWatchData;
	State().Clock = MoveTemp(Clock);
}

void SetPlayerGuidForTests(int32 Guid)
{
	using namespace PersonalCreatureWatchData;
	State().TestPlayerGuid = Guid;
}

double Now()
{
	using namespace PersonalCreatureWatchData;
	return State().Clock ? State().Clock() : FPlatformTime::Seconds();
}

int32 PlayerGuid()
{
	using namespace PersonalCreatureWatchData;
	if (State().TestPlayerGuid != 0)
	{
		return State().TestPlayerGuid;
	}
	const UACEClientSubsystem* C = Client();
	return C ? C->GetPlayerGuid() : 0;
}

bool FindObject(int32 Guid, FACEWorldObject& Out)
{
	using namespace PersonalCreatureWatchData;
	if (State().ObjectSource)
	{
		return State().ObjectSource(Guid, Out);
	}
	const UACEClientSubsystem* C = Client();
	return C && Guid != 0 && C->GetWorldObject(Guid, Out);
}

void OnActionSent(uint32 ActionType, const TArray<uint8>& Payload)
{
	int32 Guid = 0, Spell = 0;
	EAttack Attack = EAttack::Melee;
	if (ParseAttack(ActionType, Payload, Guid, Attack, Spell))
	{
		OnAttack(Guid, Attack, Spell);
	}
}

bool OnAttack(int32 Guid, EAttack Attack, int32 SpellId)
{
	using namespace PersonalCreatureWatchData;
	PersonalCreatureWatchData::FState& S = State();
	FACEWorldObject Object;
	if (!FindObject(Guid, Object) || !IsMonster(Object, PlayerGuid()))
	{
		return false;
	}
	if (Attack == EAttack::Spell && IsHelpfulSpell(SpellId))
	{
		return false;
	}
	const double T = Now();
	FMark* Mark = S.Marks.Find(Guid);
	if (!Mark)
	{
		using namespace PersonalCreatureWatchData;
		Mark = &S.Marks.Add(Guid);
		Mark->Guid = Guid;
		Mark->MarkedAt = T;
		if (const float* Known = S.Health.Find(Guid))
		{
			Mark->bHealthKnown = true;
			Mark->Health = *Known;
		}
		Log(FString::Printf(TEXT("marked 0x%08X '%s' (%s%s), health %s"), uint32(Guid), *Object.Name, AttackName(Attack),
			Attack == EAttack::Spell ? *FString::Printf(TEXT(" %d"), SpellId) : TEXT(""),
			Mark->bHealthKnown ? *FString::Printf(TEXT("%.0f%%"), Mark->Health * 100.f) : TEXT("not known (full)")));
	}
	Mark->LastAttack = T;
	S.LastAttackAt = T;
	S.LastAttackGuid = Guid;
	++Mark->Attacks;
	return true;
}

double LastAttackAt()
{
	return PersonalCreatureWatchData::State().LastAttackAt;
}

int32 LastAttackGuid()
{
	return PersonalCreatureWatchData::State().LastAttackGuid;
}

void OnHealth(int32 Guid, float Fraction)
{
	using namespace PersonalCreatureWatchData;
	PersonalCreatureWatchData::FState& S = State();
	if (!FMath::IsFinite(Fraction))
	{
		return;
	}
	FMark* Mark = S.Marks.Find(Guid);
	if (Fraction <= 0.f)
	{
		S.Health.Remove(Guid);
		if (Mark)
		{
			using namespace PersonalCreatureWatchData;
			EndMark(Guid, TEXT("death (health 0)"));
		}
		return;
	}
	const float Share = FMath::Clamp(Fraction, 0.f, 1.f);
	if (Mark)
	{
		using namespace PersonalCreatureWatchData;
		if (!Mark->bHealthKnown || !FMath::IsNearlyEqual(Mark->Health, Share, 1e-4f))
		{
			Mark->LastHealthChange = Now();
		}
		Mark->bHealthKnown = true;
		Mark->Health = Share;
		return;
	}
	if (S.Health.Num() >= 512)
	{
		S.Health.Reset();
	}
	S.Health.Add(Guid, Share);
}

void OnDeleted(int32 Guid)
{
	using namespace PersonalCreatureWatchData;
	State().Health.Remove(Guid);
	if (State().Marks.Contains(Guid))
	{
		EndMark(Guid, TEXT("deleted"));
	}
}

void EndMark(int32 Guid, const TCHAR* Why)
{
	using namespace PersonalCreatureWatchData;
	PersonalCreatureWatchData::FState& S = State();
	if (!S.Marks.Contains(Guid))
	{
		return;
	}
	const FString Line = FString::Printf(TEXT("0x%08X '%s': %s"), uint32(Guid), *NameOf(Guid), Why);
	S.Marks.Remove(Guid);
	S.Ends.Add(Line);
	if (S.Ends.Num() > 8)
	{
		S.Ends.RemoveAt(0);
	}
	Log(TEXT("mark ended ") + Line);
}

void Clear(const TCHAR* Why)
{
	using namespace PersonalCreatureWatchData;
	PersonalCreatureWatchData::FState& S = State();
	if (S.Marks.Num())
	{
		using namespace PersonalCreatureWatchData;
		S.Ends.Add(FString::Printf(TEXT("all %d: %s"), S.Marks.Num(), Why));
		if (S.Ends.Num() > 8)
		{
			S.Ends.RemoveAt(0);
		}
		Log(FString::Printf(TEXT("every mark ended (%d): %s"), S.Marks.Num(), Why));
	}
	S.Marks.Reset();
	S.Health.Reset();
}

void Tick()
{
	using namespace PersonalCreatureWatchData;
	PersonalCreatureWatchData::FState& S = State();
	UACEClientSubsystem* C = Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	// Follow the session: its health and delete events.
	if (Session != S.Session.Pin())
	{
		using namespace PersonalCreatureWatchData;
		Unbind();
		if (Session)
		{
			using namespace PersonalCreatureWatchData;
			S.Session = Session;
			S.HealthHandle = Session->OnObjectHealth.AddLambda([](int32 Guid, float Fraction) { OnHealth(Guid, Fraction); });
			S.DeletedHandle = Session->OnObjectDeleted.AddLambda([](int32 Guid) { OnDeleted(Guid); });
		}
	}
	// A portal or world change, logout or a character change: every mark ends.
	const bool bInWorld = C && C->GetSessionState() == EACESessionState::InWorld;
	const int32 Player = bInWorld ? C->GetPlayerGuid() : 0;
	const int32 Teleport = bInWorld ? C->GetTeleportSeq() : -1;
	if (bInWorld != S.bSeenInWorld || Player != S.SeenPlayer || (bInWorld && Teleport != S.SeenTeleport))
	{
		using namespace PersonalCreatureWatchData;
		Clear(!bInWorld ? TEXT("left the world") : Player != S.SeenPlayer && S.SeenPlayer != 0 ? TEXT("another character")
			: TEXT("portal or world change"));
		S.bSeenInWorld = bInWorld;
		S.SeenPlayer = Player;
		S.SeenTeleport = Teleport;
	}
	// Death seen on the client (the dying motion, a corpse), or the monster gone.
	TArray<TPair<int32, const TCHAR*>> Ended;
	for (const TPair<int32, FMark>& Pair : S.Marks)
	{
		FACEWorldObject Object;
		if (!FindObject(Pair.Key, Object))
		{
			Ended.Emplace(Pair.Key, TEXT("gone"));
		}
		else if (Object.bDying || Object.IsCorpse())
		{
			Ended.Emplace(Pair.Key, TEXT("death"));
		}
	}
	for (const TPair<int32, const TCHAR*>& Each : Ended)
	{
		EndMark(Each.Key, Each.Value);
	}
}

void Reset()
{
	using namespace PersonalCreatureWatchData;
	PersonalCreatureWatchData::FState& S = State();
	Unbind();
	S.Marks.Reset();
	S.Health.Reset();
	S.Ends.Reset();
	S.LastAttackAt = 0.0;
	S.LastAttackGuid = 0;
	S.SeenPlayer = 0;
	S.SeenTeleport = -1;
	S.bSeenInWorld = false;
}

const TMap<int32, FMark>& Marks()
{
	using namespace PersonalCreatureWatchData;
	return State().Marks;
}

const FMark* FindMark(int32 Guid)
{
	using namespace PersonalCreatureWatchData;
	return State().Marks.Find(Guid);
}

const TArray<FString>& RecentEnds()
{
	using namespace PersonalCreatureWatchData;
	return State().Ends;
}

AACEWorldEntityActor* FindActor(UWorld* World, int32 Guid)
{
	if (!World || !Guid)
	{
		return nullptr;
	}
	if (const AGameModeBase* Mode = World->GetAuthGameMode())
	{
		if (const UACEWorldPresenterComponent* Presenter = Mode->FindComponentByClass<UACEWorldPresenterComponent>())
		{
			return Presenter->FindEntityActor(Guid);
		}
	}
	for (TActorIterator<AACEWorldEntityActor> It(World); It; ++It)
	{
		if (It->GetACEGuid() == Guid)
		{
			return *It;
		}
	}
	return nullptr;
}

bool SelectionSphere(AACEPlayerController* PC, int32 Guid, FVector& OutCenter, float& OutRadius)
{
	FACEWorldObject Object;
	if (!PC || !FindObject(Guid, Object))
	{
		return false;
	}
	// As the selection brackets (UACEUIGameplayBinder::RefreshSelectionOverlay): the setup's selection sphere, rotated by the
	// object's frame, from its feet; retail's fallback without a setup is a 0.1 m sphere.
	const float WorldScale = PC->WorldScale;
	float Radius = .1f * WorldScale;
	FVector LocalCenter(0, 0, Radius);
	bool bSetup = false;
	if (Object.SetupId != 0 && PC->GetGameInstance())
	{
		if (UACEDatSubsystem* Dat = PC->GetGameInstance()->GetSubsystem<UACEDatSubsystem>())
		{
			float Step, Height, BodyRadius, SelectionRadius;
			uint32 Anim;
			FVector3f SelectionCenter;
			if (Dat->TryGetSetupPhysics(uint32(Object.SetupId), Step, Height, BodyRadius, Anim, nullptr, &SelectionCenter, &SelectionRadius))
			{
				const float Scale = WorldScale * FMath::Max(.01f, Object.Scale);
				LocalCenter = FACEPosition::AceVectorToUnreal(FVector(SelectionCenter), Scale);
				Radius = FMath::Max(0.f, SelectionRadius) * Scale;
				bSetup = Radius > 0.f;
			}
		}
	}
	if (const AACEWorldEntityActor* Actor = FindActor(PC->GetWorld(), Guid))
	{
		FVector Feet = Actor->GetActorLocation();
		if (const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Actor->GetRootComponent()))
		{
			Feet.Z -= Capsule->GetScaledCapsuleHalfHeight();
		}
		OutCenter = Feet + Actor->GetActorQuat().RotateVector(LocalCenter);
	}
	else if (Object.bHasPosition && Object.Position.IsValid())
	{
		OutCenter = Object.Position.ToUnrealLocation(WorldScale) + Object.Position.ToUnrealQuat().RotateVector(LocalCenter);
	}
	else
	{
		return false;
	}
	OutRadius = Radius;
	return bSetup;
}

bool WorldTop(AACEPlayerController* PC, int32 Guid, FVector& OutTop)
{
	if (!PC)
	{
		return false;
	}
	FVector ViewLoc;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	FVector Center;
	float Radius = 0.f;
	if (SelectionSphere(PC, Guid, Center, Radius))
	{
		// The view-facing square the brackets are drawn around starts at the centre plus the camera's up times the radius.
		OutTop = Center + ViewRot.RotateVector(FVector::UpVector) * Radius;
		return true;
	}
	if (AACEWorldEntityActor* Actor = FindActor(PC->GetWorld(), Guid))
	{
		FBox Visual(ForceInit);
		const UACECharacterAppearanceComponent* Appearance = Actor->FindComponentByClass<UACECharacterAppearanceComponent>();
		if (Appearance && Appearance->GetVisualWorldBounds(Visual))
		{
			OutTop = FVector(Visual.GetCenter().X, Visual.GetCenter().Y, Visual.Max.Z);
		}
		else if (Radius > 0.f)
		{
			OutTop = Center + FVector(0, 0, Radius);
		}
		else
		{
			OutTop = Actor->GetActorLocation() + FVector(0, 0, 180);
		}
		return true;
	}
	return false;
}

bool ProjectPx(AACEPlayerController* PC, const FVector& Point, FVector2D& OutPx)
{
	if (!PC)
	{
		return false;
	}
	FVector ViewLoc;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	if (FVector::DotProduct(Point - ViewLoc, ViewRot.Vector()) <= 0.)
	{
		return false;
	}
	return PC->ProjectWorldLocationToScreen(Point, OutPx, true);
}

bool ScreenTopPx(AACEPlayerController* PC, int32 Guid, FVector2D& OutPx)
{
	FVector Top;
	return WorldTop(PC, Guid, Top) && ProjectPx(PC, Top, OutPx);
}

FString Describe()
{
	using namespace PersonalCreatureWatchData;
	PersonalCreatureWatchData::FState& S = State();
	const double T = Now();
	FString Text = FString::Printf(TEXT("%d marked"), S.Marks.Num());
	for (const TPair<int32, FMark>& Pair : S.Marks)
	{
		const FMark& M = Pair.Value;
		Text += FString::Printf(TEXT("; 0x%08X '%s' %s, %d attacks, last %.1f s ago"), uint32(M.Guid), *NameOf(M.Guid),
			M.bHealthKnown ? *FString::Printf(TEXT("%.0f%%"), M.Health * 100.f) : TEXT("health not known"), M.Attacks, T - M.LastAttack);
	}
	if (S.Ends.Num())
	{
		Text += TEXT("; ended: ") + FString::Join(S.Ends, TEXT(" | "));
	}
	return Text;
}
}
