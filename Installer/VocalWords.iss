#ifndef AppVer
  #define AppVer "0.1.0"
#endif
[Setup]
AppId={{6B0C7E52-3F0B-4E0B-9B0C-7A1D52C1B7E4}
AppName=Vocal Words
AppVersion={#AppVer}
AppPublisher=Bareket Studio
DefaultDirName={commoncf64}\VST3\Vocal Words.vst3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\out
OutputBaseFilename=VocalWords-Setup
Compression=lzma2
SolidCompression=yes
[Files]
Source: "..\out\Vocal Words.vst3\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
