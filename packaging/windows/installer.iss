; Windows installer for one ddeonmadeit plug-in (Inno Setup 6). tools/ci/package_windows.sh compiles it:
;   ISCC /DProduct=Kitroom /DVersion=1.17.1 /DStage=<staged folder> /DHasLibrary=1 /DKind=SYNTH
;        /DOutDir=<dist> /DOutName=Kitroom-1.17.1-Windows installer.iss
; Installs <Product>.vst3 into C:\Program Files\Common Files\VST3 (where FL Studio and Ableton Live look) and a
; sample library into C:\ProgramData\ddeonmadeit\<Product>\Library (where the plug-in looks). A newer installer
; replaces both in place; Settings > Apps uninstalls them. Silent use (install.ps1):
;   <installer>.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /NOCLOSEAPPLICATIONS

#ifndef Product
  #error Pass /DProduct=<name> (see the comment at the top)
#endif
; /D values are strings, and any non-empty string (even "0") counts as true in #if: compare with "1".
#ifndef HasLibrary
  #define HasLibrary "0"
#endif
#ifndef Kind
  #define Kind "EFFECT"
#endif
#if Kind == "SYNTH"
  #define FlFolder "Generators"
  #define Track "a MIDI track"
#else
  #define FlFolder "Effects"
  #define Track "a track"
#endif

[Setup]
AppId=ddeonmadeit.{#Product}
AppName={#Product}
AppVersion={#Version}
AppVerName={#Product} {#Version}
AppPublisher=ddeonmadeit
AppPublisherURL=https://ddeonmadeit.github.io/plugins-/
AppSupportURL=https://ddeonmadeit.github.io/plugins-/
AppCopyright=DEON
VersionInfoVersion={#Version}
VersionInfoDescription={#Product} plug-in installer
DefaultDirName={commoncf64}\VST3\{#Product}.vst3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
UsePreviousAppDir=no
UninstallFilesDir={commonappdata}\ddeonmadeit\Uninstall\{#Product}
UninstallDisplayName={#Product} (ddeonmadeit plug-in)
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir={#OutDir}
OutputBaseFilename={#OutName}
; The sample libraries are FLAC, which doesn't compress further: fast settings, same size.
Compression=lzma2/fast
SolidCompression=no
WizardStyle=modern
SetupLogging=yes
; A DAW holding the plug-in open is offered to be closed by the wizard; install.ps1 asks the user instead.
CloseApplications=yes
RestartApplications=no

[Messages]
FinishedLabelNoIcons={#Product} is installed. If your DAW is open, restart it.%n%nFL Studio: Options > Manage plugins > Find more plugins. {#Product} appears under {#FlFolder}.%n%nAbleton Live: Settings (Ctrl+comma) > Plug-Ins: turn on Use VST3 Plug-In System Folders, then click Rescan. {#Product} appears under Plug-Ins; drag it onto {#Track}.

[InstallDelete]
; Replace the bundle (and library) as a whole, so nothing from an older version lingers.
Type: filesandordirs; Name: "{app}"
#if HasLibrary == "1"
Type: filesandordirs; Name: "{commonappdata}\ddeonmadeit\{#Product}\Library"
#endif

[Files]
Source: "{#Stage}\{#Product}.vst3\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
#if HasLibrary == "1"
Source: "{#Stage}\{#Product} Library\*"; DestDir: "{commonappdata}\ddeonmadeit\{#Product}\Library"; Flags: ignoreversion recursesubdirs createallsubdirs
#endif
Source: "{#Stage}\README.txt"; DestDir: "{commonappdata}\ddeonmadeit\{#Product}"; Flags: ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{app}"
#if HasLibrary == "1"
Type: filesandordirs; Name: "{commonappdata}\ddeonmadeit\{#Product}\Library"
#endif
