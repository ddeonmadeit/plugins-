# ddeonmadeit plugins: agent guide

Monorepo for audio plugins (VST3 + AU + Standalone) built with JUCE 9 and CMake. The owner
uses **FL Studio and Ableton Live on macOS and Windows**, and every plugin must also work in **Logic Pro** on macOS
(it loads only the AU); every plugin must ship as a universal (arm64 + x86_64) VST3 and AU for macOS and a 64-bit
VST3 for Windows 10 / 11 (key names, install steps and help text cover these DAWs and both systems; see "DAWs" under
Conventions). Development happens in a Linux
container; macOS and Windows binaries are built by GitHub Actions (Windows with clang-cl, never MSVC's cl.exe:
Orbit's DSP uses Clang vector extensions, and the top-level CMakeLists.txt refuses anything else).

**Download page (permanent): https://ddeonmadeit.github.io/plugins-/**. CI rebuilds it on every push to
`main` and every release. Every plugin in `plugins/` appears there automatically; its download buttons go
live once it has a release. **Releasing = version bump**: when a push to `main` contains a plugin whose
`site.json` has `"publish": true` and whose `VERSION` (in its CMakeLists.txt) has no release yet, CI builds,
validates and releases it as `<Name>-v<version>` (one release with the macOS .pkg / .zip and the Windows
.exe / .zip, created only once Linux QA, the macOS job and the Windows job all passed). New plugins start with `"publish": false`; flip it when the
owner is happy. To ship an update, bump `VERSION` and push. Details: `.claude/skills/mac-release/SKILL.md`.
A push builds only the plugins it changed plus releases due (`tools/ci/pick_plugins.sh`; shared code = all, CI / site / docs = none,
`[build all]` in the commit message = all, e.g. to test a CI change on a branch),
and the site keeps the published previews of plugins not rebuilt, so a one-plugin change is live in ~15 min.

Installers aren't notarized yet (that needs the owner's Apple Developer ID; CI is ready for it, see the
mac-release skill), so a double-clicked .pkg gets macOS's "Apple could not verify" warning. The no-warning
install is the Terminal command the page offers: `curl -fsSL https://ddeonmadeit.github.io/plugins-/install.sh | bash`.
The Windows installers aren't code-signed either (that needs the owner's code-signing certificate), so a
double-clicked .exe may get SmartScreen's "Windows protected your PC"; the no-warning install is the PowerShell
command: `irm https://ddeonmadeit.github.io/plugins-/install.ps1 | iex` (one UAC prompt, runs the same installers
silently; `tools/ci/test_install_ps1.ps1` runs it for real on every Windows CI build).
When an author name is needed anywhere (signing, credits, metadata), the owner's is **DEON**.

## Skills (read the matching one before starting)

| Task | Skill |
| --- | --- |
| Start a new plugin (synth or effect) end to end | `.claude/skills/new-plugin/SKILL.md` |
| Check how a plugin sounds without ears: render, analyze, fix | `.claude/skills/audio-qa/SKILL.md` |
| Design bass / 808 / artist-style presets | `.claude/skills/preset-design/SKILL.md` |
| Sample-based instrument (real drums etc.): sourcing, library pipeline, streaming, shipping samples | `.claude/skills/sample-plugin/SKILL.md` |
| Build, sign, package and release for macOS and Windows / FL Studio / Ableton | `.claude/skills/mac-release/SKILL.md` |
| JUCE 9 API gotchas hit so far | `.claude/skills/juce-gotchas/SKILL.md` |

## Layout

