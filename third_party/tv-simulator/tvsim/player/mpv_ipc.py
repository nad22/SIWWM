"""A small client for mpv's JSON IPC socket (added for the SIWWM port, 2027-01-01)."""
import json
import queue
import socket
import threading
import time


class MpvGone(RuntimeError):
    """mpv closed the connection: playback is over."""


class Mpv:
    def __init__(self, path, wait=15.0):
        end = time.monotonic() + wait
        while True:
            self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            try:
                self.sock.connect(path)
                break
            except OSError:
                self.sock.close()
                if time.monotonic() > end:
                    raise MpvGone('mpv did not open %s' % path)
                time.sleep(0.05)
        self.gone = False
        self.events = queue.Queue()
        self._lock = threading.Lock()
        self._next = 0
        self._waiting = {}                                 # request id -> [Event, reply]
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        buf = b''
        try:
            while True:
                data = self.sock.recv(65536)
                if not data:
                    break
                buf += data
                *lines, buf = buf.split(b'\n')
                for line in lines:
                    try:
                        msg = json.loads(line.decode('utf-8', 'replace'))
                    except ValueError:
                        continue
                    if 'event' in msg:
                        self.events.put(msg)
                    else:
                        slot = self._waiting.pop(msg.get('request_id'), None)
                        if slot:
                            slot[1] = msg
                            slot[0].set()
        except OSError:
            pass
        self.gone = True
        for slot in list(self._waiting.values()):
            slot[0].set()

    def _send(self, args, slot=None):
        with self._lock:
            self._next += 1
            if slot:
                self._waiting[self._next] = slot
            try:
                self.sock.sendall(json.dumps({'command': args, 'request_id': self._next}).encode() + b'\n')
            except OSError:
                self.gone = True
        if self.gone:
            raise MpvGone('mpv has ended')

    def send(self, *args):
        """A command whose answer does not matter."""
        self._send(list(args))

    def call(self, *args, timeout=5.0):
        """-> the command's data. Raises RuntimeError when mpv refuses it."""
        slot = [threading.Event(), None]
        self._send(list(args), slot)
        slot[0].wait(timeout)
        if self.gone:
            raise MpvGone('mpv has ended')
        if slot[1] is None:
            raise RuntimeError('mpv did not answer %s' % args[0])
        if slot[1].get('error') != 'success':
            raise RuntimeError('mpv: %s: %s' % (args[0], slot[1].get('error')))
        return slot[1].get('data')

    def get(self, name, default=None):
        try:
            return self.call('get_property', name)
        except MpvGone:
            raise
        except RuntimeError:
            return default

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass
