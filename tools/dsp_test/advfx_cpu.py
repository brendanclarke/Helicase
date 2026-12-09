#!/usr/bin/env python3
"""The Advanced effect types' cost against the chorus, per engine (S109 P2).

What:       from the linked firmware ELF, each type's per-sample cost on each
            engine:
              loops / rate + (control + render entry + dispatch) / 32
            loops: the type's render loops (elf_looppath.py --cond-heads
            --in-range), rate the output samples one pass renders (2 for the
            half-rate forms); control, render entry: elf_blockpath.py; the
            dispatch: the table types' noinline helpers in InstrumentManager.c
            (instrumentManager_advFxControlAlk / Col, ..RenderAlk / Col).
            The chorus (chr) is composed as colloid_cpu.py composes it: the
            Colloid's dearer source form max(A + B, LR1 + LR2) / 2, the
            Alkaline's three half-rate passes / 2 (BBD_ALK_HALF_RATE,
            BbdChorus.h), plus bbdChorus_control and the render entry / 32.
            Each divide in a type's control or render adds VDIV_CYCLES (14)
            / 32: the project counts a VDIV as 14 cycles beside the
            instructions, and the chorus has none (asserted), so the sum
            only makes a type dearer.
            The call sites in the slot's async and sync (inlined into
            instrumentManager_calcSlotAsync() and mixer_calcNextSampleBlock())
            are not counted on either side: the chorus's (its argument setup,
            22 .. 25 a block) is longer than a table type's (a byte test and a
            call), so leaving both out understates the chorus, not the types
            (measured on the disassembly: baselines/s109/p2/advfx_cpu.txt).
            Prints the chorus and every type on both engines.
Why:        the Advanced slot is charged for its dearest type; S109 P2 adds
            four types under the rule that none costs more than the chorus on
            its engine (constant CPU, no new charge).
Inputs:     --elf PATH.
Outputs:    one line per engine and type; exit 1 when a type exceeds the
            chorus on its engine, or a function's loop count is not the one
            expected (a layout change to re-check by hand).
Accessors:  make -C tools/dsp_test advfx_cpu_check.
Affiliates: colloid_cpu.py (the chorus's Colloid form), elf_looppath.py,
            elf_blockpath.py; AdvFx.c (the loops' forms and rates).
"""
import argparse
import os
import re
import sys

import elf_blockpath as B
import elf_looppath as E

FRAMES = 32
HERE = os.path.dirname(os.path.abspath(__file__))
CHORUS_H = os.path.join(HERE, '..', '..', 'Core', 'DSP', 'Instruments', 'Chorus',
                        'BbdChorus.h')

# (type, mono render, stereo render, control, loops expected (mono, stereo),
#  output samples per pass (mono, stereo)): AdvFx.c
TYPES = (
    ('fld', 'adv_fldRenderMono', 'adv_fldRenderStereo', 'adv_fldControl', (1, 1), (1, 1)),
    ('phs', 'adv_phsRenderMono', 'adv_phsRenderStereo', 'adv_phsControl', (1, 1), (1, 1)),
    ('cmb', 'adv_cmbRenderMono', 'adv_cmbRenderStereo', 'adv_cmbControl', (1, 1), (1, 2)),
    ('oct', 'adv_octRenderMono', 'adv_octRenderStereo', 'adv_octControl', (1, 1), (2, 2)),
)
HELPERS = {
    'alx': ('instrumentManager_advFxControlAlk', 'instrumentManager_advFxRenderAlk'),
    'clx': ('instrumentManager_advFxControlCol', 'instrumentManager_advFxRenderCol'),
}


def define(name):
    m = re.search(r'^#define\s+' + name + r'\s+(\d+)', open(CHORUS_H).read(), re.M)
    return int(m.group(1)) if m else 0


