#!/usr/bin/env python3
"""
Build Sunday's choir library from VocalSet (Wilkins, Seetharaman, Wahl, Pardo 2018; CC BY 4.0): 20 trained
singers (9 women, 11 men) singing the five vowels a e i o u as long tones, scales and arpeggios, softly
(pp / slow piano), straight (no vibrato) and loudly (forte).

  python3 plugins/Sunday/library/build_library.py --kits <dir> --out <library-dir> [--download]
                                                  [--only f1,m2] [--discard-kits] [--jobs N]

Same arguments as the other sample-library builders, so CI treats every library alike. Only the needed
members are read out of the 2 GB VocalSet zip on Zenodo (HTTP range requests), each checked against the
zip's own CRC.

Per singer, vowel and dynamic layer it writes one sample every 3 semitones across the singer's range
(the plug-in transposes at most 1.5 st), mono 16-bit FLAC at 32 kHz:

  * Every stable note in the takes is an anchor (long tones ~3 s, arpeggio notes ~0.9 s, scale notes
    ~0.5 s), found with a frame-wise YIN and a vibrato-proof running median.
  * Each sample comes from the anchor that needs the least change: a long tone at the right pitch is
    copied; otherwise TD-PSOLA moves the anchor to the target pitch (formants stay put, so the vowel and the
    singer's voice stay theirs) and stretches a short note by reading its periods back and forth.
  * The singer's own onset is kept when the note started from silence (with 60 ms of the breath before it);
    a note that came out of a legato transition fades in over 60 ms instead.
  * A seamless loop in the body (whole pitch periods, best-matching end, 200 ms crossfade baked in).
  * One gain per singer: the straight layer's median loudness lands on the target; pp and forte keep their
    real level against it (the plug-in then levels each layer to its own target, see Library.cpp).

Also writes dict.txt (the CMU Pronouncing Dictionary without stress marks: the lyric engine's word list)
and ATTRIBUTION.txt.
"""
import argparse
import json
import os
import shutil
import struct
import sys
import urllib.request
import zlib
from concurrent.futures import ProcessPoolExecutor

import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfiltfilt, resample_poly, medfilt

HERE = os.path.dirname(os.path.abspath(__file__))
VOWELS = "aeiou"


# ---------------------------------------------------------------------------------------------------------
# Sources

def http_range(url, a, b):
    import time
    import urllib.error
    err = None
    for attempt in range(10):
        try:
            req = urllib.request.Request(url, headers={"Range": "bytes=%d-%d" % (a, b)})
            with urllib.request.urlopen(req, timeout=180) as r:
                data = r.read()
            if len(data) != b - a + 1:
                raise IOError("short read: %d of %d bytes" % (len(data), b - a + 1))
            return data
        except Exception as e:  # network hiccup or Zenodo's rate limit: wait, then retry
            err = e
            if attempt == 9:
                break
            wait = min(300, 5 * 2 ** attempt)
            if isinstance(e, urllib.error.HTTPError) and e.code in (429, 503):
                try:
                    wait = max(wait, int(e.headers.get("Retry-After", "0")))
                except ValueError:
                    pass
            time.sleep(wait)
    raise err


def zip_directory(url, size):
    tail = http_range(url, max(0, size - 70000), size - 1)
    i = tail.rfind(b"PK\x05\x06")
    cd_size, cd_off = struct.unpack("<II", tail[i + 12:i + 20])
    cd, p, out = http_range(url, cd_off, cd_off + cd_size - 1), 0, {}
    while p < len(cd) and cd[p:p + 4] == b"PK\x01\x02":
        meth, = struct.unpack("<H", cd[p + 10:p + 12])
        crc, csize = struct.unpack("<II", cd[p + 16:p + 24])
        nl, el, cl = struct.unpack("<HHH", cd[p + 28:p + 34])
        off, = struct.unpack("<I", cd[p + 42:p + 46])
        out[cd[p + 46:p + 46 + nl].decode("utf-8", "replace")] = (meth, crc, csize, off)
        p += 46 + nl + el + cl
    return out


