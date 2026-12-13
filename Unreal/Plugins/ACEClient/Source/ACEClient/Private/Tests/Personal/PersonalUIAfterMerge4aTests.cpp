#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Algo/Find.h"
#include "ACEDatSubsystem.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "Personal/UI/PersonalUIShortcutElements.h"

/**
 * New interface, after-merge build 4a (gvbz, 2026-12-02): the Shortcut Menu's functions. The element changer's table against the game's
 * own DAT (the arc rule over every war spell of the seven elements at levels 1 to 8, the forms' gaps, the element symbols).
 */
namespace PersonalUIAfterMerge4aTests
{
	namespace EL = PersonalUIShortcutElements;

	FString DatDirectory()
	{
		FString Directory = TEXT("C:/Turbine/Asheron's Call");
		FParse::Value(FCommandLine::Get(), TEXT("RetailDatDir="), Directory);
		return Directory;
	}

	/** A spell's name without its level: the roman numeral at the end and "Incantation of " at the start. */
	FString Stem(const FString& Name)
	{
		FString S = Name.TrimStartAndEnd();
		S.RemoveFromStart(TEXT("Incantation of "));
		static const TCHAR* const Numerals[] = {TEXT(" VIII"), TEXT(" VII"), TEXT(" VI"), TEXT(" IV"), TEXT(" V"), TEXT(" III"), TEXT(" II"), TEXT(" I")};
		for (const TCHAR* N : Numerals)
		{
			if (S.RemoveFromEnd(N))
			{
				break;
			}
		}
		return S;
	}
}

