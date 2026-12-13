#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACERetailObjectNames.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const FPersonalUIBackpackPack* FPersonalUIBackpackSnapshot::FindPack(int32 Guid) const
{
	return Packs.FindByPredicate([Guid](const FPersonalUIBackpackPack& Pack) { return Pack.Guid == Guid; });
}

int32 FPersonalUIBackpackSnapshot::PackIndex(int32 Guid) const
{
	return Packs.IndexOfByPredicate([Guid](const FPersonalUIBackpackPack& Pack) { return Pack.Guid == Guid; });
}

namespace PersonalUIBackpack
{
TConstArrayView<FPlace> Places()
{
	using namespace ACEEquipMask;
	// Names and places: backpack_rects.json and the palette's MenuWindow card. Locations and empty-slot symbols: the client's own
	// equipment panel (GDollSlots), matched by where each slot sits in the retail panel. Stage D4: the json's wrist and ring names
	// are the client's (the left column on screen holds the right wrist and ring: the character faces the viewer).
	static const FPlace All[] = {
		{TEXT("Neck"), NeckWear, 0x06000F68, 0, 0},
		{TEXT("Trinket"), TrinketOne, 0x06006A6C, 0, 45},
		{TEXT("RightWrist"), WristWearRight, 0x06000F6A, 0, 90},
		{TEXT("RightRing"), FingerWearRight, 0x06000F6B, 0, 136},
		{TEXT("Shield"), Shield, 0x06000F6C, 0, 205},
		{TEXT("UpperArm"), UpperArmArmor, 0x06006D87, 50, 70},
		{TEXT("LowerArm"), LowerArmArmor, 0x06006D81, 50, 115},
		{TEXT("Hand"), HandWear, 0x06006D7D, 50, 160},
		{TEXT("Head"), HeadWear, 0x06006D7F, 95, 26},
		{TEXT("Chest"), ChestArmor, 0x06006D7B, 95, 70},
		{TEXT("Abdomen"), AbdomenArmor, 0x06006D79, 95, 115},
		{TEXT("Sigil1"), SigilOne, 0x06006BEF, 148, 0},
		{TEXT("Sigil2"), SigilTwo, 0x06006BF0, 188, 0},
		{TEXT("Sigil3"), SigilThree, 0x06006BF1, 228, 0},
		{TEXT("UpperLeg"), UpperLegArmor, 0x06006D89, 140, 115},
		{TEXT("LowerLeg"), LowerLegArmor, 0x06006D83, 140, 160},
		{TEXT("Foot"), FootWear, 0x06006D85, 140, 205},
		{TEXT("LeftWrist"), WristWearLeft, 0x06000F5D, 185, 90},
		{TEXT("LeftRing"), FingerWearLeft, 0x06000F5A, 185, 136},
		{TEXT("Weapon"), MeleeWeapon | TwoHanded | Held | MissileWeapon, 0x06000F66, 185, 205},
		{TEXT("Cloak"), Cloak, 0x0600708F, 230, 45},
		{TEXT("Shirt"), ChestWear, 0x060032C5, 230, 90},
		{TEXT("Pants"), UpperLegWear, 0x060032C4, 230, 136},
		{TEXT("Ammo"), MissileAmmo, 0x06000F5E, 228, 205},
	};
	return All;
}

int32 FindPlace(const TCHAR* Name)
{
	const TConstArrayView<FPlace> All = Places();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		if (FCString::Stricmp(All[I].Name, Name) == 0)
		{
			return I;
		}
	}
	return INDEX_NONE;
}

bool WornInPlace(int64 Loc, int64 PlaceMask)
{
	using namespace ACEEquipMask;
	if (Loc == 0)
	{
		return false;
	}
	// As the binder's ItemMatchesDollSlot (ACEUIGameplayBinder.cpp): pants and shirts are told from armor by their clothing bits.
	constexpr int64 ClothesLegs = UpperLegWear | LowerLegWear;
	constexpr int64 ShirtCore = ChestWear | UpperArmWear | LowerArmWear;
	constexpr int64 ArmorBits = ChestArmor | AbdomenArmor | UpperArmArmor | LowerArmArmor | UpperLegArmor | LowerLegArmor;
	if (PlaceMask == UpperLegWear)
	{
		return (Loc & ClothesLegs) != 0 && (Loc & FootWear) == 0 && (Loc & ArmorBits) == 0;
	}
	if (PlaceMask == ChestWear)
	{
		if ((Loc & ArmorBits) != 0 || ((Loc & ClothesLegs) != 0 && (Loc & FootWear) == 0))
		{
			return false;
		}
		return (Loc & ShirtCore) != 0;
	}
	if ((Loc & PlaceMask) == 0)
	{
		return false;
	}
	return !(PlaceMask == FootWear && (Loc & ClothesLegs) != 0 && (Loc & FootWear) == 0);
}

