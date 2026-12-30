#!/usr/bin/env bash
# ──────────────────────────────────────────────────────────────────────────────
# SIWWM installer for Raspberry Pi OS Trixie (arm64)
#
# Usage:
#   bash install.sh             # install latest release
#   bash install.sh v1.2.0      # install a specific release tag
# ──────────────────────────────────────────────────────────────────────────────
set -euo pipefail

REPO="nad22/SIWWM"
INSTALL_DIR="/opt/siwwm"
LAUNCHER="/usr/local/bin/siwwm"
SYSTEMD_SERVICE="/etc/systemd/system/siwwm.service"

# ── Resolve version ────────────────────────────────────────────────────────────
VERSION="${1:-latest}"
if [ "$VERSION" = "latest" ]; then
    echo "Fetching latest release tag..."
    VERSION=$(curl -fsSL \
        "https://api.github.com/repos/${REPO}/releases/latest" \
        | python3 -c "import sys, json; print(json.load(sys.stdin)['tag_name'])")
fi
echo "Installing SIWWM ${VERSION}"

TARBALL="SIWWM-${VERSION}-linux-arm64.tar.gz"
DOWNLOAD_URL="https://github.com/${REPO}/releases/download/${VERSION}/${TARBALL}"

# ── Verify architecture ────────────────────────────────────────────────────────
ARCH=$(uname -m)
if [ "$ARCH" != "aarch64" ]; then
    echo "Error: this installer is for arm64 (aarch64). Detected: $ARCH"
    exit 1
fi

# ── Install runtime dependencies ──────────────────────────────────────────────
echo "Installing runtime dependencies..."
sudo apt-get update -qq
sudo apt-get install -y \
    plymouth \
    plymouth-themes \
    libqt6quick6 \
    libqt6qml6 \
    libqt6opengl6 \
    libqt6network6 \
    libqt6svg6 \
    qt6-svg-plugins \
    qt6-wayland \
    qml6-module-qtquick \
    qml6-module-qtquick-controls \
    qml6-module-qtquick-window \
    qml6-module-qtquick-effects \
    libsdl2-2.0-0 \
    bluez \
    rfkill \
    i2c-tools \
    gpiod \
    alsa-utils \
    mpv

# The service user cannot write /dev/rfkill; systemd-rfkill keeps this across reboots.
sudo rfkill unblock bluetooth || echo "Warning: could not unblock Bluetooth"

# ── Raspberry Pi hardware overlays ────────────────────────────────────────────
CONFIG_TXT=""
for candidate in /boot/firmware/config.txt /boot/config.txt; do
    if [ -f "$candidate" ]; then
        CONFIG_TXT="$candidate"
        break
    fi
done
if [ -n "$CONFIG_TXT" ]; then
    echo "Normalizing SIWWM hardware overlays in ${CONFIG_TXT}..."

    TMP_CONFIG=$(mktemp)
    awk '
        index($0, "dtparam=i2c_arm=on") { next }
        index($0, "dtoverlay=hifiberry-dac") { next }
        index($0, "dtoverlay=i2s-mmap") { next }
        index($0, "dtoverlay=pwm-2chan") { next }
        index($0, "gpio=10=op,dh") { next }
        index($0, "gpio=4=op,dh") { next }
        index($0, "gpio-poweroff") { next }
        index($0, "gpio-shutdown") { next }
        index($0, "dtparam=audio=off") { next }
        /^[[:space:]]*dtoverlay=[[:space:]]*$/ { next }
        /^[[:space:]]*# SIWWM:[[:space:]].*$/ { next }
        /^[[:space:]]*\[all\][[:space:]]*$/ { next }
        { print }
    ' "$CONFIG_TXT" > "$TMP_CONFIG"

    cat >> "$TMP_CONFIG" <<'CONFIG_EOF'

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
CONFIG_EOF

    sudo install -m 0644 "$TMP_CONFIG" "$CONFIG_TXT"
    rm -f "$TMP_CONFIG"
    echo "Hardware overlays normalized; a reboot is required."
