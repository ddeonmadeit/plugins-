---
name: sample-plugin
description: Build a sample-based instrument (acoustic drums, real instruments) in this repo - find licensable multi-sampled recordings, turn them into a compact library, stream them in a JUCE plugin with velocity layers and round robin, ship the library in the macOS installer. Use for any plugin that must sound like a real recorded instrument rather than a synth.
---

# Sample-based instruments (worked example: plugins/Kitroom)

"Authentic / real sounding" means real recordings. Synthesis or a handful of one-shots sounds fake in
seconds. Kitroom plays multi-mic drum kits with ~10-60 velocity layers per articulation.

## 1. Source recordings you can redistribute

- **DrumGizmo kits** (https://drumgizmo.org/wiki/doku.php?id=kits:drskit and `id=kits:muldjordkit`), CC BY 4.0: DRSKit 2.1 (studio kit incl.
  brushes) and MuldjordKit 3 are used. 13-16 mic channels, 44.1 kHz float WAV, many hits per
  instrument, XML maps instrument -> hits -> channel files. Credit is required: keep ATTRIBUTION.txt
  in the library and the credit line in the UI.
- Check every license for redistribution in a commercial-or-free plugin. Avoid NC licenses.
- Record the md5 of each download in `library/sources.json`; the builder verifies it.
- The Aasimonster (CC BY 4.0, 2.3 GB) adds tight, punchy kicks and a cracking snare. Its overheads and rooms are
  recorded ~10 ms late (~25 ms on the kicks: the "double hits" its README warns about), so sources.json pulls them
  forward (`ambientLeadMs`, per kit and per sound) to land 2-5 ms after the close mic; its rooms are also ~10 dB
  hotter than the other kits' (`roomTrimDb: -10`). Measure both on any new kit (onset of each mic vs the close mic).
- Hand claps: VCSL (Versilian Community Sample Library, CC0) `Idiophones/Struck Idiophones/Claps`, fetched file by
  file from raw.githubusercontent.com at a pinned commit (a `"type": "files"` source). There is no close/room
  recording, so the builder puts them in the DRS room: close mic -> room transfer measured from the built DRS
  snare (Wiener estimate, then each 1/3 octave scaled to the measured room/close power ratio because the diffuse
  top end is not coherent with the close mic; it predicts held-out snare rooms within ~1 dB per band and the same
  decay). The tight clap is real solo claps stacked 6-24 ms apart, a little detuned and spread across the stereo.

## 2. Library pipeline (`plugins/<Name>/library/`)

`build_library.py --kits DIR --out DIR [--download] [--discard-kits] [--only ids]` and `sources.json`
(kit list, mic channel names, which instruments make up each sound and articulation, processing
constants). What it does per sound, and why:

- Mix down to **5 stems**: close (paired close mics summed after polarity + lag alignment on the
  loudest hit, lag search limited per drum: snare 40, kick 150 samples, otherwise periodic tones alias),
  overheads L/R, room L/R. Users get Close / Overheads / Room faders, which is what makes it sound
  like a recorded kit instead of samples.
- Keep the close-vs-overhead arrival time as recorded (that delay *is* the realism).
- Balance close vs overheads per drum type, trim lead-in (-2 ms before 1% of peak) and tail
  (-72 dB + 30 ms; cymbals capped with a 1 s fade), normalize the sound to a per-category peak target,
  cap the boost (+20 dB) so quiet brush recordings don't bring their noise floor up.
- Measure **loudness** of each hit (RMS of the first 60 ms of the default mix) for velocity mapping.
- Measure **closePan**: which overhead hears the piece first (spaced pair) -> pan position for the
  close mic so both images agree. Kick/snare forced to 0. Per-kit `overheadTrimDb` /
  `overheadCentreLag` correct a lopsided overhead pair.
- Write 16-bit FLAC per hit (`sounds/<id>/<art>/NN.flac`) + `catalog.json`. 31 sounds = 225 MB.

Iterate with `--only id,id` (merges into the existing catalog). Full build: ~2 min locally, raw kits
~8 GB unpacked, so CI uses `--download --discard-kits` (one kit on disk at a time).

## 3. Plugin side (copy from Kitroom)

- `Library.h/.cpp`: finds the library via `$<NAME>_LIBRARY`, then
  `~/Library/Application Support/ddeonmadeit/<Name>/Library`, then `/Library/...`; parses the catalog;
  `load()` decodes one sound to int16 in memory (FLAC via AudioFormatManager).
