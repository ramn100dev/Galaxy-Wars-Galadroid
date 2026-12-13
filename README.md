# Galaxy Wars: Galadroid — Geometry Wars: Galaxies (DS) as a native twin-stick port

![Geometry Wars: Galaxies running in the port](docs/screenshots/screenshot-1.png)

A native port of *Geometry Wars: Galaxies* (Nintendo DS, European release) to PC and Android, built by **static recompilation**: the game's ARM9/ARM7 code is translated to C++ ahead of time and compiled with a runtime that rebuilds the DS hardware it talks to. It is not an emulator and nothing is interpreted while you play.

The point of the port is the controls: the top screen runs fullscreen and you move and shoot with **two analog sticks at 360°** — a physical gamepad on PC, or floating touch sticks on Android — instead of the DS D-pad/buttons/stylus scheme.

> [!WARNING]
> **Work in progress.** This is still in development. The beginning of the game has been tested; a full playthrough has not. Some content is still locked behind external systems (the original Wii link / online services). Local multiplayer, on the other hand, already works well in the latest version. Expect rough edges, and don't treat your save as safe — keep a backup.

> **Bring your own copy.** This repository contains no game data: no ROM, no assets, no generated game code and no compiled builds. You build the port locally from your own legally obtained copy of the game, and everything generated stays on your machine. See [Legal](#legal).

## Screenshots

| | |
|---|---|
| ![Screenshot](docs/screenshots/screenshot-2.png) | ![Screenshot](docs/screenshots/screenshot-3.png) |
| ![Screenshot](docs/screenshots/screenshot-4.png) | ![Screenshot](docs/screenshots/screenshot-5.png) |

## Status

- **Tested:** the start of the game — menus, drone select, the first galaxy, Retro Evolved, saving (64 KB EEPROM, as on the cartridge) and the settings overlay.
- **Multiplayer:** the DS wireless link is reimplemented over your local network (UDP). Co-op, Simultaneous and Versus work over LAN/Wi-Fi between two copies of the port; frame-level synchronisation keeps both sides simulating the same game, including under packet loss. In the latest version it works well.
- **Android:** an arm64 APK build with touch twin sticks, on-screen buttons that adapt to the mode (menus, gameplay, Simultaneous, Versus as guest) and a settings menu. The APK embeds your copy of the game, so it is for personal use only — never share it.
- **Not done / not verified:** a full playthrough, content gated by external systems (Wii connectivity, online leaderboards), and real-device Android performance tuning.

## Controls

The D-pad has been replaced with a joystick.

## Building (Linux)

You need a C++20 compiler, CMake 3.20+, Ninja, SDL2 development files, Python 3.10+ and your own `.nds` copy of the European release.

```sh
sudo apt install build-essential cmake ninja-build git python3 python3-venv libsdl2-dev pkg-config
git clone https://github.com/ramn100dev/Galaxy-Wars-Galadroid.git
cd Galaxy-Wars-Galadroid/port
python3 -m venv .venv && . .venv/bin/activate
python -m pip install PyYAML capstone unicorn cmake ninja

# Translates your copy to C++ and builds the native program (a few minutes).
# The save chip defaults to the 64 KB EEPROM this game uses.
python tools/build_port.py --rom "/path/to/your-copy.nds"
```

The script checks your toolchain first and prints the exact command to start the game, which looks like:

```sh
build/game/game/dq9 --rom "/path/to/your-copy.nds" --abi-config build/gen/abi.ini --language es
```

(`dq9` is the inherited name of the executable from the base project; `--language` accepts `en|fr|de|es|it`.)

### Android

```sh
cd Galaxy-Wars-Galadroid/port
tools/android/build_apk.sh   # -> ../work/apk/GWGalaxies.apk
```

This needs an Android SDK/NDK setup and produces an APK that contains your copy of the game: personal use only, do not distribute it.

## How it works

The port is a fork of [DQ9-Remastered](https://github.com/dq9-remastered/DQ9-Remastered), a static-recompilation project for another DS game: its recompiler, DS hardware runtime, SDL2 frontend and Godot host live in [`port/`](port). Galadroid-specific work sits on top:

- `port/game/galaxies_controls.{h,cpp}` — the twin-stick hook: it wraps the game's per-frame input routine and feeds it 360° move/shoot vectors.
- `port/game/wm_link.{h,cpp}` — replaces the DS wireless (WM) service and carries beacons and multiplayer data over UDP on the local network, with per-frame synchronisation.
- Touch UI, Android host and save handling adapted for this game (64 KB EEPROM, no hard links on Android, save-finished notice).
- The Lambda galaxy, originally unlocked by connecting to the Wii version, is opened without a Wii.

## Credits

- [DQ9-Remastered](https://github.com/dq9-remastered/DQ9-Remastered) — the static recompiler, DS runtime and frontends this port is built on. Its original code is MIT-licensed; see [`port/LICENSE`](port/LICENSE), [`port/NOTICE`](port/NOTICE) and [`port/THIRD_PARTY_NOTICES.md`](port/THIRD_PARTY_NOTICES.md).
- [ds-decomp](https://github.com/AetiasHax/ds-decomp) (`dsd`) — used by the build script to unpack your copy.

## Legal

Unofficial, non-commercial fan project. Not affiliated with or endorsed by Nintendo, Bizarre Creations, Sierra or Activision. *Geometry Wars* and *Geometry Wars: Galaxies* are trademarks of their respective owners; *Nintendo DS* is a trademark of Nintendo.

This repository contains original code only. It does not include the game, any game asset, generated game code or any compiled build, and none is published here. Use only a copy of the game you are legally entitled to use, and do not share ROMs, extracted data, saves or builds containing generated game code. See [`port/LEGAL.md`](port/LEGAL.md).
