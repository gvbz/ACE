#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIFilePicker.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsSave.h"
#include "Personal/PersonalFarTerrain.h"
#include "Personal/PersonalSkyHorizon.h"
#include "Sky/ACELegionsSky.h"
#include "ACECameraSettings.h"
#include "ACEClientSubsystem.h"
#include "ACEDesktopDisplay.h"
#include "ACEPlayerController.h"
#include "ACERuntimeOptions.h"
#include "ACEScreenshotSettings.h"
#include "Algo/Find.h"
#include "Async/Async.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalUISettingsConfig
{
namespace
{
	struct FConfigState
	{
		const FEnv* TestEnv = nullptr;
		/** The Legions field's text (a path for Import, no option). */
		FString Legions;
		bool bImporting = false;
		/** Interface v179 fixes: the import's status line, and the import's flags as RefreshArtwork read them. */
		FString Status;
		bool bFlagsRead = false;
		bool bSky = false, bEnvironment = false, bCards = false, bDerethTrees = false, bGroundDetail = false, bBoulders = false;
		uint32 LayoutRevision = 0;
	};

	FConfigState& CState()
	{
		static FConfigState S;
		return S;
	}

	/** UI fixes: grows with every change made through the page (Revision). */
	uint32 GRevision = 0;

	/** Fixes after build 1: grows when what is in effect may have changed outside the page (LiveRevision). */
	uint32 GLiveRevision = 0;

	/** Fixes after build 1: listens once to the console variables every outside change of a Config option sets. */
	void ListenToLiveChanges()
	{
		static bool bListening = false;
		if (bListening)
		{
			return;
		}
		bListening = true;
		static const TCHAR* const Names[] = {
			// ACERuntimeOptions::Apply sets these on every call (the console's commands and retail's page end in it).
			TEXT("r.TonemapperGamma"), TEXT("ace.Display.Brightness"), TEXT("ace.Display.Contrast"), TEXT("r.MaxAnisotropy"), TEXT("ace.FXLightBudget"),
			// The engine's own settings (UGameUserSettings): the qualities, VSync, the frame limit, the size and the window mode.
			TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.PostProcessQuality"),
			TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"),
			TEXT("r.VSync"), TEXT("t.MaxFPS"), TEXT("r.SetRes"), TEXT("r.FullScreenMode")};
		for (const TCHAR* Name : Names)
		{
			if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
			{
				Var->OnChangedDelegate().AddLambda([](IConsoleVariable*) { ++GLiveRevision; });
			}
		}
	}

	void CLog(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings Config %s"), *Line);
	}

	const TCHAR* QualityKeys[] = {TEXT("TextureQuality"), TEXT("ViewDistanceQuality"), TEXT("ShadowQuality"), TEXT("VisualEffectQuality"),
		TEXT("PostProcessingQuality"), TEXT("AntiAliasingQuality"), TEXT("FoliageQuality"), TEXT("ShadingQuality")};

	/** The keys of the engine's own settings (UGameUserSettings), not presentation options. */
	bool IsEngineKey(const FString& Key)
	{
		return Key == TEXT("Display") || Key == TEXT("VSync") || Key == TEXT("GraphicsQuality")
			|| Algo::FindByPredicate(QualityKeys, [&Key](const TCHAR* K) { return Key == K; }) != nullptr;
	}

	AACEPlayerController* ConfigPC()
	{
		return Cast<AACEPlayerController>(PersonalUISettings::PlayerController());
	}

	FString ResolutionText(FIntPoint R)
	{
		return FString::Printf(TEXT("%d \u00D7 %d"), R.X, R.Y);
	}

	FIntPoint ParseResolution(const FString& Text, FIntPoint Fallback)
	{
		FString X, Y;
		const FString Plain = Text.Replace(TEXT("\u00D7"), TEXT("x"));
		return Plain.Split(TEXT(" x "), &X, &Y) ? FIntPoint(FCString::Atoi(*X), FCString::Atoi(*Y)) : Fallback;
	}

	const FEnv& LiveEnv()
	{
		static FEnv E = []
		{
			FEnv Out;
			Out.EngineValue = [](const FString& Key) -> float
			{
				const UGameUserSettings* S = UGameUserSettings::GetGameUserSettings();
				if (!S)
				{
					return 0.f;
				}
				if (Key == TEXT("Display")) return float(int32(S->GetFullscreenMode()));
				if (Key == TEXT("VSync")) return S->IsVSyncEnabled() ? 1.f : 0.f;
				if (Key == TEXT("GraphicsQuality")) { const int32 Q = S->GetOverallScalabilityLevel(); return float(Q >= 0 ? Q : 5); }
				const int32 Levels[] = {S->GetTextureQuality(), S->GetViewDistanceQuality(), S->GetShadowQuality(), S->GetVisualEffectQuality(),
					S->GetPostProcessingQuality(), S->GetAntiAliasingQuality(), S->GetFoliageQuality(), S->GetShadingQuality()};
				for (int32 I = 0; I < 8; ++I)
				{
					if (Key == QualityKeys[I]) return float(Levels[I]);
				}
				return 0.f;
			};
			Out.EngineText = [](const FString& Key) -> FString
			{
				const UGameUserSettings* S = UGameUserSettings::GetGameUserSettings();
				if (!S)
				{
					return FString();
				}
				if (Key == TEXT("Resolution")) return ResolutionText(S->GetScreenResolution());
				if (Key == TEXT("FrameLimit")) { const int32 F = FMath::RoundToInt(S->GetFrameRateLimit()); return F > 0 ? FString::FromInt(F) : FString(TEXT("Unlimited")); }
				return FString();
			};
			Out.SetEngine = [](const FString& Key, float V, const FString& T)
			{
				// As UACEVideoSettingsWidget::ApplyVideo, one setting at a time.
				UGameUserSettings* S = UGameUserSettings::GetGameUserSettings();
				if (!S)
				{
					return;
				}
				S->ValidateSettings();
				if (Key == TEXT("Display") || Key == TEXT("Resolution"))
				{
					// The Keep/Revert prompt comes with a change of size or display, as from retail's page.
					AACEPlayerController* Controller = ConfigPC();
					const FIntPoint Current = S->GetScreenResolution();
					const EWindowMode::Type CurrentMode = S->GetFullscreenMode();
					const EWindowMode::Type Mode = Key == TEXT("Display") ? EWindowMode::Type(FMath::Clamp(FMath::RoundToInt(V), 0, 2)) : CurrentMode;
					FIntPoint Requested = Key == TEXT("Resolution") ? ParseResolution(T, Current) : Current;
					Requested = FACEDesktopDisplay::ResolveResolution(CurrentMode, Mode, Requested, FACEDesktopDisplay::GetMonitorResolution(Controller), Requested != Current);
					if (Mode != CurrentMode || Requested != Current)
					{
						FACEDesktopDisplay::ApplyModeChange(Controller, Mode, Requested);
					}
					return;
				}
				const int32 Level = FMath::RoundToInt(V);
				if (Key == TEXT("GraphicsQuality"))
				{
					// The widget's ChangeQuality: a preset sets the eight groups; Custom leaves them.
					if (Level >= 5)
					{
						return;
					}
					S->SetOverallScalabilityLevel(Level);
				}
				else if (Key == QualityKeys[0]) S->SetTextureQuality(Level);
				else if (Key == QualityKeys[1]) S->SetViewDistanceQuality(Level);
				else if (Key == QualityKeys[2]) S->SetShadowQuality(Level);
				else if (Key == QualityKeys[3]) S->SetVisualEffectQuality(Level);
				else if (Key == QualityKeys[4]) S->SetPostProcessingQuality(Level);
				else if (Key == QualityKeys[5]) S->SetAntiAliasingQuality(Level);
				else if (Key == QualityKeys[6]) S->SetFoliageQuality(Level);
				else if (Key == QualityKeys[7]) S->SetShadingQuality(Level);
				else if (Key == TEXT("FrameLimit")) S->SetFrameRateLimit(FCString::Atof(*T));
				else if (Key == TEXT("VSync")) S->SetVSyncEnabled(V > .5f);
				S->ApplyNonResolutionSettings();
			};
			Out.SendOption = [](int32 Option, bool bOn)
			{
				if (UACEClientSubsystem* C = PersonalUISettings::Client())
				{
					C->SendSetSingleCharacterOption(Option, bOn);
				}
				else
				{
					ACECameraSettings::SetUseMouseTurning(bOn);
				}
			};
			Out.ResetRetail = [] { FPersonalNewInterface::ResetRetailConfig(PersonalUISettings::RetailBinder()); };
			return Out;
		}();
		return E;
	}

	const FEnv& CEnv()
	{
		return CState().TestEnv ? *CState().TestEnv : LiveEnv();
	}

	const TCHAR* const ArtworkKeys[] = {TEXT("LegionsGround"), TEXT("LegionsGrass"), TEXT("LegionsGroundCover"), TEXT("LegionsBoulders"), TEXT("LegionsTrees")};
	const TCHAR* const DayColorsKey = TEXT("LegionsAC1DayColors");

	/** The imported sky is in use (his RefreshLegionsOptions: LegionsSky's box available and ticked). A test env counts as imported. */
	bool IsImportedSkyOn()
	{
		return (CState().TestEnv || ACELegionsSky::HasCache()) && ACERuntimeOptions::Get(TEXT("LegionsSky")) > .5f;
	}

	void SetStatus(const FString& Text)
	{
		if (CState().Status != Text)
		{
			CState().Status = Text;
			++CState().LayoutRevision;
		}
		++GRevision;
	}

	/** The import's flags (ACELegionsSky::HasCache, or the test env's), read again; true when an availability changed. */
	bool ReadFlags()
	{
		FConfigState& S = CState();
		bool Environment = false, Cards = false, DerethTrees = false, GroundDetail = false, Boulders = false;
		bool bSky = false;
		if (S.TestEnv)
		{
			bSky = S.TestEnv->LegionsCache && S.TestEnv->LegionsCache(Environment, Cards, DerethTrees, GroundDetail, Boulders);
		}
		else
		{
			bSky = ACELegionsSky::HasCache(nullptr, &Environment, &Cards, &DerethTrees, &GroundDetail, &Boulders);
		}
		const bool bChanged = !S.bFlagsRead || S.bSky != bSky || S.bEnvironment != Environment || S.bCards != Cards || S.bBoulders != Boulders;
		S.bFlagsRead = true;
		S.bSky = bSky;
		S.bEnvironment = Environment;
		S.bCards = Cards;
		S.bDerethTrees = DerethTrees;
		S.bGroundDetail = GroundDetail;
		S.bBoulders = Boulders;
		if (bChanged)
		{
			++S.LayoutRevision;
		}
		return bChanged;
	}

	FRow Heading(const TCHAR* Label, int32 Column)
	{
		FRow R;
		R.Kind = EKind::Heading;
		R.Key = Label;
		R.Label = Label;
		R.RetailLabel = Label;
		R.Column = Column;
		return R;
	}

	FRow Option(EKind Kind, const TCHAR* Key, int32 Column, const TCHAR* Label = nullptr, float Step = 0.f)
	{
		FRow R;
		R.Kind = Kind;
		R.Key = Key;
		R.Column = Column;
		R.Step = Step;
		for (const ACERuntimeOptions::FOption& O : ACERuntimeOptions::Values)
		{
			if (FCString::Strcmp(O.Key, Key) == 0)
			{
				R.Min = O.Min;
				R.Max = O.Max;
				R.RetailLabel = O.Label;
			}
		}
		if (Label)
		{
			R.RetailLabel = Label;
		}
		R.Label = PersonalUISettings::TitleCase(R.RetailLabel);
		return R;
	}

	FRow Choice(const TCHAR* Key, int32 Column, const TCHAR* Label, TArray<FString> Options)
	{
		FRow R = Option(EKind::Select, Key, Column, Label);
		R.Options = MoveTemp(Options);
		return R;
	}

	TArray<FString> Levels()
	{
		return {TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic")};
	}

	TArray<FString> Percents(int32 From, int32 To)
	{
		TArray<FString> Out;
		for (int32 P = From; P <= To; P += 25)
		{
			Out.Add(FString::Printf(TEXT("%d%%"), P));
		}
		return Out;
	}

}

const TArray<FRow>& Rows()
{
	static const TArray<FRow> List = []
	{
		// The client's Config page (UACEVideoSettingsWidget::RebuildWidget), its Interface group left out.
		TArray<FRow> L;
		L.Add(Heading(TEXT("Sound Options"), 0));
		L.Add(Option(EKind::Slider, TEXT("MasterVolume"), 0, nullptr, .01f));
		L.Add(Option(EKind::Slider, TEXT("EffectsVolume"), 0, nullptr, .01f));
		L.Add(Option(EKind::Slider, TEXT("AmbientVolume"), 0, nullptr, .01f));
		L.Add(Option(EKind::Check, TEXT("BackgroundAudio"), 0, TEXT("Play Audio in Background")));
		L.Add(Heading(TEXT("Camera Options"), 0));
		L.Add(Option(EKind::Slider, TEXT("CameraStiffness"), 0, nullptr, .01f));
		L.Add(Option(EKind::Slider, TEXT("CameraAdjustment"), 0, nullptr, .01f));
		L.Add(Option(EKind::Slider, TEXT("PersonalCameraHeight"), 0, nullptr, .01f));
		L.Add(Option(EKind::Slider, TEXT("FieldOfViewDegrees"), 0, nullptr, 1.f));
		L.Add(Option(EKind::Check, TEXT("PersonalCameraSave"), 0));
		L.Add(Option(EKind::Check, TEXT("PersonalCameraFree"), 0));
		L.Add(Option(EKind::Check, TEXT("CameraAlignToSlope"), 0, TEXT("Align camera to slope")));
		L.Add(Heading(TEXT("Graphics Options"), 1));
		// HUD sizes side item (2026-11-29): Desktop UI Scale is not shown here (the new interface has Interface Scale); retail's own Config
		// page keeps it, and its value is left as it is (not read, applied or reset by this page).
		L.Add(Option(EKind::Check, TEXT("ConstrainUIWindows"), 1, TEXT("Keep UI windows on screen")));
		{
			FRow Cursor = Option(EKind::Slider, TEXT("CursorScale"), 1, TEXT("Cursor size"), .25f);
			L.Add(Cursor);
		}
		L.Add(Option(EKind::Check, TEXT("ObjectGlow"), 1, TEXT("Custom object highlighting")));
		L.Add(Option(EKind::Check, TEXT("UniformDungeonLighting"), 1, TEXT("Uniform dungeon lighting")));
		{
			// Thwargle's Lumen option (v184), after Uniform Dungeon Lighting as on his page; shown only where his page shows it (IsShown).
			FRow Lumen = Option(EKind::Check, TEXT("DesktopLumenGI"), 1);
			Lumen.Label = TEXT("Lumen Indirect Lighting (Experimental)");
			L.Add(Lumen);
		}
		L.Add(Option(EKind::Check, TEXT("LegionsSky"), 1, TEXT("Use imported AC2 sky")));
		{
			FRow Legions;
			Legions.Kind = EKind::Legions;
			Legions.Key = TEXT("LegionsDatPath");
			Legions.Label = TEXT("AC2 Folder or portal.dat");
			Legions.RetailLabel = TEXT("AC2 folder or portal.dat");
			Legions.Column = 1;
			L.Add(Legions);
			// Interface v179 fixes (gvbz, 2026-12-10): his import status line, then his five artwork options in his order.
			FRow Status;
			Status.Kind = EKind::Status;
			Status.Key = TEXT("LegionsStatus");
			Status.Column = 1;
			L.Add(Status);
			// Thwargle's AC1 daytime sky colors (v184): first of his sky toggles after Use Imported AC2 Sky, as on his page; available
			// while the imported sky is on.
			FRow DayColors = Option(EKind::Check, DayColorsKey, 1);
			DayColors.Label = TEXT("Use AC1 Daytime Sky Colors");
			L.Add(DayColors);
			for (const TCHAR* Key : ArtworkKeys)
			{
				L.Add(Option(EKind::Check, Key, 1));
			}
		}
		L.Add(Option(EKind::Check, TEXT("PersonalFogColor"), 1));
		L.Add(Option(EKind::Slider, TEXT("PersonalFogColorSaturation"), 1, nullptr, .05f));
		L.Add(Option(EKind::Check, TEXT("ShowFrameRate"), 1, TEXT("Show FPS overlay")));
		L.Add(Option(EKind::Check, TEXT("PersonalFarTerrain"), 1));
		L.Add(Option(EKind::Slider, TEXT("PersonalFarTerrainRadius"), 1, nullptr, 1.f));
		L.Add(Option(EKind::Check, TEXT("PersonalFarScenery"), 1));
		L.Add(Option(EKind::Slider, TEXT("PersonalFarSceneryRadius"), 1, nullptr, 1.f));
		L.Add(Option(EKind::Slider, TEXT("PersonalMaxFogDistance"), 1, nullptr, 1.f));
		L.Add(Option(EKind::Check, TEXT("PersonalFarSceneryFog"), 1));
		L.Add(Option(EKind::Check, TEXT("PersonalFarWindows"), 1));
		L.Add(Option(EKind::Check, TEXT("PersonalFarTerrainTextures"), 1));
		L.Add(Option(EKind::Check, TEXT("PersonalSkyHorizon"), 1));
		L.Add(Option(EKind::Check, TEXT("PersonalTerrainShadows"), 1));
		L.Add(Option(EKind::Check, TEXT("PersonalFixedShadows"), 1));
		L.Add(Option(EKind::Check, TEXT("PersonalSkyVisibility"), 1));
		L.Add(Option(EKind::Check, TEXT("PersonalFarLights"), 1));
		L.Add(Choice(TEXT("Resolution"), 1, TEXT("Resolution"), {}));
		L.Add(Choice(TEXT("Display"), 1, TEXT("Display"), {TEXT("Fullscreen"), TEXT("Borderless"), TEXT("Windowed")}));
		L.Add(Choice(TEXT("FrameLimit"), 1, TEXT("Frame limit"), {TEXT("Unlimited"), TEXT("30"), TEXT("60"), TEXT("120"), TEXT("144"), TEXT("240")}));
		L.Add(Option(EKind::Check, TEXT("VSync"), 1, TEXT("Sync with Refresh Rate")));
		L.Add(Option(EKind::Slider, TEXT("ScreenBrightness"), 1, nullptr, .01f));
		L.Add(Option(EKind::Slider, TEXT("Contrast"), 1, nullptr, .01f));
		L.Add(Heading(TEXT("Rendering Quality Options"), 0));
		{
			TArray<FString> Quality = Levels();
			Quality.Add(TEXT("Custom"));
			L.Add(Choice(TEXT("GraphicsQuality"), 0, TEXT("Graphics quality"), Quality));
		}
		const TCHAR* QualityLabels[] = {TEXT("Texture Detail"), TEXT("Landscape Draw Distance"), TEXT("Shadows"), TEXT("Effects"), TEXT("Post Processing"),
			TEXT("Anti-Aliasing"), TEXT("Foliage"), TEXT("Shading")};
		for (int32 I = 0; I < 8; ++I)
		{
			L.Add(Choice(QualityKeys[I], 0, QualityLabels[I], I == 2 ? TArray<FString>{TEXT("Off"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Cinematic")} : Levels()));
		}
		L.Add(Choice(TEXT("DynamicLightingQuality"), 0, TEXT("Dynamic lights"), {TEXT("Off"), TEXT("Low"), TEXT("Full")}));
		L.Add(Option(EKind::Slider, TEXT("EffectLightLimit"), 0, TEXT("Effect light limit"), 1.f));
		L.Add(Choice(TEXT("Anisotropy"), 0, TEXT("Texture Filtering"), {TEXT("1x"), TEXT("2x"), TEXT("4x"), TEXT("8x"), TEXT("16x")}));
		L.Add(Heading(TEXT("Input Options"), 0));
		L.Add(Option(EKind::Check, TEXT("ClassicMovement"), 0, TEXT("Classic movement")));
		L.Add(Option(EKind::Check, TEXT("StationaryMissileAttacks"), 0, TEXT("Stand still to shoot")));
		// The client's labels say "(horizontal look)" and "(vertical look)"; the reference's rows are Invert Mouse X and Invert Mouse Y.
		{
			FRow X = Option(EKind::Check, TEXT("InvertMouseX"), 0, TEXT("Invert mouse X (horizontal look)"));
			X.Label = TEXT("Invert Mouse X");
			L.Add(X);
			FRow Y = Option(EKind::Check, TEXT("InvertMouseY"), 0, TEXT("Invert mouse Y (vertical look)"));
			Y.Label = TEXT("Invert Mouse Y");
			L.Add(Y);
		}
		L.Add(Option(EKind::Check, TEXT("ToggleMouseLook"), 0, TEXT("Toggle mouse look with right-click")));
		{
			FRow Speed = Option(EKind::Slider, TEXT("MouseTurnSpeed"), 0, TEXT("Mouse Turn Speed"), .05f);
			Speed.Min = ACECameraSettings::MinMouseTurnSpeed;
			Speed.Max = ACECameraSettings::MaxMouseTurnSpeed;
			L.Add(Speed);
		}
		L.Add(Option(EKind::Check, TEXT("UseMouseTurning"), 0, TEXT("Use mouse turning")));
		L.Add(Heading(TEXT("User Interface Options"), 1));
		L.Add(Choice(TEXT("ChatFontFace"), 1, TEXT("Chat Font"), {TEXT("Arial"), TEXT("Courier New"), TEXT("Palatino Linotype"), TEXT("Tahoma"), TEXT("Times New Roman")}));
		L.Add(Choice(TEXT("ChatFontSize"), 1, TEXT("Chat Font Size"), {TEXT("Tiny"), TEXT("Small"), TEXT("Medium"), TEXT("Large"), TEXT("Extra Large")}));
		L.Add(Choice(TEXT("PluginTextScale"), 1, TEXT("Lua Plugin Text Scale"), Percents(75, 200)));
		L.Add(Heading(TEXT("Screenshots"), 1));
		{
			FRow Shots;
			Shots.Kind = EKind::Screenshots;
			Shots.Key = TEXT("ScreenshotDirectory");
			Shots.Label = TEXT("Save Screenshots To");
			Shots.RetailLabel = TEXT("Save screenshots to:");
			Shots.Column = 1;
			L.Add(Shots);
		}
		return L;
	}();
	return List;
}

const FRow* FindRow(const FString& Key)
{
	return Rows().FindByPredicate([&Key](const FRow& R) { return R.Key == Key; });
}

bool OnGamePlay(const FRow& Row)
{
	static const TSet<FString> Keys = []
	{
		TSet<FString> Out;
		bool bIn = false;
		for (const FRow& R : Rows())
		{
			if (R.Kind == EKind::Heading)
			{
				bIn = R.Key == TEXT("User Interface Options");
			}
			if (bIn)
			{
				Out.Add(R.Key);
			}
		}
		return Out;
	}();
	return Keys.Contains(Row.Key);
}

float Value(const FString& Key)
{
	if (IsEngineKey(Key))
	{
		return CEnv().EngineValue ? CEnv().EngineValue(Key) : 0.f;
	}
	if (Key == TEXT("BackgroundAudio")) return ACERuntimeOptions::Get(TEXT("ActiveSoundOnly")) <= .5f ? 1.f : 0.f;
	if (Key == TEXT("InvertMouseX")) return ACECameraSettings::GetInvertMouseX() ? 1.f : 0.f;
	if (Key == TEXT("InvertMouseY")) return ACECameraSettings::GetInvertMouseY() ? 1.f : 0.f;
	if (Key == TEXT("ToggleMouseLook")) return ACECameraSettings::GetToggleMouseLook() ? 1.f : 0.f;
	if (Key == TEXT("MouseTurnSpeed")) return ACECameraSettings::GetMouseTurnSpeed();
	if (Key == TEXT("UseMouseTurning")) return ACECameraSettings::GetUseMouseTurning() ? 1.f : 0.f;
	if (Key == PersonalFarTerrain::OptionKey) return PersonalFarTerrain::IsOn() ? 1.f : 0.f;
	if (Key == TEXT("LegionsSky")) return ACELegionsSky::HasCache() && ACERuntimeOptions::LegionsSky() ? 1.f : 0.f;
	if (IsArtworkKey(Key)) return IsArtworkAvailable(Key) && ACERuntimeOptions::Get(*Key) > .5f ? 1.f : 0.f;
	if (Key == DayColorsKey) return IsImportedSkyOn() && ACERuntimeOptions::Get(DayColorsKey) > .5f ? 1.f : 0.f;
	if (Key == TEXT("DesktopUIScale")) return float(FMath::RoundToInt((ACERuntimeOptions::Get(TEXT("DesktopUIScale")) - 1.f) * 4.f));
	if (Key == TEXT("PluginTextScale")) return float(FMath::RoundToInt((ACERuntimeOptions::Get(TEXT("PluginTextScale")) - .75f) * 4.f));
	if (Key == TEXT("Anisotropy")) return float(FMath::Clamp(FMath::FloorLog2(FMath::Max(1, FMath::RoundToInt(ACERuntimeOptions::Get(TEXT("Anisotropy"))))), 0, 4));
	if (Key == TEXT("ChatFontFace") || Key == TEXT("ChatFontSize") || Key == TEXT("DynamicLightingQuality")) return float(FMath::RoundToInt(ACERuntimeOptions::Get(*Key)));
	const FRow* R = FindRow(Key);
	const float V = ACERuntimeOptions::Get(*Key);
	return R && R->Kind == EKind::Check ? (V > .5f ? 1.f : 0.f) : V;
}

FString Text(const FString& Key)
{
	if (Key == TEXT("LegionsDatPath")) return CState().Legions;
	if (Key == TEXT("ScreenshotDirectory")) return ACEScreenshotSettings::GetDirectory();
	return CEnv().EngineText ? CEnv().EngineText(Key) : FString();
}

uint32 Revision()
{
	return GRevision;
}

uint32 LiveRevision()
{
	ListenToLiveChanges();
	return GLiveRevision;
}

void NoteLiveChanged()
{
	++GLiveRevision;
}

bool IsSlow(const FRow& Row)
{
	// Each of these builds the far terrain's mesh again (or loads its objects) when its value changes (PersonalFarTerrainSubsystem).
	return Row.Kind == EKind::Slider && (Row.Key == TEXT("PersonalFarTerrainRadius") || Row.Key == TEXT("PersonalFarSceneryRadius")
		|| Row.Key == TEXT("PersonalMaxFogDistance"));
}

void SetValue(const FString& Key, float V, bool bFinal)
{
	const FRow* R = FindRow(Key);
	if (!FMath::IsFinite(V) || (R && (R->Key == TEXT("LegionsSky") || IsArtworkKey(R->Key) || R->Key == DayColorsKey) && !IsEnabled(*R)))
	{
		return;
	}
	PersonalUISettingsSave::FHold Hold(TEXT("Config"));
	++GRevision;
	const bool bHadHorizon = PersonalSkyHorizon::IsEnabled();
	bool bPresentation = false;
	if (IsEngineKey(Key))
	{
		if (CEnv().SetEngine)
		{
			CEnv().SetEngine(Key, V, FString());
		}
	}
	else if (Key == TEXT("BackgroundAudio"))
	{
		ACERuntimeOptions::Set(TEXT("ActiveSoundOnly"), V > .5f ? 0.f : 1.f);
		bPresentation = true;
	}
	else if (Key == TEXT("InvertMouseX")) ACECameraSettings::SetMouseInversion(V > .5f, ACECameraSettings::GetInvertMouseY());
	else if (Key == TEXT("InvertMouseY")) ACECameraSettings::SetMouseInversion(ACECameraSettings::GetInvertMouseX(), V > .5f);
	else if (Key == TEXT("ToggleMouseLook")) ACECameraSettings::SetToggleMouseLook(V > .5f);
	else if (Key == TEXT("MouseTurnSpeed")) ACECameraSettings::SetMouseTurnSpeed(V);
	else if (Key == TEXT("UseMouseTurning"))
	{
		// The client's own path (the ini, and the option's message as the widget sends it).
		if ((V > .5f) != ACECameraSettings::GetUseMouseTurning() && CEnv().SendOption)
		{
			CEnv().SendOption(0x31, V > .5f);
		}
	}
	else
	{
		float Stored = V;
		if (Key == TEXT("PluginTextScale")) Stored = .75f + FMath::RoundToFloat(V) * .25f;
		else if (Key == TEXT("Anisotropy")) Stored = float(1 << FMath::Clamp(FMath::RoundToInt(V), 0, 4));
		else if (R && R->Kind == EKind::Check) Stored = V > .5f ? 1.f : 0.f;
		ACERuntimeOptions::Set(*Key, Stored);
		bPresentation = true;
		if (!bFinal)
		{
			// A step of a drag: only the console variables ACERuntimeOptions::Apply would set for this option (the other options are
			// read where they are used, at once).
			const TCHAR* Var = Key == TEXT("ScreenBrightness") ? TEXT("ace.Display.Brightness") : Key == TEXT("Contrast") ? TEXT("ace.Display.Contrast")
				: Key == TEXT("EffectLightLimit") ? TEXT("ace.FXLightBudget") : nullptr;
			if (IConsoleVariable* C = Var ? IConsoleManager::Get().FindConsoleVariable(Var) : nullptr)
			{
				if (Key == TEXT("EffectLightLimit"))
				{
					C->Set(FMath::RoundToInt(ACERuntimeOptions::Get(*Key)), ECVF_SetByGameSetting);
				}
				else
				{
					C->Set(ACERuntimeOptions::Get(*Key), ECVF_SetByGameSetting);
				}
			}
		}
	}
	if (!bFinal)
	{
		return;
	}
	if (bPresentation)
	{
		ACERuntimeOptions::Apply();
		if (bHadHorizon != PersonalSkyHorizon::IsEnabled() && !CState().TestEnv)
		{
			PersonalSkyHorizon::RebuildSky();
		}
	}
	// The retail widget shows the same values (ResetVideo).
	if (CEnv().ResetRetail)
	{
		CEnv().ResetRetail();
	}
	if (IsArtworkKey(Key) || Key == DayColorsKey)
	{
		// His ChangeLegionsEnvironment: the option set and applied (above), and his line.
		SetStatus(TEXT("Outdoor artwork updated."));
	}
	CLog(FString::Printf(TEXT("%s %s"), *Key, R && R->Kind == EKind::Slider ? *ValueText(*R, Value(Key)) : *FString::SanitizeFloat(Value(Key))));
}

void SetText(const FString& Key, const FString& V)
{
	if (Key == TEXT("LegionsDatPath"))
	{
		CState().Legions = V;
		++GRevision;
		return;
	}
	PersonalUISettingsSave::FHold Hold(TEXT("Config"));
	++GRevision;
	if (Key == TEXT("ScreenshotDirectory"))
	{
		if (V != ACEScreenshotSettings::GetDirectory())
		{
			ACEScreenshotSettings::SetDirectory(V);
		}
	}
	else if (CEnv().SetEngine && V != Text(Key))
	{
		CEnv().SetEngine(Key, 0.f, V);
	}
	if (CEnv().ResetRetail)
	{
		CEnv().ResetRetail();
	}
	CLog(FString::Printf(TEXT("%s %s"), *Key, *V));
}

TArray<FString> OptionsOf(const FRow& Row)
{
	if (Row.Key == TEXT("Resolution"))
	{
		TArray<FString> Out;
		const EWindowMode::Type Mode = EWindowMode::Type(FMath::Clamp(FMath::RoundToInt(Value(TEXT("Display"))), 0, 2));
		if (!CState().TestEnv)
		{
			for (const FIntPoint& Size : FACEDesktopDisplay::GetAvailableResolutions(ConfigPC(), Mode))
			{
				Out.Add(ResolutionText(Size));
			}
		}
		Out.AddUnique(Text(TEXT("Resolution")));
		return Out;
	}
	if (Row.Key == TEXT("FrameLimit"))
	{
		TArray<FString> Out = Row.Options;
		Out.AddUnique(Text(TEXT("FrameLimit")));
		return Out;
	}
	return Row.Options;
}

int32 SelectedIndex(const FRow& Row)
{
	if (Row.Key == TEXT("Resolution") || Row.Key == TEXT("FrameLimit"))
	{
		return FMath::Max(0, OptionsOf(Row).IndexOfByKey(Text(Row.Key)));
	}
	return FMath::Clamp(FMath::RoundToInt(Value(Row.Key)), 0, FMath::Max(0, Row.Options.Num() - 1));
}

void Select(const FRow& Row, int32 Index)
{
	const TArray<FString> Options = OptionsOf(Row);
	if (!Options.IsValidIndex(Index))
	{
		return;
	}
	if (Row.Key == TEXT("Resolution") || Row.Key == TEXT("FrameLimit"))
	{
		SetText(Row.Key, Options[Index]);
	}
	else
	{
		SetValue(Row.Key, float(Index));
	}
}

FString ValueText(const FRow& Row, float V)
{
	const FString& K = Row.Key;
	if (K.EndsWith(TEXT("Volume")) || K == TEXT("CursorScale") || K == TEXT("ScreenBrightness") || K == TEXT("Contrast"))
	{
		return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.f));
	}
	if (K == TEXT("FieldOfViewDegrees")) return FString::Printf(TEXT("%d degrees"), FMath::RoundToInt(V));
	if (K == TEXT("PersonalCameraHeight")) return FString::Printf(TEXT("%.1f"), V);
	if (K == TEXT("PersonalFarTerrainRadius") || K == TEXT("PersonalFarSceneryRadius") || K == TEXT("PersonalMaxFogDistance"))
	{
		return FString::Printf(TEXT("%d landblocks"), FMath::RoundToInt(V));
	}
	if (K == TEXT("EffectLightLimit")) return FString::FromInt(FMath::RoundToInt(V));
	return FString::Printf(TEXT("%.2f"), V);
}

bool IsEnabled(const FRow& Row)
{
	if (Row.Key == TEXT("LegionsSky"))
	{
		return CState().TestEnv || ACELegionsSky::HasCache();
	}
	if (Row.Kind == EKind::Legions)
	{
		return !CState().bImporting;
	}
	if (IsArtworkKey(Row.Key))
	{
		return IsArtworkAvailable(Row.Key);
	}
	if (Row.Key == DayColorsKey)
	{
		return IsImportedSkyOn();
	}
	return true;
}

bool IsShown(const FRow& Row)
{
	if (Row.Key == TEXT("DesktopLumenGI"))
	{
		// His page has the row only where Lumen can run.
		return CState().TestEnv ? CState().TestEnv->SupportsLumen && CState().TestEnv->SupportsLumen() : ACERuntimeOptions::SupportsDesktopLumenGI();
	}
	return true;
}

bool IsArtworkKey(const FString& Key)
{
	return Algo::FindByPredicate(ArtworkKeys, [&Key](const TCHAR* K) { return Key == K; }) != nullptr;
}

bool IsArtworkAvailable(const FString& Key)
{
	FConfigState& S = CState();
	if (!S.bFlagsRead)
	{
		ReadFlags();
	}
	// His RefreshLegionsOptions: the grass cards for interactive grass, the boulders for boulder textures, the environment for the rest.
	return Key == TEXT("LegionsGroundCover") ? S.bCards : Key == TEXT("LegionsBoulders") ? S.bBoulders : IsArtworkKey(Key) && S.bEnvironment;
}

void RefreshArtwork()
{
	ReadFlags();
	const FConfigState& S = CState();
	// His messages, in his order (a case with none leaves the line as it is).
	if (S.bEnvironment && !S.bCards) SetStatus(TEXT("This import has no interactive grass."));
	else if (S.bEnvironment && !S.bDerethTrees) SetStatus(TEXT("This import includes a limited set of tree models."));
	else if (S.bDerethTrees && !S.bGroundDetail) SetStatus(TEXT("This import has no ground detail layer."));
	else if (S.bGroundDetail && !S.bBoulders) SetStatus(TEXT("This import has no matching boulder textures."));
	else if (S.bSky && !S.bEnvironment) SetStatus(TEXT("This import contains sky artwork only."));
}

FString Status()
{
	return CState().Status;
}

uint32 LayoutRevision()
{
	return CState().LayoutRevision;
}

void Defaults(const TCHAR* Source)
{
	// UACEVideoSettingsWidget::DefaultsVideo, with Use Mouse Turning on (gvbz, 2026-11-28). As there, Save Camera Position, Free Camera
	// Restriction, Resolution and the Legions path keep their values. The widget's ValueSliders and FarTerrainChecks go to the options'
	// defaults. Each that differs is set at once; the presentation options are applied once at the end.
	PersonalUISettingsSave::FHold Hold(TEXT("Config Defaults"));
	const bool bHadHorizon = PersonalSkyHorizon::IsEnabled();
	TArray<TPair<FString, float>> Values;
	static const TSet<FString> FarChecks = {TEXT("PersonalFogColor"), TEXT("PersonalFarTerrain"), TEXT("PersonalFarScenery"), TEXT("PersonalFarSceneryFog"),
		TEXT("PersonalFarWindows"), TEXT("PersonalFarTerrainTextures"), TEXT("PersonalSkyHorizon"),
		TEXT("PersonalTerrainShadows"), TEXT("PersonalFixedShadows"), TEXT("PersonalSkyVisibility"), TEXT("PersonalFarLights")};
	for (const ACERuntimeOptions::FOption& O : ACERuntimeOptions::Values)
	{
		const FRow* R = FindRow(O.Key);
		if (R && R->Kind == EKind::Slider)
		{
			Values.Add({O.Key, O.Default});
		}
		else if (R && R->Kind == EKind::Check && FarChecks.Contains(O.Key))
		{
			Values.Add({O.Key, O.Default > .5f ? 1.f : 0.f});
		}
	}
	const TPair<FString, float> Others[] = {{TEXT("GraphicsQuality"), 2.f}, {TEXT("VSync"), 0.f}, {TEXT("BackgroundAudio"), 0.f}, {TEXT("Anisotropy"), 4.f},
		{TEXT("CameraAlignToSlope"), 1.f}, {TEXT("DynamicLightingQuality"), 2.f}, {TEXT("MouseTurnSpeed"), ACECameraSettings::DefaultMouseTurnSpeed},
		{TEXT("InvertMouseX"), 0.f}, {TEXT("InvertMouseY"), 0.f}, {TEXT("ToggleMouseLook"), 0.f}, {TEXT("ClassicMovement"), 0.f},
		{TEXT("StationaryMissileAttacks"), 0.f}, {TEXT("CursorScale"), 1.f}, {TEXT("ObjectGlow"), 1.f}, {TEXT("UniformDungeonLighting"), 0.f},
		{TEXT("LegionsSky"), 0.f}, {TEXT("ConstrainUIWindows"), 1.f}, {TEXT("ShowFrameRate"), 0.f}, {TEXT("DesktopLumenGI"), 0.f},
		{TEXT("UseMouseTurning"), 1.f}};
	Values.Append(Others, UE_ARRAY_COUNT(Others));
	int32 Set = 0;
	// The options of User Interface Options and Shortcut Menu Options are on Game Play: not reset here.
	// His DefaultsVideo: AC1 daytime sky colors to his default (on), also when not available now.
	if ((ACERuntimeOptions::Get(DayColorsKey) > .5f) != ACERuntimeOptions::DefaultLegionsAC1DayColors)
	{
		ACERuntimeOptions::Set(DayColorsKey, ACERuntimeOptions::DefaultLegionsAC1DayColors ? 1.f : 0.f);
		++Set;
	}
	// The five AC2 artwork options off, as his DefaultsVideo (also one not available now).
	for (const TCHAR* Key : ArtworkKeys)
	{
		if (ACERuntimeOptions::Get(Key) > .5f)
		{
			ACERuntimeOptions::Set(Key, 0.f);
			++Set;
		}
	}
	for (const TPair<FString, float>& V : Values)
	{
		if (!FMath::IsNearlyEqual(Value(V.Key), V.Value, 1e-4f))
		{
			SetValue(V.Key, V.Value, false);
			++Set;
		}
	}
	if (Text(TEXT("FrameLimit")) != TEXT("Unlimited"))
	{
		SetText(TEXT("FrameLimit"), TEXT("Unlimited"));
		++Set;
	}
	if (Text(TEXT("ScreenshotDirectory")) != ACEScreenshotSettings::DefaultDirectory())
	{
		SetText(TEXT("ScreenshotDirectory"), ACEScreenshotSettings::DefaultDirectory());
		++Set;
	}
	// Display last: its Keep/Revert prompt comes with the rest already in effect.
	if (FMath::RoundToInt(Value(TEXT("Display"))) != 0)
	{
		SetValue(TEXT("Display"), 0.f, false);
		++Set;
	}
	ACERuntimeOptions::Apply();
	if (bHadHorizon != PersonalSkyHorizon::IsEnabled() && !CState().TestEnv)
	{
		PersonalSkyHorizon::RebuildSky();
	}
	if (CEnv().ResetRetail)
	{
		CEnv().ResetRetail();
	}
	++GRevision;
	CLog(FString::Printf(TEXT("Defaults (%s): %d option(s) set"), Source, Set));
}

namespace
{
	bool GBrowsing = false;

	/**
	 * A file or folder picker (as the retail widget's Browse...); the path chosen goes to the box named Box. Long check fixes:
	 * the picker ran on the game thread, so the client stood still while it was open; now it has its own thread (one
	 * at a time) and the box is set on the game thread when it closes.
	 */
	void Browse(bool bFolder, const TCHAR* Title, const TCHAR* Box)
	{
		if (GBrowsing)
		{
			return;
		}
		PersonalUIFilePicker::FOptions Options;
		Options.Title = Title;
		Options.bFolder = bFolder;
		if (!bFolder)
		{
			Options.FilterName = TEXT("AC2 portal.dat");
			Options.FilterSpec = TEXT("portal.dat");
		}
		GBrowsing = true;
		const FString BoxName = Box;
		// Interface v179 fixes: for the AC2 field, his status lines (a path picked clears it; a picker that could not open says so).
		const bool bLegions = BoxName == TEXT("LegionsDatPath");
		const TCHAR* const Failed = TEXT("Could not open the file picker. Enter the folder or portal.dat path.");
		if (!PersonalUIFilePicker::Open(Options, [BoxName, bLegions, Failed](bool bOk, const FString& Path)
			{
				GBrowsing = false;
				if (bOk && !Path.IsEmpty())
				{
					SetText(*BoxName, Path);
					if (bLegions)
					{
						SetStatus(FString());
					}
				}
				else if (!bOk && bLegions)
				{
					SetStatus(Failed);
				}
			}))
		{
			GBrowsing = false;
			if (bLegions)
			{
				SetStatus(Failed);
			}
		}
	}
}

void BrowseLegions()
{
	Browse(false, TEXT("Select your AC2 portal.dat"), TEXT("LegionsDatPath"));
}

void BrowseScreenshots()
{
	Browse(true, TEXT("Save Screenshots To"), TEXT("ScreenshotDirectory"));
}

bool IsBrowsing()
{
	return GBrowsing;
}

bool IsImporting()
{
	return CState().bImporting;
}

namespace
{
	/** His ImportLegionsSky's end, on the game thread: Apply after a good import (his, since v168), his lines, the rows again. */
	void FinishImport(bool bOk, const FString& Error)
	{
		CState().bImporting = false;
		++CState().LayoutRevision;
		CLog(bOk ? FString(TEXT("Import: done; Use Imported AC2 Sky can be chosen")) : TEXT("Import failed: ") + Error);
		if (bOk)
		{
			ACERuntimeOptions::Apply();
		}
		SetStatus(bOk ? FString(TEXT("Imported. Choose the artwork to use.")) : Error);
		if (bOk)
		{
			RefreshArtwork();
			if (!IsArtworkAvailable(TEXT("LegionsTrees")))
			{
				SetStatus(TEXT("Sky imported. These DATs lack supported outdoor artwork."));
			}
		}
	}
}

void ImportLegions()
{
	const FString Input = Text(TEXT("LegionsDatPath")).TrimStartAndEnd();
	if (CState().bImporting)
	{
		return;
	}
	if (Input.IsEmpty())
	{
		CLog(TEXT("Import: enter the folder containing your AC2 portal.dat"));
		SetStatus(TEXT("Enter the folder containing your AC2 portal.dat."));
		return;
	}
	CState().bImporting = true;
	++CState().LayoutRevision;
	CLog(TEXT("Import: importing the sky from the AC2 DATs"));
	SetStatus(TEXT("Importing artwork from your AC2 DATs\u2026"));
	if (CState().TestEnv && CState().TestEnv->Import)
	{
		FString Error;
		const bool bOk = CState().TestEnv->Import(Input, Error);
		FinishImport(bOk, Error);
		return;
	}
	const FString Destination = ACELegionsSky::CachePath();
	Async(EAsyncExecution::ThreadPool, [Input, Destination]
	{
		FString Error;
		const bool bOk = ACELegionsSky::Import(Input, Destination, Error);
		AsyncTask(ENamedThreads::GameThread, [bOk, Error]
		{
			FinishImport(bOk, Error);
		});
	});
}

void SetEnvForTests(const FEnv* Env)
{
	CState().TestEnv = Env;
}

void ResetForTests()
{
	CState().Legions.Reset();
	CState().Status.Reset();
	CState().bFlagsRead = false;
	++CState().LayoutRevision;
}
}
