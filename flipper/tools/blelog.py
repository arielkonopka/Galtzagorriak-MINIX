#!/usr/bin/env python3
"""Read a BLE survey log (BLS1, src/lib/blelog/blelog.h): `blelog` on the Flipper writes it.

    blelog.py FILE.bls            one line per device: reports, first/last seen, RSSI, name
    blelog.py --csv FILE.bls      every report as CSV (time, address, rssi, ...)
    blelog.py --notes FILE.bls    the start/stop notes

Stdlib only.  A file cut off in the middle of a record (the card was pulled) is read up
to the last whole record.
"""
import struct
import sys
import time

EVT = {0: "ADV_IND", 1: "ADV_DIRECT", 2: "ADV_SCAN", 3: "ADV_NONCONN", 4: "SCAN_RSP"}


def records(b):
    if b[:4] != b"BLS1" or len(b) < 16:
        raise ValueError("not a BLS1 file")
    level, start = b[5], struct.unpack_from("<I", b, 8)[0]
    o = 16
    out = []
    while o + 2 <= len(b) and o + 2 + b[o + 1] <= len(b):
        tag, n = b[o], b[o + 1]
        out.append((tag, b[o + 2:o + 2 + n]))
        o += 2 + n
    return level, start, out


def ad_name(d):
    i, nm = 0, ""
    while i + 1 < len(d) and d[i]:
        if d[i + 1] in (8, 9) and d[i] > 1:
            nm = d[i + 2:i + 1 + d[i]].decode("latin-1")
            if d[i + 1] == 9:
                break
        i += d[i] + 1
    return nm


def adv(p):
    ms, ev, at = struct.unpack_from("<IBB", p, 0)
    addr = ":".join("%02X" % x for x in reversed(p[6:12]))
    rssi = struct.unpack_from("<b", p, 12)[0]
    return ms, ev, at, addr, rssi, p[13:]


def main(argv):
    csv = "--csv" in argv
    notes = "--notes" in argv
    files = [a for a in argv if not a.startswith("--")]
    if len(files) != 1:
        print(__doc__)
        return 2
    level, start, recs = records(open(files[0], "rb").read())
    if csv:
        print("ms,address,addr_type,event,rssi,data_hex")
        for tag, p in recs:
            if tag == 1:
                ms, ev, at, addr, rssi, d = adv(p)
                print("%d,%s,%d,%s,%d,%s" % (ms, addr, at, EVT.get(ev, ev), rssi, d.hex()))
        return 0
    if notes:
        for tag, p in recs:
            if tag == 3:
                print("%8.1f s  %s" % (struct.unpack_from("<I", p, 0)[0] / 1000, p[4:].decode("latin-1")))
        return 0
    devs = {}
    for tag, p in recs:
        if tag != 1:
            continue
        ms, ev, at, addr, rssi, d = adv(p)
        e = devs.setdefault((addr, at), {"n": 0, "first": ms, "last": ms, "min": 0, "max": -128, "sum": 0, "name": ""})
        e["n"] += 1
        e["last"] = ms
        e["min"] = min(e["min"], rssi)
        e["max"] = max(e["max"], rssi)
        e["sum"] += rssi
        e["name"] = e["name"] or ad_name(d)
    print("# level %d, started %s, %d devices, %d records" % (
        level, time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(start)), len(devs), len(recs)))
    print("%-17s %s %6s %8s %8s %4s %4s %4s  %s" % ("address", "T", "n", "first s", "last s", "min", "avg", "max", "name"))
    for (addr, at), e in sorted(devs.items(), key=lambda kv: -kv[1]["max"]):
        print("%-17s %s %6d %8.1f %8.1f %4d %4d %4d  %s" % (
            addr, "r" if at else "p", e["n"], e["first"] / 1000, e["last"] / 1000,
            e["min"], e["sum"] // e["n"], e["max"], e["name"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
