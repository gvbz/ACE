#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "ACETypes.h"
#include "GenericPlatform/GenericWindow.h"
#include "HAL/FileManager.h"
#include "IWebBrowserDialog.h"
#include "IWebBrowserWindow.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWikiBrowser.h"
#include "Personal/UI/PersonalUIWikiWindow.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Widgets/SWindow.h"

/**
 * New interface, the wiki window (2026-12-05): the wiki tests' surroundings, and a stand-in for the engine's browser, so the
 * window's rules are tested with no browser and no network. The stand-in keeps a history and asks the delegates the window bound,
 * as the engine's browser does (before a navigation, before a new window, for each request, for a console line).
 */
namespace PersonalUIWikiTests
{
	namespace Wiki = PersonalUIWiki;

	/** The option and the address in memory only, as at a first start; the kept ones read again afterwards. */
	struct FOptionScope
	{
		FOptionScope() { Wiki::ResetForTests(true); }
		~FOptionScope() { Wiki::ResetForTests(false); }
	};

	/** The Map page's surroundings, as the World pages' tests: own per-character, windows and atlas files, the character in Holtburg. */
	struct FMapScope
	{
		FString HudPath;

		explicit FMapScope(const TCHAR* Name)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWiki");
			PersonalUIWindows::SetSavePathForTests(Dir / (FString(Name) + TEXT(".windows.json")));
			IFileManager::Get().Delete(*PersonalUIWindows::SavePath(), false, true, true);
			PersonalUIWindows::SetSavePathForTests(Dir / (FString(Name) + TEXT(".windows.json")));
			HudPath = Dir / (FString(Name) + TEXT(".hud.json"));
			IFileManager::Get().Delete(*HudPath, false, true, true);
			PersonalUIHud::SetSavePathForTests(HudPath);
			PersonalUIHud::SetCharacterForTests(TEXT("test/wiki"));
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
			FACEPosition Holtburg;
			Holtburg.CellId = int32(0xA9B40000u);
			Holtburg.Location = FVector(84.0, 12.0, 0.0);
			PersonalUIWorld::SetPlayerForTests(Holtburg);
			PersonalUIWorld::SetDateTimeForTests(FString(TEXT("Frostfell 29, 122 P.Y.  Midsong")));
			PersonalUIAtlas::SetPathsForTests(FString(), Dir / (FString(Name) + TEXT(".atlas.json")));
			PersonalUIAtlas::WaitForTests();
		}

