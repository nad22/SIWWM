"""The set-top box on top of mpv instead of the MiSTer's H.264 core (added for the SIWWM port, 2027-01-01).

    python3 -m tvsim.player.mpv_tv --socket /tmp/mpv.sock --data ~/.local/share/SIWWM/tv-simulator --media ~/.local/share/SIWWM/tv

mpv is started by SIWWM with --idle=yes --force-window=yes --input-ipc-server=<socket>. This program connects to it as a second
client, plays what the schedule says, draws the same graphics as on the MiSTer with mpv's overlay-add, and ends when mpv ends.
The remote's keys arrive through mpv: this program binds them to "script-message tvsim <action>".
"""
import argparse
import datetime as dt
import os
import random
import subprocess
import sys
import tempfile
import threading
import time

os.environ.setdefault('TVSIM_BACKEND', 'mpv')              # before the guide's colours and the verdict limits are set up

from .. import localindex, streams
from ..schedule import Scheduler
from ..store import channels_from_json, items_from_catalog, load_json
from . import guide
from .app import App, BLUE, CYAN, WHITE, YELLOW, TUNING_MAX, fit, make_logger, nice_title
from .aspect import AspectBook
from .mpv_ipc import Mpv, MpvGone
from .overlay import OV_H, OV_W, Canvas

OVERLAY_ID = 7
SETTLE = 0.25                                              # a channel is loaded when the remote has been still for this long
MIN_STATIC = 0.5
RESCAN = 600.0
KEYS = {'UP': 'up', 'DOWN': 'down', 'LEFT': 'left', 'RIGHT': 'right', 'ENTER': 'ok', 'KP_ENTER': 'ok', 'SPACE': 'ok', 'ESC': 'back',
        'BS': 'back', 'g': 'guide', 'TAB': 'guide', 'PLAYPAUSE': 'guide', 'PLAY': 'guide', 'm': 'menu', 'z': 'menu', 'i': 'info',
        'PGUP': 'pgup', 'PGDWN': 'pgdn', '.': 'up', ',': 'down', 'STOP': 'quit', 'q': 'quit', 'FORWARD': 'ff', 'REWIND': 'rw',
        'NEXT': 'next', 'PREV': 'prev', 'WHEEL_UP': 'wheel+', 'WHEEL_DOWN': 'wheel-'}
for _d in range(10):
    KEYS['%d' % _d] = KEYS['KP%d' % _d] = 'digit:%d' % _d


