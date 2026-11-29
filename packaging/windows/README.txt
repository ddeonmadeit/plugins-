INSTALLING ON WINDOWS (FL Studio, Ableton Live, ...)
====================================================
Windows 10 or 11, 64-bit. The plug-ins are VST3.

Quickest: one PowerShell command
  Press the Windows key, type PowerShell, press Enter, paste this line and press Enter:
      irm https://ddeonmadeit.github.io/plugins-/install.ps1 | iex
  It installs every plug-in, or updates the ones you have. Click Yes when Windows asks
  whether to allow changes. To install just one, use for example:
      & ([scriptblock]::Create((irm https://ddeonmadeit.github.io/plugins-/install.ps1))) Sunburst

Option A: installer
  1. Double-click the .exe.
  2. If Windows says "Windows protected your PC" (the installer isn't code-signed yet):
     click "More info", then "Run anyway".
  3. It installs into C:\Program Files\Common Files\VST3 (plus the sound library in
     C:\ProgramData\ddeonmadeit for sample-based plug-ins). Settings > Apps uninstalls it.

Option B: zip
  1. Unzip the whole .zip (right-click > Extract All).
  2. Double-click Install.cmd in the unzipped folder and click Yes when Windows asks.
  3. It copies the same files to the same folders as the installer.

THEN, IN FL STUDIO
  Options > Manage plugins > Find more plugins (or "Start scan").
  Instruments appear under Generators (drag one into the Channel Rack), effects under Effects.
  C:\Program Files\Common Files\VST3 is one of FL's plugin search paths by default; if the plug-in
  is not found, add it under "Plugin search paths" in Manage plugins and scan again.

OR, IN ABLETON LIVE
  Settings (Ctrl+comma) > Plug-Ins: turn on "Use VST3 Plug-In System Folders", then click Rescan.
  The plug-in appears in the browser under Plug-Ins, in the ddeonmadeit folder. Drag an
  instrument onto a MIDI track, an effect onto an audio track.
  Key names follow the DAW: Ableton calls middle C "C3" where FL Studio says "C5", and the
  plug-ins show their keys the same way as the piano roll you are using.
  Contour and Hush: use them in Arrangement View (Session clips have no fixed place
  in the song, so the take can't line up with them).

UPDATING
  Close your DAW (it keeps the plug-in file locked while open), run the new installer or the
  PowerShell command, then reopen your project. Projects keep all their settings.

AUTOMATING A KNOB
  Right-click any knob, switch or menu in the plug-in (a right-click never moves it).
  FL Studio: FL's own menu opens; choose "Create automation clip" (or "Link to controller").
  Ableton Live: in Arrangement View press A, then pick the control by name in the track's
    automation chooser (or arm Automation and move it while the song plays).

CREDITS
  Interface font: Instrument Sans, Copyright 2022 The Instrument Sans Project Authors,
  SIL Open Font License 1.1 (https://openfontlicense.org).