else
    echo "Warning: could not find /boot/firmware/config.txt or /boot/config.txt"
fi

# ── Boot: keep Plymouth visible and suppress kernel text ──────────────────────
CMDLINE_FILE=""
for candidate in /boot/firmware/cmdline.txt /boot/cmdline.txt; do
    if [ -f "$candidate" ]; then
        CMDLINE_FILE="$candidate"
        break
    fi
done
if [ -n "$CMDLINE_FILE" ]; then
    cmdline=$(cat "$CMDLINE_FILE")
    for arg in quiet splash plymouth.ignore-serial-consoles; do
        if [[ " $cmdline " != *" $arg "* ]]; then
            cmdline="$cmdline $arg"
        fi
    done
    printf '%s\n' "$cmdline" | sudo tee "$CMDLINE_FILE" > /dev/null
    echo "Boot console configured for Plymouth splash"
else
    echo "Warning: could not find /boot/firmware/cmdline.txt or /boot/cmdline.txt"
fi

# ── udev rule: allow tty group to open /dev/tty0 for VT switching ─────────────
echo 'KERNEL=="tty0", GROUP="tty", MODE="0620"' \
    | sudo tee /etc/udev/rules.d/99-siwwm-tty.rules > /dev/null
sudo udevadm control --reload-rules
sudo udevadm trigger /dev/tty0

# PWM sysfs channels are exported after the service starts. Let the SIWWM
# owner group write enable, period and duty_cycle instead of silently failing.
sudo tee /etc/udev/rules.d/99-siwwm-pwm.rules > /dev/null << 'PWM_RULES'
SUBSYSTEM=="pwm", KERNEL=="pwmchip*", ACTION=="add", GROUP="gpio", MODE="0660"
SUBSYSTEM=="pwm", KERNEL=="pwm[0-9]*", ACTION=="add", GROUP="gpio", MODE="0660"
SUBSYSTEM=="pwm", KERNEL=="pwm[0-9]*", ACTION=="change", GROUP="gpio", MODE="0660"
PWM_RULES
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=pwm

sudo tee /usr/local/libexec/siwwm-pwm-prepare > /dev/null << 'PWM_HELPER'
#!/bin/sh
set -eu
chip=${1:-}
channel=${2:-}
case "$chip" in pwmchip[0-9]) ;; *) exit 2 ;; esac
case "$channel" in 0|1) ;; *) exit 2 ;; esac
chip_dir="/sys/class/pwm/$chip"
channel_dir="$chip_dir/pwm$channel"
[ -d "$chip_dir" ] || exit 1
if [ ! -d "$channel_dir" ]; then
    printf '%s' "$channel" > "$chip_dir/export" 2>/dev/null || true
fi
for attempt in 1 2 3 4 5 6 7 8 9 10; do
    [ -d "$channel_dir" ] && break
    sleep 0.1
done
[ -d "$channel_dir" ] || exit 1
chgrp gpio "$channel_dir" "$channel_dir/enable" "$channel_dir/period" "$channel_dir/duty_cycle" 2>/dev/null || true
chmod 0770 "$channel_dir" 2>/dev/null || true
chmod 0660 "$channel_dir/enable" "$channel_dir/period" "$channel_dir/duty_cycle"
PWM_HELPER
sudo chmod 0755 /usr/local/libexec/siwwm-pwm-prepare

# ── Choose install owner ──────────────────────────────────────────────────────
# Asked up front so the extract step can hand /opt/siwwm to the user the app
# will run as — the launcher applies in-app staged updates there without root.
echo ""
read -r -p "Install systemd autostart service? [y/N] " AUTOSTART_REPLY
SERVICE_USER=""
if [[ "${AUTOSTART_REPLY}" =~ ^[Yy]$ ]]; then
    DEFAULT_USER="${SUDO_USER:-${USER}}"
    read -r -p "Run service as user [default: ${DEFAULT_USER}]: " SERVICE_USER
    SERVICE_USER="${SERVICE_USER:-${DEFAULT_USER}}"

    if ! id -u "${SERVICE_USER}" >/dev/null 2>&1; then
        echo "Error: Linux user '${SERVICE_USER}' does not exist."
        exit 1
    fi
