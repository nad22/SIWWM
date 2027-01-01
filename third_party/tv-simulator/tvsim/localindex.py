"""Channels from a folder of video files, without any server (added for the SIWWM port, 2027-01-01).

    TV/                     clips that lie here directly make channel 1
    TV/Cartoons/            every subfolder is a channel of its own, named after the folder (its subfolders are its shows)
    TV/07 Movies/           a leading number is the channel number
    TV/Werbung/             ads for every channel (also: Ads, Commercials, Werbespots, Spots)
    TV/Cartoons/Werbung/    ads for this channel only

With ads a channel keeps the half hour grid and fills the gaps with them; without ads programmes follow each other directly.
"""
import datetime as dt
import hashlib
import json
import os
import re
import subprocess
import tempfile
import time

from .model import Channel, Daypart, Pool
from .store import channels_to_json

SLUG = 'local'
VIDEO = ('.mp4', '.mkv', '.avi', '.mov', '.m4v', '.webm', '.wmv', '.flv', '.f4v', '.mpg', '.mpeg', '.vob', '.iso', '.ts')
AD_FOLDERS = ('werbung', 'werbespots', 'werbeclips', 'spots', 'ads', 'adverts', 'commercials')
SCAN_LIMIT = 20000
FAILED = -1                                                # the cached length of a file mpv could not read


def is_ads(name):
    return name.strip().lower() in AD_FOLDERS


def natural(text):
    return [int(p) if p.isdigit() else p.lower() for p in re.split(r'(\d+)', text)]


def find_files(root):
    """-> the relative paths (with /) of all videos below `root`, in natural order."""
    out = []
    for folder, dirs, files in os.walk(root, followlinks=True):
        dirs[:] = sorted((d for d in dirs if not d.startswith('.')), key=natural)
        if folder[len(root):].count(os.sep) > 8:           # (a link that leads back into its own folder would never end)
            dirs[:] = []
        for name in files:
            if not name.startswith('.') and name.lower().endswith(VIDEO):
                out.append(os.path.relpath(os.path.join(folder, name), root).replace(os.sep, '/'))
        if len(out) >= SCAN_LIMIT:
            break
    return sorted(out, key=natural)


class Prober:
    """Asks one mpv without picture and sound for the length of each file (mpv is there anyway; ffprobe may not be)."""

    def __init__(self, mpv='mpv'):
        from .player.mpv_ipc import Mpv
        self.dir = tempfile.mkdtemp(prefix='tvsim-')
        path = os.path.join(self.dir, 's')
        cmd = [mpv, '--no-config', '--idle=yes', '--vo=null', '--ao=null', '--pause', '--ytdl=no', '--load-scripts=no',
               '--osc=no', '--really-quiet', '--hwdec=no', '--input-ipc-server=' + path]
        self.proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                     preexec_fn=lambda: os.nice(15))
        self.ipc = Mpv(path)

    def duration(self, path, wait=20.0):
        """-> seconds, or FAILED."""
        iso = path.lower().endswith('.iso')
        while not self.ipc.events.empty():
            self.ipc.events.get_nowait()
        if iso:
            self.ipc.call('set_property', 'dvd-device', path)
        self.ipc.call('loadfile', 'dvd://1' if iso else path, 'replace')
        end, started = time.monotonic() + wait, False
        while time.monotonic() < end and not self.ipc.gone:
            try:
                ev = self.ipc.events.get(timeout=0.2)
            except Exception:
                continue
            if ev['event'] == 'start-file':
                started = True
            elif ev['event'] == 'file-loaded':
                return int(self.ipc.get('duration') or 0) or FAILED
            elif ev['event'] == 'end-file' and started:
                return FAILED
        return FAILED

    def close(self):
        self.ipc.close()
        self.proc.kill()
        self.proc.wait()
        try:
            os.remove(os.path.join(self.dir, 's'))
        except OSError:
            pass
        try:
            os.rmdir(self.dir)
        except OSError:
            pass


def read_json(path, default):
    try:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


