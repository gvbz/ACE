// New interface, the wiki window (2026-12-05): the window, its page and the rules of the page (PersonalUIWikiWindow.h).
#include "Personal/UI/PersonalUIWikiWindow.h"
#include "Dom/JsonObject.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericWindow.h"
#include "GenericPlatform/ICursor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "IWebBrowserDialog.h"
#include "IWebBrowserWindow.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/Guid.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatWidgets.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWikiBrowser.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Containers/Ticker.h"
#include "Misc/App.h"
#include "RHI.h"
#include "RenderCore.h"
#include "UnrealClient.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace PersonalUIWikiData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FGeometry ChildPx(const FGeometry& G, const FIntRect& R)
	{
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		return G.MakeChild(FVector2D(R.Width(), R.Height()) / Scale, FSlateLayoutTransform(FVector2D(R.Min.X, R.Min.Y) / Scale));
	}

	/** The black of the main menu window's top band (the mock-up's ground of the head and around the page). */
	FLinearColor HeadGround()
	{
		return FLinearColor::FromSRGBColor(FColor(4, 4, 5));
	}

	/**
	 * The stand-in for a native window the engine's browser reads its device scale factor from (its parent window's). The page
	 * follows Interface Scale through it: one page css px is step / 100 screen pixels, as for every piece of the new interface. It is
	 * never shown and has no OS window.
	 */
	class FScaleWindow final : public FGenericWindow
	{
	public:
		virtual float GetDPIScaleFactor() const override { return Scale; }
		virtual void SetDPIScaleFactor(const float Factor) override { Scale = Factor; }

	private:
		float Scale = 1.f;
	};

	/** The browser's picture (or its drop-down list's) as Slate draws a viewport. */
	class FPicture final : public ISlateViewport
	{
	public:
		explicit FPicture(bool bInPopup) : bPopup(bInPopup) {}

		virtual FIntPoint GetSize() const override
		{
			const FSlateShaderResource* Texture = GetViewportRenderTargetTexture();
			return Texture ? FIntPoint(Texture->GetWidth(), Texture->GetHeight()) : FIntPoint::ZeroValue;
		}
		virtual FSlateShaderResource* GetViewportRenderTargetTexture() const override
		{
			const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser();
			return Browser ? Browser->GetTexture(bPopup) : nullptr;
		}
		virtual bool RequiresVsync() const override { return false; }

	private:
		bool bPopup = false;
	};

	struct FPage
	{
		TSharedPtr<IWebBrowserWindow> Browser;
		/** No browser can be made in this run (no rendering, -nocef): not tried again. */
		bool bNoBrowser = false;
		FString Host;
		/** The option's serial the page was last brought in line with. */
		int32 SeenSerial = INDEX_NONE;
		FString SeenAddress;
		/** The Interface Scale step the browser was made at, and the page's size it is at. */
		int32 Step = 0;
		int32 Size = 100;
		FPersonalUIWikiProbe Probe;
		/**
		 * Frames a new browser is left alone before it is given its size: its texture is made on the render thread, and a size given
		 * before the texture is ready loses the texture for good (the engine logs "SlateTexture is not ready" and the page stays empty;
		 * seen when the browser was made again for a new Interface Scale step, 2026-12-05).
		 */
		int32 HoldFrames = 0;
		FString Token;
		bool bCanBack = false;
		bool bCanForward = false;
		/** A same-host address a page asked a new window for: opened in the window itself at the next frame. */
		FString PendingUrl;
		bool bPopup = false;
		FIntRect Popup;
		int32 Refused = 0;
		int32 AnsweredEmpty = 0;
		FPersonalUIWikiContext LastContext;
		TSharedPtr<SWindow> ScaleHost;
		TSharedPtr<FScaleWindow> ScaleNative;
		TFunction<void(const FString&)> TestClipboard;
		/** The small frame of a minimized window is on the desk (put there by SyncMinimized), and where. */
		bool bMinShown = false;
		TOptional<FIntPoint> MinAt;
		int32 CursorClears = 0;
		/** Client runs: what the browser reported at the page's last cursor query, and what was shown. */
		int32 CursorReported = INDEX_NONE;
		int32 CursorShown = INDEX_NONE;
		/** Client runs: the next place the page reports (the console's point verb) gets the real pointer. */
		bool bPointThere = false;
		TFunction<void()> TestCursorClear;
	};

	FPage& Page()
	{
		static FPage P;
		return P;
	}

	/** The scheme (lower case) and the host of an address with one ("scheme://host..."); false for any other text. */
	bool SchemeAndHost(const FString& Url, FString& OutScheme, FString& OutHost)
	{
		const FString Text = Url.TrimStartAndEnd();
		const int32 At = Text.Find(TEXT("://"), ESearchCase::CaseSensitive);
		if (At <= 0)
		{
			return false;
		}
		OutScheme = Text.Left(At).ToLower();
		int32 To = At + 3;
		while (To < Text.Len() && Text[To] != TEXT('/') && Text[To] != TEXT('?') && Text[To] != TEXT('#') && Text[To] != TEXT('\\'))
		{
			++To;
		}
		FString Authority = Text.Mid(At + 3, To - At - 3);
		int32 User = INDEX_NONE;
		if (Authority.FindLastChar(TEXT('@'), User))
		{
			Authority = Authority.Mid(User + 1);
		}
		int32 Colon = INDEX_NONE;
		if (!Authority.StartsWith(TEXT("[")) && Authority.FindLastChar(TEXT(':'), Colon))
		{
			Authority = Authority.Left(Colon);
		}
		OutHost = Authority.ToLower();
		return true;
	}

	/**
	 * The page's own script, run in each document: a right click reports the selection and the text under the pointer through the
	 * console (the one way a page reaches the client; the line starts with a token made for this browser), window.print does nothing
	 * and a file field opens no file dialog.
	 */
	FString Script(const FString& Token)
	{
		return FString(TEXT("(function(){if(window.__personalWiki){return;}window.__personalWiki=1;var T='")) + Token + TEXT("';")
			TEXT("function send(o){try{console.log(T+JSON.stringify(o));}catch(x){}}")
			TEXT("document.addEventListener('contextmenu',function(e){")
			TEXT("var sel='';try{sel=String(window.getSelection());}catch(x){}")
			TEXT("var a=document.activeElement;if(!sel&&a&&(a.tagName==='INPUT'||a.tagName==='TEXTAREA')){try{sel=a.value.substring(a.selectionStart,a.selectionEnd);}catch(x){}}")
			TEXT("var n=null,o=0,text='',off=-1;try{")
			TEXT("if(document.caretPositionFromPoint){var p=document.caretPositionFromPoint(e.clientX,e.clientY);if(p){n=p.offsetNode;o=p.offset;}}")
			TEXT("else if(document.caretRangeFromPoint){var r=document.caretRangeFromPoint(e.clientX,e.clientY);if(r){n=r.startContainer;o=r.startOffset;}}")
			TEXT("if(n&&n.nodeType===3){")
			// The pointer is on the text itself (not beside it in the same line): one of the two characters at the caret is under it.
			TEXT("var g=document.createRange();g.setStart(n,Math.max(0,o-1));g.setEnd(n,Math.min(n.data.length,o+1));var q=g.getClientRects(),on=false;")
			TEXT("for(var i=0;i<q.length;i++){if(e.clientX>=q[i].left-2&&e.clientX<=q[i].right+2&&e.clientY>=q[i].top-2&&e.clientY<=q[i].bottom+2){on=true;}}")
			TEXT("if(on){")
			// The text of the nearest block around it, so a pair split over inline pieces (a link, bold) is whole.
			TEXT("var b=n.parentNode;while(b&&b!==document.body&&getComputedStyle(b).display.indexOf('inline')===0){b=b.parentNode;}")
			TEXT("var w=document.createTreeWalker(b||n.parentNode,NodeFilter.SHOW_TEXT),t,all='';")
			TEXT("while((t=w.nextNode())){if(t===n){off=all.length+o;}all+=t.data;if(all.length>40000){break;}}")
			TEXT("if(off>=0){var s=Math.max(0,off-80);text=all.substring(s,off+80);off=off-s;}")
			TEXT("}}}catch(x){}")
			TEXT("send({k:'ctx',sel:sel.substring(0,4000),text:text,off:off});e.preventDefault();},true);")
			TEXT("try{window.print=function(){};}catch(x){}")
			TEXT("document.addEventListener('click',function(e){var t=e.target;if(t&&t.tagName==='INPUT'&&t.type==='file'){e.preventDefault();}},true);")
			TEXT("})();");
	}

	TSharedPtr<SPersonalUIWikiWindow> OpenContent();

	/** The console's find verb: the page's first coordinates brought to the middle of the page, their place reported back. */
	FString FindScript(const FString& Token)
	{
		return FString(TEXT("(function(){var T='")) + Token + TEXT("';var re=/\\d{1,3}(\\.\\d+)?\\s*[NS],?\\s*\\d{1,3}(\\.\\d+)?\\s*[EW]/;")
			TEXT("var w=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT),t;while((t=w.nextNode())){var m=re.exec(t.data);")
			TEXT("if(m&&t.parentNode&&t.parentNode.offsetParent!==null){var g=document.createRange();g.setStart(t,m.index);g.setEnd(t,m.index+m[0].length);")
			TEXT("t.parentNode.scrollIntoView({block:'center'});setTimeout(function(){var r=g.getBoundingClientRect();")
			TEXT("console.log(T+JSON.stringify({k:'at',x:r.left+r.width/2,y:r.top+r.height/2,text:m[0]}));},400);return;}}")
			TEXT("console.log(T+JSON.stringify({k:'at',x:-1,y:-1,text:''}));})();");
	}

	/** The console's point verb: the middle of the first link, or of a stretch of plain text, that is in view; reported back as find's place. */
	FString PointScript(const FString& Token, bool bLink)
	{
		return FString(TEXT("(function(){var T='")) + Token + TEXT("';var H=window.innerHeight,W=window.innerWidth,x=-1,y=-1,s='';")
			TEXT("function ok(r){return r&&r.width>6&&r.height>6&&r.top>30&&r.bottom<H-10&&r.left>10&&r.right<W-10;}")
			+ (bLink
				? TEXT("var a=document.querySelectorAll('#mw-content-text a[href],#content a[href],a[href]');for(var i=0;i<a.length;i++){var r=a[i].getBoundingClientRect();")
					TEXT("if(ok(r)&&a[i].textContent.trim().length>2){x=r.left+r.width/2;y=r.top+r.height/2;s=a[i].textContent.trim();break;}}")
				: TEXT("var w=document.createTreeWalker(document.querySelector('#mw-content-text')||document.body,NodeFilter.SHOW_TEXT),t;while((t=w.nextNode())){")
					TEXT("if(t.data.trim().length<12||!t.parentElement||t.parentElement.closest('a,button,input,select,textarea,script,style')){continue;}")
					TEXT("var o=t.data.search(/[^ \\n\\t]/)+3,g=document.createRange();g.setStart(t,o);g.setEnd(t,Math.min(t.data.length,o+4));var r=g.getBoundingClientRect();")
					TEXT("if(ok(r)){x=r.left+r.width/2;y=r.top+r.height/2;s=t.data.substr(o,8);break;}}"))
			+ TEXT("console.log(T+JSON.stringify({k:'at',x:x,y:y,text:s}));})();");
	}

	/** The client's memory and the browser's helper processes (the children of this process named EpicWebHelper), for the measurements. */
	FString ProcessText()
	{
		const uint32 Self = FPlatformProcess::GetCurrentProcessId();
		int32 Helpers = 0;
		uint64 HelperBytes = 0;
		FPlatformProcess::FProcEnumerator Each;
		while (Each.MoveNext())
		{
			const FPlatformProcess::FProcEnumInfo Info = Each.GetCurrent();
			if (Info.GetParentPID() == Self && Info.GetName().StartsWith(TEXT("EpicWebHelper"), ESearchCase::IgnoreCase))
			{
				++Helpers;
				SIZE_T Bytes = 0;
				if (FPlatformProcess::GetApplicationMemoryUsage(Info.GetPID(), &Bytes))
				{
					HelperBytes += Bytes;
				}
			}
		}
		bool bCef = false, bModuleDll = false;
#if PLATFORM_WINDOWS
		bCef = ::GetModuleHandleW(L"libcef.dll") != nullptr;
		bModuleDll = ::GetModuleHandleW(L"UnrealEditor-WebBrowser.dll") != nullptr;
#endif
		const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
		return FString::Printf(TEXT("client memory %d MB (most %d MB), helper processes %d (%d MB), libcef.dll %s, UnrealEditor-WebBrowser.dll %s"), int32(Stats.UsedPhysical >> 20), int32(Stats.PeakUsedPhysical >> 20),
			Helpers, int32(HelperBytes >> 20), bCef ? TEXT("loaded") : TEXT("not loaded"), bModuleDll ? TEXT("loaded") : TEXT("not loaded"));
	}

	TSharedPtr<SPersonalUIWikiWindow> OpenContent()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUIWiki::WindowId);
		const TSharedPtr<SWidget> Content = Frame ? Frame->GetContent() : nullptr;
		return Content && Content->GetType() == FName(TEXT("SPersonalUIWikiWindow")) ? StaticCastSharedPtr<SPersonalUIWikiWindow>(Content) : nullptr;
	}

	void UpdateNavigation()
	{
		FPage& P = Page();
		P.bCanBack = P.Browser && P.Browser->CanGoBack();
		P.bCanForward = P.Browser && P.Browser->CanGoForward();
	}

	void Inject()
	{
		FPage& P = Page();
		if (P.Browser)
		{
			P.Browser->ExecuteJavascript(Script(P.Token));
		}
	}

	void HandleConsole(const FString& Message)
	{
		FPage& P = Page();
		if (P.Token.IsEmpty() || !Message.StartsWith(P.Token, ESearchCase::CaseSensitive))
		{
			return;
		}
		TSharedPtr<FJsonObject> Json;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Message.Mid(P.Token.Len()));
		if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
		{
			return;
		}
		if (Json->GetStringField(TEXT("k")) == TEXT("size"))
		{
			double Ratio = 0.0, Width = 0.0, Scroll = 0.0;
			Json->TryGetNumberField(TEXT("dpr"), Ratio);
			Json->TryGetNumberField(TEXT("w"), Width);
			Json->TryGetNumberField(TEXT("y"), Scroll);
			++P.Probe.Serial;
			P.Probe.DevicePixelRatio = Ratio;
			P.Probe.InnerWidth = FMath::RoundToInt32(Width);
			P.Probe.ScrollY = FMath::RoundToInt32(Scroll);
			PersonalUIWiki::Log(FString::Printf(TEXT("page: device pixel ratio %.3f, inner width %d css px, scrolled %d css px (Interface Scale %d%%, page size %d%%)"), Ratio, P.Probe.InnerWidth, P.Probe.ScrollY, P.Step, P.Size));
			return;
		}
		if (Json->GetStringField(TEXT("k")) == TEXT("at"))
		{
			// The console's find verb: where the page's first coordinates are, in desktop pixels (for a real click of a client run).
			double X = -1.0, Y = -1.0;
			Json->TryGetNumberField(TEXT("x"), X);
			Json->TryGetNumberField(TEXT("y"), Y);
			const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
			const bool bPoint = P.bPointThere;
			P.bPointThere = false;
			if (X < 0.0 || !Content || !Content->GetPage())
			{
				PersonalUIWiki::Log(TEXT("find: nothing of that kind in view on the page"));
				return;
			}
			const FVector2D Origin = FVector2D(Content->GetPage()->GetPaintSpaceGeometry().GetAbsolutePosition());
			const double Factor = PersonalUIWiki::PageFactorNow();
			const FIntPoint At(FMath::RoundToInt32(Origin.X + X * Factor), FMath::RoundToInt32(Origin.Y + Y * Factor));
			PersonalUIWiki::Log(FString::Printf(TEXT("find: '%s' at desktop %d,%d"), *Json->GetStringField(TEXT("text")), At.X, At.Y));
			if (bPoint && FSlateApplication::IsInitialized())
			{
				// A client run: the real pointer is put there, so the cursor over it can be seen and reported.
				FSlateApplication::Get().SetCursorPos(FVector2D(At));
			}
			return;
		}
		if (Json->GetStringField(TEXT("k")) != TEXT("ctx"))
		{
			return;
		}
		FPersonalUIWikiContext Context;
		Context.Selection = Json->GetStringField(TEXT("sel"));
		Context.Text = Json->GetStringField(TEXT("text"));
		double Offset = -1.0;
		Json->TryGetNumberField(TEXT("off"), Offset);
		Context.Offset = Offset >= 0.0 ? int32(Offset) : INDEX_NONE;
		PersonalUIWiki::HandleContext(Context);
	}

	void Bind(const TSharedRef<IWebBrowserWindow>& Browser)
	{
		// Only the wiki: a navigation, a redirect or a frame to another host is refused, and nothing happens.
		Browser->OnBeforeBrowse().BindLambda([](const FString& Url, const FWebNavigationRequest& Request)
		{
			FPage& P = Page();
			if (PersonalUIWiki::AllowsNavigation(Url, P.Host))
			{
				return false;
			}
			++P.Refused;
			PersonalUIWiki::Log(FString::Printf(TEXT("refused: %s %s"), Request.bIsMainFrame ? (Request.bIsRedirect ? TEXT("redirect to") : TEXT("navigation to")) : TEXT("frame"), *Url));
			return true;
		});
		// A new window is never made. An address of the wiki itself that asked for one is opened in the window instead.
		Browser->OnBeforePopup().BindLambda([](FString Url, FString)
		{
			FPage& P = Page();
			if (PersonalUIWiki::IsSameHost(Url, P.Host))
			{
				P.PendingUrl = Url;
				PersonalUIWiki::Log(FString::Printf(TEXT("a new window is not made; %s opens in the window"), *Url));
			}
			else
			{
				++P.Refused;
				PersonalUIWiki::Log(FString::Printf(TEXT("refused: new window to %s"), *Url));
			}
			return true;
		});
		// What a page asks for from another host gets an empty answer (the engine's browser cannot cancel such a request).
		Browser->OnLoadUrl().BindLambda([](const FString& Method, const FString& Url, FString& OutBody)
		{
			FPage& P = Page();
			if (!PersonalUIWiki::AnswersEmpty(Url, P.Host))
			{
				return false;
			}
			++P.AnsweredEmpty;
			OutBody.Reset();
			UE_LOG(LogTemp, Verbose, TEXT("PersonalUI: wiki: answered empty: %s %s"), *Method, *Url);
			return true;
		});
		Browser->OnSuppressContextMenu().BindLambda([] { return true; });
		// The browser's own alert, confirm and prompt windows never show.
		Browser->OnShowDialog().BindLambda([](const TWeakPtr<IWebBrowserDialog>&) { return EWebBrowserDialogEventResponse::Ignore; });
		// A key the page did not use goes no further (never to the game or the interface).
		Browser->OnUnhandledKeyDown().BindLambda([](const FKeyEvent&) { return true; });
		Browser->OnUnhandledKeyUp().BindLambda([](const FKeyEvent&) { return true; });
		Browser->OnUnhandledKeyChar().BindLambda([](const FCharacterEvent&) { return true; });
		Browser->OnConsoleMessage().BindLambda([](const FString& Message, const FString&, int32, EWebBrowserConsoleLogSeverity) { HandleConsole(Message); });
		Browser->OnUrlChanged().AddLambda([](FString)
		{
			UpdateNavigation();
			Inject();
		});
		Browser->OnDocumentStateChanged().AddLambda([](EWebBrowserDocumentState State)
		{
			UpdateNavigation();
			if (State == EWebBrowserDocumentState::Completed)
			{
				Inject();
			}
		});
		Browser->OnShowPopup().AddLambda([](const FIntRect& Rect)
		{
			Page().bPopup = true;
			Page().Popup = Rect;
		});
		Browser->OnDismissPopup().AddLambda([] { Page().bPopup = false; });
	}

	void Release()
	{
		FPage& P = Page();
		if (P.Browser)
		{
			P.Browser->OnBeforeBrowse().Unbind();
			P.Browser->OnBeforePopup().Unbind();
			P.Browser->OnLoadUrl().Unbind();
			P.Browser->OnConsoleMessage().Unbind();
			P.Browser->CloseBrowser(false);
			P.Browser.Reset();
			PersonalUIWiki::ClearBrowserCursor();
		}
		P.bCanBack = P.bCanForward = P.bPopup = false;
		P.PendingUrl.Reset();
	}

	void Make(const FString& Url)
	{
		FPage& P = Page();
		Release();
		if (P.bNoBrowser || Url.IsEmpty())
		{
			return;
		}
		P.Step = PersonalUIScale::Step();
		P.Size = PersonalUIWiki::PageSize();
		P.Token = FString(TEXT("PersonalWiki:")) + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(":");
		if (!P.ScaleNative)
		{
			P.ScaleNative = MakeShared<FScaleWindow>();
			P.ScaleHost = SNew(SWindow);
			P.ScaleHost->SetNativeWindow(P.ScaleNative.ToSharedRef());
		}
		P.ScaleNative->SetDPIScaleFactor(PersonalUIWiki::PageFactor(P.Step, P.Size));
		P.Browser = PersonalUIWikiBrowser::Make(Url, PersonalUIWiki::PageGround());
		if (!P.Browser)
		{
			P.bNoBrowser = true;
			PersonalUIWiki::Log(TEXT("no browser can be made here; the page stays empty"));
			return;
		}
		P.HoldFrames = 8;
		P.Browser->SetParentWindow(P.ScaleHost);
		P.Browser->SetSupportsMouseWheel(true);
		Bind(P.Browser.ToSharedRef());
	}

	/** The browser on the kept address, made when the window first needs it. */
	void Ensure()
	{
		FPage& P = Page();
		if (P.Browser || P.bNoBrowser || PersonalUIWiki::Address().IsEmpty())
		{
			return;
		}
		P.Host = PersonalUIWiki::HostOf(PersonalUIWiki::Address());
		P.SeenAddress = PersonalUIWiki::Address();
		Make(PersonalUIWiki::Address());
	}

	/** While the window shows the page: a waiting address, and a new Interface Scale step (the browser is made again on its page). */
	void PageFrame()
	{
		FPage& P = Page();
		if (!P.Browser)
		{
			return;
		}
		if (P.Step != PersonalUIScale::Step())
		{
			const FString Url = PersonalUIWiki::PageUrl();
			PersonalUIWiki::Log(FString::Printf(TEXT("Interface Scale %d%%: the page is made again"), PersonalUIScale::Step()));
			Make(PersonalUIWiki::AllowsNavigation(Url, P.Host) && PersonalUIWiki::IsSameHost(Url, P.Host) ? Url : PersonalUIWiki::Address());
			return;
		}
		if (P.Size != PersonalUIWiki::PageSize())
		{
			// A new page size: the living browser gets the new device scale factor (it reads it from its parent window when it is next
			// given its size, which the page's frame does right after this). The page, its history and its place on it stay.
			P.Size = PersonalUIWiki::PageSize();
			P.ScaleNative->SetDPIScaleFactor(PersonalUIWiki::PageFactor(P.Step, P.Size));
			PersonalUIWiki::Log(FString::Printf(TEXT("page size %d%%: the page is laid out again at %.3f"), P.Size, PersonalUIWiki::PageFactorNow()));
		}
		if (!P.PendingUrl.IsEmpty())
		{
			const FString Url = MoveTemp(P.PendingUrl);
			P.PendingUrl.Reset();
			P.Browser->LoadURL(Url);
		}
	}

	/** The minimized state, kept with the window's place and size. */
	void KeepMinimized(bool bMinimized)
	{
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		const FPersonalUIWindowSaved* Kept = Desk.FindSaved(PersonalUIWiki::WindowId);
		if ((Kept && Kept->bMinimized) == bMinimized)
		{
			return;
		}
		FPersonalUIWindowSaved State = Kept ? *Kept : FPersonalUIWindowSaved();
		State.bMinimized = bMinimized;
		Desk.SetSaved(PersonalUIWiki::WindowId, &State);
		PersonalUIWindows::Save();
	}

	/** The small frame on the desk while the window is minimized (and the option is on), at its place; else off it. */
	void SyncMinimized()
	{
		FPage& P = Page();
		const TCHAR* Id = PersonalUIWiki::MinimizedId;
		if (!PersonalUIWiki::IsOn() || !PersonalUIWindows::HasLayer() || !PersonalUIWiki::IsMinimized())
		{
			if (P.bMinShown)
			{
				P.bMinShown = false;
				P.MinAt.Reset();
				if (PersonalUIWindows::IsOpen(Id))
				{
					PersonalUIWindows::Close(Id, TEXT("wiki"));
				}
			}
			return;
		}
		if (!P.bMinShown || !PersonalUIWindows::IsOpen(Id))
		{
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id);
			const TSharedRef<SWidget> Content = Frame && Frame->GetContent() ? Frame->GetContent().ToSharedRef() : StaticCastSharedRef<SWidget>(SNew(SPersonalUIChatMinimized)
				.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIWiki::SetMinimized(false, TEXT("the minimized frame's button")); })));
			PersonalUIWindows::Open(PersonalUIWiki::MinimizedSpec(), Content);
			P.bMinShown = true;
			P.MinAt.Reset();
		}
		// It follows the window's saved place (a screen or step change).
		const FIntPoint At = PersonalUIWiki::MinimizedPlace();
		if (!P.MinAt.IsSet() || P.MinAt.GetValue() != At)
		{
			P.MinAt = At;
			PersonalUIWindows::Desk().MoveTo(Id, At);
		}
	}

	void OnWindowClosed(const FString& Source)
	{
		FPage& P = Page();
		// The keyboard goes back to the game if the page had it.
		if (FSlateApplication::IsInitialized())
		{
			const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetKeyboardFocusedWidget();
			if (Focus && Focus->GetType() == FName(TEXT("SPersonalUIWikiEditableTextPage")))
			{
				FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);
				FSlateApplication::Get().SetAllUserFocusToGameViewport();
			}
		}
		// The page stays (the window opened again shows it), hidden: it draws nothing while the window is closed.
		if (P.Browser)
		{
			P.Browser->SetIsDisabled(true);
		}
		// Nothing of the browser's cursor stays.
		PersonalUIWiki::ClearBrowserCursor();
		PersonalUIWiki::Log(FString::Printf(TEXT("the window is closed (%s)"), *Source));
	}
}