int32 SigilBit(int32 Place)
{
	using namespace ACEEquipMask;
	if (!Places().IsValidIndex(Place))
	{
		return 0;
	}
	const int64 Mask = Places()[Place].Mask;
	return Mask == SigilOne ? 1 : Mask == SigilTwo ? 2 : Mask == SigilThree ? 4 : 0;
}

bool IsPlaceShown(int32 Place, int32 SigilsUnlocked)
{
	const int32 Bit = SigilBit(Place);
	return Bit == 0 || (SigilsUnlocked & Bit) != 0;
}

int32 PackPlacesFor(int32 ContainersCapacity, int32 SidePacks)
{
	// As the binder: the capacity (7 when none), 1 to 24, at least the packs the character has, 24 at most.
	const int32 Capacity = FMath::Clamp(ContainersCapacity > 0 ? ContainersCapacity : DefaultPackPlaces, 1, 24);
	return FMath::Clamp(FMath::Max(Capacity, SidePacks), 1, 24);
}

FString PackTip(const FPersonalUIBackpackPack& Pack)
{
	if (Pack.bMain)
	{
		// Stage D4: a named main backpack shows its name in place of Main Pack.
		return Pack.bNamed ? Pack.Name : FString(TEXT("Main Pack"));
	}
	// Stage D5 1b: a focus holds nothing: its name alone.
	if (Pack.bFocus)
	{
		return Pack.Name;
	}
	return FString::Printf(TEXT("%s (%d/%d items)"), *Pack.Name, Pack.Items.Num(), Pack.Slots);
}

bool IsFocus(int32 ItemType, int32 ItemsCapacity)
{
	return (ItemType & ACEItemType::Container) == 0 && ItemsCapacity <= 0;
}

int32 RowsFor(int32 Slots)
{
	return Slots > 0 ? (Slots + Columns - 1) / Columns : 0;
}

float BurdenRatio(int32 Burden, int32 Capacity)
{
	return float(FMath::Max(0, Burden)) / float(FMath::Max(1, Capacity));
}

float BurdenFill(float Ratio)
{
	// Retail's gmBackpackUI::SetLoadLevel: the bar is full at 300%, not at capacity.
	return FMath::Clamp(Ratio / 3.f, 0.f, 1.f);
}

int32 BurdenPercent(float Ratio)
{
	return FMath::FloorToInt(FMath::Max(0.f, Ratio) * 100.f + 1e-3f);
}

FString BurdenText(float Ratio)
{
	return FString::Printf(TEXT("%d%%"), BurdenPercent(Ratio));
}

// ---------------------------------------------------------------------------------------------------------------------------
// Open packs

FString FOpenPacks::Key(const FString& Server, const FString& Character)
{
	return (Server.TrimStartAndEnd() + TEXT("/") + Character.TrimStartAndEnd()).ToLower();
}

uint64 FOpenPacks::NextProtectionRevision()
{
	static uint64 Next = 0;
	return ++Next;
}

bool FOpenPacks::SetCharacter(const FString& InKey)
{
	if (Current == InKey)
	{
		return false;
	}
	Current = InKey;
	TouchProtection();
	if (!Current.IsEmpty())
	{
		// The first time: the main backpack open, no side pack.
		Characters.FindOrAdd(Current);
	}
	return true;
}

bool FOpenPacks::IsMainOpen() const
{
	const FState* S = Characters.Find(Current);
	return !S || S->bMain;
}

bool FOpenPacks::IsOpen(const FPersonalUIBackpackPack& Pack) const
{
	const FState* S = Characters.Find(Current);
	return Pack.bMain ? (!S || S->bMain) : (S && S->Packs.Contains(Pack.Guid));
}

