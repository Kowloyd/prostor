; PROSTOR? - Windows installer (Inno Setup 6)
; Build: ISCC.exe /DSrcDir=<folder with PROSTOR.vst3 + PROSTOR.exe> /DOutDir=<output folder> prostor.iss

#ifndef SrcDir
  #define SrcDir "..\..\dist\PROSTOR-Windows"
#endif
#ifndef OutDir
  #define OutDir "..\..\dist"
#endif

[Setup]
AppId={{6E1F3A2B-8C4D-4F5E-9A7B-51C0DE0F3A51}
AppName=PROSTOR?
AppVersion=1.0.0
AppVerName=PROSTOR? 1.0.0
AppPublisher=fiftyONE3
DefaultDirName={autopf}\fiftyONE3\PROSTOR
DefaultGroupName=PROSTOR
DisableProgramGroupPage=yes
OutputDir={#OutDir}
OutputBaseFilename=PROSTOR-Setup-Windows
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
UninstallDisplayName=PROSTOR? (fiftyONE3)
UninstallDisplayIcon={app}\PROSTOR.exe

[Types]
Name: "full"; Description: "VST3 plugin + Standalone"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin  (C:\Program Files\Common Files\VST3)"; Types: full custom
Name: "standalone"; Description: "Standalone aplikacija (radi bez DAW-a)"; Types: full

[Files]
Source: "{#SrcDir}\PROSTOR.vst3\*"; DestDir: "{commoncf64}\VST3\PROSTOR.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3
Source: "{#SrcDir}\PROSTOR.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone

[Icons]
Name: "{group}\PROSTOR Standalone"; Filename: "{app}\PROSTOR.exe"; Components: standalone
Name: "{group}\Uninstall PROSTOR"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\PROSTOR.exe"; Description: "Pokreni PROSTOR? Standalone"; Flags: nowait postinstall skipifsilent unchecked; Components: standalone