using namespace PersonalUIWikiData;

// --- The rules ---------------------------------------------------------------------------------------------------------------------

namespace PersonalUIWiki
{
bool AllowsNavigation(const FString& Url, const FString& InHost)
{
	if (IsSameHost(Url, InHost))
	{
		return true;
	}
	const FString Text = Url.TrimStartAndEnd().ToLower();
	// The browser's own pages, which have no network address: an empty page, a frame's inline document, the error page.
	return Text == TEXT("about:blank") || Text == TEXT("about:srcdoc") || Text.StartsWith(TEXT("chrome-error://"));
}

bool AnswersEmpty(const FString& Url, const FString& InHost)
{
	FString Scheme, Host;
	const FString Text = Url.TrimStartAndEnd();
	if (Text.StartsWith(TEXT("blob:"), ESearchCase::IgnoreCase) || Text.StartsWith(TEXT("data:"), ESearchCase::IgnoreCase) || Text.StartsWith(TEXT("about:"), ESearchCase::IgnoreCase))
	{
		// Inline data, which asks nothing of the network (a blob's address names the page that made it).
		return false;
	}
	if (!SchemeAndHost(Url, Scheme, Host))
	{
		// No host: inline data (data:, blob:, about:), which asks nothing of the network.
		return false;
	}
	if (Scheme == TEXT("http") || Scheme == TEXT("https"))
	{
		return !IsSameHost(Url, InHost);
	}
	// The browser's own schemes carry no outside host; any other scheme with a host (ws, wss, ftp) is an outside request.
	return Scheme != TEXT("chrome-error") && Scheme != TEXT("chrome") && Scheme != TEXT("devtools") && Scheme != TEXT("blob");
}

bool ContextCoordinates(const FPersonalUIWikiContext& Context, FString& OutText, FVector2D& OutCoordinates)
{
	FString Found;
	if (!Context.Selection.TrimStartAndEnd().IsEmpty())
	{
		const TArray<ACEWaypoint::FLink> Links = ACEWaypoint::FindCoordinates(Context.Selection);
		if (Links.Num())
		{
			Found = Context.Selection.Mid(Links[0].Begin, Links[0].End - Links[0].Begin);
		}
	}
	else if (Context.Offset != INDEX_NONE && !Context.Text.IsEmpty())
	{
		for (const ACEWaypoint::FLink& Link : ACEWaypoint::FindCoordinates(Context.Text))
		{
			if (Context.Offset >= Link.Begin && Context.Offset <= Link.End)
			{
				Found = Context.Text.Mid(Link.Begin, Link.End - Link.Begin);
				break;
			}
		}
	}
	if (Found.IsEmpty() || !ACEWaypoint::Parse(Found, OutCoordinates))
	{
		return false;
	}
	OutText = Found;
	return true;
}

TArray<FString> ContextRows(const FPersonalUIWikiContext& Context)
{
	TArray<FString> Rows;
	if (!Context.Selection.TrimStartAndEnd().IsEmpty())
	{
		Rows.Add(TEXT("Copy"));
	}
	FString Text;
	FVector2D Coordinates;
	if (ContextCoordinates(Context, Text, Coordinates))
	{
		Rows.Add(TEXT("Add to Waypoint"));
	}
	return Rows;
}

void CopySelection(const FPersonalUIWikiContext& Context)
{
	if (Page().TestClipboard)
	{
		Page().TestClipboard(Context.Selection);
		return;
	}
	FPlatformApplicationMisc::ClipboardCopy(*Context.Selection);
}

bool AddToWaypoint(const FPersonalUIWikiContext& Context)
{
	FString Text;
	FVector2D Coordinates;
	if (!ContextCoordinates(Context, Text, Coordinates))
	{
		return false;
	}
	// As a coordinate link: the destination and the Map page's view centered on it (the page is not opened); then the zoom.
	PersonalUIWorld::GoTo(Coordinates, FString(), 0, TEXT("wiki"));
	PersonalUIWorld::SetZoomMeters(false, WaypointZoomMeters, TEXT("wiki"));
	Log(FString::Printf(TEXT("Add to Waypoint: %s"), *Text));
	return true;
}

void SetClipboardForTests(TFunction<void(const FString&)> Copy)
{
	Page().TestClipboard = MoveTemp(Copy);
}

EMouseCursor::Type PageCursor(EMouseCursor::Type Reported)
{
	// Whatever the browser reports (a hand, a text beam, arrows, none): the game's regular cursor. A link shows its own underline.
	return EMouseCursor::Default;
}

void ClearBrowserCursor()
{
	FPage& P = Page();
	++P.CursorClears;
	if (P.TestCursorClear)
	{
		P.TestCursorClear();
		return;
	}
	if (const TSharedPtr<ICursor> Cursor = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetPlatformCursor() : nullptr)
	{
		Cursor->SetTypeShape(EMouseCursor::Custom, nullptr);
	}
}

int32 NumCursorClears()
{
	return Page().CursorClears;
}

void SetCursorForTests(TFunction<void()> Clear)
{
	Page().TestCursorClear = MoveTemp(Clear);
}

FColor PageGround()
{
	return FColor(10, 10, 11);
}

FPersonalUIWindowSpec MakeSpec()
{
	FPersonalUIWindowSpec S;
	S.Id = WindowId;
	// No title bar of the frame's: the head is the content's own (the title line with its gems, and Close). No Pin.
	S.bFullFrame = false;
	S.bClose = false;
	S.bPin = false;
	S.Resize = EPersonalUIResize::All;
	// The whole window 1024 by 768 at first and never under 480 by 360 (interim limits); the frame is 4 css px on each side.
	// No maximum: the screen.
	const double Frame = 2.0 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, 100);
	S.DefaultInsideCss = FVector2D(DefaultWidthCss - Frame, DefaultHeightCss - Frame);
	S.MinInsideCss = FVector2D(MinWidthCss - Frame, MinHeightCss - Frame);
	S.DefaultPlace = FVector2D(0.5, 0.5);
	S.bSnaps = true;
	// The head moves the window; the gems and Close keep their presses.
	S.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(HeadCss, Step); };
	S.OnClosed = [](const FString& Source) { OnWindowClosed(Source); };
	return S;
}