def wanted_members(src, singers):
    names = []
    for sg in singers:
        for layer in src["layers"]:
            for v in VOWELS:
                names += ["FULL/%s/%s" % (sg["folder"], f) for f in src["files"][sg["id"]][layer["name"]][v]]
    return names


def ensure_sources(src, singers, kits, download):
    root = os.path.join(kits, "vocalset")
    names = wanted_members(src, singers)
    missing = [n for n in names if not os.path.exists(os.path.join(root, n))]
    if not missing:
        return root
    if not download:
        sys.exit("missing %d VocalSet files under %s (use --download)" % (len(missing), root))
    url = src["vocalset"]["url"]
    with urllib.request.urlopen(urllib.request.Request(url, method="HEAD"), timeout=60) as r:
        size = int(r.headers["Content-Length"])
    if size != src["vocalset"]["bytes"]:
        sys.exit("VocalSet archive is %d bytes, expected %d" % (size, src["vocalset"]["bytes"]))
    directory = zip_directory(url, size)

    def save(name, data):
        meth, crc = directory[name][0], directory[name][1]
        data = zlib.decompress(data, -15) if meth == 8 else data
        if zlib.crc32(data) & 0xFFFFFFFF != crc:
            return name + " (CRC mismatch)"
        dst = os.path.join(root, name)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst + ".part", "wb") as f:
            f.write(data)
        os.replace(dst + ".part", dst)
        return None

    def fetch_one(name):
        meth, crc, csize, off = directory[name]
        head = http_range(url, off, off + 29)
        nl, el = struct.unpack("<HH", head[26:30])
        return save(name, http_range(url, off + 30 + nl + el, off + 30 + nl + el + csize - 1))

    # Zenodo allows a guest a few thousand requests an hour: members that lie next to each other in the zip
    # (VocalSet stores each singer's takes together) are read with one request. The local header's extra
    # field can differ from the central directory's, hence the slack.
    slack = 4096
    def extent(name):
        meth, crc, csize, off = directory[name]
        return off, min(size, off + 30 + len(name.encode("utf-8")) + slack + csize)

    def fetch_run(run):
        a, b = extent(run[0])[0], extent(run[-1])[1]
        buf, errors = http_range(url, a, b - 1), []
        for name in run:
            off, csize = directory[name][3] - a, directory[name][2]
            nl, el = struct.unpack("<HH", buf[off + 26:off + 30])
            start = off + 30 + nl + el
            e = save(name, buf[start:start + csize]) if start + csize <= len(buf) else fetch_one(name)
            if e:
                errors.append(e)
        return errors

    errors = [n + " (not in the archive)" for n in missing if n not in directory]
    runs = []
    for name in sorted((n for n in missing if n in directory), key=lambda n: directory[n][3]):
        a, b = extent(name)
        if runs and a <= runs[-1][1] and b - runs[-1][0] <= 64 << 20:
            runs[-1][1] = max(runs[-1][1], b)
            runs[-1][2].append(name)
        else:
            runs.append([a, b, [name]])

    from concurrent.futures import ThreadPoolExecutor
    print("downloading %d VocalSet files in %d requests (%d MB)"
          % (len(missing), len(runs), sum(r[1] - r[0] for r in runs) >> 20), flush=True)
    with ThreadPoolExecutor(4) as pool:
        for e in pool.map(fetch_run, [r[2] for r in runs]):
            errors += e
    if errors:
        sys.exit("VocalSet download failed: " + "; ".join(errors[:5]))
    return root


def ensure_dictionary(src, kits, download):
    d = src["dictionary"]
    path = os.path.join(kits, "cmudict", "cmudict.dict")
    lic = os.path.join(kits, "cmudict", "LICENSE")
    import hashlib
    def ok(p, h):
        return os.path.exists(p) and hashlib.md5(open(p, "rb").read()).hexdigest() == h
    if not (ok(path, d["md5"]) and ok(lic, d["licenseMd5"])):
        if not download:
            sys.exit("missing cmudict (use --download)")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        for p, name in ((path, "cmudict.dict"), (lic, "LICENSE")):
            with urllib.request.urlopen(d["url"].format(file=name), timeout=120) as r:
                open(p, "wb").write(r.read())
        if not (ok(path, d["md5"]) and ok(lic, d["licenseMd5"])):
            sys.exit("cmudict checksum mismatch")
    return path, lic


