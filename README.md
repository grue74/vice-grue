# vice-grue: a personal fork of VICE

> [!IMPORTANT]
> ## Do you have a real C64 or C128? Please help!
>
> The emulators in this fork are made from measurements of real machines, and
> **your machine may be one that is still missing**. Run a test, send the
> result:
>
> | You have | Please run | Time |
> |---|---|---|
> | **Commodore REU** 1700, 1764 or 1750, best on a C64 (PAL or NTSC) | [REU test](https://voidhole.com/~grue/x128sc/#reu) | 5 minutes |
> | **PAL C128DCR** (metal case) | [C128 test](https://voidhole.com/~grue/x128sc/#c128) | 15 minutes |
> | **C128 with a CMD SuperCPU 128**, PAL or NTSC | [SuperCPU 128 test](https://voidhole.com/~grue/x128sc/supercpu128.html) | 2 minutes |
> | **6581 SID chip** and a way to record sound | [SID chip test](https://voidhole.com/~grue/sidtest/) | 13 minutes |
>
> ### ➡️ [Get the C64 and C128 test disks](https://voidhole.com/~grue/x128sc/)
>
> **It really helps:** the machines of Trurl, VanessaE, Rixa and Xander Mol have found
> mistakes in x64sc and x128sc and settled open questions.
> [See what the tests have solved so far](https://voidhole.com/~grue/x128sc/#solved). Thank you!

## About this fork (vice-grue)

> **Formerly vice-gsync.** Same fork, new name since VICE 3.11: it does much
> more than G-Sync by now. It works on any display: a normal fixed-refresh
> monitor is fine, and no G-Sync or FreeSync screen is required.

This fork is upstream VICE with these changes:

- **Video stability:** smooth, evenly paced output, especially on VRR
  (G-Sync / FreeSync) displays.
- **Audio tweaks:** a more tunable reSIDfp SID filter, closer to real chips
  and boards.
- **Missing features:** things real hardware or other tools have and VICE
  lacked.
- **x128sc:** a C128 emulator with the cycle-exact VIC-II of x64sc, its timing
  measured on a real PAL C128 (also at 2 MHz, and the Z80). It comes beside
  x128. See it run the C128 demo "Risen from Oblivion" by Crest and Oxyron:
  **[▶ video on YouTube (4K)](https://youtu.be/MpCdQLVR0uM)**, recorded with
  x128sc and its CRT effects.

Details, reasons and settings for each change are in
[FORK-CHANGES.md](FORK-CHANGES.md). Windows, macOS and Linux builds are on the
[releases page](https://github.com/grue74/vice-grue/releases). The fork keeps
its settings in its own `vice-grue.ini` (`vice-gruerc` on Linux and macOS), so a
stock VICE on the same computer keeps its `vice.ini`; on the first start the
fork reads your existing `vice.ini` once.

### Help wanted: record your SID chip

The 6581 chip profiles in this fork are fitted to recordings of real chips,
made with a test program that plays the same sounds on every chip. Every 6581
sounds a little different, and the more chips are recorded, the better the
model and the profiles get.

If you have a C64 or C128 with a 6581 and a way to record its audio output,
please help:

1. Get the test disk and the instructions at the
   **[SID chip test page](https://voidhole.com/~grue/sidtest/)**
   ([how to record](https://voidhole.com/~grue/sidtest/record.html)).
2. Record one run, about 13 minutes.
3. **[Upload the recording](https://voidhole.com/~grue/sidtest/upload.html)**
   with the chip's markings, or email a download link.

Every recorded chip gets its own profile in a coming release, credited to you
(or anonymously, if you prefer). The
[chips page](https://voidhole.com/~grue/sidtest/chips.html) shows every chip
measured so far, and the
[player page](https://voidhole.com/~grue/sidtest/vsid.html) lets you listen
to them all in VSID.

### Help wanted: run a test disk on your C128 or REU

x128sc and x64sc follow measurements of real machines, and some machines are
still missing. If you have one of these, please run a small test on it:

- a real Commodore **REU** (1700, 1764 or 1750), best on a C64, PAL or NTSC, or
  on a PAL C128
- a **PAL C128DCR** (metal case)
- a C128 with a **CMD SuperCPU 128**, PAL or NTSC: its emulation is in the
  works, not released yet, and no real one has been measured

The disks, the instructions and an upload form are on the
**[C64 and C128 test page](https://voidhole.com/~grue/x128sc/)**. The tests run
by themselves and save their results. A C128 program that behaves differently
in x128sc than on your real machine is just as welcome there.

### CPU use of the chip profiles

The 6581 chip profiles are heavy on the CPU, and there is no easy way around
that. A profile models parts of the real chip that stock reSIDfp leaves out,
such as the uneven voice levels, the filter's threshold voltage and the op-amp
loading. These calculations run for every voice on every C64 clock cycle,
about a million times a second, and they feed back into each other. Even a tiny
shortcut grows into an audible difference on some chips, so the code computes
them exactly. It has been tuned for speed without changing a single output
sample.

CPU time of x64sc playing music (Wizball), as a share of one core of a Ryzen
Threadripper 7960X (2023); VICE emulates on one core:

| SID setting | Share of one core |
|---|---|
| no SID emulation | ~4 % |
| reSIDfp 8580 | ~8 % |
| reSIDfp 6581, no profile | ~9 % |
| profile 6581 1283 grue | ~13 % |
| profile 6581R4AR 3488 grue (the heaviest) | ~15 % |

Estimated for older processors, by single-core speed:

| Processor | No profile | Heaviest profile |
|---|---|---|
| Intel Core 4th gen (Haswell, 2013) and newer, AMD Ryzen | ~25 % | ~40 %, fine |
| Intel Core 2nd/3rd gen (2011-12) | ~30 % | ~50 %, fine |
| Intel Core 2 Duo (2008) | ~60 % | ~100 %: may stutter |
| Atom, Celeron N netbooks and mini PCs (2013-16) | ~80-90 % | over 100 %: not real time |

On a slow machine, choose a 6581 model without a profile, or the older reSID
engine.

**AVX2 builds.** The releases run on any 64-bit x86 processor. If you build
VICE yourself for a processor with AVX2 (Intel Haswell 2013 or newer, AMD
Excavator 2015 or newer, every Ryzen), the SID emulation gets about 7 % faster
with the same sound:

```bat
rem Windows (Command Prompt)
set CXXFLAGS=-O2 -march=x86-64-v3 -ffp-contract=off
vice\build\windows\build.cmd --clean
```

```sh
# Linux
CXXFLAGS="-O2 -march=x86-64-v3 -ffp-contract=off" vice/build/linux/build.sh --clean
```

`-ffp-contract=off` keeps the floating-point maths exactly as in the release
builds. Such a build will not start on a processor without AVX2 ("illegal
instruction"), so don't share it. Other options (`-O3`, LTO, the SSE4.2 level
`x86-64-v2`) were measured too and make no difference worth having.

### Build on Windows (GTK3)

Install [MSYS2](https://www.msys2.org) (into `C:\msys64`, or set `MSYS2_ROOT`
to its folder) and [Git](https://git-scm.com), then in a Command Prompt or
PowerShell:

```bat
git clone https://github.com/grue74/vice-grue.git
cd vice-grue
vice\build\windows\build.cmd --deps   & rem first time: installs the MSYS2 packages
vice\build\windows\build.cmd          & rem later, e.g. after git pull
```

It runs `autogen.sh` when needed, configures with the options of the releases
in `vice\out\windows` and makes a ready-to-run folder with all DLLs:
`vice\out\windows\GTK3VICE-3.11-local-win64\bin\x64sc.exe`. The folder is
made again on every build, so copy it elsewhere to keep one. `--no-dist`
only builds, `--clean` starts from an empty build folder, `--name NAME`
changes the folder name; extra configure options go after `--`.

### Build on Linux (GTK3)

One script does it all, after cloning and again after every `git pull`:

```sh
git clone https://github.com/grue74/vice-grue.git
cd vice-grue
vice/build/linux/build.sh --deps    # first time on Debian/Ubuntu/Mint
vice/build/linux/build.sh           # later, e.g. after git pull
x64sc                               # installed in ~/.local/bin
```

The repository has no `configure` script: it is generated by `autogen.sh`, and
the script runs that whenever it is missing or out of date. It builds in
`vice/out/linux` and installs into `~/.local` (no root needed).

- `--deps` installs the build packages with `apt-get` (asks for your sudo
  password). On other distributions it lists what to install; the names are
  in the script.
- `--prefix DIR` installs elsewhere, `--no-install` only builds, `--clean`
  starts from an empty build folder.
- Extra configure options go after `--`, e.g.
  `vice/build/linux/build.sh -- --enable-x64`.
- HardSID USB (and USBSID-Pico) need `libusb-1.0-0-dev` (installed by
  `--deps`) and the udev rule from
  [src/lib/libhardsidusb](vice/src/lib/libhardsidusb/README.md).

### Build on macOS (GTK3)

Prebuilt Apple Silicon releases are available through the
[Homebrew tap](https://github.com/muhmi/homebrew-vice-gsync) of muhmi's fork, which
keeps the old name:

```sh
brew tap muhmi/vice-gsync
brew trust muhmi/vice-gsync
brew install vice-gsync
vice-gsync --console --help
```

The formula installs the release's application, ad-hoc signs the installed copy, and provides
`vice-gsync`, `x64sc-gsync` and `vsid-gsync`. macOS privacy consent still applies
when accessing protected folders or optional devices.

Install the Xcode Command Line Tools and [Homebrew](https://brew.sh/), then run
from the clone's root:

```sh
sh vice/build/macOS/install-deps.sh
export PATH="$(brew --prefix bison)/bin:$(brew --prefix)/bin:$PATH"
cd vice
./autogen.sh
./configure --enable-gtk3ui --enable-x64 --with-fastsid
make -j "$(sysctl -n hw.ncpu)"
```

The emulators are in `vice/src/` (`x64sc`, `x128`, `x128sc`, `vsid`, etc.).
`vice/src/x64sc --console --version` prints the version without initializing GTK.
Add `--enable-x64` to configure to build the older `x64` emulator too.
`--with-fastsid` is needed for FastSID in warp and for the HardSID USB engine's
OSC3/ENV3 reads.
See [macOS build notes](vice/doc/building/macOS-Howto.txt) for installation,
SDL2 and optional dependencies.

### Work so far

Video:
- Frame pacing: frames shown on a steady clock, not in audio-driven bursts.
- Each frame shown twice on fast displays, so VRR stays away from its minimum refresh rate.
- DirectX flip model swap chain, VRR in a window and in borderless fullscreen.
- CRT beam simulation (rolling scan), with persistence and phosphor afterglow (Windows).
- Swap chain retry instead of rebuilding the device every frame.
- Same pacing in the Linux/X11 OpenGL renderer (new, so far tested only under WSL).
- GPU CRT shader render filter: curvature, scanline beams, phosphor mask, glow, afterglow (see below).
- GPU CRT shader presets: Commodore 1084, Philips CM8833, Sony PVM and BVM, Panasonic BT-H1450Y and more, and your own.
- Monochrome monitors in the GPU CRT shader: black & white, green or amber phosphor (`-VICIIcrtshadermonitor 1|2|3`).

Audio (reSIDfp):
- Separate filter capacitors C1/C2, like a real board with 10 % parts; presets.
- 6581 DAC kink (2R/R ratio) for the cutoff steps at bit carries.
- 6581 snake resistor, resonance strength, op-amp gain, resonance Q.
- 6581 waveform DAC zero level (wave offset).
- 6581 cutoff curve shape with nine knots and a live curve graph.
- Every filter setting can be changed live while a tune plays.
- Named filter settings: save every filter value under a name, load it later.
- 6581 chip profiles: got rid of the cluttered list of 58 artist-name profiles (each only set the filter range) and replaced it with full profiles of real chips, each fitted to its recording of the SID test program (17 chips plus an average 6581, e.g. 6581 1283 grue, 6581R4AR 3488 grue; [help by recording yours](https://voidhole.com/~grue/sidtest/)).
- VSID window fits laptop screens (the SID panel scrolls).
- Slider guide: [reSIDfp-6581-filter-guide.html](reSIDfp-6581-filter-guide.html).
- Fix: no `std::call_once`, which crashed MinGW PGO builds.

Features:
- HardSID USB: HardSID 4U / UPlay / Uno played directly over USB, no vendor driver (by Max Vilkki).
- PC-IEC: a folder of the PC as a fast drive. Drive model "PC-IEC (directory)", speaks JiffyDOS and, on the C128, burst with the normal KERNAL: 15 KB in under 2 seconds. `GAME.PRG` is found as `GAME`, too (can be switched off).
- Ultimate 64 style CPU turbo, 1-48 MHz, in x64sc and x64 (U64 registers); tick box and light on the status bar.
- Ultimate Command Interface (UCI) emulation: DOS, TCP/UDP network, control targets (netsid runs); its own settings page.
- Sound is kept in warp mode when recording, so netsid captures are complete.
- VSID: a full SID panel with every filter slider.
- VSID: export tunes to MP3, FLAC, Ogg Vorbis or WAV, with song lengths and fade-out.
- Video recording: audio and video stay in sync; ffmpeg recording works on Windows.
- WASAPI sound driver on Windows.
- Status bar mixer: C1/C2 and the other filter sliders.
- Larger settings dialog; pages that don't fit scroll.
- Window size presets, 50-600 % (Preferences > Window size; 100 % = one C64 pixel per screen pixel). The window keeps its size when the CRT or mixer controls under the screen are closed.
- Refresh rate shown with two decimals.
- Status bar shows how long the emulated machine has been running, since its last reset (by Jarno Heikkinen).
- CMake / Visual Studio (MSVC + vcpkg) build.
- Remote monitor works with telnet clients such as PuTTY.
- Monitor screen editor, in the monitor window and over telnet (PuTTY): move the cursor up to an `m` line, type over the bytes, press Return (on a `d` line: change the instruction or its bytes); C64 font and PETSCII or screen code text. Settings > Monitor: screen editor or line editing, folder for device 0 files.
- CSDb screenshot: unfiltered PNG with the normal borders (384x272 on PAL), whatever the border mode (Snapshot menu).
- GPU CRT shader screenshots and videos: the shader picture (scanlines, mask, curvature, afterglow), sound in sync.
- Video recording size: automatic, or 720, 1080, 1440 or 2160 lines, 4:3 or 16:9 with black bars at the sides (3840x2160 for YouTube).
- FastSID in warp, on by default in all emulators: warp about 50-75 % faster with reSIDfp. The chosen engine comes back after warp. Programs that read the SID get FastSID's values during warp; switch it off in Settings > Audio > Sound or with `+soundwarpfastsid`.
- Windows release with MIDI, ethernet, FastSID, GIF screenshots, MP3 decoding, web links, HardSID USB and USBSID-Pico built in.

Fixes:
- Kernal traps work again: T64 files load and autostart, LOAD from disk with true drive emulation off works (broken upstream since 2026-11-21).
- T64 with several files is attached, not autostarted; LOAD works at once.
- REU swaps in x64sc keep step with the screen as on a real 17xx (bad lines and sprites), checked against VICE's recordings from real units and a real REU chip in VanessaE's C128.
- CIA timers follow a real chip when an REU writes to them in consecutive cycles (all emulators).
- Much faster GUI on Windows: the GUI fonts stay cached.
- MIDI bytes sent at the real wire speed.

### GPU CRT shader

Render filter **GPU CRT shader** draws a CRT look on the GPU at the screen's
own resolution, over VICE's own PAL/NTSC colour: curvature, scanline beams,
phosphor mask, glow and afterglow. Metal on macOS, DirectX on Windows,
OpenGL 3.2+ on Linux. Metal keeps frame pacing and doubling active with the
shader enabled. macOS packages include the precompiled `Metal/vice.metallib`;
`make bindist` builds it and needs Xcode's Metal Toolchain
(`xcodebuild -downloadComponent MetalToolchain`). Source builds without it
compile the installed Metal shaders at startup.
Turn it on and tune it on the **GPU CRT shader** settings page, or in
**Settings → GPU CRT shader controls...** (Command-Shift-G on macOS,
Alt-Shift-G elsewhere), a small window that stays open
beside the emulator so every change shows while it runs. Each setting is also a
command line option (below for the C64; other machines use their chip name
instead of `VICII`). All settings: [FORK-CHANGES.md](FORK-CHANGES.md), section 13.

**Presets** at the top of the controls set the whole look at once: Commodore
1084, Philips CM8833, Sony PVM, Sony BVM, Panasonic BT-H1450Y, Trinitron TV, old
colour TV, green and amber monitor, black & white TV. The masks follow the real
tubes, the other values are chosen by eye. "Save as..." keeps your own settings
as a preset. The Sony presets use a screen curved sideways only and the faint
damper wires of an aperture grille, both adjustable.

**S-Video signal** (experimental, its PAL decoding is not right yet; off by default, `-VICIIcrtshadersvideo`; C64, C128, VIC-20,
Plus/4) shows the picture as a monitor does from the machine's luma + chroma
output, after the S-Video shaders of the Denise emulator: softer edges, colour
bleeding, the VIC-II's faint vertical stripes, and noise and line jitter if
wanted. By Jarno Heikkinen. Settings: FORK-CHANGES.md, section 39.

The shader source is [`crt.hlsl`](vice/data/Metal/crt.hlsl). glslang 16.7.0 and
SPIRV-Cross 1.4.363.0 generate its Metal, desktop OpenGL and WebGL2 shaders;
DirectX compiles the same HLSL. To regenerate from a clone, run
`bun tools/build-crt-shaders.ts --work "$(mktemp -d)"`.
The build rejects missing or stale generated shaders. CI rebuilds the pinned
compilers from checksum-verified sources and checks their output before packaging.

![GPU CRT shader controls window](doc/gpu-crt-shader/controls-window.png)

The pictures below are computed with a CPU copy of the shader (the same
formulas) from a real VICE frame at 3840×2160, not screen captures. The
whole-screen pictures are scaled down; the crops are 1:1 and the zooms show each
screen pixel as a block. A phosphor mask only looks right unscaled, so look at
the zooms on a scaled (HiDPI) display.

**Default:** curved screen, rounded corners, scanlines 60.
`-VICIIfilter 3`

![Default settings](doc/gpu-crt-shader/01-default.jpg)
![Default settings, 1:1 crop](doc/gpu-crt-shader/01-default-crop.png)

**Flat screen, sharp monitor lines:** curved screen off, corners 10, scanlines
100, line thickness 0, bright line widening 100.
`-VICIIfilter 3 +VICIIcrtshadercurved -VICIIcrtshadercorner 10 -VICIIcrtshaderscanlines 100 -VICIIcrtshaderbeamwidth 0 -VICIIcrtshaderbeamgrow 100`

![Flat screen, sharp scanlines](doc/gpu-crt-shader/02-flat-sharp.jpg)
![Flat screen, sharp scanlines, 1:1 crop](doc/gpu-crt-shader/02-flat-sharp-crop.png)

**TV look:** slot mask 60, halation 25, vignette 30, scanlines 70, thickness 50.
`-VICIIfilter 3 -VICIIcrtshadermasktype 2 -VICIIcrtshadermask 60 -VICIIcrtshaderhalation 25 -VICIIcrtshadervignette 30 -VICIIcrtshaderscanlines 70 -VICIIcrtshaderbeamwidth 50`

![TV look with slot mask](doc/gpu-crt-shader/03-tv-slot.jpg)
![TV look, 1:1 crop](doc/gpu-crt-shader/03-tv-slot-crop.png)
![TV look, 4x zoom](doc/gpu-crt-shader/03-tv-slot-zoom4x.png)

**Aperture grille** (Trinitron stripes), mask 60, halation 15, curvature and
corners 20:
`-VICIIfilter 3 -VICIIcrtshadermasktype 1 -VICIIcrtshadermask 60 -VICIIcrtshaderhalation 15 -VICIIcrtshadercurvature 20 -VICIIcrtshadercorner 20`

![Aperture grille, 1:1 crop](doc/gpu-crt-shader/04-grille-crop.png)
![Aperture grille, 4x zoom](doc/gpu-crt-shader/04-grille-zoom4x.png)

**Dot mask** with convergence error 30, vignette 20:
`-VICIIfilter 3 -VICIIcrtshadermasktype 3 -VICIIcrtshadermask 60 -VICIIcrtshaderhalation 15 -VICIIcrtshadervignette 20 -VICIIcrtshaderconvergence 30`

![Dot mask, 1:1 crop](doc/gpu-crt-shader/05-dot-crop.png)
![Dot mask, 4x zoom](doc/gpu-crt-shader/05-dot-zoom4x.png)

**Convergence error 100:** red and blue beams beside the green one, near the
picture's left edge (3× zoom).
`-VICIIcrtshaderconvergence 100`

![Convergence error, 3x zoom](doc/gpu-crt-shader/06-convergence-zoom3x.png)

The mask size is picked from the picture height (4 pixels per triad on a 4K
screen); set it with `-VICIIcrtshadermasksize 1|2|3|4|6` (1 = the smallest dots, dot mask only). Phosphor afterglow
(`-VICIIcrtshaderafterglow`, ms) and its colour (`-VICIIcrtshaderafterglowcolour`)
show only in motion.

---

This is **not** the official VICE repository. It is a personal fork of the
official git mirror, [VICE-Team/svn-mirror](https://github.com/VICE-Team/svn-mirror),
which mirrors the [VICE subversion repo](https://sourceforge.net/p/vice-emu/code/HEAD/tree/).
Please don't report problems with this fork's changes to the VICE team.

For news, documentation, developer information, [visit the VICE website](https://vice-emu.sourceforge.io/).

## Download official VICE
* [Official Releases](https://vice-emu.sourceforge.io/#download)
* [Snapshot builds of the latest code](https://github.com/VICE-Team/svn-mirror/releases)
