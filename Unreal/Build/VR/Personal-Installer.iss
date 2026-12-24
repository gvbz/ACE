; AC++ setup. From Windows-Installer.iss, with the fork's own identity, folder, shortcuts and first install.
; Built by Personal-Release.ps1, which gives every define below.
#ifndef PayloadDir
  #error PayloadDir must point to the payload made by Personal-Release.ps1
#endif
[Setup]
; Never changes: it ties an update to the installed AC++, beside AC:Unreal's own.
AppId={{AEC65AD1-2471-4053-9490-F5ADD6D71629}
AppName=AC++
AppVersion={#Build} ({#ProductVersion})
AppPublisher=gvbz
AppPublisherURL=https://github.com/gvbz/ACE
AppSupportURL=https://github.com/gvbz/ACE
DefaultDirName={localappdata}\Programs\ACpp
DefaultGroupName=AC++
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
DisableProgramGroupPage=yes
; Inno Setup 6 hides the welcome page unless told otherwise.
DisableWelcomePage=no
WizardStyle=modern
WizardImageFile={#BrandWizard}
WizardSmallImageFile={#BrandMark}
WizardImageBackColor=$00181B11
SetupIconFile={#BrandIcon}
UninstallDisplayIcon={app}\AC-Icon.ico
UninstallDisplayName=AC++
Uninstallable=not IsPortableUpdate
CreateUninstallRegKey=not IsPortableUpdate
OutputDir={#ReleaseDir}
OutputBaseFilename=ACpp-Setup-v{#Build}
Compression=lzma2/fast
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
LicenseFile={#PayloadDir}\LICENSE
VersionInfoVersion={#ProductVersion}
VersionInfoProductName=AC++
VersionInfoDescription=AC++ Setup

[Tasks]
Name: desktopicon; Description: "Create an AC++ desktop shortcut"; GroupDescription: "Shortcuts:"; Flags: checkedonce
Name: copyprofile; Description: "Copy servers, accounts and settings from AC:Unreal. AC++ comes with it's own set of default keybind, copying over the AC:Unreal keybinds will replace those"; GroupDescription: "Settings:"; Check: CanCopyProfile

[Files]
Source: "{#PayloadDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BrandIcon}"; DestDir: "{app}"; DestName: "AC-Icon.ico"; Flags: ignoreversion
Source: "{#Prerequisites}"; DestDir: "{app}\Prerequisites"; Flags: ignoreversion
Source: "{#GameInput}"; DestDir: "{app}\Prerequisites"; Flags: ignoreversion
; The profile of AC:Unreal, read only: a file already here stays, and uninstalling leaves the copies.
; From Config only the three files the client's own import takes (ACEProjectMigration.cpp).
#define OldSaved "{localappdata}\Programs\ACUnreal\ACUnreal\Saved"
#define CopyFlags "external recursesubdirs onlyifdoesntexist skipifsourcedoesntexist uninsneveruninstall"
Source: "{#OldSaved}\Login\*"; DestDir: "{app}\ACUnreal\Saved\Login"; Flags: {#CopyFlags}; Tasks: copyprofile
Source: "{#OldSaved}\Journal\*"; DestDir: "{app}\ACUnreal\Saved\Journal"; Flags: {#CopyFlags}; Tasks: copyprofile
Source: "{#OldSaved}\SaveGames\*"; DestDir: "{app}\ACUnreal\Saved\SaveGames"; Flags: {#CopyFlags}; Tasks: copyprofile
Source: "{#OldSaved}\ClientPlugins\*"; DestDir: "{app}\ACUnreal\Saved\ClientPlugins"; Flags: {#CopyFlags}; Tasks: copyprofile
Source: "{#OldSaved}\Config\GameUserSettings.ini"; DestDir: "{app}\ACUnreal\Saved\Config"; Flags: {#CopyFlags}; Tasks: copyprofile
Source: "{#OldSaved}\Config\ACEVR.ini"; DestDir: "{app}\ACUnreal\Saved\Config"; Flags: {#CopyFlags}; Tasks: copyprofile
Source: "{#OldSaved}\Config\Input.ini"; DestDir: "{app}\ACUnreal\Saved\Config"; Flags: {#CopyFlags}; Tasks: copyprofile

[Icons]
Name: "{group}\AC++"; Filename: "{app}\ACUnreal.exe"; Parameters: "-nohmd"; Check: not IsPortableUpdate; WorkingDir: "{app}"; IconFilename: "{app}\AC-Icon.ico"
Name: "{group}\Manual"; Filename: "https://github.com/gvbz/ACE/blob/gvbz/.github/ACpp/README.md"; Check: not IsPortableUpdate
Name: "{autodesktop}\AC++"; Filename: "{app}\ACUnreal.exe"; Parameters: "-nohmd"; Check: not IsPortableUpdate; WorkingDir: "{app}"; IconFilename: "{app}\AC-Icon.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\Prerequisites\vc_redist.x64.exe"; Parameters: "/install /norestart"; Description: "Install or update Microsoft Visual C++ runtime (required)"; Check: NeedsVisualCppRuntime; Flags: postinstall shellexec skipifsilent waituntilterminated
Filename: "{app}\Prerequisites\GameInputRedist.msi"; Description: "Install or update Microsoft GameInput (required)"; Check: NeedsGameInputRuntime; Flags: postinstall shellexec skipifsilent waituntilterminated
Filename: "{app}\ACUnreal.exe"; Parameters: "-nohmd"; Description: "Open AC++"; WorkingDir: "{app}"; Flags: postinstall nowait skipifsilent unchecked

[Messages]
WelcomeLabel2=This installs AC++, a fork of the AC:Unreal client with a revamped interface.%n%nAsheron's Call DAT files and an account on a community server are needed.%n%nAC++ installs beside AC:Unreal. Each keeps its own settings.

[Code]
#include "Windows-Prerequisites.iss"

// No marker files. catalog-client.txt is read only by the AC:Unreal installer, and legacy-client-install.txt
// makes the client fetch the plugins that AC:Unreal once shipped, for an install from before its plugin catalog.
// An AC++ folder never had such a client; a copied profile says it by its own ClientPlugins files.

function IsPortableUpdate(): Boolean;
begin
  Result := ExpandConstant('{param:ACPORTABLE|0}') = '1';
end;

// The copy is offered on a first install only, never on a silent or portable run.
function CanCopyProfile(): Boolean;
begin
  Result := not WizardSilent and not IsPortableUpdate
    and not FileExists(AddBackslash(WizardDirValue) + 'ACUnreal.exe')
    and DirExists(ExpandConstant('{#OldSaved}'));
end;