# ---------------------------------------------------------------------------------------------------------
# Analysis

def yin_track(x, sr, hop, w=2048, fmin=70.0, fmax=1100.0, thresh=0.2):
    """Frame-wise YIN (FFT difference function): f0 (0 where none), aperiodicity, rms per hop."""
    n = (len(x) - 2 * w) // hop
    if n <= 0:
        return np.zeros(0), np.ones(0), np.zeros(0)
    tmax = min(int(sr / fmin), w - 1)
    tmin = max(2, int(sr / fmax))
    f0 = np.zeros(n)
    ap = np.ones(n)
    rms = np.zeros(n)
    N = 4 * w
    for b0 in range(0, n, 256):
        idx = np.arange(b0, min(n, b0 + 256))[:, None] * hop + np.arange(2 * w)[None, :]
        fr = x[idx]
        a = fr[:, :w]
        r = np.fft.irfft(np.conj(np.fft.rfft(a, N)) * np.fft.rfft(fr, N), N)[:, :tmax + 1]
        c = np.cumsum(np.concatenate([np.zeros((len(fr), 1)), fr * fr], axis=1), axis=1)
        t = np.arange(tmax + 1)
        d = np.maximum(np.sum(a * a, axis=1)[:, None] + c[:, t + w] - c[:, t] - 2 * r, 0)
        cm = np.ones_like(d)
        cm[:, 1:] = d[:, 1:] * np.arange(1, tmax + 1)[None, :] / (np.cumsum(d[:, 1:], axis=1) + 1e-12)
        seg = cm[:, tmin:tmax]
        # The deepest dip, or the shortest period nearly as deep (avoids octave-down errors).
        gmin = seg.min(axis=1)
        ok = seg <= (gmin + 0.07 * (1 - gmin))[:, None]
        k = np.argmax(ok, axis=1)
        # walk to the local minimum
        for i in range(len(k)):
            kk = k[i]
            while kk + 1 < seg.shape[1] and seg[i, kk + 1] < seg[i, kk]:
                kk += 1
            k[i] = kk
        tt = k + tmin
        rows = np.arange(len(k))
        p = cm[rows, np.maximum(tt - 1, 0)]
        q = cm[rows, tt]
        s = cm[rows, np.minimum(tt + 1, tmax)]
        den = p - 2 * q + s
        off = np.where(np.abs(den) > 1e-12, 0.5 * (p - s) / np.where(np.abs(den) > 1e-12, den, 1), 0)
        f0[b0:b0 + len(k)] = sr / (tt + off)
        ap[b0:b0 + len(k)] = q
        rms[b0:b0 + len(k)] = np.sqrt(np.mean(a * a, axis=1))
    return f0, ap, rms


def midi(hz):
    return 69 + 12 * np.log2(np.maximum(hz, 1e-6) / 440.0)


