[Setup]
AppId=com.blindproducers.bppiano
AppName=BP Piano
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}
AppPublisher=Blind Producers
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequired=lowest
DefaultDirName={usercf}\VST3
AppendDefaultDirName=no
DirExistsWarning=no
DisableDirPage=yes
DisableProgramGroupPage=yes
UninstallFilesDir={localappdata}\Blind Producers\BP Piano\Uninstall
OutputDir=..\dist
OutputBaseFilename=BP-Piano-{#AppVersion}-Windows-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Types]
Name: "full"; Description: "Full installation"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3"; Types: full
Name: "factory"; Description: "Factory presets"; Types: full

[Files]
Source: "..\build\VST3\Release\BP Piano.vst3\*"; DestDir: "{app}\BP Piano.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs
Source: "..\presets\*.bppreset"; DestDir: "{userdocs}\BLIND PRODUCERS PLUGINS\BP Piano\Factory"; Components: factory; Flags: onlyifdoesntexist uninsneveruninstall

[Code]
function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := (CurPageID <> wpSelectComponents) or WizardIsComponentSelected('vst3 or factory');
  if not Result then
    MsgBox('Select a component.', mbError, MB_OK);
end;
