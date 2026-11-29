; Inno Setup script for the Windows installer (Vetka-<version>-windows-x64-setup.exe).
;
; Before running it, the folder dist\Vetka must hold the complete program (see
; packaging\README.md). Run from the repository root:
;   iscc /DAppVersion=0.1.0 packaging\windows\vetka.iss
; Paths below are relative to the folder of this file.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
; Identifies Vetka for updates and uninstalling. Never change it.
AppId={{6C0B6D5E-6E0A-4C3B-9B5E-2F3A7C1D9E41}
AppName=Vetka
AppVersion={#AppVersion}
AppPublisher=Vetka contributors
AppPublisherURL=https://github.com/RubinNick/Vetka
DefaultDirName={autopf}\Vetka
DefaultGroupName=Vetka
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\vetka.exe
LicenseFile=..\..\LICENSE
SetupIconFile=..\..\resources\icons\vetka.ico
OutputDir=..\..\dist
OutputBaseFilename=Vetka-{#AppVersion}-windows-x64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
; Installs for the current user without asking for administrator rights; the first page of
; the installer lets the user choose "for all users" instead.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "..\..\dist\Vetka\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Vetka"; Filename: "{app}\vetka.exe"
Name: "{autodesktop}\Vetka"; Filename: "{app}\vetka.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\vetka.exe"; Description: "{cm:LaunchProgram,Vetka}"; Flags: nowait postinstall skipifsilent
