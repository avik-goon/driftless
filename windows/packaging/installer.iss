#define MyAppName "Driftless"
#define MyAppVersion "1.4.0"
#define MyAppPublisher "Avik Goon"
#define MyAppURL "https://avik-goon.github.io/driftless/"
#define MyAppExeName "driftless-win.exe"

[Setup]
AppId={{B48E2193-95A7-4D62-A23F-6C0A5C87D4E1}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL=https://github.com/avik-goon/driftless/issues
DefaultDirName={localappdata}\Programs\Driftless
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=..\dist
OutputBaseFilename=Driftless-Setup-{#MyAppVersion}-x64
SetupIconFile=driftless.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=force

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "firewall"; Description: "Allow Driftless UDP ports 48500 and 48501 in Windows Firewall (requires Admin)"; GroupDescription: "Network:"; Flags: unchecked

[Files]
Source: "..\build\Release\driftless-win.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\Release\driftless-pc.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\ui\*"; DestDir: "{app}\ui"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "driftless.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\driftless.ico"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\driftless.ico"; Tasks: desktopicon

[Run]
Filename: "netsh"; Parameters: "advfirewall firewall add rule name=""Driftless Audio UDP"" dir=in action=allow protocol=UDP localport=48500,48501"; StatusMsg: "Adding Windows Firewall rule for Driftless UDP..."; Flags: shellexec runhidden waituntilterminated; Verb: runas; Tasks: firewall
Filename: "{app}\{#MyAppExeName}"; Description: "Launch Driftless"; Flags: nowait postinstall skipifsilent