fi
OWNER_USER="${SERVICE_USER:-${SUDO_USER:-${USER}}}"

if ! id -u "${OWNER_USER}" >/dev/null 2>&1; then
    echo "Error: Linux user '${OWNER_USER}' does not exist."
    exit 1
fi

TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT
OWNER_HOME=$(getent passwd "${OWNER_USER}" | cut -d: -f6)

# ── Zaparoo Core ──────────────────────────────────────────────────────────────
# Zaparoo is the sole NFC/RFID reader and mapping service. Run the official
# Linux installer as the SIWWM owner so it creates the user systemd service.
echo "Installing Zaparoo Core..."
ZAPAROO_API=$(curl -fsSL "https://api.github.com/repos/ZaparooProject/zaparoo-core/releases/latest")
ZAPAROO_TARBALL_URL=$(printf '%s' "${ZAPAROO_API}" | python3 -c 'import json,sys; d=json.load(sys.stdin); print(next(a["browser_download_url"] for a in d["assets"] if "zaparoo-linux_arm64-" in a["name"] and a["name"].endswith(".tar.gz")))')
ZAPAROO_TARBALL="${TMP_DIR}/zaparoo-linux-arm64.tar.gz"
if curl -fsSL -o "${ZAPAROO_TARBALL}" "${ZAPAROO_TARBALL_URL}"; then
    ZAPAROO_EXTRACT="${TMP_DIR}/zaparoo-core"
    mkdir -p "${ZAPAROO_EXTRACT}"
    tar -xzf "${ZAPAROO_TARBALL}" -C "${ZAPAROO_EXTRACT}"
    ZAPAROO_BINARY=$(find "${ZAPAROO_EXTRACT}" -type f -name zaparoo -perm -111 | head -n 1)

    if [ -n "${ZAPAROO_BINARY}" ]; then
        sudo -u "${OWNER_USER}" -H mkdir -p "${OWNER_HOME}/.local/bin"
        sudo install -o "${OWNER_USER}" -g "${OWNER_USER}" -m 0755 \
            "${ZAPAROO_BINARY}" "${OWNER_HOME}/.local/bin/zaparoo"
        sudo -u "${OWNER_USER}" -H "${OWNER_HOME}/.local/bin/zaparoo" -install application
        sudo -u "${OWNER_USER}" -H "${OWNER_HOME}/.local/bin/zaparoo" -install desktop
        sudo -u "${OWNER_USER}" -H "${OWNER_HOME}/.local/bin/zaparoo" -install service
        sudo "${OWNER_HOME}/.local/bin/zaparoo" -install hardware
    else
        echo "Warning: Zaparoo binary was not found in the downloaded archive."
    fi
else
    echo "Warning: Zaparoo download failed; install manually from https://zaparoo.org/downloads/"
fi

# Zaparoo uses a systemd user service. SSH/installer sessions have no
# XDG_RUNTIME_DIR or D-Bus user bus, so the upstream installer cannot enable
# or start the service itself. Enable lingering and the unit explicitly.
if id -u "${OWNER_USER}" >/dev/null 2>&1 && command -v loginctl >/dev/null 2>&1; then
    if sudo loginctl enable-linger "${OWNER_USER}" 2>/dev/null; then
        echo "Enabled login lingering for ${OWNER_USER}; Zaparoo starts at boot."
    else
        echo "Warning: could not enable login lingering for ${OWNER_USER}."
    fi
