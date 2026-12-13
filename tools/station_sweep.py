#!/usr/bin/env python3
"""Station sweep: play every station on a radio for a fixed time and record how it went.

  python tools/station_sweep.py http://radio.local --seconds 45 --out sweep.json
  python tools/station_sweep.py http://radio --extra "Vinyl 320=https://host/stream" --long 36=300

Extra stations are added to the end of the list for the sweep and removed afterwards.
The volume is lowered for the sweep and restored at the end, as is the station that was playing.
"""
import argparse
import json
import sys
import time
import urllib.parse
import urllib.request


def call(base, path, data=None, timeout=8):
    body = urllib.parse.urlencode(data).encode() if data is not None else None
    with urllib.request.urlopen(urllib.request.Request(base + path, data=body), timeout=timeout) as r:
        return json.loads(r.read().decode("utf-8", "replace") or "null")


def get(base, path):
    for attempt in range(4):
        try:
            return call(base, path)
        except Exception as e:  # the radio answers slowly while it connects to a station
            err = e
            time.sleep(1)
    raise err


def sweep_one(base, i, name, url, seconds):
    d0 = get(base, "/api/diag")
    t0 = time.time()
    call(base, "/api/play", {"i": i})
    first = None
    bufs, gaps, heaps, misses = [], [], [], 0
    codec = bitrate = ""
    while time.time() - t0 < seconds:
        time.sleep(1)
        try:
            d = call(base, "/api/diag")
        except Exception:
            misses += 1
            continue
        s, sy = d["stream"], d["sys"]
        if first is None and s.get("playing") and s.get("codec") and s.get("rate"):
            first = round(time.time() - t0, 1)
        if first is not None:
            bufs.append(s.get("buf", 0))
            gaps.append(sy.get("audioGap", 0))
            codec, bitrate = s.get("codec", ""), s.get("bitrate", 0)
        heaps.append(sy.get("heap", 0))
    d1 = get(base, "/api/diag")
    st = get(base, "/api/status")
    rebooted = d1["sys"]["uptime"] < d0["sys"]["uptime"]
    return {
        "i": i, "name": name, "url": url, "seconds": seconds,
        "first_s": first, "codec": codec, "bitrate": bitrate,
        "buf_min": min(bufs) if bufs else None, "buf_end": bufs[-1] if bufs else None,
        "gap_max_ms": round(max(gaps) / 1000, 1) if gaps else None,
        "losses": d1["stream"].get("losses", 0),
        "stalls": d1["sys"].get("stalls", 0) - (0 if rebooted else d0["sys"].get("stalls", 0)),
        "slow": d1["sys"].get("slow", 0) - (0 if rebooted else d0["sys"].get("slow", 0)),
        "heap_min": min(heaps) if heaps else None,
        "trouble": bool(st.get("trouble")), "title": st.get("title", ""),
        "missed_polls": misses, "rebooted": rebooted,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("base")
    ap.add_argument("--seconds", type=int, default=45)
    ap.add_argument("--volume", type=int, default=2)
    ap.add_argument("--extra", action="append", default=[], metavar="NAME=URL")
    ap.add_argument("--long", action="append", default=[], metavar="INDEX_OR_NAME=SECONDS")
    ap.add_argument("--only", default="", help="comma separated station numbers or name fragments")
    ap.add_argument("--out", default="")
    a = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")  # station names on a Windows console (cp1252)
    base = a.base.rstrip("/")

    before = get(base, "/api/status")
    fw = get(base, "/api/diag")["sys"]
    n_orig = len(get(base, "/api/stations"))
    longs = dict(x.rsplit("=", 1) for x in a.long)
    only = [x.strip().lower() for x in a.only.split(",") if x.strip()]
    results = []
    stations = []
    try:
        # Inside the try: if an add fails (a full list, say), the ones added before it are removed.
        for e in a.extra:
            name, url = e.split("=", 1)
            call(base, "/api/stations/add", {"name": name, "url": url})
        stations = get(base, "/api/stations")
        call(base, "/api/volume", {"v": a.volume})
        for i, s in enumerate(stations):
            if only and not any(o == str(i) or (not o.isdigit() and o in s["name"].lower()) for o in only):
                continue
            secs = a.seconds
            for k, v in longs.items():
                if k == str(i) or (not k.isdigit() and k.lower() in s["name"].lower()):
                    secs = int(v)
            try:
                r = sweep_one(base, i, s["name"], s["url"], secs)
            except Exception as e:
                r = {"i": i, "name": s["name"], "url": s["url"], "error": str(e)}
            results.append(r)
            print(json.dumps(r, ensure_ascii=False), flush=True)
    finally:
        try:
            for i in range(len(get(base, "/api/stations")) - 1, n_orig - 1, -1):
                call(base, "/api/stations/delete", {"i": i})
            call(base, "/api/volume", {"v": before.get("volume", 10)})
            if before.get("playing"):
                call(base, "/api/play", {"i": before.get("station", 0)})
            else:
                call(base, "/api/stop", {})
        except Exception as e:
            print("restore failed:", e, file=sys.stderr)
    if a.out:
        with open(a.out, "w", encoding="utf-8") as f:
            json.dump({"fw": fw.get("fw"), "build": fw.get("build"), "core": fw.get("core"),
                       "results": results}, f, ensure_ascii=False, indent=1)


if __name__ == "__main__":
    main()
