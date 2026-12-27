# SIWWM auf dem Raspberry Pi installieren

Diese Anleitung installiert SIWWM auf Raspberry Pi OS Lite (64-Bit), einschließlich NFC, GPIO-Tasten, OLED, Servos und ESP32-Bluetooth-Fernbedienung. Kodi und LibreELEC werden nicht benötigt.

Wenn Raspberry Pi OS bereits eingerichtet ist, beginne direkt bei Schritt 5. Hardware-Overlays müssen bei allen Installationen aktiviert werden.

### Requirements

- Raspberry Pi 4B
- Raspberry Pi OS Lite (64-Bit)
- SSD oder SD-Karte mit mindestens 4 GB
- SSD1309-OLED über I2C
- Servos an GPIO12/GPIO13 über Hardware-PWM
- GPIO-Taster und LOAD-/LOAD_STOP-Endschalter
- Optional: PN532 oder PC/SC-NFC-Leser
- Optional: ESP32-Fernbedienung `VCR_REMOTE`
- Internetverbindung für die Installation
- Tastatur für die Ersteinrichtung
- Raspberry Pi OS Lite; SIWWM ersetzt weder das Betriebssystem noch Kodi

### Optional

- CRT-Fernseher mit Composite-Ausgang
- USB-Tastatur oder USB-Gamecontroller
- ESP32-Fernbedienung `VCR_REMOTE`
- PN532- oder PC/SC-NFC-Leser

Controller werden über SDL erkannt. Falls ein Controller nicht erscheint, füge den Benutzer zur `input`-Gruppe hinzu:

```bash
sudo usermod -aG input $USER
sudo reboot
```

### Steps

1) Write RaspberryPi OS Lite (64-bit) to an SD Card

    I reccomend using [Raspberry Pi Imager](https://www.raspberrypi.com/software/), it handles everything from OS selection to preconfiguring networking and user set up in nice simple flow

    Here is what you should select for OS if using Raspberry Pi Imager:

    | OS > Raspberry Pi OS (other) | Raspberry Pi OS Lite (64-bit) |
    | --- | --- |
    | <img src="https://github.com/user-attachments/assets/bb9f7a47-12b7-4580-abf4-ec8ad22153ba" /> | <img src="https://github.com/user-attachments/assets/30c39fce-99f8-48c9-9ad0-2b39b52690c1" /> |

    I would also suggest filling out Hostname, User and Wifi in the customization section and enabling SSH there as it will save you from having to set those up manually later.

2) After the write is complete, reconnect the card to your PC and update your config.txt to one of the following (please make sure to choose the one that best matches your TV):

    **Option 1: For composite out on a CRT TV (NTSC)...**
    ```
    # --- Global ---
    auto_initramfs=1
    disable_splash=1
    disable_overscan=1
    dtparam=audio=off

    # Composite
    enable_tvout=1
    sdtv_mode=0      # 0 = NTSC, 2 = PAL
    sdtv_aspect=1    # 1 = 4:3

    # --- Pi 3B ---
    [pi3]

    # Drivers & Video
    dtoverlay=vc4-fkms-v3d,cma-256

    # Overclocking
    over_voltage=4
    arm_freq=1300
    core_freq=450
    sdram_freq=500

    # --- Pi 3B+ ---
    [pi3+]

    # Drivers & Video
    dtoverlay=vc4-fkms-v3d,cma-256

    # Overclocking
    over_voltage=2
    arm_freq=1500
    core_freq=500
    sdram_freq=500

    # --- Pi 4B ---
    [pi4]

    # Drivers & Video
    dtoverlay=vc4-fkms-v3d,cma-256
    dtoverlay=rpivid-v4l2

    # Overclocking
    over_voltage=2
    arm_freq=1750
    gpu_freq=600

    # --- Pi 5 ---
    [pi5]

    # Drivers & Video
    dtoverlay=vc4-kms-v3d,cma-512,composite=1
    
    # --- Global ---
    [all]
    dtparam=i2c_arm=on
    dtoverlay=pwm-2chan,pin=12,func=4,pin2=13,func2=4
    ```

    or **Option 2: for HDMI out on a modern TV...**
    ```
    # --- Global ---
    auto_initramfs=1
    disable_splash=1
    disable_overscan=1
    dtparam=audio=off

    # HDMI
    display_auto_detect=1
    hdmi_force_hotplug=1

    # --- Pi 3B ---
    [pi3]

    # Drivers & Video
    dtoverlay=vc4-fkms-v3d,cma-256

    # Overclocking
    over_voltage=4
    arm_freq=1300
    core_freq=450
    sdram_freq=500

    # --- Pi 3B+ ---
    [pi3+]

    # Drivers & Video
    dtoverlay=vc4-fkms-v3d,cma-256

    # Overclocking
    over_voltage=2
    arm_freq=1500
    core_freq=500
    sdram_freq=500

    # --- Pi 4B ---
    [pi4]

    # Drivers & Video
    dtoverlay=vc4-fkms-v3d,cma-256
    dtoverlay=rpivid-v4l2

    # Overclocking
    over_voltage=2
    arm_freq=1750
    gpu_freq=600

    # --- Pi 5 ---
    [pi5]

    # Drivers & Video
    dtoverlay=vc4-kms-v3d
    
    # --- Global ---
    [all]
    dtparam=i2c_arm=on
    dtoverlay=pwm-2chan,pin=12,func=4,pin2=13,func2=4
    ```