fi
ZAPAROO_USER_UNIT="${OWNER_HOME}/.config/systemd/user/zaparoo.service"
ZAPAROO_BINARY="${OWNER_HOME}/.local/bin/zaparoo"
ZAPAROO_WANTS="$(dirname "${ZAPAROO_USER_UNIT}")/default.target.wants"
if sudo -u "${OWNER_USER}" -H sh -c 'test -f "$1"' sh "${ZAPAROO_USER_UNIT}"; then
    sudo -u "${OWNER_USER}" -H mkdir -p "${ZAPAROO_WANTS}"
    sudo -u "${OWNER_USER}" -H ln -sfn "${ZAPAROO_USER_UNIT}" "${ZAPAROO_WANTS}/zaparoo.service"
    echo "Enabled Zaparoo user service for ${OWNER_USER}."
else
    echo "Warning: Zaparoo user unit was not found at ${ZAPAROO_USER_UNIT}."
fi

# Add a SIWWM handoff marker for Zaparoo launcher hooks. Core executes the
# allowlisted touch command as the selected SIWWM user.
ZAPAROO_CONFIG="${OWNER_HOME}/.config/zaparoo/config.toml"
HANDOFF_MARKER="${OWNER_HOME}/.local/share/SIWWM/zaparoo_handoff"
sudo -u "${OWNER_USER}" -H mkdir -p "$(dirname "${ZAPAROO_CONFIG}")" "$(dirname "${HANDOFF_MARKER}")"
if [ ! -f "${ZAPAROO_CONFIG}" ]; then
    sudo -u "${OWNER_USER}" -H tee "${ZAPAROO_CONFIG}" > /dev/null << ZAPAROO_CONFIG
[launchers]
before_media_start = "**execute:/usr/local/libexec/siwwm-zaparoo-delay"

[readers.scan]
mode = "hold"
exit_delay = 0.0
on_remove = "**execute:/usr/local/libexec/siwwm-zaparoo-remove"

[zapscript]
allow_execute = ["/usr/local/libexec/siwwm-zaparoo-delay", "/usr/local/libexec/siwwm-zaparoo-remove"]
ZAPAROO_CONFIG
else
    sudo -u "${OWNER_USER}" -H python3 - "${ZAPAROO_CONFIG}" << 'PY'
import re
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    text = f.read()

for section, key_line in (
    ("launchers", 'before_media_start = "**execute:/usr/local/libexec/siwwm-zaparoo-delay"'),
    ("readers.scan", 'mode = "hold"\nexit_delay = 0.0\non_remove = "**execute:/usr/local/libexec/siwwm-zaparoo-remove"'),
    ("zapscript", 'allow_execute = ["/usr/local/libexec/siwwm-zaparoo-delay", "/usr/local/libexec/siwwm-zaparoo-remove"]'),
):
    header = "[" + section + "]"
    key = key_line.split("=", 1)[0].strip()

    if re.search(r"(?m)^" + re.escape(header) + r"\s*$", text):
        text = re.sub(
            r"(?ms)^" + re.escape(header) + r"\s*$\n(?:(?!^\[).)*",
            lambda m: re.sub(r"(?m)^" + re.escape(key) + r"\s*=.*$\n?", "", m.group(0), count=1)
                      + key_line + "\n",
            text,
            count=1,
        )
    else:
        text = text.rstrip() + "\n\n" + header + "\n" + key_line + "\n"

with open(path, "w", encoding="utf-8") as f:
    f.write(text)

try:
    import tomllib
except ImportError:
    pass
else:
    try:
        with open(path, "rb") as f:
            tomllib.load(f)
    except tomllib.TOMLDecodeError:
        import shutil
        shutil.copy2(path, path + ".siwwm-invalid-backup")
        minimal = '''[launchers]
before_media_start = "**execute:/usr/local/libexec/siwwm-zaparoo-delay"

[readers.scan]
mode = "hold"
exit_delay = 0.0
on_remove = "**execute:/usr/local/libexec/siwwm-zaparoo-remove"

[zapscript]
allow_execute = ["/usr/local/libexec/siwwm-zaparoo-delay", "/usr/local/libexec/siwwm-zaparoo-remove"]
'''
        with open(path, "w", encoding="utf-8") as f:
            f.write(minimal)
PY
fi