bool FOpenPacks::SetOpen(const FPersonalUIBackpackPack& Pack, bool bOpen)
{
	// Stage D5 1b: a focus has no block.
	if (Current.IsEmpty() || IsOpen(Pack) == bOpen || (bOpen && Pack.bFocus))
	{
		return false;
	}
	FState& S = Characters.FindOrAdd(Current);
	if (Pack.bMain)
	{
		S.bMain = bOpen;
	}
	else if (bOpen)
	{
		S.Packs.AddUnique(Pack.Guid);
	}
	else
	{
		S.Packs.Remove(Pack.Guid);
	}
	return true;
}

bool FOpenPacks::DropMissing(const FPersonalUIBackpackSnapshot& Snapshot)
{
	FState* S = Characters.Find(Current);
	if (!S || !Snapshot.bValid)
	{
		return false;
	}
	return S->Packs.RemoveAll([&Snapshot](int32 Guid)
	{
		const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(Guid);
		return !Pack || Pack->bMain;
	}) > 0;
}

TArray<int32> FOpenPacks::Blocks(const FPersonalUIBackpackSnapshot& Snapshot) const
{
	TArray<int32> Out;
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		if (IsOpen(Pack) && !Pack.bFocus)
		{
			Out.Add(Pack.Guid);
		}
	}
	return Out;
}

bool FOpenPacks::IsItemProtected(int32 Guid) const
{
	const FState* S = Characters.Find(Current);
	return S && Guid != 0 && S->ProtectedItems.Contains(Guid);
}

bool FOpenPacks::IsPackProtected(int32 PackGuid) const
{
	const FState* S = Characters.Find(Current);
	return S && PackGuid != 0 && S->ProtectedPacks.Contains(PackGuid);
}

namespace
{
	/** Automation build 2: the toggles' names in the file. */
	const TCHAR* AutoField(int32 Which)
	{
		static const TCHAR* Names[NumAuto] = {TEXT("auto_combine"), TEXT("recharge_equipment"), TEXT("buy_spell_components")};
		return Names[Which];
	}
}

bool FOpenPacks::IsAuto(EAuto Which) const
{
	const FState* S = Characters.Find(Current);
	return S && S->bAuto[int32(Which)];
}

bool FOpenPacks::SetAuto(EAuto Which, bool bOn)
{
	if (Current.IsEmpty() || IsAuto(Which) == bOn)
	{
		return false;
	}
	Characters.FindOrAdd(Current).bAuto[int32(Which)] = bOn;
	return true;
}

bool FOpenPacks::IsShowProtected() const
{
	const FState* S = Characters.Find(Current);
	return !S || S->bShowProtected;
}

namespace
{
	bool SetIn(TArray<int32>& List, int32 Guid, bool bIn)
	{
		if (Guid == 0 || List.Contains(Guid) == bIn)
		{
			return false;
		}
		bIn ? (void)List.Add(Guid) : (void)List.Remove(Guid);
		return true;
	}
}

bool FOpenPacks::SetItemProtected(int32 Guid, bool bProtected)
{
	const bool bChanged = !Current.IsEmpty() && SetIn(Characters.FindOrAdd(Current).ProtectedItems, Guid, bProtected);
	if (bChanged)
	{
		TouchProtection();
	}
	return bChanged;
}

bool FOpenPacks::SetPackProtected(int32 PackGuid, bool bProtected)
{
	const bool bChanged = !Current.IsEmpty() && SetIn(Characters.FindOrAdd(Current).ProtectedPacks, PackGuid, bProtected);
	if (bChanged)
	{
		TouchProtection();
	}
	return bChanged;
}

bool FOpenPacks::SetShowProtected(bool bShow)
{
	if (Current.IsEmpty() || IsShowProtected() == bShow)
	{
		return false;
	}
	Characters.FindOrAdd(Current).bShowProtected = bShow;
	TouchProtection();
	return true;
}

int32 FOpenPacks::NumProtectedItems() const
{
	const FState* S = Characters.Find(Current);
	return S ? S->ProtectedItems.Num() : 0;
}