```
CMakeLists.txt            fetches JUCE (pinned tag), adds modules, adds every plugins/*/CMakeLists.txt
cmake/DDPlugin.cmake      dd_add_plugin(): plugin formats + embedded presets + <Name>_Harness
modules/dd_dsp            header-only DSP: PolyBLEP/unison osc, ZDF ladder, SVF, LR4 crossover, ADSR,
                          LFO, 8 distortion curves + multiband Dirt (4x OS), guitar CabSim, chorus, delay,
                          FDN reverb, glue comp, oversampled clipper, tape stop
modules/dd_core           PresetManager (JSON factory + user presets), param <-> JSON helpers,
                          replaceStateExactly(), ScopeBuffer (lock-free audio -> UI)
modules/dd_take           capture-then-edit plugins (Contour, Hush): TakeEngine (transfer state machine, worker, take files,
                          state, sample-rate changes, crossfaded playback, bounce; subclasses add their model; the follower:
                          every ~21 ms frame of what plays is compared with the take, sample-exact or by 6 band envelopes + a
                          zero-crossing pitch check (Ableton re-warps clips), new or changed audio is captured by itself from a
                          2.5 s history, muted stretches play live, stale stretches play live until analysed), TakeStore,
                          CaptureFifo, Published<T> (hazard-pointer hand-over), SpanSet, offline pitch tracker, FLAC takes
modules/dd_gui            house look (see "Visual style"): DARK/LITE theme tokens, LookAndFeel, Knob (eases to new values)/Choice/Toggle/LampSwitch,
                          HoverHelp (controls carry their param id; DescriptionLine::setHelpTable explains whatever is under the mouse),
                          showParamMenu / paramPopup (right-click any control = the host's automation menu, FL: Create automation clip),
                          paintCached (static layers drawn once per size/theme/scale, then copied: backdrop, panel faces, shadows,
                          the Atmosphere overlay), openingScale (editors open at <= 80 % of the screen height, zoom kept per instance),
                          grid Panel, TopBar + PresetBar keys + DescriptionLine, Atmosphere, console Scope, TapeStopControl,
                          materials (keycaps, lit keys, trays, switches, console, wells), embedded Instrument Sans (fonts/, SIL OFL)
plugins/<Name>/           one plugin: CMakeLists.txt, Source/, Presets/<CATEGORY>/NN_Name.json, qa.json,
                          site.json (tagline, description, accent, highlights, installTips for the download page:
                          wording for both systems), optional library/ (sample library builder) and README.txt
                          (notes appended to both zips' README, so no .pkg / Cmd-only wording)
templates/plugin/         scaffold used by tools/new_plugin.py (//@SYNTH //@EFFECT blocks)
tools/harness/            generic headless CLI compiled per plugin (render any notes at any tempo, snapshot, stress, layouts, param-info)
tools/qa/                 analyze.py (objective audio QA), variety.py (presets = different instruments?), spectrum.py (tonal balance),
                          tone.py (match a reference sound: width, tremolo, warble, octave balance),
                          preset_lint/fill/normalize, run_qa.sh, drum_velocity.py,
                          vocal/ (real singers from VocalSet: pitch engine vs Rubber Band, de-esser / Smooth / comp, presets' esses + EQ)
tools/ci/                 plugin_meta.py (reads dd_add_plugin args + site.json), pick_build.sh (what a job builds and
                          releases), package_macos.sh / package_windows.sh (+ sample libraries), macos_signing.sh +
                          notarize_macos.sh (Developer ID, active once the owner adds the secrets), test_install_ps1.ps1
tools/site/               make_previews.py, build_site.py + template.html (download page with a Mac / Windows switch),
                          install.sh (Terminal) and install.ps1 (PowerShell) installer templates, release_notes.py
packaging/macos/          Install.command + README.txt shipped in the zip
packaging/windows/        installer.iss (Inno Setup: VST3 -> C:\Program Files\Common Files\VST3, libraries ->
                          C:\ProgramData\ddeonmadeit\<Name>\Library, uninstall in Settings > Apps), Install.cmd /
                          Install.ps1 + README.txt shipped in the zip
.github/workflows/        build.yml: sample libraries (built once, cached) -> Linux QA + previews, macOS universal
                          build/sign/package/auval/pluginval and Windows x64 build/pluginval/package/installer test
                          -> GitHub Release (both systems) -> download site (gh-pages)
```

## Everyday commands

```bash
# Configure once. Reuse a local JUCE checkout to skip the 100 MB clone:
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE]

cmake --build build --target SubGrit_Harness -j4          # fast: no plugin wrappers, no LTO link
tools/qa/run_qa.sh SubGrit                                # lint, render, analyze, stress, UI snapshot
PLUGINVAL=/path/pluginval tools/qa/run_qa.sh SubGrit      # + pluginval (build SubGrit_VST3 first)

H=build/plugins/SubGrit/SubGrit_Harness_artefacts/Release/SubGrit_Harness
$H list                                                    # factory presets (= host programs)
$H render --program 3 --out /tmp/x.wav                     # one preset, demo phrase
$H render --preset-file p.json --set cutoff=300 --out x.wav  # audition JSON without rebuilding
xvfb-run -a -s "-screen 0 2560x1600x24" $H snapshot --out ui.png   # look at the editor (--hover x,y: as if pointing there)
xvfb-run -a -s "-screen 0 2560x1600x24" $H automation   # right-click + use every control as a host sees it (--state allKnobs=1)
```

