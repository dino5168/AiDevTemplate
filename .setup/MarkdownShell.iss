; Markdown Shell installer (Inno Setup)
; Build with .setup\Build-Setup.ps1 (it builds Release x64 first, then calls ISCC).
; Source: 8-Project\x64\Release\MarkdownShell (WinAppSDK self-contained, unpackaged).
; User data lives in %LOCALAPPDATA%\MarkdownShell and is NOT removed on uninstall.

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#define AppName    "Markdown Shell"
#define AppExe     "MarkdownShell.exe"
#define SourceDir  "..\8-Project\x64\Release\MarkdownShell"

[Setup]
AppId={{42672479-078C-46BE-BA93-E7465898B260}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=dino5168
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
; Per-user install by default (no admin); the dialog lets the user pick all-users instead.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir=.
OutputBaseFilename=MarkdownShell-Setup-{#AppVersion}
SetupIconFile={#SourceDir}\AppIcon.ico
UninstallDisplayIcon={app}\{#AppExe}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "cht"; MessagesFile: "compiler:Languages\ChineseTraditional.isl"
Name: "en";  MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; \
  Excludes: "*.pdb,*.ilk,*.exp,*.lib,*.iobj,*.ipdb"

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
