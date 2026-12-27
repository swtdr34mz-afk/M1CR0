# M1CR0 · SWTD AUDIO

**Microtuning for every synth.** Pick a scale (just intonation, maqam, gamelan, 31-EDO, Wendy Carlos, your own
Scala files) and M1CR0 tunes everything in your setup with it: your plugins, your hardware synths, even
synths that never heard of microtuning. Spoken "micro". Free, offline, no account, no tracking.
VST3 for Windows, VST3 / AU / app for macOS, VST3 / LV2 / app for Linux.

![M1CR0](docs/screenshot.png)

**Download:** [Releases](https://github.com/swtdr34mz-afk/M1CR0/releases) ·
**Bugs & ideas:** [Discord](https://discord.gg/QEp8KqBcdG) · **Support:** [Ko-fi](https://ko-fi.com/swtdr34mz)

## Three ways in, one tuning

1. **Plugins (MTS-ESP).** M1CR0 is an MTS-ESP master: every plugin with MTS-ESP support follows its tuning,
   with no setup (Surge XT, Vital, Pigments, u-he, Serum and many more). Put M1CR0 on any track, done.
2. **Hardware with MIDI Tuning.** Synths that understand the MIDI Tuning Standard get the whole tuning as
   SysEx: as one bulk dump, as real-time changes, or in the short octave forms some devices use.
3. **Everything else (pitch bend).** Each note goes out on its own MIDI channel and is bent to the exact
   pitch. That works with MPE synths, multitimbral synths (one part per channel) and mono synths.

## Quick start

- **In a DAW:** load M1CR0 as an instrument. For plugins, that's it: the header shows how many are tuned.
  For hardware, route M1CR0's MIDI output to the synth and pick the device type under **OUTPUT**.
  (Bitwig, Reaper, Cubase and FL Studio pass plugin MIDI on to hardware; Ableton Live and Logic don't.)
- **Without a DAW (macOS, Linux):** start the M1CR0 app, choose **MIDI IN** (your keyboard) and **MIDI OUT**
  (your synth) in the header. No audio interface needed.
- **Listen** plays the scale with a soft built-in sound, so you can hear it before any device is set up.
  Click the keys or play your keyboard.

## Output: what is your synth?

| Choose | For | Set on the device |
|---|---|---|
| Plugins only (MTS-ESP) | plugins with MTS-ESP | nothing |
| MIDI Tuning – bulk dump | hardware with MIDI Tuning Standard | allow SysEx, choose the tuning slot it fills |
| MIDI Tuning – real-time | hardware with real-time MIDI Tuning | allow SysEx |
| MIDI Tuning – octave (±64 c / ±100 c) | devices with per-note-name tuning | allow SysEx; 12-note scales only |
| MPE synth | MPE synths | MPE on, bend range 48 (SEND MPE SETUP can do it) |
| Multitimbral / several synths | multitimbral synths, a chain of synths | same sound on every channel of the range, same bend range as in M1CR0 |
| Mono synth | mono synths | bend range as in M1CR0 (usually 2) |

With pitch bend, polyphony is the number of channels, and the synth's own pitch bend must be left to
M1CR0 (your pitch wheel still works: M1CR0 adds it on top).

## Scales, key maps, slots

- **Library:** 27 scales in five groups. Click one and it goes into the current slot.
- **Scala files:** load any `.scl` (thousands are in the [Scala archive](https://www.huygens-fokker.org/microtonal/scala/)),
  and `.kbm` keyboard maps for full control over which key plays which note. Or just drop the files on M1CR0.
  **Save as .scl** writes the current scale.
- **Root key and A4:** which key plays the first note of the scale, and the concert pitch (432 Hz, 415 Hz...).
  A `.kbm` brings its own and takes over.
- **8 slots:** switch scales live with the slot buttons, by automating *Scale slot* in the DAW, or with
  **PROG CHANGE = SLOT**: program change 0–7 from your keyboard picks slot 1–8.
- Right-click a control for the DAW's menu (automation, MIDI learn).

## MTS-ESP library (libMTS)

Tuning plugins goes through ODDSound's free libMTS. If you have MTS-ESP Mini or any other MTS-ESP master,
it's already installed. Otherwise:

- **macOS:** the `.pkg` installer puts it in place.
- **Windows:** copy `MTS-ESP library/LIBMTS.dll` from the download to `C:\Program Files\Common Files\MTS-ESP\`.
- **Linux:** `sudo cp "MTS-ESP library/libMTS.so" /usr/local/lib/`

Hardware output works without it. Only one MTS-ESP master can run at a time: if the header says
*Another MTS-ESP master is active*, close the other one (or click RESET after a DAW crash).

## Install

- **macOS:** open `M1CR0-<version>-macOS.pkg`. When macOS says it cannot check the installer, open
  *System Settings → Privacy & Security* and click *Open Anyway*. It installs the VST3, the AU, the app and libMTS.
  The `.zip` has the same files for a manual install.
- **Windows:** unzip, copy `M1CR0.vst3` to `C:\Program Files\Common Files\VST3\`, and libMTS as above.
- **Linux:** unpack; `M1CR0.vst3` to `~/.vst3`, `M1CR0.lv2` to `~/.lv2`, the app `M1CR0` runs as it is.

## Credits

MTS-ESP library by [ODDSound](https://oddsound.com) (free to use and bundle). Scala file format by Manuel Op de Coul.
Built with JUCE. Fonts: Fira Sans (OFL), DejaVu Sans Mono.

## Build

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```
