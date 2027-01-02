# IrisXe-Driver-MacOs

An open-source macOS driver for Intel Tiger Lake Iris Xe graphics (PCI ID `8086:9a49`) on Hackintosh laptops. It is built for macOS Sequoia and designed to stay compatible with Tahoe. Apple never made a driver for this GPU, so this one is built from Intel's public documentation and the open-source Linux driver.

How the driver works, its source and where it stands: [doc/](doc/README.md). What is left and how to help: [ROADMAP.md](ROADMAP.md) · [CONTRIBUTING.md](CONTRIBUTING.md). Builds are started by hand by the maintainer (Actions → IrisXe build).

☕ Support the project: https://buymeacoffee.com/zep245

## Progress

Rough estimates, updated with each build (v0.71.10):

```
Display (panel, HiDPI, EDID)       ████████████████████ 100%
Brightness, sleep and wake         ███████████████████░  95%
GPU-drawn desktop (from boot)      ██████████████████░░  90%
Metal for apps                     █████████████░░░░░░░  65%
Hardware video decoding            ██████████████░░░░░░  70%
Full acceleration overall          ███████████████░░░░░  75%
```

### Working

- ✅ Built-in panel at its native resolution, with HiDPI modes
- ✅ The refresh rate macOS sees is read from the timing the firmware really set (90/120/144 Hz panels included), not only from the EDID
- ✅ Brightness keys and slider, display sleep, system sleep and wake; the brightness and the slider position are remembered after a restart
- 🚧 Other laptop panels (issue #1): after sleep the eDP link is now retrained with the lanes and speed the firmware chose (for example 4 lanes) instead of fixed values - needs testing on those laptops
- ✅ The GPU draws the whole desktop from boot: smooth animations, transparency and blur
- ✅ Metal: compute, drawing, textures, our own shader compiler (Metal shaders → Iris Xe code)
- ✅ Live wallpapers (Sequoia, Macintosh)
- ✅ GPU power saving (RC6) and clock control

### In progress

- ✅ Hardware H.264 video decoding on the GPU's video engine, on by default: QuickTime Player and other apps that use macOS's own video playback. Safari decodes in software: its sandbox only runs GPU drivers from Apple's protected system folder, so it cannot load ours. Pictures are identical to the software decoder; a stuck frame resets only the video engine, and after 3 problems decoding switches itself off. Turn it off with the boot-arg `-irisxenovideo`.
- 🚧 HEVC and VP9 video decoding, and less CPU use while decoding. HEVC step 1 (v0.70.32): `sudo sysctl debug.irisxe_hevc=1` offers HEVC and records the commands for the Gen12 translator; nothing runs on the GPU yet
- 🚧 Opening the lid does not wake the laptop (press a key or the trackpad); needs an OpenCore ACPI patch, not the GPU driver
- 🚧 Metal for every app (today only the desktop, wallpapers and listed apps use the GPU)
- 🚧 macOS 26 Tahoe (issue #8): GPU desktop works; Liquid Glass backgrounds (Dock, sidebars) are being fixed (v0.70.40: mip levels fixed in IrisXeCore; v0.70.41: glass shaders without the constant-hoisting speed-up, no more specks; depth / stencil only pipelines; v0.70.42: linked functions (`custom_fn`) for RenderBox custom effects: login clock, Spotlight, emoji picker, Safari popovers; v0.70.43: their local arrays that hold a texture address; v0.70.44: such arrays kept in registers; v0.70.46: `sudo sysctl debug.irisxe_compiler="trace"` logs an app's render work for diagnosis; v0.70.47: words "dump" (render targets as files) and "flipface" (test); v0.70.48: front / back facing fixed: popover and menu backgrounds have their fill again) v0.70.49: Core Image crash in WhatsApp and Photos fixed (missing methods return 0 instead of crashing, #9), Lanczos shaders (Photos, Weather) compile, Weather map overlay (`is_null_texture`), mediaanalysisd TARR_concat, WindowServer compute_average_luma (threadgroup buffer argument, `threadgroups_per_grid`); OLED wake: careful link-training retries (#1). v0.70.50: Core Image compute results reach IOSurfaces (Photos viewer, #9), constant arrays in shaders (WhatsApp lavaLamp), OLED wake gives back the panel's DPCD backlight registers (#1). v0.70.51: IrisXeFB / IrisXeAccel step aside when IrisXeCore runs the whole driver from OpenCore (USB-stick test, GPU property irisxe-corefb). The accelerator is now published by default on Sequoia too (`-irisxeaccelreg` no longer needed; `-irisxenoaccelreg` turns it off).

## How it works

```mermaid
flowchart TD
    A[Apps, WindowServer, wallpapers] --> M[Apple's Metal framework]
    V[Safari / video players] --> VT[Apple's VideoToolbox + Intel video driver]
    M --> B[IrisXeMTLDriver.bundle<br/>Metal driver + shader compiler]
    B --> C[IrisXeAccel.kext<br/>GPU memory, command buffers,<br/>display pipe, video channels]
    VT --> C
    C --> K[IrisXeCore.kext<br/>engines, interrupts, power saving,<br/>GPU memory spaces]
    F[IrisXeFB.kext<br/>panel, EDID, brightness, sleep] --> P[Built-in panel]
    D[IrisXeAGDC.kext<br/>display control for WindowServer] --> C
    K --> G[(Iris Xe GPU)]
    C --> P
```

| Part | What it does | Installed to |
|---|---|---|
| `IrisXeCore.kext` | Starts the GPU: render, copy and video engines, interrupts, power saving, GPU memory | OpenCore `EFI/OC/Kexts` |
| `IrisXeFB.kext` | Drives the built-in panel: resolution, HiDPI, brightness, sleep | `/Library/Extensions` |
| `IrisXeAccel.kext` | Makes the GPU usable by Metal and video; shows the desktop on the panel | `/Library/Extensions` |
| `IrisXeAGDC.kext` | Display control that WindowServer needs for the GPU desktop | `/Library/Extensions` |
| `IrisXeMTLDriver.bundle` | The Metal driver and shader compiler apps load | `/Library/GPUBundles` |
| `IrisXeVADriver.bundle` | The video driver VideoToolbox loads: Apple's Ice Lake driver, limited to what runs on this GPU (decoding) | `/Library/GPUBundles` |

## Install

You need: a Tiger Lake laptop with Iris Xe (`8086:9a49`), macOS Sequoia, and OpenCore.

**1. Build.** Open **Actions → IrisXe build** and download the newest `IrisXe-<version>` artifact (builds are started by hand when a version is ready), then unzip it. In your own fork: **Run workflow** (the version comes from the `Makefile`).

**2. First time only: add IrisXeCore to OpenCore.** In `EFI/OC/config.plist`, under **Kernel → Add**, add an entry:

| Key | Value |
|---|---|
| `BundlePath` | `IrisXeCore.kext` |
| `ExecutablePath` | `Contents/MacOS/IrisXeCore` |
| `PlistPath` | `Contents/Info.plist` |
| `Enabled` | `true` |

**3. Add the boot-args** (see below), in `config.plist` under **NVRAM → Add → 7C436110-AB2A-4BBB-A880-FE41995C9F82 → boot-args**.

**4. Install.** Open Terminal in the unzipped folder and run:

```
bash install-all.sh
```

It installs everything in one go and asks for your password.

**5. Allow and restart.** If macOS asks, open **System Settings → Privacy & Security**, click **Allow** for the IrisXe kexts, then restart.

After the restart, the GPU draws the desktop.

## Boot-args

Required:

```
-irisxefb -irisxegpu -irisxeaccel -irisxecompute -irisxeaccelreg -irisxemetal
```

Keep your other boot-args in front, for example `keepsyms=1 amfi_get_out_of_my_way=0x1 amfi=0x80 -irisxefb -irisxegpu -irisxeaccel -irisxecompute -irisxeaccelreg -irisxemetal`.

- `-irisxecompute`: GPU compute (blur, glass, Core Image). Without it the desktop is not smooth.
- `-irisxeaccelreg`: publishes the accelerator so that macOS loads the Metal driver. Up to v0.70.50 it is needed on **Sequoia too** (without it: accelerator `!registered`, no Metal, CPU-drawn desktop); from v0.70.51 it is the default and harmless to keep.
- After a boot without the GPU desktop, the next boot is a CPU-drawn desktop **once** (safety net); restart once more.

**AMFI boot-args are needed for the GPU desktop:** `amfi_get_out_of_my_way=0x1 amfi=0x80`. WindowServer is an Apple platform program and only loads libraries signed by Apple; without these it rejects `IrisXeMTLDriver.bundle` ("mapping process is a platform binary, but mapped file is not") and restarts in a loop (tested on Tahoe 26.7.3 with AMFIPass, issue #8). Side effect: privacy prompts (microphone, camera) are not shown for some apps; add those permissions by hand.

Useful extras:

| Boot-arg | Does |
|---|---|
| `-irisxeoff` | Safe mode: all IrisXe kexts do nothing. Add it from OpenCore's boot menu if a build doesn't start |
| `-irisxenovideo` | Hardware video decoding off: apps decode video on the CPU |
| `-irisxevcsirq` | Test only: the video engine wakes the decoder with an interrupt instead of a CPU wait loop (less CPU while playing video) |
| `-irisxenowspipe` | Turns off WindowServer pipelining (v0.70.16: its GPU jobs run back to back; live: `sudo sysctl debug.irisxe_wspipe=0`) |
| `-irisxenoqueue` | Makes queued GPU jobs unavailable (v0.70.20 test switch `debug.irisxe_queue`; off by default) |
| `-irisxecpu` | CPU-drawn desktop (GPU desktop off) |
| `-irisxedemo` | Show the old GPU test colour bars on the boot screen |

<details>
<summary>All fallback switches (only if something goes wrong)</summary>

| Boot-arg | Effect |
|---|---|
| `-irisxecopy` | GPU desktop: copy each frame with the CPU instead of showing it directly |
| `-irisxelowva` | Programs get 512 MB of GPU addresses instead of 3 GB (Tahoe used this by default in v0.70.32-0.70.35; since v0.70.36 Tahoe uses the 3 GB range like Sequoia, issue #8) |
| `-irisxenotahoereg` | macOS 26 Tahoe: don't publish the accelerator by itself (since v0.70.33 it is, as `-irisxeaccelreg` does; without it Metal sees no GPU on Tahoe) |
| `-irisxenobatch` | One draw per GPU job |
| `-irisxeasync` | Asynchronous command buffers on |
| `-irisxeflush` | Smart flushing between draws on |
| `irisxebatch=8` | Up to 8 draws per GPU job |
| `-irisxenovmask` | No helper pixels at triangle edges |
| `-irisxenoshadow` | Build draw state directly in GPU memory |
| `-irisxebatchfull` | Batched jobs repeat the full setup for every draw |
| `-irisxenohash` | No pixel pipe balancing table |
| `-irisxeuc` | Ring and draw pages uncached |
| `-irisxenoboost` | GPU clock left to the hardware |
| `-irisxenorc6` | GPU deep sleep (RC6) off |
| `-irisxenorcs` | Render engine not used |
| `-irisxenomocs` / `-irisxenopat` / `-irisxenoringfreq` | GPU cache / page-table cache / ring clock tables left as the firmware set them |
| `-irisxenoreset` | No automatic GPU reset after a hang |
| `-irisxenosleep` | Blocks system sleep |
| `-irisxenostageb` | Display sleep only turns the backlight off |
| `-irisxeoleddoze` | Display sleep leaves the panel on (OLED doze; automatic on the Samsung ATNA56XG04-0 and panels without a PWM backlight) |
| `-irisxenooleddoze` | Turns the OLED doze off (full display sleep: backlight off, panel D3) |
| `-irisxenorestore` | No display rebuild after system sleep |
| `-irisxenobl` / `-irisxenobldelay` | No backlight control / no backlight start-up delay |
| `-irisxenodpms` | Display power states not sent to the panel |
| `-irisxenoedid` / `-irisxenosnap` | Don't read the panel's EDID / don't snapshot the boot display registers |
| `-irisxehwcursor` | Hardware mouse pointer (testing) |
| `-irisxeapplepipe` | Apple's own display pipe object instead of ours (testing) |

</details>

### Experimental Samsung OLED brightness (local test build)

On the 3456×2160 SDC 4150 ATNA56XG04-0 in SDR, pause any software dimmer
before testing. With the display awake, `sudo sysctl debug.irisxe_oledbl=1`
connects the normal brightness slider to the Intel TCON AUX target (128–400).
It works with the backlight PWM on or off in the firmware (off: the handler says
`AUX only`, the brightness goes only over AUX). Only bit 4 in DPCD 0x344 changes.
Check `IrisXe-OLEDBrightness` and the physical panel. Readback alone cannot
confirm a change in light output. The switch starts off. Set it to 0 to
restore both original registers before ending the test. Display sleep restores
them too; after the wake the slider's level is set again. A readback of 2 means restoration is
pending. Stop testing and check the log before retrying 0 with the panel on.

## Troubleshooting

- **The Mac doesn't start after installing:** in OpenCore's boot menu add `-irisxeoff`, start macOS, and install the previous build again.
- **Old kexts still load after installing:** open **System Settings → Privacy & Security**, click **Allow**, and restart.
- **The GPU doesn't start:** check that `EFI/OC/Kexts/IrisXeCore.kext` is complete (run `install-core.sh` again; it checks the copy).

<details>
<summary>Advanced: test tools, live switches, status</summary>

**Test scripts** (in the build folder):

| Script | Tests |
|---|---|
| `sudo bash irisxe-fulltest.sh` | Speed, memory and the GPU desktop; results in `~/Downloads/irisxe-results` |
| `sudo bash irisxe-videodecode.sh` | Hardware video decoding check: video engine self-test and a test decode; `... compare movie.mp4` compares hardware and software pictures frame by frame; `... cpu` measures CPU while a video plays; `... choice movie.mp4` shows which decoder macOS picks for a movie |
| `sudo bash irisxe-wallpapertest.sh` | Live wallpapers on the GPU |
| `sudo bash irisxe-animtest.sh` | Window animation smoothness: minimizes and restores a Finder window by itself, measures frames per second and compares the current way with the speed fix being tested |
| `./irisxe-metaltest --missing` | Metal calls apps made that the driver doesn't handle yet |

**Live switches** (`sudo sysctl ...`): `debug.irisxe_surfacebind=0` stops drawing into WindowServer's screen images for protected video (the screen goes black while it plays, as before v0.70.90); `debug.irisxe_scanout=0` copies frames instead of showing them directly; `debug.irisxe_async=0/1` asynchronous command buffers (on by default since v0.68.33, from 90 s after boot; boot-arg `-irisxenoasync` turns it off); `debug.irisxe_batch=N` draws per GPU job (6 by default since v0.68.35, from 90 s after boot; boot-arg `irisxebatch=N`). `debug.irisxe_flush=0/1` smart flushing between draws (on by default since v0.70.17, from 90 s after boot; boot-arg `-irisxenoflush` turns it off); `debug.irisxe_lean=0..4` fewer GPU stalls between draws (4 by default since v0.70.24 = fixed base addresses, no GPU stop for a base change before every draw, and no stalls between draws; 3 = only the fixed base addresses; both switch themselves off after a GPU reset; boot-args `-irisxenofixed`, `-irisxenolean4` make them unavailable); `debug.irisxe_batch=1..24` draws per GPU job (16 by default since v0.70.19); `debug.irisxe_fillread=0/1` opaque draws into 8-bit colour targets read the old pixels first so the GPU writes whole cache lines (v0.70.27 test); `debug.irisxe_wsmerge=0/1` WindowServer draws merged across render passes (test); `debug.irisxe_queue=0/1` (only with boot-arg `-irisxequeue` since v0.70.25: pixel boxes in tests) a draw job that comes while the GPU is busy waits behind the running one and is started by its end, the next job is prepared meanwhile (test, v0.70.20; boot-arg `-irisxenoqueue` makes it unavailable); `debug.irisxe_worker=0/1` the GPU worker: a kernel thread runs apps' draws (off by default since v0.68.44 - slower with WindowServer waiting for it; boot-arg `-irisxeworker`). Chromium / Electron GPU processes (Brave, Claude, GitHub Desktop, VS Code ...) stay on their own software renderer unless named in `irisxe-apps`.

**Apps on the GPU:** list program names, one per line, in `/Library/Preferences/irisxe-apps`.

**Status:**

```
ioreg -l -w0 | grep -E '"IrisXe-(GPU|GPUFreq|DisplayPipe|FrameTiming|AccelVersion|GPUDesktop)"'
```

</details>

## Legal

This project contains no Apple code. Hardware knowledge comes from Intel's public documentation and the open-source Linux i915 driver. Apple interfaces are documented clean-room style, from names and observed behaviour.
