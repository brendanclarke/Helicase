/*
 * pat4_trackhdr.c - host laws PH-1 .. PH-4 for the PAT4 track header (S106 P4).
 *
 * What:       compiles the extracted firmware text (build/gen/ph_funcs.c:
 *             filesystem_patternBuildHeader() and the shared
 *             filesystem_patternApplyTrackHeader()) and checks:
 *               PH-1  a full region's settings round-trip through the 160-byte
 *                     header into a second region;
 *               PH-2  byte 6 carries the sustain mode: 1 per set bit, 0 for an
 *                     older file (off), any nonzero for a set bit;
 *               PH-3  bytes 4 and 5 are unchanged, and the three masks are
 *                     cleared before the decode;
 *               PH-4  sizeof(pat_scene_region_t) is the asserted budget:
 *                     NUM_TRACKS x NUM_STEPS x 2 + PAT_STACK_SIZE x 32 + 512 +
 *                     33 (S106 P4: +1 B sustain mode).
 * Why:        the writer and the one shared reader must agree on the byte map;
 *             a byte read one place off would silently move the sustain mode.
 *             The Makefile break build reads byte 5 for byte 6 and PH-1 must
 *             fail.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test pat4_trackhdr.
 * Affiliates: Core/Hardware/SD/filesystem.c (writer and reader),
 *             Core/Bank/Scene/Pattern/PatternData.h (the region).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ph_cfg.h"
#include "ph_pd.h"

#include "ph_funcs.c"

static pat_scene_region_t a;
static pat_scene_region_t b;
static uint8_t header[PATTERN_FILE_HEADER_BYTES];
static unsigned failures;

static void fail(const char *law, const char *what, unsigned got, unsigned want)
{
    printf("FAIL %s: %s (got %u, want %u)\n", law, what, got, want);
    failures++;
}

int main(void)
{
    uint8_t t;

    /* PH-1: a full region round trip */
    memset(&a, 0, sizeof(a));
    memset(&b, 0xA5, sizeof(b));
    for (t = 0u; t < NUM_TRACKS; t++) {
        a.track_length[t] = (uint8_t)(t + 1u);
        a.track_scale[t] = (uint8_t)(70u + t);
        a.track_shuffle[t] = (uint8_t)(3u * t);
        a.track_play_mode[t] = (uint8_t)(t % 6u);
    }
    a.track_loop_exclude = 0x55u;
    a.track_auto_smooth = 0x2Au;
    a.track_sustain_mode = 0x63u;
    a.pattern_change_bar = 3u;
    a.pattern_next = 9u;
    filesystem_patternBuildHeader(header, &a);
    filesystem_patternApplyTrackHeader(&b, header);
    for (t = 0u; t < NUM_TRACKS; t++) {
        if (b.track_length[t] != a.track_length[t])
            fail("PH-1", "track length", b.track_length[t], a.track_length[t]);
        if (b.track_scale[t] != a.track_scale[t])
            fail("PH-1", "track scale", b.track_scale[t], a.track_scale[t]);
        if (b.track_shuffle[t] != a.track_shuffle[t])
            fail("PH-1", "track shuffle", b.track_shuffle[t], a.track_shuffle[t]);
        if (b.track_play_mode[t] != a.track_play_mode[t])
            fail("PH-1", "track play mode", b.track_play_mode[t], a.track_play_mode[t]);
    }
    if (b.track_loop_exclude != a.track_loop_exclude)
        fail("PH-1", "loop mask", b.track_loop_exclude, a.track_loop_exclude);
    if (b.track_auto_smooth != a.track_auto_smooth)
        fail("PH-1", "smooth mask", b.track_auto_smooth, a.track_auto_smooth);
    if (b.track_sustain_mode != a.track_sustain_mode)
        fail("PH-1", "sustain mask", b.track_sustain_mode, a.track_sustain_mode);
    if (b.pattern_change_bar != 3u || b.pattern_next != 9u)
        fail("PH-1", "pattern globals", b.pattern_change_bar, 3u);

    /* PH-2: byte 6 = the sustain mode; a zero byte reads off */
    for (t = 0u; t < NUM_TRACKS; t++) {
        const uint8_t want = (uint8_t)((0x63u >> t) & 1u);
        if (header[48u + 16u * t + 6u] != want)
            fail("PH-2", "byte 6", header[48u + 16u * t + 6u], want);
    }
    memset(&b, 0xA5, sizeof(b));
    memset(header, 0, sizeof(header));
    filesystem_patternApplyTrackHeader(&b, header);
    if (b.track_sustain_mode != 0u)
        fail("PH-2", "an older file reads off", b.track_sustain_mode, 0u);
    for (t = 0u; t < NUM_TRACKS; t++)
        header[48u + 16u * t + 6u] = 0xFFu;
    filesystem_patternApplyTrackHeader(&b, header);
    if (b.track_sustain_mode != 0x7Fu)
        fail("PH-2", "a nonzero byte sets the bit", b.track_sustain_mode, 0x7Fu);

    /* PH-3: bytes 4/5 unchanged; the stale masks are cleared */
    memset(header, 0, sizeof(header));
    header[48u + 16u * 2u + 4u] = 1u;
    header[48u + 16u * 5u + 5u] = 1u;
    b.track_loop_exclude = 0x7Fu;
    b.track_auto_smooth = 0x7Fu;
    b.track_sustain_mode = 0x7Fu;
    filesystem_patternApplyTrackHeader(&b, header);
    if (b.track_loop_exclude != 0x04u)
        fail("PH-3", "loop exclusion byte 4", b.track_loop_exclude, 0x04u);
    if (b.track_auto_smooth != 0x20u)
        fail("PH-3", "smooth byte 5", b.track_auto_smooth, 0x20u);
    if (b.track_sustain_mode != 0u)
        fail("PH-3", "stale sustain bits cleared", b.track_sustain_mode, 0u);

    /* PH-4: the asserted region size */
    if (sizeof(pat_scene_region_t) !=
        NUM_TRACKS * NUM_STEPS * 2u + PAT_STACK_SIZE * 32u + 512u + 33u)
        fail("PH-4", "region size", (unsigned)sizeof(pat_scene_region_t),
             NUM_TRACKS * NUM_STEPS * 2u + PAT_STACK_SIZE * 32u + 512u + 33u);

    printf("pat4_trackhdr failures: %u\n", failures);
    return failures ? 1 : 0;
}
