"""Tests for the SIWWM port: channels from a folder, picture shapes, the remote, and the local source."""
import datetime as dt
import os
import tempfile
import unittest

from tvsim import localindex, streams
from tvsim.model import Item
from tvsim.player import mpv_tv
from tvsim.schedule import Scheduler
from tvsim.store import items_from_catalog


def catalog(files):
    recs = [localindex.item_record(rel, sec, 'TV 1') for rel, sec in files.items()]
    return {'items': {r['id']: r for r in recs}, 'groups': []}


class Folders(unittest.TestCase):
    def test_names(self):
        self.assertEqual(localindex.title_of('Alf.S01E02.Der_Wolf.mkv'), ('Der Wolf', 1, 2))
        self.assertEqual(localindex.title_of('Alf 3x07.avi'), ('Alf 3x07', 3, 7))
        self.assertEqual(localindex.title_of('Dune (1984).mp4'), ('Dune (1984)', 0, 0))

    def test_lineup(self):
        chans = localindex.auto_channels(catalog({
            'clip.mp4': 200, 'Cartoons/Duck/a.mp4': 1300, 'Cartoons/Duck/b.mp4': 1300, '07 Movies/Film.mkv': 6000,
            'Werbung/ad.mp4': 30, 'Cartoons/Ads/own.mp4': 20, '12/x.mp4': 1300}), 'ORF 1')
        self.assertEqual([(c.number, c.name) for c in chans], [(1, 'ORF 1'), (2, 'Cartoons'), (7, 'Movies'), (12, 'Channel 12')])
        self.assertEqual([len(p.item_ids) for p in chans[1].pools], [2, 1])
        self.assertEqual(chans[1].slot_minutes, 30)
        self.assertEqual(chans[0].slot_minutes, 5)

    def test_without_ads_there_are_no_gaps(self):
        cat = catalog({'a.mp4': 200, 'b.mp4': 333, 'c.mp4': 77})
        ch = localindex.auto_channels(cat)[0]
        day = Scheduler(items_from_catalog(cat)).day(ch, dt.date(2027, 1, 1))
        self.assertFalse([a for a in day if a.item.kind == 'filler'])
        self.assertEqual((day[0].start, day[-1].end), (0, 86400))
        self.assertTrue(all(a.end == b.start for a, b in zip(day, day[1:])))

    def test_short_clips_share_a_guide_cell(self):
        cat = catalog({'a.mp4': 200, 'b.mp4': 333})
        ch = localindex.auto_channels(cat, 'ORF 1')[0]
        app = type('A', (), {'guide_cache': {}, 'sched': Scheduler(items_from_catalog(cat)), 'nice_title': lambda self, i: i.title})()
        cells = mpv_tv.guide.day_cells(app, ch, dt.date(2027, 1, 1))
        self.assertEqual(len(cells), 48)
        self.assertEqual({c.title for c in cells}, {'ORF 1'})
        self.assertTrue(all(a.end == b.start for a, b in zip(cells, cells[1:])))

    def test_finds_files_in_subfolders(self):
        with tempfile.TemporaryDirectory() as d:
            for rel in ('b10.mp4', 'b2.mp4', 'x/y/z.MKV', '.hidden/a.mp4', 'note.txt'):
                os.makedirs(os.path.dirname(os.path.join(d, rel)) or d, exist_ok=True)
                open(os.path.join(d, rel), 'w').close()
            self.assertEqual(localindex.find_files(d), ['b2.mp4', 'b10.mp4', 'x/y/z.MKV'])

    def test_stream_is_the_file(self):
        st = streams.stream({'sources': {'local': {'type': 'local', 'server': '/tv'}}}, Item('local:1', 't', 60, media='a/b.mp4'), 12, 's')
        self.assertEqual((st.video_url.replace('\\', '/'), st.seek_s, st.prepare), ('/tv/a/b.mp4', 12.0, None))


class Shapes(unittest.TestCase):
    def test_crop(self):
        self.assertIsNone(mpv_tv.crop_rect(1920, 1080, 16 / 9, []))
        self.assertIsNone(mpv_tv.crop_rect(720, 576, 4 / 3, [(4, 3)]))
        self.assertEqual(mpv_tv.crop_rect(1920, 1080, 16 / 9, [(4, 3)]), (1440, 1080, 240, 0))
        w, h, x, y = mpv_tv.crop_rect(720, 576, 4 / 3, [(16, 9), (4, 3)])        # letterboxed in a 4:3 picture
        self.assertEqual((w, h, x, y), (540, 432, 90, 72))


class FakeMpv:
    gone = False

    def __init__(self):
        self.sent = []

    def send(self, *a):
        self.sent.append(a)

    def get(self, name, default=None):
        return default


class Remote(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.app = mpv_tv.MpvApp(self.dir.name, lambda m: None, FakeMpv(), '/tv')
        cat = catalog({'a.mp4': 200, 'Two/b.mp4': 1400, 'Three/c.mp4': 1400})
        self.app.items = items_from_catalog(cat)
        self.app.channels = localindex.auto_channels(cat)
        self.app.sched = Scheduler(self.app.items)

    def test_channel_keys(self):
        for key, number in (('next', 2), ('wheel+', 3), ('up', 1), ('prev', 3)):
            self.app.handle(key)
            self.assertEqual(self.app.channels[self.app.idx].number, number, key)
        self.assertIn(('stop',), self.app.mpv.sent)
        self.assertEqual(self.app.last_channel(), 3)

    def test_guide_keys(self):
        self.app.handle('guide')
        self.assertTrue(self.app.guide_open)
        before, look = self.app.idx, self.app.theme
        self.app.handle('wheel+')
        self.assertEqual((self.app.guide_sel, self.app.idx), (1, before))
        self.app.handle('rw')
        self.assertTrue(self.app.guide_info)
        self.app.handle('ff')
        self.assertNotEqual(self.app.theme, look)
        self.app.handle('back')
        self.app.handle('ok')
        self.assertFalse(self.app.guide_open)
        self.assertEqual(self.app.idx, 1)

    def test_back_asks_and_stop_does_not(self):
        self.app.handle('back')
        self.assertFalse(self.app.quit)
        self.app.handle('back')
        self.assertTrue(self.app.quit)
        self.app.quit = False
        self.app.handle('quit')
        self.assertTrue(self.app.quit)

    def test_follow_up_stops_at_a_gap(self):
        self.app.cfg = {'sources': {'local': {'type': 'local', 'server': '/tv'}}}
        ch = self.app.channels[0]
        day = self.app.sched.day(ch, dt.date.today())
        more, end = self.app.follow_up(ch, day[0])
        self.assertEqual(len(more), 40)
        self.assertEqual(end, day[40].end)


if __name__ == '__main__':
    unittest.main()
