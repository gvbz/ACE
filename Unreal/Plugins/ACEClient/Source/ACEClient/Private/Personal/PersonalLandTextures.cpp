#include "Personal/PersonalLandTextures.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACELandblockActor.h"
#include "ACERuntimeOptions.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Dat/ACEWorldTextureMipProvider.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureLODSettings.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Personal/PersonalLoadCenter.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "RenderingThread.h"
#include "RHIUtilities.h"
#include "Scalability.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"

namespace PersonalLandTextures
{
namespace
{
	TAutoConsoleVariable<int32> CVarQueue(TEXT("personal.LandTextures.Queue"), 1,
		TEXT("Measuring: 1, the ground textures of a landblock are uploaded by workers before it is placed; 0, all in the frame it is placed. Not saved."));
	TAutoConsoleVariable<float> CVarBudget(TEXT("personal.LandTextures.Budget"), float(PlayMs),
		TEXT("Measuring: milliseconds of the game thread a frame for the materials of ground textures, outside loading screens. Not saved."));
	TAutoConsoleVariable<int32> CVarWorkers(TEXT("personal.LandTextures.Workers"), PlayWorkers,
		TEXT("Measuring: ground textures unpacked at the same time, outside loading screens. Not saved."));
	TAutoConsoleVariable<int32> CVarOnTheWay(TEXT("personal.LandTextures.OnTheWay"), OnTheWay,
		TEXT("Measuring: ground textures on their way to the graphics card at the same time, outside loading screens; 0, no limit. Not saved."));
	TAutoConsoleVariable<int32> CVarLog(TEXT("personal.LandTextures.Log"), 0,
		TEXT("Measuring: 1 writes, for each landblock the character comes to, when its last ground texture was there. Not saved."));

	/** The one subsystem that is making a material now. */
	UPersonalLandTexturesSubsystem* Maker = nullptr;
	int32 Past = 0;

	/** A texture on the graphics card already, sampled as the engine samples a UTexture2D. */
	class FReadyResource final : public FTextureResource
	{
	public:
		FReadyResource(const UTexture2D& Owner, FTextureRHIRef InReady) : Ready(MoveTemp(InReady))
		{
			const UTextureLODSettings* Settings = UDeviceProfileManager::Get().GetActiveProfile()->GetTextureLODSettings();
			Filter = ESamplerFilter(Settings->GetSamplerFilter(&Owner));
			AddressU = Mode(Owner.AddressX);
			AddressV = Mode(Owner.AddressY);
			MipBias = UTexture2D::GetGlobalMipMapLODBias();
			MaxAniso = Settings->GetTextureLODGroup(Owner.LODGroup).MaxAniso;
			bSRGB = Owner.SRGB;
		}
		virtual uint32 GetSizeX() const override { return Ready->GetSizeX(); }
		virtual uint32 GetSizeY() const override { return Ready->GetSizeY(); }
		virtual void InitRHI(FRHICommandListBase& RHICmdList) override
		{
			SamplerStateRHI = GetOrCreateSamplerState(FSamplerStateInitializerRHI(Filter, AddressU, AddressV, AM_Wrap, MipBias, ComputeAnisotropyRT(MaxAniso), 0, FLT_MAX));
			DeferredPassSamplerStateRHI = GetOrCreateSamplerState(FSamplerStateInitializerRHI(Filter, AddressU, AddressV, AM_Wrap, MipBias, 1, 0, 2.f));
			TextureRHI = Ready;
			if (TextureReferenceRHI.IsValid()) RHICmdList.UpdateTextureReference(TextureReferenceRHI, TextureRHI);
		}
		virtual void ReleaseRHI() override
		{
			if (TextureReferenceRHI.IsValid()) RHIClearTextureReference(TextureReferenceRHI);
			FTextureResource::ReleaseRHI();
		}