- `SoundLoader` (a juce::Thread): per-slot `request(id)`, the audio thread reads an atomic raw pointer;
  swapped-out sounds sit in a retire pool for 30 s before being freed, and all refcount changes happen on
  the loader thread, so the audio thread never frees memory.
- **Offline renders**: in `processBlock`, `if (isNonRealtime()) loader->waitUntilIdle();` FL's export and
  the harness then never render silence while samples load. The harness sets non-realtime for
  render/snapshot and runs one offline warm-up block before `stress`.
- `DrumEngine`: 96 voices, at most 6 per articulation (oldest fades 20 ms), Hermite interpolation per
  stem (tune = playback rate), choke groups (closed/pedal hat fade open hats over 45 ms), articulation
  fallback chain (half-open -> open, rimshot -> center).
- **Velocity**: target loudness = loudest layer + 40*log10(v) (GM/DLS curve, bent by a Velocity knob);
  pick among the 3-4 layers nearest that loudness, never the one just played (round robin); make up
  the rest with gain (-30..+1.5 dB). Picking by *rank* instead squashes dynamics, because recordings
  have many loud hits and few soft ones.
- Kit choice (which sound in each slot) is not a parameter: it lives in the preset JSON under
  `"extra": {"kit": {...}}` via `PresetManager::onApplyExtra / onCaptureExtra`, and in the state XML.
- Key map: per-articulation primary keys + GM aliases in a `std::array<std::atomic<int>,128>`; MIDI learn
  by polling from a UI timer. Show keys with `dd::noteName()`: the host's own names (FL Studio MIDI 60 = C5, Ableton C3).
- Master: width on M/S with an LR4 high-pass on the side (lows stay mono whatever the rooms do), glue,
  clipper, output gain.
- Punch (per piece): no detector, since each voice knows where its hit starts. Attack held up to +6 dB for the
  first few ms (kick 8 ms, cosine out by 26 ms), the body pulled down up to -6 dB (kick from 45 to 150 ms),
  on the close mic; half of it on the overheads; rooms untouched, so the kit hits harder and still sounds real.

## 4. UI

