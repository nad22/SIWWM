"""Spools a generated clip in a real mpv. Needs mpv and ffmpeg: python3 tests/mpv-shuttle.py [WxH]"""
import json, os, socket, subprocess, sys, tempfile, time

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
size = sys.argv[1] if len(sys.argv) > 1 else "720x576"
tmp = tempfile.mkdtemp()
clip, sock = tmp + "/clip.mkv", tmp + "/mpv.sock"
subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", f"testsrc2=s={size}:r=25", "-f", "lavfi", "-i", "sine",
                "-t", "240", "-c:v", "libx264", "-preset", "ultrafast", "-g", "125", "-c:a", "aac", clip], check=True)
player = subprocess.Popen(["mpv", "--no-config", "--vo=null", "--ao=null", "--hwdec=auto-safe", "--start=60", "--video-sync=audio",
                           "--script-opts=vcr-deinterlace=auto", "--script=" + root + "/scripts/mpv-media-keys.lua",
                           "--script=" + root + "/scripts/mpv-shuttle.lua", "--input-ipc-server=" + sock, *os.environ.get("MPV_ARGS", "").split(), clip],
                          stdout=open(tmp + "/log", "w"), stderr=subprocess.STDOUT)
for _ in range(100):
    try:
        s = socket.socket(socket.AF_UNIX); s.connect(sock); break
    except OSError: time.sleep(0.1)
s.settimeout(0.01)
buf, positions, messages, replies, failed = b"", [], [], {}, 0

def send(*args, rid=0): s.sendall(json.dumps({"command": args, "request_id": rid}).encode() + b"\n")

def pump(seconds):
    global buf
    end = time.time() + seconds
    while time.time() < end:
        try: data = s.recv(65536)
        except socket.timeout: continue
        except OSError: return
        if not data: return
        buf += data
        *lines, buf = buf.split(b"\n")
        for line in lines:
            m = json.loads(line)
            if m.get("name") == "time-pos" and m.get("data") is not None:
                if not positions or positions[-1][1] != m["data"]: positions.append((time.time(), m["data"]))
            elif m.get("event") == "client-message": messages.append(m["args"][0])
            elif m.get("request_id"): replies[m["request_id"]] = m.get("data")

def get(name):
    replies.pop(7, None); send("get_property", name, rid=7)
    for _ in range(100):
        pump(0.02)
        if 7 in replies: return replies[7]

def check(ok, text):
    global failed
    failed += not ok; print("ok  " if ok else "FAIL", text, flush=True)

def spool(direction, speed, seconds, max_gap):
    pump(0.1); positions.clear(); start = time.time(); before = get("time-pos")
    send("script-message", "240mp-shuttle", str(direction), str(speed)); pump(seconds)
    seen = [p for t, p in positions if t > start]
    late = [(t, p) for t, p in positions if t > start + 1.5]
    gap = max(b[0] - a[0] for a, b in zip(late, late[1:])) if len(late) > 1 else 99
    rate = (seen[-1] - before) / (time.time() - start)
    order = all((b - a) * direction > -0.05 for a, b in zip(seen, seen[1:]))
    check(gap <= max_gap and order and 0.6 * speed < rate * direction < 1.4 * speed,
          f"{'FF' if direction > 0 else 'REW'} {speed}x: {len(seen) / seconds:.0f} pictures/s, longest gap {gap:.2f} s, "
          f"real speed {rate:.1f}x, in order: {order}")

pump(1); send("observe_property", 1, "time-pos"); pump(0.5)
normal = {n: get(n) for n in ("speed", "mute", "hwdec", "pause", "deinterlace")}
check(normal["deinterlace"] == "auto", "de-interlacing is set")
slow = float(os.environ.get("MAX_GAP", "0.6"))
spool(1, 2, 3, slow); spool(1, 7, 3, slow); spool(1, 30, 3, slow)
send("script-message", "240mp-shuttle", "0", "0"); at = get("time-pos"); pump(1)
check({n: get(n) for n in normal} == normal, "Play restores every setting")
moved = get("time-pos") - at
check(0.2 < moved < 7.5, f"and continues at the picture shown, or one keyframe on ({moved:.2f} s later)")
spool(-1, 2, 3, slow); spool(-1, 7, 3, slow); spool(-1, 30, 3, slow)
before = get("time-pos"); send("script-message", "240mp-shuttle", "1", "2"); send("script-message", "240mp-shuttle-jump", "30"); pump(1)
moved = get("time-pos") - before
# A rewind seek still under way may land one keyframe (5 s) earlier first.
check(23 < moved < 36, f"skipping while spooling ({moved:.2f} s)")
send("script-message", "240mp-shuttle", "-1", "60"); pump(3.5)
check("shuttle-ended" in messages and get("pause") is False and get("time-pos") < 4, "REW stops at the start and plays")
messages.clear(); send("seek", 215, "absolute+exact"); pump(0.5); send("script-message", "240mp-shuttle", "1", "30"); pump(3)
try: player.wait(1)
except subprocess.TimeoutExpired: pass
check("shuttle-ended" in messages and player.poll() is not None, "FF to the end finishes the video")
if player.poll() is None: player.kill()
player.wait()
output = open(tmp + "/log").read()
check("lua error" not in output.lower() and "stack traceback" not in output, "no script errors")
sys.exit(bool(failed))