def loops(elf, sym):
    """The frame loops' longest paths, longest first (fragments under 15
    instructions, the guard refreshes' out-of-line jumps, are not loops)."""
    r = E.rows(elf, sym)
    idx = {a: i for i, (a, _, _) in enumerate(r)}
    heads = sorted({E.target(ops) for (a, op, ops) in r
                    if E.BRANCH.match(op) and E.target(ops) is not None
                    and E.target(ops) <= a and E.target(ops) in idx
                    and op not in E.UNCOND})
    closer = {}
    for i, (a, op, ops) in enumerate(r):
        t = E.target(ops) if E.BRANCH.match(op) else None
        if t in heads and t <= a:
            closer[t] = max(closer.get(t, 0), i)
    out = []
    for h in heads:
        p = E.loop_paths(r, idx, h, closer[h])
        if p:
            out.append(max(x[0] for x in p))
    return sorted([n for n in out if n >= 15], reverse=True)


def block(elf, sym):
    return B.block_path(elf, sym)[0]


DIV = re.compile(r'\s(vdiv\S*|sdiv|udiv)\s')
VDIV_CYCLES = 14


def divides(elf, sym):
    """The divides in the function (each on the per-block path: the control
    functions have no loop), charged VDIV_CYCLES each."""
    return sum(1 for (_, op, _) in E.rows(elf, sym) if DIV.match(' ' + op + ' '))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--elf', required=True)
    a = ap.parse_args()
    fail = False
    ctl = block(a.elf, 'bbdChorus_control')
    if divides(a.elf, 'bbdChorus_control') or divides(a.elf, 'bbdChorus_renderColloid') \
            or divides(a.elf, 'bbdChorus_renderAlkaline'):
        sys.exit('advfx_cpu.py: the chorus has a divide: charge it below')
    # the chorus, as colloid_cpu.py composes the Colloid's
    ch = loops(a.elf, 'bbdChorus_renderColloid')
    if len(ch) != 4:
        sys.exit(f'advfx_cpu.py: bbdChorus_renderColloid has {len(ch)} loops, not 4')
    rate_c = 2.0 if define('BBD_COL_HALF_RATE') else 1.0
    chr_c = (max(ch[0] + ch[3], ch[1] + ch[2]) / rate_c
             + (ctl + block(a.elf, 'bbdChorus_renderColloid')) / FRAMES)
    ah = loops(a.elf, 'bbdChorus_renderAlkaline')
    if len(ah) != 3:
        sys.exit(f'advfx_cpu.py: bbdChorus_renderAlkaline has {len(ah)} loops, not 3')
    rate_a = 2.0 if define('BBD_ALK_HALF_RATE') else 1.0
    chr_a = sum(ah) / rate_a + (ctl + block(a.elf, 'bbdChorus_renderAlkaline')) / FRAMES
    chorus = {'alx': chr_a, 'clx': chr_c}
    print(f'alx chr: loops {"+".join(map(str, ah))} / {rate_a:g} + (control {ctl} + render '
          f'{block(a.elf, "bbdChorus_renderAlkaline")}) / {FRAMES} = {chr_a:.2f}')
    print(f'clx chr: loops max({ch[0]}+{ch[3]}, {ch[1]}+{ch[2]}) / {rate_c:g} + (control {ctl} '
          f'+ render {block(a.elf, "bbdChorus_renderColloid")}) / {FRAMES} = {chr_c:.2f}')
    for name, mono, stereo, control, want, rate in TYPES:
        c = block(a.elf, control)
        for eng, fn, k, n in (('alx', mono, 0, want[0]), ('clx', stereo, 1, want[1])):
            lp = loops(a.elf, fn)
            if len(lp) != n:
                print(f'{eng} {name}: {fn} has {len(lp)} loops, not {n}')
                fail = True
                continue
            hc, hr = (block(a.elf, h) for h in HELPERS[eng])
            rb = block(a.elf, fn)
            nd = divides(a.elf, control) + divides(a.elf, fn)
            total = (sum(lp) / rate[k] + (c + rb + hc + hr) / FRAMES
                     + nd * VDIV_CYCLES / FRAMES)
            note = ''
            if total > chorus[eng]:
                note = f'  OVER the chorus ({chorus[eng]:.2f})'
                fail = True
            print(f'{eng} {name}: loops {"+".join(map(str, lp))} / {rate[k]} + (control {c} '
                  f'+ render {rb} + dispatch {hc}+{hr}) / {FRAMES}'
                  f' + {nd} VDIV x {VDIV_CYCLES} / {FRAMES} = {total:.2f}{note}')
    sys.exit(1 if fail else 0)


if __name__ == '__main__':
    main()
