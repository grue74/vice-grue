# vice-grue: changes to VICE in this fork

This fork (`grue74/vice-grue`, called `vice-gsync` up to v3.10-gsync-33) is
upstream VICE (`VICE-Team/svn-mirror`, `main`) plus the changes below. Each section says **what** was changed and
**why**. `main` is kept as upstream `main` with these branches merged in (later
work, such as the x64 CPU turbo, is committed on `main` directly):

| Branch              | Contents                                                        |
|---------------------|-----------------------------------------------------------------|
| `gtk3-smooth-video` | DirectX smooth video, CPU turbo (x64sc), reSIDfp fix, CMake/MSVC build |
| `ultimate-uci`      | Ultimate Command Interface (UCI) emulation, netsid warp capture |
| `gpu-crt-shader`    | GPU CRT shader render filter (section 13)                       |

To update from upstream: `git fetch upstream && git merge upstream/main`.

### Topic sets in `muhmi/vice-gsync`

`muhmi/vice-gsync` `main` contains these topic commits in addition to
`grue74/vice-grue` `main`. Topic names identify the recorded commits after their
merged branches are removed.
`python3 tools/check-fork-topics.py` (run in CI) verifies that every recorded
commit is an ancestor of the checked commit and each topic has one row. Any
fetched `origin/upstream/*` branch must also be merged and match its recorded row.

| Topic | Recorded commit | Change | Upstream |
|---|---|---|---|
| `upstream/macos-build` | `1ad5130649` | macOS build installs and selects Homebrew bison | not offered |
| `upstream/repo-hygiene` | `deeedf4155` | Ignore in-tree configure and make output | not offered |
| `upstream/ci` | `bdaaa045ed` | Lint fixes for the existing workflows, actions pinned to revisions | not offered |
| `upstream/macos-packaging` | `a2adcc9de3` | Headless ad-hoc signed GTK3 macOS bindist; slash-safe Git ref directory names | not offered |
| `upstream/macos-pacing` | `f5380dece8` | macOS OpenGL frame pacing, doubling and `VICE_PRESENT_STATS` logging | not offered |
| `upstream/metal-renderer` | `f032931212` | Native macOS Metal renderer and presentation tracer (on macos-pacing) | not offered |
| `upstream/macos-crt-selection` | `1fb38d2db1` | GPU CRT shader selects OpenGL instead of Metal (on metal-renderer) | not offered |
| `upstream/live-preferences` | `25085b95a6` | Live shader, pacing and doubling preferences (on macos-crt-selection) | not offered |
| `upstream/feature-test` | `575b014363` | `tools/gsync-feature-test.py` resource checks and guided visual captures (on live-preferences) | not offered |

---

## 1. GTK3 / DirectX: smooth video for VRR (G-Sync) and CRT beam simulation

Files: `src/arch/gtk3/directx_renderer_impl.cc/.h`, `directx_renderer.c`,
`render_queue.h`, `src/video.h`, `src/video/video-resources.c`,
`src/video/video-cmdline-options.c`,
`src/arch/gtk3/widgets/canvasrendervsyncwidget.c`

**Why:** on Windows with a G-Sync / FreeSync display, scrolling in the GTK3
build was jerky, both windowed and fullscreen. The emulator is paced by the
audio device, so frames reach the renderer in bursts (with DirectSound the
write cursor moves in ~10 ms steps, so frames arrive 10/20/30 ms apart).
Presenting each frame the moment it arrives gives an uneven picture,
especially on a variable refresh rate display, which shows every frame as
soon as it is presented.

**What:**

- **Flip model swap chain** (3 buffers, tearing allowed when VSync is off).
  The old bitblt model can't do variable refresh rate in a window or in
  borderless fullscreen.
- **Frame pacing** (VSync on): frames are presented on a steady clock at the
  emulated frame rate instead of when they arrive. The clock is only ever
  slewed, never stepped. The latency it keeps covers the worst frame arrival
  plus draw time over the last 30 s, and latency that isn't needed is
  trimmed every 5 s. GPU work is flushed before each wait.
