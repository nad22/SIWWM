# TV Mode

TV mode plays live channels. Every channel has its own schedule that keeps running, also while SIWWM is off: if you switch to a channel at 20:40, its 20:00 programme is already 40 minutes in.

![Channel banner](images/tv-banner.jpg)

It is a port of [MiSTer TV Simulator](https://github.com/killer1500nw/MiSTer-TV-Simulator) by killer1500nw. Many thanks for this wonderful project!

## Channels from the TV Folder

The folder is set in **Settings > TV > TV Media Directory**.

```
TV/
  clip1.mp4, clip2.mp4     channel 1, "ORF 1"
  5 Cartoons/              channel 5, "Cartoons"
  Music/                   next free channel number
  Werbung/                 ads for all channels
  Music/Werbung/           ads for "Music" only
```

- Every folder is a channel. A number at the start of its name is the channel number.
- Ad folders can be called `Werbung`, `Werbespots`, `Werbeclips`, `Spots`, `Ads`, `Adverts`, or `Commercials`.
- With ads, programmes start on the half hour and ads fill the gaps. Channels with short clips use a finer grid. Without ads, programmes follow each other directly.
- The guide shows films of 70 minutes or more with their own title. Shorter videos appear under the name of their folder, like the episodes of a series. Give a short film a folder of its own to see its title.

SIWWM reads the length of every file once, so the first start with a large folder takes a while. It looks for new files every 10 minutes while TV mode runs.

## Programme Guide

PLAY opens the guide. It has several looks: change them with FF.

| Satellite | Cable | Modern |
| --- | --- | --- |
| ![Guide as a full-screen table](images/tv-guide.png) | ![Guide with details and preview](images/tv-guide-cable.jpg) | ![Guide as a list with progress bars](images/tv-guide-modern.jpg) |

## Keys

| Key | Watching | In the guide |
|---|---|---|
| UP / DOWN, − / +, jog wheel | Change channel | Move; − / + turn the page |
| LEFT / RIGHT | Picture shape | Earlier and later programmes |
| OK | Show the channel banner | Watch the selected channel |
| PLAY | Open the guide | Close the guide |
| FF | Picture shape | Look of the guide |
| RW | Picture shape | Programme information |
| BACK | Press twice for the main menu | Close the guide |
| STOP, TV | Main menu | Main menu |

TV also starts TV mode from the menu. Digits on a keyboard select a channel. The OLED shows the channel number and name.

## Channel Editor and Jellyfin/Plex

While TV mode runs, a channel editor is available in the home network at `http://<address of the Pi>:8090`. It asks for a 4-digit code. The guide shows the address and the code. So does the screen that appears when there are no channels.

In the editor you can sign in to Jellyfin or Plex and build channels from those libraries and from the TV folder. Channels made in the editor replace folder channels with the same number.

Sign-ins are stored unencrypted on the Pi. Do not make port 8090 reachable from the internet.

## Files

- `~/.local/share/SIWWM/tv-simulator/`: channels, settings, sign-ins, and the list of known files
- `third_party/tv-simulator/`: the program, a subtree of [nad22/MiSTer-TV-Simulator](https://github.com/nad22/MiSTer-TV-Simulator), branch `siwwm`. [SIWWM.md](../third_party/tv-simulator/SIWWM.md) lists the changes and how to take over a new version.

TV mode needs `python3`, which Raspberry Pi OS includes.

## Troubleshooting

```bash
journalctl -u siwwm -b | grep "\[TV\]"
```

- **NO SIGNAL:** the file cannot be read or played. The schedule continues with the next programme.
- **No channels:** check the TV folder in the settings, and that it contains videos.
- **Black screen or immediate return to the menu:** the log line says why, for example that `python3` is missing.
