# Security

Only the [latest release](https://github.com/nad22/SIWWM/releases/latest) is supported. Fixes come as a new release.

## Reporting a Vulnerability

Please do not describe a vulnerability in a public issue or pull request. Use **[Report a vulnerability](https://github.com/nad22/SIWWM/security/advisories/new)** instead. Only the maintainer can see the report. Please include:

- what the problem is and what an attacker could do with it
- steps to reproduce it
- the SIWWM version and your hardware

If the problem also exists in the original projects, please report it there too:

- [240-MP](https://github.com/anthonycaccese/240-MP/security/advisories/new), for menus and modules
- [MiSTer TV Simulator](https://github.com/killer1500nw/MiSTer-TV-Simulator), for TV mode
- mpv, Qt, and Zaparoo Core, for problems in those programs

## Good to Know

SIWWM is made for a home network.

- **Sign-ins** for Plex, Jellyfin, and Emby are stored unencrypted in `~/.local/share/SIWWM`. Anyone who can read the SD card can read them. Do not share this folder.
- **TV mode** offers a channel editor on port 8090 while it runs. It uses HTTP and a 4-digit code. Do not make this port reachable from the internet.
- **Zaparoo Core** has its own network interface. See its documentation.
- **The installer** lets the SIWWM user run a few fixed commands as root without a password, such as shutting down. They are listed in `/etc/sudoers.d/siwwm-*`.
- SIWWM collects no usage data.