FPersonalUIWindowSpec MinimizedSpec()
{
	// As the chat's small frame (PersonalUIChat::MinimizedSpec): its own look, behind the windows, never moved or sized by the pointer.
	FPersonalUIWindowSpec S;
	S.Id = MinimizedId;
	S.bOwnLook = true;
	S.bHud = true;
	S.bNoEscape = true;
	S.bPin = false;
	S.bClose = false;
	S.bSnaps = false;
	S.Resize = EPersonalUIResize::None;
	S.bFixed = true;
	S.bOwnSave = true;
	S.FramePxAt = [](int32 Step) { return PersonalUIChatWidgets::FramePx(Step); };
	S.InsidePxAt = [](int32 Step)
	{
		const int32 Side = PersonalUIChat::MinimizedSidePx(Step) - 2 * PersonalUIChatWidgets::FramePx(Step);
		return FIntPoint(Side, Side);
	};
	S.DefaultInsideCss = FVector2D(28.0, 28.0);
	S.DefaultPlace = FVector2D(1.0, 0.0);
	return S;
}

FIntPoint MinimizedPlace()
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!Desk.FindSpec(WindowId))
	{
		// The window was not shown yet in this run (minimized from the start): the desk learns its spec, so its rectangle is its saved place.
		Desk.Open(MakeSpec());
		Desk.Close(WindowId);
	}
	const int32 Step = FMath::Max(1, Desk.GetStep());
	const FIntRect Body = Desk.BodyRect(WindowId);
	return Body.Min + SPersonalUIWikiWindow::LayoutFor(Body.Size(), Step).Minimize.Min - SPersonalUIChatMinimized::ButtonPx(Step).Min;
}

