#pragma once

#include "CoreMinimal.h"

class IWebBrowserWindow;

/**
 * New interface, the wiki window (2026-12-05): the one place own code reaches the engine's browser (the WebBrowser module, CEF).
 *
 * Nothing of the browser is loaded before the wiki window first opens (standards 3.8). The module is named in ACEClient.Build.cs as
 * a dynamically loaded module with its include path only, so the client does not link against it: in the editor build its DLL is
 * not mapped at start, and in the game build its code is in the exe but its StartupModule (which loads libcef.dll) has not run.
 * Own code uses the module's interfaces alone (IWebBrowserModule, IWebBrowserSingleton, IWebBrowserWindow), and only this file's
 * .cpp includes the module's own headers. Make loads the module; the first browser starts CEF and its helper processes, which then
 * stay until the client exits (the engine cannot start CEF twice in one process).
 */
namespace PersonalUIWikiBrowser
{
	/** The engine's WebBrowser module is loaded. False until Make was first called in this run of the client. */
	bool IsModuleLoaded();
	/** How many browsers Make has made in this run. */
	int32 NumMade();
	/**
	 * A browser on an address, its ground (shown until a page has drawn) in a color. The first call loads the module and starts CEF.
	 * Null where there is no browser: no rendering (-nullrhi), -nocef, [Browser] bEnabled off, or the module missing.
	 */
	TSharedPtr<IWebBrowserWindow> Make(const FString& Url, FColor Ground);
	/** Tests: a maker in place of the engine's (null: the engine's). */
	void SetMakerForTests(TFunction<TSharedPtr<IWebBrowserWindow>(const FString& Url, FColor Ground)> Maker);
}
