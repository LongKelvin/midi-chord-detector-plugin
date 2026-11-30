; MIDI Chord Detector - Windows installer (Inno Setup 6)
;
; Two editions from one script (build_installer.ps1 builds both):
;   Full : piano sounds included, works offline        ISCC /DAppVersion=3.2.0 /DFull MidiChordDetector.iss
;   Lite : small download; piano sounds are an optional ISCC /DAppVersion=3.2.0 MidiChordDetector.iss
;          component downloaded during setup
;
; Sounds are installed once, to {commonappdata}\MidiChordDetector\SoundFonts, where
; both the VST3 plugin and the standalone app find them.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#define AppName      "MIDI Chord Detector"
#define AppPublisher "K-Instruments"
#define AppURL       "https://k-instruments.cloud/midi-chord-detector/"
#define Artefacts    "..\build\MidiChordDetector_artefacts\Release"
#ifndef SoundsURL
  #define SoundsURL  "https://github.com/LongKelvin/midi-chord-detector-plugin/releases/download/v" + AppVersion + "-instrument/MIDI_Chord_Detector_Sounds_v" + AppVersion + ".zip"
#endif
#ifdef Full
  #define Edition "Full"
#else
  #define Edition "Lite"
#endif

[Setup]
AppId={{6E1B2B9C-4C2F-4A55-9C3E-7B1D2F0A8C31}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
OutputDir=..\build\installer
OutputBaseFilename=MIDI_Chord_Detector_v{#AppVersion}_Setup_{#Edition}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2/normal
SolidCompression=no
WizardStyle=modern
UninstallDisplayName={#AppName} {#AppVersion}
UninstallDisplayIcon={app}\{#AppName}.exe
SetupIconFile=..\branding\icons\MidiChordDetector.ico
CloseApplications=yes

[Types]
Name: "full";    Description: "Plugin, standalone app and piano sounds"
Name: "compact"; Description: "Plugin and standalone app only (synthesized sounds)"
Name: "custom";  Description: "Choose components"; Flags: iscustom

[Components]
Name: "vst3";       Description: "VST3 plugin (for Cubase and other DAWs)"; Types: full compact custom
Name: "standalone"; Description: "Standalone app";                          Types: full compact custom
#ifdef Full
Name: "sounds";     Description: "Piano sounds: Salamander Grand, CP80, Wurlitzer, Pianet and more (about 950 MB)"; Types: full
#else
Name: "sounds";     Description: "Download piano sounds: Salamander Grand, CP80, Wurlitzer, Pianet and more (about 850 MB download)"; Types: full; ExtraDiskSpaceRequired: 1900000000
#endif

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut for the standalone app"; Components: standalone; Flags: unchecked

[Dirs]
; "system" attribute makes Explorer honour the bundle's desktop.ini/Plugin.ico (VST3 plugin icon)
Name: "{commoncf64}\VST3\{#AppName}.vst3"; Attribs: system; Components: vst3

[Files]
; VST3 bundle - the sound libraries are installed once, in the shared folder
Source: "{#Artefacts}\VST3\{#AppName}.vst3\*"; DestDir: "{commoncf64}\VST3\{#AppName}.vst3"; \
    Excludes: "\Contents\Resources\SoundFonts\*"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3
Source: "{#Artefacts}\Standalone\{#AppName}.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone
#ifdef Full
Source: "{#Artefacts}\Standalone\SoundFonts\*"; DestDir: "{commonappdata}\MidiChordDetector\SoundFonts"; \
    Flags: ignoreversion recursesubdirs createallsubdirs; Components: sounds
#endif
Source: "..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; Components: standalone
Name: "{group}\{#AppName} website"; Filename: "{#AppURL}"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppName}.exe"; Description: "Start {#AppName}"; Flags: nowait postinstall skipifsilent unchecked; Components: standalone

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#AppName}.vst3"
Type: filesandordirs; Name: "{commonappdata}\MidiChordDetector\SoundFonts"

#ifndef Full
[Code]
var
  DownloadPage: TDownloadWizardPage;

procedure InitializeWizard;
begin
  DownloadPage := CreateDownloadPage(SetupMessage(msgWizardPreparing), 'Downloading the piano sounds...', nil);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = wpReady) and WizardIsComponentSelected('sounds') then
  begin
    DownloadPage.Clear;
    DownloadPage.Add('{#SoundsURL}', 'sounds.zip', '');
    DownloadPage.Show;
    try
      try
        DownloadPage.Download;
      except
        if DownloadPage.AbortedByUser then
          Result := False
        else
          Result := MsgBox('The piano sounds could not be downloaded:' + #13#10 + GetExceptionMessage + #13#10#13#10 +
                           'Continue without them? The plugin will use its synthesized sounds, and you can run setup again later.',
                           mbConfirmation, MB_YESNO) = IDYES;
      end;
    finally
      DownloadPage.Hide;
    end;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Zip, Dest: String;
  Code: Integer;
begin
  if CurStep <> ssPostInstall then Exit;
  Zip := ExpandConstant('{tmp}\sounds.zip');
  if not (WizardIsComponentSelected('sounds') and FileExists(Zip)) then Exit;
  Dest := ExpandConstant('{commonappdata}\MidiChordDetector\SoundFonts');
  ForceDirectories(Dest);
  WizardForm.StatusLabel.Caption := 'Unpacking the piano sounds...';
  // tar.exe ships with Windows 10 (1803) and later and extracts .zip archives
  if not Exec(ExpandConstant('{sys}\tar.exe'), '-xf "' + Zip + '" -C "' + Dest + '"', '', SW_HIDE, ewWaitUntilTerminated, Code) or (Code <> 0) then
    MsgBox('The piano sounds could not be unpacked (code ' + IntToStr(Code) + '). The plugin will use its synthesized sounds.', mbError, MB_OK);
end;
#endif