bool IsWindowOpen()
{
	return PersonalUIWindows::IsOpen(WindowId);
}

bool IsMinimized()
{
	const FPersonalUIWindowSaved* Kept = PersonalUIWindows::Desk().FindSaved(WindowId);
	return Kept && Kept->bMinimized;
}

bool IsWindowOpenOrMinimized()
{
	return IsWindowOpen() || (IsOn() && IsMinimized());
}

void SetMinimized(bool bMinimized, const TCHAR* Why)
{
	if (bMinimized == IsMinimized())
	{
		return;
	}
	if (!bMinimized)
	{
		// Back at its place and size, on the page it was on.
		OpenWindow(Why);
		return;
	}
	if (!IsOn() || !IsWindowOpen())
	{
		return;
	}
	KeepMinimized(true);
	// Off the desk as a closed window is: the keyboard back with the game, the page kept and hidden, nothing of its cursor left.
	PersonalUIWindows::Close(WindowId, TEXT("minimize"));
	SyncMinimized();
	Log(FString::Printf(TEXT("minimized (%s)"), Why ? Why : TEXT("")));
}

void OpenWindow(const TCHAR* Why)
{
	if (!IsOn() || !PersonalUIWindows::HasLayer())
	{
		return;
	}
	if (IsMinimized())
	{
		KeepMinimized(false);
		SyncMinimized();
		Log(FString::Printf(TEXT("back from minimized (%s)"), Why ? Why : TEXT("")));
	}
	if (IsWindowOpen())
	{
		PersonalUIWindows::Raise(WindowId);
		return;
	}
	PersonalUIWindows::Open(MakeSpec(), SNew(SPersonalUIWikiWindow));
	// First open in a run of the client: the entered address. Opened again: the page it was on.
	Ensure();
	if (Page().Browser)
	{
		Page().Browser->SetIsDisabled(false);
	}
	Log(FString::Printf(TEXT("the window is open (%s): %s"), Why ? Why : TEXT(""), Page().Browser ? *PageUrl() : TEXT("no page")));
}

void CloseWindow(const TCHAR* Why)
{
	if (IsMinimized())
	{
		// A minimized window that is closed (the option off, the console) is closed, not minimized: the small frame goes.
		KeepMinimized(false);
		SyncMinimized();
		Log(FString::Printf(TEXT("the minimized window is closed (%s)"), Why ? Why : TEXT("")));
	}
	if (IsWindowOpen())
	{
		PersonalUIWindows::Close(WindowId, Why ? Why : TEXT("close"));
	}
}

TSharedPtr<IWebBrowserWindow> Browser()
{
	return Page().Browser;
}

FString WikiHost()
{
	return Page().Host;
}

FString PageUrl()
{
	return Page().Browser ? Page().Browser->GetUrl() : FString();
}

bool CanGoBack()
{
	return Page().bCanBack;
}

bool CanGoForward()
{
	return Page().bCanForward;
}

void GoBack()
{
	if (Page().Browser && Page().Browser->CanGoBack())
	{
		Page().Browser->GoBack();
	}
}

void GoForward()
{
	if (Page().Browser && Page().Browser->CanGoForward())
	{
		Page().Browser->GoForward();
	}
}

void Reload()
{
	if (Page().Browser)
	{
		Page().Browser->Reload();
	}
	else
	{
		// No page yet (an address entered after the window opened, or the first try failed): made now.
		Ensure();
	}
}

void GoHome()
{
	if (Address().IsEmpty())
	{
		return;
	}
	if (Page().Browser)
	{
		Page().Browser->LoadURL(Address());
	}
	else
	{
		Ensure();
	}
}

float PageFactor(int32 Step, int32 PageSizePercent)
{
	return FMath::Max(1, Step) / 100.f * FMath::Max(1, PageSizePercent) / 100.f;
}

float PageFactorNow()
{
	const FPage& P = Page();
	return P.Browser ? PageFactor(P.Step, P.Size) : 1.f;
}

