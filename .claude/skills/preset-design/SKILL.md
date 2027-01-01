---
name: preset-design
description: Design factory presets that sound finished and fit a named style (808s, distorted bass, artist-inspired categories like Travis Scott, Mike Dean, untiljapan, Kanye), then lint, fill, loudness-match and de-duplicate them. Use when creating or changing presets for any plugin here.
---

# Preset design

## Workflow

1. **Define each category's signature first** (what every preset in it shares, and what no other
   category does). Write it down in the generator or a comment; it stops presets converging.
2. Author presets as JSON (`plugins/<Name>/Presets/<CATEGORY>/NN_Name.json`). Only the values that
   matter need writing at first; a Python dict list run through a small writer is the fastest way
   to author dozens.
3. Audition any JSON without rebuilding: `$H render --preset-file p.json --out x.wav`, then analyze.
4. `python3 tools/qa/preset_fill.py $H plugins/<Name>/Presets` -> every parameter listed.
5. `python3 tools/qa/preset_lint.py $H plugins/<Name>/Presets --categories "A,B"`.
6. Rebuild the harness (presets are embedded), `tools/qa/run_qa.sh <Name>`.
7. Loudness: `python3 tools/qa/normalize_presets.py plugins/<Name>/Presets qa-out/<Name>/renders/report.json --target -9.5`
   then rebuild + re-run QA. Repeat once. Presets that stay quiet are peak-limited (high crest):
   give them density (more clip / saturation / glue), never more output gain past the peak cap.
8. Similarity: fix every pair under 0.2 by changing something structural (dirt type, source,
   envelope class, FX, modulation), not by nudging a knob.
9. Variety: `python3 tools/qa/variety.py qa-out/<Name>/renders` compares how presets *play* (attack,
   sustain, articulation, tail, brightness, noise, width, movement). Fix pairs under ~0.8.
10. Look at `qa-out/<Name>/renders/sheet.png`: every tile should look different.

