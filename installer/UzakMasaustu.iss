; Inno Setup script for Uzak Masaüstü (test installer).
;
; Build the payload first:
;   cmake --build build/release-check
;   cmake --install build/release-check --prefix build/deploy
; then compile:
;   ISCC.exe installer\UzakMasaustu.iss
; Output: build\installer\UzakMasaustu-Setup-<version>.exe

#define AppName "Uzak Masaüstü"
#define AppVersion "0.2.1"
#define AppExe "appUzakMasaustu.exe"
#define DeployDir "..\build\deploy"

[Setup]
; Fixed AppId so upgrades replace the previous install.
AppId={{6C1F3B8E-2D4A-4E7B-9A51-3F0C8D2B7E14}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=UzakMasaustu
DefaultDirName={autopf}\UzakMasaustu
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
; The background service needs administrator rights to install.
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=..\build\installer
OutputBaseFilename=UzakMasaustu-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\bin\{#AppExe}
UninstallDisplayName={#AppName}
; Lets Setup close a running UI via the Restart Manager.
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "tr"; MessagesFile: "compiler:Languages\Turkish.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
tr.ServiceTask=Arka plan servisini kur (UAC onay ekranı, kilit ekranı ve Ctrl+Alt+Del desteği)
en.ServiceTask=Install the background service (UAC prompt, lock screen and Ctrl+Alt+Del support)
tr.InstallingService=Arka plan servisi kuruluyor...
en.InstallingService=Installing the background service...
tr.LaunchApp=Uzak Masaüstü'nü başlat
en.LaunchApp=Launch Uzak Masaüstü

[Tasks]
Name: "service"; Description: "{cm:ServiceTask}"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#DeployDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\bin\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\bin\{#AppExe}"; Tasks: desktopicon

[Run]
; Registers + starts the service, adds the firewall rule and allows SendSAS.
Filename: "{app}\bin\{#AppExe}"; Parameters: "--install-service"; StatusMsg: "{cm:InstallingService}"; \
    Flags: runhidden waituntilterminated; Tasks: service
Filename: "{app}\bin\{#AppExe}"; Description: "{cm:LaunchApp}"; \
    Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallRun]
; Stops and deletes the service and removes the firewall rule.
Filename: "{app}\bin\{#AppExe}"; Parameters: "--uninstall-service"; Flags: runhidden waituntilterminated; \
    RunOnceId: "RemoveService"

[Code]
// Stop the service (and with it the agent) so its files can be replaced.
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{sys}\sc.exe'), 'stop UzakMasaustu', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  // Give the SCM a moment to stop the process.
  Sleep(3000);
  Result := '';
end;