A drawn instrument beats a grid of knobs here: Kitroom's `KitView` paints every piece with Graphics
paths (cymbal gradients, lacquered shells in the kit's finish colour, chrome hoops), flashes pieces on
hits, shows NAME + key pills, click = select + audition. The selected piece's editor (`ElementPanel`)
has the sound swap combo, articulation rows with key learn, and per-piece knobs.

## 5. QA specifics

- Harness phrases: `drums` (5 bars at 96 BPM: groove with ghost notes, ride bar, tom fill, crashes)
  for presets/previews; `drumvel` for `tools/qa/drum_velocity.py` (velocity response per note).
- `qa.json`: `"phrase": "drums"`, loudness target -18 LUFS +-2 (acoustic drums have ~20 dB crest),
  `"previewPhrase": "drums"`, `"previewBacking": false` (no synthetic hats under real drums).
- Run QA with `KITROOM_LIBRARY=<built library>` or every render is silent.
- Normalize loop: normalize -> build -> render-all -> **analyze** -> normalize again (normalize reads
  report.json; skipping analyze applies the same correction twice).

## 6. CI and installers (already generic)

- `libraries` job: builds every `plugins/*/library/build_library.py` once, caches `libraries/` keyed on
  the hash of `plugins/*/library/**` (`enableCrossOsArchive`), so both Linux QA and the macOS job restore
  it. Bump `sample-libraries-vN` in the key to force a rebuild.
- Both jobs export `<NAME>_LIBRARY=$PWD/libraries/<Name>`.
- `package_macos.sh build dist libraries`: the .pkg gets a third component installing the library to
  `/Library/Application Support/ddeonmadeit/<Name>/Library`; the .zip carries `<Name> Library/`, which
  `Install.command` copies to `~/Library/Application Support/...`.
- `package_windows.sh build dist libraries`: the installer puts the library in
  `C:\ProgramData\ddeonmadeit\<Name>\Library` and the zip's Install.ps1 copies `<Name> Library/` there. The
  plug-in's lookup off macOS is `commonApplicationDataDirectory` (or `userApplicationDataDirectory`) +
  `ddeonmadeit/<Name>/Library`: keep both platforms' paths in `findInstalled()`.
- Plugin-specific install text: `plugins/<Name>/README.txt` (appended to both zips' README, so no Mac-only wording) and
  `site.json` `installTips` / `previewNote` (download page + release notes).

## 7. Guitars (worked example: plugins/Sunburst)

- Sources (all CC0 1.0, listed with md5 in `library/sources.json`): Karoryfer Shinyguitar (archtop recorded
  through its pickup *and* a mic at once: `_1` = mic, `_2` = pickup, so one library gives an acoustic and a jazz
  box), Emilyguitar (an SG recorded direct: ideal into an amp model), Black And Green Guitars (Gretsch + Hofner
  hollowbodies, chromatic, hammer-on and release samples), FreePats Spanish Classical Guitar (nylon, chromatic,
  one layer). Download the GitHub *release* zips: the Black And Green git repo has `* text eol=crlf`, so a clone
  corrupts every WAV.
- Naming traps: Black And Green names notes an octave up (`e3` = MIDI 40); FreePats file names are wrong
  (`G1.wav` plays G2). The builder checks every name against a YIN pitch estimate, stores the tuning error in
  cents (the voice plays it back in tune) and ignores estimates more than 0.6 st off (high or quiet notes).
- Size: trimmed tails, notes capped at 6 s with a fade, 3 round robins per layer: six guitars = 131 MB of FLAC.
- Engine (`GuitarEngine`): six strings; each note goes to the cheapest string (lowest fret, never one already
  held), so a new note on a ringing string stops it and chords spread naturally. Velocity -> layer by loudness
  (as Kitroom), one-layer instruments also darken with velocity. Legato on the held string: Hammer (hammer
  sample or the sustain sample started past the pick) or Slide (the ringing voice glides). Strum queue copied
  from Afterglow. Track 1 = a double take (another round robin, 12-28 ms late, a few cents off).
- String noise is its own knob and the only thing that plays noise: release damping samples on note-off,
  synthesized squeaks on position shifts along wound strings, slide scrapes, pick ticks. At 0 it is silent.
  Seed the engine's RNG in reset(): random round robins otherwise make every render different and loudness
  normalization never converges.
- Doubles and rooms must stay mono below the low strings: Sunburst high-passes the side at 240 Hz (4th order);
  at 150 Hz double-tracked presets failed the analyzer's sub-mono check.

## 8. Orchestral / live instruments (worked example: plugins/Afterglow, the Live source)

- Sources: VSCO 2 CE and VCSL (Versilian Studios, CC0), fetched file by file from raw.githubusercontent.com at
  pinned commits; `library/sources.json` lists every file with its md5 and its *true* MIDI note. Most of both
  libraries name notes an octave low (C3 = middle C): measure every file's pitch (YIN) when you add instruments;
  only the solo violin, Steinway grand and concert harp were named right. Bells and glockenspiel read unreliably
  (inharmonic): pick the octave that lands them in their real range.
- String sections: cellos below MIDI 52, violas 52-61, violins from 62, one section per recorded note.
- Sustains get a loop the builder finds itself: in the steady part (after the attack), a whole number of pitch
  periods long (~1.1 s), ending where a 2048-sample window best matches the one before the loop start, with a
  160 ms equal-gain crossfade baked into the samples before loopEnd and a 64-frame guard after it (the start of
  the loop) for interpolation. Measured wrap step: ~0.4x a typical sample step, no clicks. Measure a sustain's
  loudness on its loop, not its first 250 ms (slow organ / bowed attacks read 3+ dB low otherwise).
- 1.19: 26 instruments, 827 samples = 122 MB of FLAC (one-shots capped at 2.5-6 s).
- Plucked additions (1.16): VCSL's plucked idiophones and zithers are named an octave low too. Kalimba / mbira tines
  are inharmonic and ring sympathetically, so YIN alone misleads: check each file's spectrum at name + 12 (it
  dominates for every confirmed tine; drop files where it doesn't, as with five high kalimba tines). Traditional
  tunings sit up to 55 cents off; `cents` retunes them. Plucked strings start sharp (a hard dan tranh pluck: +1
  st, settling over ~1.5 s), so their instruments measure tuning over a later `tuneWindow` ([0.6, 1.6] s).
  One gain per instrument is peak-limited: drop a take whose transient peaks far above the rest (one mbira key
  held the whole mbira 7 dB down).
- Strings (1.20): VSCO's section sustains (violin / viola / cello sections, solo contrabass: all named an octave low,
  2 dynamics) plus solo cello and viola from the University of Iowa MIS (theremin.music.uiowa.edu; "freely
  available ... used for any projects, without restrictions"; repo entry with a `url` instead of a commit). Iowa
  files are chromatic runs, one per string and dynamic, notes separated by digital silence: `split` cuts them at
  -35 dB below the loudest frame and names each note by its measured pitch (file names can be off by a note;
  players sit up to 40 cents off). Iowa's players don't use vibrato and scoop into notes by up to 50 cents, so
  `steadyLoop` finds the longest stretch whose pitch stays within 15 cents (`pitch_track`: NCC within 1.5 st of
  the note, no octave errors), tunes by it, loops only inside it (>= 0.45 s, else the note is dropped), and evens
  the level across the loop (short bowed notes swell). Among takes of one note (several strings), the one that
  holds longest wins, then the higher string. Presets add a delayed LFO 1 vibrato (5.3 Hz, +-15 cents, 420 ms fade).
- Check every loop, not just the file: pitch range inside the loop and start-vs-end pitch (a loop spanning a
  scoop replays it every cycle), and tuning measured on the loop (`tuneLoop`: the solo violin's loud notes were
  tuned on their attack and played 12-15 cents off; one clarinet take labelled F#5 is an F). `evenLevels` pulls a
  take more than 2 dB off its four nearest other notes back to 2 dB (the contrabass's open A rang 10 dB hot).
  A dynamic layer that covers only part of the range makes loud notes borrow a recording far away: drop it (the
  contrabass pizz's loud layer) or rank dynamics per folder (spiccato mixes v1/v2 sections with a v1/v3 bass).
- 34 instruments, ~1,400 samples = ~160 MB of FLAC.
- Plugin: `LiveLoader` takes the wanted instrument per layer through atomics (the audio thread never locks),
  polls on its own thread, retires replaced instruments for 30 s. The voice picks the nearest recorded note in
  the dynamic layer the velocity asks for on its first block and plays it at hz / rootHz (glide, bend and
  vibrato stay smooth); offline renders wait for loading in processBlock. A layer holds up to 8 players (zone,
  position, gain ramp): Legato mode fades the old note's recording out while the new note's own recording fades
  in past its attack (70 ms equal power; struck instruments restrike, 12 ms); once CC 1 moves, a held sustain
  plays every recorded dynamic the wheel reaches, weighted linearly (takes are different performances, powers
  add, so the level climbs evenly in dB). Old presets stay bit-identical: check by rendering every Live preset
  with the previous build and the new one against the same library.

## 9. Choir (worked example: plugins/Sunday)

- Source: VocalSet (Zenodo 1442513, CC BY 4.0): 20 trained singers, every one singing a e i o u scales
  straight, with vibrato and at pp / f. The builder (`library/build_library.py --download`) reads only the
  takes it uses out of the 2 GB Zenodo zip by HTTP range requests (neighbouring members in one request:
  ~120 requests, not 2 per file; Zenodo answers a guest's few-thousandth request in an hour with 429, so
  retries wait, honouring Retry-After), finds every stable sung note (YIN), makes
  one sample per vowel and layer every 3 semitones from the note that needs the least change (TD-PSOLA keeps
  the formants; the plugin transposes at most 1.5 st), loops it (whole periods, 200 ms baked crossfade;
  `loopMatch` < 0.5 is dropped by the plugin) and writes 32 kHz FLAC (112 MB for all 20 singers).
  m9 is a countertenor: he sings with the women. Credit: ATTRIBUTION.txt + the README line.
- Three layers: soft (pp, vibrato), straight, full (f, vibrato). Singers' forte takes sit up to 10 dB above
  their straight ones, so the plugin levels each layer to its own target (-29 / -24 / -21 dB) per singer and
  keeps a quarter of each zone's deviation from that singer's median: single-singer notes within +-2 dB.
- One `ChoirShared` (SharedResourcePointer) per process owns the library, the CMU dictionary (shipped as
  dict.txt) and one bank per style (straight / vibrato); instances retain the style they play through atomics,
  a bank nobody wanted for 30 s is unloaded, then kept 30 s in a retire pool before it is freed.
- Engine (`Choir.cpp`): each key is a group of 1-10 singers, each with a seat (pan), a start delay, detune,
  drift, breath and a release sag; a singer's syllable is a list of segments (consonant noise bands, voice
  gain, mouth low-pass, vowel crossfades between recorded vowels). It renders in fixed 16-sample steps
  whatever block size the host sends (FL splits blocks to single samples: per-step work dominates).
- Words: `Lyrics.cpp` splits the text into syllables (dictionary, then letter rules), one per new note, chords
  share one; resets on transport start or a backward jump. Lyric changes reach the audio thread through a
  triple buffer.
- QA: phrase `choir` (chords, a legato line, a men's answer, a final chord); voices panned across the stage
  need a side high-pass (200 Hz) for the sub-mono check, and a DC blocker (lopsided glottal waveforms under
  gain envelopes leave DC). Loudness target -17 LUFS: a choir's crest factor is ~17-20 dB.