Linux build deps (already present in the dev container image): ninja, libasound2-dev, libx11-dev,
libxrandr-dev, libxinerama-dev, libxcursor-dev, libxcomposite-dev, **libxi-dev (JUCE 9)**,
libfreetype-dev, libfontconfig1-dev, xvfb; Python: numpy, scipy, soundfile, matplotlib.

## Conventions

- **Target name == PRODUCT_NAME** (CI scripts assume `<Name>.vst3`). CamelCase, no spaces.
- **PLUGIN_CODE** is 4 chars with at least one uppercase letter, unique in the repo (new_plugin.py checks).
  Manufacturer code is `Ddeo` for everything. Never change either after release: hosts key presets/projects on them.
- **Parameters**: one table in `Source/Params.cpp` (enum order == table order, asserted). IDs are permanent:
  renaming one breaks saved sessions and presets. Ranges in real units, skew via `centre`.
- Audio thread reads params through `ParamCache` (raw atomics). Never lock, allocate or log there.
- **DAWs** (FL Studio and Ableton Live; Logic Pro on Mac): show MIDI keys with `dd::noteName()` (`dd_core/core/dd_Host.h`), never a
  fixed octave: FL names MIDI 60 "C5", Ableton / Logic / Cubase "C3", Reaper "C4" (`DD_HOST=ableton` forces one
  for snapshots; unknown hosts and the harness use FL's). Host-specific help goes through `dd::host()` (e.g.
  `.ableton`). Editors get no keys on macOS VST3 unless the plugin passes `WANTS_KEYBOARD` to dd_add_plugin
  (Contour, Hush) and calls `dd::gui::giveKeysOnlyTo (content, canvas)` so buttons and menus never hold the keys;
  keys the canvas doesn't use must return false so they reach the DAW (Space stops its transport).
  Capture plugins (Contour, Hush) work against the song timeline: in Ableton that means Arrangement View.
  **Logic Pro** loads only the AU and records vocals on mono tracks: an effect accepts mono -> mono and stereo ->
  stereo, plus mono -> stereo when it has stereo effects (Aircheck's doubler / reverb, Orbit's 3D: Logic's
  "Mono->Stereo"); a mono -> mono path folds stereo effects down instead of keeping one side; output-only channels
  hold junk, so copy the input into them (`<Name>_Harness layouts` checks all of this). Logic automation: press A
  and pick the parameter in the track's automation menu (`dd::host().shortName == "Logic"`). Site text for Logic goes in
  site.json `installTipsMac` (Mac list only); the page adds where to find the plugin and the Plug-in Manager rescan.
  Site/README text names the steps for each DAW, on both systems (Windows: Settings is Ctrl+, in Ableton, FL scans
  C:\Program Files\Common Files\VST3). Shortcuts use `isCommandDown()` (Cmd on Mac, Ctrl on Windows); text that
  names one says both. Paths go through JUCE special locations (sample libraries: `commonApplicationDataDirectory`
  + `ddeonmadeit/<Name>/Library` off macOS, i.e. C:\ProgramData on Windows), never a hard-coded Mac path.
- Use `DD_PLUGIN_NAME` / `DD_PLUGIN_VERSION` / `DD_PLUGIN_COMPANY`, not `JucePlugin_*`, so sources also
  compile into the harness.
- Generators name their host programs with the bare preset name and keep a `dd::HostProgramFollower` (dd_core), so a preset picked
  in the plugin reaches the host as a program change (FL Studio: preset box, and the channel name with Auto name channels).
- `setStateInformation` must use `dd::replaceStateExactly()` (pluginval fails with plain `replaceState`).
- Process audio in fixed internal chunks (SubGrit: 64) so oversamplers and smoothers see bounded sizes;
  never assume the host block size.
- Performance switches (`perf*` ids, e.g. `perfPoly`) belong to the instance, never to presets; see
  new-plugin skill. Every synth plays chords (POLY switch) even when its presets are mono.
- Presets must be genuinely different instruments, not one patch with different effects: plan roles per
  category and check `tools/qa/variety.py` (preset-design skill).
- Presets: users can save over any preset (a factory one gets a user override that survives updates) or save as new, and
  star favourites (Music/ddeonmadeit/<Plugin>/Favourites.json, keyed by category + name, a FAVOURITES browsing mode in the
  PresetBar); see `dd_PresetManager.h`, tested by `tools/tests` (run in CI).
