#define MyAppName "ISE(LTS)"
#define MyAppVersion "0.8.0"
#define MyAppPublisher "safecodefunfun"
#define MyAppURL "https://github.com/safecodefunfun/ISE-LTS"
#define MyAppExeName "iselts.exe"

[Setup]
AppId={{7C4E9A21-5B8D-4F36-9E17-2A6B8C9D0E1F}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
DefaultDirName={userpf}\ISE-LTS
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=ISE-LTS-{#MyAppVersion}-win64-setup
SetupIconFile=..\resources\appicon.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "adept"; Description: "Install Digilent Adept (djtgcfg, required for board programming; skipped if already installed)"; Check: AdeptNeeded

[Files]
Source: "..\dist\ISE-LTS-{#MyAppVersion}-win64\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{userdesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
; 首次安装直接触发 Adept 安装（NSIS /S 静默；shellexec 尊重安装器自身的 UAC 请求）。
; 已安装 djtgcfg 时由 Check 自动跳过；/SILENT 无人值守安装时跳过以免阻塞。
Filename: "{app}\tools\adept\digilent-adept-runtime.exe"; Parameters: "/S"; Tasks: adept; Check: AdeptNeeded; Flags: shellexec waituntilterminated skipifsilent; StatusMsg: "Installing Digilent Adept Runtime (USB driver, a UAC prompt may appear)..."
Filename: "{app}\tools\adept\digilent-adept-utilities.exe"; Parameters: "/S"; Tasks: adept; Check: AdeptNeeded; Flags: shellexec waituntilterminated skipifsilent; StatusMsg: "Installing Digilent Adept Utilities (djtgcfg)..."
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}"

[Code]
// 默认安装位置已有 djtgcfg.exe 则视为已安装，跳过 Adept 任务与安装步骤
function AdeptNeeded(): Boolean;
begin
  Result := not FileExists(ExpandConstant('{commonpf32}\Digilent\AdeptUtilities\djtgcfg.exe'));
end;