void AskProbe()
{
	const FPage& P = Page();
	if (P.Browser)
	{
		P.Browser->ExecuteJavascript(FString(TEXT("console.log('")) + P.Token + TEXT("'+JSON.stringify({k:'size',dpr:window.devicePixelRatio,w:window.innerWidth,y:window.scrollY}));"));
	}
}

const FPersonalUIWikiProbe& Probe()
{
	return Page().Probe;
}

void HandleContext(const FPersonalUIWikiContext& Context)
{
	FPage& P = Page();
	P.LastContext = Context;
	const TArray<FString> Rows = ContextRows(Context);
	Log(FString::Printf(TEXT("right click: %d characters selected, %s under the pointer; rows: %s"), Context.Selection.Len(),
		Context.Text.IsEmpty() ? TEXT("no text") : TEXT("text"), Rows.Num() ? *FString::Join(Rows, TEXT(", ")) : TEXT("none (no menu)")));
	const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
	if (!Content || Rows.IsEmpty())
	{
		// A menu with no row is not opened.
		return;
	}
	TArray<FPersonalUIMenuItem> Items;
	for (const FString& Row : Rows)
	{
		FPersonalUIMenuItem Item;
		Item.Text = Row;
		if (Row == TEXT("Copy"))
		{
			Item.OnPicked = FSimpleDelegate::CreateLambda([Context] { CopySelection(Context); });
		}
		else
		{
			Item.OnPicked = FSimpleDelegate::CreateLambda([Context] { AddToWaypoint(Context); });
		}
		Items.Add(Item);
	}
	Content->OpenMenu(Items, FSlateApplication::IsInitialized() ? FVector2D(FSlateApplication::Get().GetCursorPos()) : FVector2D::ZeroVector);
}

int32 NumRefused()
{
	return Page().Refused;
}

int32 NumAnsweredEmpty()
{
	return Page().AnsweredEmpty;
}

FString Describe()
{
	const FPage& P = Page();
	return FString::Printf(TEXT("option %s, address '%s', window %s, page size %d%%, browser module %s, browsers made %d, page '%s'%s, back %d, forward %d, refused %d, answered empty %d"),
		IsOn() ? TEXT("on") : TEXT("off"), *Address(), IsWindowOpen() ? TEXT("open") : IsMinimized() ? TEXT("minimized") : TEXT("closed"), PageSize(), PersonalUIWikiBrowser::IsModuleLoaded() ? TEXT("loaded") : TEXT("not loaded"),
		PersonalUIWikiBrowser::NumMade(), *PageUrl(), P.Browser && P.Browser->IsLoading() ? TEXT(" (loading)") : TEXT(""), P.bCanBack ? 1 : 0, P.bCanForward ? 1 : 0, P.Refused, P.AnsweredEmpty);
}

void Tick()
{
	FPage& P = Page();
	if (IsOn() || P.bMinShown)
	{
		// A minimized window's small frame, kept on the desk at its place. With the option off this is one flag looked at.
		SyncMinimized();
	}
	if (P.Browser)
	{
		// The browser reports a cursor when it likes (also after the pointer left the page or the window closed): its shape is taken
		// back every frame a browser lives. Without a browser (the option off, the window never opened) this is one pointer looked at.
		ClearBrowserCursor();
	}
	// Nothing changed (the usual frame, and every frame with the option off and the window never opened): two numbers compared.
	if (P.SeenSerial == Serial())
	{
		return;
	}
	P.SeenSerial = Serial();
	if (!IsOn())
	{
		// The option off: the window is closed already (SetOn); the page's browser is let go.
		if (P.Browser)
		{
			Release();
			Log(TEXT("the option is off: the page is let go"));
		}
		P.SeenAddress.Reset();
		return;
	}
	if (P.SeenAddress != Address())
	{
		// A changed address is opened at once.
		P.SeenAddress = Address();
		P.Host = HostOf(Address());
		if (P.Browser)
		{
			if (Address().IsEmpty())
			{
				Release();
			}
			else
			{
				P.Browser->LoadURL(Address());
			}
		}
		else if (IsWindowOpen())
		{
			Ensure();
		}
	}
}

void ResetPageForTests()
{
	FPage& P = Page();
	Release();
	P.bNoBrowser = false;
	P.Host.Reset();
	P.SeenSerial = INDEX_NONE;
	P.SeenAddress.Reset();
	P.Refused = P.AnsweredEmpty = 0;
	P.LastContext = FPersonalUIWikiContext();
	P.Probe = FPersonalUIWikiProbe();
	P.TestClipboard = nullptr;
	P.CursorClears = 0;
	P.bMinShown = false;
	P.MinAt.Reset();
	P.TestCursorClear = nullptr;
}

namespace
{
	/**
	 * Long check fixes (plan 46): a client run's record of the frames while a page loads. For <frames> frames from the command, each
	 * frame's time and whether the page was loading; with <every> over 0, a screenshot (with the interface) every <every> frames to
	 * Saved/Screenshots/<name>/<n>.png, the next one only after the last was written. Run-only; costs nothing until asked.
	 */
	struct FBurst
	{
		FString Name;
		int32 Frames = 0, Every = 0, Seen = 0, Shots = 0, LastShotFrame = -1000;
		TArray<float> Ms, Game, Render, Gpu;
		TArray<bool> Loading;
		FTSTicker::FDelegateHandle Handle;
	};
	FBurst& Burst()
	{
		static FBurst B;
		return B;
	}

