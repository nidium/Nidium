; The installer of nidium for Windows (Inno Setup 6), made by tools/package.py, which gives :
;   /DVersion=1.2.3 /DSource=<the directory of nidium.exe> /O<directory> /F<name>
;
; For the user who runs it, without an administrator : in %LOCALAPPDATA%\Programs\nidium.

[Setup]
; What an installed version is found with : never changes
AppId={{FB9F16DB-689D-47F5-A77A-DBF251368AE1}
AppName=nidium
AppVersion={#Version}
AppVerName=nidium {#Version}
AppPublisher=nidium
AppPublisherURL=https://www.nidium.org
VersionInfoVersion={#Version}
DefaultDirName={autopf}\nidium
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 11
MinVersion=10.0.22000
LicenseFile={#Source}\LICENSE.txt
SetupIconFile=..\..\..\resources\windows\nidium.ico
UninstallDisplayIcon={app}\nidium.exe
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
ChangesAssociations=yes
ChangesEnvironment=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
en.OpenNML=Open .nml files with nidium
fr.OpenNML=Ouvrir les fichiers .nml avec nidium
en.AddPath=Add the "nidium" command to the terminal (PATH)
fr.AddPath=Ajouter la commande « nidium » au terminal (PATH)
en.NMLFile=nidium application
fr.NMLFile=Application nidium

[Tasks]
Name: "nml"; Description: "{cm:OpenNML}"
Name: "path"; Description: "{cm:AddPath}"

[Files]
Source: "{#Source}\nidium.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Source}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\nidium"; Filename: "{app}\nidium.exe"

[Registry]
Root: HKA; Subkey: "Software\Classes\.nml\OpenWithProgids"; ValueType: string; ValueName: "nidium.nml"; ValueData: ""; Flags: uninsdeletevalue; Tasks: nml
Root: HKA; Subkey: "Software\Classes\nidium.nml"; ValueType: string; ValueData: "{cm:NMLFile}"; Flags: uninsdeletekey; Tasks: nml
Root: HKA; Subkey: "Software\Classes\nidium.nml\DefaultIcon"; ValueType: string; ValueData: "{app}\nidium.exe,0"; Tasks: nml
Root: HKA; Subkey: "Software\Classes\nidium.nml\shell\open\command"; ValueType: string; ValueData: """{app}\nidium.exe"" ""%1"""; Tasks: nml

[Run]
Filename: "{app}\nidium.exe"; Description: "{cm:LaunchProgram,nidium}"; Flags: nowait postinstall skipifsilent

[Code]
const
  Environment = 'Environment';

{ The PATH of the user without |Dir| }
function PathWithout(Path, Dir: String): String;
var
  At: Integer;
  One: String;
begin
  Result := '';
  Path := Path + ';';

  while Path <> '' do
  begin
    At := Pos(';', Path);
    One := Copy(Path, 1, At - 1);
    Delete(Path, 1, At);

    if (One <> '') and (CompareText(RemoveBackslash(One), RemoveBackslash(Dir)) <> 0) then
    begin
      if Result <> '' then
        Result := Result + ';';
      Result := Result + One;
    end;
  end;
end;

procedure ChangePath(Add: Boolean);
var
  Path, Changed: String;
begin
  if not RegQueryStringValue(HKCU, Environment, 'Path', Path) then
  begin
    { Something is there that can't be read : it isn't replaced }
    if RegValueExists(HKCU, Environment, 'Path') then
      exit;
    Path := '';
  end;

  Changed := PathWithout(Path, ExpandConstant('{app}'));

  if Add then
  begin
    if Changed <> '' then
      Changed := Changed + ';';
    Changed := Changed + ExpandConstant('{app}');
  end
  { Not there : the one of the user stays as it is written }
  else if Length(Changed) = Length(Path) then
    exit;

  if Changed <> Path then
    RegWriteExpandStringValue(HKCU, Environment, 'Path', Changed);
end;

procedure CurStepChanged(Step: TSetupStep);
begin
  if Step = ssPostInstall then
    ChangePath(WizardIsTaskSelected('path'));
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usUninstall then
    ChangePath(False);
end;
