import struct
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, patch

from tvsim.player import app as appmod, overlay


class FakeRing:
    def __init__(self):
        self.gen = 0
        self.seen = 0
        self.calls = []

    def overlay_show(self, *args):
        self.gen += 1
        self.calls.append(('show', args))
        return self.gen

    def overlay_hide(self):
        self.gen += 1
        self.calls.append(('hide',))
        return self.gen

    def overlay_seen(self):
        return self.seen, 0, 0


class OverlayTests(unittest.TestCase):
    def make_overlay(self, length, start=0x22001000):
        import fcntl
        import mmap

        def ioctl(fd, request, info):
            struct.pack_into('<II', info, 16, start, length)

        class FakeMap(bytearray):
            def close(self):
                pass

        ring = FakeRing()
        with patch.object(overlay.os, 'open', return_value=123), \
             patch.object(overlay.os, 'close'), \
             patch.object(fcntl, 'ioctl', side_effect=ioctl), \
             patch.object(mmap, 'mmap', return_value=FakeMap(length)), \
             patch.object(overlay, 'console_bind', return_value=[]), \
             patch.object(overlay, 'console_graphics'):
            ov = overlay.Overlay(ring, lambda msg: None)
        return ov, ring

    def test_conversion_preserves_color_and_alpha(self):
        self.assertEqual(overlay.argb4444(bytes.fromhex('665544ff 00000000 ffffff80')),
                         bytes.fromhex('56f4 0000 ff8f'))
        pixels = bytes(v for i in range(256) for v in (i, 255 - i, i ^ 0x55, i ^ 0xaa))
        expected = bytearray()
        for b, g, r, a in zip(pixels[0::4], pixels[1::4], pixels[2::4], pixels[3::4]):
            expected.extend(((g & 0xf0) | (b >> 4), (a & 0xf0) | (r >> 4)))
        self.assertEqual(overlay.argb4444(pixels), expected)

    def test_page_selection_and_bounds(self):
        for length, fmt, pages in ((614400, '4444', 1), (1228800, '4444', 2),
                                   (2457600, '8888', 2), (3686400, '8888', 3)):
            with self.subTest(length=length):
                ov, _ = self.make_overlay(length)
                self.assertEqual((ov.fmt, ov.pages), (fmt, pages))
                for i in range(pages):
                    off = ov._page(i)
                    self.assertGreaterEqual(off, 0)
                    self.assertLessEqual(off + ov.page_bytes, length)
                    self.assertEqual((ov.start + off) % 8, 0)

    def test_small_and_out_of_range_framebuffers_rejected(self):
        with self.assertRaisesRegex(RuntimeError, 'too small'):
            self.make_overlay(614399)
        with self.assertRaisesRegex(RuntimeError, 'outside'):
            self.make_overlay(614400, 0x10000000)

    def test_single_page_waits_for_hide_before_rewriting(self):
        ov, ring = self.make_overlay(614400)
        ov.canvas.rect(0, 0, 1, 1, overlay.rgb(255, 0, 0))
        self.assertTrue(ov.show())
        self.assertEqual(ov.map[:2], bytes.fromhex('00ff'))
        self.assertEqual(ring.calls[-1][1][-2:], (1280, '4444'))
        ov.canvas.rect(0, 0, 1, 1, overlay.rgb(0, 255, 0))
        self.assertFalse(ov.show())  # the first show has not been acknowledged
        ring.seen = ring.gen
        self.assertFalse(ov.show())  # request hide, but leave the page untouched
        self.assertEqual(ring.calls[-1], ('hide',))
        self.assertEqual(ov.map[:2], bytes.fromhex('00ff'))
        self.assertFalse(ov.show())  # hide not acknowledged yet
        self.assertEqual(ov.map[:2], bytes.fromhex('00ff'))
        ring.seen = ring.gen
        self.assertTrue(ov.show())
        self.assertEqual(ov.map[:2], bytes.fromhex('f0f0'))

    def test_single_page_uses_new_canvas_if_it_changed_during_hide(self):
        ov, ring = self.make_overlay(614400)
        ov.show()
        ring.seen = ring.gen
        self.assertFalse(ov.show())
        ov.canvas.rect(0, 0, 1, 1, overlay.rgb(0, 0, 255))
        ring.seen = ring.gen
        self.assertTrue(ov.show())
        self.assertEqual(ov.map[:2], bytes.fromhex('0ff0'))

    def test_double_buffer_never_rewrites_shown_page(self):
        ov, ring = self.make_overlay(1228800)
        ov.show()
        first = ring.calls[-1][1][0]
        self.assertFalse(ov.show())
        ring.seen = ring.gen
        self.assertTrue(ov.show())
        self.assertNotEqual(first, ring.calls[-1][1][0])

    def test_service_retries_staged_page_without_normal_redraw_delay(self):
        for tuning in ('', 'static'):
            for staged in (None, (b'canvas', b'page')):
                with self.subTest(tuning=tuning, staged=bool(staged)):
                    app = appmod.App('/unused', lambda msg: None)
                    app.ov = SimpleNamespace(staged=staged)
                    app.render = Mock(return_value=True)
                    app.pad = Mock(poll=lambda: [])
                    app.ring = Mock(status=lambda: {'pictures_seen': 0})
                    app.setup = True
                    app.tuning, app.tuning_until = tuning, 200
                    app.last_draw = app.last_poll = app.last_core_check = 100
                    app.end_ts = float('inf')
                    with patch.object(appmod.time, 'monotonic', return_value=100.03):
                        app.service()
                    self.assertEqual(app.render.call_count, int(staged is not None))


if __name__ == '__main__':
    unittest.main()
