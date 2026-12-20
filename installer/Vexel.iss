; Vexel Windows Installer (Inno Setup 6)
; Identity values flow from CMakeLists.txt via build/generated/installer_identity.iss

#ifndef BuildDir
  #define BuildDir "..\build"
#endif

#include BuildDir + "\generated\installer_identity.iss"

#define ArtefactsDir BuildDir + "\Vexel_artefacts\Release"

[Setup]
AppId={{B3E7C941-5D12-4A8E-9C41-0F7A1C8E2D01}
AppName={#VexelAppName}
AppVersion={#VexelAppVersion}
AppVerName={#VexelAppName} {#VexelAppVersion}
AppPublisher={#VexelAppPublisher}
AppPublisherURL={#VexelAppURL}
AppSupportURL={#VexelSupportURL}
AppUpdatesURL={#VexelAppURL}/releases
DefaultDirName={autopf}\{#VexelAppPublisher}\{#VexelAppName}
DefaultGroupName={#VexelAppPublisher}\{#VexelAppName}
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
SetupIconFile=..\assets\vexel.ico
UninstallDisplayIcon={app}\Vexel.exe
UninstallDisplayName={#VexelAppName} {#VexelAppVersion}
OutputDir=..\dist
OutputBaseFilename=Vexel-{#VexelAppVersion}-win64-setup
Compression=lzma2/ultra64
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Components]
Name: "standalone"; Description: "Vexel Standalone Application (Vexel.exe)"; Types: full compact custom; Flags: fixed
Name: "vst3"; Description: "Vexel VST3 Synthesizer Plugin (Common Files\VST3)"; Types: full compact custom

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked; Components: standalone

[Files]
; Standalone executable + license
Source: "{#ArtefactsDir}\Standalone\Vexel.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone

; VST3 plugin bundle (C:\Program Files\Common Files\VST3\Vexel.vst3)
Source: "{#ArtefactsDir}\VST3\Vexel.vst3\*"; DestDir: "{commoncf64}\VST3\Vexel.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3

[Icons]
Name: "{group}\{#VexelAppName}"; Filename: "{app}\Vexel.exe"; Components: standalone
Name: "{group}\{cm:UninstallProgram,{#VexelAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#VexelAppName}"; Filename: "{app}\Vexel.exe"; Tasks: desktopicon; Components: standalone

[Run]
Filename: "{app}\Vexel.exe"; Description: "{cm:LaunchProgram,{#StringChange(VexelAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent; Components: standalone
