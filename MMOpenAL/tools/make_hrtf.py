"""make_hrtf.py - builds "MovieMaker HRTF.mhr", OpenAL Soft's built-in HRTF
data set with an even tone (diffuse-field style equalization).

    python3 make_hrtf.py <OpenAL32.dll> <out.mhr> [clear [bleed30 bleed90]]
    python3 make_hrtf.py <OpenAL32.dll> --all <folder>     (the sets MMOpenAL carries, see SETS)

The built-in set is read out of OpenAL32.dll (OpenAL Soft 1.24.3, a mono
MinPHR03 set: 828 directions, 64-tap minimum-phase filters at 48 kHz; see
OpenAL Soft's docs/hrtf.txt for the format). Every filter gets the same
correction, CURVE, so what tells one direction from another - the level
and colour differences between directions and ears, and the delays - is
unchanged; only the tone they all share is evened out.

CURVE was measured (with BLEED applied): white noise from a source going once round the
listener on the horizontal plane, mixed by OpenAL Soft with this set and
with plain panning (whose tone is flat), both ears' power averaged over
the turn and compared (1/6-octave smoothing), the difference inverted and
set to 0 dB over 500-2000 Hz, boosts held to 12 dB and cuts to 6 dB. The
set loses about 8 dB at 60-125 Hz and 4 dB at 125-250 Hz, and dips about
6 dB at 8-10 kHz. With the correction the same measurement is flat to
within 0.5 dB from 60 Hz to 18 kHz.

Bleed: before the correction, each filter's magnitude is moved a little
towards its mirror image's (the same direction on the other side, which
is what the other ear hears): |H'| = |H|^(1-b) * |Hmirror|^b. The level
difference between the ears shrinks by 2b of itself (in dB) - the far ear
hears a little more, the near ear a little less - while the delays, the
strongest left/right cue, are kept. b depends on how far to the side the
direction is (L = |sin azimuth| * cos elevation, 1 straight beside):
BLEED_30 at L = 0.5 (30 degrees off the front or back), BLEED_90 at L = 1,
in a straight line between and beyond. They were set by measurement (the
same horizontal test as CURVE's) for the far ear about 8.4 dB down at 30
degrees and 11.5 dB down at 90. A negative b does the opposite: the level
difference grows (the far ear quieter) - the "Strong" sets.

Clear (0 by default, 0 to 1): how much of the colour the outer ear gives
each direction is smoothed away. Each filter's magnitude is moved towards
itself smoothed over about an octave (in dB, on a log-frequency scale):
|H'| = |H|^(1-c) * |Hsmooth|^c. The broad difference between the ears (the
head's shadow) and the delays are kept; the narrow peaks and notches that
tell front from behind and up from down - read wrongly with someone else's
ears, they put sounds behind or inside the head and dull the treble - go.
The set's average tone round the listener is then put back to what it was
before smoothing, so CURVE still applies.

Sets made with another bleed or with Clear are then scaled, all filters
alike, so their average tone round the listener is the default set's.

Each corrected filter is the minimum-phase filter of the original's
magnitude times the correction (real cepstrum, 4096-point FFT), cut to
128 taps with a short fade at its end.
"""
import struct, sys
import numpy as np