		~FMapScope()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
			PersonalUIWorld::SetDateTimeForTests(TOptional<FString>());
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
			IFileManager::Get().Delete(*PersonalUIAtlas::SavedPath(), false, true, true);
			PersonalUIAtlas::SetPathsForTests(FString(), FString());
			PersonalUIHud::SetCharacterForTests(FString());
			PersonalUIHud::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*HudPath, false, true, true);
			IFileManager::Get().Delete(*PersonalUIWindows::SavePath(), false, true, true);
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}
	};

	class FStandInBrowser final : public IWebBrowserWindow
	{
	public:
		TArray<FString> History;
		int32 At = INDEX_NONE;
		TArray<FString> Scripts;
		FIntPoint ViewSize = FIntPoint::ZeroValue;
		int32 Reloads = 0;
		int32 KeysDown = 0;
		int32 KeysUp = 0;
		int32 Chars = 0;
		int32 Presses = 0;
		int32 Wheels = 0;
		bool bFocused = false;
		bool bDisabled = false;
		bool bClosed = false;
		bool bWheel = false;
		/** What it reports for the cursor (unset: nothing, as before it saw the pointer). */
		TOptional<EMouseCursor::Type> Cursor;
		int32 Leaves = 0;
		TWeakPtr<SWindow> Parent;

		explicit FStandInBrowser(const FString& Url) { Commit(Url); }

		// --- What a test does to it, as the engine's browser would ---------------------------------------------------------------
		/** A link, a redirect or a frame: asked before it goes on. True when it went on (a frame changes no address). */
		bool Navigate(const FString& Url, bool bRedirect = false, bool bMainFrame = true)
		{
			FWebNavigationRequest Request;
			Request.bIsRedirect = bRedirect;
			Request.bIsMainFrame = bMainFrame;
			Request.bIsExplicitTransition = false;
			Request.TransitionSource = bMainFrame ? EWebTransitionSource::Link : EWebTransitionSource::AutoSubframe;
			Request.TransitionSourceQualifier = bRedirect ? EWebTransitionSourceQualifier::ServerRedirect : EWebTransitionSourceQualifier::Unknown;
			if (BeforeBrowse.IsBound() && BeforeBrowse.Execute(Url, Request))
			{
				return false;
			}
			if (bMainFrame)
			{
				Commit(Url);
			}
			return true;
		}
		/** A page asks for a new window. True when one would be made (as the engine: not refused, and a window maker is bound). */
		bool Popup(const FString& Url)
		{
			const bool bRefused = (BeforePopup.IsBound() && BeforePopup.Execute(Url, FString())) || !CreateWindow.IsBound();
			return !bRefused;
		}
		/** A page asks for a file. True when the answer is given in its place (OutBody). */
		bool Request(const FString& Url, FString& OutBody)
		{
			return LoadUrlDelegate.IsBound() && LoadUrlDelegate.Execute(TEXT("GET"), Url, OutBody);
		}
		void Console(const FString& Line)
		{
			ConsoleMessage.ExecuteIfBound(Line, FString(), 1, EWebBrowserConsoleLogSeverity::Info);
		}
		void FinishLoad() { DocumentStateChanged.Broadcast(EWebBrowserDocumentState::Completed); }
		/** The token of the page's script run last (the text after var T=' up to the quote). */
		FString Token() const
		{
			if (Scripts.IsEmpty())
			{
				return FString();
			}
			const FString& Script = Scripts.Last();
			const int32 From = Script.Find(TEXT("var T='"));
			const int32 To = From == INDEX_NONE ? INDEX_NONE : Script.Find(TEXT("'"), ESearchCase::CaseSensitive, ESearchDir::FromStart, From + 7);
			return To == INDEX_NONE ? FString() : Script.Mid(From + 7, To - From - 7);
		}
		/** The device scale factor the browser would read (its parent window's). */
		float Scale() const
		{
			const TSharedPtr<SWindow> Window = Parent.Pin();
			return Window && Window->GetNativeWindow() ? Window->GetNativeWindow()->GetDPIScaleFactor() : 1.f;
		}

		// --- IWebBrowserWindow ----------------------------------------------------------------------------------------------------
		virtual void LoadURL(FString NewURL) override { Commit(NewURL); }
		virtual void LoadString(FString Contents, FString DummyURL) override { Commit(DummyURL); }
		virtual void SetViewportSize(FIntPoint WindowSize, FIntPoint WindowPos = FIntPoint::NoneValue) override { ViewSize = WindowSize; }
		virtual FIntPoint GetViewportSize() const override { return ViewSize; }
		virtual FSlateShaderResource* GetTexture(bool bIsPopup = false) override { return nullptr; }
		virtual bool IsValid() const override { return !bClosed; }
		virtual bool IsInitialized() const override { return true; }
		virtual bool IsClosing() const override { return bClosed; }
		virtual EWebBrowserDocumentState GetDocumentLoadingState() const override { return EWebBrowserDocumentState::Completed; }
		virtual FString GetTitle() const override { return FString(); }
		virtual FString GetUrl() const override { return History.IsValidIndex(At) ? History[At] : FString(); }
		virtual void GetSource(TFunction<void(const FString&)> Callback) const override {}
		virtual bool OnKeyDown(const FKeyEvent& InKeyEvent) override { ++KeysDown; return true; }
		virtual bool OnKeyUp(const FKeyEvent& InKeyEvent) override { ++KeysUp; return true; }
		virtual bool OnKeyChar(const FCharacterEvent& InCharacterEvent) override { ++Chars; return true; }
		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bIsPopup) override { ++Presses; return FReply::Handled(); }
		virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bIsPopup) override { return FReply::Handled(); }
		virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bIsPopup) override { return FReply::Handled(); }
		virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bIsPopup) override { return FReply::Handled(); }
		virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override { ++Leaves; }
		virtual void SetSupportsMouseWheel(bool bValue) override { bWheel = bValue; }
		virtual bool GetSupportsMouseWheel() const override { return bWheel; }
		virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bIsPopup) override { ++Wheels; return FReply::Handled(); }
		virtual FReply OnTouchGesture(const FGeometry& MyGeometry, const FPointerEvent& GestureEvent, bool bIsPopup) override { return FReply::Unhandled(); }
		virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) override { return Cursor.IsSet() ? FCursorReply::Cursor(Cursor.GetValue()) : FCursorReply::Unhandled(); }
		virtual void OnFocus(bool SetFocus, bool bIsPopup) override { bFocused = SetFocus; }
		virtual void OnCaptureLost() override {}
		virtual void OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override {}
		virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override { return FReply::Unhandled(); }
		virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override {}
		virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override { return FReply::Unhandled(); }
		virtual bool CanGoBack() const override { return At > 0; }
		virtual void GoBack() override { if (At > 0) { --At; UrlChanged.Broadcast(GetUrl()); } }
		virtual bool CanGoForward() const override { return At + 1 < History.Num(); }
		virtual void GoForward() override { if (At + 1 < History.Num()) { ++At; UrlChanged.Broadcast(GetUrl()); } }
		virtual bool IsLoading() const override { return false; }
		virtual void Reload() override { ++Reloads; }
		virtual void StopLoad() override {}
		virtual void ExecuteJavascript(const FString& Script) override { Scripts.Add(Script); }
		virtual void CloseBrowser(bool bForce, bool bBlockTillClosed = false) override { bClosed = true; }
		virtual void BindUObject(const FString& Name, UObject* Object, bool bIsPermanent = true) override {}
		virtual void UnbindUObject(const FString& Name, UObject* Object, bool bIsPermanent = true) override {}
		virtual int GetLoadError() override { return 0; }
		virtual void SetIsDisabled(bool bValue) override { bDisabled = bValue; }
		virtual TSharedPtr<SWindow> GetParentWindow() const override { return Parent.Pin(); }
		virtual void SetParentWindow(TSharedPtr<SWindow> Window) override { Parent = Window; }
		virtual void ShowFloatingCloseButton(bool bShow, bool bDraggable) override {}

		virtual FOnDocumentStateChanged& OnDocumentStateChanged() override { return DocumentStateChanged; }
		virtual FOnTitleChanged& OnTitleChanged() override { return TitleChanged; }
		virtual FOnUrlChanged& OnUrlChanged() override { return UrlChanged; }
		virtual FOnToolTip& OnToolTip() override { return ToolTip; }
		virtual FOnNeedsRedraw& OnNeedsRedraw() override { return NeedsRedraw; }
		virtual FOnBeforeBrowse& OnBeforeBrowse() override { return BeforeBrowse; }
		virtual FOnLoadUrl& OnLoadUrl() override { return LoadUrlDelegate; }
		virtual FOnBeforePopupDelegate& OnBeforePopup() override { return BeforePopup; }
		virtual FOnBeforeResourceLoadDelegate& OnBeforeResourceLoad() override { return BeforeResourceLoad; }
		virtual FOnResourceLoadCompleteDelegate& OnResourceLoadComplete() override { return ResourceLoadComplete; }
		virtual FOnConsoleMessageDelegate& OnConsoleMessage() override { return ConsoleMessage; }
		virtual FOnCreateWindow& OnCreateWindow() override { return CreateWindow; }
		virtual FOnCloseWindow& OnCloseWindow() override { return CloseWindow; }
		virtual FOnFloatingCloseButtonPressed& OnFloatingCloseButtonPressed() override { return FloatingClose; }
		virtual FOnShowPopup& OnShowPopup() override { return ShowPopup; }
		virtual FOnDismissPopup& OnDismissPopup() override { return DismissPopup; }
		virtual FOnShowDialog& OnShowDialog() override { return ShowDialog; }
		virtual FOnDismissAllDialogs& OnDismissAllDialogs() override { return DismissAllDialogs; }
		virtual FOnSuppressContextMenu& OnSuppressContextMenu() override { return SuppressContextMenu; }
		virtual FOnUnhandledKeyDown& OnUnhandledKeyDown() override { return UnhandledKeyDown; }
		virtual FOnUnhandledKeyUp& OnUnhandledKeyUp() override { return UnhandledKeyUp; }
		virtual FOnUnhandledKeyChar& OnUnhandledKeyChar() override { return UnhandledKeyChar; }
		virtual FOnDragWindow& OnDragWindow() override { return DragWindow; }

	private:
		void Commit(const FString& Url)
		{
			History.SetNum(At + 1);
			History.Add(Url);
			At = History.Num() - 1;
			UrlChanged.Broadcast(Url);
		}

		FOnDocumentStateChanged DocumentStateChanged;
		FOnTitleChanged TitleChanged;
		FOnUrlChanged UrlChanged;
		FOnToolTip ToolTip;
		FOnNeedsRedraw NeedsRedraw;
		FOnBeforeBrowse BeforeBrowse;
		FOnLoadUrl LoadUrlDelegate;
		FOnBeforePopupDelegate BeforePopup;
		FOnBeforeResourceLoadDelegate BeforeResourceLoad;
		FOnResourceLoadCompleteDelegate ResourceLoadComplete;
		FOnConsoleMessageDelegate ConsoleMessage;
		FOnCreateWindow CreateWindow;
		FOnCloseWindow CloseWindow;
		FOnFloatingCloseButtonPressed FloatingClose;
		FOnShowPopup ShowPopup;
		FOnDismissPopup DismissPopup;
		FOnShowDialog ShowDialog;
		FOnDismissAllDialogs DismissAllDialogs;
		FOnSuppressContextMenu SuppressContextMenu;
		FOnUnhandledKeyDown UnhandledKeyDown;
		FOnUnhandledKeyUp UnhandledKeyUp;
		FOnUnhandledKeyChar UnhandledKeyChar;
		FOnDragWindow DragWindow;
	};

	/** While it lives the wiki window's page is a stand-in browser; the page is forgotten before and after. */
	struct FStandInScope
	{
		int32 Made = 0;
		TArray<TSharedPtr<FStandInBrowser>> Browsers;

		FStandInScope()
		{
			Wiki::ResetPageForTests();
			PersonalUIWikiBrowser::SetMakerForTests([this](const FString& Url, FColor)
			{
				++Made;
				Browsers.Add(MakeShared<FStandInBrowser>(Url));
				return TSharedPtr<IWebBrowserWindow>(Browsers.Last());
			});
		}

		~FStandInScope()
		{
			Wiki::ResetPageForTests();
			PersonalUIWikiBrowser::SetMakerForTests(nullptr);
		}

		TSharedPtr<FStandInBrowser> Last() const { return Browsers.Num() ? Browsers.Last() : nullptr; }
	};
}
#endif