**Variety rule (owner feedback on Afterglow 1.0: "most of them sounded like the same sound with
different effects").** A bank must not be one patch with different FX. Plan each category as a set of
ROLES before writing values: pad, keys, pluck, lead, bell/mallet, texture/soundscape, bass/drone,
strings/brass/choir, one EXTREME (pushed hard: distortion, gates, wow, crush) and one SUBTLE (dry, soft,
close, almost no FX). No two presets may share source + envelope class + register. Prefix extreme and
subtle descriptions with "EXTREME:" / "SUBTLE:" so the owner can find them.

Names: evocative, no artist names inside preset names (categories carry the style). Descriptions:
one sentence of what it is plus how to play it ("overlap notes to slide"). Keep them short enough to show uncut:
Afterglow's horizon gives two lines (about 182 characters, `maxDescription` in qa.json, checked by preset_lint);
a longer one ends in "..." and loses its how-to-play tip. Snapshot the preset if it's near the limit.

## SubGrit engine semantics (reuse for similar synths)

- `pitchAmt`/`pitchTime`: 808 punch, semitones above the note falling to ~5% in that many ms.
  Classic 5-9 st / 40-90 ms; kick-like 19-36 st / 18-30 ms; "boing" 12 st / 110 ms.
- `bodyDrive` (808 Warmth): rounds the sine toward a square *before* dirt. 0.5+ = squared, Vultures/rage.
- `aDecay` is time-to-silence; -20 dB arrives at ~25% of it. Sustain holds a floor; release cuts at note-off.
  Short bounce: 550-1200 ms, sustain 0. Held trap 808: 2-5 s, sustain 0.4-0.8, release 100-300 ms.
- `glide` (ms to ~95%) with `legato` = slides only when notes overlap; `glideMode Always` = every note.
- `diveAmt/diveTime`: pitch falls after note-off (Travis-style tail drop). Needs release >= diveTime/2.
- `dirtDrive` max gain: Tape 28 dB, Fold 20, Crush 18, Fuzz 30, others 32. `subKeep` 0.6-0.85 keeps
  distorted 808s full; `xover` 90-140 Hz.
- Delay/chorus/space only process content above 200 Hz: on a clean sine 808 they are nearly inaudible,
  so give echo-centric presets enough harmonics (drive or an osc layer).
- `clip` adds density at a -1 dBFS ceiling; `outGain` is for loudness matching only.

## Style signatures used for SubGrit (researched, keep consistent)

- **Travis Scott**: dark and psychedelic. Tape/Tube saturation with high Sub Keep, long legato glides,
  release dives, darker high cut (3-6.5 kHz), chorus/space haze on the harmonics only. Utopia/FE!N rage:
  fuzz or clip with an octave-up square layer, squared bodies. "The Plan"-type pulse: resonant saw,
  tape, 1/16 tremolo, chorus width.
- **Mike Dean**: Moog (Minimoog Model D, Grandmother, Matriarch) synth bass: saw/square oscillators
  carry the sound and the 808 body is only a sub, driven resonant ladder filter with an envelope blip,
  portamento, analog drift, delayed vibrato for lead-bass, delay throws, plus his Yeezus-style
  distortion on 808s (amp-style with a 1 kHz honk).
- **untiljapan**: cinematic, polished, heavy and *echoed* bass. Every preset uses delay and/or space,
  lo-fi textures (crush, fold, rectify), slow filter breathing, vibrato ghosts, glue for polish.
- **Ye (Kanye)**, by era: 808s & Heartbreak = long, nearly clean TR-808 boom; Yeezus = industrial
  (amp/crush, square + saw, noise, stuttering drive, acid fold); TLOP/Donda = stadium distortion with
  huge space, organ-like sustained subs; Vultures = flat-topped, massively clipped 808s.
- **YEEZUS** (its own category in every plugin): industrial, abrasive and minimal, produced by Daft Punk,
  Gesaffelstein, Arca, Hudson Mohawke, TNGHT and Mike Dean, reduced by Rick Rubin. Track references:
  On Sight (squelching acid, fuzz), Black Skinhead (stomping tribal floor toms, heavy breathing),
  I Am A God (crushed hits, screams), New Slaves (one bare buzzing synth), Hold My Liquor (dark
  distorted pads), Send It Up (alarm-like synth), Blood On The Leaves (TNGHT horn blasts), Bound 2
  (dusty soul break). Mix the extremes: some presets brutal (amp, rectify, crush, gates), some bare and
  dry (the Rubin reduction).
- **MOSHC0RE** (category in every plugin): moshc0re is an underground rapper who self-produces in the
  Playboi Carti / Ken Carson (Opium) rage lane and tags #techno; titles are sci-fi and brutalist
  (INTERGALACTIC, ALIEN, SYNTHETIC, BRUTALIST, C0RPROGANDA, EGO DEATH, LIGHTS LIGHTS LIGHTS, LONESOME;
  INTERGALACTIC ~119 BPM, SEMPER FI ~84 / 168). Researched from tags, titles and BPMs, not by ear: ask the
  owner for reference tracks before reworking it. Signature: blown-out clipped rage 808s with long slides,
  bright detuned supersaw rage leads, techno (kick-808s, EBM 16th pulses, S&H sequences, dub-techno chords,
  hoovers, strobes), alien textures (theremin, wobble, 8-bit), gothic vamp choir and organ, one bare SUBTLE preset.
- **KING** (SubGrit + Kitroom): Ye's KING, the opener of BULLY (2026), industrial hip-hop compared to
  Yeezus, TLOP and a darker MBDTF. Reviews describe a heavy bass line loud in the mix "made to be blasted
  throughout a stadium", heavy drums, a repeating alarm/ringing-phone sound and a looped gospel-preacher
  sample (Duke Edwards). Researched from reviews, not by ear: recreations, never the record's audio.
  Signature: a mid-forward stadium bass line (sub + saw/square, tube), a long taped 808, alarm-rhythm
  gated grit, industrial stomp, kick-808 boom; kits huge and glued or hammered and dry, one soft church room.
- **TRIP HOP** (SubGrit + Kitroom + Afterglow): measured from a reference beat the owner sent ("The Wall",
  Massive Attack / Sneaker Pimps type, 79 BPM, D / G minor). Pure sine sub with a soft attack; mono dusty
  break (47 Hz kick, fat 195 Hz snare, dark hats, tape + light crush); warm clean guitar with a 1/16 Trem pump,
  wide chorus warble and a dark room; scooping "aah" choir lead; hollow square keys with dub echo; slow wide
  high strings. Matching method: audio-qa skill, "Matching a reference track".
- **SAFE** (SubGrit + Afterglow; owner said no drums): SAFE (Saif Musaad), Toronto R&B / trap, sing-rap;
  reviews: moody R&B with a street edge, "evocative sub-bass and vaporous atmospherics"; STAY (2019) adds
  dancehall and afrobeat (DJ Dahi, T-Minus, Doc McKinney, Pluss on Paid In Full ft. Carti). Researched from
  reviews and credits, not by ear. Signature: underwater low-passed 808s and keys, dark 80s synth bass and
  lead (Doc McKinney), afro / dancehall plucks (marimba, muted guitar, log bass), reverse-swell haze,
  vocal chops. Keep it apart from BRENT FAIYAZ (bright Rhodes, airy choir) and MASSIVE ATTACK (kalimba).
- **Bouncy 808s**: dry and simple. Punch + knock + short decay for bounce; clean sustained subs;
  drill slides; pluggnb soft and low-passed; Detroit kick-808; phonk fold+clip.

## Guitar presets (Sunburst)

Each preset is a guitar part: pick the instrument first (acoustic, nylon, jazz box, solidbody, orange / club
hollow), then the playing (pick, palm mute, strum, ring, legato, double), then the rig. Two presets that share
instrument + amp channel + legato style read as duplicates on the `guitar` phrase (analyzer < 0.15); change
the guitar or the register (transpose +12 for a high lead). Amp channels are level-matched across Gain, so
`outGain` stays within a few dB. Target -14 LUFS +-3 on `guitar`; clean plucked presets are peak-limited:
give them glue rather than gain.

## Loudness reference (SubGrit)

Demo phrase target -9.5 LUFS, window -11.0 to -8.0, true peak <= -0.8 dBTP. Slammed presets end up
with outGain around -5 to -8 dB; clean percussive ones need clip 0.4-0.6 to reach the window.

## Kit presets (Kitroom)

A drum preset = mic balance + tuning + bus processing + which recorded sound sits in each slot. The
sound choice lives in `"extra": {"kit": {"kick": "drs_kick_dead", ...}}` (PresetManager extra hooks), so
`preset_fill.py` keeps it. Character comes from: tuning (jazz high, ballad low), Decay (dead 70s toms),
Close vs Overheads vs Room, glue/clip for density, width. Target -18 LUFS +-2 on the `drums` phrase;
clean presets are peak-limited (crest ~21 dB), so give quiet ones a little glue rather than gain.

## Pad / texture presets (Afterglow)

Signatures used (keep them apart): **Tame Impala** = Juno PWM saws + heavy phaser + tape wow + Currents-style
pump, glide leads with vibrato. **Massive Attack** = dark (cutoff < 1.5 kHz, high cut 6-9 kHz), dub delay with
dark feedback, vinyl, slow LFO 2 filter breathing, eerie choir, drones. **Brent Faiyaz** = Tines Rhodes with
tremolo, airy choir, soft attacks, gentle tape and lo-fi, nothing harsh. **Mike Dean** = big saws, resonant
ladder sweeps from the mod envelope, legato glide solos with delayed vibrato, brass swells, huge halls.
**Travis Scott** = eerie detuned FM bells, vocal textures, flute leads (sine + pitched air), 16th gates,
bitcrushed drones, very long dark reverb with shimmer. **Yeezus** = see above: Sync screams, square alarms,
amp-driven horn stabs, rectified buzz, gated breath. Every preset sets all FX switches explicitly; macros
stay at 0 in factory presets. **Don Toliver** (1.17, from reviews and credits of NITROUS and
OCTANE, 2026, not by ear) = glossy psychedelic trap-R&B; NITROUS: self-produced on the Orchid chord synth he
designed with Kevin Parker, Houston rap meets house (Vogue) and hyperpop, pulsating gated saws (Party With The
Boys), Yeezus-industrial fuzz on a synthesised choir (New Life), short club basses (MSG), glitch (Headache),
dark drones (War Hero), dark marching brass ($100,000,000), soft strums (Centerstage); OCTANE: syrupy detuned
layers over strings with gritty guitar through the haze (E85), horn chops, Rosary's strings and sax, nocturnal
keys, a sugary synth-pop closer (Sweet Home). Keep it apart from TRAVIS SCOTT (eerie bells, flute, drones). **Elle Shimada** (1.18, from reviews, the label page and
interviews, not by ear) = Tokyo-born, Melbourne-based violinist / producer; DAUGHTER WATER (EP, 2026): violin-led
oceanic chamber jazz ("lover girl jazz"), the violin singing free, ocean waves throughout (Wind noise swelling
on a ~0.1 Hz LFO), gentle jazz keys and sweeping cinematic strings (REN, KIM), soothing lobby calm (AAKANKSHA),
joyful pizzicato (FAZAH & REEM); around it: piano lullabies, a groovy synth bass under a synth + violin line
(ANSWERED PRAYERS), huge synth leads (RESOLUTE), wailing sax (FREEDOM), drum'n'bass reese, jittery FM, found
sound (kitchen utensils, wind), spiritual-jazz flute (ASTRAL TRAVELLING). The UI font has no "≠": write her
debut as "her 2022 debut album" in preset text. An artist preset that is one Live instrument plus effects lands on
top of LIVE's own preset for it (Daughter Water Violin was 0.14 from LIVE - Solo Violin, and QA flags < 0.15): give it
a second layer (here Tremolo Strings an octave down), its own envelope (a 450 ms swell) and tone, then check its
nearest neighbour against the whole bank, not only its own category.

**Ambient** (1.19, AMBIENT) = organic textural soundscapes: no rhythm (pump, arp, synced LFOs off; delays are
dark washes with wobble), slow motion on a held chord (LFO 2 at 0.02-0.06 Hz on filter / shape / blend), swells of
1.5-5 s and releases of 6-12 s (struck sources ring by themselves), big dark rooms, and in every preset a recorded
(Live) layer, breath (Air / Choir) or a weather bed (Wind, Vinyl as rain / leaves); no Analog or Sync. UNIQUE already
owns the singing bowl, bowed cymbal, wind chimes and water drops, ELLE SHIMADA the air + wind tide: don't redo them.
Previews play a slow two-chord phrase (`previewPhraseByCategory`; the struck presets get rolled chords plus a sparse
melody under their own "AMBIENT - Name" keys) at QA-like velocities (~95-100: soft velocities pick quiet
recordings), and `previewLoudnessByCategory` levels them to -14 LUFS in make_previews.py, since Output only
matches loudness on QA's mixed phrase. Very slow LFOs run free, so a preset's loudness in `render-all` depends on
the phase the previous presets left: keep LFO 2's reach on cutoff / shape modest (Cave Choir moved 3 dB). Keep the highs'
L/R correlation (analyze.py "width") at or above ~0.15 for tonal presets: Width above 1 plus ping-pong pushed some
below 0 (out of phase in mono); a wind or rain bed sits near 0 by nature, which is fine.

**Strings** (1.20, STRINGS) = real recorded strings played as the players would, not pads made from them: Live layers
only, no oscillators. Solo presets are Legato lines (40-55 ms shift glide; each new note slurs into its own
recording), and the non-vibrato Iowa solos (cello, viola) get LFO 1 vibrato at 5.3-5.6 Hz, +-13-15 cents, fading in
over ~420 ms, plus a little drift; the VSCO violin and sections carry their own vibrato. Sections play chords with
bowed envelopes (80-200 ms attack, 0.9-1.5 s release) into real-sized halls (size 0.6-0.85, mix 0.2-0.4); pairs
layer a section with the one an octave below (tutti, low strings, duo). Shorts (spiccato, pizzicato) need glue
0.45-0.6 and +2-6 dB Output to reach -14 LUFS through the limiter. Names must be unique across the whole bank
(LIVE already has Solo Violin, MIKE DEAN a Cinematic Swell, SOUL the Philly strings): preset_lint catches it.
Previews give every role its phrase (a slurred melody, the Dm-Bb-F-C chords, eighth-note ostinatos, a walking
bass, stabs at 140 BPM) at QA-like velocities. Check the solo previews' tuning note by note (pitch_track on the
middle of each note): it found the old violin's 15-cent errors.