	private:
		static ESamplerAddressMode Mode(TextureAddress Address) { return Address == TA_Wrap ? AM_Wrap : Address == TA_Clamp ? AM_Clamp : AM_Mirror; }
		FTextureRHIRef Ready;
		ESamplerFilter Filter = SF_Point;
		ESamplerAddressMode AddressU = AM_Wrap, AddressV = AM_Wrap;
		float MipBias = 0.f;
		int32 MaxAniso = 0;
	};

	FVector MiddleOf(uint32 LandblockId, float Scale)
	{
		return FACEPosition::AceVectorToUnreal(FVector(((LandblockId >> 24) + .5) * 192., (((LandblockId >> 16) & 0xFF) + .5) * 192., 0.), Scale);
	}
}

int32 PastQueue() { return Past; }

TMap<uint32, int32> Placed(UWorld& World)
{
	TMap<uint32, int32> Out;
	for (TActorIterator<AACELandblockActor> Land(&World); Land; ++Land)
	{
		if (!Land->TerrainMesh || Land->TerrainMesh->GetNumSections() == 0) continue;
		int32& Bare = Out.Add(uint32(Land->LandblockId), 0);
		for (int32 I = 0; I < Land->TerrainMesh->GetNumSections(); ++I)
		{
			UTexture* Texture = nullptr;
			if (const auto* Material = Land->TerrainMesh->GetMaterial(I)) Material->GetTextureParameterValue(TEXT("ACETexture"), Texture);
			Bare += !Texture || !Texture->GetResource() || !Texture->GetResource()->TextureRHI;
		}
	}
	return Out;
}

FString Summary(const UWorld& World)
{
	const auto* Queue = World.GetSubsystem<UPersonalLandTexturesSubsystem>();
	if (!Queue) return TEXT("no queue");
	const auto& C = Queue->Counts();
	return FString::Printf(TEXT("%d ground textures asked for, %d made, %d of them by workers, %d no longer wanted, %d past the queue, %d waiting; the queue's longest frame %.2f ms"),
		C.Asked, C.Made, C.Adopted, C.Dropped, Past, Queue->Waiting(), C.WorstMs);
}

int32 FirstMip(int32 Mips)
{
	const int32 Detail = Scalability::GetQualityLevels().TextureQuality;
	const int32 Bias = ACERuntimeOptions::ClassicRendering() ? 0 : Detail <= 0 ? 2 : Detail == 1 ? 1 : 0;
	return FMath::Clamp(FMath::Max(Bias, Mips - FMath::Min<int32>(GMaxTextureMipCount, FStreamableRenderResourceState::MAX_LOD_COUNT)), 0, FMath::Max(0, Mips - 1));
}

bool Ready(UWorld* World, UACEDatSubsystem& Dat, uint32 LandblockId, float WorldScale)
{
	if (CVarQueue.GetValueOnGameThread() == 0) return true;
	auto* Queue = World ? World->GetSubsystem<UPersonalLandTexturesSubsystem>() : nullptr;
	return !Queue || Queue->Ready(Dat, LandblockId, WorldScale);
}

bool Adopt(UTexture2D& Texture, UACEWorldTextureMipProvider& Provider, const FACETerrainBlendCache::FBlendPtr& Blend)
{
	if (!Maker) ++Past;
	const auto* Entry = Maker ? Maker->Making : nullptr;
	if (!Entry || !Entry->Upload || !Entry->Upload->Texture || Entry->Blend != Blend) return false;
	const auto& Upload = *Entry->Upload;
	// The provider's own answer, which it also remembers for a later change of the texture quality.
	const FStreamableRenderResourceState State = Provider.GetResourcePostInitState(&Texture, false);
	if (State.AssetLODBias != Upload.FirstMip || State.MaxNumLODs != Upload.Texture->GetNumMips() || bool(Texture.SRGB) != Upload.bSRGB) return false;
	auto* Resource = new FReadyResource(Texture, Upload.Texture);
	Texture.SetResource(Resource);
	ENQUEUE_RENDER_COMMAND(PersonalLandTexture)([Resource, Reference = &Texture.TextureReference](FRHICommandListImmediate& RHICmdList)
	{
		Resource->SetTextureReference(Reference->TextureReferenceRHI);
		Resource->InitResource(RHICmdList);
	});
	++Maker->Total.Adopted;
	return true;
}
}

