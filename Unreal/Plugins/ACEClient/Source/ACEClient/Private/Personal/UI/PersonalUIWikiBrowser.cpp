#include "Personal/UI/PersonalUIWikiBrowser.h"
#include "IWebBrowserSingleton.h"
#include "IWebBrowserWindow.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"
#include "WebBrowserModule.h"

namespace PersonalUIWikiBrowser
{
namespace
{
	const FName ModuleName(TEXT("WebBrowser"));
	int32 Made = 0;
	TFunction<TSharedPtr<IWebBrowserWindow>(const FString&, FColor)> TestMaker;
}

bool IsModuleLoaded()
{
	return FModuleManager::Get().IsModuleLoaded(ModuleName);
}

int32 NumMade()
{
	return Made;
}

TSharedPtr<IWebBrowserWindow> Make(const FString& Url, FColor Ground)
{
	if (TestMaker)
	{
		// A stand-in is not a browser: it is not counted.
		return TestMaker(Url, Ground);
	}
	bool bEnabled = true;
	if (GConfig)
	{
		GConfig->GetBool(TEXT("Browser"), TEXT("bEnabled"), bEnabled, GEngineIni);
	}
	if (!FApp::CanEverRender() || !bEnabled || FParse::Param(FCommandLine::Get(), TEXT("nocef")))
	{
		return nullptr;
	}
	// The module is loaded here and nowhere else.
	IWebBrowserModule* Module = FModuleManager::Get().LoadModulePtr<IWebBrowserModule>(ModuleName);
	if (!Module || !Module->IsWebModuleAvailable())
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalUI: wiki: the engine's browser is not available"));
		return nullptr;
	}
	IWebBrowserSingleton* Singleton = Module->GetSingleton();
	if (!Singleton)
	{
		return nullptr;
	}
	// No developer tools (their key is off outside debug builds already; a new window is never made either).
	Singleton->SetDevToolsShortcutEnabled(false);
	FCreateBrowserWindowSettings Settings;
	Settings.InitialURL = Url;
	Settings.BackgroundColor = Ground;
	Settings.bUseTransparency = false;
	Settings.bInterceptLoadRequests = true;
	Settings.bThumbMouseButtonNavigation = false;
	Settings.bShowErrorMessage = true;
	const TSharedPtr<IWebBrowserWindow> Window = Singleton->CreateBrowserWindow(Settings);
	if (Window)
	{
		++Made;
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: wiki: browser %d made on %s"), Made, *Url);
	}
	return Window;
}

void SetMakerForTests(TFunction<TSharedPtr<IWebBrowserWindow>(const FString& Url, FColor Ground)> Maker)
{
	TestMaker = MoveTemp(Maker);
}
}