# (Hz, dB) at 1/12-octave steps
CURVE = [
    (20.0, 11.00),
    (21.2, 11.00),
    (22.4, 11.00),
    (23.8, 11.00),
    (25.2, 11.00),
    (26.7, 11.00),
    (28.3, 11.00),
    (30.0, 11.00),
    (31.7, 11.00),
    (33.6, 11.00),
    (35.6, 10.98),
    (37.8, 10.89),
    (40.0, 10.79),
    (42.4, 10.69),
    (44.9, 10.58),
    (47.6, 10.46),
    (50.4, 10.30),
    (53.4, 10.13),
    (56.6, 9.95),
    (59.9, 9.78),
    (63.5, 9.59),
    (67.3, 9.42),
    (71.3, 9.22),
    (75.5, 8.96),
    (80.0, 8.68),
    (84.8, 8.41),
    (89.8, 8.13),
    (95.1, 7.84),
    (100.8, 7.52),
    (106.8, 7.20),
    (113.1, 6.89),
    (119.9, 6.55),
    (127.0, 6.18),
    (134.5, 5.86),
    (142.5, 5.54),
    (151.0, 5.08),
    (160.0, 4.65),
    (169.5, 4.25),
    (179.6, 3.89),
    (190.3, 3.51),
    (201.6, 2.88),
    (213.6, 2.63),
    (226.3, 2.30),
    (239.7, 1.96),
    (254.0, 1.58),
    (269.1, 1.25),
    (285.1, 0.86),
    (302.0, 0.52),
    (320.0, 0.21),
    (339.0, -0.04),
    (359.2, -0.35),
    (380.5, -0.58),
    (403.2, -0.88),
    (427.1, -1.04),
    (452.5, -1.24),
    (479.5, -1.39),
    (508.0, -1.51),
    (538.2, -1.61),
    (570.2, -1.67),
    (604.1, -1.72),
    (640.0, -1.68),
    (678.1, -1.58),
    (718.4, -1.43),
    (761.1, -1.23),
    (806.3, -0.88),
    (854.3, -0.60),
    (905.1, -0.28),
    (958.9, -0.06),
    (1015.9, 0.15),
    (1076.3, 0.28),
    (1140.4, 0.37),
    (1208.2, 0.45),
    (1280.0, 0.46),
    (1356.1, 0.55),
    (1436.8, 0.68),
    (1522.2, 0.83),
    (1612.7, 0.95),
    (1708.6, 0.85),
    (1810.2, 0.54),
    (1917.8, 0.16),
    (2031.9, -0.24),
    (2152.7, -0.35),
    (2280.7, -0.16),
    (2416.3, 0.25),
    (2560.0, 0.68),
    (2712.2, 0.85),
    (2873.5, 0.85),
    (3044.4, 0.86),
    (3225.4, 0.81),
    (3417.2, 0.53),
    (3620.4, 0.30),
    (3835.7, 0.48),
    (4063.7, 0.86),
    (4305.4, 1.21),
    (4561.4, 2.03),
    (4832.6, 2.58),
    (5120.0, 1.89),
    (5424.5, 2.03),
    (5747.0, 2.62),
    (6088.7, 3.53),
    (6450.8, 3.90),
    (6834.4, 2.49),
    (7240.8, 2.50),
    (7671.3, 3.08),
    (8127.5, 3.83),
    (8610.8, 5.09),
    (9122.8, 8.61),
    (9665.3, 6.74),
    (10240.0, 1.49),
    (10848.9, -0.68),
    (11494.0, -1.93),
    (12177.5, -2.24),
    (12901.6, -2.87),
    (13668.8, -2.63),
    (14481.5, -1.02),
    (15342.7, 1.34),
    (16255.0, 3.53),
    (17221.6, 5.66),
    (18245.6, 6.05),
    (19330.5, 7.79),
    (20480.0, 7.79),
    (21697.8, 7.79),
    (22988.0, 7.79)
]

# The sets MMOpenAL carries (its Audio tab: Direction Normal or Strong):
# name, clear, bleed at 30 and 90 degrees (None: BLEED_30, BLEED_90).
# Measured with the horizontal test (far ear at 30 / 90 degrees): Normal
# -8.4 / -11.5 dB, Strong -10.4 / -13.8. Tone round the listener within
# 0.6 dB of the default set's from 60 Hz to 18 kHz. (Clear is left out: it
# takes away the cues for up and down.)
SETS = [
    ("MovieMaker HRTF", 0.0, None),
    ("MovieMaker HRTF Strong", 0.0, (-0.11, -0.075)),
]

NF = 4096
BLEED_30 = 0.056   # b at 30 degrees to the side (see the top); 0 = the set's own
BLEED_90 = 0.065   # b straight beside
TAPS = 128