	bool BurstFrame(float)
	{
		FBurst& B = Burst();
		B.Ms.Add(float(FApp::GetDeltaTime() * 1000.0));
		B.Game.Add(float(FPlatformTime::ToMilliseconds(GGameThreadTime)));
		B.Render.Add(float(FPlatformTime::ToMilliseconds(GRenderThreadTime)));
		B.Gpu.Add(float(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())));
		B.Loading.Add(Page().Browser && Page().Browser->IsLoading());
		++B.Seen;
		if (B.Every > 0 && B.Seen - B.LastShotFrame >= B.Every && !FScreenshotRequest::IsScreenshotRequested())
		{
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / B.Name / FString::Printf(TEXT("%03d_f%03d.png"), B.Shots, B.Seen));
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
			FScreenshotRequest::RequestScreenshot(Path, true, false, false, FIntRect(), true);
			++B.Shots;
			B.LastShotFrame = B.Seen;
		}
		if (B.Seen < B.Frames)
		{
			return true;
		}
		// The record: the frames before, while and after the page loaded.
		float Sum = 0.f, Most = 0.f, LoadSum = 0.f, LoadMost = 0.f;
		int32 LoadFrames = 0, Over = 0, First = -1, Last = -1;
		FString Times;
		for (int32 I = 0; I < B.Ms.Num(); ++I)
		{
			Sum += B.Ms[I];
			Most = FMath::Max(Most, B.Ms[I]);
			Over += B.Ms[I] > 33.4f ? 1 : 0;
			if (B.Loading[I])
			{
				LoadSum += B.Ms[I];
				LoadMost = FMath::Max(LoadMost, B.Ms[I]);
				++LoadFrames;
				First = First < 0 ? I : First;
				Last = I;
			}
			Times += FString::Printf(TEXT("%s%.1f/%.1f/%.1f/%.1f%s"), I ? TEXT(" ") : TEXT(""), B.Ms[I], B.Game[I], B.Render[I], B.Gpu[I], B.Loading[I] ? TEXT("L") : TEXT(""));
		}
		Log(FString::Printf(TEXT("burst %s: %d frames, average %.2f ms (most %.1f, %d over 33.4 ms); loading in frames %d to %d (%d frames, average %.2f ms, most %.1f); %d pictures"),
			*B.Name, B.Ms.Num(), B.Ms.Num() ? Sum / B.Ms.Num() : 0.f, Most, Over, First, Last, LoadFrames, LoadFrames ? LoadSum / LoadFrames : 0.f, LoadMost, B.Shots));
		Log(FString::Printf(TEXT("burst %s times (ms: frame/game/render/GPU, L while loading): %s"), *B.Name, *Times));
		B.Handle.Reset();
		return false;
	}

	void StartBurst(int32 Frames, int32 Every, const FString& Name)
	{
		FBurst& B = Burst();
		if (B.Handle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(B.Handle);
		}
		B = FBurst();
		B.Name = Name.IsEmpty() ? FString(TEXT("burst")) : Name;
		B.Frames = FMath::Clamp(Frames, 1, 5000);
		B.Every = FMath::Max(0, Every);
		B.Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&BurstFrame), 0.f);
		Log(FString::Printf(TEXT("burst %s: %d frames, a picture every %d"), *B.Name, B.Frames, B.Every));
	}

	FAutoConsoleCommand WikiCommand(TEXT("personal.UI.Wiki"),
		TEXT("The wiki window: open, close, toggle, on, off, address <address>, go <address on the wiki's host>, back, forward, reload, home, minimize, restore, point link or point text (the real pointer onto the first link or plain text in view), cursor (what the browser reported and what is shown), size [<percent>, +, - or 0] (the page's size; then the page says its device pixel ratio, inner width and scroll place), scroll <css px>, where (the window's pieces in desktop pixels), find (the page's first coordinates brought into view, their place in desktop pixels), probe (the page asks for things on another private host; the counts show them refused), state (with the client's memory and the browser's helper processes), burst <frames> <every> <name> (each frame's time while a page loads, a picture every <every> frames). Everything is written to the log."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("state"));
			const FString Rest = Args.Num() > 1 ? Args[1] : FString();
			if (Verb == TEXT("open")) { OpenWindow(TEXT("console")); }
			else if (Verb == TEXT("close")) { CloseWindow(TEXT("console")); }
			else if (Verb == TEXT("toggle")) { ToggleWindow(TEXT("console")); }
			else if (Verb == TEXT("on")) { SetOn(true, TEXT("console")); }
			else if (Verb == TEXT("off")) { SetOn(false, TEXT("console")); }
			else if (Verb == TEXT("address")) { SetAddressText(Rest, TEXT("console")); }
			else if (Verb == TEXT("back")) { GoBack(); }
			else if (Verb == TEXT("forward")) { GoForward(); }
			else if (Verb == TEXT("reload")) { Reload(); }
			else if (Verb == TEXT("home")) { GoHome(); }
			else if (Verb == TEXT("minimize")) { SetMinimized(true, TEXT("console")); }
			else if (Verb == TEXT("restore")) { SetMinimized(false, TEXT("console")); }
			else if (Verb == TEXT("size"))
			{
				if (Rest == TEXT("+")) { StepPageSize(1, TEXT("console")); }
				else if (Rest == TEXT("-")) { StepPageSize(-1, TEXT("console")); }
				else if (Rest == TEXT("0")) { ResetPageSize(TEXT("console")); }
				else if (!Rest.IsEmpty()) { SetPageSize(FCString::Atoi(*Rest), TEXT("console")); }
				AskProbe();
			}
			else if (Verb == TEXT("scroll"))
			{
				if (Page().Browser)
				{
					Page().Browser->ExecuteJavascript(FString::Printf(TEXT("window.scrollTo(0,%d);"), FCString::Atoi(*Rest)));
				}
			}
			else if (Verb == TEXT("go"))
			{
				// The same rule as a link in a page: only the wiki's own host.
				if (Page().Browser && IsSameHost(Rest, Page().Host))
				{
					Page().Browser->LoadURL(Rest);
				}
				else
				{
					Log(FString::Printf(TEXT("go: '%s' is not on the wiki's host (or there is no page)"), *Rest));
				}
			}
			else if (Verb == TEXT("point"))
			{
				// A client run: the real pointer onto the first link in view (point link) or onto plain text (point text).
				if (Page().Browser)
				{
					Page().bPointThere = true;
					Page().Browser->ExecuteJavascript(PointScript(Page().Token, Rest.ToLower() == TEXT("link")));
				}
			}
			else if (Verb == TEXT("cursor"))
			{
				// A client run: what the browser reported at the page's last cursor query and what was shown; the system cursor's type now.
				const FPage& P = Page();
				const TSharedPtr<ICursor> Cursor = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetPlatformCursor() : nullptr;
				const FVector2D At = FSlateApplication::IsInitialized() ? FVector2D(FSlateApplication::Get().GetCursorPos()) : FVector2D::ZeroVector;
				const TSharedPtr<SPersonalUIWikiWindow> Open = OpenContent();
				const bool bOver = Open && Open->GetPage() && Open->GetPage()->GetPaintSpaceGeometry().IsUnderLocation(At);
				auto Name = [](int32 Type)
				{
					switch (Type)
					{
					case EMouseCursor::None: return FString(TEXT("none"));
					case EMouseCursor::Default: return FString(TEXT("the regular cursor"));
					case EMouseCursor::TextEditBeam: return FString(TEXT("a text beam"));
					case EMouseCursor::Hand: return FString(TEXT("the hand"));
					case EMouseCursor::Custom: return FString(TEXT("the engine's Custom type (on Windows: a hand or one of the browser's other shapes)"));
					default: return Type < 0 ? FString(TEXT("nothing yet")) : FString::Printf(TEXT("type %d"), Type);
					}
				};
				Log(FString::Printf(TEXT("cursor: pointer at %d,%d, %s the page; the page's last query: the browser reported %s, shown: %s; the system cursor now: %s (Custom with no shape while the game's drawn cursor shows)"),
					FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y), bOver ? TEXT("over") : TEXT("not over"), *Name(P.CursorReported), *Name(P.CursorShown),
					*Name(Cursor ? int32(Cursor->GetType()) : -1)));
			}
			else if (Verb == TEXT("burst"))
			{
				// burst <frames> <every> <name>: the frames while a page loads (a client run; plan 46).
				StartBurst(FCString::Atoi(*Rest), Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0, Args.Num() > 3 ? Args[3] : FString());
			}
			else if (Verb == TEXT("find"))
			{
				if (Page().Browser)
				{
					Page().Browser->ExecuteJavascript(FindScript(Page().Token));
				}
			}
			else if (Verb == TEXT("probe"))
			{
				// A check of "only the wiki" in the real browser: the page itself asks for a picture, a frame, a new window and a
				// navigation on another private host (10.255.255.1, never the internet). The counts in the state line then show them
				// refused or answered empty, and the page's address stays.
				if (Page().Browser)
				{
					Page().Browser->ExecuteJavascript(TEXT("(function(){var h='http://10.255.255.1/personal-wiki-probe';new Image().src=h+'.png';")
						TEXT("var f=document.createElement('iframe');f.src=h+'-frame';f.style.display='none';document.body.appendChild(f);")
						TEXT("try{window.open(h+'-window');}catch(x){}setTimeout(function(){location.href=h+'-away';},500);})();"));
				}
			}
			else if (Verb == TEXT("where"))
			{
				const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
				if (IsMinimized())
				{
					const FIntRect At = PersonalUIWindows::Desk().Rect(MinimizedId);
					Log(FString::Printf(TEXT("where minimized: %d,%d %d x %d (desk pixels), middle %d,%d"), At.Min.X, At.Min.Y, At.Width(), At.Height(), (At.Min.X + At.Max.X) / 2, (At.Min.Y + At.Max.Y) / 2));
				}
				else if (!Content)
				{
					Log(TEXT("where: the window is not open"));
				}
				else
				{
					auto Line = [](const TCHAR* Name, const TSharedPtr<SWidget>& Widget)
					{
						if (Widget)
						{
							const FGeometry& G = Widget->GetPaintSpaceGeometry();
							const FVector2D At = G.GetAbsolutePosition(), Size = G.GetAbsoluteSize();
							Log(FString::Printf(TEXT("where %s: %d,%d %d x %d, middle %d,%d"), Name, FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y), FMath::RoundToInt32(Size.X),
								FMath::RoundToInt32(Size.Y), FMath::RoundToInt32(At.X + Size.X / 2), FMath::RoundToInt32(At.Y + Size.Y / 2)));
						}
					};
					Line(TEXT("page"), Content->GetPage());
					Line(TEXT("back"), Content->GetGem(0));
					Line(TEXT("forward"), Content->GetGem(1));
					Line(TEXT("reload"), Content->GetGem(2));
					Line(TEXT("home"), Content->GetGem(3));
					Line(TEXT("minimize"), Content->GetMinimizeButton());
					Line(TEXT("close"), Content->GetCloseButton());
				}
			}
			const TSharedPtr<SPersonalUIWikiWindow> Shown = OpenContent();
			Log(FString::Printf(TEXT("state: %s; the page %s the keyboard; %s"), *Describe(), Shown && Shown->GetPage() && Shown->GetPage()->HasKeyboard() ? TEXT("has") : TEXT("does not have"), *ProcessText()));
		}));
}
}

// --- The page ----------------------------------------------------------------------------------------------------------------------

SPersonalUIWikiEditableTextPage::~SPersonalUIWikiEditableTextPage()
{
}

void SPersonalUIWikiEditableTextPage::Construct(const FArguments& InArgs)
{
	Step = PersonalUIScale::Step();
	View = MakeShared<FPicture>(false);
	PopupView = MakeShared<FPicture>(true);
	SetCanTick(true);
	// The picture is drawn at its own size from the top left; what is past the page's box (while the window is sized) is cut off.
	SetClipping(EWidgetClipping::ClipToBounds);
	// The wheel scrolls the page, and not the camera.
	PersonalUIWheel::MarkUsesWheel(SharedThis(this));
	// A click outside the page gives the keyboard back to the game.
	const TWeakPtr<SPersonalUIWikiEditableTextPage> Weak = SharedThis(this);
	PersonalUIControls::AddPressListener(Weak, [Weak](FVector2D Absolute)
	{
		const TSharedPtr<SPersonalUIWikiEditableTextPage> Self = Weak.Pin();
		if (Self && Self->HasKeyboard() && !Self->GetPaintSpaceGeometry().IsUnderLocation(Absolute))
		{
			Self->ReleaseKeyboard();
		}
	});
}

bool SPersonalUIWikiEditableTextPage::HasKeyboard() const
{
	return HasKeyboardFocus();
}

void SPersonalUIWikiEditableTextPage::ReleaseKeyboard()
{
	if (!FSlateApplication::IsInitialized() || !HasKeyboard())
	{
		return;
	}
	// As the client's own text entries do: the keyboard goes back to the game's viewport.
	FSlateApplication& Slate = FSlateApplication::Get();
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	Slate.SetAllUserFocusToGameViewport();
	PersonalUIWiki::Log(TEXT("the keyboard is back with the game"));
}

bool SPersonalUIWikiEditableTextPage::IsBlockedKey(const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::F12)
	{
		return true;
	}
	if (Event.IsControlDown() && (Key == EKeys::P || Key == EKeys::S || Key == EKeys::O || Key == EKeys::U || Key == EKeys::J || Key == EKeys::N || Key == EKeys::T))
	{
		return true;
	}
	return Event.IsControlDown() && Event.IsShiftDown() && (Key == EKeys::I || Key == EKeys::C);
}

bool SPersonalUIWikiEditableTextPage::IsPageSizeKey(const FKeyEvent& Event, int32& OutSteps, bool& bOutReset)
{
	OutSteps = 0;
	bOutReset = false;
	if (!Event.IsControlDown() || Event.IsAltDown())
	{
		return false;
	}
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Equals || Key == EKeys::Add)
	{
		OutSteps = 1;
		return true;
	}
	if (Key == EKeys::Hyphen || Key == EKeys::Subtract)
	{
		OutSteps = -1;
		return true;
	}
	if (Key == EKeys::Zero || Key == EKeys::NumPadZero)
	{
		bOutReset = true;
		return true;
	}
	return false;
}

