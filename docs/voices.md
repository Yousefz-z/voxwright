# Voices

Voxwright ships 56 original voices. Each is a JSON file in [`plugins/voices/`](../plugins/voices) that chains effect blocks from the registry and exposes one to four quick sliders (macros). Every voice also gets Bass and Treble sliders from the finishing tone stage.

## Catalogue

### Natural

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Bright Alto | A low, clear female voice: learns your pitch and moves it up, with a slightly lighter vocal tract. | pitch (register) + eq + deesser | Height, Lightness |
| Deep Baritone | A lower, fuller version of your own voice. | pitch + eq + compressor | Depth, Body |
| Little Sprout | A small child: high pitch and a short vocal tract. | pitch (register) + eq + deesser | Age |
| Low Tenor | Slightly deeper and calmer; subtle enough for meetings. | pitch + eq | Depth |
| Natural Feminine | A believable female speaking voice from any voice: learns your pitch and moves it into a female range, with a lighter vocal tract and a touch of breath. | pitch (register) + whisper + eq + deesser | Height, Lightness, Breath |
| Natural Masculine | A believable male speaking voice from any voice: learns your pitch and moves it into a male range, with a longer vocal tract. | pitch (register) + eq | Depth, Body |
| Old Timer | Shaky, breathy, and properly hoarse. | pitch + vibrato + whisper + eq | Tremble, Hoarse, Breath |
| Soprano Lift | A high, airy voice with raised formants. | pitch (register) + whisper + eq + deesser | Height, Lightness |

### Character

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Library Whisper | Every word whispered, no matter how you speak. | whisper + eq | Breath |
| Masked Villain | A deep, menacing voice behind a mask. | pitch + distortion + comb + eq + compressor | Menace, Grit, Mask |
| Mountain Giant | An enormous, booming voice with a second chest underneath. | harmonizer + eq + compressor + reverb | Size, Chest, Space |
| Shadow Agent | An anonymous informant: disguised pitch and formants. | pitch + compressor + eq | Disguise |
| Squeaky Toy | A tiny, sped-up squeak; formants rise with pitch. | pitch | Squeak |
| Stage Narrator | A warm trailer-announcer voice with polish. | pitch + eq + compressor + deesser + reverb | Warmth, Hall |

### Creature

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Deep Leviathan | A titanic sea beast calling from the depths. | harmonizer + filter + phaser + reverb + ambience | Depth, Murk, Background |
| Ember Dragon | A huge, growling dragon with smoke in its throat. | harmonizer + distortion + eq + reverb + ambience | Size, Growl, Fire, Background |
| Frost Wraith | A cold, hollow spirit with icy shimmer. | pitch + whisper + freqshift + reverb | Chill, Hollow |
| Ghostly Wisp | A breathy apparition echoing through empty halls. | whisper + harmonizer + echo + reverb | Presence, Haunt |
| Goblin Tinker | A wiry, nasal little goblin with a scratchy throat. | pitch + distortion + eq | Nasal, Small, Rasp |
| Hellfire Fiend | Three voices speaking as one, rasping over a crackling fire. | harmonizer + distortion + eq + reverb + ambience | Depth, Under-voice, Growl, Background |
| Hive Swarm | Many tiny voices buzzing as one. | harmonizer + tremolo + ringmod | Buzz, Swarm |
| Pond Critter | A croaky, resonant swamp frog. | pitch + tremolo + filter + eq | Croak |
| Swamp Ogre | A grumbling, gravel-throated ogre from a damp cave. | pitch + distortion + eq + reverb + ambience | Size, Growl, Background |

### Machine

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Android Drift | A smooth synthetic voice with a subtle inharmonic shift. | freqshift + chorus + eq | Shift |
| Assembly Line | Pitch snapped to semitones, 8-bit grit, and a factory sweep. | pitch + distortion + flanger | Crunch, Sweep |
| Choir Bot | A synth choir singing whatever you say on one chord. | vocoder + reverb | Chord root, Space |
| Glitch Unit | A malfunctioning android that skips and crunches. | stutter + distortion + freqshift | Glitch, Crunch |
| Mainframe | A vocoded computer that keeps your intonation. | vocoder | Register, Consonants |
| Old Computer | A 1980s talking computer with a square-wave voice box. | vocoder + distortion + ambience | Pitch, Background |
| Ring Sentinel | A harsh, ring-modulated war machine. | ringmod + distortion + echo | Ring tone, Grit |
| Tin Servant | A monotone tin robot with a hollow metal chest. | pitch + comb + eq | Note, Metal |

