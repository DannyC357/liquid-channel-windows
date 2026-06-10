; Liquid Channel for Modern Windows - Inno Setup installer
;
; Bundles Focusrite's original 2010 driver (ffLiquid.sys) and GUI
; (LiquidControl.exe) with our registry-shim launcher, so that any Liquid
; Channel owner can get the unit working on current 64-bit Windows from a
; single double-click.
;
; IMPORTANT: This script expects the unmodified original Focusrite files to
; be present under ..\extracted\app\ (they are NOT included in this repo --
; supply them from your own Liquid Control 2.3 installation):
;     ..\extracted\app\LiquidControl.exe
;     ..\extracted\app\Driver\ffLiquid.inf
;     ..\extracted\app\Driver\ffLiquid.cat
;     ..\extracted\app\Driver\amd64\ffLiquid.sys
;     ..\extracted\app\Driver\i386\ffLiquid.sys
;
; Build with:  cmake --build build --config Release --target installer
;
; The installer is unsigned; Windows SmartScreen will warn the first time.

#define MyAppName "Liquid Channel for Modern Windows"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Liquid Channel community port"
#define MyAppExeName "LiquidChannelLauncher.exe"
#define MyGuiName "LiquidControl.exe"

[Setup]
AppId={{6E2A1A5C-1C0F-4B0E-9E68-3F47C7C9D101}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf32}\LiquidControl
DefaultGroupName=Focusrite Liquid Channel
DisableProgramGroupPage=yes
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyGuiName}
OutputDir=..\build\Release
OutputBaseFilename=LiquidChannelInstaller-v1.0
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
SetupLogging=yes
; User must accept the hobbyist / no-warranty / not-liable disclaimer.
LicenseFile=DISCLAIMER.txt
InfoBeforeFile=NOTICE.txt
ShowLanguageDialog=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Original 2010 GUI + our launcher + the diagnostic.
Source: "..\extracted\app\LiquidControl.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\Release\LiquidChannelLauncher.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\Release\LiquidChannelDiag.exe"; DestDir: "{app}"; Flags: ignoreversion

; Driver package (x64 + x86 stubs, Focusrite's original signing).
Source: "..\extracted\app\Driver\ffLiquid.inf"; DestDir: "{app}\Driver"; Flags: ignoreversion
Source: "..\extracted\app\Driver\ffLiquid.cat"; DestDir: "{app}\Driver"; Flags: ignoreversion
Source: "..\extracted\app\Driver\amd64\ffLiquid.sys"; DestDir: "{app}\Driver\amd64"; Flags: ignoreversion
Source: "..\extracted\app\Driver\i386\ffLiquid.sys"; DestDir: "{app}\Driver\i386"; Flags: ignoreversion

; Docs + notices.
Source: "..\README.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "NOTICE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "DISCLAIMER.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
; Always launch via the launcher so the shim gets re-applied. Never point a
; shortcut at LiquidControl.exe directly -- that's the whole reason this
; installer exists.
Name: "{group}\LiquidControl"; Filename: "{app}\{#MyAppExeName}"; \
    WorkingDir: "{app}"; IconFilename: "{app}\{#MyGuiName}"
Name: "{group}\Liquid Channel Diagnostic"; \
    Filename: "{app}\LiquidChannelDiag.exe"; WorkingDir: "{app}"
Name: "{group}\Open documentation folder"; Filename: "{app}\docs"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\LiquidControl"; Filename: "{app}\{#MyAppExeName}"; \
    WorkingDir: "{app}"; IconFilename: "{app}\{#MyGuiName}"; Tasks: desktopicon

[Run]
; 1) Stage the driver with pnputil so Windows loads it when the unit is
;    plugged in.
Filename: "{sys}\pnputil.exe"; \
    Parameters: "/add-driver ""{app}\Driver\ffLiquid.inf"" /install"; \
    Flags: runhidden waituntilterminated; \
    StatusMsg: "Installing the Focusrite Liquid Channel USB driver..."

; 2) Optionally launch via the launcher (so the shim is in place first).
Filename: "{app}\{#MyAppExeName}"; \
    Description: "Launch LiquidControl now"; \
    Flags: postinstall nowait skipifsilent unchecked runasoriginaluser

[UninstallDelete]
Type: filesandordirs; Name: "{app}\Driver"
Type: filesandordirs; Name: "{app}\docs"