def find_notes(x, sr, hop, proc):
    """Stable notes: (start, end, centre midi, onset_start or None). Positions in samples; vibrato tolerated."""
    w = 2048
    f0, ap, rms = yin_track(x, sr, hop, w=w)
    if len(f0) == 0:
        return []
    m = midi(f0)
    loud = rms > rms.max() * 10 ** (-32 / 20)
    voiced = loud & (ap < 0.35)
    m = np.where(voiced, m, np.nan)
    # Running median over ~200 ms follows the note centre through vibrato.
    k = int(0.2 * sr / hop) | 1
    filled = np.where(np.isnan(m), 0, m)
    med = medfilt(filled, k)
    centre = np.where(voiced, med, np.nan)

    notes = []
    i, n = 0, len(centre)
    while i < n:
        if np.isnan(centre[i]):
            i += 1
            continue
        j = i
        ref = centre[i]
        while j + 1 < n and not np.isnan(centre[j + 1]) and abs(centre[j + 1] - ref) < 0.6:
            j += 1
            ref = np.median(centre[max(i, j - 20):j + 1])
        start = i * hop + w // 2
        end = (j + 1) * hop + w // 2
        if (end - start) / sr >= proc["minNoteSeconds"]:
            c = float(np.median(centre[i:j + 1]))
            # Started from silence? Look back for quiet within 200 ms.
            back = int(0.2 * sr / hop)
            pre = rms[max(0, i - back):i]
            onset = None
            if i - back >= 0 and len(pre) and pre.min() < rms[i:j + 1].max() * 10 ** (-30 / 20):
                q = np.nonzero(pre < rms[i:j + 1].max() * 10 ** (-30 / 20))[0]
                onset = (max(0, i - back) + q[-1]) * hop + w // 2
            notes.append((start, end, c, onset))
        i = j + 1
    return notes


def pitch_marks(lp, sr, start, end, hz_at):
    """Pitch marks over [start, end): one per period at the low-passed waveform's peak."""
    marks = []
    f = hz_at(start)
    t = start
    T = sr / f
    seg = lp[int(t):int(t + T)]
    if len(seg) == 0:
        return np.array([])
    t = int(t) + int(np.argmax(seg))
    while t < end:
        marks.append(t)
        T = sr / hz_at(t)
        lo, hi = int(t + 0.8 * T), int(t + 1.2 * T)
        if hi >= len(lp):
            break
        t = lo + int(np.argmax(lp[lo:hi]))
    return np.array(marks)


def psola(x, sr, marks, src_map, out_len, ratio, hz_at):
    """TD-PSOLA: output marks follow the source pitch times `ratio`; src_map(t_out) -> source time."""
    y = np.zeros(out_len + 4096)
    wsum = np.zeros(out_len + 4096)
    t = 0.0
    while t < out_len:
        s = src_map(t)
        k = int(np.clip(np.searchsorted(marks, s), 1, len(marks) - 2))
        if abs(marks[k - 1] - s) < abs(marks[k] - s):
            k -= 1
        k = int(np.clip(k, 1, len(marks) - 2))
        m = marks[k]
        tl, tr = m - marks[k - 1], marks[k + 1] - m
        grain = x[m - tl:m + tr].astype(np.float64)
        win = np.concatenate([0.5 - 0.5 * np.cos(np.pi * np.arange(tl) / tl), 0.5 + 0.5 * np.cos(np.pi * np.arange(tr) / tr)])
        p = int(round(t)) - tl
        if p >= 0:
            y[p:p + tl + tr] += grain * win
            wsum[p:p + tl + tr] += win
        T_out = sr / (hz_at(m) * ratio)
        t += T_out
    # Normalise the window overlap (downward shifts leave gaps between grains; don't blow up silence).
    return (y / np.maximum(wsum, 0.5))[:out_len]


def make_loop(x, sr, hz, proc):
    """Loop in the body: whole periods long, ending where the waveform best matches the loop start (searched
    over lengths too, so a vibrato loops over whole vibrato cycles), crossfade baked in before loopEnd."""
    xfade = int(proc["crossfadeMs"] * 0.001 * sr)
    s_min = max(int(proc["loopFromSeconds"] * sr), xfade + 2048)
    period = sr / hz
    lmin, lmax = int(proc["loopSeconds"][0] * sr), int(proc["loopSeconds"][1] * sr)
    avail_end = len(x) - 64
    w = 2048
    best, best_se = -2.0, None
    N = 1 << int(np.ceil(np.log2(avail_end + w)))
    X = np.fft.rfft(x[:avail_end], N)
    energy = np.concatenate([[0.0], np.cumsum(x[:avail_end] ** 2)])
    for e in range(s_min + lmin, avail_end, max(16, int(period))):
        a = x[e - w:e]
        ea = float(np.dot(a, a)) + 1e-12
        # correlation of a with every window x[s-w:s]
        r = np.fft.irfft(np.conj(np.fft.rfft(a, N)) * X, N)
        s_lo, s_hi = max(s_min, e - lmax), e - lmin
        if s_hi <= s_lo:
            continue
        starts = np.arange(s_lo, s_hi)
        eb = energy[starts] - energy[starts - w] + 1e-12
        ncc = r[starts - w] / np.sqrt(ea * eb)
        k = int(np.argmax(ncc))
        if ncc[k] > best:
            best, best_se = float(ncc[k]), (int(starts[k]), e)
    s, e = best_se
    y = x[:e + 64].copy()
    ramp = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, xfade))
    y[e - xfade:e] = x[e - xfade:e] * (1.0 - ramp) + x[s - xfade:s] * ramp
    y[e:e + 64] = x[s:s + 64]
    return y, s, e, best