def write_json(path, obj):
    tmp = '%s.%d.tmp' % (path, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(obj, f, ensure_ascii=False)
    os.replace(tmp, path)


def durations(root, files, cache_path, mpv='mpv', progress=None, stop=None):
    """-> {relative path: seconds}. Only new and changed files are opened; the rest comes from the cache."""
    cache = read_json(cache_path, {})
    known, todo = {}, []
    for rel in files:
        try:
            st = os.stat(os.path.join(root, rel))
        except OSError:
            continue
        key = os.path.join(root, rel)
        stamp = [st.st_size, int(st.st_mtime)]
        if cache.get(key, [None])[0] == stamp:
            known[key] = cache[key]
        else:
            todo.append((key, stamp))
    if todo:
        prober, saved = None, time.monotonic()
        try:
            for n, (key, stamp) in enumerate(todo):
                if stop and stop():
                    break
                if progress:
                    progress(n, len(todo))
                try:
                    if prober is None:
                        prober = Prober(mpv)
                    known[key] = [stamp, prober.duration(key)]
                except (RuntimeError, OSError):            # this file took mpv down: go on with a new one
                    known[key] = [stamp, FAILED]
                    if prober:
                        prober.close()
                        prober = None
                if time.monotonic() - saved > 5:           # (a scan that is interrupted does not start from the beginning)
                    saved = time.monotonic()
                    write_json(cache_path, dict(cache, **known))
        finally:
            if prober:
                prober.close()
        write_json(cache_path, known)
    elif len(known) != len(cache):
        write_json(cache_path, known)
    return {rel: known[os.path.join(root, rel)][1] for rel in files if known.get(os.path.join(root, rel), [0, FAILED])[1] > 0}


def title_of(name):
    """-> (title, season, episode) from a file name."""
    stem = re.sub(r'[._]+', ' ', os.path.splitext(name)[0]).strip()
    m = re.search(r'\bs(\d{1,2})\s*e(\d{1,3})\b', stem, re.I) or re.search(r'\b(\d{1,2})x(\d{2,3})\b', stem)
    if not m:
        return stem, 0, 0
    rest = stem[m.end():].strip(' -')
    return rest or stem, int(m.group(1)), int(m.group(2))


def item_record(rel, seconds, first_name):
    parts = rel.split('/')
    title, season, episode = title_of(parts[-1])
    folders = [p for p in parts[:-1] if not is_ads(p)]
    ad = any(is_ads(p) for p in parts[:-1])
    show = re.sub(r'^\d{1,2}[ ._-]+', '', folders[1] if len(folders) > 1 else folders[0]) if folders else ''
    film = not episode and (seconds >= 70 * 60 or not show)
    return {'id': '%s:%s' % (SLUG, hashlib.sha1(rel.encode('utf-8', 'surrogateescape')).hexdigest()[:16]), 'title': title,
            'duration': seconds, 'kind': 'commercial' if ad else 'movie' if film else 'episode', 'show': '' if film or ad else show,
            'season': season, 'episode': episode, 'direct_ok': True, 'why': 'ok', 'media': rel, 'year': 0, 'rating': '',
            'overview': ''}


def build(root, cache_path, mpv='mpv', progress=None, stop=None, first_name='TV 1'):
    """-> a catalog like those of the Jellyfin and Plex indexers: items plus one group per folder."""
    files = find_files(root)
    known = durations(root, files, cache_path, mpv, progress, stop)
    items, groups = {}, {}
    for rel in files:
        if rel not in known:
            continue
        rec = item_record(rel, known[rel], first_name)
        items[rec['id']] = rec
        folders = rel.split('/')[:-1]
        for depth in range(len(folders) + 1):              # a folder's group also holds what lies in its subfolders
            groups.setdefault('/'.join(folders[:depth]), []).append(rec['id'])
    out = []
    for path, ids in groups.items():
        gid = '%s:dir:%s' % (SLUG, hashlib.sha1(path.encode('utf-8', 'surrogateescape')).hexdigest()[:12])
        out.append({'id': gid, 'type': 'series' if path else 'library', 'name': path.replace('/', ' / ') or 'TV folder',
                    'item_ids': ids, 'source': SLUG})
    return {'source': {'type': 'local', 'base': root, 'id': SLUG}, 'generated': dt.datetime.now().isoformat(timespec='seconds'),
            'items': items, 'groups': out}


def auto_channels(catalog, first_name='TV 1'):
    """-> [Channel]: one for the files in the folder itself and one for every subfolder."""
    shared, lineup = [], {}
    for rec in catalog['items'].values():
        folders = rec['media'].split('/')[:-1]
        if folders and is_ads(folders[0]):
            shared.append(rec)
            continue
        entry = lineup.setdefault(folders[0] if folders else '', {'shows': [], 'ads': []})
        entry['ads' if any(is_ads(p) for p in folders[1:]) else 'shows'].append(rec)
    used, channels, later = set(), [], []
    for folder in sorted(lineup, key=natural):
        if not lineup[folder]['shows']:
            continue
        m = re.match(r'^(\d{1,2})(?:[ ._-]+(.*))?$', folder)
        number = 1 if not folder else int(m.group(1)) if m else 0
        name = first_name if not folder else ((m.group(2) or '').strip() or 'Channel %d' % number) if m else folder
        if number and number not in used:
            used.add(number)
            channels.append((number, name, folder))
        else:
            later.append((name, folder))
    for name, folder in later:
        number = 1
        while number in used:
            number += 1
        if number > 99:                                    # (the remote types two digits)
            break
        used.add(number)
        channels.append((number, name, folder))
    out = []
    for number, name, folder in sorted(channels):
        shows, ads = lineup[folder]['shows'], lineup[folder]['ads'] or shared
        typical = sorted(r['duration'] for r in shows)[len(shows) // 2]
        slot, longest = (30, 15) if typical >= 15 * 60 else (10, 5) if typical >= 5 * 60 else (5, 3)
        if not ads:
            slot, longest = 1, 0                           # nothing to fill a gap with: no gaps
        pools = [Pool('shows', [r['id'] for r in shows], 'shuffle')]
        if ads:
            pools.append(Pool('_ads', [r['id'] for r in ads], 'shuffle'))
        meta = {'blocks': 30} if typical < 10 * 60 else {}
        out.append(Channel(number, name, pools, [Daypart(0, 1440, ['shows'])], commercial_pool='_ads' if ads else None,
                           slot_minutes=slot, no_repeat_hours=12, max_break_minutes=longest, meta=meta))
    return out


def refresh(root, data, mpv='mpv', progress=None, stop=None, first_name='TV 1'):
    """Read the folder and write local_catalog.json and local_channels.json into `data` when something changed. -> channels"""
    os.makedirs(os.path.join(data, 'studio', 'catalogs'), exist_ok=True)
    cat = build(root, os.path.join(data, 'local_cache.json'), mpv, progress, stop, first_name)
    if stop and stop():
        return 0
    channels = channels_to_json(auto_channels(cat, first_name))
    for name, obj in (('local_catalog.json', {'items': list(cat['items'].values())}), ('local_channels.json', channels)):
        if read_json(os.path.join(data, name), None) != obj:
            write_json(os.path.join(data, name), obj)
    write_json(os.path.join(data, 'studio', 'catalogs', SLUG + '.json'), cat)
    return len(channels['channels'])
