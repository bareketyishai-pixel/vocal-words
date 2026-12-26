#ifndef AppVer
  #define AppVer "0.1.0"
#endif
[Setup]
AppId={{A7D2F1C4-58E3-4B60-8F0D-2C9E61B3D5A8}
AppName=Karaoke Maker
AppVersion={#AppVer}
AppPublisher=Bareket Studio
DefaultDirName={commoncf64}\VST3\Karaoke Maker.vst3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\out
OutputBaseFilename=KaraokeMaker-Setup
Compression=lzma2
SolidCompression=yes
[Files]
Source: "..\out\Karaoke Maker.vst3\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
