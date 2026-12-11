#!/usr/bin/env python3
"""Generate the Advanced effects' tables (S109 P2; S109 P3; S109 P4;
S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md, S109_P4_TWEAKS.md).

What:       writes Core/DSP/Instruments/Chorus/AdvFxTables.h/.c:
              advPhsA[128]   float, the phaser's first-order allpass
                             coefficient a = (t - 1) / (t + 1), t = tan(pi f /
                             (fs / 2)), f = 100 Hz x 64^(i / 127) (100 Hz ..
                             6.4 kHz, log): the stage's -90 degree point at f.
                             S109 P3: at half rate (fs / 2), the phaser's pass
                             rate (one pass per output pair); was fs
              advCmbTau[2][3] float, the comb's damping pole's phase delay
                             (ring samples) as t0 - c2 w^2 - c4 w^4, w the
                             fundamental in radians per ring sample: row 0
                             the full rate (the Alkaline), row 1 half rate (the
                             Colloid); t0 = a / (1 - a) exactly (the delay at
                             DC, a = 1 - k, k = 1 - exp(-2 pi 6000 / fs_ring)),
                             c2 / c4 a least-squares fit over 20 .. 4,200 Hz
              advOctSemi[128] float, the doubler's interval in semitones per
                             int byte (S109 P4): v = byte - 63; semitone s
                             (-24 .. +24) sits exactly at v = +-round(|s| 63
                             / 24) (the anchors, 2 or 3 values apart); linear
                             between two anchors (the values between are 33 /
                             50 / 67-cent detunes); v 64 is +24 as v 63
Why:        per-block constants for the phaser's sweep and the comb's tuning
            (AdvFx.c): no tan or atan in the control path, as the chorus's
            tables. The comb's period is its read's delay plus the pole's
            phase delay at the fundamental; the pole's delay at DC alone
            leaves the comb sharp by up to 24.7 cents at 4.2 kHz.
Checks:     K1 advPhsA strictly increasing in i, every value in (-1, 1);
            K2 advCmbTau's fit within 0.2 cents of the exact phase delay
            (atan2) from 20 to 4,200 Hz on both rows; K3 advOctSemi: every
            semitone -24 .. +24 is exact at its anchor (49 in all), the table
            never falls and rises everywhere but 126 -> 127, the ends are -24
            and +24, centre 63 is 0; K4 --check compares both files byte for
            byte. Exit 1 on a failure.
Inputs:     --check.
Outputs:    the two files, or a pass / fail line.
Accessors:  make -C tools/dsp_test advfx_tables.
Affiliates: AdvFx.c (the consumer); tools/chorus/gen_chorus_tables.py (the
            same form).
"""
import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT_H = os.path.join(ROOT, "Core", "DSP", "Instruments", "Chorus", "AdvFxTables.h")
OUT_C = os.path.join(ROOT, "Core", "DSP", "Instruments", "Chorus", "AdvFxTables.c")
FS = 44108.07291666667      # config.h REAL_FS
FS_PHS = 0.5 * FS           # AdvFx.c ADV_PHS_FS_PASS: the phaser's pass rate (S109 P3)
N = 128


def phs_a(i):
    f = 100.0 * 64.0 ** (i / 127.0)
    t = math.tan(math.pi * f / FS_PHS)
    return (t - 1.0) / (t + 1.0)


DAMP_HZ = 6000.0    # AdvFx.c ADV_CMB_DAMP_HZ


def cmb_tau(fs_ring):
    """(t0, c2, c4, worst cents) of the damping pole's phase-delay fit."""
    k = 1.0 - math.exp(-2.0 * math.pi * DAMP_HZ / fs_ring)
    a = 1.0 - k
    t0 = a / (1.0 - a)

    def tau(w):
        return math.atan2(a * math.sin(w), 1.0 - a * math.cos(w)) / w

    pts = [20.0 * (4200.0 / 20.0) ** (i / 400.0) for i in range(401)]
    ws = [2.0 * math.pi * f / fs_ring for f in pts]
    s11 = sum(w ** 4 for w in ws)
    s12 = sum(w ** 6 for w in ws)
    s22 = sum(w ** 8 for w in ws)
    b1 = sum(w * w * (t0 - tau(w)) for w in ws)
    b2 = sum(w ** 4 * (t0 - tau(w)) for w in ws)
    det = s11 * s22 - s12 * s12
    c2 = (b1 * s22 - b2 * s12) / det
    c4 = (s11 * b2 - s12 * b1) / det
    worst = 0.0
    for f, w in zip(pts, ws):
        t = fs_ring / f
        err = (t0 - c2 * w * w - c4 * w ** 4) - tau(w)
        worst = max(worst, abs(1200.0 * math.log2(t / (t - err))))
    return t0, c2, c4, worst