- Presets: JSON in real units, **every parameter listed** (run `tools/qa/preset_fill.py`), loudness-matched
  through the output gain param (`tools/qa/normalize_presets.py`). File names must be unique across folders
  (binary data uses the bare file name). Category order comes from the processor's `categoryOrder()`.
- Every control explains itself: give the editor's DescriptionLine (or a scene's HoverHelp) a help table with one
  plain-words line per parameter id, and `dd::gui::setHelp` / `tagParam` for custom controls. The owner does not
  read manuals; if a knob needs explaining, its help line is where it goes.
- **Every control automates like FL's own plugins**: a right-click opens the host's menu for its parameter
  (`dd::gui::showParamMenu`; FL Studio: Create automation clip). Tag custom controls with `tagParam` and start their
  mouseDown with `dd::gui::paramPopup (*this, e)` (a scene that moves several parameters calls `showParamMenu` with
  all of them); a right-click must never change a value or start a gesture, and drags / clicks change values only
  inside begin / end gestures. `tools/qa/run_qa.sh` checks it (`<Name>_Harness automation`); details in juce-gotchas.
- **Editors stay light**: anything static goes through `dd::gui::paintCached`; a meter or lamp repaint must not redraw
  gradients under it (`snapshot --bench N` times a full repaint: keep it well under 30 ms). Every editor is zoomable
  (Content + transform, `openingScale`, `uiScale` in the state).
- Code style follows JUCE: 4 spaces, `func (args)` with a space, braces on new lines, sparse comments that
  explain why. Build must stay warning-free under `juce_recommended_warning_flags`.
- Don't commit `build/`, `qa-out/`, `dist/`.

## Visual style (owner's brief: every plugin)

