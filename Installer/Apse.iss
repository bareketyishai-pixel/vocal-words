#ifndef AppVer
  #define AppVer "0.1.0"
#endif
[Setup]
AppId={{E8A35C72-1D94-4B06-9F2E-7A60B4D8C153}
AppName=Apse
AppVersion={#AppVer}
AppPublisher=Bareket Studio
DefaultDirName={commoncf64}\VST3\Apse.vst3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\out
OutputBaseFilename=Apse-Setup
Compression=lzma2
SolidCompression=yes
[Files]
Source: "..\out\Apse.vst3\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
