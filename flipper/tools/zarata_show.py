#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""zarata_show - the PC / phone side of Zarata, as a test script.

  zarata_show.py LOG.zrs [--tau N] [--frames]    draw LOG as a delay portrait
                                                  (ASCII, to look at it)
  zarata_show.py LOG.zrs --tau N --address AA:BB:CC:DD:EE:FF
                                                  send the portrait to a Flipper
                                                  over BLE (needs `pip install bleak`)
  zarata_show.py --stream ADDRESS [--freq HZ] [--out FILE]
                                                  start the stream, write the log
  zarata_show.py --selftest                       check the encoders

The format is docs/manual/zarata.md.  The portrait here is only a picture
of x(t - tau) against x(t); any other image (a FNN curve, a recurrence plot)
goes the same way: make a 128 x 64 bitmap and send_bitmap() it.
"""
import struct
import sys

SVC = "ba01039a-98e4-40f2-af9f-2fe0b22d48fb"
STREAM = "6357f401-a949-4adb-88bc-0b2a5b2e75d6"
CONTROL = "2fbc51e5-85c6-46cf-969b-6206900a186d"
SHOW = "807794ba-86b8-4ee7-930f-b1358a1f5a81"
W, H = 128, 64


def read_log(path):
    b = open(path, "rb").read()
    if len(b) < 16 or b[:4] != b"ZRS1":
        raise SystemExit("not a ZRS1 log: " + path)
    freq, interval, flags, start = struct.unpack_from("<IHHI", b, 4)
    xs = [v - 256 if v > 127 else v for v in b[16:]]
    return dict(freq=freq, interval_ms=interval, flags=flags, start=start,
                x=[v for v in xs if v != -128])


def portrait(x, tau):
    """128 x 64 bitmap in the Flipper's page layout (1024 bytes)."""
    pts = [(x[i], x[i + tau]) for i in range(len(x) - tau)]
    img = bytearray(W * H // 8)
    if not pts:
        return bytes(img)
    lo = min(min(p) for p in pts)
    hi = max(max(p) for p in pts)
    span = max(hi - lo, 8)
    for a, b in pts:
        px = (a - lo) * (W - 1) // span
        py = (H - 1) - (b - lo) * (H - 1) // span
        img[py // 8 * W + px] |= 1 << (py % 8)
    return bytes(img)


def show_frames(bitmap, caption="", piece=200):
    """The SHOW writes that draw `bitmap` and a caption."""
    f = [b"\x00"]
    for off in range(0, len(bitmap), piece):
        f.append(b"\x02" + struct.pack("<H", off) + bitmap[off:off + piece])
    if caption:
        f.append(b"\x03" + caption.encode("ascii")[:20])
    f.append(b"\x04")
    return f


def decode_frames(frames):
    """What the Flipper would draw (the same rules as zaratagatt.c)."""
    screen = bytearray(W * H // 8)
    for v in frames:
        if v[0] == 0:
            screen = bytearray(len(screen))
        elif v[0] == 2 and len(v) >= 4:
            off = v[1] | v[2] << 8
            if off + len(v) - 3 <= len(screen):
                screen[off:off + len(v) - 3] = v[3:]
    return bytes(screen)


def ascii_art(bitmap):
    rows = []
    for y in range(0, H, 2):
        r = ""
        for x in range(W):
            t = bitmap[y // 8 * W + x] >> (y % 8) & 1
            u = bitmap[(y + 1) // 8 * W + x] >> ((y + 1) % 8) & 1
            r += " ▀▄█"[t | u << 1]
        rows.append(r)
    return "\n".join(rows)


def selftest():
    x = [-100 + (i * 7) % 23 for i in range(500)]
    bm = portrait(x, 5)
    assert len(bm) == 1024 and any(bm)
    fr = show_frames(bm, "tau 5")
    assert fr[0] == b"\x00" and fr[-1] == b"\x04"
    assert all(len(v) <= 3 + 200 for v in fr)
    assert decode_frames(fr) == bm
    hdr = struct.pack("<4sIHHI", b"ZRS1", 433920000, 33, 0, 0)
    assert len(hdr) == 16
    print("zarata_show selftest ok")


async def send(address, bitmap, caption):
    from bleak import BleakClient
    async with BleakClient(address) as c:
        for v in show_frames(bitmap, caption):
            await c.write_gatt_char(SHOW, v, response=False)


async def stream(address, freq, out):
    import asyncio
    from bleak import BleakClient
    buf = {}

    def on(_, data):
        off = struct.unpack_from("<I", data)[0]
        buf[off] = bytes(data[4:])

    async with BleakClient(address) as c:
        await c.start_notify(STREAM, on)
        await c.write_gatt_char(CONTROL, b"\x01" + struct.pack("<I", freq))
        try:
            await asyncio.sleep(3600)
        except asyncio.CancelledError:
            pass
        await c.write_gatt_char(CONTROL, b"\x02")
    with open(out, "wb") as f:
        for off in sorted(buf):
            f.seek(off)
            f.write(buf[off])


def main(a):
    if "--selftest" in a:
        return selftest()
    tau = int(a[a.index("--tau") + 1]) if "--tau" in a else 4
    addr = a[a.index("--address") + 1] if "--address" in a else None
    if "--stream" in a:
        import asyncio
        freq = int(a[a.index("--freq") + 1]) if "--freq" in a else 433920000
        out = a[a.index("--out") + 1] if "--out" in a else "stream.zrs"
        return asyncio.run(stream(a[a.index("--stream") + 1], freq, out))
    if not a or a[0].startswith("-"):
        raise SystemExit(__doc__)
    log = read_log(a[0])
    bm = portrait(log["x"], tau)
    if addr:
        import asyncio
        asyncio.run(send(addr, bm, "tau %d" % tau))
    else:
        print(ascii_art(bm))


if __name__ == "__main__":
    main(sys.argv[1:])