3) Place the SD card in your Raspberry Pi and let it run through its first boot sequence

    - Raspberry Pi OS Lite does **not** boot to a desktop. On first boot you may see boot log text, a text login console, or sometimes just a blinking cursor for a bit while it finishes booting.

4) Once complete, SSH in and run `sudo raspi-config`

    - If you set the hostname/user in Raspberry Pi Imager, SSH should usually be as simple as `ssh your-user@your-hostname.local`
    - If `.local` doesn't resolve on your network, use the Pi's IP address instead (`ssh your-user@192.168.x.x`). You can find it in your router's client list or on the Pi itself with `hostname -I`

    - Turn on Auto Login: `System Options > Auto Login > Yes`
    - Expand filesystem: `Advanced Options > Expand Filesystem > Yes`
    - Select Finish and allow the Raspberry Pi to reboot

5) After that completes SSH in again and run the following to install the latest version of SIWWM

    ```bash
    bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
    ```

    This will install all of the needed dependencies (note: over WiFi it will take about 20 mins to complete) 

    **Optional** 
    - You will get an option at the end of the install script that asks: `Install systemd autostart service? [y/N]` 
    - If you type `Y` and press enter it will set up SIWWM to autostart when your Raspberry Pi boots.
    - If you choose that option please make sure to enter your primary user for the pi at the next prompt.  If you don't provide one it will set it up for the `Pi` user.
    - If you ever need to inspect the autostart logs later, use `sudo journalctl -u siwwm -f`

At this point you can type `siwwm` at any time to start up the app. The SIWWM launcher starts the compatible `240mp` binary internally.

### Hardware aktivieren

Die Servoausgänge GPIO12 und GPIO13 und die analoge Onboard-Audioausgabe nutzen dieselben PWM-Kanäle. Der Installer deaktiviert daher Onboard-Audio; HDMI-Audio bleibt verfügbar. Für Composite-Video ist eine separate Audioausgabe erforderlich.

Bei einer bestehenden Installation normalisiert der Installer einmalig die SIWWM-Hardwareblöcke und entfernt doppelte oder veraltete GPIO10-/GPIO4-/Shutdown-Einträge. Der finale Hardwareblock lautet:

```text
[all]
dtparam=i2c_arm=on
dtoverlay=hifiberry-dac
dtoverlay=i2s-mmap
dtoverlay=pwm-2chan,pin=12,func=4,pin2=13,func2=4
gpio=4=op,dh
dtoverlay=gpio-poweroff,gpiopin=4,active_low=1
dtoverlay=gpio-shutdown,gpio_pin=11,active_low=1,gpio_pull=up,debounce=100
# SIWWM: reserve hardware PWM for servos
dtparam=audio=off
```

GPIO10 ist danach keine Power-Latch-Leitung mehr. Reserve1 kann in `config/vcr-hardware.json` auf GPIO10 liegen.

After the first reboot, activate the installed VCR hardware:

```bash
sudo reboot
bash scripts/setup-nfc-reader.sh
bluetoothctl
```

In `bluetoothctl`, pair and trust the ESP32 remote named `VCR_REMOTE`. Then verify the hardware configuration:

```bash
ls -l /dev/i2c-1
cat /sys/class/pwm/pwmchip0/npwm
```

The `config/vcr-hardware.json` file in the SIWWM installation/data source maps the GPIO pins, OLED address, PWM channels and Bluetooth remote. Do not enable the GPIO pins with Kodi or LibreELEC services; SIWWM reads them directly.

### Post Install

**Modules**

- The Local Files module will be enabled by default and you can open settings to enable any other modules you would like to display.  
- Existing SIWWM modules can be enabled in Settings.

**CRT Ouput**

- If video playback looks like its slightly squeezed/stretched then please try these steps:
    - create an `mpv.conf` file in `~/.config/mpv`
    - in that file add a line with the following
        ```
        monitorpixelaspect=0.888889
        ```
