#!/usr/bin/env python3
"""The Advanced effect types' cost against the chorus, per engine (S109 P2; S109 P3; S109 P4).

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
            S109 P3: three forms, alx (the Alkaline), clx (the Colloid in a
            stereo route) and clx-m (the Colloid in a mono route, form 1),
            each against its engine's chorus (the Colloid's chorus runs its
            one form in both routes). A form's render may be an entry (the
            function the dispatch helper calls: the Colloid's per-row
            wrapper, which picks the form) and a loop function it calls; the
            cost then counts both functions' per-block paths and the loop
            function's loops. The controls must call nothing (asserted: a
            call's cost would be missing).
Why:        the Advanced slot is charged for its dearest type; S109 P2 adds
            four types under the rule that none costs more than the chorus on
            its engine (constant CPU, no new charge); S109 P3 replaces fld
            with the Drum's eight fold types and reworks phs / cmb / oct
            under the same rule.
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

# (type, control, {form: (entry, loop function, loops expected, output
#  samples per pass)}): AdvFx.c. The entry is what the dispatch helper
# calls; the loop function runs the frame loop (the entry itself, or the
# function a Colloid wrapper calls for that form).
PHS = ('phs', 'adv_phsControl', {
    'alx': ('adv_phsRenderMono', 'adv_phsRenderMono', 1, 2),
    'clx': ('adv_phsRenderStereo', 'adv_phsLoopStereo', 1, 2),
    'clx-m': ('adv_phsRenderStereo', 'adv_phsRenderMono', 1, 2)})
CMB = ('cmb', 'adv_cmbControl', {
    'alx': ('adv_cmbRenderMono', 'adv_cmbRenderMono', 1, 1),
    'clx': ('adv_cmbRenderStereo', 'adv_cmbRenderStereo', 1, 2),
    'clx-m': ('adv_cmbRenderStereo', 'adv_cmbRenderStereo', 1, 2)})
OCT = ('oct', 'adv_octControl', {
    'alx': ('adv_octRenderMono', 'adv_octRenderMono', 1, 2),
    'clx': ('adv_octRenderStereo', 'adv_octLoopStereo', 1, 2),
    'clx-m': ('adv_octRenderStereo', 'adv_octLoopStereo', 1, 2)})   # S109 P4: the Colloid's own loop in both routes


def fold(name, kernel, stereo):
    """A fold row: the one-channel loop adv_fold<kernel>Mono on the
    Alkaline and the Colloid's mono route, the stereo loop adv_fold<stereo>
    Stereo (the kernel, or its fallback) in the Colloid's stereo route."""
    mono, col = f'adv_fold{kernel}Mono', f'adv_fold{kernel}Col'
    return (name, 'adv_foldControl', {
        'alx': (mono, mono, 1, 1),
        'clx': (col, f'adv_fold{stereo}Stereo', 1, 1),
        'clx-m': (col, mono, 1, 1)})


TYPES = (PHS, CMB, OCT,
         fold('Tri', 'Tri', 'Tri'), fold('TrD', 'Tri', 'Tri'),
         fold('Sin', 'Sin', 'Tri'), fold('SnD', 'Sin', 'Tri'),
         fold('Asn', 'Asn', 'Tri'), fold('Chb', 'Chb', 'Chb'),
         fold('TrI', 'Tri', 'Tri'), fold('Fd2', 'Fd2', 'Tri'))
HELPERS = {
    'alx': ('instrumentManager_advFxControlAlk', 'instrumentManager_advFxRenderAlk'),
    'clx': ('instrumentManager_advFxControlCol', 'instrumentManager_advFxRenderCol'),
    'clx-m': ('instrumentManager_advFxControlCol', 'instrumentManager_advFxRenderCol'),
}
ENGINE = {'alx': 'alx', 'clx': 'clx', 'clx-m': 'clx'}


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
    for name, control, forms in TYPES:
        c, calls = B.block_path(a.elf, control)
        if calls:
            print(f'{name}: {control} calls {calls}: their cost is not counted')
            fail = True
        for form, (entry, fn, n, rate) in forms.items():
            lp = loops(a.elf, fn)
            if len(lp) != n:
                print(f'{form} {name}: {fn} has {len(lp)} loops, not {n}')
                fail = True
                continue
            hc, hr = (block(a.elf, h) for h in HELPERS[form])
            rb = block(a.elf, entry) + (block(a.elf, fn) if fn != entry else 0)
            nd = divides(a.elf, control) + divides(a.elf, entry) \
                + (divides(a.elf, fn) if fn != entry else 0)
            total = (sum(lp) / rate + (c + rb + hc + hr) / FRAMES
                     + nd * VDIV_CYCLES / FRAMES)
            budget = chorus[ENGINE[form]]
            note = ''
            if total > budget:
                note = f'  OVER the chorus ({budget:.2f})'
                fail = True
            print(f'{form} {name}: loops {"+".join(map(str, lp))} / {rate} + (control {c} '
                  f'+ render {rb} + dispatch {hc}+{hr}) / {FRAMES}'
                  f' + {nd} VDIV x {VDIV_CYCLES} / {FRAMES} = {total:.2f}{note}')
    sys.exit(1 if fail else 0)


if __name__ == '__main__':
    main()