### Device

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Cassette Memo | A worn cassette recording: tape wow, saturation, and hiss. | vibrato + eq + distortion + ambience | Tape wow, Hiss |
| Cockpit Radio | A pilot over the intercom with engine drone. | eq + compressor + distortion + ambience | Engine |
| Drive-Thru Speaker | A crunchy, overdriven order-box speaker. | eq + distortion + compressor + eq | Crunch |
| Gramophone | A wobbly shellac record from a horn speaker. | eq + vibrato + distortion + ambience + eq | Wobble, Surface noise |
| Megaphone | A loud, honky bullhorn. | eq + distortion + reverb | Honk, Drive |
| Old Telephone | A narrowband landline call at 8 kHz. | eq + distortion + distortion + eq | Line noise |
| Walkie-Talkie | A clipped two-way radio with static. | eq + distortion + compressor + ambience + eq | Clipping, Static |

### Space

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Nebula Entity | A vast cosmic being speaking in octaves. | harmonizer + freqshift + reverb + ambience | Cosmos, Background |
| Orbital Comms | A transmission bounced off a satellite. | eq + freqshift + echo + ambience | Delay, Beeps |
| Starship Captain | Commanding bridge voice inside a helmet. | compressor + comb + eq + ambience | Helmet, Background |
| Void Whisper | A deep whisper from the emptiness between stars. | pitch + whisper + reverb + echo | Void |

### Place

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Campfire Story | Warm and close by a crackling fire. | eq + compressor + reverb + ambience | Fire |
| Canyon Shout | Long echoes across a windy canyon. | echo + reverb + ambience | Echo, Wind |
| Cathedral | Speak from the altar of a stone cathedral. | eq + reverb | Space, Decay |
| City Corner | On the street with traffic passing by. | compressor + reverb + ambience | Traffic |
| Deep Underwater | Muffled and wobbling under the sea. | filter + vibrato + chorus + ambience | Depth, Bubbles |
| Rainy Window | A quiet room with rain on the glass. | eq + reverb + ambience | Rain |
| Stadium PA | Your voice over stadium speakers and a crowd. | eq + echo + reverb + ambience | Space, Crowd |
| Tiled Bathroom | Bright, close reflections off tiles. | reverb | Space |

### Musical

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Barbershop Trio | You plus a third and a fifth above. | harmonizer | Blend |
| Choir Loft | A small choir around you in a stone hall. | harmonizer + chorus + reverb | Choir, Space |
| Hard Tune | Snaps your pitch to the C major scale, pop style. | pitch + chorus + reverb | Retune speed |
| Octave Doubler | A second voice an octave below yours. | harmonizer | Blend |

### Utility

| Voice | Description | Blocks | Sliders |
|---|---|---|---|
| Clean Voice | Your own voice, polished: rumble removed, mud reduced, clarity added. | eq + compressor + deesser | Clarity |
| Radio Host | Broadcast polish: close-mic warmth and steady loudness. | eq + compressor + deesser | Warmth |

## How the voices were tuned

Every voice is rendered over the same synthetic test phrase (two copies of a
speech-like phrase at a 120 Hz base pitch: vowels /a/ /i/ /o/ /u/ with moving
pitch, two fricatives, and pauses, followed by 0.6 s of silence) and
measured by `vox_voice_report`. The same measurements run as tests in
`plugins/tests/voice_tests.cpp`:

* **Loudness**: integrated loudness (ITU-R BS.1770) of the output minus the
  input. Each voice's `outputGainDb` was set from this measurement; the test
  requires every voice to stay within 2 LU of the input, so switching voices
  never jumps in level.
* **Pitch**: median f0 of the output against the input. Voices that declare
  `expect.pitchShiftSemitones` must land within 0.35 semitones; robots that
  declare `expect.fixedPitchHz` within 15 cents; whispers that declare
  `expect.unpitched` must have fewer than 20 % voiced frames.
* **Latency**: the sum of the blocks' latencies, at most 60 ms (most pitch
  voices: 30.2 ms; voices without pitch blocks: 0 to 12 ms).