def oct_anchor(s):
    """the int value (byte - 63, >= 0) of semitone s >= 0: round(s 63 / 24)"""
    return int(math.floor(s * 63.0 / 24.0 + 0.5))


def oct_semi(byte):
    """semitones at int byte (S109 P4): exact at the anchors, linear between"""
    v = byte - 63
    a = min(abs(v), 63)
    sign = -1.0 if v < 0 else 1.0
    for s in range(24):
        lo, hi = oct_anchor(s), oct_anchor(s + 1)
        if lo <= a <= hi:
            return sign * (s + (a - lo) / float(hi - lo))
    return sign * 24.0


def rows(vals, fmt, per):
    out = []
    for k in range(0, len(vals), per):
        out.append("    " + ", ".join(fmt % v for v in vals[k:k + per]) + ",")
    return out


def text():
    a = [phs_a(i) for i in range(N)]
    taus = [cmb_tau(FS), cmb_tau(0.5 * FS)]
    semi = [oct_semi(i) for i in range(N)]
    h = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3; S109 P4). Do not edit. */",
         "#ifndef ADV_FX_TABLES_H_",
         "#define ADV_FX_TABLES_H_",
         "",
         "#include <stdint.h>",
         "",
         "/*",
         " * The phaser's sweep table (S109 P2; half rate since S109 P3), flash;",
         " * see the generator's docstring for the law. Indexed by a byte 0..127.",
         " * Accessors: AdvFx.c (the phaser's control).",
         " */",
         "#define ADVFX_TABLE_N 128u",
         "extern const float   advPhsA[ADVFX_TABLE_N];",
         "/* the comb's pole delay: [0] full rate, [1] half rate; { t0, c2, c4 } */",
         "extern const float   advCmbTau[2][3];",
         "/* the doubler's interval, semitones per int byte (S109 P4): exact",
         " * semitones at round(|s| 63 / 24) from 63, linear between */",
         "extern const float   advOctSemi[ADVFX_TABLE_N];",
         "",
         "#endif /* ADV_FX_TABLES_H_ */",
         ""]
    c = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3; S109 P4). Do not edit. */",
         '#include "AdvFxTables.h"',
         "",
         "const float advPhsA[ADVFX_TABLE_N] = {"] + rows(a, "%.9ef", 4) + ["};", ""]
    c += ["const float advCmbTau[2][3] = {"]
    c += ["    { %.9ef, %.9ef, %.9ef }," % t[:3] for t in taus]
    c += ["};", ""]
    c += ["const float advOctSemi[ADVFX_TABLE_N] = {"] + rows(semi, "%.9ef", 4) + ["};", ""]
    return "\n".join(h), "\n".join(c), a, taus, semi


def check(a, taus, semi):
    bad = []
    exact = {int(round(v)) for v in semi if abs(v - round(v)) < 1e-9}
    if exact != set(range(-24, 25)):
        bad.append("K3 advOctSemi: the exact semitones are not -24 .. +24")
    if any(abs(semi[63 + sg * oct_anchor(s)] - sg * s) > 1e-12
           for s in range(25) for sg in (-1, 1)):
        bad.append("K3 advOctSemi: a semitone off its anchor")
    if any(semi[i + 1] <= semi[i] for i in range(N - 2)) or semi[127] < semi[126]:
        bad.append("K3 advOctSemi: not rising")
    if semi[0] != -24.0 or semi[127] != 24.0 or semi[63] != 0.0:
        bad.append("K3 advOctSemi: the ends or the centre")
    if any(not (-1.0 < v < 1.0) for v in a):
        bad.append("K1 advPhsA outside (-1, 1)")
    if any(a[i + 1] <= a[i] for i in range(N - 1)):
        bad.append("K1 advPhsA not strictly increasing")
    if any(t[3] > 0.2 for t in taus):
        bad.append("K2 advCmbTau fit above 0.2 cents (%.3f, %.3f)" % (taus[0][3], taus[1][3]))
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    h, c, a, taus, semi = text()
    bad = check(a, taus, semi)
    if bad:
        sys.exit("gen_advfx_tables: " + "; ".join(bad))
    if args.check:
        for path, want in ((OUT_H, h), (OUT_C, c)):
            have = open(path, newline="").read() if os.path.exists(path) else None
            if have != want:
                sys.exit(f"gen_advfx_tables: {path} differs (rerun without --check)")
        print("gen_advfx_tables: both files match; K1-K3 pass (comb fit %.3f / %.3f cents)" % (taus[0][3], taus[1][3]))
        return
    for path, want in ((OUT_H, h), (OUT_C, c)):
        with open(path, "w", newline="\n") as fh:
            fh.write(want)
    print("wrote", OUT_H, "and", OUT_C)


if __name__ == "__main__":
    main()