- **Frame doubling:** each frame is presented twice when the display is at
  least 2.2x the emulated rate. This keeps a VRR display away from its
  minimum refresh rate (50 Hz PAL is close to many panels' 48 Hz floor).
- **Render queue of 4 backbuffers** on Windows, so a burst of frames isn't
  dropped.
- **CRT beam simulation (rolling scan):** each emulated frame is shown as
  several subframes, and a D3D11 pixel shader lights the rows as a simulated
  beam passes them. On a fast display this gives CRT-like motion clarity
  without the flashing of plain black frame insertion. Two settings:
  persistence (how long a row stays lit) and phosphor decay (afterglow).
- **Swap chain retry:** when no swap chain can be created (for example with
  no interactive desktop), the D3D device is kept and the swap chain is
  retried every 500 ms. Before this change everything was recreated every
  frame, which used a whole CPU core and slowed the emulator to ~0.3x.

**Settings:** Settings > Host > Display (Windows, and Linux/X11 OpenGL; not
macOS). Per-chip resources and command line options:
`<CHIP>CRTBeamSim`, `<CHIP>CRTBeamPersistence` (0-100 %, default 50),
`<CHIP>CRTBeamDecay` (0-100 %, default 25). Pacing, doubling and CRT
simulation work only with **VSync on**.

Notes: for VRR in a window, the VICE window has to be focused (Windows
composes unfocused windows at the fixed refresh rate). The `wmm` sound
driver delivers frames more evenly than `dx`, so it needs less latency.

**Linux (and other X11 systems), new and less tested:** the frame pacing and
frame doubling now also exist in the OpenGL renderer
(`src/arch/gtk3/opengl_pacing.c/.h`, used by `opengl_renderer.c`; the render
queue has 4 backbuffers on X11 and macOS). It is the same
method as on Windows, with POSIX timers; the display refresh rate comes from
GTK. Built and run under WSL (WSLg, 60 Hz, no real VSync): presents were
spread by ±0.18 ms instead of ±5.8 ms without pacing, for about 9 ms more
latency. Not yet tried on a real Linux desktop or with VRR there, so it
should work on Linux now, but isn't confirmed. VRR on Linux usually needs
fullscreen and driver/compositor support.

**CRT beam simulation on Linux (X11 OpenGL renderer, new, untested on a real
display):** the same method and shader as on Windows, in GLSL
(`opengl_renderer.c`, `OPENGL_BEAM_SIM`). The finished picture (plain or the
GPU CRT shader) is drawn into an offscreen texture at the window size, then
each subframe is drawn from it and swapped on the pacing clock. Needs VSync
and steady frame pacing (`<CHIP>FramePacing`); the subframes replace frame
doubling. Not on macOS (Metal) or with a legacy (< 3.2) OpenGL context. The
log says how many subframes are used. The settings are shown on Linux too.

When it runs: `<CHIP>CRTBeamSimWhen` (`-VICIIcrtbeamsimwhen 0|1`, Linux
only, default 1): 0 = always, 1 = only in fullscreen. On X11 VRR usually
works only in fullscreen, and without VRR the subframes can't be timed evenly.

Tried and dropped: detecting VRR by counting the display's refreshes
(`GLX_SGI_video_sync`) worked, but took about a second to notice a change,
so "only in fullscreen" is used instead. Pausing the simulation while the
mouse pointer is visible (changing the pointer makes a VRR display refresh
once more, which flashes a band) made the switching more distracting than
the flash itself.

Fixed (2026-12-19): a row's light pulse starts when the beam passes it, so
for the lower rows most of it falls after the end of the frame. The shader
(the DirectX one too) wrapped that part round to the start of the same
frame. On a still picture that looks the same, but a moving picture was
flashed twice, about 2/3 of a frame apart, so scrolling objects showed a
second copy that got stronger towards the bottom of the screen. Now the
renderer keeps the previous frame (two textures that take turns) and shows
the end of its pulse in the next frame's first subframes, as on a CRT; a
pulse ends when the beam comes back, so the two never overlap (which would
clip white). The DirectX renderer got the same fix: it copies the frame to
`crt_previous_texture` once its subframes are shown (`CopyResource`), and its
shader matches the GLSL one line for line. **The DirectX part is not built or
tested** (no Windows here); check it by scrolling something fast (the Great
Giana Sisters intro shows it well) with persistence 34 % and fade-out 10-20 %:
thin vertical details must not show a second copy, especially near the bottom
of the screen.

Tested values: persistence 34 % (one subframe at 3 subframes per frame; 25 %
at 4) with fade-out 10-20 %. Lower persistence gives no sharper motion (a
subframe can't be shown for less than its own time) but bands; 100/100 holds
each frame for the whole frame, i.e. no effect. The GPU CRT shader's own
afterglow (`CRTShaderAfterglow`, default 15 ms) leaves about a quarter of the
previous frame visible, which works against the beam simulation; 0-2 ms
suits it better.

Checked headless (Mesa llvmpipe, `beamtest/frames.c`): the light over a frame
matches the picture within 1 % of white, for a still picture and for a
picture shown for one frame only; no light comes before the beam reaches a
row; the moment a row is lit follows the beam evenly (within 0.1 subframe at
persistence 34 %, fade-out 10-20 %).
Built and run on Linux with an NVIDIA G-SYNC display (VRR in fullscreen).

**macOS:** `./configure --enable-gtk3ui` selects the native Metal renderer
(`vice/src/arch/gtk3/metal_renderer_macos.m`) by default, without a backend
configure option. CPU palette and video-filter rendering feed an RGBA8 nearest
pipeline loaded from the packaged `Metal/vice.metallib`, or compiled at startup
from the installed `Metal/nearest.metal` and `Metal/generated/*.metal`. Aspect,
mirroring, clockwise rotation and backing-pixel layout are per canvas. Metal
scaling is nearest-neighbor; GL's bicubic and interlaced scaler paths are not
Metal shader modes. The GPU CRT shader (section 13) runs its afterglow,
horizontal and vertical halation blur, and screen passes on Metal. Selecting
it at startup or while running retains Metal and its pacing/doubling scheduler.
History advances once per emulated frame ID, including during frame doubling;
resizing the emulated frame or switching back from the plain picture clears it.

Metal initialization checks the device, command queue, bundled shader and
pipelines. Any initialization failure selects the existing OpenGL backend and
logs one line naming the failure and that OpenGL is used. GL/GLEW remain build
dependencies. A nil drawable is transient unavailability, not a fallback
trigger. GPU-owned uploads and callback-owned submission records outlive CPU
backbuffer reuse and canvas teardown.

The four-buffer FIFO assigns monotonically increasing frame IDs. Metal uses
the same `opengl_pacing.c` scheduler as GL, with explicit clock, nominal period
and queue capacity; GPU readiness returns to the worker with that submission's
planned, completion and draw times. Timed whole-frame presents use Mach host
seconds; no progressive frames are blended. Both Metal and OpenGL support
live frame pacing and doubling controls in Settings > Display > Host display:
`<CHIP>FramePacing` (0 = arrival, 1 = paced, default 1) and
`<CHIP>FrameDoubling` (0 = off, 1 = automatic, 2 = forced,
3 = renderer default: OpenGL automatic, Metal off; default 3).
Command-line options: `-/+VICIIframepacing`, `-VICIIframedoubling 0|1|2|3`.
Pacing and doubling require VSync and are bypassed during warp. Automatic
doubling requires a display at least 2.2 times the emulated frame rate;
forced doubling requests repeats even when the display rate is unknown.
Metal uses two drawables normally and three while frame doubling is active;
doubling on Metal requires explicitly choosing Automatic or Forced.

`VICE_PRESENT_STATS=<file>` writes Metal CSVs to `<file>.canvas<N>.csv`, with
frame/present IDs, GPU completion, actual `presentedTime` and explicit
unavailable, unpresented or unresolved statuses. Positive actual timestamps
are distinct from submit returns. The analyzer prints actual coverage and
mean new-frame interval divided by nominal; `--max-interval-ratio` makes that
comparison an acceptance check. Repeats do not count as new content and redraws
reset interval tracking.

**macOS OpenGL fallback/reference:** pacing and doubling are always included,
as on Windows DirectX and X11, with 4 backbuffers and no configure option.
Pacing and doubling run with VSync on, outside warp mode. The
wait is `mach_wait_until()` without spinning, as Apple asks of real-time
threads ([TN2169](https://developer.apple.com/library/archive/technotes/tn2169/_index.html));
the refresh rate is `NSScreen.maximumFramesPerSecond` (macOS 12+).

**Present stats, all OpenGL builds:** with `VICE_PRESENT_STATS=<file>` set,
every present is logged to `<file>` as CSV and a 5 s summary goes to the
VICE log; `src/arch/gtk3/present_stats.py <file> [<file> ...]` prints the
interval statistics and a histogram:

    VICE_PRESENT_STATS=paced.csv x64sc -VICIIvsync -autostart scroll.prg
    python3 src/arch/gtk3/present_stats.py --display-hz 144 paced.csv

Measured windowed on an M5 Pro MacBook Pro and Samsung Odyssey G70D
(3840x2160, maximum 144 Hz), VSync on, a PAL program scrolling every frame.
Three runs per build, first 10 s skipped. The historical fixed-144 Hz CSVs
retain 50.3–50.5 s each; Variable-refresh runs retain 60.1–60.3 s each.
Ranges below cover all three runs, including the fixed-rate background-load
outlier. "Arrival" is the previous default, without pacing; "paced" includes
doubling.

| Display / build | Call interval p1–p99 (ms) | Call sd (ms) | Return sd (ms) | Mean latency (ms) |
|---|---|---|---|---|
| Fixed 144 Hz / arrival | 18.87–20.96 | 0.308–0.453 | 0.704–1.017 | 1.04–1.17 |
| Fixed 144 Hz / paced | 13.89–25.63 | 0.041–1.184 | 1.034–1.689 | 3.00–4.29 |
| Variable / arrival | 18.83–21.00 | 0.367–0.439 | 0.833–0.989 | 1.11–1.21 |
| Variable / paced | 19.944–20.045 | 0.046–0.050 | 0.641–0.830 | 2.99–3.68 |
| Variable / paced, doubling disabled control | 19.944–20.334 | 0.045–0.051 | 0.578–0.792 | 3.13–3.61 |

Variable-refresh paced return intervals average 19.954–19.955 ms; their
p1–p99 envelope is 16.721–23.018 ms. They cluster near the PAL period rather
than a 13.89/20.83 ms two/three-refresh grid. Arrival-mode returns also
average near 19.95 ms, and historical fixed-rate returns were not locked to
that grid either. These are CPU-side `flushBuffer` + `glFinish` returns,
not scanout timestamps: NSOpenGL cannot establish whether the panel follows
the paced cadence. Adaptive-Sync requirements are described by
[Apple](https://support.apple.com/en-us/102144).

All retained Variable-refresh runs have zero late (>1.5 PAL frames) or dropped
frames. Pacing tightens call timing and reduces return jitter here, at the
cost of about 2 ms latency. Doubling adds one repeat per new frame but has
no demonstrated benefit in these measurements: return jitter is slightly
higher than the no-doubling control, with overlapping latency ranges. Panel
low-framerate compensation and actual motion smoothness remain unmeasured.

Display rate selects doubling, not emulation speed:
`opengl_pacing_schedule()` uses `vsync_get_refresh_frequency()` (the machine
rate, supplied by its caller) and completed-frame timestamps. `vsync_set_machine_parameter()` and
`vsync_do_end_of_line()` in `src/vsync.c` keep emulated cycles and audio
timing independent of the display. Completed-frame rates are
50.113–50.114 Hz in the fixed-rate data and 50.113–50.114 Hz with Variable
refresh, with the same 48 kHz CoreAudio configuration. The status-bar FPS
and audible output were not independently captured.

Native GPU pixel/lifetime tests and the plain-C scheduler simulation run with
`SDKROOT="$(xcrun --show-sdk-path)" make -C vice/src/arch/gtk3/tests OUT="$(tmx artifact path evidence metal-tests)" metal`.
The `check` target runs the off-platform simulation, DX/GL expected-diff check
and real-time analyzer regressions, plus the `threads` target's two-canvas
worker-replacement regression after configuring the GTK3 build.
`python3 tools/gsync-feature-test.py` checks video resources and saved settings
without a window; `--visual` guides on-screen shader, pacing and VRR checks.
`make render-check` (macOS, no window) runs the tests' `crt` target below:
the renderer and its CRT pipelines, from shader source and from the packaged
library, draw offscreen and are read back.
`make render-check-window` needs an unlocked console and opens short emulator
windows (`X64SC=` selects another fork binary such as an app bundle's
`Contents/Resources/bin/x64sc`) and
checks from logs, present statistics and `scrsh` shader captures that Metal
initialises and presents every frame in the emulator, the GPU CRT shader
captures and changes with its parameters, frame pacing waits for targets and
forced doubling repeats frames. Neither sees the display's scanout or VRR
behaviour.
`make sanitize-test` builds a headless clang ASan+UBSan x64sc under
`vice/out/sanitize` and runs C64 suites of VICE's testprogs testbench (r46514)
against it, comparing results with the testbench's upstream r45942 x64sc results.
A fork build compiled with
`CFLAGS=-DVICE_RENDERER_TEST OBJCFLAGS=-DVICE_RENDERER_TEST` supports
`bun vice/src/arch/gtk3/tests/metal_fallback.ts <binary> <installed-data>`:
each injected initialization failure must select GL and pass exact RGBA
readback through the existing GL upload/draw functions.

---

## 2. x64 and x64sc: Ultimate 64 style CPU turbo

Files: `src/c64/c64turbo.c/.h` (shared: settings, registers, IEC slowdown,
snapshot), `src/c64/c64cpusc.c` + `src/mainc64cpu.c` (x64sc CPU core),
`src/c64/c64cpu.c` (x64 CPU core), `src/dma.c/.h`, `src/c64/c64.c`,
`src/c64/c64-snapshot.c`, `src/c64/Makefile.am`,
`src/arch/gtk3/uisettings.c`, `src/arch/gtk3/widgets/settings_cputurbo.c/.h`,
`src/arch/gtk3/widgets/Makefile.am`, status bar: `src/arch/gtk3/uistatusbar.c/.h`,
`src/arch/gtk3/widgets/statusbarspeedwidget.c`,
`src/arch/gtk3/widgets/statusbarledwidget.c/.h`, `src/arch/gtk3/c64ui.c`,
`src/arch/gtk3/c64scui.c`

**Why:** to run software with only the CPU faster, as the Ultimate 64 does,
while staying as compatible as possible. Warp mode speeds up the whole
machine, so video, timers and sound speed up with it. This turbo speeds up
only the 6510. It is in both C64 emulators: x64sc for accuracy, x64 for
testing that doesn't need cycle-exact timing (x64 is about 30 % faster at
1 MHz; at high turbo speeds the two are about as fast, because most of the
time then goes into the CPU).

**What:**

- CPU speeds of 1-48 MHz, using the U64 speed table
  (1, 2, 3, 4, 5, 6, 8, 10, 12, 14, 16, 20, 24, 32, 40, 48 MHz).
- `maincpu_clk` still counts 1 MHz system cycles, so VIC-II, CIA, SID and
  drives keep their timing. Only the CPU's cycles are divided:
  - **x64sc:** an integer divisor in the per-cycle `CLK_INC`
    (`c64cpusc.c`). IRQ/NMI delays are counted in CPU cycles. Cycle exact.
  - **x64:** the x64 core adds an instruction's cycles in steps (`CLK_ADD`),
    so `c64cpu.c` accumulates them as CPU cycles and advances the system
    clock once per `TurboSpeed` of them (the same idea as the C128's 2 MHz
    mode). `REWIND_FETCH_OPCODE` (ROM traps, JAM) goes through the same
    accumulator. Not cycle exact: interrupts can be taken a couple of system
    cycles late.
- **I/O stays at 1 MHz:** an access to `$D000-$D7FF` or `$DC00-$DFFF` (when
  mapped in) waits for the next system cycle (x64sc: with BA high) and takes
  a whole system cycle, as on the U64. Colour RAM and cartridge ROM run at
  full speed.
- **Registers** (handled in the CPU's I/O path rather than in the VIC-II
  code, which is shared with xscpu64 and x128):
  - `$D031` speed index (bits 0-3), bit 7 = badlines off
  - `$D030` bit 0 = turbo on (enable-bit mode; reads back `$FE | on`)
  - `$D07A` / `$D07B` = normal speed / turbo (SuperCPU compatible)
- **Badlines off** option: the CPU keeps running while the VIC-II fetches
  (about 7 % faster). x64sc ignores BA; x64 skips the VIC-II's cycle
  stealing (`dma_maincpu_steal_disabled` in `dma.c`).
- **IEC slowdown** (a VICE-only heuristic, on by default): IEC bus activity
  drops the CPU to 1 MHz for 1000 cycles. Without it, KERNAL and
  JiffyDOS loads hang at high speeds, because their timing loops are
  CPU-timed. What counts as activity: a write to `$DD00` or `$DD02` that
  changes ATN, CLK or DATA out (bits 3-5), a read of `$DD00` that sees
  CLK or DATA in (bits 6-7) change since the last read, and any `$DD01`
  access (parallel cables). Switching the VIC-II bank through `$DD00`
  (read, change bits 0-1, write back) keeps the turbo speed while the bus is
  quiet (since 2026-12-05; before, every `$DD00` access slowed down). Once
  slowed down, other `$DD00` accesses keep it at 1 MHz for up to 20000
  cycles (about a frame) after the last line change, so a fast loader that
  reads the same bits for a while (a run of `$00` bytes) doesn't speed up in
  the middle of a block, but a loop that switches banks all the time can't
  hold the CPU at 1 MHz for ever. Measured at 48 MHz (x64 and x64sc, a loop
  counting passes per frame): read `$DD00` 3 -> 14, switch the bank 2 -> 9
  (the same as with the slowdown off), toggle CLK or ATN stays 2 (1 MHz);
  KERNAL, JiffyDOS and trap loads still work.
- Snapshot module `C64TURBO` (optional when reading, so older snapshots
  still load).

**Settings:** Settings > Machine > CPU turbo (x64 and x64sc, GTK3 only; no
SDL menu). Resources and options:

| Resource           | Option                                   | Meaning                                            |
|--------------------|------------------------------------------|----------------------------------------------------|
| `TurboMode`        | `-turbomode <0-3>`                       | 0 off, 1 manual, 2 U64 registers (`$D031`), 3 enable bit (`$D030`) |
| `TurboSpeed`       | `-turbospeed <MHz>`                      | speed in manual mode (default 4)                   |
| `TurboBadlines`    | `-turbobadlines` / `+turbobadlines`      | keep badline timing (default on)                   |
| `TurboIECSlowdown` | `-turboiecslowdown` / `+turboiecslowdown`| 1 MHz after IEC access (default on)                |

**Status bar** (x64 and x64sc): a **Turbo** tick box next to "CRT" switches
the turbo on and off. Off sets `TurboMode` to 0; on brings back the mode used
before (manual if there was none in this session). A **turbo:** LED next to
"warp:" is lit while the CPU actually runs faster than 1 MHz. It goes dark
during IEC transfers (IEC slowdown), when a program sets 1 MHz through the
registers, and in enable-bit mode until a program sets `$D030` bit 0; its
tooltip shows the speed or the reason. Clicking the LED opens Settings >
Machine > CPU turbo (like the drive LEDs' "Configure drives"); the LED
widget got a click callback for this (`statusbar_led_widget_set_click_callback()`,
clickable without toggling). Changes made in the settings dialog,
by a snapshot or from the monitor show up in both. The C64 UI init hands the
status bar a function (`c64turbo_get_state()`), so the other emulators get
neither widget.

Note: x64 isn't built by default; configure with `--enable-x64`.

Measured with a BASIC loop that counts iterations for 60 jiffies (the
results vary by about 1 % from run to run):

| Speed               | x64sc  | x64   |
|---------------------|--------|-------|
| off                 | 110-111 | 110-111 |
| 4 MHz               | 443    | 448   |
| 20 MHz (registers)  | 2304-2341 | 2319 |
| 48 MHz              | 5508-5594 | 5577 |
| 48 MHz, badlines off| 5886   | 5893  |

KERNAL (true drive), JiffyDOS and virtual-device (trap) loads work at
48 MHz with the IEC slowdown on in both emulators. Without it they fail
(a hang or ?DEVICE NOT PRESENT).
Not tested yet: other fastloaders and tape turbos. The read-back values of
the upper bits of `$D030` and of bits 4-6 of `$D031` are guesses.

---

## 3. C64: Ultimate Command Interface (UCI) emulation, for netsid

Files: `src/c64/cart/ultimate_uci.c/.h`, `src/c64/cart/c64carthooks.c`,
`src/c64/cart/Makefile.am`, `src/cartridge.h`, `src/sound.c`, `src/socket.c`,
settings page: `src/arch/gtk3/widgets/settings_ultimateuci.c/.h`,
`src/arch/gtk3/uisettings.c`, `src/arch/gtk3/widgets/Makefile.am`

**Why:** to run netsid, and other software that uses the 1541 Ultimate-II /
Ultimate 64 command interface, in VICE.

**What:**

- An I/O-only device at `$DF1C-$DF1F` (like the RTC or Digimax cartridges),
  modelled on Ultimate firmware v3.15a:
  - DOS target with an in-memory file system
  - network target with real TCP sockets on the host
  - control target (`GET_HWINFO`, `LOAD_CONFIG`)
- Resources: `UltimateUCI`, `UltimateUCILoadConfig`, `UltimateUCITempFS`,
  `UltimateUCIMAC` (default `02:55:43:49:00:01`), `UltimateUCIProduct`
  (default `Ultimate 64 Elite`). Options: `-uci` / `+uci`, `-ucimac`,
  `-uciproduct`, ...
- **Settings page:** Settings > Cartridges > Ultimate Command Interface
  (x64, x64sc, x128, xscpu64): the on/off box, product name, MAC and IP
  address (applied on Enter; an invalid address is refused and the old one
  comes back), the firmware detail switches and the socket read wait. The
  options are greyed out while the interface is off.
- `sound.c`: in warp mode, samples keep going to a file sound device (wav)
  and to the recording device, so a netsid capture made in warp mode is
  complete. Normally VICE drops sound in warp.
- Network target closer to the firmware:
  - UDP sockets (`OPEN_UDP`): one WRITE sends one datagram, one READ returns
    one; a too-long datagram is cut ("04,DATAGRAM TRUNCATED"), an empty one
    reads as 0 bytes (`-uciemptyclose`: closes the socket, as in 3.15a)
  - `READ_SOCKET` with nothing waiting stays busy up to 40 ms like the
    firmware's receive timeout, counted in C64 cycles and ended early by an
    arriving packet (`-ucireadwait <ms>`, 0 = answer at once)
  - the firmware's errno values (lwIP through newlib): refused connect 104,
    no answer 113, a broken TCP connection reports its error to the next
    READ/WRITE and then 128 (ENOTCONN), a bad handle 9
  - `-uciip ip[/netmask[/gateway]]`, `SET_IPADDR`; the address outlives a
    C64 reset, as on the Ultimate
- `socket.c`: a failed connect keeps its error code (`closesocket()` cleared
  it on Windows), and name lookups start the network first (on Windows
  `gethostbyname` failed until some socket had been opened).

---

## 4. reSIDfp: no `std::call_once`

Files: `src/lib/libresidfp/src/FilterModelConfig6581.cpp`,
`FilterModelConfig8580.cpp`

**Why:** on MinGW, `std::call_once` calls through a null pointer in
profile-instrumented (PGO) builds, so the PGO+LTO build crashed on startup.

**What:** `getInstance()` uses a function-local static instead. C++11
guarantees that it is initialised once and thread safely, so behaviour is
unchanged.

With LTO+PGO, warp speed was 13-24 % higher than a plain `-O3` build
(Karateka +13 %, a SID album +18 %, the 48 MHz turbo +24 %).

---

## 5. CMake / Visual Studio (MSVC + vcpkg) build

Files: `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `build/msvc/`,
`.gitignore`, `src/arch/headless/videoarch.h`

**Why:** so VICE can be built, debugged and edited in Visual Studio. The
autotools build stays the main build.

**What:** a CMake build for x64, x64sc, x128 and xscpu64 with the SDL2 or
headless UI. vcpkg provides the dependencies, and every download is pinned
by hash. `src/arch/headless/videoarch.h` no longer has an empty struct
(that's a GCC extension that MSVC rejects). See `vice/build/msvc/README.md`
for requirements, presets and options.

---

## 6. reSIDfp: mismatched filter capacitors C1/C2

Files: `src/lib/libresidfp/src/Integrator.h`, `Integrator6581.cpp`,
`Integrator8580.cpp`, `Filter.h`, `Filter6581.h`, `Filter8580.h`, `SID.cpp/.h`,
`src/sid/residfp.cc/.h`, `src/sid/sid-resources.c`,
`src/sid/sid-cmdline-options.c`, `src/sid/sid.h`,
`src/arch/gtk3/widgets/sidsoundwidget.c`, `src/arch/gtk3/widgets/mixerwidget.c`,
`src/arch/gtk3/widgets/vsidmixerwidget.c`

**Why:** the SID filter integrates on two external capacitor pairs: C1
(CAP1A/B, lowpass integrator) and C2 (CAP2A/B, bandpass integrator). The
datasheet assumes a matched pair, but Commodore fitted 10 % ceramics (470 pF on
6581 boards, 22 nF on 8580 boards), so real boards differ. Both reSID and
reSIDfp used one value for both capacitors.

**What:**

- Each reSIDfp integrator has its own capacitor value: the charge it adds per
  cycle is scaled by 1/C (`Integrator::setCapacitor`, `charge()`).
  `SID::setFilterCapacitors(c1, c2)` sets both, for the 6581 and the 8580.
- In the linear model the cutoff goes with 1/sqrt(C1*C2) and Q with
  sqrt(C2/C1). With 10 % parts: up to about ±10 % cutoff (both caps off the
  same way) and ±10 % Q (opposite ways).
- **Live:** a change only bumps a counter; each chip picks the new values up
  before its next sound buffer. No SID re-init, so it can be changed while a
  tune plays.
- Resources `SidResidFilterC1`, `SidResidFilterC2`: deviation from nominal in
  0.1 % (-200..200 = ±20 %), for all reSIDfp chips. Options `-residfilterc1`,
  `-residfilterc2`.
- GTK3: Settings > Audio > SID, block "ReSIDfp filter capacitors C1/C2": a
  slider and an exact value per cap, a reset button, and presets **Random
  board** (two 10 % parts, normal distribution with the tolerance at 2 sigma),
  **Most resonance** (C1 -10 %, C2 +10 %), **Least resonance** and **Matched
  pair**.
- The mixer under the emulated screen (status bar) has C1 and C2 sliders too,
  shown when reSIDfp is the engine; its Reset button sets a matched pair.
- VSID's main window has a full SID panel in place of its three-slider mixer:
  engine and model, filter on/off, every filter slider of the current engine
  and model (reSID passband/gain/bias; reSIDfp curve, range, combined
  waveforms, old 2200 pF caps), C1 and C2 with the four presets, and "Reset
  sliders to defaults". It rebuilds itself when the engine or model changes.
- **6581 DAC kink:** the 6581 cutoff DAC is an R-2R ladder with a 2R/R ratio
  of 2.20 (not 2.00) and no termination, so the cutoff drops at the FC bit
  carries (255/256, 511/512, 1023/1024). Resource `SidResid6581DacRatio`
  (x1000, 1900..2600, default 2200; option `-resid6581dacratio`), applied
  live, with a "DAC kink (2R/R)" slider on the VSID panel, on the
  Settings > Audio > SID page (reSIDfp 6581 block) and in the status-bar
  mixer (reSIDfp, 6581 only; Reset sets 2.200). Measured at FC
  1016 -> 1024 (filter curve 0.25): 2.00 smooth (+1.7 %), 2.20 -12 %,
  2.40 -24 %. Library: `Dac::kinkedDac(..., ratio2R)`,
  `FilterModelConfig6581::setDacRatio`, `SID::setFilter6581DacRatio`; the
  SID filter parameters are now initialised (`new Params()`).
- **6581 snake resistor:** the long "snake" transistor beside each integrator's
  cutoff transistor (W/L 1/115, about 0.9 MOhm) carries the current when the
  cutoff transistor is nearly off, so it sets the floor of the cutoff curve.
  Resource `SidResid6581Snake` (W/L scale x1000, 250..4000, default 1000;
  option `-resid6581snake`), per chip, applied live; "Snake resistor" slider
  on the VSID panel. Measured (default curve): x0.5 / x1 / x2 / x4 give
  181 / 322 / 600 / 1113 Hz at FC 0 and 16.1 / 16.2 / 16.4 / 16.8 kHz at
  FC 1920. Library: `Integrator6581::setSnakeScale`,
  `SID::setFilter6581SnakeScale`.
- **Snake current without integer steps** (2026-12-01): the snake current
  factor (`getNormalizedCurrentFactor<13>`) was only ~18-19 and truncated to
  an integer, so the snake current moved in ~5 % steps; FilterRange (which
  sets uCox) and the snake scale changed the sound in jumps (18 -> 19
  exactly between FilterRange 459 and 460: 0.109 dB on the filter test's
  cutoff steps against 0.015 per 2 units elsewhere). Now the factor is taken
  at 2^19 (below 65536 even at uCox 40, 330 pF caps and snake x10) with a
  64-bit product, shifted back by 6 (`Integrator6581::solve`). Measured on
  the filter test: the change per FilterRange unit is even (+0.004 to
  +0.006 dB), and known changes are recovered to 0.1 unit; warp speed
  unchanged (16.2x vs 16.3x). The sound at a given setting moves by up to one
  old step, so fitted profiles are within that of their old values.
- **Resonance strength** (both models): the resonance ladder gain (1/Q) is
  divided by it. Resource `SidResidResonanceStrength` (x1000, 250..4000,
  default 1000; option `-residresonancestrength`). Measured: 8580 Q scales
  exactly (x0.5 / x2: 2.58 -> 1.28 / 5.05 at resonance 15); 6581 Q x1.33 at
  resonance 10 for x2, no effect at resonance 15 (the 6581 ladder gain is
  zero there).
- **6581 op-amp gain**: the measured op-amp curve is made steeper or flatter
  around its working point (4.54 V; end points kept). The 6581's low op-amp
  gain makes the integrators lossy and limits Q (about 1.75 at resonance 15).
  Resource `SidResid6581OpampGain` (x1000, 500..2500, default 1000; option
  `-resid6581opampgain`). Measured at resonance 15: x1.5 / x2 give Q 2.24 /
  2.49 and a peak about 4 dB higher, but the cutoff also roughly doubles at
  x2; above about x2.5 the peak drops again.
- Both rebuild tables shared by all chips of a model (about 50 ms), so VICE
  applies them on the sound side once the value has been still for 0.2 s.
  Library: `FilterModelConfig6581/8580::setResonanceStrength`,
  `FilterModelConfig6581::setOpampGain` (with `buildOpampRev` split out of
  the base constructor), `SID::setFilterResonanceStrength`,
  `SID::setFilter6581OpampGain`. Sliders for the snake, resonance strength
  and op-amp gain on the VSID panel, on Settings > Audio > SID (6581 block:
  snake, op-amp gain; both models: resonance strength) and in the status-bar
  mixer (reSIDfp only; the 6581 ones only with a 6581).
- **6581 resonance Q**: scales Q at every resonance value, 15 and 0
  included, without moving the cutoff. The Vhp->Vbp integrator runs 1/q as
  fast and the Vbp->Vlp one q times as fast; the cutoff follows the product
  of the two rates, Q their ratio (in the linear model Q ~ sqrt(C2/C1)/k).
  This is what a C2 > C1 cap mismatch does, but as a property of the chip
  model, so fits to a real chip don't have to push the board caps to
  unrealistic values. Resonance strength can't do it on the 6581: its ladder
  gain is zero at resonance 15, and it also raises the bandpass peak.
  Resource `SidResid6581ResonanceQ` (x1000, 500..2000, default 1000; option
  `-resid6581resonanceq`), per chip and live like the caps. Library:
  `Filter6581::setResonanceQ`, `SID::setFilter6581ResonanceQ` (the
  integrator capacitor clamp is widened to x0.25..x4 so caps and Q combine).
  Sliders on the VSID panel, Settings > Audio > SID and the status-bar mixer.
  Checked against three recordings of a real 6581R4 (one tune at resonance
  15, one at 0): matched caps with Q x1.106 score the same as the fitted
  C1 -10 % / C2 +10 % (3.627 vs 3.628, every tune within 0.001), and a refit
  with the caps held at 0 % found nothing better.
- **6581 wave offset**: the zero level of the 6581 waveform DAC, as a raw
  12 bit DAC input (reSIDfp default 0x380 = 896). It sets the DC level of
  the voices going into the filter and mixer, so it moves the filter
  working point (its distortion) and the level of volume register writes
  (digis, clicks). reSIDfp had `setOffset6581(0..1)` (0x380..0x580, "TODO
  determine a reasonable range") but VICE never called it. Resource
  `SidResid6581WaveOffset` (384..1792, default 896; option
  `-resid6581waveoffset`), per chip and live; `SID::setOffset6581Value`
  rebuilds the waveform DAC table only when the value changes. Sliders on
  the VSID panel, Settings > Audio > SID and the status-bar mixer; saved
  in own filter settings.
- **6581 summer spread** (distortion with several voices in the filter):
  the filter's input op-amp (the summer) has one input transistor per
  input (each filtered voice, the lowpass and the resonance feedback), and
  each conducts about (Vddt - v_k)^2. reSIDfp's summer table treats them
  as one transistor fed the average input, but sum (b - v_k)^2 =
  n (b - avg)^2 + sum (v_k - avg)^2: the spread of the inputs is missing,
  and it grows with the number of different voices in the filter.
  `Filter::spreadSummerIndex` adds it back per sample (the effective input
  vi' with (b - vi')^2 = (b - avg)^2 + strength * spread / n, then the
  existing table). Resource `SidResid6581SummerSpread` (x1000, 0..2000,
  default 0 = the classic model, bit-identical; option
  `-resid6581summerspread`), per chip and live. Found with a 6581R4
  recording of Gloria (Mitch & Dane): all three voices through the
  bandpass at resonance 15, where the real chip got 2-4 dB quieter than
  reSIDfp at a high cutoff and louder at a low one; its one-voice lowpass
  part matched already. Without the spread the fit could only follow it
  by moving the wave offset to its limit (1784), which broke the tunes
  with fewer filtered voices.
- **6581 mixer spread** (mixed filter modes, 2026-12-08): the same
  correction for the audio mixer, whose table also treats its "on" inputs
  (unrouted voices and the selected filter outputs) as one transistor.
  Applied per sample when the mixer has two or more inputs
  (`Filter::spreadIndex`, shared with the summer spread). Resource
  `SidResid6581MixerSpread` (x1000, 0..2000, default 0 = bit-identical;
  option `-resid6581mixerspread`), per chip and live; sliders next to the
  summer spread; part of the chip profiles (a profile without it sets 0).
  Found with the fork's SID test program 18 (a sawtooth through LP, BP,
  HP and their mixes, on four real 6581s): the chips mix LP+BP, LP+HP and
  all three modes quieter than the model, and their all-modes notch is
  deeper (chip 13: 10.2 dB below the parts' power sum, the model 7.9).
  "6581R4AR 3488 grue map" was refitted with it (0.45, with voice range,
  summer spread and the cutoff map; warm tunes 2.839 -> 2.721 against
  "6581R4AR 3488 grue") and approved by ear. New profile "6581 1185 grue
  map" (chip 6) refitted the same way (mixer spread 1.0; warm tunes 2.289
  -> 2.095 against "6581 1185 grue", better on 17 of 18), also approved by
  ear; the other profiles keep 0 until they are refitted.
  2026-12-09: "6581R4AR 3488 grue map" polished against period doubling.
  The model sometimes dropped Wizball's lead an octave (a half-frequency
  undertone; reported for a 6581R3 4383 at
  https://locu64.github.io/wizball-4383-report/); real chips never show it
  in test program 17. A penalty for that undertone in the fit moved the
  snake, voice range, summer spread and knots a little: warm tunes 2.721
  -> 2.691 (better on 11 of 18), Wizball's undertone bursts weaker (-20
  -> -35 dB re the lead at 11-13 s; the one at 5 s -26 -> -30, the real
  chip -60), approved by ear.
- **6581 voice range**: the swing of the voice signals at the filter
  summer and the mixer, as a multiple of reSIDfp's 1.5 V (its source says
  "FIXME should theoretically be ~3,571V"). Resource
  `SidResid6581VoiceRange` (x1000, 500..3000, default 1000; option
  `-resid6581voicerange`), shared by all chips, live (per sample, no
  tables); voice voltages are now clamped to the op-amp range so a large
  swing clips instead of wrapping around the tables. The fits want less,
  not more: x0.79. Both new settings have sliders on the VSID panel and
  Settings > Audio > SID, and are saved in own filter settings and set by
  the profiles.
- **6581 cutoff curve shape, with a graph**: nine knots that move the
  cutoff DAC voltage at FC 0, 256, ..., 1792, 2047 (linear in between, in
  mV; positive raises the cutoff there), on top of the model's curve, so
  a chip whose curve has a different shape (not just a shifted or
  stretched one) can be matched. Resources `SidResid6581CurveK0..K8`
  (-1000..1000, default 0; options `-resid6581curvek0..k8`), per chip and
  live, saved in own filter settings. Library: `Filter6581::setCurveShape`
  adds the offsets inside `FilterModelConfig6581::getDAC` (clamped below
  Vddt), so DAC ratio and curve changes keep them. The graph (VSID panel and
  Settings > Audio > SID, 6581 only) plots cutoff against FC for the
  playing chip, with and without the shape, and the knots can be dragged
  (double click = 0, "Flat" = all 0). The cutoff comes from
  `Filter6581::estimateCutoffs`: copies of the integrators get a full-level
  step at resonance 15 and the first half period of the bandpass ringing
  is timed. That matches a full-level noise measurement of the cutoff within
  about 15 %; low in the curve the 6581 cutoff also depends on the signal
  level (the ringing slows down as it decays). It is computed on the sound
  thread, 8 points per buffer, so playback is never held up for long.
  The graph also shows the reSIDfp default curve as a fixed grey line,
  and samples both sides of every cutoff DAC carry (FC 255/256, 511/512,
  ...) so the DAC kink steps show.
  The mixer under the screen doesn't get the graph (no room).
- **Slider guide**: [reSIDfp-6581-filter-guide.html](reSIDfp-6581-filter-guide.html)
  shows, with measured curves, which 6581 slider moves which part of the
  cutoff curve (snake = floor, range = everything, curve = where it opens,
  op-amp = the middle, DAC kink = the steps, knots = one spot) and why,
  which sliders leave the curve alone, and a tuning order.
- **Own filter settings** ("My settings" on the VSID panel, "My filter
  settings" on Settings > Audio > SID): save every filter value (reSID and
  reSIDfp sliders, C1/C2, DAC ratio, snake, resonance strength, op-amp gain,
  resonance Q, wave offset, curve shape, combined waveforms, old caps, filter on/off; not the engine or
  model) under a name, load it by choosing it from the list, delete it. A
  value missing from a saved setting (saved before that slider existed) is
  set to its default on loading, so a setting always sounds the same. Both places share
  one list, stored in `sidfilter-presets.txt` in the VICE configuration
  directory, one line per preset (`widgets/sidfilterpresets.c`).
- **6581 chip profiles** (Settings > Audio > SID, "ReSIDfp 6581 profile",
  and the VSID panel, "6581 profile", with reSIDfp and a 6581; one shared
  list in `widgets/sidfilterpresets.c`):
  upstream's list of 58 composer names, each of which only set the filter
  range, is replaced by full profiles: **reSIDfp default**, **6581R3**
  (fitted to F1 Simulator, Lightforce and Shades; snake resistor set by ear
  to x0.50), **6581R3 Spijkerhoek** (fitted to a 6581R1 recording of Edwin
  van Santen's Spijkerhoek alone: score 2.17 against 2.30 for 6581R3 and
  2.64 for the defaults), **6581R3 (5 tunes)** (all five 6581R1 recordings:
  F1 Simulator, Lightforce, Shades, Spijkerhoek and Martin Galway's Wizball
  #4; mean 2.76 against 3.02 for 6581R3 and 3.08 for the defaults; voice
  range x1.95, snake x2.31), **6581R3 Wizball** (Wizball alone: 3.47
  against 4.62; one voice through all three filter outputs at resonance 15.
  The recording plays 2.6 % slower than the HVSC rip at the same pitch, so
  the fit tools now find large tempo differences and stretch the
  recording's spectrogram, not its audio), **6581R4 Barbarian** (Richard
  Joseph's Barbarian #3: 2.57 against 2.85 for 6581R4; its recording's
  tempo wanders, so a tempo-mode alignment is judged on the scored first
  50 s), **6581R4** (fitted to Hard Track, Dune's K Remix
  and BMX Kidz #4), **6581R4 Hard Track** and **6581R4 Distorted**
  (a filter driven hard: Anal'ogue and Ode to C64 by Jeff, Gloria by Mitch &
  Dane; summer spread 0.73, voice range x0.79: score 2.57 against 2.90 for
  the best fit without the two new settings and 3.16 for 6581R4. On Hard
  Track, Dune and BMX the spread doesn't help, so it is a profile of its
  own, not a new 6581R4). A profile sets every reSIDfp 6581 filter
  value (curve, range, DAC kink, snake, op-amp gain, resonance Q and
  strength, wave offset, combined waveforms, C1/C2, curve knots); values it
  doesn't name go to their defaults. Not the 8580 or reSID values. The
  sliders on the page follow the chosen profile. Why: the old list was too
  long to be usable and ignored every newer tunable.
- **6581R4AR chip 13** chip profile (2026-12-03, branch
  `residfp-6581-model`): a real MOS 6581R4AR 3488 recorded on an Ultimate
  64, fitted to the frame-exact filter test, a loud resonance test and Hard
  Track and Gloria recorded on that chip, all together. It uses the new
  process settings (cutoff DAC span x1.75, op-amp load, FilterRange 700 with
  the snake compensating) and turns off the waveform DAC saturation. Filter
  test 5.50 -> 2.30 dB; whole songs on nine real 6581R4 recordings of other
  chips 5.77 -> 4.23 dB (defaults -> this profile). Write-up:
  http://voidhole.com/~grue/sidtest/model.html. Profiles now also set the
  newer 6581 values (DAC slope, Vth offset, op-amp load, volume divisor,
  output stage, voice DC, summer shift, DAC saturation), and "My settings"
  presets store them.
- **6581 0784 chip 18** chip profile (2026-12-03, branch
  `residfp-chip18-0784`): a real MOS 6581 0784 (Korea), recorded by
  Trurl with the released test disk on a C64 board 250407 rev C.
  A very dark chip (cutoff ~260 Hz up to FC ~600, 2 kHz at FC ~1150, ~19 kHz
  at the top; the profile tops out near 16 kHz); the same chip as Antti
  Lankila's 2008 "6581 0784" cutoff curve, which the recording follows closely. Built on the 1983-85 chips' shared
  circuit, Vth +200 mV, FilterRange 700 with the snake compensating (a low
  FilterRange made it dark too, but capped the cutoff at ~8 kHz), no
  waveform DAC saturation. Filter test 8.96 -> 1.91 dB; the chip's real
  Alien (Paul Clansey), not used in the fit, 9.68 -> 5.52 dB (defaults ->
  this profile).
- **Every analysed 6581 is a built-in profile** (2026-12-03, branch
  `sid-profile-import`), named "type date-code submitter" so chips are easy
  to tell apart: 6581 1283, 2383, 3284, 3384, 3484, 1185, 2185 grue,
  6581R3 4885 and 0686 grue, 6581 0586 Rixa, 6581R3 4885 Rixa (chip 21,
  Rixa's C128, added 2026-12-04: filter test 6.49 -> 1.99 dB), each fitted to the frame-exact
  filter test recorded on that chip (filter test about 4-10 -> 1.8-3.4 dB;
  for grue's chips also six tunes recorded on the chip, not used in the
  fit, about 3.7-7.0 -> 2.3-3.2 dB, defaults -> profile). "6581R4AR chip 13"
  is now "6581R4AR 3488 grue" and "6581 0784 chip 18" is "6581 0784 Trurl"
  (same values). Faulty chips (1, 7, 8), the SID replacements and the
  8580s have no profile.
- **6581R4AR 3488 grue (dead)** chip profile (2026-12-03, branch
  `residfp-dead-r4ar`): grue's own 6581R4AR, long dead. grue recorded it
  in 2008 and Antti Lankila analysed the recording into a cutoff curve
  (reSID-fp fc-curves `grue/6581r4ar.txt`); the profile is fitted to that
  curve, with VICE measured the same way (white noise through the low-pass
  and the high-pass, where the two cross). That measurement gives Antti's
  numbers on Trurl's 0784 (chip 18, recorded by Trurl), so the curve is used
  as it is.
  Only the cutoff exists, so everything else is chip 13's (a 6581R4AR of
  the same week); FilterRange 412, Vth +121 mV, DAC slope x1.825 and the
  upper curve knots are fitted. Curve 1.54 -> 0.19 octaves RMS (chip 13 ->
  this); a dark chip, ~250-300 Hz up to FC ~700, 2 kHz at FC 1280, tops out
  near 15 kHz (the chip ~19 kHz). On real R4 recordings, none used in the
  fit, it is closer than chip 13 on most (Anal'ogue, maybe this very chip,
  3.80 -> 3.14; Hard Track, Ode to C64, BMX Kidz, Gloria too).
- **Cutoff-map refits as new profiles "... map"** (2026-12-07): "6581 1283
  grue map", "6581 2185 grue map", "6581R4AR 3488 grue map" and "6581 0586
  Rixa map", listed right after the profile they come from, which stays
  unchanged. Only the cutoff map is new (snake, curve knots; filter range
  on 1283 too), refitted to warm recordings of the one-run test (v10) at
  resonance 0 (where low-pass and high-pass noise cross) and at resonance
  15 (slow saw sweeps, low-pass and band-pass), so a map fitted at
  resonance 0 alone no longer breaks the resonant low-cutoff sounds of
  tunes such as Wizball and BMX Kidz. Warm tunes recorded on the chips (17,
  Dune left out), released -> map: 2185 2.673 -> 2.512 (BMX 1.84 -> 1.75,
  Hard Track 2.93 -> 2.24), 6581R4AR 3488 2.864 -> 2.786 (Wizball, Gloria and
  Hard Track still a little better with the released profile), 1283 2.511 ->
  2.456. The 0586 map is fitted to Rixa's v10 recording (cutoff error at
  resonance 0 0.17 -> 0.05 octaves); no tunes of that chip to check it on.
- **6581R4AR 5286 Trurl** chip profile (2026-12-10): chip 24, a MOS
  6581R4AR 5286 recorded by Trurl in a PAL C128 with SID TEST V11.
  Started from "6581R4AR 3488 grue map"; the cutoff map, voice range,
  summer spread and mixer spread fitted to the recording (fit error 0.30
  -> 0.136). That fit dropped Wizball #4's lead an octave in two bursts,
  which the test never showed, so it was polished with a penalty for the
  undertone in Wizball itself, against four real chips' recordings
  (-22 -> -46 dB re the lead, real chips -40..-44; test fit 0.136 ->
  0.139). No tunes recorded on the chip.
- **6581R4AR 4486 Trurl** chip profile (2026-12-10): chip 25, a MOS
  6581R4AR 4486 recorded by Trurl in a PAL C128 with SID TEST V11.
  Started from "6581R4AR 3488 grue map"; the cutoff map, the summer spread
  and the mixer spread fitted to the recording (fit error 0.50 -> 0.26,
  where the other chips' fits reach 0.10-0.14: the drive and band-pass
  rows stay furthest off). The highest cutoff floor of the R4ARs measured,
  then a slow rise. No tunes recorded on the chip; Wizball #4 renders
  without period doubling.
- **New profile "6581R4AR 3789 Trurl"** (2026-12-11; chip 26, a CSG
  6581R4AR 3789 14 119, HONG KONG HH342116, recorded by Trurl on a C64 with
  a DualSID board, SID TEST V12). The darkest working R4AR measured. The
  first profile checked against its own chip in V12's music-like part: the
  plain fit (error 0.27 -> 0.10) dropped lead notes an octave where the
  chip does not, so it was polished against the chip's own lead notes and
  Wizball #4 (now -42 dB or lower; fit 0.12 on the test). No tunes
  recorded on the chip. 17 profiles now.
- **Profiles "6581R4AR 3488 grue" and "6581R4AR 3488 grue (dead)" refitted**
  (2026-12-10, after v3.10-gsync-22). SID TEST V12's music-like part showed
  that the real chip 13 period-doubles itself: three lead notes drop an
  octave for 0.2-0.4 s (pulse width 81 %, cutoff near FC 320-360), while
  the chip stays clean in Wizball #4. "6581R4AR 3488 grue" is refitted to
  the chip's own undertone per lead note with Wizball kept clean (lead
  notes real / before / now -13 / -44 / -28, -26 / -40 / -26, -17 / -33 /
  -16 dB; Wizball's bursts at 5 s -36/-30 -> -60/-53, real -60). "(dead)"
  no longer drops Wizball's lead an octave (-17..-25 -> -46 dB or lower);
  its cutoff floor is higher for it (about 365 Hz at FC 0-512, the chip
  measured 215-270 Hz). Both approved by ear.
- **Filter windows: an "Experimental" section** (2026-12-10). The reSIDfp
  settings that no chip profile uses are in a closed "Experimental (no chip
  profile uses these)" section at the bottom of the filter windows (VSID,
  Settings > Audio > SID > Filter settings..., and the extra SIDs' editor):
  6581 filter curve (the curve knots replaced it), resonance strength,
  filter capacitors C1/C2 with their presets, and the old 2200 pF
  capacitors. The settings work as before. Also fixed: the VSID filter
  window had room for 12 sliders but 13 since "Mixer spread", so the C2
  slider was missing there.
- **Profile list cut from 29 to 16: one profile per measured chip**
  (2026-12-10, after v3.10-gsync-21). Retired: the eight profiles fitted
  to music alone before the test program existed (6581R3, 6581R3
  Spijkerhoek, 6581R3 (5 tunes), 6581R3 Wizball, 6581R4, 6581R4 Barbarian,
  6581R4 Hard Track, 6581R4 Distorted; "6581R4" also dropped Wizball #4's
  lead an octave), and the first fits of the five chips that have a later
  refit. Those refits lose the " map" suffix: "6581 1283 grue", "6581 1185
  grue", "6581 2185 grue", "6581 0586 Rixa" and "6581R4AR 3488 grue" are
  now what "... map" was in gsync-18..21. A saved profile name that is
  gone only clears the name shown; the filter settings themselves are
  saved separately and stay (so after an update, pick the
  profile again to get the refit). Every retired profile is still an XML file
  to import (sidtest page).
- **Fix: the 8580 filter curve setting (SidResid8580FilterCurve) did
  nothing** on a plain 8580 (2026-12-03): upstream's `residfp_init()` passed
  it to the 6581 filter for model 1, so only "8580 + digi boost" used it.
  The default (500 = the library's 0.5) sounds the same as before.
- **Import SID chip profiles** from files (2026-12-03, branch
  `sid-profile-import`), so a new profile can be published without a new
  release: an "Import..." button beside the 6581 profile list, on Settings >
  Audio > SID and on the VSID SID panel. A profile file is XML
  (`<vice-sid-profile level="1" release="...">` with `<name>`, optional
  `<chip>` and `<description>`, and one `<setting resource="..."
  value="..."/>` per value; settings it doesn't name go to their defaults,
  as with the built-in profiles). Imported files are kept in the user
  configuration folder, `sidprofiles/`, and listed after the built-in
  profiles as "(imported)"; delete the file to remove it. When the name is
  already in the list (an earlier import or a built-in profile), VICE asks:
  replace that profile (an imported one replaces a built-in one in its
  place until its file is deleted) or import it under another name (a free
  one is proposed).
  An **"Export..."** button saves the current 6581 filter settings as such a
  file (name, chip markings and description asked first; every profile
  setting is written, defaults too), so custom profiles can be shared; the
  file is read back with the same checks before it is written.
  **Compatibility:** each build has a profile level (`SID_PROFILE_LEVEL` in
  `sidprofilefile.h`; 1 = 3.10-gsync-16, 2 = 3.10-gsync-20, which added the
  mixer spread); a file that needs a higher level is
  refused with the release it needs, so an older VICE never plays a newer
  profile with a different sound. The level goes up whenever a profile
  setting is added or a setting's range, scale or sound changes. A file is
  also refused, as a whole and with nothing changed, if it names a setting
  that is not a profile setting or that this build lacks, has a value that
  is not a whole number, names a setting twice, or has a value the setting
  doesn't accept (the old values are put back). Files in the folder are
  checked the same way every time the list is built.
- New resource **SidResid6581DacSaturation** (`-resid6581dacsaturation
  0|1`, default 1 = reSIDfp): the 6581 waveform DAC's saturation cubic,
  which adds a second harmonic of about -28 dB to every waveform at every
  level. The real 6581R4AR has none; off sounds right by ear and scores the
  same or better. Live. (The fit tools' `RESIDFP_EXP_NOSAT=1` still forces
  it off.)
- VSID: the SID panel scrolls, and the window is made lower and moved up when
  it opens taller than the screen's work area (it didn't fit on a laptop).
- VSID: the player column (tune info, controls, SID panel) and the STIL /
  playlist side are split by a divider that can be dragged, so the sliders
  and the curve graph can be made wider. The width is kept in the new
  resource `VSIDPlayerWidth` (pixels, 0 = natural width; saved with the
  other settings); without a saved width the column opens 100 px wider than
  its natural width, and the window grows by the same amount.

**Measured** (voice 3 white noise through the lowpass at resonance 15,
recorded to wav, 2-pole fit of the spectrum; repeat runs agree within 0.2 %):

| Setting                | 8580 f0 | 8580 Q | 6581 f0 loud | 6581 Q loud | 6581 f0 quiet | 6581 Q quiet |
|------------------------|---------|--------|--------------|-------------|---------------|--------------|
| matched (nominal)      | 3817 Hz | 2.36   | 2026 Hz      | 1.99        | 1268 Hz       | 2.17         |
| both +10 %             | x0.905  | x1.02  | x0.924       | x1.05       | x0.919        | x1.09        |
| C1 -10 %, C2 +10 %     | x1.012  | x1.11  | x0.984       | x1.05       | x1.008        | x1.02        |
| C1 +10 %, C2 -10 %     | x0.997  | x0.90  | x1.025       | x0.98       | x1.004        | x0.96        |

(6581: FC 450; "loud" is sustain 15, "quiet" sustain 3.)

The 8580 follows the linear model (cutoff x0.909, Q x1.105 / x0.905). On the
6581 the cutoff follows C1*C2 too, but the resonance doesn't separate cleanly:
the 6581's response shape depends on the cutoff frequency and the signal level
(the 2-pole fit is only an approximation for it), so even matched caps change
the fitted Q, and the mismatch's own effect on Q is smaller, about ±2-4 %
instead of ±10 %. A change while playing gave the same result as a fresh start,
with no gap or click in the output.

The settings apply to every reSIDfp chip (multi-SID setups share them); reSID
is unchanged.

---

## 7. VSID: export tunes to MP3, FLAC, Ogg Vorbis or WAV

Files: `src/arch/gtk3/vsidexport.c/.h` (new), `src/arch/gtk3/Makefile.am`,
`src/arch/gtk3/widgets/vsidmixerwidget.c/.h`,
`src/arch/gtk3/widgets/vsidmainwidget.c`, `src/sound.c/.h`

**Why:** to save tunes as audio files from VSID, with the fork's SID and
filter settings. VSID's sound recording menu entries were disabled
(`#if 0` in `uivsidmenu.c`), and the build had no MP3 encoder.

**What:**

- "Export tune..." button on the VSID SID panel opens a dialog: file name
  (the format follows the extension), format (MP3 128 kbit/s, FLAC, Ogg
  Vorbis, WAV), current subtune or all of them (`name-01.mp3`, ...), length
  from the HVSC song length database or a fixed time, fade-out, and fast
  export (warp: silent, much faster than real time). A progress bar and a
  Cancel button; closing the dialog lets the export finish.
- `sound.c`: a recording limit, `sound_record_limit(seconds, fade)`: the
  recording stops after exactly that many samples, and the last part is
  faded out (on a copy, so only the file fades). The export restarts each
  subtune, records it through the normal recording device
  (`SoundRecordDeviceName/Arg`), and moves on when the limit is reached.
- The panel gets the export function through
  `vsid_mixer_widget_set_export_handler()`, set by `vsidmainwidget.c`,
  because the panel's code is also linked into the other emulators, which
  have no PSID player.
- **Build:** MP3 needs LAME. On MSYS2: `pacman -S mingw-w64-x86_64-lame`,
  then configure with `--with-lame --with-static-lame --with-flac
  --with-vorbis` (`--with-static-lame` links LAME at build time instead of
  loading it at run time; `libmp3lame-0.dll` is copied into the release).
- **Release build** (Windows, from v3.10-gsync-7): MSYS2 packages as in
  upstream's GitHub workflow (`curl`, `giflib`, `mpg123`, `libpcap`, `lame`,
  `flac`, `libvorbis`, `glew`, `gtk3`, ...), then
  `configure --enable-gtk3ui --enable-x64 --disable-html-docs --disable-arch
  --with-lame --with-static-lame --with-flac --with-vorbis --with-libcurl
  --enable-midi --enable-ethernet --with-gif --with-mpg123 --with-fastsid`.
  MIDI, ethernet (TFE/RR-Net), web links (libcurl), GIF screenshots, MP3
  decoding and FastSID were missing up to v3.10-gsync-6. Ethernet loads
  `wpcap.dll` only when used, so VICE starts without Npcap. Still left out:
  PortAudio sound input, Catweasel, ParSID, libieee1284, HTML docs.

---

## 8. GTK3: larger settings dialog with scrolling pages

File: `src/arch/gtk3/uisettings.c`

**Why:** the SID settings pages (filter tunables, curve graph) did not fit in
the fixed ~920x560 settings dialog.

**What:** the dialog opens at up to 1280x960, limited to the screen's work
area; each page is in a scrolled window, so a page taller than the dialog
scrolls instead of pushing the dialog off the screen. A resized dialog
reopens at that size until VICE exits. The old size is the minimum (smaller
on small screens).

---

## 9. Windows: WASAPI sound driver

Files: `src/arch/shared/sounddrv/soundwasapi.c` (new),
`src/arch/shared/sounddrv/Makefile.am`, `src/sound.c`, `src/sound.h`,
`configure.ac`, `CMakeLists.txt`

**Why:** with sound on, the emulator is paced by the sound driver, so frames
reach the screen exactly as evenly as the driver reports free buffer space.
DirectSound (`dx`) reports it in ~10 ms steps, and the video frame pacing then
has to hold more latency to smooth that out.

**What:** a `wasapi` playback driver (shared mode, VICE's own rate and 16-bit
samples through Windows' automatic conversion, 200 ms endpoint buffer). Free
space comes from the audio clock's play position, extrapolated to "now" with
the performance counter, so it grows sample by sample; WASAPI's own buffer
fill (which moves in 10 ms engine periods) is only a sanity window. Listed
after `wmm`, not the default. With `-verbose` the log reports on exit how
often the play position had to be corrected (underruns).

**Measured** (x64sc, 48 kHz, frame arrival times recorded, then replayed
through the DirectX pacing logic for a 240 Hz display):

| Driver, settings                          | Arrival spread | Pacing latency (median / max) |
|-------------------------------------------|----------------|-------------------------------|
| `dx`, defaults                            | 22-25 ms       | 7.4 / 15.7 ms                 |
| `wmm`, defaults                           | 6-8 ms         | 4.5 / 9.2 ms                  |
| `wasapi`, very small fragments, 30 ms     | 6-8 ms         | 4.9 / 8.9 ms                  |

So `wasapi` and `wmm` are about equal; both are much better than `dx`.
`wasapi` also works with the smallest fragment size (0.67 ms), where `wmm`
fails to open. The remaining jitter comes from the sound core (whole
fragments, ~1 ms polling), not from the driver.

**Settings:** fragment size "Very small", buffer 30 ms (20 ms broke up on the
test machine; WASAPI's engine period is 10 ms), sample rate the same as the
Windows device format (usually 48000 Hz).

**SDL sound with the GTK3 UI:** when VICE is built with `--with-sdlsound`,
the SDL driver now uses small callbacks with SDL2 (twice the fragment size),
as the SDL UI already did. Before, GTK3 builds asked SDL for at least 1024
samples per callback (over 20 ms at 48 kHz), which made frame delivery
bursty. (The release build doesn't include SDL sound; measured with it, SDL
was between `dx` and `wmm`.)

---

## 10. GTK3: refresh rate with two decimals

File: `src/arch/gtk3/widgets/statusbarspeedwidget.c`

The measured frame rate in the status bar is shown with two decimals instead
of one (PAL: 50.12 fps instead of 50.1), to see small speed differences. The
value is averaged over 250 frames and smoothed, so the second decimal is
steady.

---

## 11. MIDI: send bytes at the real wire speed

File: `src/midi.c`

**Why:** MIDI runs at 31250 baud with one start bit, eight data bits and one
stop bit, so a byte takes 10 bit times on the wire. VICE's MIDI cartridges
sent a byte every 9 bit times (upstream comment: to avoid buffer overflows
with external devices whose clock is a bit off). That made the emulated
interface about 11 % faster than any real one, so programs timed against the
wire (a sequencer's clock, note bursts) measured better in VICE than they run
on hardware. A real MC68B50 (Kerberos cartridge) was measured sending a byte
every 315 PAL cycles, which is 10 bit times.

**What:** `get_midi_ticks()` uses 10 bit times per byte
(`MIDI_BITS_PER_BYTE`). Very large, fast SysEx transfers from a device with a
fast clock could now overflow the receive buffer, as they would on real
hardware.

---

## 12. Remote monitor: works with telnet clients (PuTTY)

Upstream's broken-connection handling (r46525, merged 2026-12-13) is kept for
telnet clients too: every send goes through one function that sends the whole
buffer and, when the client has gone, stops sending, leaves the monitor and
closes the connection outside it.

Files: `src/monitor/monitor_network.c`, `src/monitor/monitor_network.h`,
`src/monitor/mon_util.c`

**Why:** the text remote monitor (`-remotemonitor`, port 6510) only worked with
raw clients such as netcat. A telnet client like PuTTY sends option
negotiation (IAC sequences, some with zero bytes) as soon as it connects, sends
Enter as CR LF or CR NUL and expects CR LF line ends back. VICE took the
negotiation for typed text, so the first command was garbled and the zero bytes
cut the line buffer short; output came out as a staircase. Two older bugs hit
any client: a line that arrived in pieces (one key at a time) was thrown away,
and of several lines sent at once (a paste) only the first ran until more input
came.

**What:**
- A connection that sends an IAC byte is treated as telnet. Its telnet commands
  are filtered out and answered. Output to it gets CR LF line ends and a 0xff
  byte is sent twice. Since section 18, VICE offers character mode and runs a
  screen editor for the client; a client that refuses keeps its default mode
  (local echo and line editing, whole lines sent), which was the only mode
  before.
- Plain clients never send IAC, so their output is unchanged.
- NUL bytes are dropped, and CR LF / CR NUL is one line end even when split
  across two packets.
- Received text is kept until a full line has arrived; buffered lines run
  without waiting for more network data.
- Telnet negotiation alone no longer stops the machine: the monitor opens on the
  first real input, as with other clients.

In PuTTY, use connection type **Telnet** (SSH hangs: PuTTY waits for an SSH
greeting), port 6510. PuTTY's "Telnet negotiation mode" must be Active (the
default); in Passive mode it sends no IAC and output is LF only.

## 13. GTK3: GPU CRT shader render filter

Files: `src/arch/gtk3/directx_renderer_impl.cc`, `src/arch/gtk3/opengl_renderer.c`,
`src/arch/gtk3/crt_shader_params.h`, `src/video/video-resources.c`,
`src/video/video-cmdline-options.c`, `src/video.h`,
`src/arch/gtk3/widgets/crtshaderwindow.c`, `src/arch/gtk3/widgets/settings_crtshader.c`,
`src/arch/gtk3/widgets/videorenderfilterwidget.c`, `src/arch/gtk3/actions-settings.c`,
`src/arch/shared/uiactions.c`

**Why:** VICE's own CRT emulation does the PAL/NTSC colour well, but it works
on the CPU at 1x or 2x size: no screen curvature, no phosphor mask, no glow,
and its scanlines are drawn in emulated pixels, so they look flat on a large
or high-resolution screen. A GPU shader can draw these at the window's own
resolution, which matters on a 4K screen.

**What:** a fourth render filter, **GPU CRT shader** (`<CHIP>Filter=3`), for
Metal (macOS), DirectX (Windows) and OpenGL 3.2+ renderers. VICE still
makes the PAL/NTSC colour on the CPU, at 1x size; the GPU then draws:

- **Screen shape:** barrel curvature (can be turned off), rounded corners.
- **Scanlines** as light beams in linear light: a Gaussian line profile whose
  height grows with brightness, so dark lines are thin and bright areas close
  the gaps. Line thickness and the widening are adjustable. A bright thin line
  widens instead of clipping at white.
- **Phosphor mask** in screen pixels: aperture grille, slot mask (stripes with
  staggered breaks) or dot mask, 2, 3, 4 or 6 pixels per triad (Auto = from
  the picture height, 4 on a 4K screen). The masked picture keeps its average
  brightness; **Bloom** spreads the light a masked pixel can't show over the
  gaps, so highlights stay bright and the mask fades in them.
- **Halation:** a wide glow around bright areas (light scattered in the tube
  glass), two blur passes at the emulated frame size, mixed in over the mask.
- **Vignette** (darker edges), **convergence error** (red and blue beams
  beside the green one, more towards the edges).
- **Phosphor afterglow** in milliseconds, worked out per emulated frame so it
  doesn't depend on the display refresh rate; **afterglow colour** makes blue
  fade first and red last, like P22 phosphors.
- **Monitor type:** colour, or a monochrome monitor, **black & white** (P4
  phosphor, slightly bluish white), **green** (P1) or **amber** (P3). A
  monochrome monitor shows only the luma: the shader takes it back out of
  VICE's PAL/NTSC colour with the same weights it was made with
  (0.299/0.587/0.114), so the VIC-II's luma levels come back and the CPU
  chroma blur goes away; colours of the same luma become the same shade, as
  on the real monitor. It is drawn in the phosphor's colour. A monochrome tube
  has no phosphor mask, one beam and one phosphor, so the mask,
  misconvergence and afterglow colour are off (and greyed in the GUI);
  scanlines, curvature, halation (the green/amber glow), vignette and
  afterglow stay. Choosing a type in the GUI also sets the afterglow typical
  of its phosphor (white 15 ms, green 40 ms, amber 60 ms), which can still be
  changed.

[`vice/data/Metal/crt.hlsl`](vice/data/Metal/crt.hlsl) is the common source.
[`tools/build-crt-shaders.ts`](tools/build-crt-shaders.ts) uses glslang 16.7.0
and SPIRV-Cross 1.4.363.0 to generate MSL, GLSL 150 and GLSL ES 300; Windows
compiles that same HLSL. The renderers share `crt_shader_constants_t` in
`vice/src/arch/gtk3/crt_shader_constants.h`. macOS `make bindist` uses `xcrun metal`
and `metallib` to compile the nearest and CRT functions into `Metal/vice.metallib`;
ordinary builds and `make install` need no Metal compiler.
[`.github/workflows/crt-shaders.yml`](.github/workflows/crt-shaders.yml) builds the
pinned source compilers on hosted runners, regenerates and byte-compares the
output and builds macOS GTK3 and headless with only the Command Line Tools.
The macOS package job tests the prebuilt library on a physical GPU and includes
it in the package; hosted macOS runners' virtual GPU does not match OpenGL. Source/hash mismatches
and missing generated files fail the build.

The opt-in [WebAssembly build](wasm/README.md) consumes those generated GLSL ES
300 passes directly, including both glow directions, with WebGL2 uniform-block
reflection. Its build checks the same source/output hashes. Headless Playwright
compares fixed frames against the pre-switch WASM renderer, checked in as
`wasm/tests/fixtures/crt-renderer-730c15bf.js`, fed the original GLSL of
upstream revision `10b1630ff727`, with maximum RGB byte error 3/255 and mean 0.25/255.

`make -C vice/src/arch/gtk3/tests OUT="$(tmx artifact path evidence crt-test)" crt`
compares deterministic frames through native offscreen Metal and OpenGL,
including afterglow, halation, masks, flips, monochrome and interlacing.
The per-channel tolerance is 3/255 maximum and 0.25/255 mean; repeats must
be unchanged, consecutive frames must differ, output must not be mostly
black and shader-on must differ from shader-off. The target runs with the
shader sources, with `vice.metallib` built into `OUT`, and with
`VICE_CRT_FIXTURE=c64-frame.png`, which replaces the synthetic pattern with
a 64x48 crop of a real x64sc frame (border, background and characters in all
colours from `-exitscreenshot` after the monitor filled screen and colour RAM),
scrolled two pixels per frame. The macOS package job runs the
`crt-reference` target against the original GLSL extracted from immutable
revision `10b1630ff727` by `tools/check-crt-reference.ts`. Package smoke loads
the library copied out of the DMG and creates its nearest and CRT pipelines.

All new effects are off by default, except curvature, corners, scanlines and a
15 ms afterglow. The shader runs with the CRT beam simulation (section 1) and
with interlaced modes. Rotation isn't supported (VICE falls back to the
normal picture).

Settings: the **GPU CRT shader** page in the settings dialog (after CRT), and
**Settings → GPU CRT shader controls...** (action `settings-crt-shader`,
hotkey `<Command><Shift>g` on macOS and `<Alt><Shift>g` elsewhere in
`hotkeys-settings.vhk`), a
small window that stays open beside the emulator for tuning while it runs.
Both have "GPU CRT shader on" and "Reset to defaults". Resources, all with
the chip prefix (`VICII`, `VDC`, `VIC`, `TED`, `Crtc`) and command line options
of the same name in lower case (`-VICIIcrtshaderscanlines 60`):

| Resource                   | Range        | Default | Meaning                                  |
|----------------------------|--------------|---------|------------------------------------------|
| `CRTShaderCurved`          | 0/1          | 1       | curved screen (`+...curved` = flat)      |
| `CRTShaderCurvature`       | 0-100 %      | 20      | curvature strength                       |
| `CRTShaderCorner`          | 0-100 %      | 30      | rounded corner size                      |
| `CRTShaderEdgeBow`         | 0-100 %      | 0       | extra curvature of the edge only         |
| `CRTShaderScanlines`       | 0-100 %      | 60      | scanline strength                        |
| `CRTShaderBeamWidth`       | 0-100 %      | 40      | line thickness                           |
| `CRTShaderBeamGrow`        | 0-100 %      | 80      | how much bright lines widen              |
| `CRTShaderMaskType`        | 0-3          | 0       | off / aperture grille / slot / dot       |
| `CRTShaderMask`            | 0-100 %      | 50      | mask strength                            |
| `CRTShaderMaskSize`        | 0,1,2,3,4,6  | 0       | pixels per triad, 0 = auto, 1: see 81    |
| `CRTShaderMaskBend`        | 0-2          | 0       | mask straight / bent crisp / bent soft   |
| `CRTShaderBloom`           | 0-100 %      | 70      | clipped light spread over the gaps       |
| `CRTShaderHalation`        | 0-100 %      | 0       | glow around bright areas                 |
| `CRTShaderVignette`        | 0-100 %      | 0       | darker edges and corners                 |
| `CRTShaderConvergence`     | 0-100 %      | 0       | red/blue beam offset                     |
| `CRTShaderAfterglow`       | 0-100 ms     | 15      | phosphor fade time                       |
| `CRTShaderAfterglowColour` | 0-100 %      | 0       | blue fades first, red last               |
| `CRTShaderMonitor`         | 0-3          | 0       | colour / black & white / green / amber   |

**Bent aperture grille (`CRTShaderMaskBend`, 2026-12-20):** on a real tube
the phosphor stripes are on the curved glass, so they lean with the picture.
A close-up photo of a 1980 16" TV's corner shows that: its stripes lean
towards the screen centre near the top and bottom, about as much as the
picture bends at Curvature 25-40. The straight mask, drawn in window pixels,
stays vertical while the picture curves under it, which makes it look like
a layer on top. With 1 (crisp) or 2 (soft) the aperture grille's stripes are
placed in picture coordinates (exactly where the straight mask has them on
the picture's centre line) and drawn onto each channel's own subpixels, R,
G and B from left to right in a window pixel: a stripe between two of its
subpixels is shared by both (a tent filter), so it slides a third of a pixel
at a time instead of stepping. Crisp (half-width 1 pixel) is sharpest, with
a faint ripple near the sides where stripes cross pixel columns; soft
(half-width 1.5, normalised) is nearly even everywhere and a little softer.
Each stripe keeps its light wherever it falls, so brightness is unchanged.
Meant for screens with R, G, B subpixels (on B, G, R panels the straight
size-4 mask doesn't look right either). With 0 the shader output is
byte-identical to before. In the GUI: "Mask shape" under the mask settings.

Slot and dot masks bend too (second patch, same day): their pattern is laid
out in picture coordinates both ways. Down, each pattern row counts by how
much of a screen filter it covers (crisp: a one pixel box, soft: a tent of
half-width 1), so the gaps slide between pixel rows instead of jumping; the
shares add up to 1, so the grille's continuous stripes are unaffected. A
stripe's light is divided by the picture's horizontal squeeze, which also
corrects the first version's grille, up to about 3 % too bright at the top
and bottom rows. Measured: bent/straight light 0.993-1.002 for all three
masks, crisp and soft, from the centre to the corners. Without subpixels
vertically, a one-pixel gap row that falls between two screen rows is
shared by both, so near the corners the slot and dot gaps are less
distinct than straight; turn the bend off if that looks worse. Tested headless (Mesa
llvmpipe, the generated GLSL): identical output with the bend off for every
mask type, and with it on the same picture as reference images checked by
eye on a 27" 1440p RGB panel (LG 27GP850).

**Edge bow (`CRTShaderEdgeBow`, 2026-12-20):** in the same photo the lit
area's edge bows more than the picture and its stripes do (as much as
Curvature 50, against 25-40). The edge bow is extra curvature for the edge
only, on top of the screen curvature: the middle of each side stays where
it is and the corners pull in, trimming a little of the picture there.
0 = the edge follows the picture, as before (byte-identical output);
Curvature 30 with bow 20 gives exactly the edge of Curvature 50 (tested).
Off with "Curved screen" off. "Edge bow" under the curvature in the GUI.

**Presets, cylindrical screen, damper wires (2026-12-24):** the shader panel
(the settings page and the controls window) has a preset list: Default,
Commodore 1084, Philips CM8833, Sony PVM, Sony BVM, Panasonic BT-H1450Y, Trinitron TV, Old colour TV, Green
monitor, Amber monitor, Black & white TV. A preset sets all the shader
settings and turns the shader on; the CRT page's colour settings are not
touched. "Save as..." keeps the current settings as a preset of your own
(`crtshader-presets.txt` in the user config directory), "Delete" removes one.
"Own settings" is shown when the settings match no preset, and brings back
what was there before a preset was chosen (until VICE exits). Files:
`src/arch/gtk3/widgets/crtshaderpresets.{c,h}`. The masks follow the tubes
(1084 and CM8833: slot mask, 0.42 mm; Sony: aperture grille; Panasonic: dot mask, 0.31 mm); the other values are chosen by eye.
No preset uses the S-Video signal emulation (section 39), whose PAL decoding is
wrong; choosing one turns it off and VICE's own PAL emulation on.

Two Trinitron details were added for them, both off by default (the output is
then pixel-identical to before, tested headless for every mask type):
- `<CHIP>CRTShaderCylinder` (`-/+<chip>crtshadercylinder`), "Screen shape":
  curved from side to side only; the sides and the stripes stay straight.
- `<CHIP>CRTShaderDamperWires` (`-<chip>crtshaderdamperwires 0-2`): the faint
  shadows of the wires across an aperture grille, one two thirds down or two
  at a third and two thirds. Only with the aperture grille.
- `<CHIP>CRTShaderDamperStrength` (`-<chip>crtshaderdamperstrength 0-100`,
  default 25): how dark they are, in per cent.

The controls window scrolls when the screen is too low for it.

Suits Curvature about 30, Edge bow about 20 and Corner about 70 with the
aperture grille at size 4 and full strength, from that photo: at 1440p, 4 pixels per triad on
an RGB panel gives thin evenly spaced R, G, B stripes with dark gaps three
times their width, and about 480 triads across the picture (the tube had
about 450).

The shaders are original code, embedded in the renderers (the technique is
the usual one of crt-geom and MAME's HLSL shaders; no code was copied). The
DirectX shaders are compiled at run time with `d3dcompiler_47.dll` (part of
Windows 10 and later); if that fails, VICE shows the normal picture.

Also merged with this: `autogen.sh` passes `ACLOCAL_AMFLAGS` (`-Im4`) to
aclocal, so the bundled macros win over older copies from `autoconf-archive`
(needed to build on Ubuntu 24.04 with it installed), and stops when a
subdirectory fails.

VICE's own CRT emulation under the shader (2026-11-30): the GPU filter has
always rendered with VICE's PAL/NTSC renderer (at 1x1): PAL colour blending
(delay line), odd line phase/offset, blur and the colour settings of the CRT
page apply, the shader works on that picture. Left out by design: VICE's
scanline shade (the shader draws the scanlines; doubled they would darken
twice) and the 2x size (the shader needs one row per raster line). New: "VICE's
CRT emulation underneath" in the shader panel, resource
`<CHIP>CRTShaderPALEmulation` (`-/+<chip>crtshaderpalemulation`), default on
(as before); off gives the plain palette colours, sharper, without the colour
blending. Tested in WSL (shader screenshots of colour bars: off changes 71644
pixels, back on gives the same picture again;
`vice/out/fitwork/montest/palemutest.py`).

Two gaps closed the same day:
- The 1084 style "U only" delay line (`PALDelaylineType` 1) only existed in
  VICE's 2x PAL renderer (`render2x2palu.c`), so under the shader it did
  nothing. The 1x1 PAL renderer now does the same (V not mixed with the
  previous line).
- VDC (C128 80 columns) and CRTC (PET, CBM-II) got no CRT processing at all
  under the shader; their RGBI / mono renderers now use VICE's CRT emulation
  there too (blur, colour settings), under the same switch, which is shown for
  every chip now.
Tested in WSL (`vice/out/fitwork/montest/crtgapstest.py`): "U only" changes
the picture only at the edges of horizontal colour bands (217 of 1080 rows),
"normal" again gives the same picture; xpet: the switch off changes the
picture (10051 pixels with blur 500), on again the same.

Kept on purpose: VICE's own "CRT emulation" filter (1). Its PAL/NTSC code is
what runs under the shader, the SDL builds use its 2x renderers, and it is
the fallback without Direct3D 11 / OpenGL 3.2; removing it would also make
every upstream merge conflict.

**One shader source for every renderer (PR #2 by Roope Kangas / muhmi,
merged 2026-12-06):** the CRT shader is written once, in
`vice/data/Metal/crt.hlsl`; the GLSL, GLSL ES and Metal versions in
`vice/data/Metal/generated/` (and `crt_sources.h`) are generated from it with
pinned compilers (`tools/build-crt-shaders.ts`, `vice/build/shader-tools.py`;
CI checks that they are up to date). DirectX uses the HLSL itself, OpenGL the
generated GLSL. **macOS** gets the GPU CRT on the native Metal renderer
(`metal_renderer_macos.m`, prebuilt or compiled at run time), with frame tests
against the OpenGL output (`make crt-reference`, `tests/metal_crt.m`).
Optional **WebAssembly** builds (`wasm/`) use the GLSL ES shaders. Checked on
Windows by the user before the merge (build gsync37-pr2): the DirectX CRT looks
the same as before.

**Defaults (2026-12-11):** the VIC-II (x64sc, x64, x128's VIC-II window,
xscpu64) starts with the GPU CRT shader in the GTK3 UI, with the user's tuned
CRT values: scan line shade 819 (upstream 750), blur 0 (500), odd line offset
932 (750); beam simulation persistence and decay 100 (50, 25; used only with
the beam simulation on). Other chips, the SDL UI and the headless build keep
upstream's defaults. Values saved in vice.ini still win.

## 14. GTK3 on Windows: keep the GUI fonts cached

File: `src/arch/gtk3/ui.c`

**Why:** on Windows the settings dialog was slow (3.9 s to show the SID page,
about 21 s to visit all 60 pages once; 0.09 s and 1.8 s on Linux), menus felt
sluggish, and the GUI thread was busy even when nothing happened. Sampling the
GUI thread with gdb showed it waiting in `CreateFileW` nearly all the time:
Pango kept opening Windows font files (`YUGOTHM.TTC`, `MSGOTHIC.TTC`,
`SIMSUN.TTC`, `COUR.TTF`, ...), about 20 times a second during normal
emulation.

The cause is in Pango's Windows backend (1.56): a font set holds the font and
its fallback fonts from the registry's FontLink/SystemLink list (Segoe UI and
Courier New, which `monospace` becomes, link to a dozen large CJK fonts).
Fonts that nothing refers to are dropped from the cache, and making a font
again opens its file through DirectWrite. So every label text change (the
status bar's speed display) and every settings page reopened those files.

**What:** once the first emulator window exists, VICE loads the font sets of
the GUI through that window's own Pango context (same resolution and font
options as the widgets) and keeps them until it exits: the GTK theme font and
`monospace`, normal and bold, at 100, 90 and 80 % and the `<small>`/`<big>`
sizes. Pango then finds those fonts in its cache. Windows only; takes about
15 ms at start.

Measured on Windows (all 60 settings pages of x64sc visited once, plus the
open file count during 15 s of emulation):

| | before | after |
|---|---|---|
| all settings pages | 20.9 s | 1.9 s |
| SID page | 3.9 s | 0.14 s |
| Hotkeys page | 1.7 s | 0.08 s |
| opening the dialog | 0.22 s | 0.12 s |
| font files opened while emulating | ~22/s | 0 |

## 15. Video recording: audio and video stay in sync, ffmpeg works on Windows

Files: `src/lib/libresidfp/src/resample/{Resampler.h,SincResampler.*,ZeroOrderResampler.h}`,
`src/gfxoutputdrv/ffmpegexedrv.c`, `src/gfxoutputdrv/zmbvdrv.c`,
`src/lib/libzmbv/zmbv_avi.{c,h}`, `src/arch/shared/sounddrv/soundmovie.c`,
`src/arch/shared/coproc.{c,h}`, `src/sound.{c,h}`

**Why:** in long recordings the sound slowly ran behind the picture, and the
ffmpeg recording did not work on Windows at all. Measured with a test program
that flashes the screen white and starts a beep in the same frame, once a
second, comparing the flash and the beep in the recorded file:

| Recording (x64sc)                          | before                 | after              |
|--------------------------------------------|------------------------|--------------------|
| ZMBV AVI, PAL, 48 kHz, 3 min               | +13 ms per minute      | 0.00 ms per minute |
| ZMBV AVI, NTSC, 44.1 kHz                   | audio 8.8 % too fast   | -0.08 ms per minute |
| ffmpeg mp4, PAL, 48 kHz, 3 min (Windows)   | hangs, no file         | +0.01 ms per minute |
| ffmpeg mp4, NTSC, 44.1 kHz                 | -                      | -0.14 ms per minute |
| ffmpeg mp4 with 20 s of warp in the middle | -                      | in sync (offset stays 2-4 ms) |
| ffmpeg mp4, Linux                          | -                      | +0.09 ms per minute |
| ZMBV AVI, speed "50 fps" (99.75 %)         | +149 ms per minute     | -0.01 ms per minute |
| ffmpeg mp4, speed "50 fps"                 | -                      | +0.07 ms per minute |

(The remaining constant 2-3 ms is the beep's own attack.)

Causes and fixes:

1. **reSIDfp's resampler made slightly too many samples.** It steps through
   the SID clock in 1/1024 cycle units, and the step (clock / sample rate)
   was truncated to a whole number of those. The two-pass sinc resampler
   truncates twice: PAL at 48 kHz gave 48010.45 samples per emulated second
   (+0.022 %), NTSC at 44.1 kHz +0.040 %, PAL at 96 kHz +0.048 %. In normal
   playback that is invisible (VICE paces itself to the sound card, so the
   emulation ran 0.02 % slow), but a recording says 48000 Hz and holds 48010
   samples a second: 0.8 to 1.7 s of drift per hour. Now the part of the step
   that the integer drops is carried in a 32-bit fraction, so the average step
   is exact. The FIR phase and the snapshot format are unchanged (a restored
   snapshot starts the fraction at 0). Emulation with sound now runs at
   exactly 100 %.
2. **ZMBV wrote the wrong sample rate.** The AVI is opened before the sound
   device reports its rate, so the header got the default 48000 Hz (or the
   previous recording's rate): with 44.1 kHz sound the audio played 8.8 % too
   fast. `zmbv_avi_set_audiorate()` sets the real rate before the header is
   written at stop.
3. **Warp.** Video recording skips the frames while warp is on
   (`screenshot.c`), but since the netsid and VSID export work the recording
   device also got the sound in warp: every warp (autostart, fast loading)
   moved the audio ahead for the rest of the recording. The video recording
   device (`soundmovie`) now drops the sound in warp too. VSID's file export
   uses its own devices and still gets it.
4. **Speed other than 100 %.** `sid_init()` makes `rate × 100 / speed`
   samples per emulated second, but the recording declared the sound card's
   rate: at a "50 fps" target (99.75 % on PAL) the sound fell 149 ms a minute
   behind, at 200 % it played twice as fast. The recording now gets the
   engine's rate (`sound_get_emulated_sample_rate()`, e.g. 48119 Hz), and
   ffmpeg resamples it to the usual rate (`-ar`). The rate can not change in
   the middle of a file, so a speed change during a recording stops it with a
   message. (Below 50 % speed VICE mutes the sound, so such a recording has
   no sound.)
5. **ffmpeg on Windows deadlocked.** The driver sent video and audio to ffmpeg
   through two TCP sockets, written one after the other by the emulation
   thread. ffmpeg opens its inputs one by one, reads ~5 s of each to probe it,
   and pauses an input that runs ahead of the other. The 4 s of silence VICE
   primed the audio with were not enough, so ffmpeg waited for audio while
   VICE was blocked writing video. On Linux the large socket buffers usually
   hid it; on Windows it hung at the first frame. It also kept the streams in
   step by dropping or doubling video frames.
   Now VICE writes **one live Matroska stream to ffmpeg's stdin**: a raw RGB24
   video track and a 16-bit PCM track, each block with its exact time stamp
   (video frame n at n × cycles per frame / cycles per second, audio sample n
   at n / rate, 10 µs units). ffmpeg reads only that pipe, so nothing can
   deadlock, no frames are dropped or doubled, and the output frame rate is
   the exact fraction (`-r 985248/19656` for PAL).
   Also fixed:
   - `fork_coproc()` on Windows: the child really inherits the pipe handles
     now (only those, via a handle list). Before, it got none, so nothing
     written to the pipe arrived. The printer and RS232 "|command" outputs
     use the same function, so they should work on Windows now too (not
     tested).
   - The command runs as `cmd.exe /S /C "..."`, so quoted paths work. The
     output file name is quoted, so names with spaces work.
   - `ffmpeg.exe` next to the VICE program is used first, then the one in
     the `PATH`.
   - The check that ffmpeg exists works on Windows (it always passed
     before). A missing ffmpeg gives one clear error message instead of a
     hang.
   - ffmpeg's error messages go to the VICE log, and the first one is shown
     when ffmpeg stops the recording (for example, a codec the container
     does not support).
   - VICE waits for ffmpeg to finish the file (when the recording stops,
     before the next one, at exit) instead of killing it, which left an
     unplayable file.
   - Codec names: `pcm_s16le` (was the format name `s16le`) and `hevc` (was
     `h265`, which ffmpeg does not know).
6. **Stopping from the menu could race the sound thread.** `sound_flush()`
   wrote the recording device while the emulation thread had yielded the
   main lock, so a stop from the UI thread could free the recording's
   buffers in the middle of a write. The recording device is now written
   with the lock held. Tested: five recordings in a row, each stopped
   through the UI action.

7. **Files that every player plays.** From RGB input ffmpeg's H.264 encoder
   picked 4:4:4 (High 4:4:4 profile), which Windows' own player and browsers
   can not play. All codecs except the lossless FFV1 now get standard 4:2:0
   (`-pix_fmt yuv420p`). 4:2:0 halves the colour resolution, so the picture
   is first doubled with sharp pixels (`scale=iw*2:ih*2:flags=neighbor`,
   e.g. 768x544): the colour keeps the full C64 resolution.

Not tested: the half frame rate option, the audio-only formats (wav, mp3,
mp2), and macOS.

## 16. Kernal traps work again; T64 files load, open and autostart

Files: `src/traps.{c,h}`, `src/6510core.c`, `src/6510dtvcore.c`,
`src/drive/drivecpu.c`, `src/drive/drivecpu65c02.c`, `src/tape/tape.c`,
`src/autostart.c`

**2026-12-07, upstream's own fix (127676a1c5, svn r46515):** opcode fetches
now read a separate memory table that has the trap ROM. That covers x64,
x64sc, x128, xvic and xplus4, but not xpet (upstream: "prepared"): without
the fork's hook, T64 autostart and LOAD from a T64 hang on xpet. The hook
(part 1) stays. Where upstream's table already gives the trap opcode, the
fetched bytes are not the bytes the trap replaces, so the hook does nothing
there and a trap never fires twice. Checked headless after the merge
(x64sc, x64, x128 in C64 and C128 mode, xvic, xplus4, xpet): T64 autostart,
T64 attach + LOAD"NAME", disk LOAD with true drive emulation off. Two old
failures are the same before and after: xvic LOAD"SECOND" from a 2-file T64,
xpet disk trap LOAD.

Upstream's fix also left entry `[0x100]` of x64sc's new opcode table
(`c64memsc.c`) empty; x64's `c64mem.c` copies page 0 there like the other
tables. x64sc crashed (access violation) in Lorenz trap16 and trap17. The
fork sets it as x64 does; the CPU testbench is back at 413 ok + 16 expected
timeouts.

**Why:** T64 tape images no longer loaded at all: autostart hung on a blank
screen, and LOAD searched the "tape" forever. T64 has no real tape emulation;
VICE answers the kernal's tape routines through kernal traps. Traps are
written into a separate copy of the ROM, and the old "MMU translate" code
fetched opcodes from that copy. Upstream switched that code off on
2026-11-21 (`USE_MMU_TRANSLATE 0` in `vice.h`, commit a100be3d48, for the
watchpoint fix of bug #2221); since then the CPU reads the clean ROM and
never sees a trap. The same broke the disk traps: with true drive emulation
off, LOAD"PROG",8 gave ?DEVICE NOT PRESENT. Upstream `main` had no fix as of
2026-11-29.

**What:**

1. **Traps at opcode fetch.** `traps.c` keeps a 64 KB map of the addresses
   where a trap is installed. After each opcode fetch the main CPU cores
   (6510core: x64, x128, xpet, xplus4, xcbm2; 6510dtvcore: x64sc, xvic,
   x64dtv) look the address up. When a trap is there, ROM is banked in
   (`ROM_TRAP_ALLOWED`), the trap ROM holds the trap opcode, and the two
   bytes the CPU fetched are the ones the trap replaces, the CPU gets the
   trap opcode. That last test keeps x128's C128 kernal traps from firing in
   the C64 kernal at the same address. Data reads still see the clean ROM,
   as before, so a program copying the kernal gets no trap bytes. Drive CPUs
   are not changed (`traps.h` is included at file scope in the drive CPU
   files, because their CPU core is included inside a function). With
   `USE_MMU_TRANSLATE 1` the old path is used as before. Not done for
   xscpu64 (65816 core): its traps stay broken.
2. **Attaching a T64 makes it usable.** T64 only loads through the tape
   traps, so attaching one (File → Attach tape, the smart attach dialog's
   Open button, `-1`) turns the kernal traps for that tape unit on and
   presses PLAY, and a plain LOAD or LOAD"NAME" works at once. Detaching
   releases PLAY and turns the traps off again if the attach turned them on.
3. **Opening or dropping a T64:** one file is autostarted as before. With
   more than one file the image is only attached, and the C64 stays at
   READY for LOAD"NAME" (or LOAD for the first file). Choosing a file (the
   smart attach dialog's file list, `image.t64:name` on the command line)
   still autostarts that file. Files are counted from the T64's directory
   ("normal" records), not from the header, which is often wrong.

Tested (x64sc and x64 with a 1-file and a 2-file T64): autostart of the
1-file T64, the 2-file T64 mounted at READY, LOAD (first file), LOAD"SECOND",
`multi.t64:second`, attach only plus LOAD. x128 in C64 and C128 mode
autostarts a T64. Disk traps: LOAD"PROG",8 from a D64 with true drive
emulation off works again in x64sc (the release before this fix gave ?DEVICE
NOT PRESENT). T64 LOAD also with the CPU turbo on (x64sc, x64). xvic, xpet,
xplus4, xcbm2 and x64dtv start to READY with traps on. Disk autostart of a
PRG (true drive emulation) unchanged.

---

## 17. HardSID USB: HardSID 4U, UPlay and Uno driven directly over USB

Files: `src/lib/libhardsidusb/` (new), `src/sid/hardsidusb.c`,
`src/hardsidusb.h`, `src/sid/sid.c/.h`, `src/sid/sid-resources.c`,
`src/sid/sid-cmdline-options.c`, `src/sid/sid-snapshot.c/.h`, `src/sound.c`,
`src/arch/gtk3/widgets/settings_hardsidusb.c/.h`,
`src/arch/gtk3/uisettings.c`, `src/arch/sdl/menu_sid.c`, `configure.ac`,
`doc/vice.texi`

**Why:** VICE's HardSID support goes through the vendor's `hardsid.dll`, which
works only on Windows with the vendor driver. This engine talks to the unit's
USB protocol itself, on Windows, Linux and macOS.

**What:** merged from Max Vilkki's branch
([gitlab.com/dahliazone/c64/vice-hardsid-usb](https://gitlab.com/dahliazone/c64/vice-hardsid-usb),
`hardsid-usb` at 8e6dde6240, 2026-11-24; library and driver changes up to
73ae91c81c, 2026-12-07, taken on 2026-12-07: the scheduler trim rides out a
host that stalls for a few ms and catches up (Windows, SDL2), the library's
Windows test suite, `copy_text()` without `strncpy`, a log line when a
socket warning no longer applies; his socket "no chip" fix was already in
our address mapping and his SDL menu labels are for menu items we
replaced), without its development notes, upstream patch write-ups and
build scripts:

- **SID engine 9, "HardSID USB"** (`-sidenginemodel 2304` for a 6581, `2305`
  for an 8580). Up to four SIDs on the unit's sockets. Which chip sits in
  which socket (`-hsusbchip1` ... `-hsusbchip4`), favourite sockets per model
  (`-hsusbprefer6581`, `-hsusbprefer8580`), cycle exact or low latency
  timing, latency 10-200 ms, pitch corrected to the emulated machine's clock
  or raw, and the unit's clock error in ppm.
- The unit is silenced on pause, in menus, the monitor and warp, and the
  status bar says when it can't be played. Snapshots keep the SID registers.
- **GTK3:** a HardSID USB settings page of its own (in the audio settings, next to SID; the clock correction in ppm added by this fork) with the
  unit's status. **SDL:** the same settings in the SID menu.
- Its own library, `libhardsidusb`: libusb on Windows and Linux (on Windows
  with the WinUSB driver, bound once with [Zadig](https://zadig.akeo.ie)),
  IOKit on macOS. Unit tests and the `hsusb-probe` tool are in its `tests/`
  and `tools/`.
- **Fork fix:** `SetProcessInformation` is looked up at run time. MinGW
  declares it only for Windows 8 and later, so the Windows build failed, and
  Windows 7 doesn't have it.

**Build:** on by default when libusb-1.0 (or IOKit) is found;
`--enable-hardsidusb` makes configure stop if it isn't, `--disable-hardsidusb`
leaves it out. MSYS2: `pacman -S mingw-w64-x86_64-libusb`. From
v3.10-gsync-9 the Windows release has it, and with libusb it also has
USBSID-Pico support; `libusb-1.0.dll` is in the zip.

**Using a unit on Windows:** uninstall the vendor driver in Device Manager,
bind **WinUSB** to "HardSID 4U" (USB ID 6581:8580) with Zadig, replug, then
choose the "HardSID USB" engine. Programs that use `hardsid.dll` won't see
the unit after that (Zadig can put the vendor driver back).

**Reads of OSC3 / ENV3 (2026-11-30):** the unit can't be read back in time
over USB (VICE sends the writes ahead, the unit plays them a latency later), so
`$D41B` / `$D41C` used to give VICE's fallback, the CPU clock counter: random
numbers from voice 3 noise came out as a counting sequence and ENV3 was
nonsense. Now a silent FastSID runs next to the unit (`src/sid/sid.c`): it gets
the same register writes, its samples are computed in step with the sound
system and thrown away, and reads of `$1B` / `$1C` come from it. The unit still
makes all of the sound. Tested without a unit (the engine reads the same way):
a noise voice on voice 3 sampled by a C64 loop gives ENV3 at its sustain level
and noise-like OSC3 (98 different values, no counting pattern), like reSIDfp;
`vice/out/fitwork/montest/hsusbreadtest.py`.

**Old hardsid.dll driver removed (Windows, 2026-11-30):** VICE's old
"HardSID" engine on Windows only loaded the vendor's `hardsid.dll`; with WinUSB
bound for "HardSID USB" that DLL can't reach the unit. The older HardSID
cards it was made for are ISA and PCI cards, and PCs have not had ISA or PCI
slots for years; their driver didn't work on 64-bit Windows anyway. So the
driver (`hardsid-win32-drv.c`, `hs-win32-dll.c`, `hs-win32.h`) is gone and configure
no longer defines `HAVE_HARDSID` on Windows. The "HardSID" engine is no longer
listed there; a saved `SidEngine` of it falls back to the default engine. The
Linux "HardSID" engine (old ISA/PCI cards through the kernel driver) stays.

Tested: the merged tree builds (MinGW64, the release options), x64sc lists the
engine and its options, and the CPU/Lorenz tests give the same results as
before the merge. Tested on real hardware on Windows by a user (reported
2026-11-30): HardSID USB works.

**Sockets by address (2026-12-06):** each socket now plays the SID at the
address chosen for it, and the engine is listed once; see section 24.

## 18. Monitor: screen editor, C64 font, PETSCII or screen code text

Files: `src/monitor/mon_memory.c`, `src/monitor/mon_memory.h`,
`src/monitor/monitor_network.c`, `src/monitor/monitor_network.h`, `src/monitor/mon_util.c`,
`src/monitor/mon_file.c`, `src/monitor/mon_memmap.c`, `src/monitor/montypes.h`,
`src/monitor/monitor.c`, `src/monitor/mon_lex.l`, `src/monitor/mon_parse.y`,
`src/monitor/mon_command.c`, `src/monitor/mon_disassemble.c`,
`src/monitor/mon_disassemble.h`, `src/arch/gtk3/uimon.c`,
`src/arch/gtk3/widgets/settings_monitor.c`,
`src/arch/gtk3/widgets/base/unicodehelpers.c`

**Why:** to edit memory on screen like on a real C64: list it with `m`, move
the cursor up to a line, type over the bytes and press Return; the same for
code listed with `d`.

**What:**
- `m` lines can be sent back as input. They already start with `>` (enter
  data), but the text column after the bytes was parsed too. A hex dump line
  (`>C:0400  20 20 ...   text`) is now cut at the first run of three or more
  spaces after its bytes. Only lines of exactly that form are changed, so
  strings, decimal bytes and normal `>` lines are not; a hand-typed `>` line
  with a three-space gap loses what follows the gap. This also makes copying
  and pasting `m` lines work over telnet.
- `d` lines can be sent back too (`mon_disassemble_edited_line()`), as
  machine code monitors on the C64 do it. A line of the form `d` prints
  (`.C:c000  A9 00       LDA #$00`; memory space optional, a register dump
  after ` - ` ignored) is compared with what `d` shows at that address now:
  if the instruction was changed, it is assembled there (`a C:c000 LDA
  #$05`), and VICE then waits for the next instruction as after any `a`
  (Return on its own ends that); otherwise the bytes of the line are
  written (`>C:c000 a9 05`), so editing only the bytes works too and an
  unchanged line changes nothing. A `d` line sent while `a` is waiting is a
  line of its own (assembling there ends first). Label lines and anything
  else are left alone.
- Screen editor in the GTK3 monitor window, C64 style: Up leaves the prompt and
  the arrow keys move the cursor over the visible screen; typing overwrites,
  Backspace rubs out, Delete moves the rest of the row left; Return sends the
  line under the cursor (a monitor prompt at its start is dropped); Down onto
  the prompt row returns to the prompt.
- C64 style Return (2026-12-15): after Return on a screen line, once the
  monitor has answered, the cursor goes to the start of the next row, as on a
  C64, so a run of `m` (or `d`) lines is changed one after the other without
  moving the cursor; Down goes back to the prompt. It stays on the prompt when
  the next row is the prompt's, when it has scrolled off the screen, at the
  assembler's prompt (`.c072`: the next instruction is typed there), and when
  the line left the monitor (`x`). In the window the jump runs from a short
  timer after the output, since the terminal widget takes fed text in later;
  over telnet it uses VICE's own copy of the screen.
  Command history is on Page Up / Page Down (and Ctrl+P / Ctrl+N), since the
  arrow keys move the cursor now. The cursor position linenoise expects is kept
  with the terminal's saved cursor and restored before any monitor output.
- The same screen editor over telnet (PuTTY), in `monitor_network.c`. On the
  client's first telnet command VICE offers WILL ECHO and WILL/DO SGA and asks
  DO NAWS (window size). Once the client agrees to both and sends its size, it
  is in character mode: VICE clears its screen, echoes and edits itself, and
  keeps a copy of the client's screen. Every byte sent goes through that copy,
  the cursor is placed with absolute moves, and wrapping follows xterm/PuTTY (a
  character in the last column wraps only when the next one comes). At the
  prompt the keys edit the command line (Left/Right, Home/End, Backspace,
  Delete, Ctrl+A/E/K/U/L, history on Page Up/Down and Ctrl+P/N). Up leaves the
  prompt and works as in the window; Insert also moves the rest of the row
  right. A window resize redraws the screen from the copy, and so does Ctrl+L.
  Keys typed ahead (a paste) run line by line, each after its own prompt. In
  character mode any key stops a running machine (before, the first line did).
  Anything but printable ASCII is sent as `.`, so every cell is one column on a
  UTF-8 terminal. A client that refuses ECHO or SGA, or sends no window size,
  stays in line mode as before; plain clients (no IAC) are not affected.
- Setting "Editing" on Settings > Monitor: screen editor (default) or line
  editing as in upstream VICE (Up/Down = command history in the window, PuTTY
  edits lines itself), resource `MonitorScreenEditor`
  (`-monscreeneditor` / `+monscreeneditor`). Changing it switches a connected
  telnet client right away (WONT ECHO / WILL ECHO).
- Setting "Files on device 0" on Settings > Monitor: folder for monitor files
  on device 0 (`s`, `l`, `bs`, `bl`, `v` with device 0), screenshots
  (`scrsh`) and `memmapsave` (shared helper `mon_file_path()`), resource
  `MonitorFilePath` (`-monfilepath <path>`). Empty (default) = VICE's current
  directory as before (monitor command `cd`); full paths are used as given.
- Text column of memory dumps: PETSCII (as before) or screen codes, resource
  `MonitorTextColumn` (`-montextcolumn 0|1`), monitor command
  `textmode [petscii|screen]`, and "Memory dump text" on Settings > Monitor.
- "C64 font" button on Settings > Monitor: sets the monitor font to Pet Me 64
  (comes with VICE), which shows the real C64 characters, graphics and reversed
  ones included.
- Fix: the Pet Me (PET font) upper case screen code output used the Pet Me 64
  code points.

Tested: the `>` cut and `textmode` through the remote monitor of a headless
x64sc (`vice/out/fitwork/montest/montest.py`, 14 checks); the bundled Pet Me
64 has a glyph for every code point the monitor uses. The screen editor in the
window: tested on Linux (WSL build on a private Xvfb, keys typed with xdotool,
`vice/out/fitwork/montest/monwin_test.sh`): an `m` line and a `d` line
(instruction, then only the bytes) edited with Up/Home/Right and sent with
Return, checked by saving the memory and with screenshots. The telnet screen editor: 40 checks with a client
that negotiates byte for byte like PuTTY (captured from plink) and shows the
output in the pyte terminal emulator; Ctrl+L redraws from VICE's copy, which
must give the same screen (`vice/out/fitwork/montest/telnettest.py`), covering
line and screen editing, 80-column and wrapped lines, scrolling, a split
escape sequence, a paste, resizes, and a client that refuses character mode.
Also checked there: switching the Editing setting off and on while
connected, and save/load on device 0 and a screenshot into MonitorFilePath (45 checks),
and `d` lines edited on the screen: the instruction, then only the bytes (55
checks). `d` lines through the remote monitor: `vice/out/fitwork/montest/
disedittest.py` (20 checks: instruction and bytes edits, unchanged line,
shorter instruction, a line while `a` waits, register dump, label line, no
memory space / lower case, drive memory `8:`).
Not yet tried in PuTTY itself.
C64 style Return: telnet 66 checks (`telnettest.py`: the row below after an
`m` and a `d` line, a run of four `m` lines, a scrolled line, `x` from a screen
row, Down back to the prompt); window: `monwin_c64ret_test.sh` on the Xvfb (two
`m` lines changed with one Return between them, a `d` line then the next
instruction typed at the assembler prompt; checked by saving memory and with
screenshots).

## 19. Screenshots and video: CSDb screenshot, GPU CRT shader screenshot and video

Files: `src/screenshot.c`, `src/screenshot.h`, `src/raster/raster.c`,
`src/vicii/vicii.c`, `src/viciisc/vicii.c`, `src/monitor/monitor.c`,
`src/monitor/mon_command.c`, `src/arch/shared/uiactions.c`,
`src/arch/shared/uiactions.h`, `src/arch/gtk3/actions-media.c`,
`src/arch/gtk3/uimachinemenu.c`

**Why:** CSDb asks for screenshots "pixel exact without filters (in Vice use
the built in ALT+C command)". VICE's own screenshot is already unfiltered (the
palette picture before any rendering, 1:1 pixels), but its size follows the
border mode, so with Full or Debug borders it is not the usual 384x272.

**What:**
- "Save CSDb screenshot (unfiltered PNG)" in the Snapshot menu of the VIC-II
  machines (x64sc, x64, x128, xscpu64, x64dtv), action `screenshot-csdb` (a
  hotkey can be set for it). Saves `vice-csdb-<date>.png` in the current
  directory, like the quicksave screenshot.
- The picture is always the one with VICE's normal borders: 384x272 on PAL,
  384x247 on NTSC. With Full or Debug borders it is cut out of the larger
  frame; with no borders it can't be made and VICE says so.
- The VIC-II code tells where that picture is (new `normal_*` fields of
  `screenshot_t`; other chips give the whole screen).
- Monitor: `scrsh "file" 5` saves a CSDb screenshot (into the monitor file
  folder of section 18 if one is set).

GPU CRT shader screenshot (DirectX on Windows, OpenGL on Linux/macOS):
- "Save GPU CRT shader screenshot (1440x1080)" in the Snapshot menu, action
  `screenshot-shader`, monitor `scrsh "file" 6`. Saves `vice-crt-<date>.png`:
  the picture as the GPU CRT shader draws it (scanlines, mask, curvature,
  afterglow, halation), 1440x1080, the picture centred with the window's
  aspect ratio, black around the tube.
- The render thread draws the shader's screen pass once more into its own
  1440x1080 texture (DirectX) or framebuffer (OpenGL, glReadPixels) and reads
  it back; the window, G-Sync pacing and the beam
  simulation don't change it. While paused or in the monitor it is drawn from
  the current afterglow picture. The requester waits up to 2 seconds.
- "Auto" mask size gives a 3 pixel R/G/B triad in the capture (auto would
  pick the 2 pixel magenta/green mask at 1080 lines); a set size is kept.
- Needs render filter "GPU CRT shader"; else VICE says so.

GPU CRT shader video (ffmpeg driver):
- "Record the GPU CRT shader picture" on the video page of the
  recording dialog, resource `RecordShaderVideo` (`-recordshadervideo`).
  With render filter "GPU CRT shader" the video shows the shader picture.
- While recording, the render thread draws every new emulated frame once more
  at 1440x1080 (or the size below) into a ring of 8 buffers, tagged with its emulated frame number
  (`screenshot_frame_counter()`, set on the frame when the emulator hands it
  to the renderer). `screenshot_record()` gives the finished frames to the
  driver in order. The emulator never waits for the GPU.
- The driver times a shader frame from its frame number, counted from the
  frame where ffmpeg started (with the sound), not from when it arrived; so
  frames that come a frame or two late keep their place next to the sound. A
  frame the renderer didn't capture (no free buffer) leaves a gap, counted in
  the log.
- H.264 keeps the 2x pixel doubling (2880x2160): measured, a 3 pixel RGB mask
  keeps only 25 % of its colour in plain 4:2:0 at 1440x1080, 99 % doubled.
  The bit rate is at least 30 Mbit/s for shader videos (the default 800 kbit/s
  is for the plain picture).

Tested: headless x64sc (PAL and NTSC) and x64: the CSDb screenshot is the
same picture as a normal screenshot with normal borders, also with Full and
Debug borders; with no borders it is refused
(`vice/out/fitwork/montest/csdbtest.py`).
Shader screenshot: tested with the OpenGL renderer (Linux build in WSLg,
`vice/out/fitwork/montest/crtshottest.py wsl:<x64sc>`): 1440x1080, black
around the tube, picture centred, R/G/B mask stripes 1 pixel each, no stripes
with the mask off, refused without the shader. The DirectX path builds but is
not tried on screen yet (the Windows session was locked:
`crtshottest.py <GUI x64sc.exe>` checks it).

Shader video: tested with the OpenGL renderer in WSLg and a flash + beep
program (`vice/out/fitwork/avsync/flashbeep.asm`, `analyze.py`): 2000 frames
(40 s), none missing, 2880x2160 at 50.125 fps; sound 1.7 ms before the
picture, drift 0.3 ms/min. A plain recording gives the same (-1.7 ms), so
the old path is unchanged. DirectX builds, not seen yet.

No ZMBV (2026-12-25): the outdated ZMBV recorder is not registered any more
(`gfxoutput.c`), ffmpeg is the only video driver and the dialog has no driver
list. Lossless recordings: format avi, codec FFV1. The `ZMBV...` settings in an
old settings file are skipped. `zmbvdrv.c` stays in the tree, unused, to keep
upstream merges easy.

ffmpeg for Windows: `tools/ffmpeg-win64/build.sh` builds a small GPL ffmpeg.exe
with only what VICE records, `add-to-package.py` puts it into a copy of the
Windows zip (bin/ffmpeg.exe, licences in doc/ffmpeg). There are two Windows
zips: with ffmpeg, and plain. Its source archives go on the release page.

The matroska format is called mkv in the list, and its files are `.mkv` (the
file name used the format's name); "matroska" in a settings file still works.

Sound of ffmpeg recordings: always stereo. Mono sound (one SID, or Settings >
Audio output mode mono) goes to left and right at the same level. The default
bit rate is 192 kbit/s (was 64).

Video resolution (the ffmpeg driver):
- "Resolution" on the video page of the recording dialog, resource
  `VideoRecordSize` (`-videorecordsize <0-8>`): 0 automatic (as before), 4:3
  1 = 960x720, 2 = 1440x1080, 3 = 1920x1440, 4 = 2880x2160, and 16:9 with black
  bars at the sides 5 = 1280x720, 6 = 1920x1080, 7 = 2560x1440, 8 = 3840x2160
  (best for YouTube). The size is read when a recording starts.
- The emulator picture is enlarged a whole number of times with sharp pixels,
  then scaled down to as large as fits, with the pixel shape of the real
  machine (`pixel_aspect` in `screenshot_t`; PAL 1.322:1, NTSC 1.167:1).
  Automatic keeps square pixels as before.
- The shader picture is drawn at the height of the file (4:3, ffmpeg adds the
  bars); for 2160 lines at 1440x1080 and doubled, as in automatic. Measured with
  a 3 pixel aperture grille on white, H.264: 2160 lines keep all of the mask's
  colour, 1080 and 1440 lines about half (4:2:0). A wider triad helps only
  from 6 pixels on, so "auto" stays 3 pixels in a capture.
- Videos of 720 lines and more are converted and tagged as BT.709, which players
  assume for HD (they were BT.601 without a tag: colours slightly off). Also
  the automatic shader video.
- "Encoding", resource `FFMPEGVideoQuality` (`-ffmpegvideoquality <0-1>`): 0 fast
  (default; x264 veryfast, x265 superfast), 1 quality (medium for both, as
  before). Used if ffmpeg's `-version` lists libx264 / libx265; else ffmpeg picks
  its own encoder. 3840x2160 with 8 threads of a Threadripper 7960X: x264 78 / 41
  frames per second, x265 66 / 28.
- Lowest bit rate by size (two thirds of it for H.265): 5 / 10 / 16 / 35 Mbit/s for 720 / 1080 / 1440 / 2160
  lines, 12 / 25 / 35 / 60 with the shader. A higher setting is kept.
- Fixed on the way (OpenGL): with Mesa's software renderer the shader capture
  was upside down and shifted, from a needless `glClear()` before the draw.

Tested on Linux (Xvfb, software OpenGL): file size and picture shape for every
size, C64 PAL and NTSC, C128, PET, FFV1; `analyze.py`: sound -1.5 ms, no drift at
1440 and 2160 lines; two recordings in a row with different sizes, a shader
screenshot during a recording. Metal: not compiled or tested here.

## 19b. Sound: silent at once on exit

Files: `src/sound.c`, `src/sound.h`, `src/arch/gtk3/gtk3main.c`

**Why:** closing VICE or VSID left the sound device repeating its last
buffer (a stutter loop) for as long as the shutdown took: the device is only
closed at the end of `machine_shutdown()`, after the windows are torn down
and the settings are saved, and a looping device (DirectSound) keeps playing
its buffer until then.

**What:** `main_exit()` first holds the emulation at a safe point (mainlock)
and calls `sound_exit_silence()`: the device is suspended (silence written
and stopped, as for pause), and from then on `sound_flush()` writes nothing
and `sound_resume()` does nothing, so the emulation can't start it again
before `sound_close()`. The host clock paces the emulation meanwhile.

## 20. Sound: FastSID in warp mode (on by default, warp about 50-75 % faster)

Files: `src/sound.c`, `src/sound.h`, `src/sid/sid.c`,
`src/arch/gtk3/widgets/settings_sound.c`

**Why:** with reSIDfp the SID emulation is the slowest part of warp. VICE's
"sound emulation in warp" off makes warp fast, but then the SID isn't run at
all, so programs that read it (voice 3 oscillator `$D41B` as random numbers,
envelope `$D41C`) get frozen values.

**What:** new setting "Use the fast FastSID engine in warp mode" on Settings >
Audio > Sound, resource `SoundWarpFastSID` (`-soundwarpfastsid` /
`+soundwarpfastsid`), on by default since 2026-12-29 (before that it was off).
While warp runs, reSID / reSIDfp are
replaced by FastSID; when warp ends the chosen engine comes back. The SID
chips are closed and opened again with the other engine from the registers
VICE keeps (the same as changing the SidEngine setting does), but the sound
device stays open. FastSID and hardware engines are not replaced.

**It was off by default** because FastSID answers SID reads differently (run test
programs with `+soundwarpfastsid`): the voice 3
oscillator `$D41B`, the envelope `$D41C` and the open bus value come from
FastSID during warp, not from the chosen engine. The VICE testbench runs every
test with `-warp`, so with the setting on its SID suite gave 133 error / 3 ok
against upstream r45942's 22 / 147; `SID/busvalue`, `SID/osc3-wave0`,
`SID/env_test` and `SID/envelope` (14 tests) all fail with it on and pass with
it off. Cost of the default (headless x64sc on an Apple Silicon laptop, idle
BASIC, 100 M cycles = 101.5 s PAL, median of 3): reSIDfp in warp 13.97 s (7.3x
real time), FastSID in warp 9.50 s (10.7x). Keeping reSIDfp's reads while
FastSID makes the sound would still need reSIDfp clocked every cycle, which is
the cost FastSID saves. The owner chose the fast warp as the default: people
expect warp to be fast, and few programs depend on exact SID reads. The Linux package smoke
(`vice/build/github-actions/smoke-package.py`) runs `busvalue.prg` and
`osc3-wave0.prg` with `-warp +soundwarpfastsid`.

At warp end, notes that are still held start their envelope again (no engine
can take over another's internal state: reSIDfp's state transfer is disabled
upstream and FastSID's is empty); the sound jumps there anyway.

Tested (headless x64sc, `vice/out/fitwork/warpbench2.py`, 100 M cycles, median
of 3): reSIDfp in warp 11.1x real time before, 19.6x with FastSID in warp (=
FastSID chosen, 20.0x); reSID 20.1x. x64: about 22x before, 61.3x now. What
limits warp after this (`vice/out/fitwork/warpbench3.py`): in x64sc its
cycle exact chip emulation itself (24.8x with no drive and sound off; the
1541 costs about 17 %, the SID now about 2 %); x64 reaches 107x without drive
and sound. With a noise voice on voice 3 read by a
C64 loop, `$D41B` keeps changing and `$D41C` stays at sustain before, during
and after warp; the log shows one switch each way and none with the option off
(`vice/out/fitwork/montest/warpsidtest.py`).

Not while recording: as long as a sound recording device is open (VSID
WAV / MP3 export in "Fast (warp)" mode, `-warp` with `-soundrecdev`, a
recording started from the menu), warp keeps the chosen engine, so the file
has the chosen engine and its filter settings. `sound_open` checks this
again after it has opened the recording device, so the order (warp first or
recording first) doesn't matter. Found when every reSIDfp filter setting gave
the same headless warp render; plain warp still runs FastSID (3.2 s against
5.0 s for the same run).

## 21. Linux: one-command build script

Files: `vice/build/linux/build.sh`, `vice/build/Makefile.am`, `README.md`

**Why:** the repository has no `configure` (it is generated by `autogen.sh`),
so `./configure && make` after cloning fails, and a user asked why autogen
isn't run automatically. Git can't run anything on clone or pull.

**What:** `vice/build/linux/build.sh`, run after cloning and after every
`git pull`: `--deps` installs the Debian/Ubuntu build packages (other
distributions get the list), it checks the tools, runs `autogen.sh` when
`configure` is missing or older than `configure.ac`, `autogen.sh` or a
`Makefile.am`, configures in `vice/out/linux` (with `--enable-gtk3ui
--with-fastsid --enable-midi`; extra options after `--`, a change of options
configures again), builds and installs into `~/.local` (`--prefix`,
`--no-install`, `--clean`, `--jobs`). README: "Build on Linux"; the macOS
instructions get `--with-fastsid` (FastSID in warp, HardSID USB reads).

Tested in WSL (Ubuntu 24.04) from a fresh clone: first run 1 min 45 s
(autogen, configure, build, install), second run 5 s (nothing to regenerate);
the installed x64sc runs with the GPU shader and FastSID in warp.

## 22. Sound: retry a failing sound device instead of switching sound off

Files: `src/sound.c`

**Why:** a Linux user had no sound after a fresh start until they went to the
sound settings: "Enable sound emulation" was unticked. VICE switches sound off
for good (and unticks it) on any sound device error; at startup PulseAudio /
PipeWire may not take the stream yet, so one early failure was enough.

**What:** errors of the playback device (opening, writing, flushing) close it
and VICE tries again 1, 2, 3, 4 and 5 s later, with sound left on; the log
says so ("Trying again in 2 s (2 of 5)", then "The sound device works
again"). Only after 5 failed retries does it give up as before (dialog, sound
off). After 10 s of working sound, or when the user switches sound on, the
count starts over. A device that doesn't exist, SID engine errors and the
recording device are handled as before.

Tested (headless x64sc, the WAV file device pointed into a folder that doesn't
exist yet, `vice/out/fitwork/montest/soundretrytest.py`): the folder appearing
after 3 s gives two retries, then the device opens and sound stays on; a
folder that never appears gives five retries 1..5 s apart and then the old
"giving up". Builds on Linux (WSL).

**Windows too (2026-11-30):** `vice\build\windows\build.cmd` finds MSYS2
(`C:\msys64` or `MSYS2_ROOT`) and runs `vice/build/windows/build.sh` in its
MINGW64 shell: `--deps` installs the MSYS2 packages (pacman), then the same
autogen / configure (the release options) / build steps in `vice\out\windows`,
and `make bindist` to a ready-to-run folder `GTK3VICE-3.11-local-win64`
(`--name`, `--no-dist`, `--clean`). README: "Build on Windows".
A committed `.gitattributes` now keeps every clone LF, whatever
`core.autocrlf` says: Git for Windows checks out CRLF by default, and VICE's
build then fails ("generated infocontrib.h contains content that is not valid
iso-8859-x"); `*.cmd`/`*.bat` get CRLF; the 69 files upstream keeps as CRLF
are left alone. Tested from a fresh clone with Git for Windows' defaults:
first run 8.5 min, second run 18 s, the folder has the same 1226 files as the
release zip and x64sc starts.


## 23. reSIDfp-grue: the fork's reSIDfp under its own name; VSID-only player

Files: `src/sid/sid-resources.c`, `src/arch/gtk3/widgets/sidsoundwidget.c`,
`src/arch/gtk3/widgets/mixerwidget.c`

**Why:** the fork's reSIDfp has a different 6581 filter model, settings and
chip profiles from upstream's reSIDfp (sections 6 and on). A listener comparing
the two needs to see which one plays.

**What:** the engine is shown as "reSIDfp-grue" in the SID model list
("6581 (reSIDfp-grue)", also when it is the only engine), the SID settings
headings and the mixer sliders. Resource and command-line names are unchanged
(`SidEngine` 2 = reSIDfp), so settings files and scripts still work; texts such
as "the reSIDfp default" still mean upstream's values.
Since section 24 the engine list shows engines only ("reSIDfp-grue"); SID #1's
model is chosen in the SID table.


## 24. Multi-SID: $D400 sharing, stereo panning, per-SID chip profiles; clearer SID settings

Files: `src/sid/sid.c/.h`, `src/sid/sid-resources.c/.h`,
`src/sid/sid-cmdline-options.c`, `src/sid/residfp.cc`,
`src/lib/libresidfp/src/` (Filter6581, FilterModelConfig6581, SID),
`src/c64/psid.c`, `src/sid/hardsidusb.c`, `src/hardsidusb.h`,
`src/arch/gtk3/widgets/` (sidsoundwidget, sidenginemodelwidget,
sidfilterpresets, vsidmixerwidget, settings_hardsidusb, settings_usbsid
(new)), `src/arch/gtk3/uisettings.c`, `src/arch/gtk3/uivsidwindow.c`,
`src/arch/sdl/menu_sid.c`, `doc/vice.texi`

**Why:** extra SIDs could only sit at addresses of their own, always played
hard left/right, and all used SID #1's filter settings, so two different 6581s
(or a 6581 and its fitted profile next to another chip) couldn't be heard
together. VSID ignored a tune's own SID setup. And the SID settings had grown
into one long page: three engine entries per engine, profile import/export
buttons squeezed next to one list, the USBSID-Pico options at the bottom of
the SID page, and SID #1's model only "above" in the engine list.

**What, sound:**

- **Several SIDs at $D400:** an extra SID can share an address with SID #1 or
  another SID; all of them get the writes (e.g. two chips playing the same
  tune, one per side).
- **Stereo panning:** `SidPanning` on: each SID at its own pan, `SidPan`,
  `Sid2Pan` ... `Sid10Pan` (-100 left .. 100 right, e.g. -30/+30). Off: the
  classic layout, SID #1 left, SID #2 right, ...
- **VSID takes the SID setup from the tune header** (2SID/3SID: the extra
  SIDs' count, addresses and models) and puts the user's own extra SIDs back
  for the next single-SID tune.
- **Per-SID reSIDfp 6581 chip profiles:** `Sid2Profile`/`Sid2ProfileData` ...
  `Sid10Profile`/`Sid10ProfileData` (`-sid2profile`, `-sid2profiledata` ...).
  An extra SID is "Same as SID #1" or has a profile of its own. Changes to a
  SID's own values apply while it plays (no chip restart: sample-identical to
  starting with the new values, tested headless); values out of range are
  clamped to the sliders' limits.
- `SidProfile`: the name of SID #1's last chosen profile, so the settings show
  it again after a restart (it doesn't change the sound).

**What, settings (GTK3), less cluttered and clearer:**

- **One entry per engine** (Fast SID, ReSID, reSIDfp-grue, HardSID USB,
  USBSID-Pico ...) instead of "6581 (reSIDfp-grue)", "8580 (reSIDfp-grue)",
  "8580 + digi boost (reSIDfp-grue)" and so on. **SID #1's model** is chosen
  in its own row of the SID table: 6581 or 8580 with a **Digi boost** tick box
  (8580 only); switching engine keeps the model if the engine has it. Pages
  without the SID table (VIC-20, Plus/4, PET, CBM-II, DTV) get a "SID model"
  row. `SidEngine`/`SidModel` and `-sidenginemodel` are unchanged.
- **One SID table** (Settings > Audio > SID and the VSID main window): for
  each SID its address, model, 6581 profile and pan, and an **Edit...** button
  per SID: SID #1's opens its filter window (all sliders, capacitors, curve,
  saved settings), an extra SID's opens sliders of its own that change only
  that SID, live, with "Copy SID #1's settings" and "Save as profile...".
- **Import profile... / Export profile...** in one row under the table;
  Export asks which SID's settings go into the file (SID #1 or an extra 6581
  with settings of its own).
- **HardSID USB page:** each socket has its chip and the **address** it plays
  (the SID at that address); "Plays" shows the SID or why a socket is silent.
  One "HardSID USB" engine entry (the model doesn't matter for it). The old
  "which socket each SID plays on" and "auto: a 6581 tries ..." settings are
  gone (`SidHardSIDUSBSocket<n>`, `SidHardSIDUSBPrefer6581/8580`,
  `-hsusbsidN`, `-hsusbprefer*`); new: `SidHardSIDUSBSocketAddress1-4`,
  `-hsusbaddress1-4` (socket 1 plays $D400 by default).
- **USBSID-Pico page:** its read mode, stereo mode, buffer diff and buffer
  size moved off the SID page to a page of their own, next to HardSID USB.
  Upstream's multiboard board order list (d2f1413b61, `SidUSBSIDBoards`,
  shown with more than one board) is on this page too, not on the SID page
  (merge 2026-12-07).
- **USBSID-Pico boards listed only while USBSID-Pico is the engine**
  (Max Vilkki's 549662b668, taken 2026-12-13): listing runs libusb over every
  USB device, which on macOS opens other SID hardware in use as well.

Tested headless: classic two-SID output bit-identical to before, the profile
checks, live profile changes, the HardSID USB socket mapping (log of every
case, a SID added while running; `vice/out/multisid/hsusb/hsusb_test.py`), and
`SidProfile` load/save. The new GTK windows and the HardSID USB mapping on a
real unit are not tested yet.

## 25. Releases: macOS and Linux packages built by GitHub

Files: `.github/workflows/release-packages.yml`, `.github/workflows/crt-shaders.yml`

**Why:** the Windows zip is built by hand; Mac and Linux users had to build
from source. The macOS source-build checks ran on every push and failed
whenever GitHub had no macOS runner free (a failure mail with nothing
compiled).

**What:** when a release is published, GitHub builds a macOS arm64 `.dmg`
and a Linux amd64 `.tar.gz` (Ubuntu 24.04) from the release tag with
muhmi's `vice/build/github-actions/package-gtk3.py` and attaches them to the
same release, next to the Windows zip. The `.dmg` is ad-hoc signed, not
notarised: macOS asks for permission on the first start. It can be run by
hand for an existing tag (Actions, "Release packages"). The CRT shader and
macOS source-build checks now run only on published releases or by hand.


## 26. reSIDfp-grue: faster 6581 filter with fitted profiles (same output)

Files: `src/lib/libresidfp/src/` (Filter.h/.cpp, Filter6581.h, Filter8580.h,
FilterModelConfig.h, FilterModelConfig6581.h/.cpp, FilterModelConfig8580.h/.cpp,
Integrator6581.h/.cpp, Integrator8580.h/.cpp)

**Why:** the fitted chip profiles switch on the fork's extra 6581 model
features (mixer/summer spread, Vth offset ...), which made reSIDfp about 2.5x
slower than with upstream's defaults; that costs CPU when the profiles play and
slows the profile fits.

**What:** each voice's mixer level is computed once per cycle (the mixer spread
needed it twice), and the Vth-offset integrator keeps its VCR gate voltage in a
small memo table (it depends on one value that stays in a narrow range while a
sound plays; cleared when the cutoff changes). The arithmetic is unchanged:
output is bit-identical to before (checked on the four fit test programs with
seven profiles and the defaults), about 14 % faster with a profile.

Second round (2026-12-13), still bit-identical: the per-cycle filter code no
longer makes virtual calls (the integrators' `solve()` and the voice DC lookups
are inlined; `Filter::clock` is compiled once per integrator type), the summer
spread is inlined and uses stored reciprocals of the input count, the two
op-amp load tables are one interleaved table, and the Vth-offset gate memo keys
on the cutoff voltage (it used to be emptied on every cutoff write) with 16384
entries: its hit rate on cutoff-sweeping music rises from ~60 to ~85 %. SID
part 9-13 % faster for the 6581 and the profiles (60 s of Wizball), checked
sample by sample against the previous build on six tunes with all profiles,
stock 6581 and stock 8580. A cheaper op-amp load formula was tried and
dropped: on the R4AR profiles a last-bit float difference grows through the
filter feedback. Profile-guided optimisation gave nothing measurable.


## 27. Settings in the fork's own file (vice-grue.ini)

Files: `src/arch/shared/archdep_defs.h`, `src/resources.c`

**Why:** the fork used upstream's settings file (`vice.ini` on Windows,
`vicerc` elsewhere). Saving settings in the fork wrote its own settings
(reSIDfp-grue chip profiles, CRT shader, pacing ...) into the file a stock VICE
on the same computer also reads, and the two overwrote each other's choices.

**What:** the fork's settings file is `vice-grue.ini` on Windows (`vice-gruerc`
on Linux and macOS, `sdl-vice-grue.ini` / `sdl-vice-gruerc` for the SDL UI), in
the same places as before (the user's VICE config directory, or next to the
emulator for a portable install). When it doesn't exist yet, the fork reads
upstream's file once, read-only, so existing settings carry over; saving then
writes only `vice-grue.ini`. Each emulator does this for itself (section 78).
The stock VICE file is never written by the fork.
A settings file given on the command line (`-config`) works as before.

## 28. Pause while another program has the focus (PauseOnFocusLoss)

Files: `src/arch/gtk3/ui.c`, `src/arch/gtk3/uisettings.c`

**Why:** a tester asked for it: switching to another program left the emulation
(and its sound) running in the background.

**What:** a new setting `PauseOnFocusLoss` (off by default; command line
`-pauseonfocusloss` / `+pauseonfocusloss`; checkbox "Pause when another program
has the focus" at the bottom of the settings dialog). While it is on, VICE
pauses when no VICE window is the active one, and goes on when one is again. A
200 ms timer looks at the windows, so moving between VICE's own windows
(settings, monitor, file dialogs) never pauses, and a quick switch away and back
doesn't flicker the pause. Only a pause it made itself is undone: a pause the
user set stays. Turning the setting off while it has paused goes on at once.


## 29. reSIDfp-grue: 8580 deep bass (measured cutoff DAC bit weights)

Files: `src/lib/libresidfp/src/Filter8580.cpp`

**Why:** VICE's 8580 played the kick-drum bass of tunes like Fortress of
Narzod 1.5-3 dB too weak, and the whole sound about 1 dB too bright, next to
real chips (heard by ear and measured on the dry SID output).

**What:** the 11 bits of the filter cutoff register switch in transistors
that reSIDfp treated as exact doubles of each other. Measured on three 8580R5s
(a lab test program held at each cutoff, with the dry SID output recorded),
the real bits are weaker than that: about 11 % for the low bits (cutoffs
1-24), easing to about 4 % for the top bits. So at the lowest cutoffs the
filter sat about 11 % too high. Each bit now has its measured weight
(`DAC_BIT_WEIGHT`). The cutoff then matches the chips within about 1 % over the
measured range (FC 4-2047), the held bass at cutoff 8 within 0.2 dB, and on the
dry recordings of two tunes the 30 Hz band moves from -1.7 / -2.6 dB to
0.0 / -0.9 dB. Tune scores (lower is closer to the chip): 1.906 -> 1.732 and
2.024 -> 1.744 on the two chips. Computed when the cutoff register is written:
no cost per cycle. The 8580 filter curve setting still works on top of it.

The 8580's resonance is now 5 % weaker (`RES_STRENGTH_8580 = 0.95`, applied
under the Resonance strength setting, whose 1.0 now means the measured chips).
Chosen by ear on tunes (Doped Pigs) and by the tune scores (1.725 / 1.739).
Not modelled: the real chips' resonance also fades as the cutoff rises (Q 2.49
at cutoff 8, 2.29 at 512, about 1.8 at 1792; a 470 pF run shows it follows the
cutoff register, not the audio frequency). A series resistance in the
integrator reproduces that on test tones but scored worse on tunes and was not
preferred by ear.

## 30. reSIDfp-grue: 8580 envelope DAC, pulse+triangle, output noise, filter paths (Golem)

Files: `src/lib/libresidfp/src/SID.cpp`, `Filter.h`, `Filter8580.h`,
`WaveformCalculator.cpp`, `Noise.h`

**Why:** Golem (Wacek) didn't sound right on the 8580 next to real chips
15 and 23 ("more audible frequencies than bass"). Measured with lab test
programs on the same chips (register replays of the tune, voice by voice,
and single-step envelope and waveform tests). The user chose this set by ear
from a clip page (real chip / VICE main / noise only / fixes / all).

**What, all 8580 only (the 6581 and all 6581 profiles render sample-identical):**
- **Output noise at the chips' level.** reSIDfp adds a little white noise to
  every output sample; on the 8580 it was 12 dB above the real chips' noise
  floor, so quiet passages and release tails had hiss the chips don't have.
  Level 5 -> 3 (`setNoiseLevel`). Alone, this moves Golem's score 4.57 -> 3.80.
- **Measured envelope DAC** (256-step table `envDAC8580`, lab program 39): not
  an even staircase; near the top every other step goes the wrong way, the
  lowest levels are up to 2.6x an ideal DAC (a low rumble in releases that
  VICE lacked). Level 0 = silent.
- **Pulse+triangle combined waveform** refitted to the chips' level against
  pulse width (Golem's voice 3 sweeps it; VICE was 5-9 dB off at $B00-$D00).
- **Filter routing DC** (`routeDC`): switching a voice into or out of the
  filter thumps as softly as on the chips (VICE's step was 3.8x too big).
- **Unrouted voices into the filter input** (`unroutedExcess`): while a voice
  is routed, the others reach the filter input a little; Golem's low-voice
  onsets were 13 dB too loud at 400-800 Hz without it.
- **Routed voices past the filter** (`routedThru`, and the oscillator leak for
  routed voices only): the chips keep the treble of a filtered note while it
  fades. Caution: a lab test with a filtered voice at full cutoff does not show
  this leak, so it may be standing in for something else (VICE's resonance peak
  at low cutoff sits ~7 % lower than the chips'); kept because it sounds closer.

Tune scores (lower = closer; the scorer now also corrects a slow timing drift):
Golem chip 15 4.57 -> 2.53, chip 23 4.59 -> 2.86 (chip 23 against chip 15 is
2.07); Narzod + Doped Pigs chip 15 1.73 -> 1.54, chip 16 1.74 -> 1.74;
Tchernobyl's Tears 1.81 / 1.80. Cost: a few more operations per cycle on the 8580.

## 31. reSIDfp: added output noise can be turned off (SidResidOutputNoise)

Files: `src/sid/sid-resources.c`, `sid-cmdline-options.c`, `residfp.cc`,
`src/arch/gtk3/widgets/sidsoundwidget.c`

**Why:** the user asked for it: reSIDfp adds a little background noise to its
output, like a real chip's own hiss (the 8580 at the measured chips' level,
section 30), and some listeners want a completely clean output.

**What:** resource `SidResidOutputNoise` (1 = on, the default; 0 = off),
options `-residoutputnoise` / `+residoutputnoise`, and a check box "Add the
chip's background noise (reSIDfp)" on the SID settings page (reSIDfp engine
only). Off sets reSIDfp's noise level to 0, so silence is digital silence. On
renders sample-identical to before (checked on the 6581 and the 8580).

## 32. reSIDfp-grue: 8580 settings and 8580 chip profiles

Files: `src/lib/libresidfp/src/` (`Filter.h`, `Filter8580.h`,
`FilterModelConfig8580.*`, `SID.*`), `src/sid/sid.h`, `sid-resources.c`,
`sid-cmdline-options.c`, `residfp.cc`,
`src/arch/gtk3/widgets/sidsoundwidget.c`, `sidfilterpresets.*`

**Why:** the user asked for user-changeable 8580 parameters, fitted to the
recorded 8580s (chips 15, 16, 23 = grue's, 20 = Rixa's, 27 = Trurl's), and for
8580 volume-register samples ("some 8580s can play samples") to be emulated.

**What:** three new resources, used by every 8580 SID (reSIDfp's 8580 filter
config is shared, so they are global, like `SidResid8580FilterCurve`):

- `SidResid8580Resonance` (`-resid8580resonance`, 500..2000, 1000 = the model
  as it is): the resonance strength x1000.
- `SidResid8580SwitchDC` (`-resid8580switchdc`, -500..500, default -205): the
  DC step when a voice is routed into the filter (the click; section 30's
  measured value is the default, 0 = reSIDfp's original click).
- `SidResid8580SampleLevel` (`-resid8580samplelevel`, -200..200, default 0): a
  DC term proportional to the volume register, so samples played through
  $D418 are quieter (positive) or louder (negative). 0 = as before (about
  -13 dB re a full voice); +40 = chips 15 and 23 (-26 dB, lab program 48 and the
  SID test's digi section).

Sliders for them in the 8580 filter box, and an "8580 chip profile" list there
with its own resources (a 6581 profile never changes the 8580 settings, nor the
other way round): "reSIDfp default", "8580R5 5092 grue" (chips 15 + 23: sample
level 40), "8580R5 3488 grue" (chip 16: cutoff 516, switch DC 0, sample level
31; Narzod + Doped Pigs score 2.043 -> 1.986), "8580R5 0689 Rixa" (chip 20,
from its SID test only: cutoff 552, resonance 0.77, sample level 33) and
"8580R5 1489 Trurl" (chip 27, SID test only: resonance 1.10, sample level 25).
With the defaults every render is sample-identical to before (6581 and 8580).

**2026-12-23, the 8580 list where people look for it** (a tester found no 8580
profiles in the release): it was only in the settings page's "Edit..." window,
and VSID had none; its table showed "(6581 only)" in the profile column, right
after the model's tick box, so the row read "Digi boost (6581 only)". Now the
SID table's column is "Chip profile" in both, and each SID's row has the list
of its own model. VSID's filter window has the 8580 list too, and the machines
without a SID table (Plus/4, PET, ...) have it on the page. All 8580s still
share their settings, so every 8580 row shows the same profile (the tooltip
says so). Files: `src/arch/gtk3/widgets/sidsoundwidget.c`,
`vsidmixerwidget.c`, `sidfilterpresets.c`.

## 33. Default sound: the average 6581 and 8580; CRT curvature 20 %

Files: `src/sid/sid-resources.c`, `sid.h`, `sid-cmdline-options.c`, `residfp.cc`,
`src/arch/gtk3/widgets/sidfilterpresets.c`, `src/video/video-resources.c`

**Why:** the user asked for VICE to sound like the average chip out of the box
(the "6581 average (16 chips)" and a new "8580 average (5 chips)" profile as
the defaults), and for a milder default screen curvature.

**What:**

- reSIDfp's factory defaults are the average chips: the 6581's filter settings
  from "6581 average (16 chips)", and the 8580's from "8580 average (5
  chips)", the mean of the five recorded 8580s' profiles (cutoff 514,
  resonance 974, filter-switch DC -137, sample level 34). The list
  `residfp_average[]` in `sid-resources.c` sets them after the resources are
  registered; `SidProfile` defaults to "6581 average (16 chips)".
- Stock reSIDfp's values stay the **profile base**
  (`sid_residfp_profile_base()`): a chip profile, profile file, saved filter
  setting or per-SID profile that leaves a setting out still gets stock
  reSIDfp's value, so every profile sounds as before. The 6581 list's empty
  profile is now called "reSIDfp stock"; the 8580 list adds "8580 model,
  reSIDfp sample level" (the 8580 default of 3.10-gsync-26), and every 8580
  profile names all four 8580 settings.
- `VICE_RESIDFP_STOCK_DEFAULTS=1` in the environment keeps stock reSIDfp's
  defaults (the fit tools set it, so their scores stay comparable).
- Older settings files: VICE saves only settings that differ from their
  default, so a file that chose a profile lacks the settings that were at
  stock reSIDfp's value. On the first reSIDfp start with such a file
  (`SidResidDefaults` 0), each chip model whose settings show a choice (a
  value other than the average's, or a 6581 profile other than the average)
  gets stock reSIDfp's value back for every setting still at the average's, so
  it sounds as before; untouched files get the average chips. Then
  `SidResidDefaults` = 1 is saved with the file.
- `CRTShaderCurvature` default 30 -> 20 %.

## 34. SX-64 chip profile: the 2200 pF filter caps in profiles (profile level 3)

- Commodore fitted the **SX-64** with 2200 pF SID filter capacitors (the C64
  has 470 pF), a known fault for the 6581: the cutoff sits much lower. VICE
  already had the setting (`SidResid6581OldCaps`, reSIDfp's CAPS2200); it is
  now a **chip profile setting**, so a profile can be a chip in an SX-64.
  Every profile that doesn't name it sets it to 0 (470 pF), so the other
  profiles sound as before.
- **Profile level 3** (`SID_PROFILE_LEVEL`, first release 3.10-gsync-28):
  only files that use the setting need it; the existing profile files stay
  level 2.
- **Per-SID profiles** (`SidNProfile` / `SidNProfileData`) carry it too: a
  SID with its own profile gets its own caps at init, and a change from the
  per-SID editor rebuilds that chip's filter tables. Tested headless: SID 2
  with the profile as its own matches SID 1 with the same values set
  globally sample for sample (both on $D400).
- **New profile "6581 4383 Trurl SX-64"** (2026-12-16; chip 28, a MOS 6581
  CBM 4383, KOREA AH414554, recorded by Trurl with SID TEST V13 in an SX-64
  with its original caps). The recording's lowpass floor at FC 0-256 is about
  -27 dB re the unfiltered voice (470 pF chips about -18), as 470 pF
  profiles rendered with the 2200 pF caps. Started from "6581 1283 grue"
  with the caps held at 2200 pF, everything else fitted with the
  least-squares fitter: test error 1.04 -> 0.30; lead notes of the music
  part and Wizball without octave drops. No tunes recorded on the chip.
  19 6581 profiles now.
- **New profile "6581 4383 Trurl"** (2026-12-17): the same chip 28, moved by
  Trurl into a C64 (board 250407 rev C, the normal 470 pF caps) and recorded
  with SID TEST V13 again. Its cutoff there is 5-7 times higher than in the
  SX-64, so the chip gets a profile for each board. The SX-64 profile with
  only the caps set to 470 pF already scores 0.220 on the C64 recording (it
  scores 0.30 on its own SX-64 recording); fitted from there: 0.220 -> 0.087,
  lead notes and Wizball as the chip. No caps setting named, so it needs no
  newer release than level 2. 20 6581 profiles now.
- **New profile "6581R3 4885 Trurl"** (2026-12-17; chip 29, a MOS 6581R3 4885
  PHILIPPINES BH467850 HC-30, recorded by Trurl with SID TEST V13 in a C128D).
  The brightest chip measured: the lowpass is already open at low FC. Started
  from "6581R3 0686 grue" (chip 12), fitted with the least-squares fitter:
  test error 0.245 -> 0.064; lead notes and Wizball as the chip. No tunes
  recorded on the chip. 21 6581 profiles now.
- **New profile "6581 3384 Trurl"** (2026-12-17; chip 30, a MOS 6581 CBM 3384
  TAIWAN GH315557, recorded by Trurl with SID TEST V13 in a C64). A sister
  serial of chips 7 and 8 (the oscillating and the latching 3384) that works
  normally; dark at low FC, then a steep rise. Started from "6581 3384 grue"
  (chip 9, the same date code), fitted with the least-squares fitter: test
  error 0.457 -> 0.079; lead notes and Wizball as the chip. No tunes
  recorded on the chip. 22 6581 profiles now (the row is in libresidfp's
  `chip_profiles_6581.inc`, section 36).
- **New profile "6581 3084 Trurl"** (2026-12-17; chip 31, a MOS 6581 3084
  TAIWAN GH293109, recorded by Trurl with SID TEST V13 in a C64). A dark chip
  with no revision letter (R3 die by measurement), almost the cutoff curve of
  "6581R4AR 3789 Trurl". Started from that profile, fitted with the
  least-squares fitter: test error 0.170 -> 0.134; Wizball clean. The chip
  drops an octave on two lead notes of the test's music part; the profile
  does not. No tunes recorded on the chip. 23 6581 profiles now.
- **New profiles "6581R3 4785 Trurl" and "6581R3 0486S Trurl"** (2026-12-17;
  chips 32 and 33, recorded by Trurl with SID TEST V13 in the C64 of chips 30
  and 31). 4785 (PHILIPPINES IH463851): dark at the bottom, nearest chip 21;
  started from "6581R3 4885 Rixa": test error 0.206 -> 0.158, lead notes
  0.68 -> 0.50 dB, Wizball clean. 0486 S (PHILIPPINES BH025114, Trurl's first
  SID; Antti Lankila measured a Trurl 0486S in 2008 and this chip is within
  0.3 octave of that curve): almost chip 2's curve; started from "6581R3 4885
  grue": test error 0.280 -> 0.237, Wizball clean; the chip's strong octave
  drops on two lead notes are not reproduced. 25 6581 profiles now.
- **New 8580 profiles "8580R5 4587 Trurl", "8580R5 3987 Trurl" and "8580R5
  4388 Trurl"** (2026-12-17; chips 37, 38, 39, recorded by Trurl with SID TEST
  V13; 37 on the DualSID board of chips 26/27, 38 and 39 in C64Cs). From the
  SID test only, as chips 20 and 27: cutoff from the LP/BP crossing, resonance
  from Q at res 15 (both relative to chip 15 measured with the same tools),
  sample level from the digi section (`sid8580/lpbp8580.py`, `res8580.py`,
  `digi8580.py`), filter-switch DC not measured (-205). 4587: the brightest
  measured 8580 (cutoff 445, ~10 % above chips 15/23), resonance 1060, samples
  -16 dB (level 15). 3987: cutoff 510, the strongest resonance (1140), samples
  -19.5 dB (27). 4388: an 8580 that plays samples - volume-register samples
  at -10 dB re a voice, louder than reSIDfp's own 8580 (-13 dB) and 6-17 dB
  louder than the other measured 8580s, so the first negative sample level
  (-22); cutoff 545, resonance 1110. Renders with these values checked against
  each chip (cutoff within 1 % of chip 15's match, Q scaled as asked). The
  "8580 average (5 chips)" default is unchanged. 9 8580 profiles now.
  `tests/TestChipProfiles.cpp` checks for at least 6 8580 profiles.
- **New 8580 profile "8580R5 2187 Trurl"** (2026-12-17; chip 40, recorded by
  Trurl with SID TEST V13 in a C64G; the same method): cutoff 440 (~11 % above
  chips 15/23, like the 4587), resonance 990, samples -20.4 dB (level 29).
  At res 15 its cutoff drops ~7 % (the other chips' stays), which no setting
  models. Render check: cutoff 97.8 % (chip 15's match 98.1 %), samples -20.2
  dB. 10 8580 profiles now.
- **New 8580 profile "8580R5 3691 Trurl"** (2026-12-18; chip 41, CSG 8580R5
  3691 25, recorded by Trurl with SID TEST V13 in a C64C; the same method):
  cutoff 465 (~6 % above chips 15/23), resonance 1200 (Q at res 15 1.20 of
  chip 15's, now the strongest measured; the 3987's description no longer says
  so), samples -20.9 dB (level 31). At res 15 its cutoff drops ~4 %, not
  modelled. Render check: cutoff 98.3 % (chip 15's match 98.1 %), samples
  -21.0 dB. 11 8580 profiles now.
- **"6581R4AR 5286 Trurl" refitted to SID TEST V13** (2026-12-18; chip 24):
  Trurl recorded the whole V13 test on it again, in the same C128 and setup.
  The chip now reads brighter around the cutoff knee than on 8 Dec (LP/HP
  crossing at FC 1024 6.8 kHz, was 5.8; chip 25, re-recorded the same day,
  matches its old take within 2 %). On the V13 lead test the old profile
  dropped three notes an octave where the chip doesn't. Refitted with the
  least-squares fitter: test error 0.369 -> 0.136, the lead notes as on the
  chip (its own undertone on the top note included), Wizball burst
  -37.8 dB. "6581R4AR 4486 Trurl" (chip 25) stays: its refit to the V13
  retake barely moved (0.243 -> 0.240).
- **New profiles "6581R4AR 3586 codise", "6581R3 4785 codise", "8580R5 0488
  codise" and "8580R5 3688 codise"** (2026-12-23; chips 42, 44, 43 and 45,
  recorded by codise with SID TEST V13 in a C64E with a SIDFX, a 6581 and an
  8580 at a time). 3586: dark, nearest chip 13; started from "6581R4AR 3488
  grue": test error 0.352 -> 0.121, Wizball clean; chip 13's VoiceDC
  300 fitted worse (0.131), so it is stock's. The chip
  dips on one lead note (-37 dB), the profile does not. 4785: type and date
  handwritten underneath (chip 32, a 4785, has the same underside code);
  started from "6581 2383 grue": test error 0.231 -> 0.119, Wizball
  clean. The 8580s from the SID test only, as the others: 0488 cutoff 506,
  resonance 760, samples -19.5 dB (level 27); 3688 cutoff 562, resonance 830,
  samples -22.4 dB (level 34); switch DC not measured (-205). Render checks:
  cutoff 97.5 / 97.1 % (chip 15's match 98.1 %). All three 8580s recorded on
  a SIDFX (these and "8580R5 0689 Rixa") have a soft resonance, 0.76-0.83 of
  chip 15's, and no other is below 0.99: probably the board, not the chips;
  the 0689's description says so now. No tunes recorded on these chips. The
  averages don't include them. 30 6581 and 13 8580 profiles now.

## 35. reSIDfp: crash fix, summer and mixer table indexes clamped

- The fork's additions to the filter's sums (the 8580's switch DC and
  oscillator leak, the unrouted excess, the routed-through path) could take
  an index out of its summer or mixer table. With every input routed into
  the filter (`$D417` low nibble `$F`) and no filter mode (`$D418` = `$0F`)
  the 8580 read before the mixer's one-entry table: x64sc stopped with an
  access violation after about 3 s (found first in flipSID, 2026-12-16).
- Both indexes are now clamped to their table (`Filter::tableIndex`). Indexes
  inside the tables, and so the sound, are unchanged: renders of SID TEST
  (120 s) with the SX-64 profile, chip 13's profile and the 8580 are
  identical sample for sample before and after.
- residfp-grue has the same change (98361db).

## 36. Chip profiles in the library (libresidfp), with a call to apply one

- The chip profile rows moved from the GTK3 `sidfilterpresets.c` into
  `src/lib/libresidfp/src/chip_profiles_6581.inc` and `chip_profiles_8580.inc`,
  unchanged (plain C rows `{ "name", "values" }`, the 8580's with their
  tooltip). `sidfilterpresets.c` includes them into its tables: preprocessed,
  it is the same file as before, so the profile lists and values are as
  they were.
- The library has them too (`ChipProfiles.h`): list the profiles of a model,
  find one by name, read a "Resource=value;..." string as VICE does (unnamed
  values stock reSIDfp's, VICE's ranges clamped, unknown names skipped) and
  `applyChipProfile(sid, name)`, which makes the calls of `residfp_init()`
  for a chip with its own profile, in their order. A program that uses the
  library alone (residfp-grue, flipSID) gets the profiles and the same sound
  without VICE's code. New test `tests/TestChipProfiles.cpp`: every row's
  names are known settings, parsing and clamping, and a profile renders the
  same whatever profile was applied before it.
- A new profile is now one row in the library's file.

## 37. Default sound: the averages of every recorded chip (22 6581s, 10 8580s)

Files: `src/lib/libresidfp/src/chip_profiles_6581.inc`, `chip_profiles_8580.inc`,
`src/sid/sid-resources.c`, `sid.h`

**Why:** the user asked (2026-12-18) for the averages to use every recorded
chip: since section 33 the test has 6 more working 6581s and 5 more 8580s.

**What:**

- "6581 average (16 chips)" -> **"6581 average (22 chips)"**: the same method
  (diag/avg_profile_fit.py, mapfit/polish_avg.py in vice/out/fitwork/filtertest)
  on chips 2-6, 9-13, 18, 19, 21, 24-26 and 28-33 (chip 28 by its C64 take
  with 470 pF caps; its SX-64 row left out of the medians). Cutoff map fitted
  to the 22 chips' average curve (error 0.039 octaves, was 0.065): the
  average chip reaches 2/4/8 kHz at FC 687/837/1023 (16 chips: 732/879/1067),
  stock reSIDfp at 488/638/875, brighter than 15 of the 22. Other settings the
  medians (MixerSpread 634 is new in the row: the median of the profiles now
  that most of them have one), with SummerShift 6 -> -94 and ResonanceQ
  1022 -> 978 against the two octave-dropping lead notes: worst lead note -52
  dB (was -45), Wizball #4 -39.4 dB (real chips -39.2). Then five values
  moved by 1 (ResonanceQ 979, VoiceRange 1544, OpampGain 891, K3 -243, K8
  -217; checked again: the same -52.1 / -39.4 dB) so that no chip profile
  holds a new average value (see the migration below).
- "8580 average (5 chips)" -> **"8580 average (10 chips)"**: the mean of the
  ten chips' values, cutoff 497 (was 514), resonance 1037 (974), sample level
  24 (34; the mean is 25, chip 39's -22 pulls it from 30, and 25 is chip
  27's value), switch DC still -137 (measured on chips 15/23/16 only).
- These are VICE's factory defaults (`residfp_average[]`, now 27 settings
  with MixerSpread) and `SidProfile`'s default name.
- Settings files saved with the 16/5-chip defaults (`SidResidDefaults` 1)
  lack the settings that were at those values. On the first reSIDfp start
  each chip model whose settings show a choice gets the old average's value
  back for every setting now at the new average's (the table's `v1` column;
  stock reSIDfp's for MixerSpread), so a chosen profile or moved slider
  sounds as before; untouched files get the new averages and an old average
  name becomes the new one. Version-0 files move to stock as before. Then
  `SidResidDefaults` = 2. The migration tells a setting left at its default
  from a saved one by the value, so no chip profile may hold a new average
  value that differs from the old one: the first version had seven such
  (e.g. "8580R5 1489 Trurl" sample level 25 = the 8580 mean, which the
  migration moved to 34), fixed by moving the averages by 1; the table's
  generator now refuses a collision. Tested by sound on the headless build
  (6581 and 8580): a v1 file that moved one slider off the old average
  renders byte-identical to a file with every value (18 6581 / 2 8580
  settings restored), and differs without the move; v1 files that chose
  "8580R5 1489 Trurl" (different before the fix), "6581 2383 grue", "6581R3
  0486S Trurl" or "6581 1283 grue" render as with every value; untouched
  v0/v1 files render as the new defaults. The old name becomes the new one
  only for a model that wasn't chosen.
- flipSID's own profile table (`grue_chip_profiles.inc`, generated by its
  `tools/grue_presets/update_grue_presets.py`, which maps the old names)
  needs the new names when it takes the next residfp-grue commit.

## 38. Dark, medium and light average 6581 profiles

Files: `src/lib/libresidfp/src/chip_profiles_6581.inc`

- Three new 6581 profiles, each the average of one group of the 22 chips in
  "6581 average (22 chips)", grouped as the sidtest VSID page groups the
  profiles (cutoff at FC 1024: dark below 2 kHz, light 12 kHz or more):
  **"6581 dark average (3 chips)"** (chips 10, 18, 31), **"6581 medium
  average (13 chips)"** (chips 2, 4, 9, 11, 13, 19, 21, 24-26, 30, 32, 33) and
  **"6581 light average (6 chips)"** (chips 3, 5, 6, 12, 28 by its C64 take
  with the normal caps, 29).
- Made as the 22-chip average was: every setting the median of the group's
  chip profiles, then the cutoff map fitted to the group's average cutoff
  curve (every chip's newest full recording): error 0.026 / 0.040 / 0.053
  octaves. The dark group's plain medians gave Wizball #4 a false undertone
  (-35.4 dB, its three chips' own profiles -38.7..-41.2), so three of its
  settings moved off the medians (VoiceRange, OpampGain, WaveOffset) and its
  cutoff map was refitted after. Undertone checks: lead notes -46.1 / -49.2
  / -50.4 dB, Wizball #4 -37.5 / -39.7 / -40.1 dB (real chips -39.2).
- Plain profiles: VICE's defaults and the settings-file migration don't
  change.

## 39. GPU CRT shader: S-Video signal emulation (experimental)

Files: `src/video/render1x1svideo.c`, `src/video/video-render-palntsc.c`,
`src/video/video-resources.c`, `src/video/video-cmdline-options.c`,
`src/video.h`, `src/arch/gtk3/widgets/videorenderfilterwidget.c`,
`src/arch/gtk3/widgets/crtshaderwindow.c`

The picture as a monitor shows it from the machine's S-Video (luma + chroma)
output, after the `c64_svideo` shaders of the Denise emulator (by PiCiJi,
public domain). "S-Video signal (experimental)" on the GPU CRT shader page, off
by default. Experimental: the PAL decoding is not right yet.
While on, it replaces "VICE's CRT emulation underneath". For the chips with a
PAL/NTSC output (VIC-II, VIC, TED).

It runs on the CPU, in new C code in place of the 1x1 PAL/NTSC renderer. As in
Denise the signal has two samples per pixel. In the GTK3 UI both reach the
shader: the frame is twice as wide, still with one row per raster line
(`video_half_pixel_scale()`), and the renderers pass that on in the shader
constant `hscale` (formerly padding), so that the picture's shape, halation and
misconvergence stay the same. The shader interpolates smoothly between the half
pixels, without its usual sharp pixel edges. Without S-Video the output is
byte-identical to before. Other UIs average the two samples. For every raster line:
VIC-II clock stripes in the luma, random line offset, luma rise and fall time,
noise, band limiting filters for luma and both chroma components, then the PAL
delay line. Denise's phase error and Hanover bars are VICE's odd line phase
and offset, which apply here too, as do the colour settings and the delay line
type of the CRT page. PAL blur doesn't: the filter length takes its place.

| Resource                      | Range  | Default | Meaning                              |
|-------------------------------|--------|---------|--------------------------------------|
| `CRTShaderSVideo`             | 0/1    | 0       | S-Video signal emulation             |
| `CRTShaderSVideoBandwidth`    | 1-21   | 9       | filter length, half pixels (odd)     |
| `CRTShaderSVideoLumaRise`     | 10-40  | 20      | luma rise time, 1/10 pixel           |
| `CRTShaderSVideoLumaFall`     | 10-40  | 12      | luma fall time, 1/10 pixel           |
| `CRTShaderSVideoStripes`      | 0-250  | 105     | VIC-II PHI0/RAS/CAS stripes          |
| `CRTShaderSVideoLumaNoise`    | 0-100 %| 0       | luma noise                           |
| `CRTShaderSVideoChromaNoise`  | 0-100 %| 0       | chroma noise                         |
| `CRTShaderSVideoJitter`       | 0-100  | 0       | random line offset, 100 = up to 1 % of the width |

Command line options have the same names in lower case
(`-VICIIcrtshadersvideo`, `+VICIIcrtshadersvideo`).

Different from Denise:
- No AEC and BA stripes (about 1 % of the luma at Denise's defaults): VICE's
  frame buffer doesn't carry those signals.
- One strength for the PHI0, RAS and CAS stripes instead of three.
- Lines are shifted by the real border colour, not wrapped around.

## 40. GTK3: window size presets, picture size kept with the status bar's controls

Files: `src/arch/gtk3/ui.c`, `src/arch/gtk3/actions-display.c`,
`src/arch/gtk3/uimachinemenu.c`, `src/arch/gtk3/directx_renderer.c`,
`src/arch/gtk3/opengl_renderer.c`, `src/arch/shared/uiactions.{c,h}`

- "Window size" in the Preferences menu: 50, 100, 200, 300, 400, 500 and 600 %.
  100 % is one emulated pixel per screen pixel, also with double size or the
  GPU CRT shader on; the aspect ratio setting applies to the width. The window
  leaves fullscreen or maximized first and is never made larger than the
  screen. Actions for hotkeys: `window-size-50` ... `window-size-600` (no
  default keys).
- VICE's natural size is the smallest a window can have. A smaller preset
  lowers that; the preset is kept in `Window0Scale` / `Window1Scale` (0 = none)
  for the next start. "Restore display state" sets it back to 0.
- Fixed: hiding the CRT or mixer controls (tick boxes in the status bar) or the
  status bar shrank the window to its smallest size. Now the window grows by
  the height of the controls, as far as there is room below it, and gets its
  old size back when they are hidden.

## 41. Linux packages: settings survive moving the package

Files: `src/arch/gtk3/widgets/base/resourcefilechooser.c`,
`src/arch/gtk3/widgets/base/widgethelpers.{c,h}`,
`src/arch/gtk3/actions-help.c`, `src/arch/gtk3/widgets/logfilewidget.c`,
`src/arch/shared/archdep_get_vice_docsdir.c`

By Max Vilkki (HardSID USB repository, 86cb1c9f27).

- A ROM or keymap picked in VICE's own machine data directory was saved with
  its full path, which failed once the unpacked package was moved or replaced
  by a newer one. When `VICE_DATADIR` is set, as the Linux package's start
  scripts do, the file is now saved by name alone. Files elsewhere, drive ROMs
  included, keep their full path.
- `VICE_DOCDIR` in the environment gives the manual's directory (not on
  Windows).
- For packages that change GTK's environment (an AppImage): `VICE_HOST_ENV`
  lists the changed variables, and the manual and the log's directory open with
  the user's own values (`VICE_HOST_<name>`).

Tested with the Linux package built in WSL: a Kernal picked in the package is
saved by name and loads after a move, a BASIC ROM elsewhere keeps its path.

## 42. REU: swap timing as on a real 17xx (x64sc)

Files: `src/c64/cart/reu.{c,h}`, `src/c64/c64memsc.c`,
`src/viciisc/vicii-cycle.{c,h}`

- How a swap behaves around the pauses for the VIC-II (bad lines, sprites) was
  worked out from the reference data of VICE's `testprogs/REU/reutiming2`,
  recorded on real units: a read in the first cycle with BA low is held, a byte
  is read again when BA goes low between its read and its write or when the
  pause is longer than a bad line, and a transfer whose last read falls in that
  first cycle gives the bus back earlier.
- With the newer VIC-II (C64C) a DMA read from a CIA in a cycle with BA low gets
  the RAM below it; with the older one it gets the CIA.
- `e`, `e3`, `e4` to `e6`, `f3`, `f4`, `g3`, `g4` pass with `-model c64c` and
  their `-m2` versions with `-model c64`; before, all but `e-m2` and `e3-m2`
  failed. The picture of `d3` now matches its reference. The `-m2` programs hold
  the data of the older VIC-II, so each set passes on its own model only.
- Copying from the REU to the C64 around a VIC-II pause (worked out from the
  pictures of `c`, `c2`, `d`, `d2` and `badoublewrite`):
  - When the VIC-II takes the bus just as the copy starts, the first byte is
    written in the first cycle with BA low, and once more after the pause.
  - When the last byte would fall in that cycle, it is written after the pause.
  - When the copy ends right before it, the CPU waits for the whole pause.
  `c2`, `d` and `badoublewrite` now match the pictures of real machines; `d2`
  does on the older VIC-II and is off in one byte's width on the newer one. `c`
  is off in one line below the last bad line, where nothing can hold up a write;
  that line of the reference picture is doubtful.
- x64 and x128 have no cycle-exact REU, and their
  timing is as before.
- What was wrong before: when BA went low between the read and the write of a
  byte, VICE wrote the byte it had read before the pause; the real REU reads it
  again, which takes one cycle more. The swap got ahead of the screen by a cycle
  each time. A swap between RAM and REU always moved the right bytes.
- xscpu64 uses the same REU code. 15 of the REU tests gave the same results and
  pictures there with the old and the new code.
- `d3` shows as failed in an automatic testbench run, because its exit snapshot
  comes before the screen has settled; a later snapshot matches the reference.

## 43. GTK3: the machine's running time in the status bar

By Jarno Heikkinen (jarnoh/vice-gsync, 18302fc878).
Files: `src/arch/gtk3/widgets/statusbarspeedwidget.{c,h}`

- A third line under the CPU speed and the frame rate, HH:MM:SS. In x128 only
  the VIC-II window has it, as with the frame rate.
- It is emulated time, counted from the system clock: it starts from zero at
  every reset (soft or hard), stops in pause, runs faster in warp mode, and the
  CPU turbo doesn't change it. Loading a snapshot brings back the snapshot's time.
- The status bar is a few pixels taller (9 in x64sc, 17 in VSID on Linux).

## 44. x128: LXA and ANE opcodes as on a real C128

Files: `src/c128/c128cpu.c`

- x128 had its own versions of these two undocumented opcodes: LXA (`$AB`) without
  the constant (`A & #n`), and ANE (`$8B`) with `$FF` at 1 MHz and `$EE` at 2 MHz.
- Measured on a real PAL C128 (8502), 65536 tries each, in C128 and C64 mode, at
  1 and 2 MHz: LXA always uses `$EE`, ANE `$EE` or `$EF` (bit 0 varies).
- x128 now uses the opcodes of the common 6510 core, as x64 does: `$EE` for LXA and
  `$EF` for ANE. `VICII/flibug/blackmail-ee` passes in C64 mode now.
- Only one machine was measured. These opcodes are unstable, and another 8502 may
  give something else.

## 45. x128sc: a cycle exact C128 emulator

Files: `src/c128/c128cpusc.{c,h}`, `src/c128/z80.c`, `src/viciisc/*`, `src/mainc64cpu.c`,
`src/6510dtvcore.c`,
`src/z80core.c`, `src/c64/cart/reu.c`, `src/c128/Makefile.am`, `src/Makefile.am`

- A new program beside x128, with the CPU and VIC-II code of x64sc. x128 stays as it was.
- C64 mode gives the results of x64sc in the VICE test programs.
- 2 MHz mode: the 8502 waits for I/O accesses and refresh cycles, the VIC-IIe shows what
  is on the bus, interrupts and the MMU registers have their 2 MHz timing.
- The VIC-IIe's test bit in `$D030`, with which programs change the number of lines. The
  picture starts again when the line counter rests on line 303, 304 or 305; lines 300-310
  are black.
- The Z80 runs in machine cycles with the VIC-IIe's wait states, takes its interrupts at the
  right time, and hands the bus to the 8502 and back in the measured number of cycles.
- REU transfers at 2 MHz, and at 1 MHz around sprite fetches. A transfer that starts or ends
  just when the VIC-IIe asks for the bus follows a C128 with a 1541 Ultimate-II+, with a test
  firmware whose REU timing was corrected after the tables of real 17xx units. The picture
  of `REU/reutiming2/c3` on it is not the reference for a C64, so x128sc fails that test.
  Whether the C128 or the Ultimate makes the difference is not known. x64sc keeps its rules.
- An interrupt right after `LD A,I` or `LD A,R` clears the Z80's P/V flag (x128 has this, too).
- Sprite collisions: a read of `$D01E` or `$D01F` clears the register at pixel 4 of the second
  cycle after it; collisions before that are lost, with their interrupt. (x64sc: section 50.)
- An instruction with a page crossing whose extra read is stopped by the VIC-IIe reads its
  register twice: `$D01E` or `$DC0D` is empty in the second read.
- The light pen's X position (`$D013`) is that of the older VIC-II.
- Measured, but not emulated: a REU transfer started by the Z80 does not stop it on the real
  C128, the Z80 takes the transferred bytes for instructions (here the transfer waits for the
  8502). A test program that handed over to the Z80 with the 8502 at 2 MHz crashed the
  computer (here it works).
- The rules are in the comments of `c128cpusc.c` and `z80.c`.
- Measured on one PAL C128 with the 8502 at 1 and 2 MHz and with its Z80, with test programs
  that log CIA timers from many start cycles; REU with a 1541 Ultimate-II+ (corrected REU timing, see above), not a 17xx.
  About 5,000 random test programs in C64 mode, at 1 and 2 MHz, give the same results on it.
  On an NTSC C128 the lost half cycles at 2 MHz were measured (one test program, 325 values):
  the same as here. The demo NTSC128 lands in a
  different place from start to start; it does the same on that real NTSC C128. The VDC is the same as in x128, not cycle exact.
- Settings are in the section `C128SC`, snapshots are only for x128sc.

## 46. x128: complete snapshots; REU transfer waiting for $FF00 in snapshots

Files: `src/c128/c128memsnapshot.c`, `src/c128/c128mmu.c`, `src/c128/z80.c`,
`src/6510core.c`, `src/6510dtvcore.c`, `src/z80core.c`, `src/c64/cart/reu.c`

- x128 snapshots lost C64 mode, the CPU port, the latches of the MMU's page pointers and the
  Z80's registers. They are in a new module `C128EXTRA`; older snapshots still load.
- A snapshot can be loaded while the other CPU is running.
- All emulators with an REU: a transfer that waited for the write to `$FF00` was lost.

## 47. x128: crash with RAM bank 3 (`$E0`-`$FF` in `$FF00`)

Files: `src/c128/c128mem.c`

- VICE's new table for opcode fetches (kernal traps, svn r46515, see section 16) was only
  filled for 224 of the MMU's 256 configurations. A program that selected RAM bank 3 made
  x128 and x128sc crash at its next opcode. The same loop is in official VICE.
- Found with random test programs in C128 mode (`$FF00` configurations, banks, common areas).

## 48. x128, x128sc: moved zero page and stack, and the RAM they change places with

Files: `src/c128/c128mmu.c`, `src/c128/c128mem.c`

When `$D507`-`$D50A` move page 0 or 1, an access to the target page goes to page 0/1 instead.
Three details were wrong, measured on a PAL C128 with 128K:

- The two pages only change places if the RAM bank in `$FF00` is the pointer's bank, and the MMU
  compares both bank bits. Bank 2 is bank 0's RAM, but not the same bank for this.
- Such an access follows the common RAM setting for the address the program uses: in common
  RAM it goes to page 0/1 of bank 0.
- x128's fast path to page 0 and 1 used bank 0 when the target page was in common RAM. Page 0
  is only common when the bottom is: with common RAM at the top, page 0 can be moved to `$1F000`.
- Still open: `testprogs/c128/z80/mmu_zp_sp` (VICE bug 1825) fails as before; the
  reason isn't known yet.

## 49. x128sc: REU reads of the I/O area while the VIC-IIe takes the bus

Files: `src/c128/c128mem.c`

- When the REU reads `$D000`-`$DFFF` in a cycle in which BA has just gone low (it happens in
  swaps), it gets the RAM below. x128sc did this for the CIAs only. On a PAL C128 with a 1541
  Ultimate-II+ it is so for the whole area: VIC-IIe, SID, MMU, VDC, colour RAM, CIAs, `$DE00`.
- x64sc keeps its rule (CIAs only, 85xx only): not measured on a C64.

## 50. x64sc: sprite collision registers, page crossings held by the VIC-II

Files: `src/viciisc/*`, `src/mainc64cpu.c`, `src/c128/c128cpusc.c`

Two rules of x128sc (section 45) now apply to x64sc as well, and the collision rule to every
emulator with this VIC-II code (xscpu64):

- A read of `$D01E` or `$D01F` clears the register at pixel 4 of the second cycle after it, a
  cycle later than before. Collisions before that are lost, with their interrupt.
- If the VIC-II stops the CPU in the extra read of a page crossing, the register is read twice:
  `$D01E`, `$D01F`, `$DC0D` or `$DD0D` is empty in the second read.
- Measured with a test disk on two PAL C64s by Trurl (boards 250425 and 250407): both give the
  results of the PAL C128 in the 900 cases for these rules; x64sc had 33 of them wrong. Now x64sc
  agrees with both in 1,619 of the disk's 1,620 cases. The 250407 behaves like a 6569R1: with that
  model set, its light pen interrupt agrees, too. For the newer chips see section 51.
- VICE's test program `spritevssprite` passes now.
- Snapshots of older versions still load.

## 51. x64sc: reading the interrupt flags in two special cycles

Files: `src/core/ciacore.c`, `src/viciisc/*`

Found with the same test disk on five PAL C64s (boards 250425, 250407, SX-64 251102, two C64Cs
250469 with an 8565 and new CIAs), run by Trurl:

- New CIA (6526A, 8521), all emulators: a flag that a read of `$DC0D` or `$DD0D` has seen doesn't
  show again in a read in the very next cycle. The CPU reads like that when the VIC-II stops it in
  the extra read of a page crossing. If the first read has bit 7 (the interrupt is enabled), the
  flag does show again, as before: VICE's `CIA/dd0dtest` expects that. The old CIA was right.
- 6569: when a sprite collision comes at the last pixel of a cycle, a read of `$D019` in that
  cycle has the collision's bit, but not yet bit 7. At pixel 1 it has both; pixels 2 to 6 were not
  measured. On the 8565 and the 8566 both bits come together, as before.
- x64sc now agrees with the three older machines in all 1,620 cases, and with the C64Cs in all but
  those that read the light pen's X position.
- The light pen's X position on the 8565 is as before (`$F1` in the test, as VICE's `lp-trigger`
  expects it). One of the C64Cs gives `$F2`, like a 6569, the other gives both.

## 52. x128sc: interrupts of a new CIA at 2 MHz and for the Z80

Files: `src/c128/c128cpusc.c`, `src/c128/z80.c`, `src/mainc64cpu.c`

- The interrupt of a new CIA (8521, 6526A) comes half a cycle earlier than that of an old one. The
  CPU at 1 MHz sees that as a whole cycle, and so did x128sc at 2 MHz and with the Z80.
- Measured with a test disk on a PAL C128 of Trurl (board 310381 rev 9). Its IRQs come as from a
  new CIA 1 and its NMIs as from an old CIA 2; with `-cia1model 1 -cia2model 0` x128sc has the
  timing of all its 208 tests now (one of them reads a byte that no chip drives). The NMI of a new
  CIA 2 is taken to be alike.
- With old CIAs nothing changes: same timing as the first C128.

## 53. x128, x128sc: when the VDC is busy, and its light pen registers

Files: `src/vdc/vdc-mem.c`, `src/vdc/vdc.c`, `src/c128/c128cia1.c`

`$D600` bit 7 (ready) came from a rough estimate: 43 cycles after an access in the picture, 4 in
the border, and a fixed time per byte for fills and copies. Now it follows the VDC's memory
accesses, as measured on a PAL C128 (8563, 16 KB):

- One memory access per character clock. Every picture line begins with the accesses of the
  display (R1 of them), then come the refresh accesses (R36).
- On the first line of a row the VDC begins to fetch the characters and attributes of the next row.
  With 80 columns and attributes that takes everything that is left for almost four lines: an
  access of the CPU can take more than 230 cycles.
- The CPU gets the rest: one access for a byte read or written through R31, for a write to R19 and
  for each byte of a fill, two for each byte of a copy. Other registers and the write to R18 never
  make the VDC busy.
- R1, R25 (text or bitmap, attributes) and R36 count, as on the real chip.
- 256 writes through R31 take 10,276 cycles on the real C128 and 10,270 in x128sc, on average over
  the frame; a fill of 255 bytes takes 556 and 555.
- A pulse on the light pen line (CIA 1 port B, bit 4) now puts the VDC's position into R16 and R17
  and sets `$D600` bit 6, when the line goes high again. Before, only a light pen device did that.
- Not measured: other VDC revisions and the 8568 of the C128DCR. The picture is drawn as before.

## 54. x128, x128sc: accesses while the VDC is busy

Files: `src/vdc/vdc-mem.c`, `src/vdc/vdc-snapshot.c`, `src/vdc/vdctypes.h`

An access, fill or copy took effect at once, so a program that doesn't wait for `$D600` bit 7
worked in the emulator and failed on a C128. Now each byte is read or written when the VDC gives it
its memory access. Measured on the PAL C128 of section 53 with 36 pairs of accesses, 13 to 76
cycles apart or right after each other, and with 8 cases at 2 MHz:

- A byte read through R31 was read in advance: after a write to R19, and after every access to R31
  from the next address. A write to R18 alone doesn't change what R31 gives.
- Two writes to R31, or two reads, while the first one still waits count as one: the first byte
  written is lost, or the same byte is read twice. A read and a write only read in advance.
- Changes of R18, R19, R24, R30 and R33 during a fill or copy work from the next byte on, and reads of
  R18, R19 and R33 show how far it is. It ends when the number of bytes done is R30. A read or
  write of R31 or R19 during a fill costs it a byte.
- After a copy, R31 holds the last byte copied. After a write to R31 it can be read back.
- Two accesses 2 cycles apart (2 MHz): the byte read in advance comes about 2 cycles after its
  memory access, and a byte that gets its memory access at once is never seen as busy.
- 8563: R28 bit 5 reads as 1, and R37 as `$FF`.
- What an access to R31 or R19 does to a running copy: see section 59.

## 55. x128, x128sc: VDC registers that change its memory accesses

File: `src/vdc/vdc-mem.c`

R1, R25 and R36 counted from the next line on. Measured on the PAL C128 of section 53 with 36 tests
(rows of 4, 8 and 16 lines, 40 to 80 columns, scrolling, registers changed just before a fill):

- R1, R25, R27 and R36 count at once. If attributes are switched off, or bitmap mode on, the VDC
  stops fetching them in the middle of a row.
- The end of the display part and of a fetch is where a counter equals R1. A smaller R1 at the
  wrong moment makes the VDC fetch on for hundreds of accesses.
- With an address step per row (R27 not 0) a row's fetch takes about 5 accesses more. With 80
  columns and attributes it needs a fifth line, and an access of the CPU can take 45 cycles longer.
- A running fill can use the first free access of a row, before the fetch begins.
- R16 (light pen row) is R4 + 1 in the lines of R5; it was 0.
- Known differences: some fills with R27, and some just after a change of R1 or from bitmap to text
  mode, end a line earlier or later than on the real chip (2 to 29 % of the fills in a test).

## 56. x128, x128sc: length of the VDC's frame with R5

Files: `src/vdc/vdc.c`, `src/vdc/vdc-mem.c`

Measured on the PAL C128 of section 53 with ten settings of R4, R5 and R9:

- R5 (vertical fine adjust) smaller than R9: the frame has R5 more lines. It had R5 + 1 more.
- R5 equal to R9: no more lines, as before.
- R5 greater than R9: the VDC misses the end of the frame and goes on until its row counter wraps,
  256 rows in all (2,048 lines with rows of 8). Before, that gave a normal picture.
- The KERNAL uses 0, so normal screens don't change. The 8568 was not measured.

## 57. x128, x128sc: length of the VDC's lines, interlace

Files: `src/vdc/vdc.c`, `src/vdc/vdc-mem.c`, `src/vdc/vdc-snapshot.c`

Measured on the PAL C128 of section 53 with 18 modes: characters of 6 to 30 pixels, lines of 32 to
256 characters, double width and interlace.

- A line is always R0 + 1 characters of the width in R22. Before, only R0 from 120 to 127 counted,
  and a character was always 8 pixels: 40 column modes with R0 = 63 had the right length by luck,
  because VICE left the 128 characters of the KERNAL.
- If R1 is more than the line has room for, the VDC fetches nothing and is always ready.
- Interlace: R5 gives half as many extra lines in each field, and the light pen's row is right.
- The busy times of sections 53 to 55 agree in all these modes, except a fill with double width
  characters of 30 pixels: the shortest ones take 295 cycles, 309 on the real chip. The mean is right.
- Loading a snapshot sets the length of the line again.
- A line is at least 128 pixels, so that a wrong value can't stall the emulator.

## 58. x128, x128sc: the light pen's row with smooth scrolling

Files: `src/vdc/vdc.c`, `src/vdc/vdc-mem.c`, `src/vdc/vdc-snapshot.c`, `src/vdc/vdctypes.h`

Measured on the PAL C128 of section 53 with nine settings of R24, R9, R6, R25, R27 and interlace.

- R16 shows the row of the scrolled picture: the counter begins each frame with R24's scroll, so the
  first row is that much shorter, and the lines left at the end of the frame are one more row.
  It showed the row without the scroll before.
- With a scroll larger than R9 the first row lasts until the line counter wraps at 32.
- The rows were fetched on the right line before, and the waiting times agree.
- Also measured, no change needed: R6 = 0, 1, R4 + 1 and more than that, blanking with R34 and R35,
  R7 larger than R4 (no sync).
- Not emulated: with R1 = 0 or 1 the real R16 stayed at 26 (R6 was 25). R17 counts as usual.

## 59. x128, x128sc: accesses to the VDC's memory while a copy runs

File: `src/vdc/vdc-mem.c`

Measured on the PAL C128 of section 53: a copy of 36 bytes, disturbed 13 to 76 cycles after its start,
768 samples with both target areas read back. Before, the emulator finished the copy first.

- A copy reads and writes a byte in turn. An access to R31 in between puts the source and the target
  address on the VDC's address bus at once, which gives source AND target.
- If the copy would read next, the access is done at that address, and both addresses go on from there
  together: the rest of the copy copies bytes to themselves.
- If it would write next, it does so, but goes on reading at source AND target.
- Data written to R31 while the copy puts a byte there is ANDed with it.
- A write to R19 changes the source address to source AND new target if the copy would read next.
  If it would write, the target address doesn't step on after that byte.
- Reading R31 during a copy gives the byte that was read 5 slots before.
- Known differences: in about 1 of 12 samples a copy stops one slot earlier or later in the line than on the real
  chip, so the other of the two cases happens. In the picture, the second byte written after a disturbed
  read is sometimes another value (the real chip has the last byte of the display there).

## 60. x128sc: the picture after the test bit of $D030

Files: `src/viciisc/vicii-cycle.c`, `vicii-draw-cycle.c`, `vicii.c`, `viciitypes.h`

Found with the demo "Risen from Oblivion" (Crest/Oxyron, VIC-II version): its last part rolled upwards and
was garbled, and the painting part lost about every third frame and had a thin black line. Both run the raster line counter with the
test bit several times per frame. Measured on the PAL C128 of section 53.

- The VIC-IIe makes bad lines on lines 48-247 only. x128sc ended this area only at the start of a line, so a
  counter that ran past line 247 in the middle of a line kept making bad lines up to line 0. They took
  cycles from the CPU, and the counter ran up to 6 lines too far.
- Line 0 resets the row's base counter (VCBASE) only, not the counter itself (VC).
- A text row that is still being drawn when the counter reaches the last line (311) ends there at once, also in
  the middle of a line: the chip reads $3FFF from then on. The rest of that line keeps the colours of the row's
  characters; the lines after it are drawn as usual in idle state. Before, the row went on and could move the
  next picture by one row. The demo has a pattern in $3FFF for this line.
- Test program: `d030test` (C64 mode, PAL C128, about 45 seconds) checks 2,560 values recorded on the
  real C128. All are the same now; 1,065 were wrong before.
- Two more programs read which byte of the bitmap is shown, with the sprite collision register, at up to 40
  places of that line. All 1,280 and 3,072 values are the same as on the real C128. The colours were compared by eye with a picture of the real C128.

## 61. x128, x128sc: VDC window on demand

Files: `src/arch/gtk3/ui.c`, `uistatusbar.c`, `c128ui.c`, `video.c`, `widgets/settings_video.c`,
`src/c128/c128-resources.c`

- `x128sc` (GTK3) starts without the VDC window (`C128HideVDC` is 1 by default there; `x128` still opens both).
- A **VDC** checkbox on the status bar, next to "CRT", opens and closes the window at any time. It does not change
  the setting.
- Settings, video settings of the VDC: "Show the VDC window (80 columns)" is the setting for the next start, and
  opens or closes the window at once. It replaces "Hide VDC display".
- If the C128 starts with 80 columns (40/80 key), the window opens anyway.
- The close button of the VDC window closes only that window. It quit the emulator before.
- The window isn't created on the screen until it is opened, so it doesn't flash at start.

## 62. Frame pacing follows the length of the frames

Files: `src/vsync.c`, `src/arch/gtk3/directx_renderer_impl.cc`, `directx_renderer.c`, `opengl_pacing.c`,
`opengl_renderer.c`, `metal_renderer_macos.m`, `render_queue.h`, `tests/pacing_sim.c`

- With VSync on, the frame pacing showed the frames at the normal rate of the machine (50.12 Hz on PAL). A program
  can change it: parts of "Risen from Oblivion" (C128) run at 59.9 Hz and 49.2 Hz with the test bit of `$D030`. The
  picture jittered there, and an interlaced picture made of two frames flickered unevenly.
- Every frame now carries its emulated time, and the next one is planned with the real length of the frame. A change
  works from the first frame. The slow measurement is only used for the speed of the emulator (for example 90 %).
- Frame doubling and the number of CRT beam subframes follow the real frame length too.
- Measured on Linux (OpenGL) over 11 seconds of each part, frames shown more than 2 ms off: 59.9 Hz part 559 of 583
  before (and 76 frames dropped), 0 of 659 now; 49.2 Hz part 54 of 540 before, 0 now. Normal PAL frames are paced as
  before. The DirectX and Metal versions use the same method, but were not measured.

## 63. Video recording: variable frame rate when a program changes the frame rate

Files: `src/gfxoutputdrv/ffmpegexedrv.c`, `src/screenshot.c`, `src/screenshot.h`,
`src/arch/gtk3/widgets/ffmpegwidget.c`

- The recorder gave frame n the time n / 50.12 s (PAL). In parts of "Risen from Oblivion" that run at 59.9 or 49.2 Hz
  (section 62) the picture got longer or shorter than the sound, about 12 seconds per minute at 59.9 Hz. Now every
  frame has the emulated time it ended at, also in GPU CRT shader recordings.
- MP4 and MKV files keep every frame once, at its own time (variable frame rate). A program that never changes the
  frame rate gives evenly spaced frames, as before.
- "Constant framerate (MP4, MKV)" in the recording settings, resource `FFMPEGConstantFramerate`
  (`-ffmpegconstantframerate`, off by default), gives the normal frame rate of the machine all the time, for video
  editors that can't use variable frame rate. Frames are then dropped or doubled in such parts. AVI and OGG files
  are always like this.
- Time in warp mode isn't in the file, also not in shader recordings, where the picture then ran behind the sound.
- A redraw of the window within a frame (monitor) put an incomplete extra picture into shader recordings. Now each
  frame is there once, the complete one.
- MKV files store times in whole milliseconds, so frames there are 16 or 17 ms apart at 59.9 Hz. MP4 is exact.

## 64. x128sc: swapped PAL colours on shifted lines

Files: `src/viciisc/vicii.c`, `vicii-color.c`, `vicii-resources.c`, `vicii-cmdline-options.c`, `vicii-snapshot.c`,
`viciitypes.h`, `src/video/video-color.c`, `src/video.h`, `src/arch/gtk3/widgets/settings_video.c`

- The last part of "Risen from Oblivion" (C128) shows the same picture twice. The scroll text says that the lower one
  has "eleven totally new colors", made by swapping red and green. `x128sc` showed both with the same colours.
- PAL inverts V, the red-green part of the colour, on every other line. The demo moves the line counter of the VIC-IIe
  with the test bit of `$D030`: by an even number of lines for the upper picture, by an odd number for the lower one.
  A simple monitor alternates by itself and only follows the signal slowly, so it shows the lower picture with V
  inverted. `x128sc` now models such a monitor, for all programs.
- "Swapped PAL colors on shifted lines" in the VIC-II video settings, resource `VICIIPALSwitch` (`-VICIIpalswitch`,
  `+VICIIpalswitch`), on by default. Off gives the normal colours everywhere.
- What a screen does with this signal depends on the screen. On one real PAL C128 a video scaler (Extron) shows both
  pictures with the same colours, and a CRT (S-Video) shows this part without any colour.
- Not measured: that the VIC-II takes the V switch from the lowest bit of the line counter, how fast a monitor
  follows (156 lines here; the demo needs more than 89), and the exact new colours, which are calculated.
- A single wrong line keeps its normal colours (the painting in the same demo has one per frame): a PAL monitor
  averages it with the line before.
- Screenshots of `x128sc` have a palette of 32 colours now, the second 16 are the swapped ones.
- Compared with the version before in nine parts of the demo: only the lower picture of the last part is different, and
  nothing is with the setting off.

## 65. x128sc: lines skipped by a short frame are black

Files: `src/viciisc/vicii.c`, `vicii-cycle.c`, `viciitypes.h`

- With the test bit of `$D030` the line counter runs fast and the sync comes early, so some lines are never drawn.
  `x128sc` kept the picture of an older frame there: "C128 Demo #2" had a brown strip near the bottom that is black on
  a PAL C128. These lines are now black.

## 66. x128, x128sc: page 0 and page 1 moved onto each other

Files: `src/c128/c128mmu.c`, `c128mmu.h`, `c128mem.c`

- Section 48 measured page 0 and 1 moved to other pages. New are the cases where the page 1 pointer (`$D509`) goes to
  page 0, or the page 0 pointer (`$D507`) to page 1. All 192 combinations of the two pointers (pages 0, 1, `$20`,
  `$21`), banks 0 and 1 and common RAM were measured on a PAL C128, reads and writes (`mmupage3.asm`).
- If the other pointer goes to the page of the access, in the bank of the configuration, the access goes to that other
  page and the page's own pointer is not used. This is so when the own pointer is for bank 0, or the configuration for
  bank 1. Before, the own pointer always won.
- A write to page 0 went to page 1 in some of these cases, while a read was right.
- Four combinations are still open: both pointers on page 0 in the same bank. There the real machine gives other
  results from run to run.
- Not measured: banks 2 and 3, the Z80 and C64 mode in these cases.

## 67. x128, x128sc: C128 cartridge images with 32 KiB blocks

Files: `src/c128/cart/generic.c`, `src/c128/cart/warpspeed128.c`

- The `.crt` files made for the C128 with a 1541 Ultimate (Mach 128, Warp Speed 128, The Servant, Basic 8 and others)
  have the whole 32 KiB ROM in one block. VICE refused them ("invalid CRT CHIP size: $8000"). They work now, as type 0
  (function ROM) and as type 1 (Warp Speed 128: function ROM that also shows at `$DE00-$DFFF`).
- With 32 KiB, `$DE00-$DFFF` shows the bytes of `$DE00-$DFFF` in the ROM, as in the 1541 Ultimate firmware. For the
  original 16 KiB cartridge nothing changes.
- Snapshots of a Warp Speed 128 cartridge now have both 16 KiB halves. Older snapshots can still be loaded.
- ROMs that need the command interface of the Ultimate (C128 Device Manager, CP/M U2 tools) start, but say that it is
  missing. Bank switching of images with more than one 32 KiB block isn't emulated: the first block is used.

## 68. x128sc: the PAL monitor gets back in step at the vertical sync

Files: `src/viciisc/vicii.c`, `src/viciisc/viciitypes.h`

- Since section 64 the family picture of "Risen from Oblivion" (the 60 Hz part) was green in its upper half. A real CRT
  on a PAL C128 shows normal colours on the whole picture (seen by the owner). "It's Grey(t)" and "C128 Demo #2" (both
  in C64 mode) had the same fault.
- These programs make frames with an odd number of lines, but move the line counter outside the picture, before the
  vertical sync. The modelled monitor needed 156 lines to follow. Now it gets back in step at the vertical sync.
- The last part of "Risen from Oblivion" moves the counter in the middle of the frame, so its lower picture keeps the
  swapped colours.
- "It's Grey(t)" says "16 grey tones instead of colours" in its scroll text: its author's monitor must have switched
  the colour off. That isn't modelled. A real C128 with a video scaler (Extron) shows it in colour.

## 69. x128sc: wrong bytes from the stack at 2 MHz

Files: `src/c128/c128cpusc.c`, `src/c128/c128mmu.c`, `src/c128/c128mem.c`, `c128mem.h`

- "Frantic Freddie II" worked in `x128sc` but crashed on a real C128. Its unpacker runs at 2 MHz with page 0 moved to
  page 1 (`$D507/8` = 1/0) and the stack page in bank 1 (`$D509/A` = page/1), and the configuration in bank 0. Then both
  MMU pointers want to give the address of the stack page, and at 2 MHz the right one isn't always in time.
- Measured on a PAL C128 (`fastwho.asm`, `fastwho2.asm`): the wrong byte comes from another page of bank 1, at the right
  offset. The number of that page is the right one with some of its 1 bits 0. The more 1 bits, the more wrong reads:
  pages like `$7F` or `$FF` are wrong in 9 of 10 reads, pages like `$10` never after an access to page 1.
- It happens only if the CPU's access before was also to page 0 or 1, at another address: `PLA`, `PLP`, `LDA $00FF,X`,
  `LDA ($FE),Y`. `LDA $0100,X` is right, and so are pushes, `JSR` and everything at 1 MHz, with the stack page in bank 0
  or with page 0 at home.
- `x128sc` does this now, always, with chances that were fitted to the measurements. The first time it writes a warning
  to the log, so that a programmer sees it before a real C128 crashes. `x128` doesn't do it.
- The same program run again gets the same bytes: they come from the clock.
- Not modelled: on the real machine the address of the code changes how often it happens (between 1/4 and 2/3 of the
  reads in the same test), and `INC $0100,X` loses a write now and then (2 of 100). Not measured: other C128s, NTSC, C64
  mode, common RAM at page 0.

## 70. x128sc: normal colours at all picture rates of the "Risen from Oblivion" family picture

File: `src/viciisc/vicii.c`

- The family picture changes its picture rate with the joystick in port 2 (31 steps, 50.6 to 63.3 Hz in `x128sc`). At
  about 20 of them `x128sc` showed the whole picture with red and green swapped (green). A real CRT on a PAL C128 shows
  normal colours, with only some green flashing at the top while the rate changes (seen by the owner).
- There the demo moves the line counter in picture line 23, above the picture. The modelled monitor (sections 64 and 68)
  now gets back in step anywhere from the vertical sync to line 51. The last part of the demo moves the counter in the
  middle of the picture and keeps its swapped colours.
- Monitors differ: the same CRT shows the last part without any colour. The setting `VICIIPALSwitch` turns the swapped
  colours off. The green flashing isn't modelled.
- The music of this part gets slower with the picture rate. That is the demo: it plays it once per picture. The real
  C128 does the same.

## 71. x64sc, x128sc: REU transfers around sprite 0 on NTSC

Files: `src/viciisc/vicii-cycle.c`

- When sprite 0 takes the bus, BA goes low late in the cycle and the REU still gets that cycle.
  The rule had the PAL cycle number, but the NTSC chips with 64 and 65 cycles per line check the
  sprites one cycle later, so it never worked there. Transfers that met sprite 0 were 1 to 9 cycles off.
- Measured on an NTSC C128 with a real REC (8726, 1 MB) by VanessaE. Copies in both directions and
  verifies at 1 MHz now agree with it in all measured start cycles, around bad lines and sprites. For
  x128sc this also confirms the rule itself, which came from a PAL C128 with a 1541 Ultimate-II+.
- Still different from the real REC: swaps that meet sprites or a bad line, by up to 4 cycles, and a CIA
  timer that the REU starts and writes again in the next cycle (it runs a cycle less).
- A real C128 crashed in REU transfers that are started at 2 MHz (twice, with this REC). x128sc
  follows the Ultimate there and does not crash.
- PAL is unchanged: the same results as before in all 174 tests of the REU measuring disk.

## 72. x128, x128sc: color changes in the middle of a VDC line

The VDC's picture is drawn a line at a time, when the line begins. A new color in R26 or a
switch of the reverse screen (R24 bit 6) used to show from the next line on. Now the rest of
the current line is drawn again from the place where the change shows (`vdc_line_changed()` in
`vdc.c`). Programs that don't change these registers while a line is on its way are drawn
exactly as before.

- **Measured** in the picture of a real PAL C128's 80 column output (8563, monochrome signal,
  averages of 150 and 200 frames): changes show in steps of whole characters. In the text they
  begin with the character of 3.9 slots before the write (the slots count the VDC's fetches,
  `SHOW_LEAD` in `vdc-mem.c`), for R26 and for R24 bit 6 alike. In the border R26 shows one
  character and 3 pixels further left; R24 bit 6 doesn't change the border.
- A change so late in a line that the beam is already back at the left edge shows in the next
  line, from that place on. What is left of it keeps the old value.
- Test programs: `midline.prg` (R26) and `midrev.prg` (R24) draw a slanted bar next to a ruler
  of text columns. The average picture differs from the real one by about 2 % of white. A part
  of this comes from the crystals: the real bar leans 0.01 character per line more, 80 ppm.
- All other registers, and characters or attributes changed in the VDC's memory, still show
  from the next line (or row) on.

## 73. x128, x128sc: which memory an interlaced VDC picture shows

In an interlaced bitmap VICE always let every second field go on where the field before it had
ended. A real C128 does that only in one case, so a plain 640x400 bitmap with all lines in order
showed other memory than the real machine. The old code also always started every second field of
a text over, and was one or two lines off with some row heights.

- **The rule** (`vdc_next_field_continues()` in `vdc.c`): both fields show the same memory from the
  start address on. Only with R6 = R4 (rows displayed up to the last one) and R5 = R9 (as many
  extra lines as a row has) every second field goes on after the last row of the one before, in
  text and bitmap: the one that shows the even lines of its first row. With R5 or R6 one smaller
  both fields start over. The interlaced pictures of VDC Mode Mania and `testvdc.prg` set exactly
  these values.
- With a late vertical sync (the field's first row begins during the sync pulse) the two fields
  were drawn swapped. They now have their right order.
- With R5 = 1 only one of the two fields has the extra line.
- **Measured** in the picture of a real PAL C128 (8563, 16 KB): 30 settings of R4, R5, R6, R7 and R9
  with a bitmap whose lines carry their number. All agree within one line of the interlaced
  picture. Three further settings with text were predicted by x128sc first and measured then: the
  same, also the uneven order of lines with 7-line rows.
- Rolling pictures, attributes and smooth scrolling with interlace: measured later, section 74.
- The pictures of 20 other VDC programs are the same as before; the VDC test disk gives the
  same result as before.

## 74. x128, x128sc: rolling VDC pictures, text and bitmap in one picture, more changes within a line

All of it measured in the 80 column picture of a real PAL C128 (8563, 16 KB).

- **Rolling pictures.** With R6 > R4 the VDC never goes back to the start addresses, with or without
  interlace: each picture goes on R4 rows (and the extra lines of R5) after the last one. With R6 = R4
  the characters and the attributes, not the bitmap, begin one row before the start address (scroll 0,
  R5 = 0 or R5 = R9); with R5 = R9 the picture goes on as well. About 80 settings compared: the steady
  ones have the right lines, the rolling ones move by the same number of bytes per picture.
- **Smooth scrolling with interlace:** text and attributes move up by as many lines of the interlaced
  picture as R24 says. A bitmap with an odd value has one field a line ahead and the other a line behind.
- **Text and bitmap in one picture.** The characters and the bitmap have one address counter
  (`row_begins()` in `vdc.c`). In bitmap mode it goes on after each line, in text mode when the
  characters of the next row are fetched. When R25 changes the mode in the picture the counter stays as
  it is. A row that begins as a bitmap fetches no characters: after a change to text the rest of it shows
  the characters fetched last. Text after a picture that ended as a bitmap begins one row before the start
  address, a bitmap after one that ended as text one line after it, no matter when in the vertical blank
  the mode was changed. VICE had two separate counters; all splits showed other memory than the real VDC.
- **Within a line** also R25 (bitmap, horizontal scroll) and R28 (character address) show from the same
  place on as R26 and R24.
- Still different then, solved in 75: R25 bit 6 (attributes), R1, R23 and R35 switched within a line.
  The 8568 is not measured. R5 > R9 with interlace: section 87.
- The pictures of 20 VDC programs and of 24 moments in 6 VDC demos are the same as before, also those of
  the distorter in Risen from Oblivion VDC V2. `testvdc.prg` differs: it uses R6 = R4 with R5 = R9.
  The VDC test disk gives the same result as before.

## 75. x128, x128sc: the VDC's row fetches, R1, R23, R34, R35 and the attributes within a line

Measured in the 80 column picture of a real PAL C128 (8563, 16 KB): 180 settings with random characters
and attributes, so that every row shows which addresses it came from.

- **Row fetches.** A row begins with two buffers changing places. While its first line is on its way, the
  characters and then the attributes of the next row are read into the buffer that is not shown. Only that
  moves the two address counters on (by R1 and R27; a bitmap moves the first one on after every line). What
  the mode doesn't need isn't read: the buffer keeps its old contents and the counter stays. The row below the
  picture reads the first row of the next picture. The rules of section 74 for the top of the picture
  follow from this, and the special cases for them are gone. The code is in `vdc_fetch_begins()`,
  `row_begins()` and `line_ends()` in `vdc.c`; when a fetch begins is decided by the slots in `vdc-mem.c`,
  the same that give the busy times.
- **Start addresses** (R12/R13, R20/R21) are taken when the first fetch begins: the characters' at the start of
  the vertical blank, the attributes' after the characters (about 45 cycles later with 80 columns), at the start
  of the blank for a bitmap with attributes. A bitmap's own address counts at least until 20 lines into the blank.
- **Attributes switched off while they are being read:** the fetch stops, and its counter stays as it is. The
  next row's fetch is so much shorter, and all rows after it are moved.
- **Text to bitmap in the middle of a line:** the address counter becomes itself ANDed with the address of the
  character's pixels, because both are on the bus.
- **R34 and R35** switch the picture off (black, border and all) and on, where the column counter is equal to
  them. The state stays over the end of the line. VICE only had the cases where whole lines are off. With the
  C128's own values (125 and 100) the left 33 pixels of the border are black, as on the real machine.
- **R1** ends the line where the column counter is equal to it, and the bitmap goes on from there.
- **R23:** the rest of a row is empty after the line where R23 was equal to the line counter. A shorter or
  longer value in the middle of a row changes nothing any more once that line is over.
- The column counter that is compared with R1, R34 and R35 is 3 characters ahead of the memory accesses.
- R1 or the attribute bit changed in every line, and fetches that miss their end: section 86. R5 > R9 with
  interlace: section 87. The 8568's picture is not measured.
- Checked: all rolling and interlaced pictures of 73 and 74 are the same or nearer to the real ones, and so are the
  text/bitmap splits, now also right at the edge of a row. In the pictures of 21 VDC programs and 6 demos only the
  black parts of the border are new, and two lines of `testvdc.prg`. The VDC test disk gives the same result as
  before.

## 76. All emulators: no hang on reset with a DigiMAX or DAC on the userport

Reset or power cycle hung the emulator (reported for x128sc on Linux) when a DigiMAX or the 8 bit DAC was on
the userport, at normal speed. A reset starts the CPU clock again, and the reset of the CIAs writes to the
userport device before the sound code is reset. The time since the last sound was then taken as almost 2^64
cycles, and the SID engine ran for them. `sound_run_sound()` in `sound.c` now notices that the clock went back.

## 77. CMD HD: an image that is always attached

- New resources `Drive8CMDHDImage` ... `Drive11CMDHDImage` (`-drive8cmdhdimage <name>` ...), in the drive
  settings as "CMD-HD image". The image is attached when the emulator starts and whenever the drive type is set to
  CMD HD, also from a loaded settings file. The drive is then reset, so HDDOS finds the disk.
- `-8` ... `-11` on the command line have priority. If the file is missing, the log says so and the setting is
  kept. An image detached by hand stays detached until the next start or change of the drive type.
- Each emulator has its own setting, like all drive settings.

## 78. All emulators: settings of the other emulators are not lost at the change to vice-grue.ini

The fork's own settings file (section 27) starts with the settings of upstream's file. But the first emulator that
saved created `vice-grue.ini` (`vice-gruerc`) with its own section only, and the other emulators then found that
file, no longer looked into `vice.ini` (`vicerc`) and started with default settings. CRT shader settings saved by
v3.10-gsync-24 or older were lost this way, too. Now an emulator without a section of its own in the fork's file
reads upstream's, if it has one there (`resources.c`). Settings that seemed lost come back, if nothing was
saved in that emulator since. Upstream's file is still only read.

## 79. GPU CRT shader window: one for each video chip, and panels that follow changes

- `x128` and `x128sc` had one shader window for both chips: while it was open for the VDC, opening it from the VIC-IIe
  window only brought the VDC's to the front (and the other way round), so it was easy to change the wrong chip. Now
  each emulator window has its own, and both can be open at the same time (`crtshaderwindow.c`).
- The settings page and the window can show the same chip, but a panel read the settings only when it was opened and
  then kept showing old values after a change in the other one. Panels now follow when they get the focus.
- A preset saved or deleted in one panel appears in the others, too (the presets are the same for all chips).

## 80. Drive settings page opens at once (GTK3)

- The page reads about 80 settings when it opens, and for each one it waited until the emulation gave up its lock: 0.2 s
  with sound, 1 s without sound (`settings_drive.c`). The CMD HD image fields (77) had added 8 of these waits. Now the
  page takes the lock once.

## 81. GPU CRT shader: dot mask with 1 pixel dots

- `CRTShaderMaskSize` 1 ("1 pixel (dot mask)"): the dots of size 2 are one pixel wide but two pixels high, at size 1 they
  are 1 x 1, the smallest a screen can show (magenta and green in a checkerboard). For windows that are small or on a
  screen with large pixels, where size 2 looks coarser than a real tube. The brightness is the same as with size 2.
- The aperture grille and the slot mask use size 2 with this setting. Best with the straight mask shape: the bent ones
  spread a dot over its neighbours.

## 82. CIA timer written in consecutive cycles, REU swaps against a real REC

- **CIA timer (all emulators, `ciatimer.h`):** the timer is loaded when bit 4 is still in the control register in the
  cycle after the write. A second write in that cycle decides it: without the bit the first one's load is lost, with it
  the timer is loaded a cycle earlier. Only the REU (and read-modify-write instructions) writes that fast. Measured on a
  C128 with all 4096 combinations of 4 writes in 4 situations: 16384 of 16384 equal, before 3140 were not.
- **REU (`x64sc`, `xscpu64`, `x128sc`, `reu.c`):** measured on VanessaE's NTSC C128 with a real REC (8726). It gets
  exactly one access after the VIC-II has pulled BA low. So the last byte of a swap is still written when BA goes low
  between its read and its write (2 cycles shorter), and when BA goes low late in the cycle of a write (sprite 0), the
  next read is done again after the pause (1 cycle longer, more when sprites follow). A copy from the REU that is to
  start in the first cycle with BA low writes its first byte early only when it has more than 2 bytes.
- VanessaE's disk: 78 of 78 tests equal in `x128sc` (63 before, with the CIA fix). VICE's REU tests give the same results
  as before. A 1541 Ultimate-II+ has other timing in these cases. Not yet measured: a C64 with a real REU.

## 83. C128: Finnish machine with the ROMs of the Swedish one

- **Finnish (`MachineType` 1)** now loads the KERNAL 318034-01, as Swedish does. Sweden and Finland had the same ROMs: that
  chip's label says "Ker.Sw/Fi", and one of the two Finnish KERNALs at zimmers.net is identical to the Swedish 325180-02.
- **The KERNAL it had until now (`kernalfi`) is a machine type of its own:** "Finnish (early kernal)", `MachineType` 8,
  file name in `KernalFI1Name` / `-kernalfi1`. It is an older version, without the 80 column corrections of 318020-04.
- **C64 mode:** both load the Swedish C64 KERNAL (325182-01), whose keyboard tables fit the Finnish C128 KERNAL's own. The
  Swedish and Norwegian machines now get theirs on every board, not only on a C128D/DCR. A C64 KERNAL chosen by the user stays.
- The settings said "Finish" instead of "Finnish".

## 84. x128sc: what the Z80 writes at 2 MHz also gets into another byte of RAM

- **Measured on a real PAL C128** (`z80.c`): while `$D030` bit 0 is on, RAM seems to be still written to when the Z80
  already puts out its next address. Which step of the system clock the write ends on decides where the byte goes, too:
  - one step: an OUT or a write to memory also changes (page of the next address):(low byte of the address written to);
  - the other step: a write to memory also changes the byte at the next address, mostly the next instruction, which then
    runs changed. An OUT does nothing there.
  - Reads are right, and nothing happens at 1 MHz.
- 22 test programs, all RAM compared afterwards: 19 equal (one of them crashes on both), in two the C128 missed the last
  try (it does it in 42 to 63 of 63 tries, `x128sc` always), one with code in the Z80's ROM differs.
- The C128 test disk now gives the result of Xander Mol's flat C128 in the two tests that differed. Not every C128 does
  it: Xander's C128D didn't, and the C128 of these measurements didn't three days earlier.
- Measured again with the cartridge port empty (the 1541U2+ only as a drive on the serial bus): the C128 does it then,
  too. The changed next instruction is always as here. The page in the first case is not: it is often a mix of the old
  and the new address ($52 for $56, $58 for $5C, $70 for $64, $7A for $76), the same each time with an empty port. With
  the 1541U2+ in the port it varies, and so do some bits of the byte. `x128sc` always takes the page of the next address.
- The log gets a warning the first time. CP/M 3.0 doesn't do such writes and works as before. `x128` is not changed.

## 85. PC-IEC: a folder of the PC as a fast drive (JiffyDOS, C128 burst)

- **New drive model "PC-IEC (directory)"** in the drive settings (GTK), with the folder below it, for the C64, C128,
  SuperCPU, Plus/4 and C64DTV emulators. It is the bus device VICE already had (`BusDevice8`=1, `FileSystemDevice8`=1,
  `Drive8Type`=0, `FSDevice8Dir`): choosing it sets these, choosing another model switches it off. Works as drive 8 to 11.
  A good setup is a 1541 as drive 8 for disk images and PC-IEC as drive 11 for the folder. Settings that do nothing for
  PC-IEC (true drive emulation, read-only, RPM, DOS expansion, CMD-HD, ...) are greyed out while it is chosen, and
  so are the bus device and its backend: choose another drive model to switch PC-IEC off.
- **It speaks JiffyDOS** (`serial-iec-device.c`): LOAD, SAVE, and reading and writing byte by byte. Only the computer needs
  a JiffyDOS KERNAL (not included). Written from the timing of the KERNALs, no code from any drive firmware.
- **It speaks the C128's fast serial protocol and burst LOAD**, with the C128's own KERNAL. Burst commands for sectors get
  an error, as a folder has none.
- Without either of them the normal serial protocol is used, unchanged.
- **The `.prg` at the end of file names is hidden** ("Hide .prg in file names", `FSDevice8HidePRG`, `-fs8hideprg`, also for
  9 to 11, default on, for every folder used as a drive): `game.prg` is listed as `GAME` and found as `GAME` and as
  `GAME.PRG`, also with `*` and `?`, for rename and scratch, and when a program saves over it. If there is a file `game`
  as well, both show their full names. SAVE makes new files without `.prg`, as before.
- 15 KB with LOAD / SAVE, in seconds: C64 normal 20.7 / 17.2, JiffyDOS 1.5 / 5.0; C128 normal KERNAL before 23.4 / 20.4,
  now 1.8 / 10.4, JiffyDOS 1.5 / 7.2.
- Not there: parallel cables, and loaders that put their own code into the drive. Use an emulated 1541 for those.
- Tested with a program that uses the drive in every way the KERNAL offers, on x64sc, x128, x128sc and xplus4 with both
  KERNALs, JiffyDOS with 100 random starts each, and next to emulated 1541, 1571 and 1581 drives. xscpu64 and x64dtv only with
  their normal KERNAL.

## 86. x128, x128sc: the VDC when R1 or the attribute bit changes in every line

Measured on the same real PAL C128 (8563, 16 KB): 252 settings, each with a pulse of 20 cycles in 150 lines following
one another, at one of 63 places in the line. The pulse switches the attributes on, or off, or R1 from 80 to 40, or from
40 to 80.

- **A fetch reads byte by byte** and ends when its counter (8 bits) is equal to R1, looked at right after each byte. If
  R1 changes so that the counter misses it, 256 more are read and all rows after it are moved.
- **The row buffers have 82 places.** After the last one a fetch goes on in the middle (41), so the first 41 characters
  of such a row stay right.
- **Each time the column counter meets R1** the refresh slots follow, also for the second time in a line.
- **A line where it never meets R1** has no refresh and no fetch, and no right border either: the characters go on. The next
  line shows the row buffers 2 characters further (not if it is the first one of a row), and a fetch that begins there
  puts its first byte in place 2.
- **A row without a fetch** shows what was in the buffer. x128sc fetched the row at once, and one byte too many.
- **Attributes switched off for a moment while the line is displayed** are not fetched for the next row either.
- How near it is, in cells of 8 pixels that are wrong (a cell that is wrong by chance counts half the time):

  | changed in every line | before | now | settings without a wrong row |
  |---|---|---|---|
  | attributes on | 1.4 % | 1.4 % | 58 of 63 |
  | attributes off | 7.0 % | 5.8 % | 43 of 63 (was 20) |
  | R1 80 to 40 | 30.1 % | 10.6 % | 28 of 63 (was 0) |
  | R1 40 to 80 | 20.3 % | 7.6 % | 21 of 63 (was 11) |

- Not exact: a pulse whose edge is within half a character of a decision. The real picture isn't the same from one run to
  the next there, and one wrong fetch moves all rows after it. Attributes switched off in every line while the
  attributes themselves are being fetched: section 87.
- Checked: the 180 settings of section 75 (three are nearer to the real pictures, the others the same), the VDC test disk
  (as near to the real C128 as before), and 98 VDC programs in x128sc and x128, three moments each without pressing keys:
  the same pictures as before.

## 87. x128, x128sc: more VDC registers changed in the middle of a line

Measured on the same real PAL C128 (8563, 16 KB): about 600 settings, each with a pulse of 20 cycles, in 150 lines
following one another or in one line only.

- **R22 (low half) and semigraphics (R25 bit 5)** count from the place in the line where they change. The whole line was
  drawn one way before.
- **R9 is compared twice.** The next row is fetched if the number of the next line was equal to R9 at any moment of a
  line. The row ends only if the line has the number R9 about 2.5 characters after its beginning. So changing R9 for a
  moment can fetch a row more, and the one before it is never shown.
- **R27 is looked at once per row** (twice with attributes: section 88; the whole rule: section 89), right after the last byte of the fetch, and added a row later, to the characters
  and the attributes. If it isn't 0, adding it takes 5 fetch slots, often in the next line, and only then the VDC looks at
  it again. With a pulse in every line every second row can be moved by that.
- **R36 (refresh)** ends the refresh where its counter (4 bits) is equal to it. If it gets smaller during the refresh, the
  counter can miss it and goes around once. It never ends in that line if R36 becomes 0.
- **R5 > R9 with interlace** misses the end of the frame as without it: 256 rows (1,024 lines per field with rows of 8
  lines and R8 = 3). VICE did that already.
- Already right: R24 (scrolling, reverse), R25 (scrolling), R26, R28, R11, R13, R15, R21, R23, and R36 getting larger.
- Wrong pixels in the pictures with a pulse in 150 lines, mean of eight places in the line (the capture itself has 0.3 to
  0.5 %):

  | changed in every line | before | now |
  |---|---|---|
  | semigraphics | 13 % | 5.6 % (1.5 to 2.4 % but for one place where the scaler loses the picture) |
  | R22 78 to 74, 74 to 78 | 9 % | 1.5 %, 1.9 % |
  | R9 7 to 3 | 37 % | 15 % |
  | R27 0 to 1 | 21 % | 13 % |
  | R36 5 to 0 | 2.8 % | 3.1 % |

- Not exact: an edge within a character of a decision, as in section 86; R27 with a pulse in every line before the end of
  the display (characters 50 to 83), where the real VDC adds it to every row although one pulse does nothing there; R27
  of a bitmap; the rows after a refresh that didn't end (the right ones are disturbed, but not in the same way).
- Attributes switched off in every line while they are being fetched: right already. An earlier version of this text said
  that the real VDC mixes the old attributes with the characters there. That was the scaler in front of the capture card:
  where the picture changes from frame to frame, it blends neighbouring lines. Measured again in colour through the RGB
  output, with a different byte for every character and attribute, and counting only lines that weren't blended: 97 % of
  9,588 lines in 20 settings show what x128sc shows, to two characters. Most of the others are the edge between old and new
  attributes about three characters away in some runs, or single lines that can't be read well.
- Not measured, because the display or the scaler loses the picture: changes that alter the length of a line (R0, R22 high
  half, double width), and the sync registers.
- Checked: the 252 settings of section 86 and the 180 of section 75 (the same as before), the VDC test disk
  (as near to the real C128 as before), and 98 VDC programs in x128sc and x128, three moments each without pressing
  keys: the same pictures as before.

## 88. x128, x128sc: when the VDC looks at R9, R25 and R27, to a tenth of a character

Files: `src/vdc/vdc.c`, `src/vdc/vdc-mem.c`

The CPU can reach the VDC in steps of about 2 characters only (one cycle at 1 MHz; the 8502 at 2 MHz and the Z80 give no
finer ones). But the VDC has a clock of its own, so its lines move against the CPU's by 0.12 characters each. The test
draws a slanted bar with that in every frame, which tells the place of the CPU's writes in that frame to about a tenth of
a character. Then a register is changed for 4 cycles (8 characters) in one line. Measured on the real PAL C128 (8563)
of the sections before, about 1,300 settings, 25 frames each:

- **R27 is added after each fetch**, not once per row: after the characters, and again after the attributes. What is
  added is the value the VDC saw after the fetch before. So with attributes switched on, the value seen after the characters
  goes to the attributes of the row, and the one seen after the attributes to the characters of the next one. Without
  attributes nothing changes (section 87).
- If R27 isn't 0, the 5 lost memory accesses come after the characters, before the attributes are fetched. After the
  attributes the VDC looks at R27 about 3 characters later, but the CPU can have these accesses.
- **R9 and the number of the next line** are compared from about 3.4 characters after the beginning of a line on, until
  about 2.5 characters into the next one. It was the whole line, so a change could count 3.4 characters too early.
- **Attributes switched off** (R25 bit 6) for the end of a line and the first 1.6 characters of the next one are
  fetched all the same.
- Right already: attributes switched off and on elsewhere, R36 getting smaller, the background colour.
- Wrong characters per frame (64 lines of 80), mean over all places in a line:

  | changed in one line | before | now |
  |---|---|---|
  | R9 7 to 3, line 2 of a row | 50 | 7 |
  | R27 0 to 1 with attributes, line 2 | 62 | 0.8 |
  | attributes off, line 0 | 18 | 5 |

- Not exact: windows of about one character at the edges of a decision; a write to R27 at one place (character 43 of the
  bar's scale) garbles one line of the real picture.
- Checked: the fills and writes of section 55 (36 tests, the same memory timing as before), the older settings of
  sections 75, 86 and 87 (one of them nearer to the real picture, the others the same), the VDC test disk (as near to the
  real C128 as before), and 98 VDC programs in x128sc and x128, three moments each without pressing keys. One picture
  differed once in x128sc, but was the same in nine more runs of each version.

## 89. x128, x128sc: how the VDC adds R27, measured in colour

Measured on the same real PAL C128 (8563, 16 KB) through its RGB output, with characters and attributes that can both be
read back from the picture. The scaler in front of the capture card blends lines where the picture changes from frame to
frame, so only lines that weren't blended count. In the new test R27 has another value (1, 2, 4 ... 128) in each of 8
lines: what is added to an address shows which line it was taken from. This replaces the rule for R27 of section 88, which
came from tests with R27 = 1 only.

- While a row is being fetched, the VDC notes if R27 isn't 0 **where the display part of a line ends** (column counter =
  R1). Then it waits for 3 memory accesses after the fetch, often in the next line, and adds what R27 is **then**. After the
  characters it gives up as soon as R27 is 0 there.
- If that wasn't noted, it adds what R27 is right after the last byte of the fetch.
- Adding R27 **takes the place of the last step of the address**, and that step goes to the next fetch: this one reads one
  byte more (it isn't seen) and its address ends one further. So R27 = 8 for the characters of one row only moves them by 7
  and the attributes by 1. With R27 always the same nothing changes: every row is R1 + R27 further.
- All 127 settings with a value for each line are as on the real C128, but for one at the edge of a decision, where
  x128sc's pictures alternate. (Rows that couldn't be read are not compared: in 5 settings.)
- With a pulse in 150 lines the lines that agree went from 28 % to 87 to 100 % at the places where the old rule failed
  (cycles 43 to 49). The older pictures of section 87, measured without colour: 13.1 % wrong pixels, now 3.0 %.
- The same with the values of the NTSC KERNAL (R0 = 126, R4 = 32, R7 = 29; only the CPU keeps its PAL clock): 62 of 64
  settings as on the real C128, 41 with the old rule; the other two are one CPU cycle off at an edge. The frame is as long
  as in x128sc: 264 lines, 59.65 Hz (16517.9 CPU cycles, x128sc 16516.7).
- Right already, measured again in colour: R9 7 to 3 (98 %; the 15 % of section 87 were the scaler's blending), and R36 5
  to 0 where the refresh isn't hit. Places where the scaler loses the picture can't be judged.
- Not exact: R27 going back to 0 just where the display part ends (the real VDC then loses a whole fetch now and then); a
  refresh that doesn't end (R36 = 0); R1 changed during a fetch, as in section 86; R27 of a bitmap.
- Checked: the 36 memory timing tests of section 55 (as near to the real C128 as before), the tests of section 88 with a
  change in one line, the settings of sections 75, 86 and 87 (only those with R27 changed, and they are nearer), the VDC
  test disk (as near as before), and 98 VDC programs in x128sc and x128, three moments each without pressing keys: the
  same pictures as before. (Four of the flickering VDC IHFLI pictures differed in the last run, but not in five more
  runs, where the old version now and then differs from itself too.)
- Section 91 has a simpler rule for the 3 memory accesses, and what was not exact here for R1 and bitmaps.

## 90. The dialogs for images remember their folder (GTK3)

- The dialogs for disks, tapes, cartridges, Smart attach, new disk and tape images and flip lists share the last used
  folder, and it is still known after a restart. Before, each dialog had its own, forgotten at exit, and those for new
  images and flip lists had none. The dialogs for SID files share another one.
- The folder is kept for each emulated machine in `last-folders.txt` next to the settings file, also when the settings
  aren't saved on exit.
- A file picked from the dialog's "Recent" list or its search counts too: its folder wasn't remembered before.
- New setting **Host > Environment > Start folder for opening images** (`MediaStartDir`, `-mediastartdir <path>`): with a
  folder there, the first dialog after each start of the emulator begins in it. It is also in the list on the left of the
  dialog, and Alt+Home goes there. Empty (default): go on from the folder used last time.
- A folder that doesn't exist any more is ignored.

## 91. x128, x128sc: VDC fetches that don't fit into a row, R27 of bitmaps, rows of one line

Measured on the same real PAL C128 (8563, 16 KB), in colour as in section 89. New tests: R1, R27, R36, R6, R9 and the
attribute bit changed for 4 to 8 cycles in one line of one row, R1 and R27 the same way in a bitmap, and 216 still pictures
with rows of 2 to 8 lines, where the characters and attributes of a row often don't fit into its memory accesses.

- **Each of the two row buffers has its own counter.** When a line ends before the column counter meets R1, the buffer on
  the screen goes on 2 places further, and only that one. If it was the last line of the row, the next fetch into that
  buffer begins at place 2.
- **A fetch of characters that is still running when a row begins** goes on in the other buffer, from its first place, and
  the first line of the new row is shown 2 characters off. That also happens when the last character came in the very last
  memory access for fetches of the row.
- **Attributes that aren't ready when a row begins** give way to the next characters, but the counter isn't reset: of these
  only as many are read as were missing from the attributes. (Rows of 3 lines, 80 characters: the rows begin at 0, 40, 120,
  160, 240 ...) x128sc finished the attributes first.
- **R27: every line loses one memory access for fetches** if R27 isn't 0 where its display part ends, and the value is
  added right after the last byte. This replaces the 3 accesses after the fetch of section 89: with 80 characters and rows
  of 8 lines it is the same until the characters are ready, with other heights it isn't. All results of section 89 stay as
  they are (126 of 127). The memory timing tests of section 55 with R27 set agree: when the CPU's block fills end fits 7 to
  9 accesses lost in each row on the real C128, 7 in x128sc now, and 5 before.
- **R27 of a bitmap** is looked at where the display part of each line ends, and not at the end of the line: there it is
  noted whether it is 0, and the value is added about one cycle later. If only one of the two is 0, the address goes on by 1
  or by R27 - 1.
- **Rows of one line (R9 = 0) show nothing at all**, and the blank bit of $D600 stays set, interlaced or not, whatever R1,
  R4, R6 and the mode are. A program that waits for the end of the blank waits for ever.
- Pictures with low rows: with R27 = 0 or 3, attributes on or off and R1 = 30 to 80, 167 of 168 are now as on the C128 but for
  the noise of the capture; before, up to 93 % of the characters were wrong in those whose fetches don't fit.
- An older test of R27 in a bitmap (section 87): 15.3 % wrong pixels, now 4.3 %.
- Right already: R36 (also 0), R6, R9 7 to 3 and the attribute bit changed in one line.
- Not exact: rows of 2 or 3 lines with R1 = 90 or 100 (better in section 92), attributes that don't fit there with R27 as
  well, edges within a cycle of a decision. Not measured: R9 changed to 0 and back within a picture, the 8568.
- Checked: the settings of sections 75 and 86 to 89 (as before or nearer), the 36 memory timing tests of section 55 (as
  before without R27, nearer with it), the VDC test disk (as near as before), and 98 VDC programs in x128sc and x128 at
  three moments each, without pressing keys: the same pictures as before.

## 92. x128, x128sc: the first row of a picture after fetches that didn't fit

From the recordings of section 91 (real PAL C128, 8563), without new measurements: with rows of 2 or 3 lines and 90 or 100
characters the rows of the picture came from wrong addresses.

- **The counter isn't reset at the end of a picture either.** What the last row didn't get is dropped, but the first row of
  the next picture is fetched with the counter where it was, so fewer characters are read, and all later rows begin that
  much earlier.
- **A fetch that is still running when the row below the picture begins** goes on at the start address (R12/R13 or
  R20/R21).
- In the settings looked at row by row, the rows now begin at the same addresses as on the C128. Of the six worst settings
  (70 to 91 % wrong characters before) three are right now but for 5 to 8 %.
- What a row doesn't fetch is left over from the pictures before it, so a comparison has to come from the same setting as on
  the C128. The first comparison didn't, and counted 16 to 19 % in those three.
- Not exact: rows of 2 lines with attributes that don't fit: R1 = 90, and R1 = 80 to 100 with R27 = 3 (24 to 51 % wrong,
  nearly all in the right part of the rows).
- Checked: the other 1,660 pictures of section 91's tests (none changed), the tests of sections 75 and 86 to 89, the 36
  memory timing tests of section 55 and the VDC test disk (as before), and 98 VDC programs in x128sc and x128 at three
  moments each, without pressing keys: the same pictures as before.

## 93. x128, x128sc: garbled letters in smoothly scrolled VDC pictures

A mistake of section 92, released in v3.11-grue-46: in the end scroller of "Risen from Oblivion" (the VDC version, 16 or 64 KB)
many pictures showed wrong letters, with the right colours. The real C128 doesn't.

- With smooth scrolling (R24) the rows of a picture begin at other lines, and the last one can begin just before the row below
  the picture. x128sc then took its fetch for one that didn't fit, and read fewer characters for the first row of the next
  picture, so that all its rows began too early. The rule of section 92 was measured without smooth scrolling only, and is no
  longer used with it.
- Found by comparing the whole demo with a recording from a real PAL C128 (8563, 64 KB). The 98 programs of the earlier
  checks didn't show it, as the demo waits for a key at its start.
- Not measured: when the VDC reads the first row of a smoothly scrolled picture.
- Checked: the end scroller (as before section 91 now), 1,877 pictures of the tests of sections 91 and 92 (none changed) and 98
  VDC programs in x128sc at three moments each, without pressing keys (none changed).

## 94. All emulators: levels of $D418 samples in the reSIDfp SID profiles

Reported: Mahoney's 8-bit samples ("Musik Run/Stop") distorted with the fork's SID profiles. That method plays a sample by
writing all 256 values of $D418 while voices held at a fixed level go through the filter, so it needs the right output level for
each value. Measured with every $D418 value on two real 6581s (1185 and 6581R4AR 3488) and compared:

- **The 6581's 16 volume steps are uneven**, the largest from 7 to 8. reSIDfp has even ones. The two chips agree within 0.06 of a
  step. Real 8580s' steps are even. New setting `SidResid6581VolumeSteps` (1 = as measured, 0 = reSIDfp; option
  `-resid6581volumesteps`).
- **A voice sent into the filter moves the 6581 mixer's resting level.** New setting `SidResid6581SwitchDC` (-4000 to 4000,
  0 = reSIDfp; option `-resid6581switchdc`), sliders in the SID settings and VSID's mixer. All 6581 profiles have -1100, and
  "6581R4AR 3488 grue" -1923.
- **The averages** had a mixer offset that put these levels off: "6581 average (22 chips)", the default, has new values for seven
  settings, and the dark, medium and light averages a new MixerSpread. "6581R4AR 4486 Trurl" is fitted again (error 0.275 ->
  0.230).
- **8580 profiles:** new SwitchDC values (the average -137 -> -50); measured where there are recordings, otherwise estimated from
  the chip's sample level.
- Level error over all 256 values against the 1185: "6581 average (22 chips)" 25 -> 4 %, 1185 12 -> 4 %. Against the 3488:
  "6581R4AR 3488 grue" 18 -> 5 %. Still 12 to 16 % off: "6581R4AR 4486 Trurl" and "6581R4AR 3488 grue (dead)".
- "reSIDfp stock" has both new settings at 0 and sounds exactly as before.
- **Settings files** (`SidResidDefaults` 3): untouched ones get the new average. Saved profiles and sliders keep their values, and
  get the two new settings; to get a profile's other new values, choose it again. Exported profiles of older versions sound as
  before (profile level 4).
- **Fixed:** without a settings file, one `-resid...` option on the command line also put the other SID settings back to stock
  reSIDfp's. And with an 8580 profile chosen in an old settings file, the 6581's settings weren't moved to the new average.
- Checked: tune recordings of four real chips (the single chips' scores within 0.05 of before, the averages' -0.17 to +0.27 per
  tune), stock reSIDfp bit for bit, 15 settings files of older versions, the library's tests.

## 95. x128, x128sc: VDC rows that just fit, and the first slot of fills

Measured on a real PAL C128 (8563, 64 KB), following numbers other C128 owners had published for VDC fills and for the
"VDC-FLI" colour modes (a bitmap with new colours in every line).

- **A byte the VDC fetches needs two more slots until it is in its row buffer.** When the buffers change places at the start of
  a row, bytes still on their way are lost (the buffer keeps what it had), and the line shows that buffer one or two cells
  further on. This holds for characters and attributes separately. So a row needs two spare slots for a right picture, and a
  VDC-FLI picture breaks at 62 characters (R0 = 126) or 61 (R0 = 125) as on the C128; x128sc showed one character more.
- **Rows whose fetches don't fit** (sections 91 and 92) now have the right colours too. The earlier comparison looked at the
  letters only. Wrong colours in the rows of 2 and 3 lines: mostly 20 to 50 % before, 3 to 9 % now, which is what the capture
  itself makes wrong. Left: R1 = 90 and 100 with rows of 2 lines and R27 = 3, and R1 = 100 with rows of 3 lines (letters).
- **Fills:** the first free slot of a row goes to a fill or copy that is already running, but not to one that was only asked
  for. Fills of 1 and 2 bytes that begin in the first line of a row took too little time (68 cycles instead of 152 in text
  mode, 68 instead of 278 with attributes).
- **Fetches below the picture** and behind the second refresh of a line begin in the slots the real chip uses, and R27 costs its
  slot also between the characters and the attributes (from recordings of the real VDC's memory bus).
- **R1 changed in every line:** a new value counts for a running fetch at once. Until now it came one slot late, which only made
  up for the missing slot before a line's second refresh.
- Checked: the 180 older settings of register changes (three better, none worse), the 252 of section 86 (wrong cells 10.6 -> 10.1 %
  and 7.5 -> 7.3 %), the 127 R27 settings (as before), memory timing, and the pictures of "VDC Maniac" (interlaced colour, mono and
  Spectrum pictures), which look the same as on the C128.
- 98 VDC programs in x128sc at three moments each, without pressing keys: 86 as before. 11 interlaced picture disks draw the same
  pictures a few lines earlier or later (checked on three of them), and a speed meter shows slightly other numbers.
- Not exact: fills in rows of 60 characters that cross the beginning of a row are 1 or 2 slots too fast at some places.