Live layers: Shape picks the dynamic, and the softest recordings can be far quieter than the next: Tremolo
Strings' pp layer is ~20 dB under its mp (Shape 0.15 vs 0.35), soft upright piano and vibraphone 5-10 dB. For a
soft timbre without vanishing, go one notch up and darken with the filter; spiky struck presets need glue / tape
drive to reach the loudness window under the peak cap, not more output gain.

Afterglow sources (shape / char): Analog (saw->pulse / PWM), Strings (brightness / 4'), Choir (vowel
A-E-I-O-U / breath), Glass (FM index / ratio), Tines (bark / tine), Air (breath / pitchedness), Sine
(->triangle / octave), Pluck (brightness / ring time 0.35-16 s: harp, harpsichord, nylon), Organ (drawbars
flute 0, jazz .25, gospel .5, reed .75, full 1 / percussion+click), Mallet (hardness / bar: marimba <.2,
vibes <.4, kalimba <.6, glock <.8, steel), Sync (slave ratio 1-8x, sweep it with Shape Env / master saw
blend), Electric (pickup 0 neck .. 1 bridge / sustain 0 palm-muted .. 1 singing). Pluck, Mallet and
Electric ring by themselves: give them amp sustain 1 and let the source decay.

Electric guitar presets (GUITAR): Electric source, voice filter open (it is the guitar's tone knob), Dirt as
the amp (Tube = clean/edge, Amp = crunch/high gain, Fuzz = pedal) with CAB on (1x12 Combo or 4x12 Stack),
`strum` 4-14 ms for chords, amp release 70-260 ms (fingers muting the strings). With CAB on the processor
tightens the lows before the drive, distorts the full range and adds a tone stack. Judge the tone with
`tools/qa/spectrum.py` on the renders: crunch ~flat 160 Hz-2.5 kHz, -20 dB by 6 kHz, -50 dB by 10 kHz.
Double-track rhythm parts with a second Electric layer panned opposite and a few cents apart. QA and
previews use the `mixed` phrase (held chord, arpeggio, stabs, legato melody) so plucks are heard fairly.
The generator lives outside the repo; the JSON files are the source of truth.

