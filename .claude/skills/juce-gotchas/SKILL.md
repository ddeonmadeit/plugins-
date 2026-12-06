---
name: juce-gotchas
description: JUCE 9 / CMake API details and pitfalls already hit in this repo (compile errors, pluginval failures, editor sizing, warnings). Read before writing JUCE code here or when a JUCE build or validation fails.
---

# JUCE 9 gotchas (pinned 9.0.4)

- Linux needs **libxi-dev** (new in JUCE 9) on top of the usual X11/ALSA/freetype packages.
- `juce_recommended_warning_flags` is strict: `-Wfloat-equal` (use `juce::exactlyEqual` /
  `juce::approximatelyEqual`), `-Wswitch-enum` (list every enum value, no `default:`),
  `-Wsign-conversion` (cast indices `(size_t)`), `-Wshadow` (lambda locals vs members).
- `createPluginFilter()` is already declared by juce_audio_processors; don't redeclare it.
- `AudioProcessor::createEditorIfNeeded()` is deprecated: use `createEditorAndMakeActive()`.
- `MessageManager::runDispatchLoopUntil()` doesn't exist without modal loops; headless snapshots just
  call `createComponentSnapshot()` after `setSize()` (timers won't have run, so scopes look empty).
- WAV writing: `WavAudioFormat::createWriterFor (std::unique_ptr<OutputStream>&, AudioFormatWriterOptions{}
  .withSampleRate().withNumChannels().withBitsPerSample (32).withSampleFormat (floatingPoint))`.
- `apvts.replaceState()` skips parameters whose snapped value already matches (a bool at 0.18 reads
  "off"), so pluginval's state-restore test fails. Use `dd::replaceStateExactly()`.
- `AudioProcessorEditor::setResizeLimits()` calls `resized()` immediately, before your saved zoom is
  applied. Read saved state first and only store the zoom from `resized()` after construction.
- `juce::dsp::Oversampling<float> (2 ch, factor 2 = 4x, filterHalfBandPolyphaseIIR, maxQuality, integerLatency=true)`:
  integer latency lets you delay dry paths exactly. `initProcessing (maxBlock)` must cover the largest
  chunk you pass, so process in fixed chunks.
- `juce_add_binary_data` names resources by bare file name: two `01_Init.json` in different folders
  collide, so keep file names unique (preset_lint checks this). Use only letters, digits, `_` and `-`:
  Makefile generators choke on `:` (a `4:20 ...json` preset broke the macOS build).
- Programs: `getNumPrograms()` must never return 0 (return 1 with "Init"). Expose factory presets only;
  the count must not change at runtime.
- The VST3 wrapper is built with LTO in Release: the first link takes ~3-4 min in the container. Iterate
  on `<Name>_Harness` (no LTO link, ~10 s incremental) and build `_VST3` only for pluginval.
- Fetching JUCE: use `-DFETCHCONTENT_SOURCE_DIR_JUCE=<checkout>` to avoid re-cloning; the tag lives in the
  root CMakeLists.txt. Read JUCE's BREAKING_CHANGES.md before bumping it.
- `-Wshadow` (part of the recommended warnings) fires on locals named like members, e.g. a FIFO
  `const auto scope = fifo.write (1)` inside a processor that has a `scope` member. Name them `w` / `rd`.
- An `AudioProcessor` that streams samples should honour `isNonRealtime()` (wait for loads): FL's export
  and offline bounces render faster than real time and would otherwise skip notes.
- Embedded fonts: `juce_add_binary_data (dd_fonts ...)` in the root CMakeLists, linked into every plugin and
  harness by `dd_add_plugin`; dd_gui includes `<DDFonts.h>` behind `__has_include`. Load once with
  `Typeface::createSystemTypefaceFor (data, size)` and build fonts as `juce::Font (juce::FontOptions (tf).withHeight (h))`.
  `getTypefaceForFont` only affects the *default* LookAndFeel, so route every font through `LookAndFeel::font()`.
- Static lighting / texture masks (film grain, Kitroom's spotlight darkness) are computed once into a
  `juce::Image` with `BitmapData` and drawn each paint; per-pixel work in `paint()` is too slow at 30 fps.

- `juce::SmoothedValue` starts from its constructor value, and `reset (sr, seconds)` keeps the current value.
  `dd::Dirt` declared `mixSm { 1.0f }`, so after every prepare the first 20 ms ramped from full drive to the
  preset's mix: the first note of every offline render (QA, previews) was distorted even with Dirt off.
  Snap smoothers to their targets (`setCurrentAndTargetValue`) on the first process after a reset; look for a
  loud, bright first 10-20 ms in renders as the symptom.

## Images drawn invisible

`Graphics::drawImage` / `drawImageAt` composite with the context's current opacity, which `setColour`
sets too: after `g.setColour (c.withAlpha (0.0f))` an image draws at 0 % (Mirage's window went black this
way). Call `g.setOpacity (1.0f)` right before drawing an image.

## Resizable editors that remember their size

`setResizeLimits` resizes the editor at once, so `resized()` runs before your own `setSize`. If
`resized()` stores the size in the processor (to keep it in the session), read the stored size into locals
first, then call `setResizable`, `setResizeLimits` and `setSize` (Mirage's editor).

## Per-pixel loops: no std::floor / std::ceil / std::lround

On plain x86-64 (no SSE4.1, which is what the universal macOS build targets for Intel) `std::floor`,
`std::ceil` and `std::lround` are library calls, not one instruction. In a loop over every pixel of a
software-rendered image they cost milliseconds (Mirage's Terrain and Burst scenes: 9 ms down to 3 ms).
Truncate with `(int) x` when x cannot be negative, or use a branch-based floor, and precompute anything that
depends only on the row, the column, the angle or the step (`mirage::fastFloor`, Scenes.cpp).

## Menus and call-out boxes in a custom palette

`PopupMenu` takes the colours of the LookAndFeel you hand it (`menu.setLookAndFeel (&look)`), and a
`CallOutBox` launched with a parent component draws its bubble with that parent's LookAndFeel
(`drawCallOutBoxBackground`). Mirage's editor and view share one `PanelLook` whose colours follow the hue
wheel, so the menus, the colour wheel's bubble and the resize grip all turn with the panel.

## macOS CI: pluginval aborts in AppleParavirtCommandBuffer

`Assertion failed: (_commandCurrentStorage.currentOffset), function -[AppleParavirtCommandBuffer
endCurrentChunk]` during pluginval's Editor Automation on the GitHub macOS runner (a VM) comes from
asynchronous Core Graphics drawing: JUCE makes plugin views layer-backed with `drawsAsynchronously`, so
the editor's drawing is replayed on the (virtual) GPU inside the host's process. A busy editor (Mirage
1.2: full-window repaints at 60 Hz with many vector overlays) hit it reproducibly. Override
`AudioProcessorEditor::wantsLayerBackedView()` to return false: the wrapper then adds the editor with
`windowRequiresSynchronousCoreGraphicsRendering` and it draws on the CPU. Even so it came back once (Mirage
1.3, Nov 2026, same code that had passed the day before), so the macOS pluginval step validates a plugin
again when, and only when, the log shows `AppleParavirt` (real Macs never load that driver). By Dec 2026 Mirage
hit it on the first attempt in most runs and twice in a row once (blocking Afterglow 1.18.0's release),
so that crash now gets up to three attempts.

## Linux pluginval: Segmentation fault right after "Fuzz parameters"

pluginval's own Linux VST3 host crashes now and then while it deletes the plugin after the last test (more
often on a loaded machine), so the log ends at "Starting tests in: pluginval / Fuzz parameters..." with no
SUCCESS. gdb shows it is the host, not the plugin: the main thread dies in
`std::unordered_map<int, std::vector<Steinberg::Linux::IEventHandler*>>::operator[]` called from the fd callback
lambda in `juce::RunLoop::Impl::registerEventHandler`, while the test thread sits in `deletePluginAsync` (an fd
callback outlives the run loop's handler map). `run_qa.sh` runs a crash that has no failed test again with the
same `--random-seed`: pluginval's tests are deterministic per seed, so a crash in the plugin comes back and
fails; this race doesn't. To get a backtrace: `xvfb-run -a gdb -batch -ex run -ex "thread apply all bt 25"
--args pluginval --strictness-level 8 --validate-in-process --validate X.vst3`, under load (stress renders).

## Right-click = the host's automation menu (FL Studio: Create automation clip)

Hosts offer their own menu for a parameter through VST3 `IComponentHandler3::createContextMenu`; JUCE wraps it
as `editor.getHostContext()->getContextMenuForParameter (param)` and `showNativeMenu (editor.getMouseXYRelative())`.
FL Studio shows Create automation clip / Link to controller there (VST3 only; FabFilter does the same), Cubase,
Bitwig, Reaper and Studio One their automation lane; Ableton has no such menu. `dd::gui::showParamMenu` does
it for every control, with our own menu (reset, how to automate in this host) everywhere else. Traps:
- JUCE 9 does not null-check the host's answer: Mixcraft, MuLab and DaVinci Resolve hand out IComponentHandler3
  but return no menu, and the plugin then crashes on it (JUCE issue #1788). Only known-good hosts are asked
  (`hostHasParamMenus` in dd_Widgets.cpp).
- A `juce::Slider` starts a drag (a host gesture: beginEdit) on a right-click, a `juce::Button` clicks on one,
  a `juce::ComboBox` ignores it. Controls must leave right-clicks alone: `dd::gui::paramPopup (*this, e)` first
  in mouseDown (Knob's slider, Toggle, LampSwitch, Key, scenes), `addParamPopup` on a stock ComboBox. A native
  host menu is modal and eats the mouse-up, so reset any "this was a popup" flag on the next mouse-down.
- A top-level `PopupMenu` has no parent to take a LookAndFeel from and draws in JUCE's grey default unless you
  call `menu.setLookAndFeel (&component.getLookAndFeel())`.
- `<Plugin>_Harness automation` (in run_qa.sh) puts the editor in a window on Xvfb and sends real mouse events
  through `ComponentPeer::handleMouseEvent`: a right-click on every tagged control must ask for its menu and
  change nothing; a drag / click must change values only inside gestures. A bare Xvfb has no window manager, so
  the WM_* atoms JUCE sets on a new window don't exist and Xlib's default handler exits (BadAtom): the harness
  installs a forgiving X error handler first (a JUCE app does that itself; the harness is not an app).

## No keys in a macOS VST3 editor (Ableton, FL Studio)

With `EDITOR_WANTS_KEYBOARD_FOCUS FALSE` (the dd_add_plugin default) the VST3 wrapper adds the editor with
`ComponentPeer::windowIgnoresKeyPresses`, so on macOS its NSView refuses first responder and `keyPressed`
never runs, whatever `setWantsKeyboardFocus` / `grabKeyboardFocus` say. The AU wrapper doesn't, so shortcuts
worked in AU and silently did nothing in VST3 (Cmd+Z then undid in the DAW instead). Editors with
shortcuts pass `WANTS_KEYBOARD` to dd_add_plugin; JUCE hands keys a component doesn't use (`return false`)
back up the responder chain, so the DAW still gets Space, its computer-keyboard MIDI and so on. Text in
an `AlertWindow` (preset Save As) always works: it is its own window. Buttons and ComboBoxes want focus by
default, so after a click they would eat Return / arrows: `dd::gui::giveKeysOnlyTo (root, canvas)` leaves
focus to the one component that has shortcuts.

## Windows (clang-cl)

- Build with clang-cl + lld-link + llvm-lib (the standalone LLVM in `C:\Program Files\LLVM`, not the clang that
  Visual Studio bundles); the root CMakeLists.txt refuses cl.exe (Orbit's `Float4` is a Clang vector extension).
  JUCE's `-flto` for clang-cl needs lld-link / llvm-lib: link.exe and lib.exe can't read LLVM bitcode.
- JUCE 9's WebP SSE4.1 / AVX2 kernels fail under clang-cl ("attribute 'target' multiversioning cannot be combined
  with attribute 'always_inline'" in rtmintrin.h, while configuring: JUCE builds juceaide then). The root
  CMakeLists.txt sets `JUCE_USE_WEBP=0` on Windows, also through `CFLAGS` / `CXXFLAGS` in the environment, which
  is the only way into juceaide's nested configure (JUCE passes it no flags). Don't load WebP images.
- `long` is 32-bit on Windows: sample counts and file offsets are `int64` / `size_t`, never `long`.
