#define MyAppName "Geo Media Converter"
#define MyAppVersion "2.0.4"
#define MyAppExeName "GeoMediaConverter.exe"
[Setup]
AppId={{72FEAD46-813E-44D8-B723-14D243069E2B}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher=Geo
DefaultDirName={localappdata}\Programs\Geo Media Converter
DefaultGroupName={#MyAppName}
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\assets\app.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
OutputDir=output
OutputBaseFilename=GeoMediaConverter-2.0.4-Setup
[Files]
Source: "..\dist\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"
[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon
[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch Geo Media Converter"; Flags: nowait postinstall skipifsilent
