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
Source: "..\presets\*.bppreset"; DestDir: "{userdocs}\BLIND PRODUCERS PLUGINS\BP Piano\Factory"; Components: factory; Flags: ignoreversion uninsneveruninstall; Check: CanUpdateFactory; AfterInstall: RememberFactory

[Code]
const
  FactoryKey = 'Software\Blind Producers\BP Piano\Factory';

function IsOriginalPreset(const Name, Hash: String): Boolean;
begin
  // Versions 1.0.0 and 1.0.1 shipped the same bank, with LF or CRLF line endings.
  Result := False;
  if CompareText(Name, 'Amber Studio.bppreset') = 0 then
    Result := (Hash = '223671e334820408d7af7d2380281bdc7d7b821d7b7ccc4c4e29c0431d23bfaa') or
              (Hash = 'dede290e8106dd052924787832f4029ccad66eb788b803cb6b11d8c3854edb8c');
  if CompareText(Name, 'Blue Hour.bppreset') = 0 then
    Result := (Hash = 'f78efaf8ac887016a229813af1e235d6f15a938199a4ce95a4ba8fca9c73f36a') or
              (Hash = 'ec470d0ea4bac81fdcb6346ae6310c7e354c722b09ff3a78f7ff9ffc7accd618');
  if CompareText(Name, 'Concert Grand.bppreset') = 0 then
    Result := (Hash = '6b80f6c265e92877cbb41e1bd517af15e7572d03482b16775b098e58a25ed5a1') or
              (Hash = 'e47cd04f8705ae70386db318588e1517baecd65024bfdc313abded7d480ff4ed');
  if CompareText(Name, 'Glass Arpeggios.bppreset') = 0 then
    Result := (Hash = '257251c869b75ddde13751dbc2df14ba9952491d500c66262d4f65d229d1590c') or
              (Hash = 'd38c63820d5e671b675705e8b389c805adf098ef7b8c0b6f080b5b0fa7641df2');
  if CompareText(Name, 'Last Train.bppreset') = 0 then
    Result := (Hash = 'ae259e72feba5bd89cd12f124d7479691f4eaa317eeec3c04eaf422d9d509319') or
              (Hash = '4ace3e96b6c0d54ada4b26edd8ce72382ccf7cde8df00bc757b4a21934a16561');
  if CompareText(Name, 'Northern Lights.bppreset') = 0 then
    Result := (Hash = '3e4348be85d5fda1bebfb46a4fcd84646670ba393d1fec5ed71329bf8688ba51') or
              (Hash = '8c189875b3e6f798442f6866fa3481626be5a16545653962fefc84f33ccf0882');
  if CompareText(Name, 'Paper Lanterns.bppreset') = 0 then
    Result := (Hash = 'e3c1aa26cef24768ebf40a94aa2064b5bcd1e65e73bc864823395d56fe081f1f') or
              (Hash = 'c32e0db99849e3b599b56cea4667348f4a59690e8962ebdcd01518ee2c45532b');
  if CompareText(Name, 'Quiet Letters.bppreset') = 0 then
    Result := (Hash = 'bc729c6e8e094e2e8701dd21f1cf611255269a1b53b381129dc43d44b77b4c08') or
              (Hash = '65762f73c2f8393ff5dc3279517b44871ef320f16395762ed593f89dea3e0fc3');
  if CompareText(Name, 'Side B.bppreset') = 0 then
    Result := (Hash = 'f4174c7bd753551f5884a813fe881414455bdbc466366a03e6b63275844162a6') or
              (Hash = 'fb742cfe97923f8b5b0fa03f971d87959de55a499653760aa94f81acd11afbd7');
  if CompareText(Name, 'Walnut Upright.bppreset') = 0 then
    Result := (Hash = 'cf26e9b2ab20908bef86a0ef29ea2b70f5ccf0dd6f5413d24eabdeb5a6340c45') or
              (Hash = '9c98f89bdb528732c704a4e7e037f04c61f5571bb1e6a2823f0c62cef73a8f2c');
  if CompareText(Name, 'Winter Window.bppreset') = 0 then
    Result := (Hash = '15ef56fa66526b2fd635bae86056fe7fbd31c8bf1f5e9c36ebff2529f3cb0642') or
              (Hash = 'cc5c723933805fcd2b235be5a77e61cfb59986adf6a7add4c66ea217f0a25961');
  if CompareText(Name, 'Worn Cassette.bppreset') = 0 then
    Result := (Hash = '0b6a1105c403c9caeb46bf2cbb7d1e9082cce49d6fefac06dac869f4b84fcfac') or
              (Hash = 'a8f157d4bf2a009295ab61a705bd4783716b1e475f92cf90caeca7773105ea30');
end;

function CanUpdateFactory: Boolean;
var
  Path, Name, Hash, Previous: String;
begin
  Path := ExpandConstant(CurrentFileName);
  Result := not FileExists(Path);
  if Result then Exit;
  Name := ExtractFileName(Path);
  try
    Hash := Lowercase(GetSHA256OfFile(Path));
    Result := (RegQueryStringValue(HKCU, FactoryKey, Name, Previous) and (Previous = Hash))
              or IsOriginalPreset(Name, Hash);
  except
    Result := False;
  end;
end;

procedure RememberFactory;
var
  Path: String;
begin
  Path := ExpandConstant(CurrentFileName);
  RegWriteStringValue(HKCU, FactoryKey, ExtractFileName(Path), Lowercase(GetSHA256OfFile(Path)));
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := (CurPageID <> wpSelectComponents) or WizardIsComponentSelected('vst3 or factory');
  if not Result then
    MsgBox('Select a component.', mbError, MB_OK);
end;