class MpvOverlay:
    """The 640x480 canvas as an mpv overlay, scaled to the screen."""

    def __init__(self, mpv, folder):
        self.mpv = mpv
        self.canvas = Canvas()
        self.files = [os.path.join(folder, 'tvsim-%d-%d.bgra' % (os.getpid(), i)) for i in range(3)]
        self.turn = 0
        self.shown = None
        self.screen = None                                 # mpv's osd-dimensions

    def place(self):
        """-> (x, width, height) on the screen. A CRT (SD signal) is filled; on a wide screen the 4:3 picture stays 4:3."""
        d = self.screen or {}
        w, h, aspect = int(d.get('w') or 0), int(d.get('h') or 0), d.get('aspect') or 0
        if w <= 0 or h <= 0:
            return None
        if (h <= 576 and w <= 768) or aspect < 1.4:
            return 0, w, h
        width = int(w * (4 / 3) / aspect)
        return (w - width) // 2, width, h

    def show(self):
        at = self.place()
        if at is None:
            return False                                   # no window yet: try again soon
        x, w, h = at
        buf = self.canvas.buf
        row = OV_W * 4
        used = len(buf.rstrip(b'\0'))
        if not used:
            self.hide()
            return True
        top = (len(buf) - len(buf.lstrip(b'\0'))) // row   # only the rows that are drawn on: mpv blends less
        rows = -(-used // row) - top
        self.turn = (self.turn + 1) % len(self.files)
        with open(self.files[self.turn], 'wb') as f:
            f.write(memoryview(buf)[top * row:(top + rows) * row])
        y0, y1 = top * h // OV_H, (top + rows) * h // OV_H
        self.mpv.send('overlay-add', OVERLAY_ID, x, y0, self.files[self.turn], 0, 'bgra', OV_W, rows, row, w, max(1, y1 - y0))
        self.shown = self.turn
        return True

    def hide(self):
        self.shown = None
        self.mpv.send('overlay-remove', OVERLAY_ID)

    def close(self):
        for path in self.files:
            try:
                os.remove(path)
            except OSError:
                pass


def crop_rect(w, h, aspect, steps):
    """-> (w, h, x, y) in pixels after cutting a picture of `aspect` to each shape in turn, or None for the whole picture."""
    if not steps or not w or not h or not aspect:
        return None
    cw, ch, cur = float(w), float(h), float(aspect)
    for a, b in steps:
        want = a / b
        if cur > want:
            cw *= want / cur
        else:
            ch *= cur / want
        cur = want
    cw, ch = int(cw) // 2 * 2, int(ch) // 2 * 2
    if cw >= w - 2 and ch >= h - 2:
        return None
    return cw, ch, (w - cw) // 4 * 2, (h - ch) // 4 * 2


def premultiplied(bgra):
    """mpv wants the colours multiplied by their transparency; the logo files have them as drawn."""
    out = bytearray(bgra)
    for i in range(0, len(out), 4):
        a = out[i + 3]
        if a < 255:
            out[i], out[i + 1], out[i + 2] = out[i] * a // 255, out[i + 1] * a // 255, out[i + 2] * a // 255
    return bytes(out)


class MpvApp(App):
    FILES = ('channels.json', 'runtime_catalog.json', 'config.json', 'local_channels.json', 'local_catalog.json')

    def __init__(self, folder, log, mpv, media, mpv_program='mpv', first_name='TV 1', temp=None):
        super().__init__(folder, log)
        self.mpv, self.media, self.mpv_program, self.first_name = mpv, media, mpv_program, first_name
        self.ov = MpvOverlay(mpv, temp or tempfile.gettempdir())
        self.ring = self.pad = self                        # (the base class asks these for the picture count and the remote)
        self.actions = []
        self.progress = None                               # (files read, files in all) while the folder is read for the first time
        self.scanned = threading.Event()
        self.rescan = False
        self.retune, self.changed_at = True, 0.0
        self.pictures, self.started, self.idle = False, 0, True
        self.playing, self.errors = [], 0
        self.told = None
        self.last_tell = 0.0
        self.studio = None

    # what the base class expects from the MiSTer ---------------------------------------------------------------------------------
    def status(self):
        seen = self.pictures and time.monotonic() - self.tuning_start >= MIN_STATIC
        return {'pictures_seen': 2 if seen else 0}

    def core_taken_over(self, deep):
        return False

    def poll(self):
        self.pump()
        out, self.actions = self.actions, []
        return out

    def pump(self):
        """Take in what mpv reported."""
        if self.mpv.gone:
            raise MpvGone('mpv has ended')
        while not self.mpv.events.empty():
            ev = self.mpv.events.get_nowait()
            name = ev['event']
            if name == 'client-message':
                args = ev.get('args') or []
                if len(args) == 2 and args[0] == 'tvsim':
                    self.actions.append(args[1])
            elif name == 'start-file':
                self.started += 1
                self.idle = False
            elif name == 'playback-restart':
                self.pictures = True
            elif name == 'file-loaded':
                self.apply_shape()
            elif name == 'end-file' and ev.get('reason') == 'error':
                self.errors += 1
                self.rescan = True                         # (the file is probably gone)
                if self.errors == 1:
                    self.log('  mpv could not play it: %s' % ev.get('file_error', '?'))
            elif name == 'property-change':
                if ev.get('name') == 'osd-dimensions' and ev.get('data') != self.ov.screen:
                    self.ov.screen = ev.get('data')
                    self.dirty = True
                elif ev.get('name') == 'idle-active':
                    self.idle = bool(ev.get('data'))

    # data ------------------------------------------------------------------------------------------------------------------------
    def load_data(self):
        """Studio's channels when there are any, else the ones made from the folder."""
        stamp = self.file_stamp()

        def read(name, default):
            try:
                return load_json(os.path.join(self.folder, name))
            except (OSError, ValueError):
                return default
        cfg = read('config.json', {})
        cfg.setdefault('sources', {})
        cfg['sources'] = dict(cfg['sources'], local={'type': 'local', 'server': self.media})
        channels, items = [], {}
        for chan_file, item_file in (('channels.json', 'runtime_catalog.json'), ('local_channels.json', 'local_catalog.json')):
            try:
                channels = channels_from_json(read(chan_file, {'channels': []}))
                items = items_from_catalog(read(item_file, {'items': []}))
            except (KeyError, TypeError, ValueError) as exc:
                self.log('%s cannot be used: %s' % (chan_file, exc))
                channels = []
            if channels:
                break
        if not channels:
            return False
        number = self.channels[self.idx].number if self.channels else self.last_channel()
        self.cfg, self.items, self.channels = cfg, items, channels
        self.logo_cache, self.guide_cache = {}, {}
        self.sched = Scheduler(items)
        self.aspects = AspectBook(os.path.join(self.folder, 'aspects.json'), cfg.get('aspect_default', 'Fit'))
        self.idx = next((i for i, c in enumerate(channels) if c.number == number), 0)
        self.guide_open = self.guide_info = False          # (its selection may point past the new channels)
        self.stamp = self.seen_stamp = stamp
        return True

    def last_channel(self):
        try:
            with open(os.path.join(self.folder, 'last_channel.txt'), encoding='ascii') as f:
                return int(f.read())
        except (OSError, ValueError):
            return None

    def save_channel(self):
        try:
            with open(os.path.join(self.folder, 'last_channel.txt'), 'w', encoding='ascii') as f:
                f.write(str(self.channels[self.idx].number))
        except (OSError, IndexError):
            pass

    def scan_folder(self):
        def progress(n, total):
            self.progress = (n, total)
            if self.setup:
                self.dirty = True
        while not (self.quit or self.mpv.gone):
            try:
                n = localindex.refresh(self.media, self.folder, self.mpv_program, progress, lambda: self.quit or self.mpv.gone,
                                       self.first_name)
                if not self.scanned.is_set():
                    self.log('TV folder %s: %d channels' % (self.media, n))
            except Exception as exc:                       # (a scan that fails must not take the running picture with it)
                self.log('the TV folder could not be read: %s' % exc)
            self.progress = None
            self.scanned.set()
            self.dirty = True
            end = time.monotonic() + (RESCAN if self.channels else 15.0)
            time.sleep(2)
            self.rescan = False
            while time.monotonic() < end and not (self.rescan or self.quit or self.mpv.gone):
                time.sleep(0.5)

    def logo_for(self, ch):
        fresh = ch.meta.get('logo') and ch.meta['logo']['file'] not in self.logo_cache
        got = super().logo_for(ch)
        if got and fresh:
            self.logo_cache[got[0]['file']] = premultiplied(got[1])
            return got[0], self.logo_cache[got[0]['file']]
        return got

    # drawing ---------------------------------------------------------------------------------------------------------------------
    def draw_setup(self, c):
        c.rect(0, 0, 640, 480, BLUE)
        c.rect(0, 120, 640, 4, CYAN)
        c.text(320 - c.text_width('TV SIMULATOR', 4) // 2, 60, 'TV SIMULATOR', YELLOW, BLUE, 4)
        if not self.scanned.is_set():
            c.text(48, 200, 'Reading your TV folder...', WHITE, BLUE, 2)
            if self.progress:
                c.text(48, 240, 'New file %d of %d' % (self.progress[0] + 1, self.progress[1]), CYAN, BLUE, 2)
            c.text(48, 300, 'This takes a while only once.', WHITE, BLUE, 2)
        else:
            addr, code = self.studio_lines()
            c.text(48, 144, 'There is nothing to show yet.', WHITE, BLUE, 2)
            c.text(48, 184, '1. Copy videos to the TV folder:', WHITE, BLUE, 2)
            for k in range(0, min(len(self.media), 136), 68):
                c.text(48, 210 + k // 68 * 12, self.media[k:k + 68], CYAN, BLUE, 1)
            c.text(48, 240, '   Each subfolder is a channel.', WHITE, BLUE, 2)
            c.text(48, 284, '2. Or use Jellyfin or Plex. Open:', WHITE, BLUE, 2)
            c.text(48, 312, addr or 'No network', CYAN, BLUE, 2)
            c.text(48, 340, '   and type this code:', WHITE, BLUE, 2)
            c.text(320 - c.text_width(code or '----', 5) // 2, 372, code or '----', YELLOW, BLUE, 5)
        c.text(48, 448, 'BACK twice: main menu', CYAN, BLUE, 1)

    # input -----------------------------------------------------------------------------------------------------------------------
    def handle(self, a):
        if a == 'quit':
            self.quit = self.stop = True
            return
        if self.setup:
            if a == 'back':
                super().handle(a)
            return
        if self.guide_open:                                # keys a VCR has and a gamepad does not
            a = {'ff': 'menu', 'rw': 'info', 'next': 'pgdn', 'prev': 'pgup', 'wheel+': 'down', 'wheel-': 'up'}.get(a, a)
        else:
            a = {'ff': 'right', 'rw': 'left', 'next': 'up', 'prev': 'down', 'wheel+': 'up', 'wheel-': 'down'}.get(a, a)
        super().handle(a)

    def change(self, delta=0, number=None):
        before = self.idx
        super().change(delta, number)
        if self.idx != before:
            self.changed_at = time.monotonic()
            self.retune = True
            self.start_static()
            self.mpv.send('stop')                          # the old channel is gone at once, as on a real set
            self.tell()
            self.save_channel()

    def start_static(self):
        self.tuning = 'CH %02d' % self.channels[self.idx].number
        self.tuning_start = time.monotonic()
        self.tuning_until = self.tuning_start + TUNING_MAX
        self.pictures = False
        self.dirty = True

    def cycle_aspect(self, step):
        """Next / previous picture shape. mpv changes it while playing."""
        item = self.sched.now(self.channels[self.idx], dt.datetime.now())[0].item
        if item.kind == 'filler':
            return
        self.aspects.cycle(item, step)
        name, text = self.aspects.describe(item)
        self.aspect_msg, self.aspect_until = '%s: %s' % (name.upper(), text), time.monotonic() + 3.5
        self.apply_shape()
        self.dirty = True

    def current_item(self):
        return self.playing[min(max(self.started, 1), len(self.playing)) - 1] if self.playing else None

    def apply_shape(self):
        item = self.current_item()
        steps = self.aspects.steps(item) if item and self.aspects else []
        rect = None
        if steps:
            v = self.mpv.get('video-params') or {}
            if not v.get('w'):
                v = {'w': self.mpv.get('width'), 'h': self.mpv.get('height')}
                v['aspect'] = v['w'] / v['h'] if v['w'] and v['h'] else None
            rect = crop_rect(v.get('w'), v.get('h'), v.get('aspect'), steps)
        self.mpv.send('set_property', 'video-crop', '%dx%d+%d+%d' % rect if rect else '')

    def tell(self):
        """Tell SIWWM what is on, for the display on the device."""
        if not self.channels:
            return
        ch = self.channels[self.idx]
        item = self.sched.programme(ch, dt.datetime.now()).item
        now = (str(ch.number), ch.name, '' if item.kind == 'filler' else nice_title(item))
        if now != self.told:
            self.told = now
            self.mpv.send('script-message', 'tvsim-channel', *now)

    def service(self):
        mono = time.monotonic()
        if mono - self.last_tell >= 1.0:
            self.last_tell = mono
            self.dirty = self.dirty or self.setup          # the address and code appear as soon as Studio is up
            self.tell()
        return super().service()

    # playing ---------------------------------------------------------------------------------------------------------------------
    def load(self, item, offset, mode):
        st = streams.stream(self.cfg, item, offset, '%032x' % random.getrandbits(128))
        if st.prepare:
            st.prepare('v')
        url, opts = st.video_url, {}
        if url.lower().endswith('.iso') and '://' not in url:
            opts['dvd-device'] = url
            url = 'dvd://1'
        if st.seek_s > 0:
            opts['start'] = '%.3f' % st.seek_s
        if st.headers:
            opts['http-header-fields'] = ','.join('%s: %s' % kv for kv in st.headers.items())
        if '.plex.direct' in url:                          # (as SIWWM does: the bundled CA list may not know their chain)
            opts['tls-verify'] = 'no'
        self.mpv.call('loadfile', url, mode, -1, opts)

    def follow_up(self, ch, airing):
        """The clips that follow `airing` without a gap and can be opened ahead of time. -> ([item], end of the last one)"""
        out, end = [], airing.end
        for a in self.sched.day(ch, dt.date.today()):
            if a.start < airing.end:
                continue
            src = self.cfg['sources'].get(a.item.id.split(':', 1)[0], {})
            if a.start != end or a.item.kind == 'filler' or len(out) >= 40 or (src.get('type') == 'plex' and not a.item.direct_ok):
                break
            out.append(a.item)
            end = a.end
        return out, end

    def play(self, ch, airing, off, gap=False):
        item = airing.item
        if self.retune:
            self.start_static()
            while time.monotonic() - self.changed_at < SETTLE:
                if self.service():
                    return
                time.sleep(0.02)
            self.retune = False
        rest, end = ([], airing.end) if gap else self.follow_up(ch, airing)
        midnight = dt.datetime.combine(dt.date.today(), dt.time())
        self.end_ts = (midnight + dt.timedelta(seconds=end)).timestamp()
        self.chain_on, self.slot_key = not gap, self.programme_key(ch)
        self.pump()
        self.playing, self.started, self.errors, self.pictures = [item], 0, 0, False
        self.log('ch %d: %s (%s, %s) at %ds, then %d more clips' % (
            ch.number, item.title, item.kind, 'direct' if item.direct_ok else 'transcode', off, len(rest)))
        try:
            self.load(item, off, 'replace')
            for nxt in rest:
                self.load(nxt, 0, 'append')
                self.playing.append(nxt)
            self.mpv.send('set_property', 'pause', False)
            while not self.service():
                if self.started and self.idle:             # everything in the list was played (or failed)
                    break
                time.sleep(0.02)
            else:
                return
        finally:
            self.chain_on = False
        self.tuning = ''
        if self.errors >= len(self.playing):
            raise RuntimeError('%s cannot be played' % item.title)
        if self.end_ts - time.time() > 2 and not gap:      # shorter than the catalog says
            self.wait_slate(ch.name.upper(), 'Back in a moment', self.end_ts)
        else:
            while not self.service():
                time.sleep(0.02)

    def wait_slate(self, title, sub, until_ts, pattern=False):
        self.mpv.send('stop')
        self.playing, self.tuning, self.retune = [], '', False
        super().wait_slate(title, sub, until_ts, pattern)

    # the whole run -----------------------------------------------------------------------------------------------------------------
    def start_studio(self):
        """The web page for building channels runs as long as the TV does."""
        env = dict(os.environ, C90_DATA=self.folder, TVSIM_LOCAL=self.media, TVSIM_MPV=self.mpv_program, TVSIM_FIRST=self.first_name,
                   TVSIM_WATCH_STDIN='1')
        try:
            self.studio = subprocess.Popen([sys.executable, '-m', 'tvsim.studio'], env=env, stdin=subprocess.PIPE)
        except OSError as exc:
            self.log('the channel editor did not start: %s' % exc)

    def run(self):
        for prop in ('osd-dimensions', 'idle-active'):
            self.mpv.call('observe_property', 1 if prop == 'idle-active' else 2, prop)
        section = ''.join('%s script-message tvsim %s\n' % kv for kv in KEYS.items())
        self.mpv.call('define-section', 'tvsim', section, 'force')
        self.mpv.call('enable-section', 'tvsim', 'allow-hide-cursor+allow-vo-dragging')
        self.start_studio()
        self.static_frame()
        threading.Thread(target=self.scan_folder, daemon=True).start()
        failures = 0
        try:
            if not self.load_data():
                self.wait_setup()
            self.show_banner()
            while not self.quit:
                self.stop = False
                if self.reload_pending:
                    self.reload_pending = False
                    before = self.channels[self.idx]
                    if self.load_data():
                        self.log('channels reloaded: %d channels' % len(self.channels))
                        self.retune = self.channels[self.idx] != before
                    else:
                        self.stamp = self.seen_stamp
                ch = self.channels[self.idx]
                now = dt.datetime.now()
                airing, off = self.sched.now(ch, now)
                midnight = dt.datetime.combine(now.date(), dt.time())
                self.end_ts = (midnight + dt.timedelta(seconds=airing.end)).timestamp()
                item = airing.item
                if not self.sched.is_ad(ch, item) and off < 8:
                    self.show_banner()
                try:
                    if item.kind == 'filler':
                        self.gap(ch, airing, off)
                    elif off >= item.duration - 2:
                        self.wait_slate(ch.name.upper(), '', self.end_ts)
                    else:
                        self.play(ch, airing, off)
                    failures = 0
                except MpvGone:
                    raise
                except (RuntimeError, OSError) as exc:
                    failures += 1
                    self.log('  FAILED: %s' % exc)
                    self.wait_slate('NO SIGNAL', fit(item.title, 36), time.time() + min(4 * failures, 60))
            self.mpv.send('quit')
        finally:
            self.quit = True
            self.ov.close()
            if self.studio:
                self.studio.terminate()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--socket', required=True)
    ap.add_argument('--data', required=True)
    ap.add_argument('--media', required=True)
    ap.add_argument('--mpv', default='mpv')
    ap.add_argument('--first-name', default='TV 1')
    a = ap.parse_args(argv)
    os.makedirs(a.data, mode=0o700, exist_ok=True)
    log = make_logger(os.path.join(a.data, 'log.txt'))
    guide.HINTS.update(guide.VCR_HINTS)
    guide.CLOCK_24H = True
    try:
        MpvApp(a.data, log, Mpv(a.socket), os.path.abspath(a.media), a.mpv, a.first_name).run()
    except MpvGone:
        log('mpv has ended')
    except KeyboardInterrupt:
        pass
    except Exception as exc:
        import traceback
        log('FATAL: %s\n%s' % (exc, traceback.format_exc()))
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
