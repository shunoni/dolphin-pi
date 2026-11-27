# dolphin-pi

A Dolphin fork tuned for the Raspberry Pi 5 (Pi OS Bookworm or Batocera Desktop).

## Download

Latest build: https://github.com/shunoni/dolphin-pi/releases/tag/pi5-latest

```sh
chmod +x dolphin-pi-aarch64.AppImage
./dolphin-pi-aarch64.AppImage
# No FUSE (common on Batocera)?
./dolphin-pi-aarch64.AppImage --appimage-extract-and-run
```

## Separate settings

dolphin-pi never reads or writes stock Dolphin's folders, so Batocera / ES-DE can't overwrite it.

| What | Where |
|---|---|
| Config (Dolphin.ini, GFX.ini, Qt.ini) | `~/.config/dolphin-pi/` |
| Saves, NAND, game INIs | `~/.local/share/dolphin-pi/` |
| Shader cache | `~/.cache/dolphin-pi/` |
| Override everything | set `DOLPHIN_PI_USERPATH=/some/folder` |

## What's changed from stock Dolphin

Always on:
- Built for the Cortex-A76 (`-mcpu=cortex-a76`) with link-time optimisation.
- Default shader mode is async (skip drawing), and shaders precompile before a game starts,
  which removes most shader stutter.
- VI Skip is on by default, so when the GPU falls behind, frames drop but game speed holds.
- Deferred EFB cache invalidation is on by default.
- Precision Frame Timing is off (it busy-spins a core before each frame, adding heat and throttling).
- 2 background shader compiler threads instead of 1, so new effects show up sooner.

## Toggles

Two of these are checkboxes in Graphics > Hacks > Other:
- **VBI Skip** (on by default here): when the Pi can't keep up, the game draws fewer frames
  but its clock and audio keep real time. This is what decouples framerate from speed.
- **Real-Time GPU** (off by default): see `SyncOnSkipIdle` below.

The rest are INI-only for now.

Put these in `~/.config/dolphin-pi/Dolphin.ini`:

```ini
[DolphinPi]
# Pin the emulated CPU thread to core 2 and the GPU thread to core 3. Default: True
PinThreads = True
# Raise those threads' priority (needs root, which Batocera has). Default: True
BoostPriority = True

[Core]
# The "real-time GPU" option (also a checkbox: Graphics > Hacks > Other > Real-Time GPU): emulated time keeps running while the GPU draws, instead of
# the CPU waiting for the GPU whenever the game idles. Faster, but some games
# may show "FIFO error" / glitches. Default: True (safe). Set False to try it.
SyncOnSkipIdle = True
```

All of these can also go in a per-game INI (`~/.local/share/dolphin-pi/GameSettings/<GAMEID>.ini`),
e.g. `SMN.ini` for New Super Mario Bros. Wii.

## Recommended for testing

- Show the performance overlay: Graphics > Advanced > Show FPS / Show Speed.
- Keep Internal Resolution at 1x Native.
- Overclocking the Pi 5 (`arm_freq`, `gpu_freq` in `config.txt`, with active cooling) helps a lot.
