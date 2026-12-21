#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACETypes.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "Tests/ACETestDatDirectory.h"
#include "Tests/Personal/PersonalFarGroundTestAccess.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace PersonalFarGroundTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Cells = FPersonalFarTerrainBake::CellsPerLandblock;
	using FAccess = FPersonalFarGroundTestAccess;

	/** Rough made-up terrain, as in the shell's test: a vertex or a normal that is off shows at once. */
	PersonalFarTerrainBake::FBakePtr MakeBake()
	{
		const PersonalFarTerrainBake::FBakePtr Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
		Bake->Init();
		for (int32 I = 0; I < 256; ++I) Bake->HeightTable[I] = I * 2.f;
		for (int32 X = 0; X < FPersonalFarTerrainBake::Dim; ++X)
			for (int32 Y = 0; Y < FPersonalFarTerrainBake::Dim; ++Y)
				Bake->HeightIndex[X * FPersonalFarTerrainBake::Dim + Y] = uint8((X * 7 + Y * 13 + X * Y) % 50);
		for (FColor& Color : Bake->Palette) Color = FColor(110, 130, 80);
		Bake->BuildLevels();
		Bake->BuildColorPixels();
		return Bake;
	}

	/** A vertex as the graphics card gets it, in the world. */
	struct FCorner
	{
		FVector Place;
		FVector Normal;
		bool operator==(const FCorner& Other) const { return Place == Other.Place && Normal == Other.Normal; }
	};
	void Collect(const FPersonalFarTerrainMesh& Mesh, TMap<FIntPoint, FCorner>& Into, int32& Different)
	{
		const FVector Origin = PersonalFarTerrainMesh::Origin(Mesh.Center, FAccess::WorldScale);
		for (int32 I = 0; I < Mesh.Corners.Num(); ++I)
		{
			const FCorner Mine{Origin + FVector(FVector3f(Mesh.Vertices[I])), Mesh.Normals[I]};
			if (const FCorner* Other = Into.Find(Mesh.Corners[I])) Different += *Other == Mine ? 0 : 1;
			else Into.Add(Mesh.Corners[I], Mine);
		}
	}
	using FTriangle = TTuple<FIntPoint, FIntPoint, FIntPoint>;
	/** Triangles as three corners, the lowest first, so two meshes can be compared. */
	void CollectTriangles(const FPersonalFarTerrainMesh& Mesh, TSet<FTriangle>& Into, int32& Twice, const FIntRect* Only = nullptr)
	{
		for (const TArray<int32>* List : {&Mesh.Triangles, &Mesh.DetailTriangles})
		{
			for (int32 T = 0; T + 2 < List->Num(); T += 3)
			{
				FIntPoint C[3] = {Mesh.Corners[(*List)[T]], Mesh.Corners[(*List)[T + 1]], Mesh.Corners[(*List)[T + 2]]};
				if (Only && !Only->Contains(C[0].ComponentMin(C[1]).ComponentMin(C[2]))) continue;
				auto Less = [](FIntPoint A, FIntPoint B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; };
				while (!(Less(C[0], C[1]) && Less(C[0], C[2])))
				{
					const FIntPoint First = C[0];
					C[0] = C[1];
					C[1] = C[2];
					C[2] = First;
				}
				bool bThere = false;
				Into.Add(FTriangle(C[0], C[1], C[2]), &bThere);
				Twice += bThere ? 1 : 0;
			}
		}
	}
}