sudo tee /usr/local/libexec/siwwm-zaparoo-delay > /dev/null << 'ZAPAROO_DELAY_SCRIPT'
#!/usr/bin/env bash
set -e
DATA_ROOT="${DATA_ROOT:-${XDG_DATA_HOME:-$HOME/.local/share}/SIWWM}"
DELAY=$(python3 -c 'import json,sys; p=sys.argv[1]; d=json.load(open(p)) if __import__("os").path.isfile(p) else {}; print(d.get("app",{}).get("zaparoo_start_delay_sec","1"))' "${DATA_ROOT}/config.json" 2>/dev/null || echo 1)
case "${DELAY}" in
    ''|*[!0-9.]* ) DELAY=1 ;;
esac
python3 -c 'import time,sys; time.sleep(float(sys.argv[1]))' "${DELAY}" 2>/dev/null || sleep "${DELAY}"
mkdir -p "${DATA_ROOT}"
touch "${DATA_ROOT}/zaparoo_handoff"
ZAPAROO_DELAY_SCRIPT
sudo chmod 0755 /usr/local/libexec/siwwm-zaparoo-delay

sudo tee /usr/local/libexec/siwwm-zaparoo-remove > /dev/null << 'ZAPAROO_REMOVE_SCRIPT'
#!/usr/bin/env bash
set -e
exec /usr/local/bin/siwwm --stop-media
ZAPAROO_REMOVE_SCRIPT
sudo chmod 0755 /usr/local/libexec/siwwm-zaparoo-remove

ZAPAROO_LAUNCHERS="${OWNER_HOME}/.local/share/zaparoo/launchers"
sudo -u "${OWNER_USER}" -H mkdir -p "${ZAPAROO_LAUNCHERS}"
sudo -u "${OWNER_USER}" -H tee "${ZAPAROO_LAUNCHERS}/SIWWM.toml" > /dev/null << ZAPAROO_LAUNCHER
[[launchers.custom]]
id = "SIWWM"
system = "Video"
media_dirs = [
  "${OWNER_HOME}/.local/share/SIWWM/media",
  "${OWNER_HOME}/.local/share/SIWWM/tv",
  "${OWNER_HOME}/.local/share/SIWWM/ambient"
]
file_exts = [".mp4", ".mkv", ".avi", ".mov", ".m4v", ".webm", ".wmv", ".flv", ".f4v", ".mpg", ".mpeg", ".vob"]
execute = "/usr/local/bin/siwwm --play-media \"[[media_path]]\""
lifecycle = "blocking"
ZAPAROO_LAUNCHER

# ── Download tarball ───────────────────────────────────────────────────────────
echo "Downloading ${TARBALL}..."
curl -fsSL -o "${TMP_DIR}/${TARBALL}" "${DOWNLOAD_URL}"

# ── Extract to install directory ───────────────────────────────────────────────
# Tarball structure: usr/local/bin/240mp + usr/local/share/240mp/...
# The binary remains 240mp for upstream build compatibility; SIWWM is the
# installed application name and data/service namespace.
# We strip the usr/local prefix and place files directly in $INSTALL_DIR.
echo "Extracting to ${INSTALL_DIR}..."
sudo mkdir -p "${INSTALL_DIR}"
sudo tar -xzf "${TMP_DIR}/${TARBALL}" \
    --strip-components=3 \
    -C "${INSTALL_DIR}"

# Owned by the running user so the launcher can swap in staged in-app updates.
sudo chown -R "${OWNER_USER}:" "${INSTALL_DIR}"

# ── Boot splash: testbild.png during OS startup ──────────────────────────────
if [ -f "${INSTALL_DIR}/share/240mp/assets/images/testbild.png" ]; then
    SPLASH_THEME_DIR="/usr/share/plymouth/themes/siwwm"
    sudo mkdir -p "$SPLASH_THEME_DIR"
    sudo install -m 0644 "${INSTALL_DIR}/share/240mp/assets/images/testbild.png" "$SPLASH_THEME_DIR/testbild.png"
    sudo tee "$SPLASH_THEME_DIR/siwwm.script" > /dev/null << 'PLYMOUTH_SCRIPT'