**The rawleads design** (owner, Nov 2026: "match the latest version of this software i made",
https://github.com/kodiakskode/rawleads, `src/outreach.css`): a "Precision Industrial Instrument", Braun-like.
Every plugin follows it exactly; it replaced the earlier brushed-brown-metal look.

- **Two themes, DARK and LITE**, switched by the `ThemeSwitch` in every top bar. The choice is global (all open
  editors of all plugins follow it, with a 280 ms crossfade) and saved in `ddeonmadeit/ui.settings`. Colours
  come from `dd::gui::tokens()` (room, chassis, rail, metal, keycap, tray, edge light/dark, cream text shades,
  signal); never hard-code a theme colour. `DD_THEME=light|dark` forces one for headless snapshots.
- **One signal colour**: the orange of an incandescent lamp behind smoked plastic (#c5602c / glow #e0793f;
  `dd::gui::sunset::*` are its shades). It appears only where a light glows: lit keys, LEDs, knob arcs and
  pointers, the console trace, the accent half of the wordmark. No other hues.
- **Layout**: the room, a chassis with rounded top corners, then `dd::gui::TopBar` (two-tone brand + subtitle,
  the preset keytray with the lit preset key in the middle, the plugin's own switches via `addRight`, DARK/LITE),
  `dd::gui::DescriptionLine` under it (preset description rising in, version hint on the right), then raised
  `Panel`s (".glass"). Editors paint `paintBackdrop` + `paintPanelShadows` and add a `dd::gui::Atmosphere` last
  (vignette, matte grain, the cursor's shadow, theme crossfade, open fade, filament flicker of lit keys).
  Mark custom raised components with `markRaised()` so their shadow is cast.
- **Parts**: keycaps with a wall that collapses when pressed (`paintKeycap`); lit keys are smoked plastic with
  an amber LED glowing through and a flickering filament (`paintLitKey`, components set `ddLit` /
  `ddFlickerPeriod` properties); recessed trays (`paintTray`, `paintInset`); switches with an LED
  (`paintSwitch`, `Toggle`, `LampSwitch`); console displays of warm black glass with scanlines and breathing
  lamp bloom (`paintConsole`, the Scope); wells for drawn scenes (`paintBezel`). Knobs: a round tray, the value
  arc lit in signal orange, a keycap cap with a lit pointer.
- **Text**: Instrument Sans (embedded, SIL OFL) through `LookAndFeel::font (size, weight)` / `display()`.
  rawleads uses Braun Linear, which is proprietary (Braun GmbH, all rights reserved): never ship it.
  Captions are small, bold, wide-tracked and muted (`drawCaption`); lit legends use `drawGlowing`.
- Drawn scenes (Kitroom's kit, Sunburst's stage, Afterglow's horizon) stay dark in both themes, like rawleads'
  preview pane: dark room, warm light, light grain (`paintGrain` amount ~0.15), crisp labels.
- **No flat, dull or muddy objects** (owner, Afterglow 1.0 feedback): everything has depth (cast shadows,
  inset shading, edge light, glows).
- Check both themes, and at `snapshot --scale 2`: glows, walls and grain only read right up close.

## Quality bar (what "done" means for a plugin)

1. `tools/qa/run_qa.sh <Name>` passes: no NaN/Inf, true peak <= 0 dBTP, no DC, sub mono, presets within
   the plugin's loudness window, no near-duplicate presets, stress test clean at 1 / 128 / 1024 samples and 96 kHz,
   every control's right-click opens its automation menu and every edit reaches the host inside a gesture,
   every bus layout the plugin accepts plays (`layouts`: mono, mono -> stereo, stereo).
2. pluginval strictness 8 passes on Linux (and on macOS, VST3 and AU, and Windows in CI), auval passes in CI.
3. You looked at the UI snapshot and the spectrogram sheet (`qa-out/<Name>/renders/sheet.png`).
4. The macOS job is green and its artifact contains `<Name>-<ver>-macOS.pkg` and `.zip`; the Windows job is
   green (pluginval strictness 8, the PowerShell installer test) and its artifact contains `<Name>-<ver>-Windows.exe`
   and `.zip`.
5. Released: the Release `<Name>-v<ver>` has all four assets, and the download page shows the new version
   with working links for both systems (check https://ddeonmadeit.github.io/plugins-/ after the `site` job).

## Plugins

| Plugin | Kind | Code | Notes |
| --- | --- | --- | --- |
| SubGrit | synth | Sgrt | 808 + distorted bass, POLY switch. Simple panel by default (SubView speaker + six bipolar macros mBoom/mPunch/mGrit/mTone/mLength/mGlide that bend the preset, 0 = as designed); ALL KNOBS shows the full engine (`allKnobs`, saved per session). 142 presets: TRAVIS, MIKE DEAN, UNTILJAPAN, YE, YEEZUS, MOSHC0RE, KING, TRIP HOP, INTERNET GIRL, NEO SOUL, SOUL, SAFE, 80s, 2000s, BOUNCE 808, SOFT, UNIQUE |
| Kitroom | synth | Ktrm | Live acoustic drum kit from multi-mic DrumGizmo recordings (CC BY 4.0: DRS, Muldjord, Aasimonster) plus real hand claps (VCSL, CC0) placed in the DRS room: drawn kit UI (the clap is a sample pad, slot 11 on GM key 39), GM keys, swappable pieces, close/OH/room mics, per-piece Punch (a per-voice attack/body envelope on close + overheads, rooms untouched), Clap on Snare, Lay Back (`layBack`, 1.14: snare/clap queued up to 60 ms late, hats/ride 40 % of it, kick on the grid; pending hits split the render), bus drive/crush/tone. Log drum (1.15, `LogDrum.h`): a synthesised Amapiano log drum, the piece after the sampled slots (`kr::kLogDrum`, drawn at the front left, its own ElementPanel mode): FM knock (carrier + modulator a ratio or two up whose index blooms for ms), pitch blip, short decay, sine sub, low-pass + tanh; mono, a note started while another log key is held slides (Slide time), others cut with a 6 ms fade. Plays keys MIDI 60-96 (FL C5-C8, Ableton C3-C6) not given to a drum, sounding 36 st lower (MIDI 69 = 55 Hz); `log*` params appended (Volume, Tune, Length, Knock, Tone, Drive, Sub, Glide, Model: Classic / Woody / Deep / Bounce). Steel drum (1.16, `SteelDrum.h`, `kr::kSteelDrum`, drawn at the front right; the log and steel drum share ElementPanel's synth mode): a tenor pan, 5 partials (1, 2, 3, 4, 5 x f0, per model) each a pair of slightly detuned decaying phasors (shimmer), the octave swelling in after the strike, filtered-noise stick + thump; polyphonic (12 + 4 fading), no damper, Roll re-strikes held notes; keys MIDI 97-127 sounding 36 st lower (C#4-G6); `steel*` params appended (Volume, Tune, Length = Ring, Bright, Shimmer, Roll, Model: Tenor / Double Second / Cello / Bass). QA's drums phrase never plays it, so AMAPIANO / AFROBEATS previews use `previewPhraseByCategory` grooves with a log drum line. Parameters added after 1.11 are appended to the layout. 97 presets: STUDIO, LIVE ROOM, VINTAGE, TIGHT, PUNCH, BIG, YEEZUS, MOSHC0RE, KING, TRIP HOP, 80S, 2000S, SOFT, UNIQUE, AMAPIANO, AFROBEATS, CARIBBEAN (steel drum), INTERNET GIRL, NEO SOUL, SOUL. Local QA needs `KITROOM_LIBRARY` (build it with `plugins/Kitroom/library/build_library.py`) |
| Sunburst | synth | Sbst | Sampled acoustic + electric guitars (CC0: Karoryfer Shinyguitar / Emilyguitar / Black And Green, FreePats nylon), six-string engine (string assignment, strum, hammer-on / slide legato, palm mute, double-track), String Noise knob, pedalboard (comp, drive, fuzz, chorus, synced trem, delay), Clean / Crunch / Lead amp + cab + room. Drawn guitar UI with lit strings. TAPE STOP. 74 presets: ACOUSTIC, CLEAN, CRUNCH, HEAVY, TRAVIS SCOTT, MIKE DEAN, YEEZUS, MOSHC0RE, TRIP HOP, 80S, 2000S, SOFT, UNIQUE, INTERNET GIRL, NEO SOUL, SOUL, SAFE. Local QA needs `SUNBURST_LIBRARY` (`plugins/Sunburst/library/build_library.py`) |
| Afterglow | synth | Aglw | Pads, keys, plucks, leads, bells, soundscapes, electric guitar, real instruments. Deep two-layer engine (13 sources incl. pluck, organ, mallet, sync, Electric guitar string, and Live: 34 recorded instruments from VSCO 2 CE + VCSL, CC0 (1.16 added kalimba, mbira, dan tranh, folk harp, strumstick, psaltery, hand chimes; 1.20 violin / viola / cello sections, double bass, spiccato, pizzicato bass, and solo cello / viola from the University of Iowa MIS, free for any use: chromatic runs cut into notes by pitch, looped only where the pitch holds), `library/` builds them with auto-found seamless loops; `Live.h` loader is lock-free on the audio side; a Live layer plays up to 8 recordings at once: Legato mode slurs into the new note's own recording (70 ms equal-power, past its attack), and once CC 1 moves, held sustains crossfade the recorded dynamics (linear, so pp -> ff climbs evenly in dB; CC 121 hands back to velocity; untouched, everything plays as before)) + Dirt amp + CAB + strum + tempo-synced arpeggiator (`Arp.h`) + FX, but the panel is macro-first: a sunset "orb" display (Motion / Tone), 6 macros, effect lamps + ARP, POLY switch, TAPE STOP. 288 presets (each a different role): TAME IMPALA, MASSIVE ATTACK, BRENT FAIYAZ, MIKE DEAN, TRAVIS SCOTT, YEEZUS, MOSHC0RE, GUITAR, TRIP HOP, 80S, 2000S, SOFT, UNIQUE, LIVE, PADS, ARPS, INTERNET GIRL, NEO SOUL, SOUL, SAFE, PLUCKS (ethereal real plucks), DON TOLIVER (1.17: NITROUS + OCTANE), ELLE SHIMADA (1.18: DAUGHTER WATER EP + her catalogue), AMBIENT (1.19: organic textural soundscapes; previews play a slow chord phrase), STRINGS (1.20: 18 real-string presets, solo legato lines with LFO 1 vibrato on the non-vibrato Iowa solos, sections, shorts; previews per role); new categories are appended last so program numbers keep their places. Live instrument choices only grow at the end. Local QA needs `AFTERGLOW_LIBRARY` (`plugins/Afterglow/library/build_library.py`) |
| Sunday | synth | Sndy | Choir / gospel from real singers (VocalSet, CC BY 4.0: 20 singers, notes cut, moved to 3-semitone zones, looped; `library/build_library.py`, 112 MB): each key is a group of 1-10 singers (`size`) with their own seat, timing, tuning, drift and breath (`looseness`); Mixed (men below middle C, women above, crossfaded) / Women / Men; Straight or Vibrato (`style`: two banks in a process-wide `ChoirShared`, loaded on demand); `vowel` OOH OH AH EH EE MM (hum) or WORDS: the lyric (`Lyrics.cpp`: CMU dictionary + letter rules, hyphens, `-` melisma, `[ARPABET]`) sung one syllable per new note, chords share one, from the top on transport start; consonants are synthesised noise bands and mouth shapes around the recorded vowels. Legato glide, sustain, CC1 dynamics, CC11, bend. Room (Studio / Chapel / Church / Cathedral / Hall: early reflections + `dd::Space`), side HPF at 200 Hz, TAPE STOP. Drawn choir loft (drag = Size), vowel keys, lyric console (EDIT opens an AlertWindow, no WANTS_KEYBOARD). Renders in fixed 16-sample steps. 39 presets: GOSPEL, CHURCH, HUMS, PADS, WORDS (lyrics in the preset's `extra`), SOUL, NEO SOUL, INTERNET GIRL, UNIQUE. QA phrase `choir`, -17 LUFS. Local QA needs `SUNDAY_LIBRARY` |
| Aircheck | effect | Achk | Vocal chain voiced after records: TD-PSOLA pitch correction (YIN detector: the deepest dip or the shortest one nearly as deep, never the first under a threshold, so loud low vowels don't lock it onto the 2nd / 3rd harmonic; window centred on one instant and 2.5 periods long while following, so legato note changes stay voiced; silence judged against the take's recent level; loose-fitting octave jumps are consonants. Key / scale, retune speed, humanize, flex, vibrato; notes picked from the vibrato centre or a 30 ms pitch with 0.2 st hysteresis, never the raw pitch) and a formant-keeping Pitch Shift panel (1.5: `pitchShift` +-12 st with magnetic semitones, `pitchFormant` +-7 st, `ShiftView` pad natural vs chipmunk; the tuner's old `tuneTranspose` / `tuneFormant` are kept for old sessions and moved over by `migrateLegacyPitch` on state and preset load). PSOLA waits until the detector has described a moment (plus a 10 ms look-ahead for note starts) before placing marks there; marks are fractional (sub-sample correlation), a voiced stretch starts on the period's pulse, grains are windowed from mark to mark (ratio 1 = the input), note tails stay shifted while the waveform repeats (35 ms), octave jumps are checked against the waveform; it keeps the power of up-shifted voices. Measured on VocalSet against Rubber Band R3 with `tools/qa/vocal/pitch_eval.py`; ~59 ms latency, reported, mic voicing, 4x-oversampled saturation (tone, parallel mix), an eight-band dynamic EQ (magnitude-matched bells and shelves, cuts to 48 dB/oct, M/S, pre or post dynamics; `ProEq.h`), vocal rider, FET / opto / old-limiter / VCA compressor (sidechain HPF; FET and VCA look ahead 1.5 ms; peaks held 6 ms so low notes don't ripple), a de-esser that judges the top band against the voice's body and the take's recent loudness (complementary SVF split, listens to the compressor's input: 1.5 ms ahead at no extra latency), gate, an STFT resonance suppressor on the harmonic-peak envelope vs its trend (`Smooth.h`), a dynamic air exciter (`Air.h`), doubler, chorus + Dimension, a 16-band vocoder that plays the sung note, tape, ducked tape delay, plate / room / hall / chamber / gated reverb, and an always-on true-peak limiter (-1 dBTP, 4x polyphase detection, overshoot-free). The dry path for Mix runs through matching oversamplers: a neutral chain nulls to -134 dB. Old six-band `eq*` params are kept only for 1.0/1.1 sessions (`migrateLegacyEq`). 45 presets (the dry path for Mix only runs while Mix < 100 %; Smooth skips its FFTs when idle): DEON (the owner's BandLab chain), 80S (In The Air Tonight), 2000S, TRAVIS SCOTT, YE, TAME IMPALA, R&B, TRIP HOP, MOSHC0RE, STUDIO, PITCHED (justend: the pitched-up intro vocal of justend & loe4t's "Hennessy", +4 st / formant +2), INTERNET GIRL, NEO SOUL, SOUL. Layouts (1.9): mono, mono -> stereo (Logic's Mono->Stereo keeps doubler / chorus / reverb wide; the right channel gets a copy of the voice first), stereo; mono -> mono runs the stereo chain and folds it down. QA phrase `vocal`: the harness's synthetic sung phrase (`render --input voice.wav` for a real take); real-voice QA: `tools/qa/vocal/` (VocalSet takes, presets' esses -9..-12 dB under the vowels) |
| Contour | effect | Cntr | Melodyne-style note editor. Follows the track by itself (FOLLOW in the top bar; TakeEngine's follower) and captures it against the host timeline ( `modules/dd_take`: sparse timeline take, capture FIFO, hazard-pointer hand-over, offline YIN/Viterbi pitch track, FLAC takes in Music/ddeonmadeit/Contour/Takes), finds notes, and plays the edit back with zero latency: a worker builds a TD-PSOLA grain table after every edit, the audio thread overlap-adds it from the take (unedited = sample-exact). Note tools: pitch / time / stretch, vibrato, drift, formant, level, split / join, undo; global Center / Drift / Vibrato / Transition / Formant / Transpose; key detection; bounce + drag out. 23 correction-style presets: NATURAL, TIGHT, CREATIVE, INTERNET GIRL, NEO SOUL, SOUL. Edits play live in the chain; PRINT (bounce) is optional. QA renders `passes: 2` (capture, then play the edit); `contour_tests` checks analysis, rendering and save/restore |
| Hush | effect | Hush | Per-sound de-esser on `dd::TakeEngine`: captures the vocal, finds every S / SH / T (sibilance band vs the voice's body and vs its own local background, `Analysis.cpp`), and gives each its own cut (automatic from Amount, louder ones more, or dragged by hand in the reduction lane). Split mode crossfades to a zero-phase 8th-order low band above Freq (no cut = sample-exact), Wide turns the whole sound down; live split-band de-esser for audio not yet captured; Listen (perf) solos what is removed. Follows the track like Contour (FOLLOW). 18 presets: VOCAL, RAP, SINGING, SPECIAL, INTERNET GIRL, NEO SOUL, SOUL. QA phrase `lyric` (the sung phrase with consonants), `passes: 2`; `hush_tests` |
| Orbit | effect | Orbt | 3D room placement heard from the listener's seat (`Spatializer.h`): two virtual sources (input L / R spread by Width) with travel delay (Doppler), 1/r^0.9 distance, air absorption, near-ear level and Woodworth ITD, through interpolated minimum-phase HRIRs (`Hrtf.h`; Viking HRTF v2, CC BY 4.0, 4 pinna sets as the `perfHead` Ears; `hrtf/make_hrtf.py` builds `Resources/hrtf.bin`, embedded with juce_add_binary_data); 24 shoebox image sources per source and a 16-line FDN (RT60 from the room, Sabine) panned onto 16 fixed directions, each rendered with its own HRIR (`perfOutput` Speakers = amplitude panning); room EQ cuts low build-up in small rooms; loudness normalised per room; side HPF keeps the sub mono. 14 rooms x Size (`Room.h`, shared with the drawn view; 1.1 appended Echo Chamber and Theater: room choices only grow at the end), Motion paths locked to the host beat (the 4th dimension), every position a parameter. `RoomView` draws the room in perspective (behind / above / side, drag to place, Shift-drag or wheel = height, right-drag turns), with width arc, reflection rays, trail and rings. FIRs run 16 outputs at a time on `Float4` vector-extension registers (SSE / NEON); the editor is zoomable. 50 presets: AROUND YOU, ROOMS, MOTION, TRAVIS SCOTT, TAME IMPALA, TRIP HOP, MIX, INTERNET GIRL, NEO SOUL, SOUL. QA phrase `demo` |
| Mirage | effect | Mrge | Visualiser (audio untouched) for screen recordings: a wide resizable editor (size kept in the state) with its own palette, not the house look: every pixel goes through one red -> orange -> Tarantino-yellow ramp (`Palette` in `MirageView.h`), turned around the colour wheel by `hue` (luma kept, blue pales to white; the glowing dot by DEON opens `HueWheel` in a `CallOutBox`; menus, bubble and resize grip share one `PanelLook`). `StereoTap` (lock-free, monotonic write counter) feeds `Analysis.h` on the message thread (FFT, 160 log bands with AGC, levels, hit detector, waveform history, older spectra). The window is a scene (`scene`: Dunes, Burst, Terrain, Figure, Tunnel; `Scenes.cpp`, each fills a float brightness buffer; the eclipse / dunes dials are relabelled per scene) through a style (`style`: Film grain + mesh, CRT tube with persistence, bloom, barrel warp and scanlines, VHS smear / tracking tears / dropouts; `Styles.cpp`) into a software image; then the instrument deck (levels, scope, waveform, LED spectrum, goniometer, HudDial controls) and a scrolling thermal strip; static chrome is cached per scale. Header: DEON + hue dot, SCENE / STYLE keys, preset selector in the middle (category menu), transport. Dot-matrix text: `DotFont.h`. 10 params (choices only grow at the end), 27 presets (SCENES, ABSTRACT, CRT, VHS, INTERNET GIRL, NEO SOUL, SOUL). Keep render + paint under ~9 ms at 1600x440 for every scene x style (no std::floor in pixel loops; images take the current colour's opacity: setOpacity (1) before drawImage) |