bool UPersonalLandTexturesSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UPersonalLandTexturesSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPersonalLandTexturesSubsystem, STATGROUP_Tickables);
}

void UPersonalLandTexturesSubsystem::Deinitialize()
{
	// The workers use the graphics card: none may still run when the client closes.
	for (auto& Pair : Entries) if (Pair.Value.Task.IsValid()) Pair.Value.Task.Wait();
	Entries.Reset();
	Super::Deinitialize();
}

int32 UPersonalLandTexturesSubsystem::Waiting() const
{
	int32 Count = 0;
	for (const auto& Pair : Entries) Count += !Pair.Value.Material && !Pair.Value.bFailed;
	return Count;
}

bool UPersonalLandTexturesSubsystem::IsUploaded(const FEntry& Entry)
{
	return Entry.Task.IsValid() && Entry.Task.IsCompleted() && (!Entry.Upload->Copied || Entry.Upload->Copied->IsComplete());
}

bool UPersonalLandTexturesSubsystem::Ready(UACEDatSubsystem& Dat, uint32 LandblockId, float WorldScale)
{
	const FACEBuiltLandblockMesh* Mesh = Dat.FindLandblockMesh(LandblockId);
	if (!Mesh) return true;
	const double Now = FPlatformTime::Seconds();
	float Distance = -1.f;
	bool bAll = true;
	for (const FACEBuiltLandblockSection& Section : Mesh->Sections)
	{
		if (Section.IsEmpty() || Section.bGpuTexMerge || !Section.SharedBake || !Section.HasBakedTexture()) continue;
		FEntry* Entry = Entries.Find(Section.PCode);
		if (Dat.HasLandMaterial(Section.PCode))
		{
			// Made here and not placed yet: kept while it is asked for.
			if (Entry) Entry->AskedAt = Now;
			continue;
		}
		if (Entry && Entry->bFailed && Entry->Blend == Section.SharedBake)
		{
			Entry->AskedAt = Now;
			continue;
		}
		bAll = false;
		if (!Entry || Entry->Blend != Section.SharedBake || Entry->Material)
		{
			// New, or made from pixels that have changed since.
			if (Entry && Entry->Task.IsValid()) Entry->Task.Wait();
			Entry = &Entries.Add(Section.PCode, FEntry());
			Entry->Blend = Section.SharedBake;
			++Total.Asked;
		}
		if (Distance < 0.f)
		{
			const FVector From = PersonalLoadCenter::Location(GetWorld());
			Distance = float(FVector::Dist2D(From, PersonalLandTextures::MiddleOf(LandblockId, WorldScale)));
		}
		// Of the landblocks that ask for it in this frame, the nearest one counts.
		Entry->Distance = Entry->AskedFrame == GFrameCounter ? FMath::Min(Entry->Distance, Distance) : Distance;
		Entry->AskedFrame = GFrameCounter;
		Entry->AskedAt = Now;
	}
	// The frame's own tick does the work, once all have asked. A world that does not tick, as in some tests, gets it here.
	if (!bAll && FPlatformTime::Seconds() - PumpedAt > (GetWorld()->HasBegunPlay() ? 1. : .05)) Pump(Dat, PersonalLandTextures::PortalMs, PersonalLandTextures::PortalWorkers, 0);
	return bAll;
}