// The table from the real DAT: every war spell of the seven elements at levels 1 to 8 by the rules of PersonalUIShortcutElements.h, the
// arc rule checked (no bolt family holds an arc and no arc family a bolt: within one element, the bolts at levels 1 to 8 share one name
// stem and the arcs another, "Arc" in the arcs' only), the gaps per form, and the seven symbols. The whole table is written to
// Saved/Automation/PersonalUI/ElementTable.txt for the report.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIShortcutElementsDatTest, "ACE.Personal.UI.ShortcutElements.Dat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIShortcutElementsDatTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge4aTests;
	const FString Dir = DatDirectory();
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UACEDatSubsystem> Owner(NewObject<UACEDatSubsystem>(Instance.Get()));
	if (!FPaths::DirectoryExists(Dir) || !Owner->LoadDatDirectory(Dir))
	{
		AddInfo(TEXT("DAT files not found: skipped."));
		return true;
	}
	const TArray<EL::FSpellFacts> Spells = EL::ReadSpells(Owner.Get());
	const EL::FTable T = EL::Build(Spells);
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("War spells with a war form's category: %d; in the table (levels 1 to 8): %d; form, level and element keys: %d"),
		Spells.Num(), T.Places.Num(), T.Spells.Num()));
	TestTrue(TEXT("the table has war spells"), T.Places.Num() > 100);

	// The arc rule ("Arc" as a word in the name): every bolt and arc of the seven elements at levels 1 to 8. Checked against the icons, which
	// the rule does not read: an arc never has its element's bolt icon (the level 1 bolt's), and a bolt never has its element's arc icon
	// (the level 1 arc's). The bolts' and arcs' names per element are listed for the report.
	int32 Checked = 0, Failed = 0, Arcs = 0, Bolts = 0;
	for (int32 E = 0; E < EL::Count; ++E)
	{
		const int32 Bolt1 = EL::SpellAt(T, EL::Bolt, 1, E), Arc1 = EL::SpellAt(T, EL::Arc, 1, E);
		const uint32 BoltIcon = Bolt1 ? T.Facts[Bolt1].Icon : 0, ArcIcon = Arc1 ? T.Facts[Arc1].Icon : 0;
		TestTrue(FString::Printf(TEXT("%s: the level 1 bolt and arc have their own icons"), EL::Name(E)), BoltIcon && ArcIcon && BoltIcon != ArcIcon);
		TSet<FString> BoltStems, ArcStems;
		for (int32 Level = 1; Level <= 8; ++Level)
		{
			for (const int32 Form : {int32(EL::Bolt), int32(EL::Arc)})
			{
				const TArray<int32>* All = T.All.Find(FIntVector(Form, Level, E));
				if (!All)
				{
					Lines.Add(FString::Printf(TEXT("%s %s level %d: none"), EL::Name(E), EL::FormName(Form), Level));
					continue;
				}
				for (const int32 Id : *All)
				{
					++Checked;
					const FString& Name = T.Facts[Id].Name;
					(Form == EL::Bolt ? BoltStems : ArcStems).Add(Stem(Name));
					const uint32 Icon = T.Facts[Id].Icon;
					// The rule with its own short list: an arc has the word or is listed.
					const bool bListed = Algo::Find(EL::ArcsWithoutTheWord, Id) != nullptr;
					const bool bOk = Form == EL::Arc ? ((EL::IsArcName(Name) || bListed) && Icon != BoltIcon) : (!EL::IsArcName(Name) && Icon != ArcIcon);
					if (bListed)
					{
						Lines.Add(FString::Printf(TEXT("OWN LIST: %d '%s' is an arc (icon 0x%08X), sorted as %s"), Id, *Name, Icon, EL::FormName(Form)));
					}
					Failed += bOk ? 0 : 1;
					(Form == EL::Arc ? Arcs : Bolts) += 1;
					if (!bOk)
					{
						Lines.Add(FString::Printf(TEXT("ARC RULE: %d '%s' sorted as %s, icon 0x%08X"), Id, *Name, EL::FormName(Form), Icon));
					}
					if (Form == EL::Bolt && Name.Contains(TEXT("Arc"), ESearchCase::CaseSensitive))
					{
						Lines.Add(FString::Printf(TEXT("NOTE: %d '%s' has Arc in a longer word: a bolt"), Id, *Name));
					}
				}
			}
		}
		Lines.Add(FString::Printf(TEXT("%s: bolt stems {%s}, arc stems {%s}"), EL::Name(E), *FString::Join(BoltStems.Array(), TEXT(", ")),
			*FString::Join(ArcStems.Array(), TEXT(", "))));
	}
	Lines.Add(FString::Printf(TEXT("Arc rule: %d bolt and arc spells checked (%d bolts, %d arcs), %d failed"), Checked, Bolts, Arcs, Failed));
	// The own short list: Magic Bolt (57) is a pierce bolt of level 6 with a lower id than Force Bolt VI.
	TestEqual(TEXT("pierce bolt level 6: Force Bolt VI, not Magic Bolt"), EL::SpellAt(T, EL::Bolt, 6, EL::Pierce), 91);
	// The check screening's war spells (testwar): fire bolt, arc and streak of level 1, volley and blast of level 3, each in all seven elements.
	for (const FIntPoint FormLevel : {FIntPoint(EL::Bolt, 1), FIntPoint(EL::Arc, 1), FIntPoint(EL::Streak, 1), FIntPoint(EL::Volley, 3), FIntPoint(EL::Blast, 3)})
	{
		for (int32 E = 0; E < EL::Count; ++E)
		{
			TestTrue(FString::Printf(TEXT("%s level %d %s"), EL::FormName(FormLevel.X), FormLevel.Y, EL::Name(E)), EL::SpellAt(T, FormLevel.X, FormLevel.Y, E) != 0);
		}
	}
	TestEqual(TEXT("the arc rule holds for every bolt and arc of the seven elements at levels 1 to 8"), Failed, 0);

	// Every form, level and element: the candidates (lowest id switched to), the gaps.
	for (int32 Form = 0; Form < EL::NumForms; ++Form)
	{
		TArray<FString> Gaps;
		for (int32 Level = 1; Level <= 8; ++Level)
		{
			for (int32 E = 0; E < EL::Count; ++E)
			{
				const TArray<int32>* All = T.All.Find(FIntVector(Form, Level, E));
				if (!All)
				{
					Gaps.Add(FString::Printf(TEXT("%d %s"), Level, EL::Name(E)));
					continue;
				}
				FString Ids;
				for (const int32 Id : *All)
				{
					Ids += FString::Printf(TEXT("%s%d '%s'"), Ids.IsEmpty() ? TEXT("") : TEXT(", "), Id, *T.Facts[Id].Name);
				}
				Lines.Add(FString::Printf(TEXT("%s level %d %s: %s"), EL::FormName(Form), Level, EL::Name(E), *Ids));
			}
		}
		Lines.Add(FString::Printf(TEXT("GAPS %s: %s"), EL::FormName(Form), Gaps.IsEmpty() ? TEXT("none") : *FString::Join(Gaps, TEXT("; "))));
	}
	for (int32 E = 0; E < EL::Count; ++E)
	{
		Lines.Add(FString::Printf(TEXT("SYMBOL %s: 0x%08X"), EL::Name(E), T.Icons[E]));
		TestTrue(FString::Printf(TEXT("%s has a symbol"), EL::Name(E)), T.Icons[E] != 0);
	}
	const FString Out = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI/ElementTable.txt");
	FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")), *Out);
	AddInfo(FString::Printf(TEXT("Element table: %d spells, arc rule %d checked %d failed; written to %s"), T.Places.Num(), Checked, Failed, *Out));
	return true;
}

#endif