FIntPoint SPersonalUIWikiEditableTextPage::ViewSizeCss(FIntPoint AreaPx, int32 InStep, int32 PageSizePercent)
{
	const double Factor = double(FMath::Max(1, InStep)) / 100.0 * double(FMath::Max(1, PageSizePercent)) / 100.0;
	return FIntPoint(FMath::Max(0, FMath::CeilToInt32(AreaPx.X / Factor - 1e-6)), FMath::Max(0, FMath::CeilToInt32(AreaPx.Y / Factor - 1e-6)));
}

FGeometry SPersonalUIWikiEditableTextPage::BrowserGeometry(const FGeometry& MyGeometry) const
{
	// The browser takes the pointer's place as Geometry.AbsoluteToLocal(screen position): the page's css px from its top left.
	const float Factor = PersonalUIWiki::PageFactorNow();
	return FGeometry::MakeRoot(FVector2D(MyGeometry.GetAbsoluteSize()) / Factor, FSlateLayoutTransform(Factor, FVector2D(MyGeometry.GetAbsolutePosition())));
}

void SPersonalUIWikiEditableTextPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	Step = PersonalUIScale::Step();
	PageFrame();
	FPage& P = PersonalUIWikiData::Page();
	if (P.Browser && P.HoldFrames > 0)
	{
		--P.HoldFrames;
	}
	else if (P.Browser)
	{
		// The browser's size in page css px; it draws step / 100 pixels for each, which is the page area in screen pixels.
		const FIntPoint Px = PersonalUIPaint::SizePx(AllottedGeometry);
		P.Browser->SetViewportSize(ViewSizeCss(Px, P.Step, P.Size), FVector2D(AllottedGeometry.GetAbsolutePosition()).IntPoint());
	}
}

int32 SPersonalUIWikiEditableTextPage::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The interface's dark ground, under the page and until a page has drawn: never white.
	const FIntPoint Px = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Px.X, Px.Y, FLinearColor::FromSRGBColor(PersonalUIWiki::PageGround()));
	const FPage& P = PersonalUIWikiData::Page();
	if (!P.Browser)
	{
		return LayerId;
	}
	const ESlateDrawEffect Effects = ESlateDrawEffect::NoGamma | ESlateDrawEffect::NoBlending | ESlateDrawEffect::IgnoreTextureAlpha;
	const FIntPoint Size = View->GetSize();
	if (Size.X > 0 && Size.Y > 0)
	{
		// One texture pixel to one screen pixel, from the top left.
		FSlateDrawElement::MakeViewport(OutDrawElements, LayerId + 1, PersonalUIPaint::Px(AllottedGeometry, 0.f, 0.f, float(Size.X), float(Size.Y)), View, Effects, FLinearColor::White);
	}
	if (P.bPopup)
	{
		// A drop-down list of the page (a select), in the page's css px from its top left.
		const FIntPoint PopupSize = PopupView->GetSize();
		if (PopupSize.X > 0 && PopupSize.Y > 0)
		{
			const float Factor = PersonalUIWiki::PageFactorNow();
			FSlateDrawElement::MakeViewport(OutDrawElements, LayerId + 2, PersonalUIPaint::Px(AllottedGeometry, FMath::RoundToFloat(P.Popup.Min.X * Factor), FMath::RoundToFloat(P.Popup.Min.Y * Factor),
				float(PopupSize.X), float(PopupSize.Y)), PopupView, Effects, FLinearColor::White);
		}
	}
	return LayerId + 2;
}

FReply SPersonalUIWikiEditableTextPage::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FKey Button = MouseEvent.GetEffectingButton();
	const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser();
	if (Button != EKeys::LeftMouseButton && Button != EKeys::RightMouseButton)
	{
		// The middle button would ask for a new window; the page gets the left and the right button only.
		return FReply::Handled();
	}
	if (Browser)
	{
		Browser->OnMouseButtonDown(BrowserGeometry(MyGeometry), MouseEvent, false);
	}
	// A click in the page gives it the keyboard; the mouse stays with it until the button is let go (a selection dragged out of the page).
	return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse).CaptureMouse(SharedThis(this));
}

FReply SPersonalUIWikiEditableTextPage::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FKey Button = MouseEvent.GetEffectingButton();
	const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser();
	if (Browser && (Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton))
	{
		Browser->OnMouseButtonUp(BrowserGeometry(MyGeometry), MouseEvent, false);
	}
	return MouseEvent.GetPressedButtons().IsEmpty() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
}

FReply SPersonalUIWikiEditableTextPage::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser();
	if (Browser && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Browser->OnMouseButtonDoubleClick(BrowserGeometry(MyGeometry), MouseEvent, false);
	}
	return FReply::Handled();
}

FReply SPersonalUIWikiEditableTextPage::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser())
	{
		Browser->OnMouseMove(BrowserGeometry(MyGeometry), MouseEvent, false);
	}
	return FReply::Handled();
}

void SPersonalUIWikiEditableTextPage::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	if (const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser())
	{
		Browser->OnMouseLeave(MouseEvent);
	}
	// The game's cursor is back at once.
	PersonalUIWiki::ClearBrowserCursor();
}

FReply SPersonalUIWikiEditableTextPage::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.IsControlDown())
	{
		// Ctrl+wheel: the page's size, a step a notch; the page is not scrolled.
		if (!FMath::IsNearlyZero(MouseEvent.GetWheelDelta()))
		{
			PersonalUIWiki::StepPageSize(MouseEvent.GetWheelDelta() > 0.f ? 1 : -1, TEXT("Ctrl+wheel"));
		}
		return FReply::Handled();
	}
	if (const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser())
	{
		Browser->OnMouseWheel(BrowserGeometry(MyGeometry), MouseEvent, false);
	}
	return FReply::Handled();
}

void SPersonalUIWikiEditableTextPage::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	if (const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser())
	{
		Browser->OnCaptureLost();
	}
}

FCursorReply SPersonalUIWikiEditableTextPage::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	if (const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser())
	{
		// The browser is asked (it keeps its own state), but none of its cursors is shown: over the page the cursor is the game's
		// regular one, on a link too (gvbz, 2026-12-05: the link's own underline is the feedback).
		const FCursorReply Reply = Browser->OnCursorQuery(BrowserGeometry(MyGeometry), CursorEvent);
		const EMouseCursor::Type Reported = Reply.IsEventHandled() ? Reply.GetCursorType() : EMouseCursor::Default;
		const EMouseCursor::Type Shown = PersonalUIWiki::PageCursor(Reported);
		FPage& P = PersonalUIWikiData::Page();
		P.CursorReported = int32(Reported);
		P.CursorShown = int32(Shown);
		// The browser's own shape never stays on the system cursor.
		PersonalUIWiki::ClearBrowserCursor();
		return FCursorReply::Cursor(Shown);
	}
	return FCursorReply::Cursor(EMouseCursor::Default);
}

FReply SPersonalUIWikiEditableTextPage::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		// Escape first takes the keyboard from the page; the next Escape closes the window by the usual rule.
		ReleaseKeyboard();
		return FReply::Handled();
	}
	int32 Steps = 0;
	bool bReset = false;
	if (IsPageSizeKey(InKeyEvent, Steps, bReset))
	{
		// Ctrl+plus, Ctrl+minus, Ctrl+0: the page's size; the page does not get the key.
		if (bReset)
		{
			PersonalUIWiki::ResetPageSize(TEXT("Ctrl+0"));
		}
		else
		{
			PersonalUIWiki::StepPageSize(Steps, Steps > 0 ? TEXT("Ctrl+plus") : TEXT("Ctrl+minus"));
		}
		return FReply::Handled();
	}
	const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser();
	if (Browser && !IsBlockedKey(InKeyEvent))
	{
		Browser->OnKeyDown(InKeyEvent);
	}
	// Every key ends here: nothing goes on to the game or the interface.
	return FReply::Handled();
}

FReply SPersonalUIWikiEditableTextPage::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser();
	int32 Steps = 0;
	bool bReset = false;
	if (Browser && InKeyEvent.GetKey() != EKeys::Escape && !IsBlockedKey(InKeyEvent) && !IsPageSizeKey(InKeyEvent, Steps, bReset))
	{
		Browser->OnKeyUp(InKeyEvent);
	}
	return FReply::Handled();
}

FReply SPersonalUIWikiEditableTextPage::OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent)
{
	const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser();
	// Escape's own character (27) is not typed into the page, and none that comes with Ctrl+plus, Ctrl+minus or Ctrl+0.
	const TCHAR Char = InCharacterEvent.GetCharacter();
	const bool bSizeChar = InCharacterEvent.IsControlDown() && !InCharacterEvent.IsAltDown() && (Char == TEXT('+') || Char == TEXT('=') || Char == TEXT('-') || Char == TEXT('0') || Char == TCHAR(31));
	if (Browser && Char != TCHAR(27) && !bSizeChar)
	{
		Browser->OnKeyChar(InCharacterEvent);
	}
	return FReply::Handled();
}

FReply SPersonalUIWikiEditableTextPage::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	if (const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser())
	{
		Browser->OnFocus(true, false);
	}
	return FReply::Handled();
}

void SPersonalUIWikiEditableTextPage::OnFocusLost(const FFocusEvent& InFocusEvent)
{
	if (const TSharedPtr<IWebBrowserWindow> Browser = PersonalUIWiki::Browser())
	{
		Browser->OnFocus(false, false);
	}
}

