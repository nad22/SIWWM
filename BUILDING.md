# Building

SIWWM is written in C++ and QML with Qt 6 and built with CMake. mpv and the TV simulator are not compiled in: SIWWM starts them as separate programs.

```bash
git clone https://github.com/nad22/SIWWM.git
cd SIWWM
```

The binary is still called `240mp`, which keeps merging changes from [240-MP](https://github.com/anthonycaccese/240-MP) simple.

## Raspberry Pi

On Raspberry Pi OS Trixie (64-bit):

```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential cmake pkg-config \
  qt6-base-dev qt6-declarative-dev \
  qml6-module-qtquick qml6-module-qtquick-controls \
  qml6-module-qtquick-window qml6-module-qtquick-effects \
  libqt6svg6 qt6-svg-dev qt6-svg-plugins qt6-wayland \
  libdrm-dev libxkbcommon-dev libssl-dev libsdl2-dev \
  libbluetooth-dev bluez \
  python3 mpv
cmake -B build
cmake --build build --parallel
```

Without `libbluetooth-dev`, the build works but has no support for the remote.

To run your build on the Pi without a desktop, stop the installed SIWWM first and start yours on the Pi's own console, not over SSH:

```bash
sudo systemctl stop siwwm
scripts/rpi-run-local.sh
```

The VCR hardware needs the setup that the [installer](INSTALL.md#what-the-installer-changes) makes. Install a release once before you work on hardware code.

## macOS (Apple Silicon)

Suitable for work on menus, modules, and games. The VCR hardware is not available.

```bash
brew install cmake qt@6 mpv sdl2
cmake -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt@6)"
cmake --build build --parallel
APP_ROOT=$(pwd) ./build/240mp.app/Contents/MacOS/240mp
```

## Linux Desktop

Install the packages from the Raspberry Pi section (Debian 13 or newer has all of them), build in the same way, and run:

```bash
APP_ROOT=$(pwd) ./build/240mp
```

`scripts/build-appimage.sh` and `scripts/build-mpv.sh` come from 240-MP. SIWWM does not publish AppImages and does not test these scripts.

## Tests

```bash
for t in tests/*.test.js; do node "$t"; done    # games and the TV button; needs Node.js
python3 tests/mpv-shuttle.py                    # spooling in a real mpv; needs mpv and ffmpeg
cd third_party/tv-simulator && python3 -m unittest discover -s tests
```

Everything else is tested by hand: see [Contributing](CONTRIBUTING.md#testing).

## Settings Folder

| System | Folder |
| --- | --- |
| Raspberry Pi, Linux | `~/.local/share/SIWWM/` |
| macOS | `~/Library/Application Support/SIWWM/` |

It is created on the first start and is separate from the program. Rebuilding does not change your settings.

## Gamepad input (input.cfg)

USB game controllers work out of the box: SDL's built-in controller database normalizes most pads (Xbox, PlayStation, 8BitDo, NES-style clones etc...) to a standard layout. SIWWM maps that standard layout to its navigation actions:

| Controller input | Action |
|---|---|
| D-pad / left stick | navigate (up / down / left / right) |
| A | select |
| B/Select | back |
| Start | play / pause |
| LB / RB shoulder buttons | left / right (seek during playback) |

Controllers can be hotplugged at any time and during playback the same buttons drive mpv (seek, pause, quit) exactly like their keyboard equivalents.

**Overriding the mapping**

- Create an `input.cfg` file in the configuration directory.
- Add one binding per line, `<input> <action>`;
- Use `#` to start a comment, data is case-insensitive and you only need to include the things you want to change (anything not defined will fall back to defaults)
- The file is also live-reloaded while the app runs, so you can tune bindings without restarting.

Inputs use SDL controller names — short (`a`, `b`, `x`, `y`, `back`, `start`, `leftshoulder`, `rightshoulder`, `dpup`, `dpdown`, `dpleft`, `dpright`, ...) or the long `SDL_CONTROLLER_BUTTON_*` forms. Analog axes take a `+`/`-` direction suffix (`lefty-`, `triggerright+`). Actions: `up`, `down`, `left`, `right`, `select`, `back`, `play_pause`, and `none` to unbind a default.

**Button names are positional**, following an Xbox reference layout: `a` means the *south* face button, `b` east, `x` west, `y` north, no matter what's "printed" on the buttons on your pad. Because of that you can also write the positions directly: `south`, `east`, `west`, `north`. So `south select` makes the bottom face button select on an Xbox pad, an 8BitDo, and a PlayStation pad alike.

**Footer labels** will attempt to adapt automatically and the on-screen hints show what's printed on the controller you touched last (Nintendo-type pads show B at south, PlayStation pads show X/O/SQ/TR). If your controller reports the wrong type (which is common for pads with Nintendo-style labels running in X-input mode) you can define the label you see with a `label` line in the input.cfg

```
# input.cfg — example overrides
south                    select       # positions: south/east/west/north
SDL_CONTROLLER_BUTTON_A  select       # long names work
b                        back         # so do SDL short names ("b" = east)
x                        play_pause
rightshoulder            none         # unbind a default
lefty-                   up           # axes take a +/- suffix
triggerright+            play_pause
label south B                         # force the footer label to display "B" for the south button
label east  A                         # force the footer label to display "A" for the east button
```

Any bad lines are skipped with a warning in the log (line number included)

**Exotic controllers** — if SDL doesn't recognize your pad at all, drop a community [gamecontrollerdb.txt](https://github.com/mdqinc/SDL_GameControllerDB) into the configuration directory; it will be loaded at startup before controllers are opened.

## Video Decoding (mpv_video_args)

SIWWM chooses the decoding options for the device at startup. The reasons are in [Architecture](ARCHITECTURE.md#per-device-video-decode-profiles). To override them, add an `mpv_video_args` string under `"app"` in `config.json`.  It accepts a space-separated list of mpv flags to replace the auto-detected `--vo` / `--hwdec` params that SIWWM sets.

```json
{
  "app": {
    "mpv_video_args": "--vo=drm --hwdec=v4l2m2m-copy"
  }
}
```

This config is read at each playback event, so a change applies on the next playback (no rebuild or restart needed). Only set video-output/decode flags here though; the app owns the rest (the IPC control channel, OSC, input) and for other mpv preferences (things like deinterlace, cache, subtitle styling, audio output device...) please just create a standard `~/.config/mpv/mpv.conf`. MPV will read that automatically every launch. Please check out [ARCHITECTURE.md → How mpv flags are layered](ARCHITECTURE.md#how-mpv-flags-are-layered-the-precedence-cascade) if you are interested in the background on this approach.

Settings such as cache or subtitle style belong in `~/.config/mpv/mpv.conf`, which mpv reads on every start. See [how mpv flags are layered](ARCHITECTURE.md#how-mpv-flags-are-layered-the-precedence-cascade).

## Choosing the Display (display_index)

On a computer with several displays, SIWWM opens on the primary one. To change that, find the number of the display in the log, for example `[main] display index 1: "DELL U2723QE" 3840x2160 at (0,0)`, and set it in `config.json`:

```json
{
  "app": {
    "display_index": 1
  }
}
```

Videos follow to the same display. The setting has no effect on a Pi without a desktop.

## Debugging and Logs

SIWWM logs to the terminal it was started from. With autostart, the log is in the journal:

```bash
journalctl -u siwwm -b        # since the last start
journalctl -u siwwm -f        # live
```

Useful prefixes to search for: `[vcr.gpio]`, `[vcr.servo]`, `[vcr.remote]`, `[vcr.input]`, `[TV]`, `[Zaparoo]`, `[mpv]`.

mpv also writes a detailed log to `/tmp/240mp-mpv.log`, except in TV mode, where only warnings and errors go to the journal.

### Qt / QML debugging knobs

These environment variables help when the UI itself is misbehaving:

```bash
QT_LOGGING_RULES="qt.qml.*=true"   # verbose QML engine logging
QML_IMPORT_TRACE=1                 # trace QML import resolution (missing modules/components)
QT_QPA_EGLFS_DEBUG=1               # EGLFS/DRM detail on Raspberry Pi headless
```

Set them inline, e.g. `QML_IMPORT_TRACE=1 APP_ROOT=$(pwd) ./build/240mp`.

## Releases

A pushed version tag builds a release on GitHub:

```bash
git tag v1.2.3
git push origin main v1.2.3
```

The workflow [release.yml](.github/workflows/release.yml) builds for arm64 on `ubuntu-24.04-arm` and publishes:

- `SIWWM-<tag>-linux-arm64.tar.gz`
- `SHA256SUMS`
- `install.sh`
- `siwwm-display-mode`, a helper for the installer

Tags that contain `-rc`, `-beta`, or `-alpha` become pre-releases. The in-app update uses the latest release.
