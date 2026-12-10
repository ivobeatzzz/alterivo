; Instalador de Windows para voxIVO (Inno Setup 6.3 o superior)
; Se compila con:  ISCC packaging\windows\installer.iss
; Resultado:       dist\voxIVO-Windows-Instalador.exe

#define AppName    "voxIVO"
#define AppVersion "1.0.1"
#define Publisher  "IVO Beatz"
#define BuildDir   "..\..\build\VoxIvo_artefacts\Release\VST3"

[Setup]
AppId={{7AF3AF5E-474A-4265-BA4F-FB58EBEE8F46}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#Publisher}
AppPublisherURL=https://ivobeatz.com
DefaultDirName={commoncf64}\VST3
DirExistsWarning=no
AppendDefaultDirName=no
DisableProgramGroupPage=yes
UninstallFilesDir={commonpf64}\{#Publisher}\{#AppName}
UninstallDisplayName={#AppName} ({#Publisher})
OutputDir=..\..\dist
OutputBaseFilename=voxIVO-Windows-Instalador
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=ivo-logo.ico
UninstallDisplayIcon={commonpf64}\{#Publisher}\{#AppName}\ivo-logo.ico
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
spanish.SelectDirLabel3=Elige la carpeta de plugins VST3. La normal es C:\Program Files\Common Files\VST3.
english.SelectDirLabel3=Choose your VST3 plug-in folder. The standard one is C:\Program Files\Common Files\VST3.

[Types]
Name: "full";   Description: "Instalación completa"
Name: "custom"; Description: "Personalizada"; Flags: iscustom

[Components]
Name: "vst3"; Description: "voxIVO VST3 (Ableton Live, FL Studio, Cubase, Studio One, Reaper…)"; Types: full custom

[Files]
Source: "{#BuildDir}\voxIVO.vst3\*"; DestDir: "{app}\voxIVO.vst3"; Components: vst3; \
    Flags: ignoreversion recursesubdirs createallsubdirs
Source: "ivo-logo.ico"; DestDir: "{commonpf64}\{#Publisher}\{#AppName}"; Flags: ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{app}\voxIVO.vst3"
