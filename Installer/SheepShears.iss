#ifndef AppVer
  #define AppVer "0.1.0"
#endif
[Setup]
AppId={{C94B7D10-6E2A-4F35-A1B8-83D5F0E27C61}
AppName=Sheep Shears
AppVersion={#AppVer}
AppPublisher=Bareket Studio
DefaultDirName={commoncf64}\VST3\Sheep Shears.vst3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\out
OutputBaseFilename=SheepShears-Setup
Compression=lzma2
SolidCompression=yes
[Files]
Source: "..\out\Sheep Shears.vst3\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