def body_pitch_ok(y, sr, hz, start):
    """The rendered body sings the intended note: median within 0.3 st, few frames off by over 1.2 st."""
    f0, ap, rms = yin_track(y[start:], sr, 256, w=1024)
    v = ap < 0.35
    if v.sum() < 10:
        return False
    d = midi(f0[v]) - midi(hz)
    return abs(float(np.median(d))) < 0.3 and float(np.mean(np.abs(d) > 1.2)) < 0.08


# ---------------------------------------------------------------------------------------------------------
# Build

def build_singer(job):
    sg, root, out_dir, src = job
    proc = src["processing"]
    sr_in = 44100
    sr = proc["sampleRate"]
    hop = 220
    hp = butter(2, proc["highPassHz"], "high", fs=sr_in, output="sos")

    # Anchors per (vowel, layer)
    anchors = {}
    files = {}
    for li, layer in enumerate(src["layers"]):
        for v in VOWELS:
            lst = []
            for rel in src["files"][sg["id"]][layer["name"]][v]:
                path = os.path.join(root, "FULL", sg["folder"], rel)
                x, fsr = sf.read(path, dtype="float64")
                if x.ndim > 1:
                    x = x.mean(axis=1)
                assert fsr == sr_in
                x = sosfiltfilt(hp, x)
                files[path] = x
                for (a, b, c, onset) in find_notes(x, sr_in, hop, proc):
                    if sg["lo"] - 4 <= c <= sg["hi"] + 4:
                        lst.append(dict(path=path, start=a, end=b, centre=c, onset=onset, long="long_tones" in path))
            anchors[(v, li)] = lst

    # Range: where the singer has straight anchors (all vowels), within the configured bounds.
    straight = [a["centre"] for v in VOWELS for a in anchors[(v, 1)]]
    lo = max(sg["lo"], int(np.floor(min(straight))) - 1) if straight else sg["lo"]
    hi = min(sg["hi"], int(np.ceil(max(straight))) + 1) if straight else sg["hi"]
    targets = list(range(lo + 1, hi + 1, 3))
    if targets and hi - targets[-1] > 1:
        targets.append(hi)

    need = proc["attackSeconds"] + proc["bodySeconds"]
    zones = []
    for (v, li), lst in anchors.items():
        if not lst:
            continue
        for tgt in targets:
            def cost(a):
                length = (a["end"] - a["start"]) / sr_in
                c = abs(tgt - a["centre"]) + 2.0 * max(0.0, need - length) / need
                return c - (0.3 if a["onset"] is not None else 0.0)
            z = None
            for a in sorted(lst, key=cost)[:6]:
                if abs(tgt - a["centre"]) > proc["maxShift"]:
                    break
                z = render_zone(files[a["path"]], sr_in, a, tgt, proc, hop)
                if z is not None and body_pitch_ok(z[0], sr_in, z[2], int(proc["attackSeconds"] * sr_in)):
                    break
                z = None
            if z is None:
                continue
            y, onset, hz_out = z
            y = resample_poly(y, sr // 100, sr_in // 100)
            onset = int(onset * sr / sr_in)
            y, ls, le, ncc = make_loop(y, sr, hz_out, proc)
            loud = 20 * np.log10(np.sqrt(np.mean(y[ls:le] ** 2)) + 1e-12)
            zones.append(dict(vowel=v, layer=li, note=tgt, y=y, onset=onset, loopStart=ls, loopEnd=le, loud=loud,
                              shift=round(tgt - a["centre"], 2), src=os.path.basename(a["path"]), ncc=round(ncc, 3),
                              hz=hz_out))

    if not zones:
        return None
    mids = [z["loud"] for z in zones if z["layer"] == 1]
    gain_db = proc["targetLoudnessDb"] - float(np.median(mids))
    peak = max(np.abs(z["y"]).max() for z in zones) * 10 ** (gain_db / 20)
    if peak > 0.95:
        gain_db -= 20 * np.log10(peak / 0.95)
    gain = 10 ** (gain_db / 20)

    out = []
    for z in zones:
        rel = "voices/%s/%s%d_%03d.flac" % (sg["id"], z["vowel"], z["layer"], z["note"])
        path = os.path.join(out_dir, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        y = z["y"] * gain
        y[:16] *= np.linspace(0, 1, 16)
        sf.write(path, np.clip(y, -1, 1), sr, subtype="PCM_16", format="FLAC")
        cents = 1200 * np.log2(z["hz"] / (440 * 2 ** ((z["note"] - 69) / 12)))
        out.append({"file": rel, "vowel": z["vowel"], "layer": z["layer"], "note": z["note"],
                    "cents": round(float(cents), 1), "frames": int(len(y)), "onset": int(z["onset"]),
                    "loopStart": int(z["loopStart"]), "loopEnd": int(z["loopEnd"]),
                    "loudness": round(float(z["loud"] + gain_db), 2), "shift": z["shift"], "from": z["src"],
                    "loopMatch": z["ncc"]})
    print("%-4s %3d samples  range %d-%d  gain %+.1f dB" % (sg["id"], len(out), lo, hi, gain_db), flush=True)
    return {"id": sg["id"], "group": sg["group"], "lo": lo, "hi": hi,
            "zones": sorted(out, key=lambda z: (z["vowel"], z["layer"], z["note"]))}


def render_zone(x, sr, a, tgt, proc, hop):
    """Attack + body at the target pitch from one anchor. Returns (samples, onset index, output pitch Hz)."""
    shift = tgt - a["centre"]
    ratio = 2 ** (shift / 12)
    pre = int(proc["breathSeconds"] * sr)
    if a["onset"] is not None:
        start = max(0, a["onset"] - pre)
        onset = a["onset"] - start
    else:
        start = a["start"]
        onset = 0
    stable_a = a["start"] + int(0.08 * sr)
    stable_b = a["end"] - int(0.06 * sr)
    if stable_b - stable_a < int(0.15 * sr):
        return None
    out_len = int((proc["attackSeconds"] + proc["bodySeconds"]) * sr) + (a["start"] - start if a["onset"] is not None else 0)

    # Pitch along the region (for marks and the output period).
    seg_from = max(0, start - 4096)
    f0, ap, rms = yin_track(x[seg_from:a["end"] + 4096], sr, hop, w=2048)
    if len(f0) == 0:
        return None
    m = midi(f0)
    ok = (ap < 0.35) & (np.abs(m - a["centre"]) < 1.5)
    if ok.sum() < 5:
        return None
    frames = np.arange(len(f0)) * hop + 1024 + seg_from
    hz_known = np.interp(frames, frames[ok], f0[ok])
    centre_hz = 440 * 2 ** ((a["centre"] - 69) / 12)

    def hz_at(t):
        return float(np.interp(t, frames, hz_known, left=hz_known[0], right=hz_known[-1]))

    # Source time for output time t: straight through, then back and forth over the stable part.
    lin_end = stable_b - start

    def src_map(t):
        if t < lin_end:
            return start + t
        span = stable_b - stable_a
        u = (t - lin_end) % (2 * span)
        return stable_b - u if u < span else stable_a + (u - span)

    direct = abs(shift) < 0.15 and lin_end >= out_len
    if direct:
        y = x[start:start + out_len].copy()
        hz_out = centre_hz
    else:
        lp = sosfiltfilt(butter(2, min(1.5 * centre_hz, 1500.0), "low", fs=sr, output="sos"), x)
        marks = pitch_marks(lp, sr, max(start, 1), stable_b + int(0.03 * sr), hz_at)
        if len(marks) < 8:
            return None
        y = psola(x, sr, marks, src_map, out_len, ratio, hz_at)
        hz_out = centre_hz * ratio
    if a["onset"] is None:
        fade = int(0.06 * sr)
        y[:fade] *= 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, fade))
    return y, onset, hz_out