Plymouth.set_mode("boot");

screen_width = Window.GetWidth();
screen_height = Window.GetHeight();
image = Image("testbild.png");
scaled = image.Scale(screen_width, screen_height);
sprite = Sprite(scaled);
sprite.SetPosition(0, 0);
PLYMOUTH_SCRIPT
    sudo tee "$SPLASH_THEME_DIR/siwwm.plymouth" > /dev/null << 'PLYMOUTH_THEME'
[Plymouth Theme]
Name=SIWWM
Description=SIWWM Testbild Boot Splash
ModuleName=script

[script]
ImageDir=/usr/share/plymouth/themes/siwwm
ScriptFile=/usr/share/plymouth/themes/siwwm/siwwm.script
PLYMOUTH_THEME
    sudo plymouth-set-default-theme -R siwwm || true
    echo "Boot splash configured with testbild.png"
else
    echo "Warning: boot splash image not found in the installed assets"
fi

# ── Create launcher ────────────────────────────────────────────────────────────
echo "Creating launcher at ${LAUNCHER}..."
sudo tee "${LAUNCHER}" > /dev/null << 'LAUNCHER_SCRIPT'
#!/usr/bin/env bash
# SIWWM launcher — applies staged in-app updates, then auto-detects the
# display platform and execs the binary.
INSTALL_DIR="/opt/siwwm"

# Tells the app this launcher knows how to apply staged updates; the in-app
# updater refuses to stage anything without it (older installs must re-run
# this installer once to pick up the launcher/240mp-stop contract).
export MP240_LAUNCHER_API=1

# Log Raspberry Pi supply/throttling state for diagnosis at boot and in journal.
if command -v vcgencmd >/dev/null 2>&1; then
    THROTTLED=$(vcgencmd get_throttled 2>/dev/null || true)
    logger -t siwwm-supply "${THROTTLED:-get_throttled unavailable}"
fi

# ── Apply a staged in-app update ───────────────────────────────────────────────
# The app downloads the release tarball to DATA_ROOT/updates and writes
# staged.sha256 ("<sha256>  <tarball>", coreutils format). Applied here, before
# exec, so it works identically for manual runs, desktop sessions, and the
# autostart service (which relaunches through this script on exit code 11 —
# see 240mp-stop). Mirror any DATA_ROOT override into the app's environment
# (e.g. the systemd unit) or this block won't find the staging directory.
UPDATES_DIR="${DATA_ROOT:-${XDG_DATA_HOME:-$HOME/.local/share}/SIWWM}/updates"

