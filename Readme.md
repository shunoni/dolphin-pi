# dolphin-pi

**Playable Wii and GameCube on a Raspberry Pi 5.**

*THE SPIRITUAL SUCCESSOR TO AZAHAR MMJ!*

dolphin-pi is a fork of the [Dolphin emulator](https://github.com/dolphin-emu/dolphin) built for
one goal: getting demanding Wii games to full speed on a Raspberry Pi 5, running Raspberry Pi OS
or Batocera Desktop. Matter of fact, most distros should work.

The rule for this fork: **speed over accuracy**, just like Azahar MMJ. If a game is playable with little to no
glitches, that's a win. Stock Dolphin rightly aims to be accurate on fast PCs, which is understandable,
but on less capable devices, not so much. dolphin-pi picks the fast option wherever the difference is hard to
notice, and leaves anything riskier as a switch you can flip.

First target: **New Super Mario Bros. Wii at full speed.** Next is **Mario Kart Wii**.

> Status: early and experimental. The changes below have not been benchmarked on a Pi yet.
> Test reports are very welcome.

## Download

Latest build: https://github.com/shunoni/dolphin-pi/releases/tag/pi5-latest

```sh
chmod +x dolphin-pi-aarch64.AppImage
./dolphin-pi-aarch64.AppImage
# No FUSE (common on Batocera)?
./dolphin-pi-aarch64.AppImage --appimage-extract-and-run
```

If AppImages don't run at all, download `dolphin-pi-aarch64-folder.tar.gz`, extract it, and run
`AppDir/AppRun`.

This build is compiled specifically for the Pi 5's CPU. It won't run on a Pi 4 or older.

## Its own settings, separate from stock Dolphin

On Batocera, the frontend rewrites stock Dolphin's settings every time it launches a game.
dolphin-pi never reads or writes stock Dolphin's folders, so your settings stay yours. It can
also be installed alongside stock Dolphin. The program is named `dolphin-pi`, not `dolphin-emu`.

| What | Where |
|---|---|
| Config (Dolphin.ini, GFX.ini, Qt.ini) | `~/.config/dolphin-pi/` |
| Saves, NAND, per-game INIs | `~/.local/share/dolphin-pi/` |
| Shader cache | `~/.cache/dolphin-pi/` |
| Put everything somewhere else | set `DOLPHIN_PI_USERPATH=/some/folder` |

## What's different from stock Dolphin

### Build
- Compiled for the Pi 5's Cortex-A76 CPU (`-mcpu=cortex-a76`) instead of generic ARM.
- Link-time optimisation, so the whole program is optimised as one.
- Analytics, auto-update, Discord presence and frame-dump encoding are left out.

### Code
- **Thread pinning and priority boost.** The emulated CPU and GPU threads each get a core to
  themselves (cores 2 and 3) and higher priority. The OS, audio and shader compiling keep cores
  0-1. Only applies on 4-core ARM64 Linux.
- **Real-Time GPU checkbox.** It's a menu option for Dolphin's hidden `SyncOnSkipIdle` setting
  (see below).
- **Frame Skip.** New: the Pi draws only every 2nd, 3rd or 4th frame, while the game still runs
  every frame (see below).
- **Games in the Wii Menu.** Right-click a Wii disc game > Add to Wii Menu. It gets its own
  channel with the game's real banner; open it from the Wii Menu and the game boots. Right-click
  > Remove from Wii Menu takes it out (save data stays). Only works while no game is running.
  These channels aren't signed by Nintendo: they're signed with a random key in your Dolphin Pi
  folder, and the emulated Wii accepts only those, so no other unsigned title gets in. Turn it
  off with `WiiMenuChannels = False` under `[DolphinPi]`. Netplay and input recordings never
  use it. If you move or rename a game, add it again.
- **Wii Menu desktop shortcut.** Tools > Create Wii Menu Desktop Shortcut puts a launcher on
  your Desktop that boots straight into the Wii System Menu, like turning on a Wii. It needs the
  System Menu installed in Dolphin's NAND (Tools > Perform Online System Update). If you move the
  AppImage, create the shortcut again.

### Faster defaults
| Setting | Stock Dolphin | dolphin-pi | Why |
|---|---|---|---|
| Shader compilation | Synchronous | Async (skip drawing) | New effects appear a moment late instead of freezing the game |
| Compile shaders before starting | Off | On | Less compiling mid-game |
| Shader compiler threads | 1 | 2 | New effects show up sooner |
| VBI Skip | Off | On | When the Pi falls behind, frames drop but game speed and audio hold |
| Defer EFB cache invalidation | Off | On | Cheaper screen readbacks |
| Precision frame timing | On | Off | Stops spinning a core before every frame (heat leads to throttling) |

Vulkan stays the default graphics backend.

## Speed switches

Three of these are in **Graphics > Hacks > Other**:

- **VBI Skip** (on by default): when the Pi can't keep up, the game gets fewer frames, but its
  clock and audio stay real-time. Many games (NSMBWii is one) move things a fixed amount per
  frame, so in those, music and animations stay at full speed while Mario and enemies slow
  down. Turn it off to see the true speed: everything then slows down together. If a game
  freezes, try turning this off first.
- **Frame Skip** (off by default): the Pi draws only every 2nd, 3rd or 4th frame. The game itself
  still runs every frame, so movement stays at full speed and only the picture updates less
  often. It helps when the Pi's GPU is the slow part, and does little when the emulated CPU is.
  It only switches on with EFB and XFB copies stored to texture only, Skip EFB Access from CPU
  checked and bounding box disabled (all true by default here), and with performance queries
  off. Effects that reuse the previous frame may flicker.
- **Real-Time GPU** (off by default): emulated time keeps running while the GPU is still
  drawing, instead of the emulated CPU waiting for the GPU whenever the game idles. Faster on
  the Pi's GPU, but some games may show a "FIFO error", glitch or freeze. It only has an effect
  with Dual Core on.

The rest are INI-only for now. Put them in `~/.config/dolphin-pi/Dolphin.ini`:

```ini
[DolphinPi]
# Pin the emulated CPU thread to core 2 and the GPU thread to core 3. Default: True
PinThreads = True
# Raise those threads' priority (needs root, which Batocera has). Default: True
BoostPriority = True

[Core]
# Same as the Real-Time GPU checkbox, inverted. Default: True (safe). False = Real-Time GPU on.
SyncOnSkipIdle = True
```

Any of these can be set per game in `~/.local/share/dolphin-pi/GameSettings/<GAMEID>.ini`, e.g.
`SMN.ini` for New Super Mario Bros. Wii. You can also use the game's Properties window in
Dolphin.

## Getting the most out of a Pi 5

- Keep **Internal Resolution at 1x Native**.
- (OPTIONAL) Overclock the Pi 5 (NOT RECOMMENDED, MAY DO IRREVERSIBLE DAMAGE TO THE PI. DO NOT OVERCLOCK UNLESS YOU KNOW WHAT YOU'RE DOING.)
- Use an active cooler, preferably an official one, and optionally stay in a cold-ish room. Staying in a hot room will hurt your performance.
  Not by much, but it makes a difference.
- Turn on the performance overlay (**Graphics > Advanced > Show FPS / Show Speed**) when
  testing, so you can see what a change actually does.

## Reporting results

Please include the game, Pi OS or Batocera, any overclock, and the speed % and FPS with
**VBI Skip** and **Real-Time GPU** on and off.

## Building

Builds run on GitHub Actions (`.github/workflows/pi5-build.yml`) on a native ARM64 runner
inside Debian Bookworm, so the result runs on Pi OS Bookworm and newer. To build it yourself on
the Pi, follow Dolphin's normal Linux build steps and add `-DPI5_TUNE=ON -DENABLE_LTO=ON` to the
cmake command.

## Credits and license

All the real work is the [Dolphin team's](https://dolphin-emu.org). dolphin-pi is just a Pi 5
tuning layer on top. Dolphin's original readme is in [Readme-dolphin.md](Readme-dolphin.md).
Licensed under GPLv2+, like Dolphin.
