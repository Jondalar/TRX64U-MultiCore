#!/usr/bin/env python3
"""Frame-by-frame line check of a standing C64 picture in a video capture (T309 S4, D2).

Reads the frames [start, start+dur) of a capture (one video frame per C64 frame, e.g. HDMI 1080p50), crops a window, takes the
per-pixel median over all frames as the reference picture and reports:
  - per frame, the bands of video rows whose pixels differ from the reference (with their x extent);
  - per row band, in how many frames it differs;
  - with --rows y1,y2,...: per row, the state in every frame as a letter (A, B, ... = distinct contents of the row's left part),
    100 frames per line, so a period in the flicker shows.

usage: tools/video_linediff.py VIDEO START DUR X0 Y0 W H [--thr 60] [--rows 188,348,504]
Needs ffmpeg and numpy.
"""
import argparse
import subprocess

import numpy as np


def frames(video, start, dur, x0, y0, w, h):
    cmd = ["ffmpeg", "-v", "error", "-ss", str(start), "-i", video, "-t", str(dur),
           "-vf", "crop=%d:%d:%d:%d" % (w, h, x0, y0), "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
    raw = subprocess.run(cmd, capture_output=True, check=True).stdout
    n = len(raw) // (w * h * 3)
    return np.frombuffer(raw[: n * w * h * 3], np.uint8).reshape(n, h, w, 3).astype(np.int16)


def bands_of(rows):
    out, cur = [], []
    for y in rows:
        if cur and y - cur[-1] > 2:
            out.append(cur)
            cur = []
        cur.append(y)
    if cur:
        out.append(cur)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("video")
    ap.add_argument("start", type=float)
    ap.add_argument("dur", type=float)
    ap.add_argument("x0", type=int)
    ap.add_argument("y0", type=int)
    ap.add_argument("w", type=int)
    ap.add_argument("h", type=int)
    ap.add_argument("--thr", type=float, default=60.0, help="colour distance (sum of |dR|+|dG|+|dB|) for a changed pixel")
    ap.add_argument("--rows", default="", help="video rows to print as a per-frame state line")
    ap.add_argument("--fps", type=float, default=50.0)
    a = ap.parse_args()

    fr = frames(a.video, a.start, a.dur, a.x0, a.y0, a.w, a.h)
    n = len(fr)
    ref = np.median(fr, axis=0)
    print("frames %d, crop %dx%d at %d,%d, thr %.0f" % (n, a.w, a.h, a.x0, a.y0, a.thr))

    off = np.abs(fr - ref).sum(axis=3) > a.thr
    per_row = off.sum(axis=2)
    hits = {}
    for i in range(n):
        desc = []
        for b in bands_of([y for y in range(a.h) if per_row[i, y] >= 8]):
            xs = np.where(off[i, b[0]:b[-1] + 1].any(axis=0))[0]
            desc.append("y%d-%d x%d-%d" % (b[0] + a.y0, b[-1] + a.y0, xs.min() + a.x0, xs.max() + a.x0))
            key = ((b[0] + b[-1]) // 2 + a.y0) // 4 * 4
            hits[key] = hits.get(key, 0) + 1
        print("%4d t=%.2f %2d band(s) %s" % (i, a.start + i / a.fps, len(desc), "; ".join(desc)))

    print("\nrows by how many frames they are off in:")
    for k in sorted(hits):
        print("  video y~%d: %d of %d frames" % (k, hits[k], n))

    for vy in [int(v) for v in a.rows.split(",") if v]:
        r = fr[:, vy - a.y0, 0:min(120, a.w)]
        states, lab = [], []
        for i in range(n):
            for k, s in enumerate(states):
                if np.abs(r[i] - s).sum(axis=1).max() < 2 * a.thr:
                    lab.append(k)
                    break
            else:
                states.append(r[i])
                lab.append(len(states) - 1)
        line = "".join(chr(ord("A") + min(l, 25)) for l in lab)
        print("\ny%d: %d state(s)" % (vy, len(states)))
        for j in range(0, n, 100):
            print("  " + line[j:j + 100])


if __name__ == "__main__":
    main()