# Crash recovery: a previous apply died between the child renames below.
if [ ! -x "$INSTALL_DIR/bin/240mp" ] && [ -x "$INSTALL_DIR/.new/bin/240mp" ]; then
    for d in "$INSTALL_DIR"/.new/*; do mv -f "$d" "$INSTALL_DIR/"; done
    rm -rf "$INSTALL_DIR/.new" "$INSTALL_DIR/.old"
fi

if [ -f "$UPDATES_DIR/staged.sha256" ] && [ -w "$INSTALL_DIR" ]; then
    if ( cd "$UPDATES_DIR" && sha256sum -c --status staged.sha256 ); then
        STAGED_TARBALL=$(awk '{print $2}' "$UPDATES_DIR/staged.sha256")
        rm -rf "$INSTALL_DIR/.new" "$INSTALL_DIR/.old"
        mkdir -p "$INSTALL_DIR/.new" "$INSTALL_DIR/.old"
        # Extract fully, then swap top-level dirs (bin, share) via rename —
        # shrinks the power-loss window from the whole extraction to two mv's,
        # and drops files that no longer exist in the new release.
        if tar -xzf "$UPDATES_DIR/$STAGED_TARBALL" --strip-components=3 -C "$INSTALL_DIR/.new" \
           && [ -x "$INSTALL_DIR/.new/bin/240mp" ]; then
            for d in "$INSTALL_DIR"/.new/*; do
                name=$(basename "$d")
                [ -e "$INSTALL_DIR/$name" ] && mv "$INSTALL_DIR/$name" "$INSTALL_DIR/.old/$name"
                mv "$d" "$INSTALL_DIR/$name"
            done
            rm -rf "$INSTALL_DIR/.new" "$INSTALL_DIR/.old"
            rm -f "$UPDATES_DIR/$STAGED_TARBALL" "$UPDATES_DIR/staged.sha256" "$UPDATES_DIR/staged.json"
        else
            # Bad extract: keep the old tree; .failed stops a retry every boot.
            rm -rf "$INSTALL_DIR/.new" "$INSTALL_DIR/.old"
            mv -f "$UPDATES_DIR/staged.sha256" "$UPDATES_DIR/staged.sha256.failed" 2>/dev/null
        fi
    else
        # Corrupt/partial stage — discard; the app re-offers the update.
        rm -f "$UPDATES_DIR/staged.sha256" "$UPDATES_DIR/staged.json"
    fi
fi

if [ -n "${WAYLAND_DISPLAY:-}" ]; then
    QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-wayland}"
elif [ -n "${DISPLAY:-}" ]; then
    QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-xcb}"
else
    # No display server — use EGLFS for headless/kiosk mode (RPi Lite)
    QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-eglfs}"
    export QT_QPA_EGLFS_ALWAYS_SET_MODE=1
    export QT_QPA_EGLFS_KMS_ATOMIC=1

    # Point Qt EGLFS at the DRM card that has a real display pipeline. Render-
    # only nodes (v3d) have no connector dirs under /sys/class/drm and make Qt
    # fail with "drmModeGetResources failed (Operation not supported)". On
    # Pi3B+/Pi4 the display card happens to be card0 (auto-pick works), but on
    # Pi5 the v3d render node often enumerates first, so we must select the
    # right card explicitly. Prefer a connected connector; fall back to the
    # first card that has any connector at all.
    KMS_CARD=""
    for s in /sys/class/drm/card*-*/status; do
        [ -e "$s" ] || continue
        if [ "$(cat "$s")" = "connected" ]; then
            n=$(basename "$(dirname "$s")"); KMS_CARD="${n%%-*}"; break
        fi
    done
    if [ -z "$KMS_CARD" ]; then
        for d in /sys/class/drm/card*-*; do
            [ -e "$d" ] || continue
            n=$(basename "$d"); KMS_CARD="${n%%-*}"; break
        done
    fi
    if [ -n "$KMS_CARD" ] && [ -e "/dev/dri/$KMS_CARD" ]; then
        KMS_CONF="${XDG_RUNTIME_DIR:-/tmp}/siwwm-kms.json"
        printf '{ "device": "/dev/dri/%s" }\n' "$KMS_CARD" > "$KMS_CONF"
        export QT_QPA_EGLFS_KMS_CONFIG="$KMS_CONF"
    fi
fi

export QT_QPA_PLATFORM
export QML2_IMPORT_PATH="/usr/lib/aarch64-linux-gnu/qt6/qml"

exec "${INSTALL_DIR}/bin/240mp" "$@"
LAUNCHER_SCRIPT

sudo chmod +x "${LAUNCHER}"

# ── Privileged display-mode helper ────────────────────────────────────────────
# Only this fixed helper can edit config.txt and is restricted to 4:3/16:9.
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
sudo mkdir -p /usr/local/libexec
if [ -f "${SCRIPT_DIR}/siwwm-display-mode" ]; then
    sudo install -m 0755 "${SCRIPT_DIR}/siwwm-display-mode" /usr/local/libexec/siwwm-display-mode
elif [ -f "${PWD}/scripts/siwwm-display-mode" ]; then
    sudo install -m 0755 "${PWD}/scripts/siwwm-display-mode" /usr/local/libexec/siwwm-display-mode