/** The pieces and the shell are one ground: the same surface as in one mesh, with the same heights and normals wherever two of them meet. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarGroundSeamsTest, "ACE.Personal.FarTerrain.PieceSeams", PersonalFarGroundTests::Flags)
bool FPersonalFarGroundSeamsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarGroundTests;
	using namespace PersonalFarTerrainMesh;
	const PersonalFarTerrainBake::FBakePtr Bake = MakeBake();
	for (const FIntPoint Center : {FIntPoint(101, 77), FIntPoint(2, 253)})
	{
		for (const int32 Rings : {0, 24})
		{
			const FString Name = FString::Printf(TEXT("%d,%d at %d rings: "), Center.X, Center.Y, Rings);
			FPersonalFarTerrainMesh Whole, Shell;
			Build(*Bake, Center, 96, {}, 7, FAccess::WorldScale, Whole, nullptr, Rings);
			Build(*Bake, Center, 96, {}, 7, FAccess::WorldScale, Shell, nullptr, Rings, true);
			const FIntRect Exact = Shell.NativeCells;
			TestTrue(Name + TEXT("the same exact ground"), Whole.NativeCells == Exact && NativeRingOf(Exact) == FMath::Max(Rings, 8));
			TestTrue(Name + TEXT("only the shell leaves it out"), Shell.bShellOnly && !Whole.bShellOnly);
			TMap<FIntPoint, FCorner> Corners;
			TSet<FTriangle> Triangles, OfWhole;
			int32 Different = 0, Twice = 0, AtShell = 0, Between = 0;
			Collect(Shell, Corners, Different);
			CollectTriangles(Shell, Triangles, Twice);
			const int32 InShell = Triangles.Num();
			const FIntRect Pieces = PiecesOf(Exact);
			for (int32 X = Pieces.Min.X; X < Pieces.Max.X; ++X)
			{
				for (int32 Y = Pieces.Min.Y; Y < Pieces.Max.Y; ++Y)
				{
					FPersonalFarTerrainMesh Piece, Drawn;
					BuildPiece(*Bake, FIntPoint(X, Y), FAccess::WorldScale, Piece);
					// Only what is drawn of it: a piece at the edge goes on under the shell.
					Drawn.Center = Piece.Center;
					for (int32 I = 0; I < Piece.Corners.Num(); ++I)
					{
						const FIntPoint C = Piece.Corners[I];
						if (C.X < Exact.Min.X || C.X > Exact.Max.X || C.Y < Exact.Min.Y || C.Y > Exact.Max.Y) continue;
						const bool bEdge = C.X == Exact.Min.X || C.X == Exact.Max.X || C.Y == Exact.Min.Y || C.Y == Exact.Max.Y;
						(bEdge ? AtShell : Between) += Corners.Contains(C) ? 1 : 0;
						Drawn.Vertices.Add(Piece.Vertices[I]);
						Drawn.Normals.Add(Piece.Normals[I]);
						Drawn.Corners.Add(C);
					}
					Collect(Drawn, Corners, Different);
					CollectTriangles(Piece, Triangles, Twice, &Exact);
				}
			}
			TestTrue(Name + TEXT("corners are shared with the shell and between pieces"), AtShell >= 4 * Exact.Width() && Between > 0);
			TestEqual(Name + TEXT("a corner two of them share has one height and one normal"), Different, 0);
			TestEqual(Name + TEXT("no triangle is drawn twice"), Twice, 0);
			CollectTriangles(Whole, OfWhole, Twice);
			TestEqual(Name + TEXT("as many triangles as in one mesh"), Triangles.Num(), OfWhole.Num());
			TestEqual(Name + TEXT("the same ones"), Triangles.Difference(OfWhole).Num(), 0);
			Collect(Whole, Corners, Different);
			TestEqual(Name + TEXT("at the same places"), Different, 0);
			AddInfo(FString::Printf(TEXT("%sshell %d triangles, in all %d; %d corners at the shell, %d between pieces"), *Name, InShell, Triangles.Num(), AtShell, Between));

			// Cut into parts for the graphics card, nothing is lost.
			int32 Indices = 0;
			const auto Parts = PersonalFarGround::MakeParts(Whole, GMaxRHIFeatureLevel, 5000);
			for (const auto& Part : Parts) Indices += PersonalFarGround::IndexCount(*Part);
			TestEqual(Name + TEXT("the parts have every triangle"), Indices, Whole.Triangles.Num());
			TestTrue(Name + TEXT("in as many parts as their size asks for"), Parts.Num() >= Whole.Vertices.Num() / 5000);
		}
	}
	// The coarser levels take the exact ground's place: each reaches as far as with 8 rings, and none further in.
	TArray<FPersonalFarTerrainMesh::FLevel> Least, Most;
	FIntRect Native;
	Layout(FIntPoint(101, 77), 96, 7, 0, Least, Native);
	Layout(FIntPoint(101, 77), 96, 7, 24, Most, Native);
	TestTrue(TEXT("Past 40 landblocks 24 rings change nothing"), Least.Num() == 5 && Most.Num() == 5 && Least[2].Min == Most[2].Min && Least[3].Max == Most[3].Max && Least[4].Max == Most[4].Max);
	return !HasAnyErrors();
}

/** What makes ground and what only shows, hides or changes it; and that a frame takes a part of a crossing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarGroundPiecesTest, "ACE.Personal.FarTerrain.Pieces", PersonalFarGroundTests::Flags)
bool FPersonalFarGroundPiecesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarGroundTests;
	using namespace PersonalFarTerrainMesh;
	FAccess F(MakeBake());
	if (!TestNotNull(TEXT("The far terrain's components and materials"), F.Ground)) return false;
	auto Blocks = [](int32 Rings) { return (2 * Rings + 1) * (2 * Rings + 1); };
	auto Components = [&F]()
	{
		TMap<FIntPoint, const UPersonalFarGroundComponent*> Out;
		for (const auto& Pair : F.Pieces()) Out.Add(Pair.Key, Pair.Value);
		return Out;
	};
	const FIntPoint Start(101, 77);

	// 1. From nothing: no ground is said to be there before all of it is.
	F.Follow(Start, 24);
	const FVector Here = Origin(Start, FAccess::WorldScale) + FVector(-9600., 9600., 0.);
	int32 Steps = 0, Early = 0, Most = 0, Before = 0;
	const double Began = FPlatformTime::Seconds();
	double InSteps = 0.;
	for (const double Begin = FPlatformTime::Seconds(); F.IsMaking() && FPlatformTime::Seconds() - Begin < 60.; ++Steps)
	{
		const double Frame = FPlatformTime::Seconds();
		F.Step();
		InSteps += FPlatformTime::Seconds() - Frame;
		Most = FMath::Max(Most, F.Pieces().Num() - Before);
		Before = F.Pieces().Num();
		if (F.Radius() == 0) Early += F.Ground->NativeReachCm(Here) > 0.f || F.CountDrawn() != FIntPoint::ZeroValue ? 1 : 0;
		FPlatformProcess::Sleep(.001f);
	}
	if (!TestTrue(TEXT("There are pieces"), F.Pieces().Num() > 0)) return false;
	const int64 PieceBytes = PersonalFarGround::Bytes(*F.Pieces().CreateConstIterator().Value()->GetParts()[0]);
	TestEqual(TEXT("Nothing is drawn, and no building may stand, before the ground is complete"), Early, 0);
	TestEqual(TEXT("Every piece of 24 rings is there"), F.Pieces().Num(), PiecesOf(F.Native()).Area());
	TestEqual(TEXT("each made once"), F.PiecesMade(), F.Pieces().Num());
	TestEqual(TEXT("with one shell"), F.Shells(), 1);
	TestTrue(TEXT("No frame takes more than its share, also at the start"), Most <= UPersonalFarTerrainSubsystem::FirstStepBytes / PieceBytes + 1);
	TestTrue(TEXT("Every landblock to ring 24 is drawn, none past it, all with the color map"), F.CountDrawn() == FIntPoint(Blocks(24), 0));
	TestEqual(TEXT("Buildings reach the end of it"), F.Ground->NativeReachCm(Here), 23.875f * 19200.f, 1.f);
	AddInfo(FString::Printf(TEXT("24 rings: %d pieces of %lld bytes, %d frames, at most %d pieces in one; %.1f ms in all, %.1f of it in steps"), F.Pieces().Num(), PieceBytes, Steps, Most,
		(FPlatformTime::Seconds() - Began) * 1000., InSteps * 1000.));

	// 2. Crossings to the east: a piece that stays is the same component, only the ones that enter are made, and one shell each.
	for (int32 Crossing = 1; Crossing <= 9; ++Crossing)
	{
		const FIntPoint To = Start + FIntPoint(Crossing, 0);
		const auto Was = Components();
		const FIntRect Had = F.Native();
		const int32 MadeBefore = F.PiecesMade(), ShellsBefore = F.Shells();
		TArray<FPersonalFarTerrainMesh::FLevel> Levels;
		FIntRect Next;
		Layout(To, 96, FAccess::HoleRadius, 24, Levels, Next);
		int32 Entering = 0;
		for (int32 X = PiecesOf(Next).Min.X; X < PiecesOf(Next).Max.X; ++X)
			for (int32 Y = PiecesOf(Next).Min.Y; Y < PiecesOf(Next).Max.Y; ++Y) Entering += Was.Contains(FIntPoint(X, Y)) ? 0 : 1;
		F.Follow(To, 24);
		int32 Torn = 0, Largest = 0, Pieces = F.Pieces().Num();
		for (const double Begin = FPlatformTime::Seconds(); F.IsMaking() && FPlatformTime::Seconds() - Begin < 60.;)
		{
			// The old ground whole until the new one is.
			Torn += F.CountDrawn().X != Blocks(24) || F.Native() != (F.Center() == To ? Next : Had) ? 1 : 0;
			F.Step();
			Largest = FMath::Max(Largest, F.Pieces().Num() - Pieces);
			Pieces = F.Pieces().Num();
			FPlatformProcess::Sleep(.001f);
		}
		int32 Changed = 0;
		for (const auto& Pair : Components())
		{
			const auto* Old = Was.Find(Pair.Key);
			Changed += Old && *Old != Pair.Value ? 1 : 0;
		}
		TestEqual(TEXT("A crossing makes the pieces that enter and no other"), F.PiecesMade() - MadeBefore, Entering);
		TestTrue(TEXT("which is a side of the square at most, or none"), Entering == 0 || Entering == PiecesOf(Next).Height());
		TestEqual(TEXT("The pieces that stay are left alone"), Changed, 0);
		TestEqual(TEXT("The ones that leave are gone"), F.Pieces().Num(), PiecesOf(Next).Area());
		TestEqual(TEXT("One shell a crossing"), F.Shells() - ShellsBefore, 1);
		TestEqual(TEXT("At every frame one whole ground is drawn: the old one, then the new one"), Torn, 0);
		TestTrue(TEXT("Within a frame's share"), Largest <= UPersonalFarTerrainSubsystem::StepBytes / PieceBytes + 1);
		TestTrue(TEXT("Drawn around the new place"), F.Center() == To && F.CountDrawn() == FIntPoint(Blocks(24), 0));
	}

	// 3. What changes without a crossing makes nothing at 24 rings: a piece shows, hides or takes the other texture.
	const FIntPoint At = Start + FIntPoint(9, 0);
	const auto Kept = Components();
	const int32 Made = F.PiecesMade(), Shells = F.Shells();
	auto Same = [&](const TCHAR* What, int32 MoreShells = 0)
	{
		const bool bIdle = !F.IsMaking();
		F.Finish();
		TestTrue(FString::Printf(TEXT("%s: no piece is made"), What), F.PiecesMade() == Made && Components().OrderIndependentCompareEqual(Kept));
		TestEqual(FString::Printf(TEXT("%s: shells made"), What), F.Shells() - Shells, MoreShells);
		if (MoreShells == 0) TestTrue(FString::Printf(TEXT("%s: done at once"), What), bIdle);
	};
	TSet<FIntPoint> Holes;
	for (int32 X = -5; X <= 5; ++X)
		for (int32 Y = -5; Y <= 5; ++Y) Holes.Add(At + FIntPoint(X, Y));
	F.Follow(At, 24, Holes);
	Same(TEXT("Landblocks loaded"));
	TestEqual(TEXT("They are left out"), F.CountDrawn().X, Blocks(24) - Blocks(5));
	TestFalse(TEXT("Not drawn where the client draws"), F.Drawn(At + FIntPoint(5, -5)).IsSet());
	TestTrue(TEXT("Drawn next to it"), F.Drawn(At + FIntPoint(6, -5)).IsSet());
	Holes.Remove(At + FIntPoint(5, 5));
	Holes.Add(At + FIntPoint(6, 0));
	F.Follow(At, 24, Holes);
	Same(TEXT("One loaded, one gone"));
	TestTrue(TEXT("Exactly these change"), F.Drawn(At + FIntPoint(5, 5)).IsSet() && !F.Drawn(At + FIntPoint(6, 0)).IsSet());
	F.SetDetail(At);
	F.Follow(At, 24);
	Same(TEXT("The detail texture arrives"));
	TestTrue(TEXT("29 by 29 landblocks have it"), F.CountDrawn() == FIntPoint(Blocks(24) - Blocks(14), Blocks(14)));
	TestTrue(TEXT("around its center"), F.Drawn(At + FIntPoint(14, 14)) == TOptional<int32>(1) && F.Drawn(At + FIntPoint(15, 14)) == TOptional<int32>(0));
	F.SetDetail(At + FIntPoint(1, 0));
	F.Follow(At, 24);
	Same(TEXT("The detail texture moves"));
	TestTrue(TEXT("and the pieces take it over there"), F.Drawn(At + FIntPoint(15, 0)) == TOptional<int32>(1) && F.Drawn(At + FIntPoint(-14, 0)) == TOptional<int32>(0));
	F.Follow(At, 24, {}, 96, 6);
	Same(TEXT("The fog rings change"));
	TestEqual(TEXT("fewer landblocks with the texture"), F.CountDrawn().Y, Blocks(6));
	F.SetDetail({});
	F.Follow(At, 24);
	Same(TEXT("The texture is switched off"));
	TestEqual(TEXT("none with it"), F.CountDrawn().Y, 0);
	F.Follow(At, 24, {}, 60);
	Same(TEXT("Far Terrain Radius"), 1);
	F.Follow(At, 16, {}, 60);
	F.Finish();
	TestTrue(TEXT("A smaller reach makes no piece and drops the ones past it"), F.PiecesMade() == Made && F.Pieces().Num() == PiecesOf(F.Native()).Area() && F.CountDrawn().X == Blocks(16));

	// 4. At 8 rings the shell has a part of the detail texture: it is made again when that comes, not when it follows a crossing.
	F.Follow(At, 0);
	F.Finish();
	int32 ShellsAt = F.Shells();
	F.SetDetail(At);
	F.Follow(At, 0);
	F.Finish();
	TestEqual(TEXT("8 rings, the texture arrives: one shell"), F.Shells() - ShellsAt, 1);
	int32 WithDetail = 0;
	for (const auto& Part : F.Shell()->GetParts()) WithDetail += PersonalFarGround::HasDetail(*Part) ? 1 : 0;
	TestTrue(TEXT("with parts that have it"), WithDetail > 0 && F.CountDrawn() == FIntPoint(0, Blocks(8)));
	ShellsAt = F.Shells();
	F.Follow(At + FIntPoint(0, 1), 0);
	F.Finish();
	F.SetDetail(At + FIntPoint(0, 1));
	F.Follow(At + FIntPoint(0, 1), 0);
	F.Finish();
	TestEqual(TEXT("8 rings, a crossing and then the texture after it: one shell"), F.Shells() - ShellsAt, 1);

	// 5. Quicker than the workers: it ends at the last place, whole, with nothing left over.
	F.SetDetail({});
	for (int32 I = 1; I <= 12; ++I)
	{
		F.Follow(At + FIntPoint(I * 3, I), 24);
		F.Step();
	}
	F.Finish();
	TestTrue(TEXT("After a quick run the last place is drawn"), F.Center() == At + FIntPoint(36, 12) && F.CountDrawn() == FIntPoint(Blocks(24), 0));
	TestEqual(TEXT("with its own pieces only"), F.Pieces().Num(), PiecesOf(F.Native()).Area());

	// 6. Hidden, as in a dungeon, and shown again.
	F.SetShown(false);
	TestTrue(TEXT("Hidden: no far terrain is visible"), F.Ground->VisibleRadius() == 0 && !F.Drawn(F.Center()).IsSet());
	F.SetShown(true);
	TestEqual(TEXT("Shown again"), F.Ground->VisibleRadius(), 96);

	// 7. By the world's own frames: a step in every one until it is done, and none after.
	const FIntPoint Last(60, 60);
	F.Follow(Last, 24);
	int32 Frames = 0, Idle = 0, Seen = F.Pieces().Num();
	while (F.IsMaking() && Frames < 2000)
	{
		// Time for the workers, so that every frame has something to take.
		FPlatformProcess::Sleep(.02f);
		++GFrameCounter;
		F.World->Tick(LEVELTICK_All, 1.f / 60.f);
		++Frames;
		if (F.Center() != Last && F.Pieces().Num() == Seen) ++Idle;
		Seen = F.Pieces().Num();
	}
	TestTrue(TEXT("The world's frames bring the ground"), F.Center() == Last && F.CountDrawn() == FIntPoint(Blocks(24), 0));
	TestTrue(TEXT("a step in each, not one every tenth of a second"), Frames < 30 && Idle <= 8);
	AddInfo(FString::Printf(TEXT("By world frames: %d, %d of them without a new piece"), Frames, Idle));
	return !HasAnyErrors();
}

/** Pictures: the pieces and the shell look as the same ground in one mesh, drawn as the client's own terrain is (a procedural mesh). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarGroundPictureTest, "ACE.Personal.FarTerrain.PiecesPicture", PersonalFarGroundTests::Flags)
bool FPersonalFarGroundPictureTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarGroundTests;
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer; skipped"));
		return true;
	}
	const PersonalFarTerrainBake::FBakePtr Real = PersonalFarTerrainBake::LoadOrBuildAsync(ACETestDatDirectory()).Get();
	const PersonalFarTerrainBake::FBakePtr Bake = Real ? Real : MakeBake();
	const FIntPoint Center = Real ? FIntPoint(0xD9, 0x24) : FIntPoint(101, 77);
	FAccess F(Bake);
	if (!TestNotNull(TEXT("The far terrain's components and materials"), F.Ground)) return false;
	auto* Holder = F.World->SpawnActor<AActor>();
	auto* Whole = NewObject<UProceduralMeshComponent>(Holder);
	Holder->SetRootComponent(Whole);
	Whole->bNeverDistanceCull = true;
	Whole->SetCastShadow(false);
	Whole->bUseAsOccluder = false;
	Whole->RegisterComponent();
	auto* Sun = NewObject<UDirectionalLightComponent>(Holder);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetCastShadows(false);
	Sun->RegisterComponent();
	Sun->SetWorldRotation(FRotator(-40., 40., 0.));
	auto* Target = NewObject<UTextureRenderTarget2D>(Holder);
	Target->InitCustomFormat(1280, 720, PF_B8G8R8A8, false);
	auto* Capture = NewObject<USceneCaptureComponent2D>(Holder);
	Capture->TextureTarget = Target;
	Capture->FOVAngle = 90.f;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ShowFlags.SetEyeAdaptation(false);
	Capture->ShowFlags.SetAntiAliasing(false);
	Capture->RegisterComponent();
	auto Shoot = [&](float Yaw)
	{
		const FIntPoint Cell = Center * Cells + FIntPoint(4, 4);
		const FVector Eye = FACEPosition::AceVectorToUnreal(FVector(Cell.X * 24., Cell.Y * 24., Bake->HeightAt(Cell.X, Cell.Y) + 120.), FAccess::WorldScale);
		Capture->SetWorldLocationAndRotation(Eye, FRotator(-6., Yaw, 0.));
		for (int32 I = 0; I < 3; ++I)
		{
			++GFrameCounter;
			F.World->SendAllEndOfFrameUpdates();
			Capture->CaptureScene();
#if WITH_EDITOR
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
			FlushRenderingCommands();
		}
		TArray<FColor> Pixels;
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
		return Pixels;
	};
	auto Differ = [](const TArray<FColor>& A, const TArray<FColor>& B)
	{
		int32 Count = 0;
		for (int32 I = 0; I < FMath::Min(A.Num(), B.Num()); ++I) Count += FMath::Max3(FMath::Abs(A[I].R - B[I].R), FMath::Abs(A[I].G - B[I].G), FMath::Abs(A[I].B - B[I].B)) > 8 ? 1 : 0;
		return A.Num() == B.Num() ? Count : MAX_int32;
	};
	for (const int32 Rings : {8, 24})
	{
		FPersonalFarTerrainMesh One;
		PersonalFarTerrainMesh::Build(*Bake, Center, 96, {}, FAccess::HoleRadius, FAccess::WorldScale, One, nullptr, Rings);
		Holder->SetActorLocation(PersonalFarTerrainMesh::Origin(Center, FAccess::WorldScale) - FVector(0, 0, 1));
		Whole->CreateMeshSection_LinearColor(0, One.Vertices, One.Triangles, One.Normals, One.UVs, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		Whole->SetMaterial(0, F.Material(0));
		// The procedural mesh keeps texture coordinates in 16 bits, up to a texel off in the color map; the pieces have them in full.
		FPersonalFarTerrainMesh Rounded = One;
		for (FVector2D& UV : Rounded.UVs) UV = FVector2D(FFloat16(float(UV.X)).GetFloat(), FFloat16(float(UV.Y)).GetFloat());
		for (const float Yaw : {20.f, 200.f})
		{
			Whole->SetVisibility(false);
			F.SetShown(false);
			const TArray<FColor> Nothing = Shoot(Yaw);
			Whole->SetVisibility(true);
			const TArray<FColor> Procedural = Shoot(Yaw);
			Whole->SetVisibility(false);
			F.Draw(Rounded, 96);
			const TArray<FColor> AsRounded = Shoot(Yaw);
			F.Draw(One, 96);
			const TArray<FColor> AsOne = Shoot(Yaw);
			F.Follow(Center, Rings);
			F.Finish();
			const TArray<FColor> AsPieces = Shoot(Yaw);
			const int32 Land = Differ(AsOne, Nothing), Kind = Differ(Procedural, AsRounded), Off = Differ(AsOne, AsPieces);
			TestTrue(TEXT("The ground fills much of the picture"), Land > AsOne.Num() / 4);
			TestTrue(TEXT("The component draws a mesh as the client's own terrain is drawn"), Kind < AsOne.Num() / 20000);
			TestTrue(TEXT("The pieces and the shell look as one mesh"), Off < AsOne.Num() / 20000);
			AddInfo(FString::Printf(TEXT("%d rings, %.0f degrees: of %d pixels %d differ from the procedural mesh with its coordinates, %d with full ones; %d between pieces and one mesh; %d show ground"),
				Rings, Yaw, AsOne.Num(), Kind, Differ(Procedural, AsOne), Off, Land));
		}
	}
	return !HasAnyErrors();
}
#endif