// --- The window's content ----------------------------------------------------------------------------------------------------------

SPersonalUIWikiWindow::SPersonalUIWikiWindow()
	: Children(this)
{
}

const TArray<FString>& SPersonalUIWikiWindow::GemNames()
{
	static const TArray<FString> Names = {TEXT("Back"), TEXT("Forward"), TEXT("Reload"), TEXT("Home")};
	return Names;
}

void SPersonalUIWikiWindow::Construct(const FArguments& InArgs)
{
	Step = PersonalUIScale::Step();
	SetCanTick(true);
	TArray<FPersonalUIHeadingGemSpec> Gems;
	FPersonalUIHeadingGemSpec Back;
	Back.Symbol = TEXT("back");
	Back.Enabled = TAttribute<bool>::CreateLambda([] { return PersonalUIWiki::CanGoBack(); });
	Back.OnClicked = FSimpleDelegate::CreateLambda([] { PersonalUIWiki::GoBack(); });
	Gems.Add(Back);
	FPersonalUIHeadingGemSpec Forward;
	Forward.Symbol = TEXT("forward");
	Forward.Enabled = TAttribute<bool>::CreateLambda([] { return PersonalUIWiki::CanGoForward(); });
	Forward.OnClicked = FSimpleDelegate::CreateLambda([] { PersonalUIWiki::GoForward(); });
	Gems.Add(Forward);
	FPersonalUIHeadingGemSpec Reload;
	Reload.Symbol = TEXT("reload");
	Reload.OnClicked = FSimpleDelegate::CreateLambda([] { PersonalUIWiki::Reload(); });
	Gems.Add(Reload);
	FPersonalUIHeadingGemSpec Home;
	Home.Symbol = TEXT("home");
	Home.OnClicked = FSimpleDelegate::CreateLambda([] { PersonalUIWiki::GoHome(); });
	Gems.Add(Home);
	// The title line (standards 3.10): the name, the gems toward the right end, the usual tail of line after the last one.
	SAssignNew(Heading, SPersonalUIGemHeading).Text(FText::FromString(TEXT("ACCPP Wiki"))).Gems(Gems).TailCss(100).ForceLook(InArgs._ForceLook);
	SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).ForceLook(InArgs._ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIWindows::Close(PersonalUIWiki::WindowId, TEXT("close")); }));
	// The chat window's Minimize (the window button with the minimize sign).
	SAssignNew(MinimizeButton, SPersonalUIChatPieceButton).Piece(TEXT("winbtn_minimize")).ForceLook(InArgs._ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIWiki::SetMinimized(true, TEXT("Minimize")); }));
	SAssignNew(Page, SPersonalUIWikiEditableTextPage);
	SAssignNew(Anchor, SPersonalUIPopupAnchor);
	Children.Add(Heading.ToSharedRef());
	Children.Add(MinimizeButton.ToSharedRef());
	Children.Add(CloseButton.ToSharedRef());
	Children.Add(Page.ToSharedRef());
	Children.Add(Anchor.ToSharedRef());
}

TSharedPtr<SPersonalUIGem> SPersonalUIWikiWindow::GetGem(int32 Index) const
{
	return Heading && Heading->GetGems().IsValidIndex(Index) ? Heading->GetGems()[Index] : nullptr;
}

TSharedPtr<SPersonalUIMenu> SPersonalUIWikiWindow::GetMenu() const
{
	return Anchor && Anchor->IsMenuOpen() ? Menu.Pin() : nullptr;
}

void SPersonalUIWikiWindow::OpenMenu(const TArray<FPersonalUIMenuItem>& Items, FVector2D Absolute)
{
	if (!Anchor || Items.IsEmpty())
	{
		return;
	}
	const TWeakPtr<SPersonalUIPopupAnchor> Weak = Anchor;
	const TSharedRef<SPersonalUIMenu> NewMenu = SNew(SPersonalUIMenu).Items(Items).OnClose(FSimpleDelegate::CreateLambda([Weak]
	{
		if (const TSharedPtr<SPersonalUIPopupAnchor> Pinned = Weak.Pin())
		{
			Pinned->Close();
		}
	}));
	bTipOpen = false;
	Anchor->Open(NewMenu, Absolute, true);
	Menu = NewMenu;
}

SPersonalUIWikiWindow::FLayout SPersonalUIWikiWindow::LayoutFor(FIntPoint InsidePx, int32 InStep)
{
	FLayout L;
	const int32 Pad = Css(PersonalUIWiki::PagePadCss, InStep);
	const int32 Head = Css(PersonalUIWiki::HeadCss, InStep);
	const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, InStep);
	// Close as on the main menu window: 9 css px from the inside's right edge, centered on the title line.
	const int32 ButtonLeft = InsidePx.X - Css(9.f, InStep) - Button;
	const int32 LineH = PersonalUIFonts::LineHeightPx(PersonalUIFonts::Section(), InStep);
	const int32 Middle = Css(19.f, InStep);
	const int32 HeadingLeft = Css(14.f, InStep);
	L.Close = FIntRect(ButtonLeft, Middle - Button / 2, ButtonLeft + Button, Middle - Button / 2 + Button);
	// Minimize at Close's left with the gap the chat's two buttons have; the title line (the gems and their tail) ends before it.
	const int32 Between = PersonalUISizes::Px(PersonalUISizes::ESize::Space2, InStep);
	L.Minimize = FIntRect(L.Close.Min.X - Between - Button, L.Close.Min.Y, L.Close.Min.X - Between, L.Close.Max.Y);
	L.Heading = FIntRect(HeadingLeft, Middle - LineH / 2, FMath::Max(HeadingLeft, L.Minimize.Min.X - Css(9.f, InStep)), Middle - LineH / 2 + LineH);
	L.Line = FMath::Max(1, Css(1.f, InStep));
	L.Box = FIntRect(Pad, Head, FMath::Max(Pad, InsidePx.X - Pad), FMath::Max(Head, InsidePx.Y - Pad));
	L.Page = FIntRect(L.Box.Min + FIntPoint(L.Line, L.Line), FIntPoint(FMath::Max(L.Box.Min.X + L.Line, L.Box.Max.X - L.Line), FMath::Max(L.Box.Min.Y + L.Line, L.Box.Max.Y - L.Line)));
	return L;
}

void SPersonalUIWikiWindow::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	// The places from the frame being drawn (standards 3.8): a window that is sized moves its pieces in place.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const FLayout L = LayoutFor(Size, Step);
	ArrangedChildren.AddWidget(FArrangedWidget(Heading.ToSharedRef(), ChildPx(AllottedGeometry, L.Heading)));
	ArrangedChildren.AddWidget(FArrangedWidget(MinimizeButton.ToSharedRef(), ChildPx(AllottedGeometry, L.Minimize)));
	ArrangedChildren.AddWidget(FArrangedWidget(CloseButton.ToSharedRef(), ChildPx(AllottedGeometry, L.Close)));
	ArrangedChildren.AddWidget(FArrangedWidget(Page.ToSharedRef(), ChildPx(AllottedGeometry, L.Page)));
	ArrangedChildren.AddWidget(FArrangedWidget(Anchor.ToSharedRef(), ChildPx(AllottedGeometry, FIntRect(FIntPoint::ZeroValue, Size))));
}

int32 SPersonalUIWikiWindow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using PersonalUIControlsData::PaintLine;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const FLayout L = LayoutFor(Size, Step);
	// The ground of the head and around the page, then the page's box in the thin line.
	PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Size.Y, HeadGround());
	const FLinearColor Line = PersonalUIPaint::ThinLine();
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, L.Box.Min.X, L.Box.Min.Y, L.Box.Width(), L.Line, Line);
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, L.Box.Min.X, L.Box.Max.Y - L.Line, L.Box.Width(), L.Line, Line);
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, L.Box.Min.X, L.Box.Min.Y, L.Line, L.Box.Height(), Line);
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, L.Box.Max.X - L.Line, L.Box.Min.Y, L.Line, L.Box.Height(), Line);
	return SPanel::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

void SPersonalUIWikiWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	if (Step != PersonalUIScale::Step())
	{
		// A new Interface Scale step: the head is made again at it (the page widget too; the browser is the page's keeper's).
		Children.Empty();
		Construct(FArguments());
		Invalidate(EInvalidateWidgetReason::ChildOrder);
		return;
	}
	if (!Anchor || !Heading || !FSlateApplication::IsInitialized())
	{
		return;
	}
	// A gem's tooltip after half a second over it; gone when the pointer leaves or a button goes down (as the Map page's).
	const double Now = FPlatformTime::Seconds();
	TSharedPtr<SWidget> Over;
	const FString* Text = nullptr;
	for (int32 I = 0; I < GemNames().Num(); ++I)
	{
		const TSharedPtr<SPersonalUIGem> Gem = GetGem(I);
		if (Gem && Gem->IsHovered())
		{
			Over = Gem;
			Text = &GemNames()[I];
			break;
		}
	}
	const bool bPressed = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	if (Over != TipOver.Pin() || bPressed)
	{
		TipOver = Over;
		TipSince = bPressed ? TNumericLimits<double>::Max() : Now;
		if (bTipOpen)
		{
			bTipOpen = false;
			if (Anchor->IsOpen() && !Anchor->IsMenuOpen())
			{
				Anchor->Close();
			}
		}
		return;
	}
	if (Over && Text && !bTipOpen && !Anchor->IsMenuOpen() && Now - TipSince >= 0.5)
	{
		bTipOpen = true;
		Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(*Text)), FSlateApplication::Get().GetCursorPos() + PersonalUITipPlace::OffsetPx(Step), false);
	}
}