void UPersonalLandTexturesSubsystem::Send(FEntry& Entry)
{
	Entry.Upload = MakeShared<FUpload, ESPMode::ThreadSafe>();
	Entry.Upload->FirstMip = PersonalLandTextures::FirstMip(Entry.Blend->UploadMips.Num());
	Entry.Upload->bSRGB = !Entry.Blend->IsLayerMask();
	Entry.Task = UE::Tasks::Launch(TEXT("PersonalLandTexture"), [Blend = Entry.Blend, Upload = Entry.Upload]
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PersonalLandTextures_Unpack);
		const int32 Count = Blend->UploadMips.Num(), First = Upload->FirstMip;
		int64 Bytes = 0;
		for (int32 M = First; M < Count; ++M) Bytes += Blend->UploadMips[M].RawBytes;
		TArray64<uint8> Pixels;
		Pixels.SetNumUninitialized(Bytes);
		TArray<void*, TInlineAllocator<MAX_TEXTURE_MIP_COUNT>> Mips;
		int64 At = 0;
		for (int32 M = First; M < Count; ++M)
		{
			Mips.Add(Pixels.GetData() + At);
			if (!Blend->CopyMip(M, Mips.Last(), Blend->UploadMips[M].RawBytes)) return;
			At += Blend->UploadMips[M].RawBytes;
		}
		TRACE_CPUPROFILER_EVENT_SCOPE(PersonalLandTextures_Upload);
		const ETextureCreateFlags Flags = TexCreate_ShaderResource | TexCreate_Streamable | (Upload->bSRGB ? TexCreate_SRGB : TexCreate_None);
		Upload->Texture = RHIAsyncCreateTexture2D(FMath::Max(1, Blend->Width >> First), FMath::Max(1, Blend->Height >> First), PF_B8G8R8A8, Mips.Num(), Flags,
			ERHIAccess::Unknown, Mips.GetData(), Mips.Num(), TEXT("PersonalLandTexture"), Upload->Copied);
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

void UPersonalLandTexturesSubsystem::Pump(UACEDatSubsystem& Dat, double Budget, int32 Workers, int32 MostOnTheWay)
{
	const double Start = PumpedAt = FPlatformTime::Seconds();
	if (Entries.IsEmpty()) return;
	TRACE_CPUPROFILER_EVENT_SCOPE(PersonalLandTextures_Pump);

	Copied.RemoveAll([](uint64 Frame) { return GFrameCounter >= Frame + PersonalLandTextures::FreeFrames; });
	TArray<TPair<uint32, FEntry*>, TInlineAllocator<64>> Order;
	int32 Working = 0;
	for (auto It = Entries.CreateIterator(); It; ++It)
	{
		FEntry& Entry = It.Value();
		const bool bSent = Entry.Task.IsValid(), bWorking = bSent && !IsUploaded(Entry);
		if (bSent && !bWorking && !Entry.bCopied)
		{
			Entry.bCopied = true;
			Copied.Add(GFrameCounter);
		}
		if (Start - Entry.AskedAt > PersonalLandTextures::KeptSeconds && !bWorking)
		{
			if (!Entry.Material) ++Total.Dropped;
			It.RemoveCurrent();
			continue;
		}
		Working += bWorking;
		if (!Entry.Material && !Entry.bFailed && !bWorking) Order.Emplace(It.Key(), &Entry);
	}
	Order.Sort([](const TPair<uint32, FEntry*>& A, const TPair<uint32, FEntry*>& B)
	{
		return A.Value->Distance != B.Value->Distance ? A.Value->Distance < B.Value->Distance : A.Key < B.Key;
	});

	int32 Made = 0;
	for (const auto& Pair : Order)
	{
		FEntry& Entry = *Pair.Value;
		// Without a graphics interface that takes textures from a worker the material uploads its own: still one after another.
		const bool bWorker = GRHISupportsAsyncTextureCreation && !Entry.Blend->UploadMips.IsEmpty();
		if (bWorker && !Entry.Task.IsValid())
		{
			if (Working >= Workers || (MostOnTheWay > 0 && Working + Copied.Num() >= MostOnTheWay)) continue;
			++Working;
			Total.MostOnTheWay = FMath::Max(Total.MostOnTheWay, Working + Copied.Num());
			Send(Entry);
			continue;
		}
		if (Made > 0 && (FPlatformTime::Seconds() - Start) * 1000. >= Budget) continue;
		Making = &Entry;
		PersonalLandTextures::Maker = this;
		Entry.Material.Reset(bFailAll ? nullptr : Dat.GetOrCreateLandMaterial(Pair.Key, {}, Entry.Blend->Width, Entry.Blend->Height, Entry.Blend));
		PersonalLandTextures::Maker = nullptr;
		Making = nullptr;
		Entry.Upload.Reset();
		Entry.Task = {};
		if (!Entry.Material)
		{
			UE_LOG(LogTemp, Warning, TEXT("PersonalLandTextures: no material for %08X"), Pair.Key);
			Entry.bFailed = true;
			continue;
		}
		if (MadeAt) MadeAt->Add(Entry.Distance);
		++Made;
	}
	Total.Made += Made;
	Total.WorstMs = FMath::Max(Total.WorstMs, (FPlatformTime::Seconds() - Start) * 1000.);
}

void UPersonalLandTexturesSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	auto* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
	if (!Dat) return;
	if (Dat->IsInPortalSpace()) Pump(*Dat, PersonalLandTextures::PortalMs, PersonalLandTextures::PortalWorkers, 0);
	else Pump(*Dat, PersonalLandTextures::CVarBudget.GetValueOnGameThread(), FMath::Max(1, PersonalLandTextures::CVarWorkers.GetValueOnGameThread()), PersonalLandTextures::CVarOnTheWay.GetValueOnGameThread());
	if (PersonalLandTextures::CVarLog.GetValueOnGameThread() > 0) Measure(*Dat);
}