def write_dictionary(path, out_dir):
    words = {}
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.split("#")[0].strip()
        if not line:
            continue
        w, *ph = line.split()
        if "(" in w or not all(ch.isalpha() or ch == "'" for ch in w):
            continue
        words.setdefault(w.lower(), " ".join(p.rstrip("012") for p in ph))
    with open(os.path.join(out_dir, "dict.txt"), "w") as f:
        for w in sorted(words):
            f.write("%s %s\n" % (w, words[w]))
    return len(words)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kits", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--download", action="store_true")
    ap.add_argument("--only", default="")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--discard-kits", action="store_true", help="delete the downloaded sources once built")
    args = ap.parse_args()

    src = json.load(open(os.path.join(HERE, "sources.json")))
    only = set(filter(None, args.only.split(",")))
    singers = [s for s in src["singers"] if not only or s["id"] in only]
    if os.path.exists(args.out) and not only:
        shutil.rmtree(os.path.join(args.out, "voices"), ignore_errors=True)
    os.makedirs(args.out, exist_ok=True)

    root = ensure_sources(src, singers, args.kits, args.download)
    dict_path, dict_license = ensure_dictionary(src, args.kits, args.download)
    with ProcessPoolExecutor(max_workers=args.jobs) as pool:
        entries = [e for e in pool.map(build_singer, [(s, root, args.out, src) for s in singers]) if e]
    if args.discard_kits:
        shutil.rmtree(os.path.join(args.kits, "vocalset"), ignore_errors=True)

    catalog_path = os.path.join(args.out, "catalog.json")
    if only and os.path.exists(catalog_path):
        old = {e["id"]: e for e in json.load(open(catalog_path))["singers"]}
        old.update({e["id"]: e for e in entries})
        entries = list(old.values())
    order = [s["id"] for s in src["singers"]]
    entries.sort(key=lambda e: order.index(e["id"]) if e["id"] in order else len(order))
    json.dump({"version": 1, "sampleRate": src["processing"]["sampleRate"], "vowels": list(VOWELS),
               "layers": [l["name"] for l in src["layers"]], "singers": entries}, open(catalog_path, "w"), indent=1)

    n_words = write_dictionary(dict_path, args.out)
    with open(os.path.join(args.out, "ATTRIBUTION.txt"), "w") as f:
        f.write("Sunday choir library\n====================\n\n"
                "Choir samples derived from VocalSet: Wilkins, J., Seetharaman, P., Wahl, A., & Pardo, B. (2018).\n"
                "VocalSet: A Singing Voice Dataset (Version 1.2) [Data set]. Zenodo. https://doi.org/10.5281/zenodo.1442513\n"
                "Licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/).\n"
                "Changes: notes cut from the takes, moved in pitch and length (TD-PSOLA), looped, filtered\n"
                "(50 Hz high-pass), level-matched, resampled to 32 kHz and converted to FLAC. No endorsement by\n"
                "the VocalSet authors is implied.\n\n"
                "dict.txt: the CMU Pronouncing Dictionary (stress marks removed).\n\n")
        f.write(open(dict_license).read())
    size = sum(os.path.getsize(os.path.join(d, x)) for d, _, xs in os.walk(args.out) for x in xs)
    zones = sum(len(e["zones"]) for e in entries)
    print("library: %d singers, %d samples, %d words, %.0f MB -> %s" % (len(entries), zones, n_words, size / 1e6, args.out))


if __name__ == "__main__":
    main()
