/*
 * Oscillator module host tests (S085 snc/rng, S086 pos (its stock waves
 * Re3/Sw3 were removed in S093 P3; Cym in S094 P1 S2),
 * S087 typ, samples and wavetables, S088 itp, S089 P3 Drum FM ramp, and
 * S094 P1 S3 PWM).
 *
 * What:       compiles the whole real Oscillator.c over the real catalogue
 *             (SampleMemory.c/SampleInstall.c on a RAM flash image) and runs
 *             one group per feature. Each check names the code break that
 *             must make it fail.
 *               ring   R1-R3 the ring law (every stock wave, constant and
 *                      ramped depth; depth 0 is the carrier exactly);
 *               sync   S1 depth 0 == plain; S2 a reset after sample k lands
 *                      on k + 1; S3 osc_syncPull(); S4 osc_buildSyncList();
 *                      S5 osc_syncClockInc() (<< 10 sample modulator, clamps);
 *                      S6 noise is unsynced; M1 the
 *                      depth and ratio maps;
 *               stock  D4 the waveform partitions 0..15 (the S086 D1/D2/D5
 *                      Re3/Sw3 checks went with the waves, S093 P3);
 *               pos    P1 the trigger truth table; P2 identity; P3 no drift;
 *                      P4 circular step; P5 continuity; P6 non-phase waves;
 *                      P7 the cap (cap build only); P8 consume only;
 *               type   T1 osc_setType() clamps and an unchanged type is a
 *                      no-op; T2 a change re-anchors pos, invalidates the
 *                      freq cache and clamps wav;
 *               sample L1 smp plays then holds 0; L2 the slp seam; L3 a slp
 *                      start clamps to loop_start; L4 a backward slp glide
 *                      wraps forward; L6 slp FM reads the loop and lead-in;
 *                      L8/L9/L10/L11 typed pos; L12 the modulator list; L13
 *                      a typ switch clamps wav and re-anchors;
 *               wtb    W1 the 1,024-point read equals the any-length read
 *                      (S093 P8); W2 the wrap; W3 8-bit tables are refused;
 *                      W4 the blend ends; W5 the ramp cap; W6 no slot is the
 *                      nearest frame; W7 a held pos between frames blends;
 *                      W8 a modulator w entry plays frame 0.
 *               fmramp FR1 the ramped typed FM carriers with d0 = fmMod,
 *                      dStep = 0 equal osc_renderTypedFm() bit for bit (every
 *                      carrier, depth and gain); FR2 sample i of a ramped
 *                      block equals a one-sample original at d0 + i x dStep.
 *                      Breaks (Makefile): wtb routed to the one-frame twin
 *                      fails FR1; the depth stepped before use fails FR2.
 *               pwm    PW1-PW8 the three pulse-width forms, every render role,
 *                      width slew, type/bind and menu-wave clamp; two breaks
 *                      prove pulse orientation and the width limit.
 * Why:        the oscillator is the voice's sound; these are the laws each
 *             session proved, kept runnable against today's source.
 * Inputs:     build/gen/Oscillator.host.h/.c (extract.py --body), osc_host.h,
 *             cat_host.h, catalogue_host.c. -DOSC_POS_TEST_CAP with
 *             -DOSC_POS_BEND_CAP=8 builds the cap variant (pos group only).
 * Outputs:    one line per failure (first 40) and one count per group;
 *             exit 1 on any failure.
 * Accessors:  make -C tools/dsp_test oscillator.
 * Affiliates: Oscillator.c/.h, SampleMemory.c, SampleInstall.c, DSP_TEST.md.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>  /* S094 P1 S3: abs() in the PWM laws */
#include <string.h>
#include <math.h>

#include "osc_host.h"
#include "Oscillator.host.c"
/* S094 P1 S3: the generated tables used by the real Oscillator.c body. */
#include "oscPwmTables.host.c"

#define N OUTPUT_DMA_SIZE

/* ------------------------------------------------------- host stand-ins -- */
int16_t sine_table[TABLESIZE + 1];
int16_t sawTable[11][1024];
int16_t triTable[11][1024];
int16_t recTable[11][1024];

static uint32_t host_rng = 0x0850001u;
static uint8_t g_claim;      /* what modNode_interpClaim() grants */

int16_t GetRngValue(void) { return (int16_t)(golden_rand(&host_rng) >> 16); }
uint8_t modNode_interpClaim(void* osc) { (void)osc; return g_claim; }

/* ---------------------------------------------------------- reporting -- */
static unsigned failures;

static void fail(const char *what, unsigned a, unsigned b, unsigned c)
{
    failures++;
    if (failures <= 40u)
        printf("FAIL %s (%u, %u, %u)\n", what, a, b, c);
}

static void expect(int cond, const char *what)
{
    if (!cond)
        fail(what, 0u, 0u, 0u);
}

static void group(const char *name, void (*run)(void))
{
    const unsigned before = failures;

    run();
    printf("oscillator %-6s failures: %u\n", name, failures - before);
}

/* -------------------------------------------------------------- tables -- */
static void fill_sine(void)
{
    for (unsigned i = 0u; i < 1025u; ++i)
        sine_table[i] = (int16_t)lrint(32767.0 * sin(2.0 * M_PI * (double)i / 1024.0));   /* S095 P2: 1,024 points */
}

static void fill_random(int16_t t[11][1024], uint32_t *s)
{
    for (unsigned o = 0u; o < 11u; ++o)
        for (unsigned i = 0u; i < 1024u; ++i)
            t[o][i] = (int16_t)(golden_rand(s) >> 16);
}

/* Different random data per wave, so a wrong table pointer shows. */
static void fill_random_tables(uint32_t seed)
{
    uint32_t s = seed;

    fill_sine();
    fill_random(sawTable, &s);
    fill_random(triTable, &s);
    fill_random(recTable, &s);
}

/* The real wave shapes (pos group: continuity is checked per sample). */
static void fill_shape_tables(void)
{
    fill_sine();
    for (unsigned o = 0u; o < 11u; ++o)
        for (unsigned i = 0u; i < 1024u; ++i) {
            const double x = (double)i / 1024.0;
            sawTable[o][i] = (int16_t)lrint(32767.0 * (2.0 * x - 1.0));
            triTable[o][i] = (int16_t)lrint(32767.0 * (1.0 - 4.0 * fabs(x - 0.5)));
            recTable[o][i] = (i < 512u) ? 32767 : -32768;
        }
}

/* A wav-type oscillator (oscType 0) on a stock wave. */
static OscInfo make_osc(uint8_t wave, uint8_t level, uint32_t phase, uint32_t inc)
{
    OscInfo o;

    memset(&o, 0, sizeof(o));
    o.waveform = wave;
    o.phase = phase;
    o.phaseInc = inc;
    o.tableOffset = level;
    o.fmMod = 0.37f;
    return o;
}

/* ============================================================== ring -- */
/*
 * Reference ring law with a per-sample depth: sample i uses
 * d_i = d0 + (i + 1) x step (Q15), G = (32768 - d) + ((d x mod) >> 15),
 * out = SSAT16((car x G) >> 15). Written independently of osc_ringSample().
 */
