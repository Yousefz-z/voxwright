# Decisions

Scope and design decisions, recorded so they are not quietly undone.
Change an entry only with a new dated entry that supersedes it.

## D1. Clean-room scope

*2026-10-07.* Features are reproduced from public behavior only: help
center articles, marketing pages, third-party integration docs, and
reviews. No binaries, installers, drivers, presets, sound packs, icons,
or branding of the reference product are downloaded or inspected. The
reference product is not named anywhere in this repository. Voice names,
effect chains, sounds, icons, and UI are original.

## D2. Product name

*2026-10-07.* The product is called **Voxwright**. A web search found no
product with this name; the closest match is an unrelated dictation
browser extension with a different spelling.

## D3. Platforms

*2026-10-07.* Shipping targets are Windows 11 (x64) and macOS 12 or later
(universal binary). Linux builds and runs in CI and in the development
container for testing, but is not a shipping target: global hotkeys and
autostart are implemented for it only where trivial, and it has no
installer.

## D4. Dependency pinning

*2026-10-07.* All C and C++ libraries come from vcpkg manifest mode
(`vcpkg.json`, `vcpkg-configuration.json`) with **overlay ports in
`ports/` that fetch sources by full git commit hash**. Reasons:

* Stock vcpkg ports download GitHub archive tarballs. Those downloads are
  blocked in the development container while git fetches are allowed,
  so stock ports cannot be verified there. Overlay ports using
  `vcpkg_from_git` behave identically in the container and in CI.
* A commit hash pins content more strictly than a version tag.
* Conan was rejected: Conan Center is unreachable from the development
  container, so its lockfile could not be exercised before committing.