else
    curl -fsSL "https://github.com/${REPO}/releases/download/${VERSION}/siwwm-display-mode" \
        -o "${TMP_DIR}/siwwm-display-mode"
    sudo install -m 0755 "${TMP_DIR}/siwwm-display-mode" /usr/local/libexec/siwwm-display-mode
fi

DISPLAY_OWNER="${OWNER_USER}"
sudo tee /etc/sudoers.d/siwwm-display-mode > /dev/null << SUDOERS
${DISPLAY_OWNER} ALL=(root) NOPASSWD: /usr/local/libexec/siwwm-display-mode *
${DISPLAY_OWNER} ALL=(root) NOPASSWD: /usr/local/libexec/siwwm-pwm-prepare *
SUDOERS
sudo chmod 0440 /etc/sudoers.d/siwwm-display-mode

sudo tee /etc/sudoers.d/siwwm-system-actions > /dev/null << SUDOERS
${DISPLAY_OWNER} ALL=(root) NOPASSWD: /usr/bin/systemctl poweroff
${DISPLAY_OWNER} ALL=(root) NOPASSWD: /usr/bin/systemctl reboot
${DISPLAY_OWNER} ALL=(root) NOPASSWD: /usr/bin/systemctl start siwwm-terminal.service
SUDOERS
sudo chmod 0440 /etc/sudoers.d/siwwm-system-actions
sudo visudo -c >/dev/null

# ── Optional: systemd autostart ───────────────────────────────────────────────
if [[ "${AUTOSTART_REPLY}" =~ ^[Yy]$ ]]; then
    sudo tee "${SYSTEMD_SERVICE}" > /dev/null << UNIT
[Unit]
Description=SIWWM Media Player
After=multi-user.target sound.target

[Service]
Type=simple
User=${SERVICE_USER}
SupplementaryGroups=tty video input i2c gpio dialout bluetooth
AmbientCapabilities=CAP_SYS_TTY_CONFIG
Environment=QT_QPA_PLATFORM=eglfs
Environment=QT_QPA_EGLFS_ALWAYS_SET_MODE=1
Environment=QT_QPA_EGLFS_KMS_ATOMIC=1
Environment=QML2_IMPORT_PATH=/usr/lib/aarch64-linux-gnu/qt6/qml
Environment=MP240_AUTOSTART=1
ExecStartPre=+-/usr/bin/systemctl stop siwwm-terminal.service
# Full CPU clock while the app runs: the default governor speeds up only after frames are late.
ExecStartPre=+-/bin/sh -c 'for g in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor; do echo performance > \$\$g; done'
ExecStopPost=+-/bin/sh -c 'for g in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor; do echo ondemand > \$\$g; done'
ExecStart=${LAUNCHER}
Restart=on-failure
RestartSec=5s
RestartPreventExitStatus=10 12 13
StandardOutput=journal
StandardError=journal

[Install]
WantedBy=multi-user.target
UNIT

    sudo rm -f /usr/local/bin/siwwm-stop

    # On-demand login shell for "Exit to Terminal". Not enabled (no boot race with
    # siwwm.service; getty@tty1 stays masked. Started only by the UI Terminal action, and
    # stopped again by siwwm.service's ExecStartPre when the app comes back.
    sudo tee /etc/systemd/system/siwwm-terminal.service > /dev/null << 'TERMINAL_UNIT'
[Unit]
Description=SIWWM exit-to-terminal login shell

[Service]
Type=idle
ExecStart=-/sbin/agetty --noclear tty1 linux
StandardInput=tty
StandardOutput=tty
TTYPath=/dev/tty1
TTYReset=yes
TTYVHangup=yes
KillMode=process
Restart=no
TERMINAL_UNIT

    sudo systemctl mask getty@tty1.service autovt@.service
    sudo systemctl daemon-reload
    sudo systemctl enable siwwm.service
    echo "Service installed and enabled."
    echo "Start now with: sudo systemctl start siwwm"
fi

echo ""
echo "SIWWM ${VERSION} installed successfully."
echo "Run: siwwm"
