#ifndef AppVer
  #define AppVer "0.1.0"
#endif
[Setup]
AppId={{5D2E81F4-93BC-4A7D-B0E6-27C1A95F4D38}
AppName=Molten
AppVersion={#AppVer}
AppPublisher=Bareket Studio
DefaultDirName={commoncf64}\VST3\Molten.vst3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\out
OutputBaseFilename=Molten-Setup
Compression=lzma2
SolidCompression=yes
[Files]
Source: "..\out\Molten.vst3\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
; The link to Live: which clips lie on the track. It goes into the User Library, where it survives updates of Live
Source: "..\Molten\Link\Molten\__init__.py"; DestDir: "{userdocs}\Ableton\User Library\Remote Scripts\Molten"; Flags: ignoreversion; Check: HasUserLibrary
Source: "..\Molten\Link\Molten\__init__.py"; DestDir: "{tmp}"; Flags: ignoreversion deleteafterinstall; Check: not HasUserLibrary
[Code]
function HasUserLibrary: Boolean;
begin
  Result := DirExists(ExpandConstant('{userdocs}\Ableton\User Library'));
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Found: TFindRec;
  Base, Target: String;
begin
  if (CurStep = ssPostInstall) and not HasUserLibrary then
  begin
    Base := ExpandConstant('{commonappdata}\Ableton\');
    if FindFirst(Base + 'Live *', Found) then
    try
      repeat
        Target := Base + Found.Name + '\Resources\MIDI Remote Scripts';
        if DirExists(Target) then
        begin
          ForceDirectories(Target + '\Molten');
          CopyFile(ExpandConstant('{tmp}\__init__.py'), Target + '\Molten\__init__.py', False);
        end;
      until not FindNext(Found);
    finally
      FindClose(Found);
    end;
  end;
end;