* **Distinctness**: a feature vector per voice (pitch shift, voiced
  fraction, periodicity, brightness, high and low band energy, tail level,
  and the spectral centroid of the background) and a weighted distance
  between every pair; the test requires the closest pair to be more than
  0.25 apart (0.25 is about a 0.75 semitone pitch difference, or a 9 %
  brightness difference, on its own).
* **Spectrograms**: `tools/analysis/voice_spectrograms.py` draws every
  render. The sheet below found four device voices (telephone, walkie-talkie,
  drive-thru, gramophone) leaking energy above their band after clipping and
  rate reduction; they now end in a 24 dB/octave band filter and measure 38
  to 50 dB down above 4.5 kHz (the input is 24 dB down).

The synthetic phrase cannot show everything, so voices are also rendered
over recordings of natural speech with
`vox_render_voice IN.wav OUT_DIR VOICE...` and checked for hum, clicks, and
tone against real voices
([D48](decisions.md#d48-voices-are-checked-on-natural-speech)).

Readings to keep in mind: harmonies (Barbershop Trio, Octave Doubler) report
the common period of the chord as their pitch, so their "pitch shift" is
about -12 semitones; heavy reverb and ring modulation lower the voiced
fraction because the pitch tracker sees overlapping or inharmonic partials.

## Measurements

Produced by `build/release/tools/vox_voice_report` (see
[architecture.md](architecture.md#reproducing-the-numbers)). "Tail" is the
level in the final pause relative to the speech; voices with a background or
reverb have a tail. CPU is the fraction of one performance
core of an i7-14700KF; on its efficiency cores the slowest voice takes 0.19.


| Voice | Category | Pitch shift (st) | Output f0 (Hz) | Voiced | Aperiodicity | Brightness (x input) | Loudness change (LU) | Tail (dB) | Tail centroid (Hz) | Latency (ms) | CPU (x real time) | Suggested gain (dB) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Android Drift | Machine | +1.07 | 125.8 | 49 % | 0.612 | 1.10 | +0.1 | -240 | 0 | 0.0 | 0.0033 | +5.2 |
| Assembly Line | Machine | -0.24 | 116.6 | 62 % | 0.346 | 0.97 | +0.1 | -240 | 0 | 30.2 | 0.0091 | +2.4 |
| Barbershop Trio | Musical | -11.99 | 59.2 | 54 % | 0.560 | 1.11 | +0.0 | -240 | 0 | 30.2 | 0.0109 | -2.5 |
| Bright Alto | Natural | +6.63 | 173.4 | 62 % | 0.228 | 1.31 | -0.1 | -240 | 0 | 30.2 | 0.0135 | +1.9 |
| Campfire Story | Place | -0.03 | 118.0 | 67 % | 0.481 | 0.93 | +0.1 | -17 | 189 | 0.0 | 0.0054 | +5.4 |
| Canyon Shout | Place | -0.29 | 116.3 | 63 % | 0.572 | 1.00 | +0.1 | -15 | 352 | 0.0 | 0.0044 | -0.3 |
| Cassette Memo | Device | +0.04 | 118.5 | 69 % | 0.369 | 0.71 | +0.1 | -52 | 2794 | 12.1 | 0.0110 | -1.3 |
| Cathedral | Place | +0.69 | 123.1 | 28 % | 0.553 | 0.97 | +0.0 | -9 | 329 | 0.0 | 0.0034 | -2.3 |
| Choir Bot | Machine | -8.25 | 73.4 | 6 % | 0.370 | 0.81 | +0.1 | -16 | 298 | 0.0 | 0.0266 | +2.5 |
| Choir Loft | Musical | +0.85 | 124.2 | 25 % | 0.475 | 1.07 | +0.0 | -12 | 319 | 30.2 | 0.0160 | -0.8 |
| City Corner | Place | +0.00 | 118.3 | 67 % | 0.559 | 1.11 | -0.0 | -16 | 81 | 0.0 | 0.0050 | +4.1 |
| Clean Voice | Utility | -0.00 | 118.2 | 67 % | 0.556 | 1.28 | -0.0 | -240 | 0 | 0.0 | 0.0044 | +3.8 |
| Cockpit Radio | Device | -0.25 | 116.5 | 71 % | 0.477 | 1.09 | -0.0 | -13 | 107 | 0.0 | 0.0097 | +8.4 |
| Deep Baritone | Natural | -4.07 | 93.5 | 59 % | 0.588 | 1.02 | -0.0 | -240 | 0 | 30.2 | 0.0099 | +4.8 |
| Deep Leviathan | Creature | -10.03 | 66.3 | 6 % | 0.670 | 0.57 | +0.0 | -21 | 152 | 30.2 | 0.0244 | -0.0 |
| Deep Underwater | Place | +0.12 | 119.1 | 67 % | 0.596 | 0.90 | +0.1 | -16 | 134 | 12.1 | 0.0125 | +0.6 |
| Drive-Thru Speaker | Device | -0.21 | 116.8 | 55 % | 0.509 | 1.81 | +0.0 | -240 | 0 | 0.0 | 0.0046 | +7.1 |
| Ember Dragon | Creature | -8.67 | 71.6 | 3 % | 0.598 | 0.74 | -0.1 | -27 | 185 | 30.2 | 0.0204 | -1.6 |
| Frost Wraith | Creature | +0.00 | 0.0 | 0 % | 0.819 | 0.83 | +0.0 | -9 | 280 | 30.2 | 0.0194 | +5.2 |
| Ghostly Wisp | Creature | +0.00 | 0.0 | 0 % | 0.866 | 0.93 | -0.0 | -7 | 331 | 30.2 | 0.0159 | -1.7 |
| Glitch Unit | Machine | -17.84 | 42.2 | 15 % | 0.585 | 1.00 | +0.0 | -240 | 0 | 0.0 | 0.0024 | +5.1 |
| Goblin Tinker | Creature | +4.06 | 149.5 | 38 % | 0.754 | 1.10 | -0.1 | -240 | 0 | 30.2 | 0.0136 | -0.6 |
| Gramophone | Device | -0.03 | 118.0 | 69 % | 0.338 | 1.47 | -0.0 | -49 | 2126 | 12.1 | 0.0106 | +6.1 |
| Hard Tune | Musical | +0.64 | 122.7 | 63 % | 0.295 | 1.00 | +0.1 | -30 | 231 | 30.2 | 0.0120 | +1.4 |
| Hellfire Fiend | Creature | -17.15 | 43.9 | 7 % | 0.776 | 0.80 | +0.0 | -28 | 188 | 30.2 | 0.0203 | +0.6 |
| Hive Swarm | Creature | -0.16 | 117.2 | 14 % | 0.514 | 1.09 | +0.0 | -240 | 0 | 30.2 | 0.0126 | +4.9 |
| Library Whisper | Character | +0.00 | 0.0 | 0 % | 0.898 | 1.27 | +0.1 | -240 | 0 | 0.0 | 0.0068 | +1.0 |
| Little Sprout | Natural | +15.35 | 287.0 | 64 % | 0.147 | 1.30 | -0.1 | -240 | 0 | 30.2 | 0.0135 | +1.0 |
| Low Tenor | Natural | -2.56 | 102.0 | 60 % | 0.622 | 0.90 | +0.0 | -240 | 0 | 30.2 | 0.0093 | +0.2 |
| Mainframe | Machine | -0.10 | 117.5 | 84 % | 0.292 | 0.60 | +0.1 | -170 | 0 | 0.0 | 0.0294 | -0.5 |
| Masked Villain | Character | -6.07 | 83.3 | 58 % | 0.523 | 0.94 | -0.1 | -240 | 0 | 30.2 | 0.0152 | +5.5 |
| Megaphone | Device | -0.22 | 116.7 | 52 % | 0.410 | 2.39 | +0.0 | -60 | 0 | 0.0 | 0.0105 | +1.1 |
| Mountain Giant | Character | -9.08 | 70.0 | 12 % | 0.647 | 0.91 | -0.1 | -32 | 171 | 30.2 | 0.0162 | +5.5 |
| Natural Feminine | Natural | +8.84 | 197.0 | 62 % | 0.207 | 1.26 | -0.1 | -240 | 0 | 30.2 | 0.0199 | +2.4 |
| Natural Masculine | Natural | -1.45 | 108.7 | 59 % | 0.231 | 0.88 | +0.1 | -240 | 0 | 30.2 | 0.0093 | +0.4 |
| Nebula Entity | Space | +1.12 | 126.1 | 13 % | 0.574 | 0.92 | +0.0 | -7 | 316 | 30.2 | 0.0170 | -2.4 |
| Octave Doubler | Musical | -11.99 | 59.2 | 63 % | 0.606 | 1.01 | +0.0 | -240 | 0 | 30.2 | 0.0108 | -2.6 |
| Old Computer | Machine | +10.75 | 220.0 | 93 % | 0.004 | 0.69 | +0.0 | -47 | 994 | 0.0 | 0.0192 | -5.8 |
| Old Telephone | Device | +0.03 | 118.4 | 69 % | 0.385 | 1.26 | +0.1 | -240 | 0 | 0.0 | 0.0098 | +4.2 |
| Old Timer | Natural | -1.37 | 109.2 | 40 % | 0.559 | 1.02 | +0.1 | -240 | 0 | 42.2 | 0.0159 | +0.6 |
| Orbital Comms | Space | +0.09 | 118.8 | 83 % | 0.491 | 1.47 | -0.0 | -37 | 922 | 0.0 | 0.0039 | +5.6 |
| Pond Critter | Creature | -13.25 | 55.0 | 43 % | 0.375 | 1.32 | +0.1 | -240 | 0 | 30.2 | 0.0113 | +3.8 |
| Radio Host | Utility | -0.05 | 117.9 | 66 % | 0.475 | 1.13 | -0.0 | -240 | 0 | 0.0 | 0.0034 | +7.4 |
| Rainy Window | Place | -0.01 | 118.2 | 72 % | 0.550 | 0.93 | +0.0 | -24 | 788 | 0.0 | 0.0053 | -0.0 |
| Ring Sentinel | Machine | -12.57 | 57.2 | 13 % | 0.822 | 0.71 | -0.1 | -121 | 0 | 0.0 | 0.0044 | +3.2 |
| Shadow Agent | Character | -4.06 | 93.5 | 59 % | 0.575 | 1.56 | +0.0 | -240 | 0 | 30.2 | 0.0096 | +3.1 |
| Soprano Lift | Natural | +12.24 | 239.8 | 62 % | 0.170 | 1.20 | -0.0 | -240 | 0 | 30.2 | 0.0195 | +1.9 |
| Squeaky Toy | Character | +11.96 | 235.9 | 64 % | 0.558 | 1.96 | -0.0 | -240 | 0 | 30.2 | 0.0088 | -1.0 |
| Stadium PA | Place | -0.16 | 117.2 | 50 % | 0.538 | 1.31 | +0.1 | -15 | 364 | 0.0 | 0.0060 | +0.9 |
| Stage Narrator | Character | -2.72 | 101.0 | 67 % | 0.588 | 1.07 | -0.0 | -40 | 206 | 30.2 | 0.0148 | +5.6 |
| Starship Captain | Space | +0.00 | 118.3 | 67 % | 0.547 | 1.32 | +0.1 | -23 | 273 | 0.0 | 0.0030 | +4.5 |
| Swamp Ogre | Creature | -17.71 | 42.5 | 22 % | 0.451 | 0.78 | +0.1 | -39 | 583 | 30.2 | 0.0187 | -2.4 |
| Tiled Bathroom | Place | -0.18 | 117.0 | 75 % | 0.484 | 0.94 | +0.0 | -35 | 260 | 0.0 | 0.0032 | -1.8 |
| Tin Servant | Machine | -1.25 | 110.0 | 66 % | 0.011 | 0.97 | +0.1 | -240 | 0 | 30.2 | 0.0086 | +1.9 |
| Void Whisper | Space | +0.00 | 0.0 | 0 % | 0.879 | 0.81 | -0.0 | -6 | 291 | 30.2 | 0.0179 | -0.6 |
| Walkie-Talkie | Device | +0.60 | 122.4 | 68 % | 0.296 | 1.65 | +0.0 | -44 | 1842 | 0.0 | 0.0093 | +4.4 |

Closest pairs (feature distance):

| Distance | Voices |
|---|---|
| 0.366 | frost-wraith / void-whisper |
| 0.446 | barbershop-trio / octave-doubler |
| 0.482 | cathedral / nebula-entity |
| 0.532 | ghostly-wisp / void-whisper |
| 0.546 | cathedral / choir-loft |

## Spectrograms

Input first, then every voice in alphabetical order (0 to 8 kHz, 80 dB range).
The image predates Natural Feminine, Natural Masculine, and the voices rebuilt
in D48; the commands below redraw it.

![Spectrograms of every voice](images/voice-spectrograms.png)

Regenerate with:

```sh
build/release/tools/vox_voice_report --wav-dir build/voices > /dev/null
python3 tools/analysis/voice_spectrograms.py build/voices docs/images/voice-spectrograms.png
```
