; Inno Setup script for SF Tune Player (Windows x64)
; Built by GitHub Actions:  iscc /DAppVersion=1.2.3 /DBuildDir=<artefacts\Release> installer\SFTunePlayer.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build\SFTunePlayer_artefacts\Release"
#endif

#define AppName "SF Tune Player"

[Setup]
; Keep AppId the same forever: it lets new versions upgrade the old install in place.
AppId={{8F3C2B1E-6A4D-4E7B-9C21-5D0A7E3F9B42}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=SFTune
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
DisableDirPage=yes
OutputDir=..\dist
OutputBaseFilename=SFTunePlayer-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
; Never close the DAW automatically (it could lose unsaved work). If the plug-in is loaded,
; the [Code] section below moves the in-use binary aside so the new one can be installed;
; the DAW picks up the new version the next time it starts.
CloseApplications=no
RestartApplications=no
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\{#AppName}.exe

[Languages]
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "english";  MessagesFile: "compiler:Default.isl"

[Types]
Name: "full";   Description: "VST3 + Standalone"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3";       Description: "VST3 plug-in (C:\Program Files\Common Files\VST3)"; Types: full custom; Flags: fixed
Name: "standalone"; Description: "Standalone application";                          Types: full

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Components: standalone; Flags: unchecked

[Files]
Source: "{#BuildDir}\VST3\{#AppName}.vst3\*"; DestDir: "{commoncf64}\VST3\{#AppName}.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3
Source: "{#BuildDir}\Standalone\{#AppName}.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone

[Icons]
Name: "{group}\{#AppName}";          Filename: "{app}\{#AppName}.exe"; Components: standalone
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}";    Filename: "{app}\{#AppName}.exe"; Tasks: desktopicon

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#AppName}.vst3"

[Run]
Filename: "{app}\{#AppName}.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent unchecked; Components: standalone

[Code]
const
  VST3Bin = '\VST3\SF Tune Player.vst3\Contents\x86_64-win\SF Tune Player.vst3';

// remove binaries moved aside by earlier updates (they are free once the DAW has restarted)
procedure DeleteOldBinaries(Dir: String);
var
  FindRec: TFindRec;
begin
  if FindFirst(Dir + '\*.old-*', FindRec) then
  try
    repeat
      DeleteFile(Dir + '\' + FindRec.Name);
    until not FindNext(FindRec);
  finally
    FindClose(FindRec);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Bin, Old: String;
begin
  Result := '';
  Bin := ExpandConstant('{commoncf64}') + VST3Bin;
  DeleteOldBinaries(ExtractFileDir(Bin));
  if FileExists(Bin) and not DeleteFile(Bin) then
  begin
    // The plug-in is loaded by a running DAW. Windows still allows renaming a DLL that is in use,
    // so move it aside and install the new binary under the original name.
    Old := Bin + '.old-' + GetDateTimeString('yyyymmddhhnnss', #0, #0);
    if not RenameFile(Bin, Old) then
      Result := 'SF Tune Player is in use by another program (for example your DAW) and could not be replaced. ' +
                'Please close the DAW and run this installer again.';
  end;
end;
