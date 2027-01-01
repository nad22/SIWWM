import os
import sys
import tempfile
import unittest
from types import SimpleNamespace

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from tvsim.model import Channel, Item, Pool
from tvsim.player import app
from tvsim.player.overlay import Canvas
from tvsim.schedule import Airing, FILLER


def make():
    items = {'a:%d' % n: Item('a:%d' % n, 'Ep %d' % n, 1320) for n in range(5)}
    items['ad'] = Item('ad', 'Ad', 30, kind='commercial')
    items['short'] = Item('short', 'Short', 200)
    ch = Channel(2, 'ABC', [Pool('shows', list(items)), Pool('ads', ['ad'])], [], commercial_pool='ads')
    return SimpleNamespace(items=items), ch


class GapTests(unittest.TestCase):
    def test_clip_fits_the_gap_and_is_the_same_each_time(self):
        me, ch = make()
        gap = Airing(10000, 10600, FILLER, 3)
        first = app.App.gap_clip(me, ch, gap, 120)
        self.assertEqual(first, app.App.gap_clip(me, ch, gap, 120))
        item, start = first
        self.assertNotIn(item.id, ('ad', 'short'))
        self.assertLessEqual(start + (gap.end - gap.start - 120), item.duration)

    def test_no_clip_when_nothing_is_long_enough(self):
        me, ch = make()
        self.assertIsNone(app.App.gap_clip(me, ch, Airing(0, 3600, FILLER, 0), 0))

    def test_mode_file(self):
        with tempfile.TemporaryDirectory() as d:
            me = SimpleNamespace(folder=d)
            self.assertEqual(app.App.read_gap_mode(me), 'slate')
            for m in ('clip', 'pattern', 'junk'):
                with open(os.path.join(d, 'gap_fill.txt'), 'w') as f:
                    f.write(m)
                self.assertEqual(app.App.read_gap_mode(me), m if m != 'junk' else 'slate')

    def test_bars_cover_the_screen(self):
        c = Canvas()
        app.draw_bars(c)
        px = lambda x, y: bytes(c.buf[(y * 640 + x) * 4:(y * 640 + x) * 4 + 4])
        self.assertEqual(px(10, 10), app.rgb(192, 192, 192))
        self.assertEqual(px(630, 10), app.rgb(0, 0, 192))
        self.assertEqual(px(639, 479), app.rgb(19, 19, 19))
        self.assertTrue(all(c.buf[i + 3] == 255 for i in range(0, len(c.buf), 4)))


if __name__ == '__main__':
    unittest.main()