- By default, mpv assumes your display has square pixels (a ratio of 1). But for CRT output that ratio can distort the output slightly.
- `monitorpixelaspect` tells MPV how to set the pixel aspect ratio (PAR) for your particular CRT and `0.888889` is a good starting ratio to try to address that distortion.
- If that specific ratio doesn't look as you'd like on your CRT then please feel free to tweak it to best work for your set up using a 4:3 test pattern (I recommend adding one to the local files media directory for easy access if you need it).
- Adjust `monitorpixelaspect` as needed for the connected CRT and NTSC/PAL output mode.

**Audio**

- If analog / composite audio is unusually quiet:** 
    - Run `amixer sset PCM 100%`
    - If that solves it and you want to keep the level across reboots, run `sudo alsactl store`
- If there is no audio at all:** 
    - ALSA's `default` device resolves to whichever sound card enumerated first and sometimes that may not be the one your audio is actually plugged into, which will result in missing audio.
    - To see the cards your Pi enumerated run `cat /proc/asound/cards` (or `aplay -l`).  The short name in brackets is the card id you'll in one of the options below.  The ids you see will also depend on which config.txt from step 2 you used. (the Pi 3 / Pi 4 run fake KMS where analog / composite audio shows up as `Headphones`, while the Pi 5 blocks run Full KMS where HDMI audio shows up as `vc4hdmi0` and `vc4hdmi1`).  Any USB audio devices you've attached will have their own entries too, so please read the ids off your own Pi vs copying from here.
    - Once you have the ID for your audio device there are two options to fix it, please pick whichever fits your setup best:
        - **Option 1: change the default at the OS level**
            - Create `/etc/asound.conf` to set the card that ALSA should treat as the default, substituting the card id you read above:

                ```
                defaults.pcm.card "your-card-id"
                defaults.ctl.card "your-card-id"
                ```
            - Every program on the Pi picks this up (not just SIWWM) so this is recommened if you want to set audio output for all applications you have running on your OS.  This works on Raspberry Pi OS Lite (the image these steps use), where plain ALSA is in charge of the `default` device.  If you are running a Desktop image instead then PipeWire typically owns `default` and you should pick your output there rather than in `/etc/asound.conf`.
        - **Option 2: change it for mpv only**
            - Create (or add to your existing) `~/.config/mpv/mpv.conf` and add a single line naming the device:
                ```
                audio-device=alsa/plughw:CARD=your-card-id,DEV=0
                ```
            - Run `mpv --audio-device=help` to see the exact device strings mpv will accept and copy the one that matches your audio output device.
    - In both options the change applies the next time playback starts and will cover every MPV instance that SIWWM launches.

**Exit to Terminal**

- If you have the autostart service installed, the Quit dialog gains `Reboot` and `Exit to Terminal` options alongside `Power Off`. `Reboot` restarts the Pi and SIWWM returns through autostart.
- To get back into SIWWM from that shell:
    1. (*Recommended*) type `sudo systemctl start siwwm`
    2. type `sudo reboot` to reboot and start up the device from scratch (which will also restart the autostart service)
    3. type `siwwm` to relaunch the app unmanaged

### Update

**From within the app (recommended):** go to `Settings → Update`, check for updates, download, and choose Apply & Restart. Your settings will be retained.

> Installs made before in-app updates were possible need to re-run the install script **once** (just follow the steps below).  Doing that will pick up the new launcher.  There is a check on the Update screen that will let you know if that's the case for you.

**Via the install script** (also works any time; your settings will be retained):

1) SSH into your Raspberry Pi
2) Re-run the install script
    ```bash
    bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
    ```
3) When it asks to "`Install systemd autostart service? [y/N]`"
    - If you already have autostart set up please answer `Y` (that's needed to keep the app files owned by the service user, which in-app updates rely on)
    - If you don't have autostart installed and want to keep it that way just answer `N`
    - And if you want to turn on autostart please answer `Y`
4) Once that completes just run `sudo reboot` and when your pi restarts you'll be on the latest version

### Uninstall

1) Remove SIWWM with:

    ```bash
    sudo rm -rf /opt/siwwm
    sudo rm /usr/local/bin/siwwm
    ```

2) If you installed the autostart service and want to remove it then please run the running the following commands:

    ```bash
    sudo systemctl unmask getty@tty1.service autovt@.service
    sudo systemctl disable siwwm.service
    sudo rm -f /etc/systemd/system/siwwm.service /etc/systemd/system/siwwm-terminal.service /usr/local/bin/siwwm-stop
    sudo systemctl daemon-reload
    ```