bool FOpenPacks::DropMissingProtection(const FPersonalUIBackpackSnapshot& Snapshot)
{
	FState* S = Characters.Find(Current);
	if (!S || !Snapshot.bValid)
	{
		return false;
	}
	// Every id the character has now: items in any pack, worn items, the packs (the main backpack is the player).
	TSet<int32> Have;
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		Have.Add(Pack.Guid);
		for (const FPersonalUIBackpackItem& Item : Pack.Items)
		{
			Have.Add(Item.Guid);
		}
	}
	for (const FPersonalUIBackpackItem& Item : Snapshot.Worn)
	{
		Have.Add(Item.Guid);
	}
	const int32 Items = S->ProtectedItems.RemoveAll([&Have](int32 Guid) { return !Have.Contains(Guid); });
	const int32 Packs = S->ProtectedPacks.RemoveAll([&Snapshot](int32 Guid) { return !Snapshot.FindPack(Guid); });
	if (Items + Packs > 0)
	{
		TouchProtection();
	}
	return Items + Packs > 0;
}

FString FOpenPacks::PackName(int32 PackGuid) const
{
	const FState* S = Characters.Find(Current);
	const FString* Name = S ? S->Names.Find(PackGuid) : nullptr;
	return Name ? *Name : FString();
}

bool FOpenPacks::SetPackName(int32 PackGuid, const FString& InName)
{
	if (Current.IsEmpty() || PackGuid == 0)
	{
		return false;
	}
	const FString Name = InName.TrimStartAndEnd().Left(MaxNameLength).TrimEnd();
	FState& S = Characters.FindOrAdd(Current);
	if (Name.IsEmpty())
	{
		return S.Names.Remove(PackGuid) > 0;
	}
	if (const FString* Old = S.Names.Find(PackGuid); Old && *Old == Name)
	{
		return false;
	}
	S.Names.Add(PackGuid, Name);
	return true;
}

void FOpenPacks::ApplyNames(FPersonalUIBackpackSnapshot& Snapshot) const
{
	for (FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		if (Pack.DefaultName.IsEmpty())
		{
			Pack.DefaultName = Pack.Name;
		}
		const FString Given = PackName(Pack.Guid);
		Pack.bNamed = !Given.IsEmpty();
		Pack.Name = Pack.bNamed ? Given : Pack.DefaultName;
	}
}

TArray<int32> FOpenPacks::PackWindows() const
{
	const FState* S = Characters.Find(Current);
	return S ? S->Windows : TArray<int32>();
}

bool FOpenPacks::HasAnyPackWindows() const
{
	for (const TPair<FString, FState>& Pair : Characters)
	{
		if (Pair.Value.Windows.Num() > 0)
		{
			return true;
		}
	}
	return false;
}

bool FOpenPacks::IsPackWindowOpen(int32 PackGuid) const
{
	const FState* S = Characters.Find(Current);
	return S && PackGuid != 0 && S->Windows.Contains(PackGuid);
}

bool FOpenPacks::SetPackWindowOpen(int32 PackGuid, bool bOpen)
{
	return !Current.IsEmpty() && SetIn(Characters.FindOrAdd(Current).Windows, PackGuid, bOpen);
}

const FPersonalUIWindowSaved* FOpenPacks::PackWindowState(int32 PackGuid) const
{
	const FState* S = Characters.Find(Current);
	return S ? S->WindowStates.Find(PackGuid) : nullptr;
}

void FOpenPacks::SetPackWindowState(int32 PackGuid, const FPersonalUIWindowSaved& State)
{
	if (!Current.IsEmpty() && PackGuid != 0)
	{
		Characters.FindOrAdd(Current).WindowStates.Add(PackGuid, State);
	}
}

int32 FOpenPacks::ForgetPackWindowSizes()
{
	FState* S = Characters.Find(Current);
	int32 Forgotten = 0;
	if (!S)
	{
		return 0;
	}
	for (TPair<int32, FPersonalUIWindowSaved>& State : S->WindowStates)
	{
		Forgotten += State.Value.bHasSize ? 1 : 0;
		State.Value.bHasSize = false;
		State.Value.Steps = FIntPoint::ZeroValue;
		State.Value.InsideCss = FVector2D::ZeroVector;
	}
	return Forgotten;
}