Qt is the exception. Building Qt through vcpkg takes over an hour per CI
job. CI installs the official Qt 6.8.3 binaries with `aqtinstall` (exact
version pinned in the workflow); the development container builds the
same 6.8.3 tag from source. Updating any dependency means changing the
commit in its overlay port and the version table in
[architecture.md](architecture.md#dependencies).

## D5. RNNoise version

*2026-10-07.* RNNoise is pinned to v0.1.1. Version 0.2 has a better model
but its build downloads the weights from a separate host instead of
carrying them in the tagged sources, which adds an unpinned artifact to
the supply chain and is unreachable from the development container.
Upgrade path: add the v0.2 weight archive to the overlay port with a
SHA-512 check once that host is reachable from the build environment.

## D6. Audio format

*2026-10-07.* The engine processes at 48 kHz, 32-bit float. The voice path
is mono: microphones are mono sources and chat applications downmix to
mono. Effects that would benefit from stereo (reverb, chorus) produce a
mono result. Output devices receive the mono signal on every channel.

## D7. UI toolkit

*2026-10-07.* Qt 6 Quick, not JUCE. Qt is LGPL-3 when dynamically linked;
JUCE 8 is AGPL-3 or commercial. Qt offers the native features needed
(tray, text-to-speech, dialogs, high-DPI). Details in
[architecture.md](architecture.md#user-interface).

## D8. Audio I/O library

*2026-10-07.* miniaudio, not PortAudio. Single-file integration, WASAPI
exclusive and shared, CoreAudio, device notifications, and built-in file
decoders. Rate conversion is not delegated to it; the engine uses
libsamplerate.

## D9. Virtual microphone

*2026-10-07.* The shipped baseline relies on third-party loopback drivers
that the user installs from their official sites: VB-CABLE on Windows,
BlackHole 2ch on macOS. The installer does not bundle them (VB-CABLE's
license does not allow redistribution without an agreement; BlackHole is
GPL-3 and better installed through its own package). The first-run flow
detects them, links to the download pages, and verifies them with a
loopback test. A first-party driver is designed (`drivers/`) but needs
platform toolchains, code signing, and hardware testing that this
environment does not have.

## D10. No network access, no accounts

*2026-10-07.* The app makes no network requests: no accounts, telemetry,
update checks, or online catalogs. Sharing works through exported files.

## D11. Bundled sounds

*2026-10-07.* The bundled soundboard pack is synthesized from scratch. No
third-party or meme clips are included, so there is nothing to license
and nothing binary to store in git. Superseded in part by
[D24](#d24-built-in-sounds-are-rendered-at-startup): the sounds are
rendered when the app starts, not at build time.

## D12. Text-to-speech

*2026-10-07.* Text-to-speech uses the platform voices through Qt
TextToSpeech. Routing speech into the virtual microphone needs PCM data,
which `QTextToSpeech::synthesize()` provides from Qt 6.6. The feature is
compiled only when Qt is 6.6 or newer; the pinned 6.8.3 satisfies that.

## D13. Neural voice conversion is optional

*2026-10-07.* The ML voice conversion track is built only with the CMake
option `VOX_ENABLE_ML=ON` (vcpkg feature `ml`). The DSP voices never
depend on it, and the default build and installers do not include it.
See [D34](#d34-onnx-runtime-comes-from-microsofts-release-archives) and
[ml.md](ml.md).

## D14. Project license

*2026-10-07.* No license file is added; choosing one is the owner's
decision. Third-party licenses are listed in
[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) and shipped with the
installers. Superseded by [D47](#d47-the-project-is-mit-licensed): the owner
chose MIT.

## D15. Naming and style

*2026-10-07.* Types `PascalCase`, functions and variables `camelCase`,
private members with a trailing underscore, constants `kPascalCase`,
namespaces lowercase, files `snake_case`. Enforced by clang-format and
clang-tidy (`readability-identifier-naming`).

## D16. Voices are tuned by measurement on synthetic speech

*2026-10-08.* The development environment has no speakers or microphone,
so voices are tuned and verified by measurement (pitch, loudness, latency,
spectral features, spectrograms) on a synthetic speech phrase with known
pitch and formants, not by listening. No third-party speech recordings are
committed. Listening checks on real voices are part of
[manual-test-checklist.md](manual-test-checklist.md).

## D17. Cut filters are 24 dB per octave

*2026-10-08.* The equalizer's low and high cuts are fourth-order
Butterworth. Twelve dB per octave left audible energy outside the band of
the device voices after clipping and rate reduction (found on the
spectrogram sheet).

## D18. The microphone's clock drives processing

*2026-10-08.* While a microphone is open, its capture callback runs the
whole graph and every output reads from a drift-compensated ring buffer
("push mode"). The alternative, driving from the virtual microphone's
callback and buffering the input, adds the same buffering on the input
side and gives the microphone no say in timing; push mode keeps the
voice path to one ring buffer per output. Without a microphone the
virtual-mic output's callback drives instead ("pull mode"), so the
soundboard and speech never depend on a microphone being present.

## D19. Drift control measures a continuous fill, in two speeds

*2026-10-08.* Each output's ring buffer is held at a 2 ms target by a PI
controller on the fill the buffer would have if the device read
continuously, measured once per producer callback. Holding the raw fill
instead made the controller chase the beat between the two callback
rates (+-1800 ppm ratio swings, 5 dB tone-to-noise in simulation). One
fixed loop speed could not both acquire a 300 ppm clock difference within
the 2 ms margin and keep scheduling jitter out of the ratio, so the loop
acquires fast for 20 s after a start or refill and then tracks slowly.
Measured: no dropouts at +-300 ppm with 1.5 ms jitter and 97 dB
tone-to-noise ([architecture.md](architecture.md#engine-measurements)).

## D20. Noise suppression costs no latency while off

*2026-10-08.* RNNoise adds 20 ms (two 10 ms frames: one to collect, one
inside its overlap-add). It runs all the time so its
state is current, but while off the graph uses the undelayed input and
crossfades to the suppressed signal only when it is switched on. The
latency readout includes the 20 ms only while it is on. Until milestone
3 the wrapper reported 10 ms and delayed its dry signal by only one
frame, so partial strengths blended two copies 10 ms apart; the engine
latency measurement exposed it, and a test now pins both paths to the
same 20 ms.

## D21. Voice switches crossfade linearly

*2026-10-08.* Old and new voices are both derived from the same
microphone and are strongly correlated, so the 20 ms switch uses a
constant-gain (linear) crossfade. An equal-power crossfade measured a
+3 dB swell halfway through (0.57 peak for a 0.4 input).

## D22. Settings are a JSON file

*2026-10-08.* Settings are saved as `settings.json` in the per-user
configuration folder instead of through `QSettings`. On Windows `QSettings`
writes to the registry, which users cannot back up, share, or repair by
hand; a JSON file is the same on both platforms, can be exported, and is
easy to test. Writes are atomic (`QSaveFile`). A file that does not parse
is renamed to `settings.json.damaged` and the user is told, rather than
the app crashing or silently starting over; a file from a newer version
loads the settings this version knows.

## D23. Device lists are polled every 2 seconds

*2026-10-08.* miniaudio reports events for open streams only (stopped,
rerouted), not devices being added or removed. The miniaudio backend
therefore compares the device lists every 2 s on a watcher thread and
reports a change; the engine and the app react to it (reopening a lost
device, picking a newly installed virtual cable). Native notifications
(`IMMNotificationClient` on Windows, a CoreAudio property listener on
macOS) would react faster but add two platform-specific code paths that
cannot be exercised here; 2 s is fast enough for plugging in a headset.

## D24. Built-in sounds are rendered at startup

*2026-10-08.* The 18 built-in sounds are code (`plugins/src/sound_pack.cpp`)
that the app renders on a worker thread while the soundboard loads,
instead of WAV files produced by a build-time tool. The installer
carries no audio files, a sound renders at the engine rate without
resampling, and a change to a sound is reviewed as a code diff. Every
sound is normalized to -18 LUFS (BS.1770) and limited to -1 dBFS; a test
checks loudness, peak, DC, quiet first and last samples, and that no two
sounds are near-duplicates. The soundboard file stores a built-in sound
as `builtin:<id>`, so a later version can improve a sound for everyone.

## D25. Global hotkeys never swallow keys

*2026-10-08.* A global hotkey also reaches the app that has focus: on
Windows the low-level keyboard hook always passes the key on, and on
macOS `RegisterEventHotKey` is used without an event tap. Swallowing keys
would need Accessibility permission on macOS and would break games that
use the same key. Push-to-talk and the censor key are handled on the
hook's thread (Windows) or the main run loop (macOS) by writing an atomic
the audio thread reads, so a busy UI cannot delay them. Linux builds have
no global hotkeys; the Hotkeys page says so instead of offering fields
that do nothing.

## D26. The bottom bar keeps its labels while they fit

*2026-10-08.* The on/off chips in the bottom bar show their names when
the whole bar fits and switch to icons with tooltips when it does not.
The width check measures the translated names, so a longer language
switches earlier instead of overflowing. The default window is 1280 px
wide so the labels show at the default size; the minimum is 960 px. A UI
test resizes the window from 1280 to 960 px with a sound playing and
checks that the input meter stays inside the window.

## D27. The user's voices are files; built-in voices are read-only

*2026-10-08.* Each voice the user saves is one JSON file in `voices/` in
the user data folder, in exactly the format of the built-in voices, and an
exported `.voxvoice` file is the same JSON. One file per voice means a
damaged file costs one voice, not all of them, and a voice can be shared by
copying a file. Built-in voices ship inside the program and are never
changed in place: "Customize a copy" saves a new voice, so an update can
improve a built-in voice without overwriting anyone's edits. Custom voice
ids are `custom-` plus random hex, which keeps them valid as file names.

## D28. Effects are reordered with buttons

*2026-10-08.* The designer moves an effect with "Move up" and "Move down"
buttons rather than by dragging. Buttons work with the keyboard and screen
readers, which drag and drop in Qt Quick does not, and they are exercised
by the UI test. Chains hold at most 12 effects, so a few clicks reach any
position. Dragging can be added later on top of the same `moveBlock()`.

## D29. A voice holds up to 12 effects and 4 quick sliders

*2026-10-08.* Each effect costs processing time on the audio thread, and
an unbounded chain (or an imported file with hundreds of blocks) could
not keep up in real time. The engine benchmark measures a voice of 12 of
the most expensive effects at 15 % of the block time on average and 34 %
at the 99th percentile on the development machine (architecture.md,
engine measurements). A machine three times slower would run out of time
on the slowest blocks with such a voice, so the designer and the Audio
page show the live processing load, and checklist item D4 measures the
slowest supported machine. Built-in voices use at most 5 effects and 3
quick sliders. The limits are checked when editing and when loading any file.

## D30. The tray uses Qt Widgets

*2026-10-08.* Qt Quick has no tray icon of its own. `QSystemTrayIcon` with a
`QMenu` gives the native tray on Windows and the menu bar extra on macOS,
so the app runs a `QApplication` instead of a `QGuiApplication` and links
Qt Widgets (LGPL-3, like the rest of Qt). Qt Labs Platform's tray would
avoid the dependency but is a technology preview. Where the desktop has no
tray, closing the window quits, and the settings that need a tray are
disabled with the reason.

## D31. Start at login on macOS uses a LaunchAgent

*2026-10-08.* "Start at sign-in" writes a LaunchAgent property list to
`~/Library/LaunchAgents` instead of calling `SMAppService.mainApp`.
`SMAppService` needs macOS 13 and an Objective-C++ code path that cannot be
compiled or tested here; a LaunchAgent works on every supported version
(macOS 12 and later), is plain XML that the tests read back, and macOS 13+
lists it under Login Items like any other. The same tested code writes the
Windows Run key and the Linux XDG autostart file.

## D32. Installers are built by CI and are not signed yet

*2026-10-08.* CI builds the Windows installer with Inno Setup and the macOS
disk image with `hdiutil`, from `cmake --install` trees in which Qt's
deployment tools have placed the Qt runtime. Signing needs certificates
(an Authenticode certificate for Windows, a Developer ID for macOS, plus
notarization) that belong to the project owner, so the installers are
unsigned and the README says how to open them. The installer installs per
user by default (no administrator rights) and removes the sign-in entry on
uninstall.

## D33. The virtual microphone check listens where chat apps listen

*2026-10-08.* The check plays a chirp (0.3 s, 400 Hz to 4 kHz, -12 dBFS)
through the engine's speech channel, which goes to the virtual microphone
exactly like a voice, and records the cable's recording side ("CABLE
Output" for VB-CABLE, the same device name for BlackHole) as a chat app
would. A normalized cross-correlation above 0.5 means the chirp arrived;
the test suite measures above 0.8 with the chirp 20 dB over noise and
below 0.3 for noise or speech alone. Silence and "something else arrived"
get their own messages, because they have different causes (the cable is
not installed or not selected, or another app plays into it).

## D34. ONNX Runtime comes from Microsoft's release archives

*2026-10-08.* The `ml` feature installs ONNX Runtime 1.23.2 through the
overlay port `onnxruntime-bin`, which downloads Microsoft's prebuilt CPU
release for the platform and checks its SHA-512, instead of vcpkg's
source port. Building ONNX Runtime from source pulls in abseil, protobuf,
and Eigen and takes over an hour per configuration, for the same library.
The release archives are what Microsoft documents for applications; the
pinned hashes keep the build reproducible.

## D35. Neural models are audio in, audio out

*2026-10-08.* Voxwright defines one model format: an ONNX graph from
`audio` (mono, at its stated rate) to `audio_out`, with an optional
`pitch_shift` input ([ml.md](ml.md#model-format)). Everything model
specific (content features, pitch estimation, the synthesizer) stays
inside the graph, so the app needs no per-architecture code and any
converter can be packaged for it. The streaming block cuts the voice into
overlapping windows on a worker thread and has a fixed latency, so the
audio thread never waits for inference and falls back to the plain voice
when a run is late.


## D36. Timing budgets in tests scale in sanitizer builds

*2026-10-08.* Correctness checks are identical in every build, but a
check against wall-clock time measures the instrumentation as much as the
code under a sanitizer. The voice chains render at most 0.065 of real time
in the optimized build, while ThreadSanitizer measured up to 0.33 on a
loaded machine, past the 0.25 budget. Sanitizer builds therefore define
`VOX_TESTING_INSTRUMENTED`, and timing checks multiply their budget by
`vox::testing::kTimingScale` (8 there, 1 elsewhere). The real-time budget
itself is enforced, unscaled, by the optimized test runs (release and
Windows); unoptimized builds scale too since D42.

## D37. macOS CI runs on demand

*2026-10-08.* The repository is private, where GitHub bills each macOS
runner minute as ten, and the two macOS test jobs took about 40 minutes
per run. No Mac is available to test on for now, so pull requests and
pushes to `main` get Linux and Windows CI, and the macOS jobs (tests,
disk image, and the driver compile check) run only when the workflow is
started by hand from the Actions tab.

## D38. Two MSVC warnings are off, each where it is noise

*2026-10-08.* The Windows build uses `/W4 /WX`, the counterpart of the
Linux warnings with `-Werror`. Two MSVC warnings fire on correct code and
have no counterpart in the GCC and Clang flags, so they are turned off:
C4324 (padding added by `alignas`) everywhere, because the lock-free
queues align their indices to cache lines on purpose, and C4702
(unreachable code) only for the C++ that qmlcachegen writes from the QML
files, where it fires inside inlined Qt headers. The project's own sources
keep C4702. On Windows the UI tests run the offscreen platform with the
system fonts (`QT_QPA_FONTDIR`), because the official Qt binaries ship
none. The test that speaks text into the virtual microphone needs the
flite engine and so still runs on Linux only; text to speech on Windows
is covered by row T9 of the [manual checklist](manual-test-checklist.md).

## D39. The Visual C++ runtime is installed next to the program

*2026-10-08.* Voxwright and Qt link the Visual C++ runtime as DLLs. The
Windows installer runs without administrator rights (D32), so it cannot
run Microsoft's runtime setup program, which windeployqt would otherwise
add. `cmake --install` therefore copies the runtime DLLs into the
program's `bin` folder (CMake's InstallRequiredSystemLibraries), where
Windows loads them before any system wide copy. The cost is a few
megabytes per install and no automatic runtime updates through Windows
Update; a new runtime arrives with the next Voxwright release.

## D40. One Voxwright per user

*2026-10-08.* Starting Voxwright while it ran, for example hidden in the
tray, started a second copy: two engines played into the virtual cable,
two tray icons appeared, and every global hotkey fired twice. The first
instance now holds a lock file in the user's temporary folder and listens
on a local socket (Qt Network); a later start connects to it, which shows
the running window, and ends. A start at sign-in (`--minimized`) while
Voxwright already runs ends without showing it. A lock left by a process
that is gone is taken over, so a crash does not block the next start.

## D41. Releases publish the Windows installer from a version tag

*2026-10-08.* Run artifacts need a GitHub sign-in and expire, so they are no
way for people to download Voxwright. Pushing a tag such as `v0.1.0` now
publishes the Windows installer as a GitHub release, but only after every
check on that tag has passed and only when the tag matches the version in
`CMakeLists.txt`; the README links to the latest release. The macOS disk
image is not published: it has never been opened on a Mac (D37), and a
download should be something that has run at least once.

## D42. Timing budgets also scale in unoptimized builds

*2026-10-08.* The clang and ML CI jobs build without optimization (the
Debug configuration), but D36 held them to the unscaled real-time budget.
There the slowest voice, Frost Wraith, measured 0.2515 of real time on a
GitHub runner, past the 0.25 budget, while optimized builds stay at or
below 0.065; the check passed or failed with the runner's speed. Builds
without `NDEBUG` now multiply timing budgets by 4, so a debug build must
still keep up with real time. The real budget stays enforced, unscaled, by
the optimized release and Windows runs.

## D43. Speech through the voice pauses the microphone

*2026-10-09.* Speech with "Through my voice effect" on was added to the
microphone before the voice chain, so the processed speech was mixed with
the room and reached the headphones only as part of the voice, that is,
only with hear-myself on. With hear-myself off, as most people use it,
the user heard nothing and took the feature for broken. Now the
microphone fades out (20 ms) while such speech plays and stays out
150 ms after it, longer than a voice chain's delay; the voice then
carries only the speech and goes to the headphones too. Opening the
headphones to the voice without pausing the microphone would also put
the live microphone in the user's ears and could howl through speakers.
Other apps get the speech alone, in the voice, as they do the speech
that bypasses the voice.

## D44. The virtual microphone is opened exclusively on Windows

*2026-10-12.* Viewers of a Discord screen share heard the voice twice
whenever Voxwright ran, even with the voice changer off. Screen sharing
with sound captures every app except Discord through Windows process
loopback, which is not tied to an output device: Voxwright playing the
voice into the cable was captured too, and reached viewers beside the
voice channel. A process-loopback probe that excluded Discord the way a
screen share does caught a tone played shared into the cable at
-15.1 dBFS, and Voxwright's own test sound at -18 dBFS; with the cable
opened exclusively it caught nothing, while chat apps still received
the tone at full level. Windows has no option for a shared stream to
stay out of loopback capture, so the virtual microphone output opens in
exclusive mode by default ("Keep my voice out of screen shares" on the
Audio page). Windows gives an exclusive stream priority, so other apps
playing into the cable are cut off, which keeps stray sounds out of the
microphone too. If Windows refuses exclusive use (the cable's "Allow
applications to take exclusive control" is off), the output falls back
to shared mode and a banner explains how to allow it; if another app
holds the cable exclusively, audio cannot start, as before. The
headphones stay shared: hear-myself and sounds played there can still be
captured, which only the user can avoid. Only Windows: CoreAudio and the
Linux backends have no exclusive mode for these devices.

## D45. Output stages widen their margin and stop winding up

*2026-10-12.* On Windows with 10 ms device periods, some sessions dropped
the voice out for 10 ms every 2 to 4 seconds (2 of 5 measured runs with a
wireless headset and VB-CABLE, shared mode). Recorded callback times
replayed through the output stage showed three causes. Writes were
stamped when the microphone callback started, so a cable read during the
voice processing (1 to 3 ms) fell before a write the controller counted
as done. After each refill the fill sat up to 20 ms above the 2 ms
target, the trim drained it at its limit for seconds, and the integral
wound up meanwhile and carried the fill straight through the target into
the next underrun; with the 128-frame blocks the drift tests used,
refills were too small to show it. And a fixed 2 ms margin is less than
some machines' scheduling jitter. Now writes are stamped when they land,
the integral stops while the trim is at its limit, and each underrun
raises the target by its starting value up to tenfold, until the devices
are reopened. Replaying ten recorded 20 s sessions with 1 to 3 ms of
processing gave 33 to 39 underruns before and 0 to 3 after; with only the
phase between the two callbacks varied and no processing, the old
controller dropped out 11 to 14 times a minute at 6 of 14 phases, the new
one at none of those 6. Latency rises by 2 ms only on a machine that has
dropped out, and the readout shows it.

## D46. A realistic female voice by register, built from public behavior

*2026-10-12.* The owner asked for a realistic female voice like the
"Feminine" preset of a game's built-in voice changer. Public coverage
names the preset and nothing more; the game's files were not opened, as
D1 requires for any product, so nothing of its filters, parameters, or
models was used. The voice is built from published voice science
instead: women speak around 200 to 220 Hz against 100 to 130 Hz for
men, and their formants sit about 15 % higher from a shorter vocal tract.

A fixed semitone shift cannot serve both a 95 Hz and a 150 Hz speaker,
so the pitch block got a Register mode: it learns the speaker's typical
pitch (a log-domain average of voiced input, fast for the first 1.5 s
of voice, then over about 3 s) and moves it to a target, keeping the
melody around it. Measured on synthetic phrases from 95, 120, and
150 Hz speakers: 201, 203, and 201 Hz out for a 210 Hz target, with the
melody's range kept (4.1 to 4.3 semitones; at least 70 % of the input's
is required). "Natural Feminine" adds a 2.5 semitone formant raise
(15.5 %), 12 % breath from the whisper block, and an EQ that cuts below
120 Hz and lifts presence and air; sliders for target pitch, formant,
and breath. Formants rise much less than the pitch, which keeps it from
sounding like a child or a cartoon.

Neural conversion (RVC and similar) sounds more convincing but needs a
model trained on a target voice, usually a real person's, and 100 to
300 ms of delay on a CPU. The ML track (D13, D35) runs a model the user
supplies; none ships.

## D47. The project is MIT licensed

*2026-10-12.* The owner chose the MIT License for Voxwright's own code, the
built-in voices, and the sound pack (all original, D1, D11, D24). The text
is in [LICENSE](../LICENSE) and installed with the app as
`licenses/Voxwright.txt`, beside the third-party licenses. The libraries in
the app keep their own licenses: MIT, MIT-0, BSD, and Qt under LGPL-3.0,
dynamically linked; none of them sets terms for the project's own code.
Catch2 (BSL-1.0) is used only by the tests and not shipped.

## D48. Voices are checked on natural speech

*2026-12-23.* The owner found the voices weaker than those of commercial
voice changers. Until now they were tuned only on a synthetic phrase (D16).
Rendering sentences from six natural-sounding speakers (four male, two
female, 84 to 203 Hz) with `vox_render_voice` and measuring the results
showed defects the phrase had hidden:

* **Hum in s, sh, and f.** Unvoiced grains were 5 ms apart, so any voice
  with moved formants buzzed at 200 Hz: the envelope showed a line 5 to
  22 dB above its surroundings, against 0 to 5 dB in the recordings. Noise
  grains now come at uneven times from scattered positions; the line is at
  most 6 dB over in the 16 redesigned voices.
* **Dropouts at word starts.** A creaky start was tracked as an 800 Hz
  note, and the synthesis then waited up to 10 ms for a period that never
  came, and clicked. The tracker now needs clear periodicity to start
  above 350 Hz, and moments no period covers take the input as it is. No
  output is late on any of the six speakers at four settings.
* **Metallic breath** from repeating whole periods when the pitch rises:
  see the pitch engine section of [architecture.md](architecture.md).
* **Too much presence.** Natural Feminine boosted presence and treble.
  Against the long-term spectra of the two women it was on average 4 to 7 dB
  too strong at 2.5 to 3.2 kHz and 2 to 3 dB above that. The new equalizer
  brings 3.2 kHz to within 2 dB. The match over the whole spectrum improved
  only slightly (mean error about 5.0 to 4.8 dB), so tone alone does not
  make the voice convincing.

The voices also gained what they were missing: vocal-cord growl and
roughness made in the pitch engine (every other pulse weaker and later,
irregular timing) instead of ring modulation, separate vocal tract sizes for
layered voices, a melody control in Register mode, distortion that leaves the
bass clean, a de-esser, and a level match that brings every speaker to the
level the voices were tuned at and undoes it at the end, so a quiet
microphone does not weaken distortion and compression. Sixteen voices were
rebuilt on these and Natural Masculine was added.

The new engine costs about 20 % more CPU summed over all voices, measured
against the previous version on the same pinned core; the slowest voices
(Mainframe, Choir Bot) are unchanged.

The recordings are synthesized speech used only on the development machine;
none is committed. Measurements find defects, but whether a voice is
convincing or fun is still decided by listening with real speakers.

## D49. Imported sounds play equally loud

*2026-12-23.* Chat partners could barely hear some sounds. The owner's 28
imported clips were 33 dB apart in loudness, and the sounds level started at
-6 dB. Now a clip is brought to the loudness of the built-in sounds
(-18 LUFS) when it is loaded: one gain, then a limiter at -1 dBFS that takes
at most 9 dB off, and at most 40 dB of gain. The same clips came out 1.4 dB
apart. Clips under 400 ms, too short for the loudness meter, are measured as
if silence followed. The file is never changed, so the setting can be turned
off per sound.

Sounds imported with an older version keep their level until "Even out
volumes" is pressed, which also puts their volume sliders back to 0 dB,
because until then the slider made up for the file. The sounds level starts
at 0 dB for new installs; a saved level is kept.

Noise suppression in the chat app can still remove sounds that are not
speech. Voxwright cannot change that, so the Soundboard page explains where
to turn it off.

## D50. Mouse side buttons through raw input

*2026-12-23.* The two side buttons can be hotkeys on Windows, saved as
"Mouse4" and "Mouse5". They arrive as raw input, which is a copy of the
event, and only while a hotkey uses one. A low-level mouse hook would have
put Voxwright in the path of every mouse movement in a game. The left,
right, and middle buttons are not offered. macOS is left out: the Carbon
hotkeys used there know only keys. Checked with injected button events on
Windows 11: one press and one release per click, and the window under the
pointer still received them.

## D51. No auto-tune sound in the pitch engine

*2026-12-23.* After D48 the owner still heard "auto-tune", an electric
edge, in every shifted voice. Three causes were found by comparing the
output with natural male and female speech, band by band and moment by
moment, and fixed in the engine:

* **Breath that repeats.** Raising a voice uses periods twice. At 2 to
  4 kHz, speech raised by 9 semitones was more periodic (0.55) than real
  women's (0.45 and 0.50); it is now 0.41. In a test with pure breath in
  that band, the correlation with one output period earlier fell from 0.54
  to 0.14 at +9 semitones and from 0.38 to 0.02 at +5.
* **The speaker's own pitch at word edges.** It was heard until the
  tracker had decided, and again as a word faded. With a fixed shift of
  5 semitones, 10 ms frames off the intended pitch fell from 5.4 to 1.5 %
  upward and from 5.2 to 0.7 % downward (three speakers).
* **A shift that follows the speaker.** Register mode learned the
  speaker's pitch over 3 s and so undid part of the melody while someone
  spoke. It now averages over up to 25 s. In 45 s of speech the wander of
  Natural Feminine's shift fell by a third to a half (standard deviation
  0.42, 2.28, and 0.64 to 0.28, 1.13, and 0.33 semitones). Melody more than
  5.4 semitones over the target is halved, and the voice's melody control
  went from 1.15 to 1.

Each has a test that fails with the previous engine. Latency is unchanged,
and the pitch engine costs 4 to 8 % more CPU, measured on the same cores.
The first few seconds of a new speaker are still less accurate, because
Register mode has to learn them.

Pitch shifting keeps the speaker's own voice quality and articulation, so
it can sound clean but not like another person. That needs neural
conversion (D13, D35, D46).

## D52. Natural Feminine corrects the microphone

*2026-12-23.* Natural Feminine's equalizer was tuned on clean recordings.
Through a headset microphone the voice came out thin and nasal: against
recordings of two women it had 9 dB too little at 150 to 300 Hz, 6 to 9 dB
too much at 600 to 1700 Hz, and 12 dB too little above 7.5 kHz. A fixed
equalizer cannot fit every microphone, so the voice now learns the tone of
what it hears and moves it toward natural female speech (Mic Match, see
[architecture.md](architecture.md#microphone-tone)). It replaces the shelves
and peaks of the old equalizer.

Mean difference from the women's tone over nine bands, once the voice has
learned the speaker:

| Speaker | Before (dB) | After (dB) |
|---|---|---|
| Headset microphone | 6.5 | 3.2 |
| Clean recording 1 | 1.3 | 1.0 |
| Clean recording 2 | 2.4 | 1.3 |

The voice takes 2.6 % of a performance core instead of 2.0 %. The band above
7.5 kHz stays 9 dB low through the headset: the boost there ends at 8 dB,
because what such a microphone delivers up there is mostly hiss. The first
seconds of a new speaker are corrected only in part.

More breath and other vocal tract settings were tried on the same
recordings and changed the measurements little, so their defaults stay.
The electric edge at 1 to 4 kHz is slightly lower through the headset
(periodicity 0.80 and 0.56 before, 0.79 and 0.54 after) but still over the
women's 0.65 and 0.46: that microphone's own signal is already that
periodic. This is the main thing left to improve.

The chain's level matching had the same weakness to shouts that Mic Match
would have had: a shout 30 dB over normal speech made it ignore that speech
for about 50 s. Both now share one speech detector.

Neural conversion was tried live and dropped for now. It added about 0.3 s
of delay and got words wrong. The female voice stays signal processing.
