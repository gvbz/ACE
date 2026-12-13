// Long check fixes (plan 46, after section 74): the file picker off the game thread (PersonalUIFilePicker.h).
#include "Personal/UI/PersonalUIFilePicker.h"
#include "Async/Async.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/ThreadSafeCounter.h"
#include "Misc/ScopeLock.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <shobjidl.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace PersonalUIFilePickerData
{
	FThreadSafeCounter& Open()
	{
		static FThreadSafeCounter Count;
		return Count;
	}

	FCriticalSection& TestLock()
	{
		static FCriticalSection Lock;
		return Lock;
	}

	TFunction<bool(const PersonalUIFilePicker::FOptions&, FString&)>& TestDialog()
	{
		static TFunction<bool(const PersonalUIFilePicker::FOptions&, FString&)> Dialog;
		return Dialog;
	}

#if PLATFORM_WINDOWS
	/** The Windows picker, on the calling thread (the picker's own). False when it failed; OutPath empty when closed without a file. */
	bool Show(const PersonalUIFilePicker::FOptions& Options, void* Parent, FString& OutPath)
	{
		const HRESULT Init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		IFileOpenDialog* Dialog = nullptr;
		HRESULT Result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Dialog));
		if (SUCCEEDED(Result))
		{
			DWORD Flags = 0;
			Dialog->GetOptions(&Flags);
			Dialog->SetOptions(Flags | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | (Options.bFolder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
			if (!Options.bFolder && !Options.FilterSpec.IsEmpty())
			{
				const COMDLG_FILTERSPEC Filter{*Options.FilterName, *Options.FilterSpec};
				Dialog->SetFileTypes(1, &Filter);
			}
			Dialog->SetTitle(*Options.Title);
			Result = Dialog->Show(static_cast<HWND>(Parent));
			IShellItem* Item = nullptr;
			if (SUCCEEDED(Result))
			{
				Result = Dialog->GetResult(&Item);
			}
			if (Item)
			{
				PWSTR Path = nullptr;
				if (SUCCEEDED(Item->GetDisplayName(SIGDN_FILESYSPATH, &Path)))
				{
					OutPath = Path;
				}
				CoTaskMemFree(Path);
				Item->Release();
			}
			Dialog->Release();
		}
		if (SUCCEEDED(Init))
		{
			CoUninitialize();
		}
		return SUCCEEDED(Result) || Result == HRESULT_FROM_WIN32(ERROR_CANCELLED);
	}
#endif
}

namespace PersonalUIFilePicker
{
using namespace PersonalUIFilePickerData;

bool Open(const FOptions& Options, FDone Done)
{
	TFunction<bool(const FOptions&, FString&)> Dialog;
	{
		FScopeLock Lock(&TestLock());
		Dialog = TestDialog();
	}
#if PLATFORM_WINDOWS
	if (!Dialog)
	{
		void* Parent = FSlateApplication::IsInitialized() ? const_cast<void*>(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr)) : nullptr;
		Dialog = [Parent](const FOptions& O, FString& OutPath) { return Show(O, Parent, OutPath); };
	}
#else
	if (!Dialog)
	{
		return false;
	}
#endif
	PersonalUIFilePickerData::Open().Increment();
	Async(EAsyncExecution::Thread, [Options, Dialog = MoveTemp(Dialog), Done = MoveTemp(Done)]() mutable
	{
		FString Path;
		const bool bOk = Dialog(Options, Path);
		AsyncTask(ENamedThreads::GameThread, [bOk, Path = MoveTemp(Path), Done = MoveTemp(Done)]
		{
			PersonalUIFilePickerData::Open().Decrement();
			if (Done)
			{
				Done(bOk, bOk ? Path : FString());
			}
		});
	});
	return true;
}

int32 OpenCount()
{
	return PersonalUIFilePickerData::Open().GetValue();
}

void SetDialogForTests(TFunction<bool(const FOptions& Options, FString& OutPath)> Dialog)
{
	FScopeLock Lock(&TestLock());
	TestDialog() = MoveTemp(Dialog);
}
}
