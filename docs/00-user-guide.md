# User Guide

![Main menu](images/menu.png)

## Front Panel

| Button | Watching a video | In the menu |
| --- | --- | --- |
| ▶ PLAY | Pause and continue | Continue the loaded tape, or open the selected entry |
| ■ STOP | Stop and go to the main menu | |
| ◀◀ / ▶▶ | Rewind and fast forward | |
| − / + | Skip 30 seconds back or forward | |
| LOAD switch | Pulls in the cassette | |
| EJECT | Stops the video and ejects the cassette | Ejects the cassette |
| TV | Switches to TV mode | Switches to TV mode, and back to the menu |
| CLOCK | Display shows the clock or the tape counter | same |
| POWER | Shuts down the Pi and turns off the power | same |

In TV mode, the buttons control the TV set instead: see [TV Mode](70-tv-simulator.md#keys).

**Spooling:** press ◀◀ or ▶▶ briefly to keep spooling until you press PLAY. Every further press goes to the next speed. Hold the button to spool only as long as you hold it.

![Fast forward](images/player-ff.jpg)

The remote has the same buttons plus arrows, OK, BACK, and the jog wheel. BACK in the main menu opens the settings. A USB keyboard or a game controller works too: arrow keys, Enter, Esc, and Space.

## Watching a Video

Press UP during a video to open the on-screen menu. There you can change the audio track and the subtitles, crop the picture, and stop.

![On-screen menu](images/player.jpg)

## The Loaded Tape

STOP does not take out the tape. The main menu shows which video is loaded, and PLAY continues it where you stopped. EJECT removes it.

![Main menu with a loaded tape](images/tape-loaded.png)

## NFC Cassettes

[Zaparoo Core](https://zaparoo.org/) reads the tags. The installer sets it up, and SIWWM tells it about your video folders. New files appear in Zaparoo about 30 seconds after you copied them, as soon as no video is playing.

To write a cassette, open the Zaparoo app on your phone, connect it to the Pi, choose a video, and write it to a tag.

Put in the cassette and the video starts. Take it out and the video stops. **Settings > NFC Start Delay** sets how long SIWWM waits first, so the tape motor can finish.

Cassettes play video files from the folders of Local Tapes, TV, and Ambient Mode. They cannot start Plex, Jellyfin, Emby, or YouTube videos.

## Display

The OLED shows the clock or the tape counter, the name of the tape or TV channel, and what the recorder is doing. In TV mode it always shows the clock. Brightness and dimming are set in [vcr-hardware.json](10-hardware.md#configuration).

## Settings

![Settings](images/settings.png)

| Setting | Effect |
| --- | --- |
| Color Scheme | Colors of the menus |
| Start on Module | Opens this module when SIWWM starts |
| Auto Crop | Fills the screen and cuts off the edges |
| Video Levels | Change this if black looks gray or dark areas vanish |
| De-Interlace | Smooths the combs in old TV recordings. **Auto** does so only for interlaced videos |
| NFC Start Delay | Seconds between inserting a cassette and playback |
| Screen Saver | Starts after this many seconds without input |
| VCR Hardware | Servos, sounds, and OLED. See [Servos](40-servos.md) |
| Controls | Button mapping for game controllers |
| ESP32 Remote | Pairing, button mapping, and jog wheel. See [Remote](60-esp32-remote.md) |
| Clock | Set the time by hand, or get it from the internet (NTP) |
| Update | Installs the latest release |
| Quit | Power off, restart, or open a terminal |

Every module has its own settings in the same list. See [Modules](30-modules.md).

You can add color schemes in `~/.local/share/SIWWM/custom_color_schemes.json`. Every scheme needs these five colors:

```json
{
  "Amber": {
    "primary": "#FFB000",
    "secondary": "#CC8D00",
    "tertiary": "#805800",
    "surface": "#1A1000",
    "accent": "#FFD060"
  }
}
```