bool FOpenPacks::DropMissingPackState(const FPersonalUIBackpackSnapshot& Snapshot)
{
	FState* S = Characters.Find(Current);
	if (!S || !Snapshot.bValid)
	{
		return false;
	}
	auto Gone = [&Snapshot](int32 Guid) { return !Snapshot.FindPack(Guid); };
	int32 Dropped = S->Windows.RemoveAll(Gone);
	for (auto It = S->WindowStates.CreateIterator(); It; ++It)
	{
		if (Gone(It.Key()))
		{
			It.RemoveCurrent();
			++Dropped;
		}
	}
	for (auto It = S->Names.CreateIterator(); It; ++It)
	{
		if (Gone(It.Key()))
		{
			It.RemoveCurrent();
			++Dropped;
		}
	}
	return Dropped > 0;
}

TSharedRef<FJsonObject> FOpenPacks::ToJson() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), 3);
	TSharedRef<FJsonObject> Chars = MakeShared<FJsonObject>();
	auto Ids = [](const TArray<int32>& List)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (int32 Guid : List)
		{
			// Ids as the server gives them (unsigned).
			Out.Add(MakeShared<FJsonValueNumber>(double(uint32(Guid))));
		}
		return Out;
	};
	for (const TPair<FString, FState>& Pair : Characters)
	{
		TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
		One->SetBoolField(TEXT("main"), Pair.Value.bMain);
		One->SetArrayField(TEXT("packs"), Ids(Pair.Value.Packs));
		// Stage D3: protection.
		One->SetArrayField(TEXT("protected_items"), Ids(Pair.Value.ProtectedItems));
		One->SetArrayField(TEXT("protected_packs"), Ids(Pair.Value.ProtectedPacks));
		One->SetBoolField(TEXT("show_protected"), Pair.Value.bShowProtected);
		for (int32 I = 0; I < NumAuto; ++I)
		{
			One->SetBoolField(AutoField(I), Pair.Value.bAuto[I]);
		}
		// Stage D4: pack names and pack windows (each window's place, size and pin as the windows' file keeps them).
		TSharedRef<FJsonObject> Names = MakeShared<FJsonObject>();
		for (const TPair<int32, FString>& Name : Pair.Value.Names)
		{
			Names->SetStringField(FString::Printf(TEXT("%u"), uint32(Name.Key)), Name.Value);
		}
		One->SetObjectField(TEXT("names"), Names);
		One->SetArrayField(TEXT("pack_windows"), Ids(Pair.Value.Windows));
		TSharedRef<FJsonObject> States = MakeShared<FJsonObject>();
		for (const TPair<int32, FPersonalUIWindowSaved>& State : Pair.Value.WindowStates)
		{
			States->SetObjectField(FString::Printf(TEXT("%u"), uint32(State.Key)), FPersonalUIDesk::SavedToJson(State.Value, true));
		}
		One->SetObjectField(TEXT("pack_window_states"), States);
		Chars->SetObjectField(Pair.Key, One);
	}
	Root->SetObjectField(TEXT("characters"), Chars);
	return Root;
}

void FOpenPacks::FromJson(const TSharedPtr<FJsonObject>& Json)
{
	TouchProtection();
	Characters.Reset();
	const TSharedPtr<FJsonObject>* Chars = nullptr;
	if (Json && Json->TryGetObjectField(TEXT("characters"), Chars) && Chars)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Chars)->Values)
		{
			const TSharedPtr<FJsonObject>* One = nullptr;
			if (!Pair.Value || !Pair.Value->TryGetObject(One) || !One)
			{
				continue;
			}
			FState& S = Characters.Add(Pair.Key.ToLower());
			(*One)->TryGetBoolField(TEXT("main"), S.bMain);
			auto ReadIds = [&One](const TCHAR* Field, TArray<int32>& Into)
			{
				const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
				if ((*One)->TryGetArrayField(Field, Values) && Values)
				{
					for (const TSharedPtr<FJsonValue>& Value : *Values)
					{
						double Number = 0;
						if (Value && Value->TryGetNumber(Number) && Number > 0)
						{
							Into.AddUnique(int32(uint32(Number)));
						}
					}
				}
			};
			ReadIds(TEXT("packs"), S.Packs);
			ReadIds(TEXT("protected_items"), S.ProtectedItems);
			ReadIds(TEXT("protected_packs"), S.ProtectedPacks);
			(*One)->TryGetBoolField(TEXT("show_protected"), S.bShowProtected);
			for (int32 I = 0; I < NumAuto; ++I)
			{
				(*One)->TryGetBoolField(AutoField(I), S.bAuto[I]);
			}
			ReadIds(TEXT("pack_windows"), S.Windows);
			const TSharedPtr<FJsonObject>* Names = nullptr;
			if ((*One)->TryGetObjectField(TEXT("names"), Names) && Names)
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Name : (*Names)->Values)
				{
					FString Text;
					const int32 Guid = int32(uint32(FCString::Strtoui64(*Name.Key, nullptr, 10)));
					if (Guid != 0 && Name.Value && Name.Value->TryGetString(Text) && !Text.TrimStartAndEnd().IsEmpty())
					{
						S.Names.Add(Guid, Text.TrimStartAndEnd().Left(MaxNameLength));
					}
				}
			}
			const TSharedPtr<FJsonObject>* States = nullptr;
			if ((*One)->TryGetObjectField(TEXT("pack_window_states"), States) && States)
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& State : (*States)->Values)
				{
					const int32 Guid = int32(uint32(FCString::Strtoui64(*State.Key, nullptr, 10)));
					const TSharedPtr<FJsonObject>* W = nullptr;
					if (Guid != 0 && State.Value && State.Value->TryGetObject(W) && W)
					{
						S.WindowStates.Add(Guid, FPersonalUIDesk::SavedFromJson(*W));
					}
				}
			}
		}
	}
	if (!Current.IsEmpty())
	{
		Characters.FindOrAdd(Current);
	}
}

