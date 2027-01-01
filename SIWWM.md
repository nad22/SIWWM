# The SIWWM port

This branch (`siwwm`) is a fork of [killer1500nw/MiSTer-TV-Simulator](https://github.com/killer1500nw/MiSTer-TV-Simulator) 0.7.3b that runs on a Raspberry Pi as the TV mode of [SIWWM](https://github.com/nad22/SIWWM). It stays under the GNU General Public Licence, version 2, like the original (see `LICENSE` and `NOTICE.md`).

## How it runs

SIWWM starts mpv with an IPC socket and then this program as a process of its own:

```
python3 -m tvsim.player.mpv_tv --socket <mpv socket> --data <folder for channels and settings> --media <TV folder>
```

It tells mpv what to play, draws the banner, static and guide through mpv's `overlay-add`, and ends when mpv ends. Nothing is linked into SIWWM and SIWWM contains no code from here. SIWWM is GPL version 3, which could not be combined with this code in one program.

The remote's keys reach this program through mpv key bindings. It reports the channel with `script-message tvsim-channel <number> <name> <programme>`.

## Changes to the original (2027-01-01)

New files:

- `tvsim/player/mpv_tv.py`: the set-top box on mpv instead of the FPGA core
- `tvsim/player/mpv_ipc.py`: mpv's JSON IPC
- `tvsim/localindex.py`: channels from a folder of video files
- `tests/test_siwwm.py`

Changed files, each marked "SIWWM port" where it was changed:

- `tvsim/player/guide.py`: colours for mpv, button names, 24-hour clock, one cell for short clips, blue gradient (red and blue were swapped)
- `tvsim/player/app.py`: 24-hour clock
- `tvsim/streams.py`, `tvsim/studio/server.py`, `tvsim/studio/index.html`: local files as a source; no sharing between devices
- `tvsim/verdict.py`: what a Raspberry Pi 4 can decode

The MiSTer version still works from this branch; the port is switched on by `TVSIM_BACKEND=mpv`, which `mpv_tv.py` sets.

## Taking over a new version of the original

```
git fetch upstream && git merge upstream/main
python3 -m unittest discover -s tests
```

Then, in SIWWM: `git subtree pull --prefix third_party/tv-simulator https://github.com/nad22/MiSTer-TV-Simulator siwwm --squash`