def parse(b, off):
    assert b[off:off + 8] == b"MinPHR03"
    p = off + 8
    rate, = struct.unpack_from("<I", b, p); p += 4
    ctype, size, fdc = b[p], b[p + 1], b[p + 2]; p += 3
    fields = []
    for _ in range(fdc):
        dist, = struct.unpack_from("<H", b, p); p += 2
        ev = b[p]; p += 1
        az = list(b[p:p + ev]); p += ev
        fields.append((dist, ev, az))
    n = sum(sum(f[2]) for f in fields)
    ch = 2 if ctype == 1 else 1
    raw = np.frombuffer(b[p:p + n * size * ch * 3], dtype=np.uint8).reshape(-1, 3).astype(np.int32)
    v = raw[:, 0] | (raw[:, 1] << 8) | (raw[:, 2] << 16)
    v = np.where(v >= 1 << 23, v - (1 << 24), v)
    coef = v.reshape(n, size, ch) / float(1 << 23)
    p += n * size * ch * 3
    delays = np.frombuffer(b[p:p + n * ch], dtype=np.uint8).reshape(n, ch).copy()
    return dict(rate=rate, ctype=ctype, fields=fields, coef=coef, delays=delays)


def write(d, path):
    out = bytearray(b"MinPHR03") + struct.pack("<IBBB", d["rate"], d["ctype"], d["coef"].shape[1], len(d["fields"]))
    for dist, ev, az in d["fields"]:
        out += struct.pack("<HB", dist, ev) + bytes(az)
    v = np.clip(np.round(d["coef"] * (1 << 23)), -(1 << 23), (1 << 23) - 1).astype(np.int64).reshape(-1)
    v = np.where(v < 0, v + (1 << 24), v)
    out += np.stack([v & 255, (v >> 8) & 255, (v >> 16) & 255], -1).astype(np.uint8).tobytes()
    out += d["delays"].astype(np.uint8).tobytes()
    open(path, "wb").write(out)