void UPersonalLandTexturesSubsystem::Measure(UACEDatSubsystem& Dat)
{
	const double Now = FPlatformTime::Seconds();
	const auto* Client = GetWorld()->GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
	const uint32 Cell = Client ? uint32(Client->GetPlayerPosition().CellId) : 0;
	if (!Cell) return;
	if (!Presenter.IsValid())
		for (TObjectIterator<UACETerrainPresenterComponent> It; It; ++It) if (It->GetWorld() == GetWorld()) Presenter = *It;
	const UACETerrainPresenterComponent* Terrain = Presenter.Get();
	if (!Terrain) return;
	const bool bPortalNow = Dat.IsInPortalSpace();
	if (bPortalNow != bPortal)
	{
		if (bPortalNow) PortalAt = Now;
		else PortalSeconds = Now - PortalAt;
		bPortal = bPortalNow;
	}
	const bool bMissing = !Terrain->IsLoadRadiusTerrainReadyForRadius(Terrain->LoadRadius);
	if (PortalAt > 0.)
	{
		// From the start of the loading screen to the last landblock and its things.
		if (bPortalNow || bMissing || !Terrain->IsLoadRadiusSceneryCompleteForRadius(Terrain->LoadRadius)) return;
		UE_LOG(LogTemp, Display, TEXT("PersonalLandTextures: teleport to %04X, loading screen %.2f s, world complete after %.2f s"), Cell >> 16, PortalSeconds, Now - PortalAt);
		PortalAt = 0.;
		Block = INDEX_NONE;
	}
	if (int32(Cell >> 16) != Block)
	{
		if (Block != INDEX_NONE)
			UE_LOG(LogTemp, Display, TEXT("PersonalLandTextures: landblock %04X, ground complete after %.2f s, %d textures by the queue; in all %d by workers, %d past the queue, %d waiting; the longest frame of the queue so far %.2f ms"),
				Block, LastMissingAt > BlockAt ? LastMissingAt - BlockAt : 0., Total.Made - MadeBefore, Total.Adopted, PersonalLandTextures::PastQueue(), Waiting(), Total.WorstMs);
		Block = int32(Cell >> 16);
		BlockAt = Now;
		MadeBefore = Total.Made;
	}
	if (bMissing) LastMissingAt = Now;
}