bool FOpenPacks::Load(const FString& Path)
{
	FString Text;
	TSharedPtr<FJsonObject> Json;
	if (FFileHelper::LoadFileToString(Text, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent)
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json)
	{
		FromJson(Json);
		return true;
	}
	FromJson(nullptr);
	return false;
}

bool FOpenPacks::Save(const FString& Path) const
{
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(ToJson(), Writer);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	return FFileHelper::SaveStringToFile(Text, *Path);
}

// ---------------------------------------------------------------------------------------------------------------------------
// What changed

FChange Diff(const FPersonalUIBackpackSnapshot& Old, const FPersonalUIBackpackSnapshot& New)
{
	FChange Out;
	Out.bBurden = Old.Burden != New.Burden || Old.Capacity != New.Capacity || Old.bValid != New.bValid;
	Out.bModel = Old.ModelHash != New.ModelHash || Old.PlayerGuid != New.PlayerGuid;
	const int32 NumPlaces = FMath::Max(Old.Worn.Num(), New.Worn.Num());
	const FPersonalUIBackpackItem None;
	for (int32 I = 0; I < NumPlaces; ++I)
	{
		const FPersonalUIBackpackItem& A = Old.Worn.IsValidIndex(I) ? Old.Worn[I] : None;
		const FPersonalUIBackpackItem& B = New.Worn.IsValidIndex(I) ? New.Worn[I] : None;
		if (!(A == B))
		{
			Out.Worn.Add(I);
		}
	}
	// A sigil place shown or hidden: built again.
	for (int32 I = 0; I < NumPlaces; ++I)
	{
		if (IsPlaceShown(I, Old.SigilsUnlocked) != IsPlaceShown(I, New.SigilsUnlocked))
		{
			Out.Worn.AddUnique(I);
		}
	}
	Out.Worn.Sort();
	Out.bColumn = Old.Packs.Num() != New.Packs.Num() || Old.PackPlaces != New.PackPlaces;
	for (int32 I = 0; I < New.Packs.Num(); ++I)
	{
		const FPersonalUIBackpackPack& B = New.Packs[I];
		const FPersonalUIBackpackPack* A = Old.FindPack(B.Guid);
		// The column: the order, a pack's own icon, how full it is (the thin meter beside it) and its name (the tooltip).
		if (!Old.Packs.IsValidIndex(I) || Old.Packs[I].Guid != B.Guid || !A || !(A->Icon == B.Icon) || A->Slots != B.Slots || A->Items.Num() != B.Items.Num()
			|| A->Name != B.Name)
		{
			Out.bColumn = true;
		}
		if (A && A->Name != B.Name)
		{
			Out.Names.Add(B.Guid);
		}
		TArray<int32> Slots;
		if (!A || A->Slots != B.Slots)
		{
			for (int32 S = 0; S < B.Slots; ++S)
			{
				Slots.Add(S);
			}
		}
		else
		{
			for (int32 S = 0; S < B.Slots; ++S)
			{
				const FPersonalUIBackpackItem& X = A->Items.IsValidIndex(S) ? A->Items[S] : None;
				const FPersonalUIBackpackItem& Y = B.Items.IsValidIndex(S) ? B.Items[S] : None;
				if (!(X == Y))
				{
					Slots.Add(S);
				}
			}
		}
		if (Slots.Num())
		{
			Out.Slots.Add(B.Guid, MoveTemp(Slots));
		}
	}
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The character in the world

namespace
{
	/** The binder's FormatItemStackName: "12 Healing Potions" for a stack, the name for a single item. */
	FString StackName(const FACEWorldObject& Obj)
	{
		const int32 TotalRaw = Obj.StackSize > 0 ? Obj.StackSize : 1;
		const int32 Total = Obj.MaxStackSize > 0 ? FMath::Min(TotalRaw, Obj.MaxStackSize) : TotalRaw;
		if (Total <= 1)
		{
			return ACERetailObjectNames::Name(Obj);
		}
		return FString::Printf(TEXT("%s %s"), *FText::AsNumber(Total).ToString(), *ACERetailObjectNames::Name(Obj, true));
	}

	TFunction<bool(int32)>& OfferedSource()
	{
		static TFunction<bool(int32)> Source;
		return Source;
	}

	FPersonalUIBackpackItem MakeItem(const FACEWorldObject& Obj, bool bStackTip)
	{
		FPersonalUIBackpackItem Item;
		Item.Guid = Obj.Guid;
		Item.Tip = bStackTip ? StackName(Obj) : ACERetailObjectNames::Name(Obj);
		Item.Count = Obj.StackSize > 1 ? Obj.StackSize : 0;
		Item.IconId = Obj.IconId;
		Item.OverlayId = Obj.IconOverlayId;
		Item.UnderlayId = Obj.IconUnderlayId;
		Item.Effects = Obj.UiEffects;
		Item.ItemType = Obj.ItemType;
		Item.Structure = Obj.Structure;
		Item.MaxStructure = Obj.MaxStructure;
		Item.WeenieClass = Obj.WeenieClassId;
		Item.MaxStack = Obj.MaxStackSize;
		Item.MaterialType = Obj.MaterialType;
		Item.bOffered = OfferedSource() && OfferedSource()(Obj.Guid);
		return Item;
	}
}

int32 RowStepPx(int32 Step)
{
	return PersonalUISlotGrid::PitchPx(Step);
}

FPersonalUIBackpackItem ItemFromObject(const FACEWorldObject& Obj)
{
	return MakeItem(Obj, true);
}

void SetOfferedSource(TFunction<bool(int32 Guid)> Source)
{
	OfferedSource() = MoveTemp(Source);
}

bool ReadLive(const UACEClientSubsystem* Client, FPersonalUIBackpackSnapshot& Out)
{
	Out = FPersonalUIBackpackSnapshot();
	Out.Worn.SetNum(Places().Num());
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	const int32 Self = Session ? Session->GetPlayerGuid() : 0;
	if (!Session || Self == 0 || Client->GetSessionState() != EACESessionState::InWorld)
	{
		return false;
	}
	const TMap<int32, FACEWorldObject>& Objects = Session->GetWorldObjects();
	const FACEWorldObject* Player = Objects.Find(Self);
	if (!Player)
	{
		return false;
	}
	Out.bValid = true;
	Out.PlayerGuid = Self;
	Out.Server = Session->GetServerName();
	Out.Character = Player->Name;
	Out.Character.RemoveFromStart(TEXT("+"));

	auto AddPack = [&](int32 Guid, const FACEWorldObject* Obj, bool bMain)
	{
		FPersonalUIBackpackPack& Pack = Out.Packs.AddDefaulted_GetRef();
		Pack.Guid = Guid;
		Pack.bMain = bMain;
		Pack.Name = bMain || !Obj || Obj->Name.IsEmpty() ? FString(TEXT("Backpack")) : ACERetailObjectNames::Name(*Obj);
		Pack.DefaultName = Pack.Name;
		// Stage D5 1b: a focus has a pack place but no slots and holds nothing.
		Pack.bFocus = !bMain && Obj && IsFocus(Obj->ItemType, Obj->ItemsCapacity);
		if (Pack.bFocus)
		{
			Pack.Icon = MakeItem(*Obj, false);
			return;
		}
		// As the retail panel: the server's number of slots, or 102 for the main backpack and 24 for a side pack; 120 at most.
		const int32 Capacity = Obj && Obj->ItemsCapacity > 0 ? Obj->ItemsCapacity : (bMain ? 102 : 24);
		Pack.Slots = FMath::Clamp(Capacity, 1, 120);
		if (!bMain && Obj)
		{
			Pack.Icon = MakeItem(*Obj, false);
		}
		TArray<int32> Guids;
		Session->GetPackItemGuids(Guid, Guids);
		for (int32 I = 0; I < FMath::Min(Guids.Num(), Pack.Slots); ++I)
		{
			if (const FACEWorldObject* Item = Objects.Find(Guids[I]))
			{
				Pack.Items.Add(MakeItem(*Item, true));
			}
			else
			{
				// Known to be there, not described yet (the session's own stub name).
				FPersonalUIBackpackItem& Stub = Pack.Items.AddDefaulted_GetRef();
				Stub.Guid = Guids[I];
				Stub.Tip = FString::Printf(TEXT("Item 0x%08X"), Guids[I]);
			}
		}
	};
	AddPack(Self, Player, true);
	TArray<int32> PackGuids;
	Session->GetPlayerPackGuids(PackGuids);
	for (int32 Guid : PackGuids)
	{
		if (const FACEWorldObject* Pack = Objects.Find(Guid))
		{
			AddPack(Guid, Pack, false);
		}
	}
	// The column's places and the sigil places, as the binder reads them.
	Out.PackPlaces = PackPlacesFor(Player->ContainersCapacity, Out.Packs.Num() - 1);
	Out.SigilsUnlocked = Session->GetPlayerVitals().AetheriaUnlocked;

	// Worn: as the binder, the first worn item that covers a place's location shows there (a robe shows in every place it covers).
	const TConstArrayView<FPlace> All = Places();
	for (const TPair<int32, FACEWorldObject>& Pair : Objects)
	{
		const FACEWorldObject& Obj = Pair.Value;
		if (Obj.CurrentWieldedLocation == 0 || (Obj.WielderId != Self && Obj.ParentGuid != Self))
		{
			continue;
		}
		for (int32 I = 0; I < All.Num(); ++I)
		{
			if (Out.Worn[I].Guid == 0 && WornInPlace(Obj.CurrentWieldedLocation, All[I].Mask))
			{
				Out.Worn[I] = MakeItem(Obj, false);
			}
		}
	}

	// Burden, as the binder's RefreshInventoryBurdenOverlays.
	const FACEPlayerVitals& Vitals = Session->GetPlayerVitals();
	const int32 Strength = FMath::Max(1, Vitals.bValid ? Vitals.GetBuffedStrength() : 100);
	const int32 Augs = Vitals.bValid ? FMath::Clamp(Vitals.CarryingCapacityAugs, 0, 5) : 0;
	Out.Capacity = FMath::Max(1, 150 * Strength + Strength * FMath::Clamp(30 * Augs, 0, 150));
	int32 Burden = 0;
	if (!Session->TryGetPlayerEncumbrance(Burden))
	{
		Burden = FMath::Max(0, Player->Burden);
		if (Burden == 0)
		{
			for (const TPair<int32, FACEWorldObject>& Pair : Objects)
			{
				const FACEWorldObject& Obj = Pair.Value;
				const bool bWorn = Obj.CurrentWieldedLocation != 0 && (Obj.WielderId == Self || Obj.ParentGuid == Self);
				if (bWorn || Obj.ContainerId == Self || (Obj.ContainerId != 0 && PackGuids.Contains(Obj.ContainerId)))
				{
					Burden += FMath::Max(0, Obj.Burden);
				}
			}
		}
	}
	Out.Burden = FMath::Max(0, Burden);
	// As the binder's paper doll: what it wears, its heritage and its size.
	Out.ModelHash = HashCombine(HashCombine(HashCombine(GetTypeHash(Player->SetupId), GetTypeHash(Player->Appearance.GetContentHash())), GetTypeHash(Vitals.HeritageGroup)),
		GetTypeHash(Player->Scale));
	return true;
}
}
