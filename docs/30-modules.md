# Modules

Every entry in the main menu is a module. Turn modules on and off in **Settings**. Local Tapes, TV, and Games are on from the start.

Most modules come from [240-MP](https://github.com/anthonycaccese/240-MP). Its [wiki](https://github.com/anthonycaccese/240-MP/wiki) describes them in more detail. The wiki names the folder `240-MP` where SIWWM uses `~/.local/share/SIWWM`.

| Module | Plays | To set it up |
| --- | --- | --- |
| [Local Tapes](https://github.com/anthonycaccese/240-MP/wiki/Module:-Local-Files) | Video files, images, and playlists from a folder | Choose the folder |
| [TV](70-tv-simulator.md) | Live channels with a programme guide | Choose the folder |
| [Games](80-games.md) | Four games for the jog wheel | Nothing |
| [Plex](https://github.com/anthonycaccese/240-MP/wiki/Module:-Plex) | Your Plex server | Sign in with a code |
| [Jellyfin](https://github.com/anthonycaccese/240-MP/wiki/Module:-Jellyfin) | Your Jellyfin server | Enter the address, then use Quick Connect |
| [Emby](https://github.com/anthonycaccese/240-MP/wiki/Module:-Emby) | Your Emby server | Sign in with a password or Emby Connect |
| [YouTube](https://github.com/anthonycaccese/240-MP/wiki/Module:-YouTube) | Channels and playlists | Install yt-dlp and add a list of channels |
| [Ambient:Mode](https://github.com/anthonycaccese/240-MP/wiki/Module:-Ambient-Mode) | Looping videos, with separate music if you like | Choose the folder |
| [Weather](https://github.com/anthonycaccese/240-MP/wiki/Module:-Weather) | Forecast in 80s TV style | Choose your location |
| [Scripts](https://github.com/anthonycaccese/240-MP/wiki/Module:-Scripts) | Your own shell scripts | Choose the folder |

240-MP's NFC module is not part of SIWWM. [Zaparoo](00-user-guide.md#nfc-cassettes) does that job.

## Local Tapes

![Local tapes](images/local-tapes.png)

Plays `mp4`, `mkv`, `avi`, `mov`, `m4v`, `webm`, `wmv`, `flv`, `f4v`, `mpg`, `mpeg`, `vob`, and `iso` files, and `m3u` and `m3u8` playlists. The settings cover repeat, shuffle, resuming, subtitles, and hiding file extensions.

## Plex, Jellyfin, and Emby

All three browse your libraries, continue where you stopped, and can play the next episode automatically. You can choose the libraries to show and the video quality. Skipping intros and credits works if the server has marked them. With Plex, it also needs Plex Pass.

On a Pi 4, 1080p in H.264 plays directly. If a video stutters, choose a lower **Video Quality**, and the server converts it.

## YouTube

Install a current yt-dlp. The version in Raspberry Pi OS is too old:

```bash
sudo wget https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp -O /usr/local/bin/yt-dlp
sudo chmod a+rx /usr/local/bin/yt-dlp
```

Then create one or both of these files in `~/.local/share/SIWWM`:

- `youtube_subscriptions.txt`: one channel ID per line
- `youtube_playlists.txt`: one playlist address per line, or `My Name | <address>`

yt-dlp also needs a JavaScript runtime. See its [setup guide](https://github.com/yt-dlp/yt-dlp/wiki/EJS).