def minphase(mag):
    full = np.concatenate([mag, mag[-2:0:-1]])
    c = np.fft.ifft(np.log(np.maximum(full, 1e-9))).real
    w = np.zeros(NF); w[0] = 1; w[1:NF // 2] = 2; w[NF // 2] = 1
    return np.fft.ifft(np.exp(np.fft.fft(c * w))).real


def smooth_colour(mags, fr, clear, lateral, fields):
    """See Clear at the top."""
    lf = np.log2(np.maximum(fr, 20.0))
    db = 20 * np.log10(mags)
    sm = np.empty_like(db)
    # an octave-wide Gaussian (sigma half an octave) in log frequency
    for k in range(len(fr)):
        w = np.exp(-0.5 * ((lf - lf[k]) / 0.5) ** 2)
        sm[:, k] = db @ w / w.sum()
    out_db = db * (1 - clear) + sm * clear
    # the horizontal plane's average power, before and after, the change undone
    elev0 = horizontal(fields)
    before = 10 * np.log10(np.mean(10 ** (db[elev0] / 10), axis=0))
    after = 10 * np.log10(np.mean(10 ** (out_db[elev0] / 10), axis=0))
    corr = before - after
    w3 = [np.exp(-0.5 * ((lf - lf[k]) / (1 / 6.0)) ** 2) for k in range(len(fr))]
    corr = np.array([corr @ w / w.sum() for w in w3])
    return 10 ** ((out_db + corr) / 20)


def same_tone(mags, ref, fr, fields):
    """Every filter scaled alike so that the horizontal plane's average power
    is the default set's again (1/6-octave smoothed): the Clear and Strong
    sets keep the default set's overall tone, and CURVE applies to them."""
    lf = np.log2(np.maximum(fr, 20.0))
    h = horizontal(fields)
    corr = 10 * np.log10(np.mean(ref[h] ** 2, axis=0) / np.mean(mags[h] ** 2, axis=0))
    w6 = [np.exp(-0.5 * ((lf - lf[k]) / (1 / 6.0)) ** 2) for k in range(len(fr))]
    corr = np.array([corr @ w / w.sum() for w in w6])
    return mags * 10 ** (corr / 20)


def horizontal(fields):
    """The filters nearest the horizontal plane."""
    idx = []
    base = 0
    for dist, ev, az in fields:
        mid = (ev - 1) / 2.0
        for e, count in enumerate(az):
            if abs(e - mid) < 0.51:
                idx += list(range(base, base + count))
            base += count
    return np.array(idx)


def main(dll, out, clear=0.0, bleed=None):
    b = open(dll, "rb").read()
    # the first "MinPHR03" is the loader's own check string; the data set follows
    off = b.find(b"MinPHR03", b.find(b"MinPHR03") + 1)
    if off < 0:
        sys.exit("no built-in HRTF data set in " + dll)
    d = parse(b, off)
    fr = np.fft.rfftfreq(NF, 1.0 / d["rate"])
    hz, db = zip(*CURVE)
    gain = 10 ** (np.interp(np.log(np.maximum(fr, 1.0)), np.log(hz), db) / 20)
    fade = np.ones(TAPS); t = TAPS // 4
    fade[-t:] = 0.5 * (1 + np.cos(np.linspace(0, np.pi, t)))
    n, _, ch = d["coef"].shape
    assert ch == 1, "the mirror pairing below is for a mono set"
    mags = np.abs(np.fft.rfft(d["coef"][:, :, 0], NF, axis=1))
    # each filter's mirror: same elevation, azimuth reflected (index -i mod count)
    # and how far to the side it is (elevations evenly from -90 to +90)
    mirror = []
    lateral = []
    base = 0
    for dist, ev, az in d["fields"]:
        for e, count in enumerate(az):
            elev = np.radians(-90.0 + 180.0 * e / max(ev - 1, 1))
            mirror += [base + ((count - i) % count) for i in range(count)]
            lateral += [abs(np.sin(2 * np.pi * i / count)) * np.cos(elev) for i in range(count)]
            base += count
    lateral = np.array(lateral)
    b30 = BLEED_30 if bleed is None else bleed[0]
    b90 = BLEED_90 if bleed is None else bleed[1]
    b = b30 + (b90 - b30) * (lateral - 0.5) / 0.5
    # towards the front and back it runs out at 0 (not past it)
    b = (np.maximum(b, 0.0) if b30 >= 0 else np.minimum(b, 0.0))[:, None]
    mags = np.maximum(mags, 1e-9)
    # the set as made with the default bleed and no Clear: the tone the others are put back to
    b0 = np.maximum(BLEED_30 + (BLEED_90 - BLEED_30) * (lateral - 0.5) / 0.5, 0.0)[:, None]
    ref = mags ** (1 - b0) * mags[mirror] ** b0
    mags = mags ** (1 - b) * mags[mirror] ** b
    if clear > 0:
        mags = smooth_colour(mags, fr, clear, lateral, d["fields"])
    if clear > 0 or bleed is not None:
        mags = same_tone(mags, ref, fr, d["fields"])
    coef = np.zeros((n, TAPS, ch))
    for i in range(n):
        coef[i, :, 0] = minphase(mags[i] * gain)[:TAPS] * fade
    d["coef"] = coef
    write(d, out)
    print("%s: %d filters, %d taps, peak %.3f" % (out, n, TAPS, abs(coef).max()))


if __name__ == "__main__":
    if len(sys.argv) > 3 and sys.argv[2] == "--all":
        import os
        for name, clear, bleed in SETS:
            main(sys.argv[1], os.path.join(sys.argv[3], name + ".mhr"), clear, bleed)
        sys.exit(0)
    main(sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 0.0,
         (float(sys.argv[4]), float(sys.argv[5])) if len(sys.argv) > 5 else None)
