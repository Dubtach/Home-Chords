; Home-Chords Windows installer (Inno Setup 6.3+).
; Build:  ISCC.exe /DMyVersion=1.0.0 /DArtefactsDir=C:\path\to\Builds\HomeChords_artefacts\Release packaging\installer.iss
; The CI workflow does this for you (see .github/workflows/build_and_test.yml).

#ifndef MyVersion
  #define MyVersion "1.0.0"
#endif
#ifndef ArtefactsDir
  #define ArtefactsDir "..\Builds\HomeChords_artefacts\Release"
#endif

#define MyAppName "Home-Chords"
#define MyCompany "Dubtach"

[Setup]
AppId={{B6F3C1D2-7A41-4E58-9C0A-3D2E5F1A8B74}
AppName={#MyAppName}
AppVersion={#MyVersion}
AppVerName={#MyAppName} {#MyVersion}
AppPublisher={#MyCompany}
VersionInfoVersion={#MyVersion}
DefaultDirName={autopf}\{#MyCompany}\{#MyAppName}
DefaultGroupName={#MyCompany}\{#MyAppName}
DisableProgramGroupPage=yes
UsePreviousAppDir=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=icon.ico
UninstallDisplayIcon={app}\icon.ico
OutputDir=..\Builds\installer
OutputBaseFilename={#MyAppName}-{#MyVersion}-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ChangesAssociations=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Full installation (VST3 plugin and Standalone app)"
Name: "vst3only"; Description: "VST3 plugin only (for your DAW)"
Name: "standaloneonly"; Description: "Standalone app only"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin (installed to the shared VST3 folder, so every DAW finds it)"; Types: full vst3only custom
Name: "standalone"; Description: "Standalone app (play without a DAW)"; Types: full standaloneonly custom

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut for the Standalone app"; Components: standalone; Flags: unchecked

[Files]
; The VST3 is a folder (bundle): the standard place for it on Windows is Common Files\VST3.
Source: "{#ArtefactsDir}\VST3\{#MyAppName}.vst3\*"; DestDir: "{commoncf64}\VST3\{#MyAppName}.vst3"; Components: vst3; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#ArtefactsDir}\Standalone\{#MyAppName}.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "icon.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppName}.exe"; IconFilename: "{app}\icon.ico"; Components: standalone
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppName}.exe"; IconFilename: "{app}\icon.ico"; Tasks: desktopicon; Components: standalone

[Run]
Filename: "{app}\{#MyAppName}.exe"; Description: "Start {#MyAppName} now"; Components: standalone; Flags: nowait postinstall skipifsilent unchecked