static int16_t ring_ref(int16_t car, int16_t mod, int32_t d)
{
    const int32_t g = (32768 - d) + ((d * (int32_t)mod) >> 15);
    const int32_t v = ((int32_t)car * g) >> 15;
    return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

/*
 * R1 (law, every stock wave, constant and ramped depth), R2 (the ramp:
 * per-sample depth, d0 = d1 snaps, depth 0 is the carrier exactly), R3 (the
 * integer law against the float law car x (1 - d) + car x mod x d within 2
 * LSB). Breaks: >> 14 in osc_ringSample(); the depth taken at i instead of
 * i + 1; the step ignored; (1 - d) in place of d.
 */
static void test_ring(void)
{
    static const uint8_t waves[] = { SINE, TRI, SAW, REC, NOISE };
    static const float amts[] = { 0.0f, 1.0f / 127.0f, 0.5f, 126.0f / 127.0f, 1.0f };
    static const uint32_t phases[] = { 0x00000000u, 0x7fff1234u, 0xfffff000u };
    static const uint32_t incs[] = { 0x00800000u, 0x07000000u, 0x30000000u };

    fill_random_tables(0x5eed085u);
    for (unsigned w = 0u; w < sizeof(waves); ++w)
     for (unsigned a0 = 0u; a0 < 5u; ++a0)
      for (unsigned a1 = 0u; a1 < 5u; ++a1)
       for (unsigned p = 0u; p < 3u; ++p) {
        OscInfo ref = make_osc(waves[w], 3u, phases[p], incs[p]);
        OscInfo dut = ref;
        int16_t mod[N], car[N], out[N];
        const int32_t d0 = osc_ringDepthQ15(amts[a0]);
        const int32_t d1 = osc_ringDepthQ15(amts[a1]);
        const int32_t step = (d1 - d0) / (int32_t)N;
        uint32_t rng;

        for (unsigned i = 0u; i < N; ++i)
            mod[i] = (int16_t)(golden_rand(&host_rng) >> 16);
        mod[0] = -32768;
        mod[1] = 32767;
        rng = host_rng;
        calcNextOscSampleBlock(&ref, car, N, 1.0f);
        host_rng = rng;
        calcNextOscSampleRingBlock(&dut, mod, out, N, d0, step);
        for (unsigned i = 0u; i < N; ++i) {
            const int32_t d = d0 + (int32_t)(i + 1u) * step;
            const double law = (double)car[i] * (1.0 - d / 32768.0) +
                               (double)car[i] * (double)mod[i] * d / (32768.0 * 32768.0);
            const double sat = law > 32767.0 ? 32767.0 : (law < -32768.0 ? -32768.0 : law);

            if (out[i] != ring_ref(car[i], mod[i], d))
                fail(step ? "R2 ramped ring law" : "R1 ring law", w, a0 * 5u + a1, i);
            if (fabs((double)out[i] - sat) > 2.0)
                fail("R3 integer law vs float law", w, a0 * 5u + a1, i);
            if (d0 == 0 && d1 == 0 && out[i] != car[i])
                fail("R2 depth 0 is the carrier", w, p, i);
        }
        if (dut.phase != ref.phase || dut.output != ref.output)
            fail("R1 oscillator state", w, a0 * 5u + a1, p);
       }
}

/* ============================================================== sync -- */
/* S1 and S6. Break: the pull applied regardless of depth (or of NONE). */
static void test_sync_depth0_and_unsynced(void)
{
    static const uint8_t waves[] = { SINE, TRI, SAW, REC, NOISE };
    static const uint32_t clockIncs[] = { 0x01000000u, 0x30000000u, 0xf0000000u };

    for (unsigned w = 0u; w < sizeof(waves); ++w)
     for (unsigned c = 0u; c < 3u; ++c)
      for (unsigned hard = 0u; hard < 2u; ++hard) {
        const int synced = waves[w] != NOISE;
        uint32_t over[N];
        unsigned resets = 0u;
        int16_t ref_out[N], out[N];
        OscInfo ref = make_osc(waves[w], 3u, 0x12345678u, 0x02000000u);
        OscInfo dut = ref;
        uint32_t rng;

        if (hard && synced)
            continue;              /* depth 1 is S2's job for synced waves */
        (void)osc_buildSyncList(0xfff00000u, clockIncs[c], over, N);
        for (unsigned i = 0u; i < N; ++i)
            resets += (unsigned)(over[i] != OSC_SYNC_NONE);
        if (resets == 0u)
            fail("S1 setup: no resets in list", w, c, 0u);
        rng = host_rng;
        calcNextOscSampleBlock(&ref, ref_out, N, 1.0f);
        host_rng = rng;
        calcNextOscSampleSyncBlock(&dut, over, clockIncs[c], hard ? 0x40000000 : 0, out, N);
        for (unsigned i = 0u; i < N; ++i)
            if (out[i] != ref_out[i])
                fail(hard ? "S6 unsynced slave differs" : "S1 depth 0 differs", w, c, i);
        if (dut.phase != ref.phase)
            fail("S1/S6 phase differs", w, c, hard);
      }
}

/* S2. Break: reset applied before sample i; ratio inverted. */
static void test_sync_hard(void)
{
    static const uint8_t waves[] = { SINE, TRI, SAW, REC };
    static const unsigned ks[] = { 0u, 5u, 31u };
    const uint32_t clockInc = 0x20000000u;
    const uint32_t over_k = 0x0abcdef0u;

    for (unsigned w = 0u; w < sizeof(waves); ++w)
     for (unsigned kk = 0u; kk < 3u; ++kk) {
        const unsigned k = ks[kk];
        const uint32_t slaveInc = 0x03000000u;
        const uint32_t ratio = osc_syncRatioQ16(slaveInc, clockInc);
        const uint32_t target = (uint32_t)(((uint64_t)over_k * ratio) >> 16);
        uint32_t over[N];
        int16_t ref_out[N], out[N];
        OscInfo dut = make_osc(waves[w], 3u, 0x40000000u, slaveInc);
        OscInfo ref = dut;

        for (unsigned i = 0u; i < N; ++i)
            over[i] = OSC_SYNC_NONE;
        over[k] = over_k;
        calcNextOscSampleSyncBlock(&dut, over, clockInc, 0x40000000, out, N);
        calcNextOscSampleBlock(&ref, ref_out, (uint8_t)(k + 1u), 1.0f);
        ref.phase = target;
        if (k + 1u < N)
            calcNextOscSampleBlock(&ref, ref_out + k + 1u, (uint8_t)(N - k - 1u), 1.0f);
        for (unsigned i = 0u; i < N; ++i)
            if (out[i] != ref_out[i])
                fail("S2 hard reset sample", w, k, i);
        if (dut.phase != ref.phase)
            fail("S2 hard reset phase", w, k, 0u);
     }
}

/* S3. Break: unsigned (long-way) difference; NONE not honoured. */
static void test_pull(void)
{
    if (osc_syncPull(0x12345678u, OSC_SYNC_NONE, 65536u, 0x40000000) != 0x12345678u)
        fail("S3 NONE passes", 0u, 0u, 0u);
    if (osc_syncPull(0x100u, 0xffffff00u, 65536u, 0x20000000) != 0u)
        fail("S3 short way round", 0u, 0u, 0u);
    if (osc_syncPull(0x80000000u, 0x00012345u, 3u << 16, 0x40000000) != 0x000369cfu)
        fail("S3 depth 1 = target", 0u, 0u, 0u);
    if (osc_syncPull(0u, 0x400u, 65536u, 0x10000000) != 0x100u)
        fail("S3 depth 0.25", 0u, 0u, 0u);
    if (osc_syncPull(0x55555555u, 0x400u, 65536u, 0) != 0x55555555u)
        fail("S3 depth 0", 0u, 0u, 0u);
}

/* S4. Break: carry test inverted; overshoot not the wrapped value. */
static void test_builder(void)
{
    static const uint32_t incs[] = { 0u, 1u, 0x00010000u, 0x12345678u, 0x80000000u, 0xffffffffu };
    static const uint32_t starts[] = { 0u, 0x7fffffffu, 0xfffffff0u };

    for (unsigned a = 0u; a < 6u; ++a)
     for (unsigned b = 0u; b < 3u; ++b) {
        uint32_t over[N];
        uint32_t c = starts[b];
        const uint32_t end = osc_buildSyncList(starts[b], incs[a], over, N);

        for (unsigned i = 0u; i < N; ++i) {
            const uint64_t n = (uint64_t)c + incs[a];
            const uint32_t want = (n >> 32) ? (uint32_t)n : OSC_SYNC_NONE;

            if (over[i] != want)
                fail("S4 list entry", a, b, i);
            if ((n >> 32) && (uint32_t)n >= incs[a])
                fail("S4 overshoot >= increment", a, b, i);
            c = (uint32_t)n;
        }
        if (end != c)
            fail("S4 end clock", a, b, 0u);
     }
}

/* S5. Break: sample << 10 scaling missing; a clamp missing. */
static void test_clock(void)
{
    static const float freqs[] = { 55.0f, 440.0f, 3000.0f };
    OscInfo m = make_osc(TRI, 3u, 0u, 0x01234567u);

    if (osc_syncClockInc(&m) != 0x01234567u) fail("S5 table clock", 0u, 0u, 0u);
    m.waveform = NOISE;
    if (osc_syncClockInc(&m) != 0x01234567u) fail("S5 noise clock", 0u, 0u, 0u);

    /* S087: a modulator bound to a user sample runs Q19.12 (<< 10). */
    m = make_osc(OSC_SAMPLE_START, 3u, 0u, 0x00001000u);
    m.oscType = OSC_TYPE_MODLIST;
    m.sampleCacheLooped = OSC_BIND_SMP;
    if (osc_syncClockInc(&m) != 0x00400000u) fail("S5 sample << 10", 0u, 0u, 0u);
    m.sampleCacheLooped = OSC_BIND_SLP;
    m.phaseInc = 0x09000000u;
    if (osc_syncClockInc(&m) != 0xfffffc00u) fail("S5 sample clamp", 0u, 0u, 0u);
    m.sampleCacheLooped = OSC_BIND_WTB16;
    if (osc_syncClockInc(&m) != 0x09000000u) fail("S5 wavetable is a cycle clock", 0u, 0u, 0u);

    for (unsigned f = 0u; f < 3u; ++f) {
        OscInfo tri = make_osc(TRI, 3u, 0u, freq2PhaseIncr1024(freqs[f]));
        OscInfo sample = make_osc(OSC_SAMPLE_START, 3u, 0u,
                                  (uint32_t)((freqs[f] * 4194304.0f) / REAL_FS));
        sample.oscType = OSC_TYPE_MODLIST;
        sample.sampleCacheLooped = OSC_BIND_SMP;
        const uint32_t a = osc_syncClockInc(&tri);
        const uint32_t b = osc_syncClockInc(&sample);
        uint32_t ca = 0u, cb = 0u, over[N];
        unsigned ra = 0u, rb = 0u;

        /* The user sample's Q19.12 rate has 1,024 clock units per integer
         * step after << 10; allow one such quantization step. */
        if ((a > b ? a - b : b - a) > 1024u)
            fail("S5 equal clock at equal frequency", f, a, b);
        for (unsigned blk = 0u; blk < 2000u; ++blk) {
            ca = osc_buildSyncList(ca, a, over, N);
            for (unsigned i = 0u; i < N; ++i) ra += (unsigned)(over[i] != OSC_SYNC_NONE);
            cb = osc_buildSyncList(cb, b, over, N);
            for (unsigned i = 0u; i < N; ++i) rb += (unsigned)(over[i] != OSC_SYNC_NONE);
        }
        if ((ra > rb ? ra - rb : rb - ra) > 1u)
            fail("S5 equal reset rate", f, ra, rb);
    }
}

/* M1. Break: Q31 instead of Q30; K unclamped; ratio unclamped. */
static void test_maps(void)
{
    if (osc_syncDepthQ30(0.0f) != 0) fail("M1 depth 0", 0u, 0u, 0u);
    if (osc_syncDepthQ30(1.0f) != 0x40000000) fail("M1 depth 1", 0u, 0u, 0u);
    if (osc_syncDepthQ30(0.5f) != 0x20000000) fail("M1 depth 0.5", 0u, 0u, 0u);
    if (osc_syncDepthQ30(0.25f) != 0x10000000) fail("M1 depth 0.25", 0u, 0u, 0u);
    if (osc_syncDepthQ30(-1.0f) != 0) fail("M1 depth < 0", 0u, 0u, 0u);
    if (osc_syncDepthQ30(2.0f) != 0x40000000) fail("M1 depth > 1", 0u, 0u, 0u);
    if (osc_syncDepthQ30(NAN) != 0) fail("M1 depth NaN", 0u, 0u, 0u);
    if (osc_ringDepthQ15(0.0f) != 0) fail("M1 ring depth at 0", 0u, 0u, 0u);
    if (osc_ringDepthQ15(1.0f) != 32768) fail("M1 ring depth at 1", 0u, 0u, 0u);
    if (osc_ringDepthQ15(0.5f) != 16384) fail("M1 ring depth at 0.5", 0u, 0u, 0u);
    if (osc_ringDepthQ15(0.25f) != 8192) fail("M1 ring depth at 0.25", 0u, 0u, 0u);
    if (osc_ringDepthQ15(-1.0f) != 0) fail("M1 ring depth < 0", 0u, 0u, 0u);
    if (osc_ringDepthQ15(2.0f) != 32768) fail("M1 ring depth > 1", 0u, 0u, 0u);
    if (osc_ringDepthQ15(NAN) != 0) fail("M1 ring depth NaN", 0u, 0u, 0u);
    if (osc_syncRatioQ16(100u, 0u) != 0u) fail("M1 ratio clock 0", 0u, 0u, 0u);
    if (osc_syncRatioQ16(0x01000000u, 0x01000000u) != 65536u) fail("M1 ratio 1", 0u, 0u, 0u);
    if (osc_syncRatioQ16(0xffffffffu, 1u) != 4294967040u) fail("M1 ratio clamp", 0u, 0u, 0u);
}

static void run_sync(void)
{
    fill_random_tables(0x5eed085u);
    test_sync_depth0_and_unsynced();
    test_sync_hard();
    test_pull();
    test_builder();
    test_clock();
    test_maps();
}

/* ============================================================= stock -- */
static int same_buf(const int16_t *a, const int16_t *b)
{
    return memcmp(a, b, N * sizeof(int16_t)) == 0;
}

static void random_mod(int16_t *m, uint32_t *s)
{
    for (unsigned i = 0u; i < N; ++i)
        m[i] = (int16_t)(golden_rand(s) >> 16);
}

/* D4: the waveform partitions, 0..15, wav type: the table waves are
** Tri/Saw/Rec, user entries start at 5 (S094 P1 S2). Break: a table wave given
** the sample clock; osc_isTableWave() missing a wave. */
static void d4_partitions(void)
{
    if (OSC_SAMPLE_START != 5) fail("D4 OSC_SAMPLE_START", OSC_SAMPLE_START, 5u, 0u);
    if (OSC_STOCK_LAST != NOISE) fail("D4 OSC_STOCK_LAST", OSC_STOCK_LAST, NOISE, 0u);
    for (uint8_t wv = 0u; wv < 16u; ++wv) {
        const int table = wv == TRI || wv == SAW || wv == REC;
        OscInfo m = make_osc(wv, 0u, 0u, 0x00123456u);
        const uint32_t want = 0x00123456u;

        if (osc_isTableWave(wv) != table) fail("D4 osc_isTableWave", wv, osc_isTableWave(wv), (unsigned)table);
        if (osc_syncClockInc(&m) != want) fail("D4 osc_syncClockInc", wv, osc_syncClockInc(&m), want);
    }
}

static void run_stock(void)
{
    fill_random_tables(0x5eed086u);
    d4_partitions();
}

/* =============================================================== pos -- */
/* The table each table wave renders from (as the dispatchers pass it). */
static int16_t (*wave_table(uint8_t waveform))[1024]
{
    switch (waveform) {
    case TRI: return triTable;
    case SAW: return sawTable;
    case REC: return recTable;
    default:  return 0;
    }
}

/* Render one block with the plain loop of a phase wave, unbent. */
static void render(OscInfo *osc, int16_t *buf)
{
    if (osc->waveform == SINE)
        calcSineBlock(osc, buf, N, 1.0f);
    else
        calcWavetableOscBlock(osc, (const int16_t (*)[1024])wave_table(osc->waveform), buf, N, 1.0f);
}

/* Render one block the way the engines do: apply, render, restore. */
static void render_bent(OscInfo *osc, int16_t *buf)
{
    osc_positionBendApply(osc, 1u);
    render(osc, buf);
    osc_positionBendRestore(osc);
}

/* Independent per-sample readers (the loops' read law, written here). */
static int16_t expected_sample(uint8_t waveform, uint32_t phase)
{
    if (waveform == SINE) {
        const uint32_t itg = phase >> 22;
        int16_t out = sine_table[itg];
        const float frac = (phase & 0x003FFFFFu) * 2.384185791015625e-07f;
        out += frac * (sine_table[itg + 1u] - out);
        return out;
    }
    {
        int16_t (*t)[1024] = wave_table(waveform);
        const uint32_t itg = phase >> 22;
        const uint32_t next = (itg + 1u) & 0x3FFu;
        int16_t out = t[3][itg];
        const float frac = (phase & 0x003FFFFFu) * 2.384185791015625e-07f;
        out += frac * (t[3][next] - out);
        return out;
    }
}

static const uint8_t phase_waves[] = { SINE, TRI, SAW, REC };

/* P1: trigger offset against an independent truth table. Break: pos << 24;
** a wave dropped from osc_positionIsPhase(); the & 127 mask removed. */
static void test_trigger(void)
{
    static const unsigned positions[] = { 0u, 1u, 64u, 127u, 128u, 255u };

    for (uint8_t w = 0u; w < 16u; ++w) {
        const int phase_wave = (w == SINE || w == TRI || w == SAW || w == REC);
        for (unsigned i = 0u; i < sizeof(positions) / sizeof(positions[0]); ++i) {
            const unsigned p = positions[i];
            OscInfo osc = make_osc(w, 3u, 0x12345678u, 0u);
            osc.position = (uint8_t)p;
            const uint32_t got = osc_positionTrigger(&osc);
            const uint32_t want = phase_wave ? ((uint32_t)(p & 127u) << 25) : 0u;
            if (got != want || osc.positionApplied != (uint8_t)(p & 127u))
                fail("P1 trigger", w, p, got != want);
        }
    }
}

/* P2: a held pos renders bit-identically to no helpers. Break: a bend from
** a stale positionBendStep; phaseInc not restored. */
static void test_identity(void)
{
    int16_t a[N], b[N];
    uint32_t state = 0x0860b2u;

    for (unsigned w = 0u; w < sizeof(phase_waves); ++w)
        for (unsigned r = 0u; r < 16u; ++r) {
            const uint8_t pos = (uint8_t)(state >> 25);
            const uint32_t start = state * 2654435761u;
            const uint32_t inc = (state >> 6) | 1u;
            state = state * 1664525u + 1013904223u;

            OscInfo bent = make_osc(phase_waves[w], 3u, start, inc);
            bent.position = pos;
            bent.phase += osc_positionTrigger(&bent);
            OscInfo plain = make_osc(phase_waves[w], 3u, start + ((uint32_t)pos << 25), inc);
            for (unsigned blk = 0u; blk < 8u; ++blk) {
                render_bent(&bent, a);
                render(&plain, b);
                if (memcmp(a, b, sizeof(a)) != 0 || bent.phase != plain.phase ||
                    bent.phaseInc != inc || bent.positionBendStep != 0)
                    fail("P2 identity", phase_waves[w], r, blk);
            }
        }
}

/* P3: no drift over 4,096 random blocks, every phase wave. Break: wrong
** OSC_POS_BEND_PER_STEP; restore missing; positionApplied not advanced. */
static void test_no_drift(uint8_t waveform)
{
    OscInfo osc = make_osc(waveform, 3u, 0x13572468u, 0x00123456u);
    uint32_t freePhase = osc.phase;
    const uint32_t freeInc = osc.phaseInc;
    uint32_t state = 0x0860a3u + waveform;
    int16_t buf[N];

    for (unsigned block = 0u; block < 4096u; ++block) {
        osc.position = (uint8_t)(state >> 24);
        state = state * 1664525u + 1013904223u;
        render_bent(&osc, buf);
        freePhase += freeInc * N;
        if (osc.phase != freePhase + ((uint32_t)osc.positionApplied << 25) ||
            osc.phaseInc != freeInc || osc.positionBendStep != 0)
            fail("P3 no drift", waveform, block, osc.positionApplied);
    }
}

/* P4: circular difference, stored step and phaseInc change. Break: linear
** difference; positionApplied not advanced; cap ignored (cap build). */
static void test_delta(void)
{
    const struct { uint8_t from, to; int32_t delta; } cases[] = {
        { 127u, 0u, 1 }, { 0u, 127u, -1 }, { 0u, 64u, -64 },
        { 64u, 0u, -64 }, { 4u, 12u, 8 }, { 100u, 20u, 48 }
    };

    for (unsigned i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        OscInfo osc = make_osc(SINE, 3u, 0u, 0x00100000u);
        int32_t expected = cases[i].delta;

        if (expected > OSC_POS_BEND_CAP)
            expected = OSC_POS_BEND_CAP;
        if (expected < -OSC_POS_BEND_CAP)
            expected = -OSC_POS_BEND_CAP;
        osc.positionApplied = cases[i].from;
        osc.position = cases[i].to;
        osc_positionBendApply(&osc, 1u);
        if (osc.positionBendStep != (int8_t)expected ||
            osc.phaseInc != 0x00100000u + (uint32_t)(expected * (int32_t)OSC_POS_BEND_PER_STEP) ||
            osc.positionApplied != (uint8_t)((cases[i].from + expected) & 127))
            fail("P4 circular", cases[i].from, cases[i].to, i);
        osc_positionBendRestore(&osc);
        if (osc.phaseInc != 0x00100000u || osc.positionBendStep != 0)
            fail("P4 restore", cases[i].from, cases[i].to, i);
    }
}

/* P5: continuity inside a bent block, every phase wave. Break: the bend
** applied as a phase jump; a wrong step constant. */
static void test_continuity(void)
{
    int16_t actual[N];
    const uint32_t phase = 0x31415926u;
    const uint32_t inc = 0x01234567u;

    for (unsigned w = 0u; w < sizeof(phase_waves); ++w) {
        OscInfo osc = make_osc(phase_waves[w], 3u, phase, inc);
        osc.position = 5u;
        osc_positionBendApply(&osc, 1u);
        const uint32_t bentInc = inc + (uint32_t)(5 * (int32_t)OSC_POS_BEND_PER_STEP);
        render(&osc, actual);
        osc_positionBendRestore(&osc);
        for (unsigned i = 0u; i < N; ++i)
            if (actual[i] != expected_sample(phase_waves[w], phase + bentInc * i))
                fail("P5 continuity", phase_waves[w], i, (uint16_t)actual[i]);
        if (osc.phase != phase + inc * N + (5u << 25))
            fail("P5 lands on the offset", phase_waves[w], 0u, 0u);
    }
}

/* P6: non-phase waves (wav type) consume the delta without bending. */
static void test_nonphase(void)
{
    const uint8_t waves[] = { NOISE, OSC_SAMPLE_START };

    for (unsigned i = 0u; i < sizeof(waves); ++i) {
        OscInfo osc = make_osc(waves[i], 3u, 0u, 0x00010000u);
        int32_t expected = -48;

        if (expected < -OSC_POS_BEND_CAP)
            expected = -OSC_POS_BEND_CAP;
        osc.positionApplied = 10u;
        osc.position = 90u;
        osc_positionBendApply(&osc, 1u);
        if (osc.phaseInc != 0x00010000u || osc.positionBendStep != 0 ||
            osc.positionApplied != (uint8_t)((10 + expected) & 127))
            fail("P6 nonphase", waves[i], osc.positionApplied, (unsigned)((10 + expected) & 127));
        osc_positionBendRestore(&osc);
        if (osc.phaseInc != 0x00010000u)
            fail("P6 restore", waves[i], 0u, 0u);
    }
}

/* P7 (cap build): a step of 40 glides in blocks of 8 and lands exactly. */
static void test_cap(void)
{
#ifdef OSC_POS_TEST_CAP
    OscInfo osc = make_osc(SINE, 3u, 0u, 0u);

    osc.position = 40u;
    for (unsigned i = 1u; i <= 5u; ++i) {
        osc_positionBendApply(&osc, 1u);
        if (osc.positionBendStep != OSC_POS_BEND_CAP ||
            osc.positionApplied != (uint8_t)(i * OSC_POS_BEND_CAP))
            fail("P7 cap", i, osc.positionApplied, (unsigned)osc.positionBendStep);
        osc_positionBendRestore(&osc);
    }
    osc_positionBendApply(&osc, 1u);
    if (osc.positionBendStep != 0 || osc.positionApplied != 40u)
        fail("P7 cap lands", osc.positionApplied, 40u, 0u);
    osc_positionBendRestore(&osc);
#endif
}

/* P8: consume only (Drum snc passes bend = 0). Break: the bend argument
** ignored. */
static void test_consume_only(void)
{
    for (unsigned w = 0u; w < sizeof(phase_waves); ++w) {
        OscInfo osc = make_osc(phase_waves[w], 3u, 0u, 0x00200000u);

        osc.positionApplied = 3u;
        osc.position = 7u;
        osc_positionBendApply(&osc, 0u);
        if (osc.phaseInc != 0x00200000u || osc.positionBendStep != 0 ||
            osc.positionApplied != 7u)
            fail("P8 consume only", phase_waves[w], osc.positionApplied, 0u);
        osc_positionBendRestore(&osc);
    }
}

static void run_pos(void)
{
    fill_shape_tables();
    test_trigger();
    test_identity();
    for (unsigned w = 0u; w < sizeof(phase_waves); ++w)
        test_no_drift(phase_waves[w]);
    test_delta();
    test_continuity();
    test_nonphase();
    test_cap();
    test_consume_only();
}

/* ============================================================== type -- */
/* T1/T2. Break: the clamp removed; the early return for an unchanged type
** removed; positionApplied or freqCacheValid not reset. */
static void run_type(void)
{
    OscInfo a;
    OscInfo before;

    catalogue_host_reset();
    sampleMemory_refresh();

    memset(&a, 0, sizeof(a));
    a.oscType = OSC_TYPE_MODLIST;
    a.waveform = 7u;
    a.position = 40u;
    a.positionApplied = 12u;
    a.freqCacheValid = 1u;
    before = a;
    osc_setType(&a, 200u);
    expect(a.oscType == OSC_TYPE_SELECTABLE - 1u, "T1 clamps to SELECTABLE-1");
    expect(memcmp(&a, &before, sizeof(a)) != 0, "T1 a real change is applied");
    before = a;
    osc_setType(&a, OSC_TYPE_SELECTABLE - 1u);
    expect(memcmp(&a, &before, sizeof(a)) == 0, "T1 unchanged type is a no-op");

    memset(&a, 0, sizeof(a));
    a.oscType = OSC_TYPE_SMP;
    a.waveform = 9u;
    a.position = 77u;
    a.positionApplied = 3u;
    a.freqCacheValid = 1u;
    a.phase = 1234u;
    osc_setType(&a, OSC_TYPE_WAV);
    expect(a.positionApplied == a.position, "T2 positionApplied re-anchored");
    expect(a.freqCacheValid == 0u, "T2 freq cache invalidated");
    expect(a.waveform <= OSC_STOCK_LAST, "T2 waveform clamped to the stock list");
}

/* ============================================================ sample -- */
static void install_sample(const int16_t *data, uint32_t frames,
                           uint32_t loop_start, uint32_t loop_end,
                           uint8_t has_loop)
{
    const sample_install_fmt_t fmt = { 1u, 1u, 44100u, 2u, 16u, 16u };

    catalogue_host_reset();
    sampleInstall_begin();
    (void)sampleInstall_beginSample("s01     ", frames, &fmt);
    (void)sampleInstall_writeFrames((const uint8_t *)data, frames);
    (void)sampleInstall_finishSample(loop_start, loop_end, has_loop);
    (void)sampleInstall_commit();
    sampleMemory_refresh();
}

static void bind_typed(OscInfo *o, uint8_t type, uint8_t wave, uint32_t inc)
{
    memset(o, 0, sizeof(*o));
    o->oscType = type;
    o->waveform = wave;
    o->freq = 440.0f;
    o->pitchMod = 1.0f;
    o->modNodeValue = 1.0f;
    osc_userBind(o);
    o->phaseInc = inc;
    o->positionApplied = o->position;
}

static void run_sample(void)
{
    /* Peak 32767 keeps the installer's gain code at 0, so the reads are exact. */
    static const int16_t data[4] = { 0, 8192, 16384, 32767 };
    int16_t buf[8];
    OscInfo o;
    uint32_t before;

    g_claim = 0u;
    install_sample(data, 4u, 0u, 4u, 0u);

    /* L1: smp plays the item, then the pad. */
    bind_typed(&o, OSC_TYPE_SMP, 0u, 4096u);
    o.phase = 0u;
    osc_renderTyped(&o, buf, 8u, 1.0f);
    expect(buf[0] == 0 && buf[1] == 8192 && buf[2] == 16384 &&
           buf[3] == 32767, "L1 the four points");
    expect(buf[4] == 0 && buf[5] == 0 && buf[6] == 0 && buf[7] == 0,
           "L1 the pad holds 0");

    /* L2: slp seam to loop_start, never 0. */
    install_sample(data, 4u, 1u, 3u, 1u);
    bind_typed(&o, OSC_TYPE_SLP, 0u, 4096u);
    o.phase = (2u << OSC_SAMPLE_PHASE_SHIFT) + 2048u;
    osc_renderTyped(&o, buf, 1u, 1.0f);
    expect(buf[0] == 12288, "L2 the seam interpolates 16384 -> 8192");

    /* L3: a start past the loop end clamps to loop_start. */
    o.position = 127u;
    o.phase = osc_typedTriggerPhase(&o);
    expect((o.phase >> OSC_SAMPLE_PHASE_SHIFT) == 1u,
           "L3 slp start clamps to loop_start");

    /* L4 (S087 P1, F5): a backward glide inside the loop is a forward wrap. */
    {
        static int16_t glide[100];
        const uint32_t start = 50u << OSC_SAMPLE_PHASE_SHIFT;

        for (uint32_t i = 0u; i < 100u; i++)
            glide[i] = (int16_t)(i * 300);
        glide[99] = 32767;   /* peak keeps the gain code at 0 */
        install_sample(glide, 100u, 0u, 100u, 1u);
        bind_typed(&o, OSC_TYPE_SLP, 0u, 10u);
        o.phase = start;
        o.position = 64u;
        o.positionApplied = 65u;
        osc_typedPositionApply(&o, 1u);
        expect(o.positionBendStep == -1, "L4 a backward step");
        osc_renderTyped(&o, buf, 1u, 1.0f);
        expect(o.phase == start - 90u, "L4 the block moves back by 90");
    }

    /* L6 (S087 P1, F6): slp FM reads from loop_start, not the file start. */
    {
        static int16_t loopData[100];
        int16_t mod[1] = { 0 };

        for (uint32_t i = 0u; i < 100u; i++)
            loopData[i] = (int16_t)(i * 300);
        loopData[99] = 32767;
        install_sample(loopData, 100u, 40u, 60u, 1u);
        bind_typed(&o, OSC_TYPE_SLP, 0u, 4096u);
        o.fmMod = 0.0f;
        o.phase = 50u << OSC_SAMPLE_PHASE_SHIFT;
        osc_renderTypedFm(&o, mod, buf, 1u, 1.0f);
        expect(buf[0] == 15000, "L6 slp FM reads inside the loop");
        o.phase = 10u << OSC_SAMPLE_PHASE_SHIFT;
        osc_renderTypedFm(&o, mod, buf, 1u, 1.0f);
        expect(buf[0] == 3000, "L6 slp FM lead-in is not frozen");
    }

    /* The L4/L6 blocks replaced the item; restore the 4-point sample. */
    install_sample(data, 4u, 0u, 4u, 0u);

    /* L8: the pos start for 0/64/127. */
    bind_typed(&o, OSC_TYPE_SMP, 0u, 4096u);
    o.position = 0u;
    expect(osc_typedTriggerPhase(&o) == 0u, "L8 pos 0 starts at 0");
    o.position = 64u;
    expect((osc_typedTriggerPhase(&o) >> OSC_SAMPLE_PHASE_SHIFT) == 2u,
           "L8 pos 64 starts at point 2");
    o.position = 127u;
    expect((osc_typedTriggerPhase(&o) >> OSC_SAMPLE_PHASE_SHIFT) == 3u,
           "L8 pos 127 starts at point 3");

    /* L9: linear bend of one step = frames; L11: restore is exact. */
    bind_typed(&o, OSC_TYPE_SMP, 0u, 4096u);
    o.position = 0u;
    o.positionApplied = 0u;
    o.position = 1u;
    before = o.phaseInc;
    osc_typedPositionApply(&o, 1u);
    expect(o.positionBendStep == 1, "L9 one step");
    expect(o.phaseInc == before + 4u, "L9 inc moves by step x frames");
    osc_typedPositionRestore(&o);
    expect(o.phaseInc == before, "L11 restore is exact");

    /* L10: a finished smp is not revived. */
    o.phase = 4u << OSC_SAMPLE_PHASE_SHIFT;
    o.position = 10u;
    osc_typedPositionApply(&o, 1u);
    expect(o.positionBendStep == 0, "L10 no bend after the end");

    /* L12: modulator list mapping. */
    bind_typed(&o, OSC_TYPE_MODLIST, 9u, 4096u);
    expect(o.sampleCacheLooped == OSC_BIND_SLP && o.sampleCacheIndex == 0u,
           "L12 8+S maps to l0");

    /* L13: typ switch clamps wav and re-anchors. */
    memset(&o, 0, sizeof(o));
    o.oscType = OSC_TYPE_WAV;
    o.waveform = 7u;
    o.position = 64u;
    osc_setType(&o, OSC_TYPE_SMP);
    expect(o.oscType == OSC_TYPE_SMP && o.waveform <= 0u,
           "L13 wav clamps to the sample list");
    expect(o.positionApplied == o.position, "L13 pos re-anchored");
}

/* =============================================================== wtb -- */
/* S093 P8: the install's frame buffer (the firmware borrows the name cache) */
static int16_t g_frameBuf[WAVETABLE_FRAME_MAX];

static void install_table(uint16_t len, const int16_t *f0, const int16_t *f1)
{
    /* S093 P8: 16-bit sources; the table is stored as 1,024-point rows */
    const sample_install_fmt_t fmt = { 1u, 1u, 44100u, 2u, 16u, 16u };

    catalogue_host_reset();
    sampleInstall_begin();
    (void)sampleInstall_beginWavetable("wt      ", len, 2u, &fmt);
    (void)sampleInstall_writeFrame((const uint8_t *)f0, len, g_frameBuf);
    (void)sampleInstall_writeFrame((const uint8_t *)f1, len, g_frameBuf);
    (void)sampleInstall_finishWavetable();
    (void)sampleInstall_commit();
    sampleMemory_refresh();
}

static void bind_wtb(OscInfo *o, uint8_t wave)
{
    memset(o, 0, sizeof(*o));
    o->oscType = OSC_TYPE_WTB;
    o->waveform = wave;
    o->freq = 440.0f;
    o->pitchMod = 1.0f;
    o->modNodeValue = 1.0f;
    osc_userBind(o);
}

static void run_wtb(void)
{
    static int16_t f0[16];
    static int16_t f1[16];
    static int16_t row[1024];
    int16_t buf[2];
    OscInfo o;
    uint32_t s = 0x5093u;

    for (uint8_t i = 0u; i < 16u; i++) {
        f0[i] = (int16_t)(i * 1000);
        f1[i] = (int16_t)(30000 - i * 1000);
    }
    for (uint32_t i = 0u; i < 1024u; i++)
        row[i] = (int16_t)(golden_rand(&s) >> 16);
    install_table(16u, f0, f1);

    /* W1 (S093 P8): the fixed 1,024-point read equals the any-length
     * read at len 1,024 bit for bit (index (ph x 1,024) >> 32, fraction its
     * low word / 2^32), at 100,000 phases */
    for (uint32_t k = 0u; k < 100000u; k++) {
        const uint32_t ph = golden_rand(&s);
        const uint64_t m = (uint64_t)ph * 1024u;
        const uint32_t idx = (uint32_t)(m >> 32);
        const uint32_t n = (idx + 1u == 1024u) ? 0u : idx + 1u;
        const float fr = (float)(uint32_t)m * (1.0f / 4294967296.0f);
        const float want = (float)row[idx] + fr * (float)(row[n] - row[idx]);

        if (osc_wtbRead((const uint8_t *)row, ph) != want) {
            expect(0, "W1 the 1,024-point read is the any-length read");
            break;
        }
    }
    /* W2: the last point, and the wrap to point 0 */
    expect(osc_wtbRead((const uint8_t *)row, 1023u << 22) == (float)row[1023],
           "W2 the last point");
    expect(osc_wtbRead((const uint8_t *)row, (1023u << 22) + (1u << 21)) ==
           (float)row[1023] + 0.5f * (float)(row[0] - row[1023]),
           "W2 the wrap interpolates to point 0");

    /* W3 (S093 P8, D10): an 8-bit table is refused, before and at begin */
    {
        uint8_t fmt8[16] = { 1u, 0u, 1u, 0u, 0x44u, 0xACu, 0u, 0u,
                             0x44u, 0xACu, 0u, 0u, 1u, 0u, 8u, 0u };
        const sample_install_fmt_t f8 = { 1u, 1u, 44100u, 1u, 8u, 16u };
        sample_install_fmt_t out;

        expect(!sampleInstall_acceptFormat(fmt8, 16u, SAMPLE_INSTALL_KIND_WAVETABLE, &out),
               "W3 an 8-bit wavetable format is refused");
        catalogue_host_reset();
        sampleInstall_begin();
        expect(!sampleInstall_beginWavetable("w8      ", 16u, 1u, &f8),
               "W3 an 8-bit table does not open");
    }

    /* W6: no slot -> nearest frame (pos 127 picks frame 1). */
    install_table(16u, f0, f1);
    bind_wtb(&o, 0u);
    g_claim = 0u;
    o.position = 127u;
    o.positionApplied = 127u;
    o.phase = 0u;
    osc_renderTyped(&o, buf, 1u, 1.0f);
    expect(buf[0] == f1[0], "W6 the nearest frame without a slot");

    /* W4: blend ff 0 = frame A, ff 1 = frame B. */
    g_claim = 1u;
    o.position = 0u;
    o.positionApplied = 0u;
    o.positionBendStep = 0;
    o.phase = 0u;
    osc_renderTyped(&o, buf, 1u, 1.0f);
    expect(buf[0] == f0[0], "W4 ff 0 is frame A");
    o.position = 127u;
    o.positionApplied = 127u;
    o.positionBendStep = 0;
    o.phase = 0u;
    osc_renderTyped(&o, buf, 1u, 1.0f);
    expect(buf[0] == f1[0], "W4 ff 1 is frame B");

    /* W5: the pos ramp cap is one frame pair. */
    o.positionApplied = 0u;
    o.position = 127u;
    osc_typedPositionApply(&o, 1u);
    expect(o.positionBendStep == 127, "W5 a 2-frame table allows 127");

    /* W7 (S087 P1, F8): a held pos halfway between frames mixes them. */
    g_claim = 1u;
    o.position = 64u;
    o.positionApplied = 64u;
    o.positionBendStep = 0;
    o.phase = 0u;
    osc_renderTyped(&o, buf, 1u, 1.0f);
    expect(buf[0] > (int16_t)((f0[0] + f1[0]) / 3) &&
           buf[0] < (int16_t)(2 * (f0[0] + f1[0]) / 3),
           "W7 a held pos between frames blends");

    /* W8: a modulator w entry plays frame 0 (8 + 2S with S = 0). */
    o.oscType = OSC_TYPE_MODLIST;
    o.waveform = 8u;
    o.position = 127u;
    o.positionApplied = 127u;
    o.phase = 0u;
    osc_userBind(&o);
    expect(o.sampleCacheLooped == OSC_BIND_WTB16, "W8 the w entry binds");
    osc_renderUserList(&o, buf, 1u, 1.0f);
    expect(buf[0] == f0[0], "W8 a modulator w entry plays frame 0");
    g_claim = 0u;
}

/*
 * itp old-carrier crossfade helper (S088 P0 §3 Layer 3c).
 *
 * What:       exercises oscSection_renderOldCarrier() directly:
 *               I1 the snapshot renders exactly the plain carrier (live ==
 *                  old leaves every sample unchanged) and advances phase by
 *                  the same amount as calcNextOscSampleBlock();
 *               I2 the blend starts at t = 0 (the first sample of a fresh
 *                  fade is the old carrier) and ends weighted toward the
 *                  live block;
 *               I3 the counter counts BLOCKS blocks to inactive;
 *               I4 a wavetable snapshot renders the frozen frame through the
 *                  plain copy with or without an interpolation slot (it never
 *                  claims).
 * Why:        the crossfade is the audible core of itp; these laws pin the
 *             snapshot contract without the full engine. A wrong phase
 *             advance, a blend that ignores the live side, a counter that
 *             never releases the slot, or a wtb path that claims all fail.
 * Inputs:     the real Oscillator.c (host build), the sine table and one
 *             2-frame wavetable.
 * Outputs:    failure lines; the group count.
 * Affiliates: Oscillator.c oscSection_renderOldCarrier(); OscCarrierSnapshot.
 */
static void run_itp(void)
{
    static int16_t expectBuf[OUTPUT_DMA_SIZE];
    static int16_t buf[OUTPUT_DMA_SIZE];
    static int16_t f0[16];
    static int16_t f1[16];
    OscInfo live, ref, w;
    OscCarrierSnapshot snap;
    unsigned i;

    fill_sine();
    memset(&live, 0, sizeof(live));
    live.waveform = SINE;
    live.oscType = OSC_TYPE_WAV;
    live.phase = 0x12345678u;
    live.phaseInc = 0x00100000u;

    ref = live;
    calcNextOscSampleBlock(&ref, expectBuf, OUTPUT_DMA_SIZE, 1.0f);

    memset(&snap, 0, sizeof(snap));
    snap.phase = live.phase;
    snap.phaseInc = live.phaseInc;
    snap.waveform = live.waveform;
    snap.oscType = live.oscType;
    snap.active = 1u;
    snap.counter = OSC_RUN_ITP_FADE_BLOCKS;

    /* I1: live == old -> the block is unchanged; phase advances with ref. */
    memcpy(buf, expectBuf, sizeof(buf));
    oscSection_renderOldCarrier(&snap, buf, OUTPUT_DMA_SIZE);
    /* Float rounding of (1 - t) x old + t x live allows one LSB either way. */
    for (i = 0u; i < OUTPUT_DMA_SIZE; i++) {
        const int diff = (int)buf[i] - (int)expectBuf[i];
        expect(diff >= -1 && diff <= 1,
               "I1 old carrier equals the plain render");
    }
    expect(snap.phase == ref.phase, "I1 the snapshot advances by its own phaseInc");
    expect(snap.counter == (uint8_t)(OSC_RUN_ITP_FADE_BLOCKS - 1u),
           "I1 one block consumed");

    /* I2: a fresh fade starts at t = 0 on its first sample. */
    memset(&snap, 0, sizeof(snap));
    snap.phase = live.phase;
    snap.phaseInc = live.phaseInc;
    snap.waveform = live.waveform;
    snap.oscType = live.oscType;
    snap.active = 1u;
    snap.counter = OSC_RUN_ITP_FADE_BLOCKS;
    for (i = 0u; i < OUTPUT_DMA_SIZE; i++)
        buf[i] = 1000;
    oscSection_renderOldCarrier(&snap, buf, OUTPUT_DMA_SIZE);
    expect(buf[0] == expectBuf[0], "I2 the first sample is the old carrier");
    expect(buf[OUTPUT_DMA_SIZE - 1u] != 1000 &&
           buf[OUTPUT_DMA_SIZE - 1u] != expectBuf[OUTPUT_DMA_SIZE - 1u],
           "I2 later samples are a real blend (neither pure side)");

    /* I3: BLOCKS blocks run to completion and release the snapshot. */
    memset(&snap, 0, sizeof(snap));
    snap.phase = live.phase;
    snap.phaseInc = live.phaseInc;
    snap.waveform = live.waveform;
    snap.oscType = live.oscType;
    snap.active = 1u;
    snap.counter = OSC_RUN_ITP_FADE_BLOCKS;
    for (i = 0u; i < OSC_RUN_ITP_FADE_BLOCKS; i++) {
        for (unsigned k = 0u; k < OUTPUT_DMA_SIZE; k++)
            buf[k] = 0;
        oscSection_renderOldCarrier(&snap, buf, OUTPUT_DMA_SIZE);
    }
    expect(snap.counter == 0u, "I3 the counter reaches zero");
    expect(snap.active == 0u, "I3 the slot is released");

    /* I4: a wavetable snapshot uses the plain copy and never claims. */
    for (i = 0u; i < 16u; i++) {
        f0[i] = (int16_t)(i * 1000);
        f1[i] = (int16_t)(30000 - i * 1000);
    }
    install_table(16u, f0, f1);
    bind_wtb(&w, 0u);
    w.positionApplied = 127u;   /* frozen on frame 1 */
    w.positionBendStep = 0;
    w.phase = 0u;
    memset(&snap, 0, sizeof(snap));
    snap.phase = w.phase;
    snap.phaseInc = w.phaseInc;
    snap.waveform = w.waveform;
    snap.oscType = w.oscType;
    snap.sampleCacheIndex = w.sampleCacheIndex;
    snap.sampleCacheLooped = w.sampleCacheLooped;
    snap.sampleCacheSize = w.sampleCacheSize;
    snap.sampleCacheData = w.sampleCacheData;
    snap.positionApplied = w.positionApplied;
    snap.active = 1u;
    snap.counter = 1u;          /* last block: t near 1, weight on live */
    for (i = 0u; i < OUTPUT_DMA_SIZE; i++)
        buf[i] = 0;
    g_claim = 0u;
    oscSection_renderOldCarrier(&snap, buf, OUTPUT_DMA_SIZE);
    expect(buf[0] > 0, "I4 the frozen frame renders without a slot");
    {
        static int16_t bufB[OUTPUT_DMA_SIZE];
        for (i = 0u; i < OUTPUT_DMA_SIZE; i++)
            bufB[i] = 0;
        snap.phase = w.phase;
        snap.active = 1u;
        snap.counter = 1u;
        g_claim = 1u;
        oscSection_renderOldCarrier(&snap, bufB, OUTPUT_DMA_SIZE);
        for (i = 0u; i < OUTPUT_DMA_SIZE; i++)
            expect(buf[i] == bufB[i], "I4 a slot grant changes nothing");
    }
    g_claim = 0u;
}

/*
 * Drum FM depth-ramp carriers (S089 P3).
 *
 * What:       the ramped typed FM carriers (osc_renderTypedFmRamp() and its
 *             four loops) against the unramped originals they copy:
 *               FR1 S0: with d0 = fmMod and dStep = 0 the ramped render is
 *                   bit-identical to osc_renderTypedFm() - same samples, same
 *                   end phase - for every carrier case (smp; slp in the loop
 *                   and in the lead-in; wtb blend with a slot, wtb without
 *                   a slot (the one-frame fallback);
 *                   no item), several depths (0 .. 3.9), two gains and
 *                   full-scale random modulators;
 *               FR2 the ramp schedule: with d0 != d1, sample i of one ramped
 *                   block equals a one-sample osc_renderTypedFm() at depth
 *                   d_i, where d_0 = d0 and d_(i+1) = d_i + dStep (the float
 *                   accumulation the loops perform), for the same cases
 *                   (wtb with a held pos, so a one-sample plan is the block's
 *                   plan); a ramp down (2.5 x d1 -> d1) and up (0 -> d1).
 *             Break proofs (Makefile oscillator rule): the dispatcher sending
 *             wtb to the one-frame copy must fail FR1; the depth stepped
 *             before its first use (d = d0 + dStep) must fail FR2.
 * Why:        S089 P3 plan §5.1 gate: unarmed blocks are S0 (a host law per
 *             covered carrier), and the armed ramp must start at d0 on
 *             sample 0 and reach d1 on sample N - 1 (the S088 ramp's ends).
 * Inputs:     the real Oscillator.c (host build) over the real catalogue;
 *             g_claim (the modNode_interpClaim() stub).
 * Outputs:    failure lines; the group count.
 * Affiliates: Oscillator.c S089 P3 block; osc_renderTypedFm();
 *             DrumVoice.c fm branch (computes d0/dStep).
 */

/* One FR case: how to bind and where the block starts. */
typedef struct {
    const char *name;
    uint8_t     kind;      /* 0 smp, 1 slp, 2 wtb16, 4 none */
    uint8_t     claim;     /* g_claim for the block (wtb) */
    uint32_t    phase;     /* start phase */
    uint32_t    inc;       /* phaseInc */
} FmrCase;

/* Bind o for case c on the item installed by fmr_install(c->kind). */
static void fmr_bind(OscInfo *o, const FmrCase *c)
{
    if (c->kind == 2u) {
        bind_wtb(o, 0u);
        o->position = 64u;          /* between the two frames: a real blend */
        o->positionApplied = 64u;
        o->positionBendStep = 0;    /* held pos: one segment, constant ff */
    } else if (c->kind == 4u) {
        memset(o, 0, sizeof(*o));
        o->oscType = OSC_TYPE_SMP;  /* typed, but bound to nothing */
        o->sampleCacheLooped = OSC_BIND_NONE;
    } else {
        bind_typed(o, c->kind == 0u ? OSC_TYPE_SMP : OSC_TYPE_SLP, 0u, c->inc);
    }
    o->phase = c->phase;
    o->phaseInc = c->inc;
}

/* Install the item case c plays: a 100-point random sample (peak 32767 so
** the gain code is 0), loop 40..60 for slp; or a 2-frame 64-point table. */
static void fmr_install(uint8_t kind)
{
    static int16_t smp[100];
    static int16_t f0[64];
    static int16_t f1[64];
    uint32_t s = 0x08903u;

    if (kind <= 1u || kind == 4u) {
        for (unsigned i = 0u; i < 100u; i++)
            smp[i] = (int16_t)(golden_rand(&s) >> 17);
        smp[50] = 32767;
        install_sample(smp, 100u, 40u, 60u, 1u);
    } else if (kind == 2u) {
        for (unsigned i = 0u; i < 64u; i++) {
            f0[i] = (int16_t)(golden_rand(&s) >> 16);
            f1[i] = (int16_t)(golden_rand(&s) >> 16);
        }
        install_table(64u, f0, f1);
    }
}

static void run_fmramp(void)
{
    /* Phases in Q19.12 for the sample cases; full 32-bit for wtb. */
    static const FmrCase cases[] = {
        { "smp",      0u, 0u, 3u << OSC_SAMPLE_PHASE_SHIFT,  1500u },
        { "smp end",  0u, 0u, 96u << OSC_SAMPLE_PHASE_SHIFT, 4096u },
        { "slp loop", 1u, 0u, 45u << OSC_SAMPLE_PHASE_SHIFT, 3000u },
        { "slp lead", 1u, 0u, 10u << OSC_SAMPLE_PHASE_SHIFT,  512u },
        { "wtb16",    2u, 1u, 0x12345678u, 0x01234567u },
        { "wtb16 ns", 2u, 0u, 0x12345678u, 0x01234567u },
        { "none",     4u, 0u, 0u, 0u },
    };
    static const float depths[] = { 0.0f, 0.37f, 1.0f, 3.9f };
    static const float gains[] = { 1.0f, 0.5f };
    int16_t mod[N];
    int16_t ra[N];
    int16_t rb[N];
    OscInfo a;
    OscInfo b;
    uint32_t seed = 0x0890003u;

    for (unsigned c = 0u; c < sizeof(cases) / sizeof(cases[0]); c++) {
        const FmrCase *fc = &cases[c];

        fmr_install(fc->kind);
        g_claim = fc->claim;

        /* FR1: unarmed (d0 = fmMod, dStep = 0) == the original, exactly. */
        for (unsigned di = 0u; di < 4u; di++) {
            for (unsigned gi = 0u; gi < 2u; gi++) {
                for (unsigned r = 0u; r < 8u; r++) {
                    random_mod(mod, &seed);
                    fmr_bind(&a, fc);
                    a.fmMod = depths[di];
                    b = a;
                    for (unsigned i = 0u; i < N; i++)
                        ra[i] = rb[i] = 0x5A5A;
                    osc_renderTypedFm(&a, mod, ra, N, gains[gi]);
                    osc_renderTypedFmRamp(&b, mod, rb, N, gains[gi],
                                          b.fmMod, 0.0f);
                    if (!same_buf(ra, rb) || a.phase != b.phase)
                        fail("FR1 unarmed ramp == original", c, di, gi);
                }
            }
        }

        /* FR2: the armed schedule, against one-sample original renders. */
        for (unsigned dir = 0u; dir < 2u; dir++) {
            for (unsigned r = 0u; r < 8u; r++) {
                const float d1 = 0.8f;
                const float d0 = dir ? 0.0f : 2.5f * d1;
                const float dStep = (d1 - d0) / (float)(N - 1u);
                float d = d0;

                random_mod(mod, &seed);
                fmr_bind(&a, fc);
                a.fmMod = d1;
                b = a;
                osc_renderTypedFmRamp(&b, mod, rb, N, 1.0f, d0, dStep);
                for (unsigned i = 0u; i < N; i++) {
                    a.fmMod = d;
                    osc_renderTypedFm(&a, &mod[i], &ra[i], 1u, 1.0f);
                    d += dStep;
                }
                if (!same_buf(ra, rb) || a.phase != b.phase)
                    fail("FR2 ramp sample i reads d0 + i x dStep", c, dir, r);
            }
        }
    }
    g_claim = 0u;
}

/*
 * FR3 (S109): the slp FM ramp carrier's register form, at random.
 *
 * What:       osc_slpFmRampBlock() keeps the in-loop phase relative to
 *             loop_start and reads from data + loop_start, and its lead-in
 *             wraps with ph > lastPh (S109: two fewer stack reloads a sample).
 *             fr3_slpFmRampRef() below is the S108 body of the same function,
 *             verbatim (git HEAD b4f8aec8, renamed). Over 64 random installs
 *             (frames 2 .. 4,000, random loop points) x 40 blocks (random start
 *             phase in the lead-in or the loop, random step up to the loop
 *             length, full-scale random modulators, a random depth ramp
 *             d0 -> d1 in 0 .. 4, and the unarmed dStep 0), the two give the
 *             same samples and the same end phase, bit for bit.
 * Why:        the rewrite changes integer index arithmetic only; FR1 / FR2
 *             cover one loop (40..60) and two phases.
 * Affiliates: Oscillator.c osc_slpFmRampBlock().
 */
static void fr3_slpFmRampRef(OscInfo* osc,
                                               const int16_t *mod,
                                               int16_t *buf, uint8_t size,
                                               float gain, float d0,
                                               float dStep)
{
	const int16_t *data = (const int16_t *)osc->sampleCacheData;
	const sample_catalogue_entry_t *entry =
		sampleMemory_sampleEntry(osc->sampleCacheIndex);
	/* Loop region in frames; a missing entry loops the whole item. */
	const uint32_t ls = entry ? entry->loop_start : 0u;
	const uint32_t le = entry ? entry->loop_end : osc->sampleCacheSize;
	const uint32_t len = le - ls;
	/* The same region in read-phase units (frames << 12). */
	const uint32_t lenPh = len << OSC_SAMPLE_PHASE_SHIFT;
	const uint32_t loopStartPh = ls << OSC_SAMPLE_PHASE_SHIFT;
	const uint32_t loopEndPh = le << OSC_SAMPLE_PHASE_SHIFT;
	const float g = gain * osc_bindGain(osc);
	uint32_t ph = osc->phase;
	/* The ramped FM depth: d0 here, d0 + i x dStep at sample i. */
	float d = d0;
	uint32_t inc;
	uint8_t i;

	if (!data || osc->sampleCacheSize == 0u || len == 0u) {
		osc_zeroBlock(buf, size);
		return;
	}
	/* Per-block step: forward modulo the loop (a backward pos glide is a
	 * forward wrap), so the per-sample wrap below needs one compare. */
	inc = osc_slpBlockInc(osc->phaseInc, ph, loopStartPh, lenPh);
	if (ph >= loopStartPh) {
		const int32_t loopLen = (int32_t)lenPh;
		/* Half a loop: the largest offset that still wraps only once. */
		const int32_t half = loopLen >> 1;

		for (i = 0u; i < size; i++) {
			/* FM read offset at this sample's depth (S0 when d == fmMod). */
			int32_t off = (int32_t)__SSAT(
				(int32_t)((float)mod[i] * d), 16) << OSC_FM_SAMPLE_SHIFT;
			int32_t rp;
			uint32_t idx;
			uint32_t next;
			int16_t a;
			int16_t b;
			float out;

			/* Depth steps after its use (sample 0 = d0). */
			d += dStep;
			/* Bound the offset to +/- half a loop, then wrap the read
			 * point (relative to loop_start) once in either direction. */
			off = (off > half) ? half : off;
			off = (off < -half) ? -half : off;
			rp = (int32_t)(ph - loopStartPh) + off;
			rp = (rp < 0) ? rp + loopLen : rp;
			rp = (rp >= loopLen) ? rp - loopLen : rp;
			idx = ls + ((uint32_t)rp >> OSC_SAMPLE_PHASE_SHIFT);
			/* The seam interpolates toward loop_start, not loop_end. */
			next = (idx + 1u == le) ? ls : idx + 1u;
			a = data[idx];
			b = data[next];
			out = (float)a + osc_frac12((uint32_t)rp) * (float)(b - a);
			buf[i] = (int16_t)(out * g);
			ph += inc;
			if (ph >= loopEndPh)
				ph -= lenPh;
		}
	} else {
		/* The last readable point before loop_end (lead-in clamp). */
		const int32_t lastPh = (int32_t)loopEndPh - 1;

		for (i = 0u; i < size; i++) {
			/* FM read offset at this sample's depth (S0 when d == fmMod). */
			const int32_t off = (int32_t)__SSAT(
				(int32_t)((float)mod[i] * d), 16) << OSC_FM_SAMPLE_SHIFT;
			int32_t rp = (int32_t)ph + off;
			uint32_t idx;
			uint32_t next;
			int16_t a;
			int16_t b;
			float out;

			/* Depth steps after its use (sample 0 = d0). */
			d += dStep;
			/* Lead-in: absolute read clamped to [0, loop_end - 1]. */
			rp = (rp < 0) ? 0 : rp;
			rp = (rp > lastPh) ? lastPh : rp;
			idx = (uint32_t)rp >> OSC_SAMPLE_PHASE_SHIFT;
			next = (idx + 1u == le) ? ls : idx + 1u;
			a = data[idx];
			b = data[next];
			out = (float)a + osc_frac12((uint32_t)rp) * (float)(b - a);
			buf[i] = (int16_t)(out * g);
			ph += inc;
			if (ph >= loopEndPh)
				ph -= lenPh;
		}
	}
	osc->phase = ph;
}


static void run_fmramp_slp_random(void)
{
    static int16_t smp[4000];
    int16_t mod[N];
    int16_t ra[N];
    int16_t rb[N];
    OscInfo a;
    OscInfo b;
    uint32_t s = 0x5109F3u;
    unsigned bad = 0u;
    unsigned runs = 0u;

    for (unsigned inst = 0u; inst < 64u; inst++) {
        const uint32_t frames = 2u + golden_rand(&s) % 3999u;
        const uint32_t ls = golden_rand(&s) % (frames - 1u);
        const uint32_t le = ls + 1u + golden_rand(&s) % (frames - ls - 1u + 1u);
        const uint32_t lec = (le > frames) ? frames : le;

        for (unsigned i = 0u; i < frames; i++)
            smp[i] = (int16_t)(golden_rand(&s) >> 16);
        smp[0] = 32767;                     /* gain code 0: exact reads */
        install_sample(smp, frames, ls, lec, 1u);
        for (unsigned blk = 0u; blk < 80u; blk++) {
            const uint32_t endPh = lec << OSC_SAMPLE_PHASE_SHIFT;
            const uint32_t lenPh = (lec - ls) << OSC_SAMPLE_PHASE_SHIFT;
            const float d1 = (float)(golden_rand(&s) % 4000u) * 0.001f;
            const float d0 = (blk & 1u) ? d1 : (float)(golden_rand(&s) % 4000u) * 0.001f;
            const float dStep = (blk & 1u) ? 0.0f : (d1 - d0) / (float)(N - 1u);

            random_mod(mod, &s);
            bind_typed(&a, OSC_TYPE_SLP, 0u, 0u);
            a.phase = golden_rand(&s) % (endPh ? endPh : 1u);
            a.phaseInc = golden_rand(&s) % (lenPh ? lenPh : 1u);
            b = a;
            fr3_slpFmRampRef(&a, mod, ra, N, 1.0f, d0, dStep);
            osc_slpFmRampBlock(&b, mod, rb, N, 1.0f, d0, dStep);
            runs++;
            if (!same_buf(ra, rb) || a.phase != b.phase)
                bad++;
        }
    }
    if (bad || runs != 64u * 80u)
        fail("FR3 slp register form == the S108 form", bad, runs, 0u);
}

/* ================================================================ pwm --
 * S094 P1 S3 laws for typ pwm, re-based on the S094 P4 law (pos 0 = the
 * unmodified wave, pos 127 = the narrowest; oscPwmTables.h).
 *   PW1  pos 0: WT equals the stock table read
 *        (calcWavetableOscBlock()) within 2 LSB (integer against float
 *        interpolation) at gain 1;
 *   PW2  D, both signs, pos in {0, 1, 16, 63, 64, 100, 127}, three phases
 *        and increments: bit-exact against an independent reader written
 *        here, which takes d from the wave's table (oscPwmDRec / DSaw);
 *   PW3  orientation on an ideal descending saw: the difference is high for
 *        the first d points and low after, pos {0, 64, 120}; the sum and the
 *        difference peak at the table's level, pos {0, 64, 127};
 *   PW4  WT on an ideal triangle: the peak sits at oscPwmTriW[pos] (within
 *        one table point), pos {0, 32, 64, 96, 127};
 *   PW5  the width slew (unchanged);
 *   PW6  depth 0 identities (unchanged);
 *   PW7  routing and the itp old carrier (unchanged);
 *   PW8  type and bind (S099 P1 §15.10: the pwm list is Tri, Saw, Rec,
 *        the byte its own index; a wav byte past it clamps to Rec, 2);
 *   PW9  S094 P4: the tables at pos 0 are the S094 P1 width-1/2 constants
 *        (d 512, levels 16384, W 2^31, ra = rb = 0xFFFFFFFF / 64, lift 0);
 *        the pwm Sin tables went with the form (S099 P1 §15.10);
 *   PW10 S094 P4: the law is monotonic and not mirrored: on the shape
 *        tables, the Rec high fraction falls strictly over pos {0, 32, 64,
 *        96, 127} from 1/2 to 4/1,024 (within one point), and the Tri peak
 *        moves strictly earlier (the Sin peak until S099 P1 §15.10);
 * Break builds: break_pwm1 (forward second read), break_pwm2 (unlimited
 * slew), break_pwm3 (S094 P4: Rec planned on the Saw width table; fails
 * PW2 and PW10).
 */
static OscInfo pwm_osc(uint8_t wave, uint8_t width, uint32_t phase, uint32_t inc)
{
    OscInfo o = make_osc(wave, 3u, phase, inc);

    o.oscType = OSC_TYPE_PWM;
    o.sampleCacheLooped = OSC_BIND_PWM;
    o.position = width;
    o.positionApplied = width;
    return o;
}

/* the independent D reader (PW2): the law written out, not the loop */
static int16_t pwm_refD(uint8_t width, int sign, uint32_t ph, int g)
{
    const int16_t *row = sawTable[3];
    const uint32_t w = (sign < 0) ? oscPwmDRec[width] : oscPwmDSaw[width];
    const uint32_t ia = ph >> 22, ib = (ia + 1024u - w) & 1023u;
    const int32_t a0 = row[ia], a1 = row[(ia + 1u) & 1023u];
    const int32_t b0 = row[ib], b1 = row[(ib + 1u) & 1023u];
    const int32_t d0 = a0 + sign * b0, d1 = a1 + sign * b1;
    const int32_t o = d0 + (((d1 - d0) * (int32_t)((ph >> 7) & 0x7FFF)) >> 15);
    int32_t v = (o * g) >> 14;

    return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

static void pwm_d_exact(void)
{
    static const uint8_t widths[] = { 0u, 1u, 16u, 63u, 64u, 100u, 127u };
    static const uint32_t phases[] = { 0u, 0x7fff1234u, 0xfffff000u };
    static const uint32_t incs[] = { 0x00800000u, 0x07000000u, 0x30000000u };
    uint32_t seed = 0x94d0u;

    /*
     * Random row 3, bounded to +-8,192: a wrong offset or sign shows at once,
     * and every neighbouring-point step stays <= 16,383, inside the D form's
     * proven range (the stock rows' worst step is 32,767; unbounded random
     * int16 rows would overflow the Q15 product, which no stock row can).
     */
    for (unsigned i = 0u; i < 1024u; ++i)
        sawTable[3][i] = (int16_t)((int32_t)(golden_rand(&seed) >> 18) - 8192);
    for (unsigned s = 0u; s < 2u; ++s)
     for (unsigned w = 0u; w < sizeof widths; ++w)
      for (unsigned p = 0u; p < 3u; ++p)
       for (unsigned k = 0u; k < 3u; ++k) {
        OscInfo o = pwm_osc(s ? OSC_PWM_REC : OSC_PWM_SAW, widths[w], phases[p], incs[k]);
        const int g = (s ? oscPwmLevelRecQ14 : oscPwmLevelSawQ14)[widths[w]];
        int16_t out[N];
        uint32_t ph = phases[p];

        osc_pwmRenderPlain(&o, out, N, 1.0f);
        for (unsigned i = 0u; i < N; ++i, ph += incs[k])
            if (out[i] != pwm_refD(widths[w], s ? -1 : 1, ph, g)) {
                fail("PW2 D exact", s, widths[w], i);
                break;
            }
    }
}

static void pwm_identities(void)
{
    static const uint8_t waves[] = { OSC_PWM_TRI, OSC_PWM_SAW, OSC_PWM_REC };
    int16_t mod[N], plain[N], out[N];
    uint32_t over[N];
    uint32_t s = 0x94u;

    random_mod(mod, &s);
    for (unsigned i = 0u; i < N; ++i) over[i] = OSC_SYNC_NONE;
    for (unsigned w = 0u; w < 3u; ++w) {
        OscInfo a = pwm_osc(waves[w], 37u, 0x12340000u, 0x02345678u), b;

        b = a; osc_pwmRenderPlain(&b, plain, N, 1.0f);
        b = a; b.fmMod = 0.0f; osc_pwmRenderFm(&b, mod, out, N, 1.0f);
        if (!same_buf(out, plain)) fail("PW6 FM depth 0", w, 0u, 0u);
        b = a; osc_pwmRenderFmRamp(&b, mod, out, N, 1.0f, 0.0f, 0.0f);
        if (!same_buf(out, plain)) fail("PW6 FM ramp depth 0", w, 0u, 0u);
        b = a; osc_pwmRenderRing(&b, mod, out, N, 0, 0);
        if (!same_buf(out, plain)) fail("PW6 ring depth 0", w, 0u, 0u);
        b = a; osc_pwmRenderSync(&b, over, 65536u, 0, out, N);
        if (!same_buf(out, plain)) fail("PW6 sync depth 0", w, 0u, 0u);
        /* PW7: the ITCM dispatchers route OSC_BIND_PWM to the roles */
        b = a; osc_renderTyped(&b, out, N, 1.0f);
        if (!same_buf(out, plain)) fail("PW7 osc_renderTyped", w, 0u, 0u);
        b = a; b.fmMod = 0.0f; osc_renderTypedFm(&b, mod, out, N, 1.0f);
        if (!same_buf(out, plain) || b.phase != a.phase + N * a.phaseInc)
            fail("PW7 osc_renderTypedFm", w, 0u, 0u);
        b = a; osc_renderTypedFmRamp(&b, mod, out, N, 1.0f, 0.0f, 0.0f);
        if (!same_buf(out, plain) || b.phase != a.phase + N * a.phaseInc)
            fail("PW7 osc_renderTypedFmRamp", w, 0u, 0u);
        b = a; osc_renderTypedRing(&b, mod, out, N, 0, 0);
        if (!same_buf(out, plain) || b.phase != a.phase + N * a.phaseInc)
            fail("PW7 osc_renderTypedRing", w, 0u, 0u);
        b = a; osc_renderTypedSync(&b, over, a.phaseInc, 0, out, N);
        if (!same_buf(out, plain) || b.phase != a.phase + N * a.phaseInc)
            fail("PW7 osc_renderTypedSync", w, 0u, 0u);
        /*
         * PW7: the itp old carrier of a pwm snapshot plays its frozen width.
         * The live block is the plain render itself, so the crossfade of two
         * equal signals returns them to within 1 LSB (the blend's float
         * rounding); a wrong width or a zero block would be far off.
         */
        {
            OscCarrierSnapshot snap;
            int16_t live[N];

            memset(&snap, 0, sizeof snap);
            snap.phase = a.phase;
            snap.phaseInc = a.phaseInc;
            snap.waveform = a.waveform;
            snap.tableOffset = a.tableOffset;
            snap.oscType = OSC_TYPE_PWM;
            snap.sampleCacheLooped = OSC_BIND_PWM;
            snap.positionApplied = a.positionApplied;
            snap.active = 1u;
            snap.counter = OSC_RUN_ITP_FADE_BLOCKS;
            memcpy(live, plain, sizeof live);
            oscSection_renderOldCarrier(&snap, live, N);
            for (unsigned i = 0u; i < N; ++i)
                if (abs(live[i] - plain[i]) > 1) {
                    fail("PW7 old carrier at its frozen width", w, i, 0u);
                    break;
                }
        }
    }
}

static void pwm_slew_and_type(void)
{
    OscInfo o = pwm_osc(OSC_PWM_SAW, 10u, 0u, 0x01000000u);
    const uint32_t inc = o.phaseInc;

    o.position = 100u;
    for (unsigned b = 0u; b < 60u; ++b) {
        const uint8_t before = o.positionApplied;

        osc_typedPositionApply(&o, 1u);
        if (abs((int)o.positionApplied - (int)before) > OSC_PWM_SLEW_STEPS)
            fail("PW5 slew step", b, before, o.positionApplied);
        if (o.positionApplied > 100u) fail("PW5 overshoot", b, o.positionApplied, 0u);
        if (o.phaseInc != inc || o.positionBendStep != 0)
            fail("PW5 phaseInc untouched", b, 0u, 0u);
        osc_typedPositionRestore(&o);
    }
    if (o.positionApplied != 100u) fail("PW5 lands", o.positionApplied, 100u, 0u);
    o.position = 3u;
    if (osc_typedTriggerPhase(&o) != 0u || o.positionApplied != 3u)
        fail("PW5 trigger snaps", o.positionApplied, 0u, 0u);
    /* PW8 */
    {
        OscInfo t = make_osc(SAW, 0u, 0u, 0u);

        t.freq = 220.0f; t.pitchMod = 1.0f; t.modNodeValue = 1.0f;
        t.waveform = 4u;
        osc_setType(&t, OSC_TYPE_PWM);
        if (t.waveform != OSC_PWM_REC) fail("PW8 wav clamps to Rec", t.waveform, OSC_PWM_REC, 0u);
        if (!osc_isTyped(&t)) fail("PW8 pwm is typed", 0u, 0u, 0u);
        t.oscType = OSC_TYPE_MODLIST;
        if (osc_isTyped(&t)) fail("PW8 MODLIST is not typed", 0u, 0u, 0u);
        if (osc_userCount(OSC_TYPE_PWM) != 3u) fail("PW8 count", osc_userCount(OSC_TYPE_PWM), 3u, 0u);
        t.oscType = OSC_TYPE_PWM;
        osc_userBind(&t);
        if (t.sampleCacheLooped != OSC_BIND_PWM || t.phaseInc != freq2PhaseIncr1024(220.0f) ||
            t.tableOffset != freqToTableIndex(220.0f))
            fail("PW8 bind law", t.phaseInc, freq2PhaseIncr1024(220.0f), t.tableOffset);
    }
}

static void pwm_shapes(void)
{
    /* PW1: pos 0 against the stock reads (shape tables) */
    {
        OscInfo a = pwm_osc(OSC_PWM_TRI, 0u, 0x01000000u, 0x00654321u), b;
        int16_t x[N], y[N];

        b = a; b.oscType = OSC_TYPE_WAV; b.waveform = TRI;
        osc_pwmRenderPlain(&a, x, N, 1.0f);
        calcWavetableOscBlock(&b, (const int16_t (*)[1024])triTable, y, N, 1.0f);
        for (unsigned i = 0u; i < N; ++i)
            if (abs(x[i] - y[i]) > 2) { fail("PW1 tri at 0", i, x[i], y[i]); break; }
    }
    /* PW3: orientation on an ideal descending saw */
    for (unsigned i = 0u; i < 1024u; ++i)
        sawTable[3][i] = (int16_t)lrint(32767.0 * (1.0 - 2.0 * (double)i / 1024.0));
    {
        static const uint8_t widths[] = { 0u, 64u, 120u };

        for (unsigned w = 0u; w < 3u; ++w) {
            OscInfo o = pwm_osc(OSC_PWM_REC, widths[w], 0u, 0x00800000u);   /* 1/512 cycle */
            int16_t out[N];
            unsigned hiBad = 0u, loBad = 0u;

            for (unsigned blk = 0u; blk < 16u; ++blk) {
                const uint32_t ph0 = o.phase;

                osc_pwmRenderPlain(&o, out, N, 1.0f);
                for (unsigned i = 0u; i < N; ++i) {
                    const uint32_t ph = ph0 + i * 0x00800000u;
                    const uint32_t edge = (uint32_t)oscPwmDRec[widths[w]] << 22;
                    /* away from the two edges (3 points either side) */
                    const int nearEdge = (ph >> 22) < 3u || (ph >> 22) > 1020u ||
                        ((ph >> 22) + 3u > (edge >> 22) && (ph >> 22) < (edge >> 22) + 3u);

                    if (nearEdge) continue;
                    if (ph < edge && out[i] <= 0) hiBad++;
                    if (ph >= edge && out[i] >= 0) loBad++;
                }
            }
            if (hiBad || loBad) fail("PW3 pulse high first", widths[w], hiBad, loBad);
        }
    }
    /* PW3: the level table keeps both two-saw forms at the stock peak. */
    {
        static const uint8_t widths[] = { 0u, 64u, 127u };

        for (unsigned sign = 0u; sign < 2u; ++sign)
         for (unsigned w = 0u; w < 3u; ++w) {
            OscInfo o = pwm_osc(sign ? OSC_PWM_REC : OSC_PWM_SAW, widths[w], 0u,
                                0x00400000u); /* 1,024 samples per cycle */
            int16_t out[N];
            int peak = 0;

            for (unsigned blk = 0u; blk < 32u; ++blk) {
                osc_pwmRenderPlain(&o, out, N, 1.0f);
                for (unsigned i = 0u; i < N; ++i) {
                    const int level = abs((int)out[i]);

                    if (level > peak)
                        peak = level;
                }
            }
            if (abs(peak - 32767) > 4)
                fail("PW3 D form preserves peak", sign, widths[w], peak);
        }
    }
    /* PW4: the warped triangle peaks at p / 128 */
    fill_shape_tables();
    {
        static const uint8_t widths[] = { 0u, 32u, 64u, 96u, 127u };

        for (unsigned w = 0u; w < 5u; ++w) {
            OscInfo o = pwm_osc(OSC_PWM_TRI, widths[w], 0u, 0x00400000u);   /* 1/1024 */
            int16_t out[N];
            int best = -40000;
            uint32_t bestPh = 0u;

            for (unsigned blk = 0u; blk < 32u; ++blk) {
                const uint32_t ph0 = o.phase;

                osc_pwmRenderPlain(&o, out, N, 1.0f);
                for (unsigned i = 0u; i < N; ++i)
                    if (out[i] > best) { best = out[i]; bestPh = ph0 + i * 0x00400000u; }
            }
            if (abs((int)(bestPh >> 22) - (int)(oscPwmTriW[widths[w]] >> 22)) > 1)
                fail("PW4 tri peak at W", widths[w], bestPh >> 22,
                     oscPwmTriW[widths[w]] >> 22);
        }
    }
}

/*
 * S094 P4 laws: the pos-0 identity and the monotonic, unmirrored law.
 *
 * What:       PW9 compares the tables at pos 0 with the S094 P1 constants of
 *             width 1/2. PW10 renders Rec at 1,024 samples per cycle on the
 *             ideal saw and measures the fraction of the cycle above zero at
 *             pos 0, 32, 64, 96, 127: it must fall strictly, from 512 to 4
 *             points (within one point each); Tri's peak phase must move
 *             strictly earlier over the same pos values (Sin's until S099
 *             P1 §15.10 dropped pwm Sin).
 * Why:        the user's complaint (P4 investigation §0): the S094 P1 law
 *             folded at 64. A mirror (p against 128 - p) fails PW10.
 * Inputs:     the shape tables (fill_shape_tables()).
 * Accessors:  run_pwm().
 */
static void pwm_law(void)
{
    static const uint8_t widths[] = { 0u, 32u, 64u, 96u, 127u };
    int prevHigh = 2000, prevPeak = 2000;

    /* PW9: pos 0 is the S094 P1 p = 64 constant set */
    if (oscPwmDRec[0] != 512u || oscPwmDSaw[0] != 512u ||
        oscPwmLevelRecQ14[0] != 16384 || oscPwmLevelSawQ14[0] != 16384 ||
        oscPwmTriW[0] != 0x80000000u ||
        oscPwmTriRa[0] != (0xFFFFFFFFu / 64u) ||
        oscPwmTriRb[0] != (0xFFFFFFFFu / 64u) || oscPwmTriLift[0] != 0u)
        fail("PW9 pos 0 is the width-1/2 set", 0, 0, 0);

    /* PW10: Rec's high fraction over one 1,024-sample cycle, 512 -> 4 */
    for (unsigned i = 0u; i < 1024u; ++i)
        sawTable[3][i] = (int16_t)lrint(32767.0 * (1.0 - 2.0 * (double)i / 1024.0));
    for (unsigned w = 0u; w < 5u; ++w) {
        OscInfo o = pwm_osc(OSC_PWM_REC, widths[w], 0u, 0x00400000u);
        int16_t out[N];
        int high = 0;
        const int expect = (int)oscPwmDRec[widths[w]];

        for (unsigned b = 0u; b < 32u; ++b) {
            osc_pwmRenderPlain(&o, out, N, 1.0f);
            for (unsigned i = 0u; i < N; ++i)
                if (out[i] > 0) high++;
        }
        if (abs(high - expect) > 1)
            fail("PW10 Rec high fraction", widths[w], high, expect);
        if (high >= prevHigh)
            fail("PW10 Rec falls strictly", widths[w], high, prevHigh);
        prevHigh = high;
    }
    if (abs(prevHigh - 4) > 1) fail("PW10 Rec ends at 4 points", 0, prevHigh, 4);

    /* PW10: Tri's peak moves strictly earlier as pos rises */
    for (unsigned w = 0u; w < 5u; ++w) {
        OscInfo o = pwm_osc(OSC_PWM_TRI, widths[w], 0u, 0x00400000u);
        int16_t out[N];
        int peak = -40000, at = -1;

        for (unsigned b = 0u; b < 32u; ++b) {
            osc_pwmRenderPlain(&o, out, N, 1.0f);
            for (unsigned i = 0u; i < N; ++i)
                if (out[i] > peak) { peak = out[i]; at = (int)(b * N + i); }
        }
        if (at >= prevPeak)
            fail("PW10 Tri peak moves earlier", widths[w], at, prevPeak);
        prevPeak = at;
    }
}

static void run_pwm(void)
{
    /* the shape tables (bounded steps) for the identities, then pwm_d_exact()
     * replaces row 3 of the saw with bounded random data */
    fill_shape_tables();
    pwm_identities();
    pwm_slew_and_type();
    pwm_d_exact();
    fill_shape_tables();
    pwm_shapes();
    pwm_law();
}

int main(void)
{
#ifdef OSC_POS_TEST_CAP
    group("pos", run_pos);
#else
    group("ring", test_ring);
    group("sync", run_sync);
    group("stock", run_stock);
    group("pos", run_pos);
    group("type", run_type);
    group("sample", run_sample);
    group("wtb", run_wtb);
    group("itp", run_itp);
    group("fmramp", run_fmramp);
    group("fmramp-slp", run_fmramp_slp_random);   /* S109: FR3 */
    group("pwm", run_pwm);
#endif
    printf("oscillator failures: %u\n", failures);
    return failures ? 1 : 0;
}
