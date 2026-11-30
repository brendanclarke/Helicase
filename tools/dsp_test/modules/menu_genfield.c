/*
 * menu_genfield.c - host laws MG-1 .. MG-12 for the Generator page cells
 * (S106 P7, HP9).
 *
 * What:       compiles the extracted firmware text (menu_isGenParam(),
 *             menu_genCellVisible(), menu_genCellCommit() and S106 P8's
 *             Generator-page field helpers) over the engine's host build
 *             (GeneratorEngine.c with -DGEN_HOST_TEST) and checks
 *             the visibility, the Scene-only value read, the edit-mask merge
 *             (each Scene keeps its other lane bits, a Scene of another type
 *             is untouched), the R12 clear, the type browse and ato, and
 *             (MG-7, assessment A2) that a browse left without a click-out
 *             is over. S106 P8 adds MG-8..MG-12 (the cell-to-lane map, the
 *             held step's own lane bits, the stored-to-field conversion, the
 *             search bit, the field clamp). Breaks: the browse ignoring edit
 *             mode (MG-7), the lost step bits (MG-9), the field clamp at 127
 *             (MG-12).
 * Why:        the page reuses the ordinary menu paths; these three functions
 *             are the only new cell logic. MG-3's break (merge replaced by
 *             assignment) must fail.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test menu_genfield.
 * Affiliates: Core/Menu/menu.c "Generator page cells",
 *             Core/Bank/Scene/Pattern/GeneratorEngine.c.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gen_host.h"
#include "GeneratorEngine.h"
#include "menu_genfield_ids.h"

/* The two page statics (menu.c; RAM row M), and menu.c's edit-mode flag,
 * which the browse also tests (S106 P7 assessment A2). */
static uint8_t menu_genBrowsing;
static uint8_t menu_genCandidate;
static uint8_t editModeActive;

/* Shared host state, as in modules/gen_engine.c. */
scene_gen_settings_t host_gen[GEN_HOST_SCENES];
uint8_t host_played[NUM_TRACKS];
uint8_t host_active;
uint8_t host_len[NUM_TRACKS] = { 16u, 16u, 16u, 16u, 16u, 16u, 16u };
uint8_t host_amount[GEN_HOST_SCENES][6];
uint8_t host_trig[GEN_HOST_SCENES][NUM_TRACKS][NUM_STEPS];
pat_step_specials_t host_spec[GEN_HOST_SCENES][NUM_TRACKS][NUM_STEPS];
pat_scene_region_t host_region[GEN_HOST_SCENES];
uint32_t host_tim2;
uint32_t host_tim2_step;
uint8_t host_sustain_calls;
uint8_t host_release_calls;
uint8_t host_release_brk;

uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane);

/* Menu and menu-owner dependencies of the extracted cell logic. */
#define SCENE_BACKGROUND_INDEX 16u
#define INSTRUMENT_PARAM_INVALID 0xffffu
static uint8_t host_viewed;
static uint8_t host_track;
static uint32_t host_edit_mask;
static uint8_t host_morph_view;
static unsigned r12_calls;
static uint8_t r12_index;

static uint8_t menu_getViewedPattern(void) { return host_viewed; }
static uint8_t menu_getActiveVoice(void) { return host_track; }
static uint32_t bank_editTargetMask(void) { return host_edit_mask; }
static uint8_t menu_patternTrackMorphViewActive(void) { return host_morph_view; }
static void seq_clearSceneAutomationBit(uint8_t index)
{
    r12_calls++;
    r12_index = index;
}

/* The firmware index math (SceneModTargets.c). */
uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane)
{
    uint8_t index = (uint8_t)(id - 384u);
    uint8_t k;

    if (id < 384u)
        return 0u;
    if (index >= 8u && index <= 13u)
        k = (uint8_t)(index - 8u);
    else if (index >= 35u && index <= 63u)
        k = (uint8_t)(index - 29u);
    else
        return 0u;
    if (track) *track = (uint8_t)(k / 5u);
    if (lane) *lane = (uint8_t)(k % 5u);
    return 1u;
}
static uint16_t sceneModTarget_genLaneId(uint8_t track, uint8_t lane)
{
    uint8_t k;

    if (track >= NUM_TRACKS || lane >= SCENE_GEN_LANES)
        return 0xFFFFu;
    k = (uint8_t)(track * SCENE_GEN_LANES + lane);
    return (uint16_t)(384u + ((k < 6u) ? (8u + k) : (29u + k)));
}
static uint8_t sceneModTarget_indexFromId(uint16_t id, uint8_t *index)
{
    if (id < 384u)
        return 0u;
    *index = (uint8_t)(id - 384u);
    return 1u;
}

#include "menu_genfield_funcs.c"

/* The test type: one field ofs on lane 0 (7 bits), def 0. */
static const gen_field_desc_t tstFields[] = {
    { "ofs", "Offset  ", 0, 0u, 2u, 4u, 16u, 0u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_ZERO }
};
const gen_type_desc_t gen_typeTst = {
    "tst", "Test    ", tstFields, 1u, GEN_F_PASS_WHEN_EMPTY,
    { 0u, 0u, 0u, 0u }, 0
};
const gen_type_desc_t *const gen_hostRegistry[] = { &gen_typeOff, &gen_typeTst };
const uint8_t gen_hostRegistryCount = 2u;

static int failures;

static void expect(int cond, const char *msg, unsigned a, unsigned b)
{
    if (!cond) {
        printf("FAIL: %s (%u, %u)\n", msg, a, b);
        failures++;
    }
}

int main(void)
{
    memset(host_gen, 0, sizeof(host_gen));
    host_viewed = 0u;
    host_track = 0u;
    host_edit_mask = 0x0003u;   /* viewed Scene 0 and Scene 1 */
    host_morph_view = 0u;

    /* MG-1: off shows gen only; tst shows gen, field 0 and ato. */
    expect(menu_genCellVisible(PAR_GEN_TYPE) != 0u, "MG-1: gen is visible",
           0u, 0u);
    expect(menu_genCellVisible(PAR_GEN_FIELD0) == 0u,
           "MG-1: off has no field cell", 0u, 0u);
    expect(menu_genCellVisible(PAR_GEN_ATO) == 0u,
           "MG-1: off has no ato", 0u, 0u);
    host_gen[0].type[0] = 1u;
    expect(menu_genCellVisible(PAR_GEN_FIELD0) != 0u &&
           menu_genCellVisible(PAR_GEN_ATO) != 0u,
           "MG-1: tst shows its field and ato", 0u, 0u);
    expect(menu_genCellVisible(PAR_GEN_FIELD1) == 0u,
           "MG-1: a field beyond the count is empty", 0u, 0u);

    /* MG-2: the value reads the Normal lanes, or the Morph lanes. */
    host_gen[0].lane[0][0] = 42u;
    host_gen[0].lane_morph[0][0] = 99u;
    expect(menu_genCellValue(PAR_GEN_FIELD0) == 10u,
           "MG-2: Normal lanes", menu_genCellValue(PAR_GEN_FIELD0), 0u);
    host_morph_view = 1u;
    expect(menu_genCellValue(PAR_GEN_FIELD0) == 8u,
           "MG-2: Morph lanes", menu_genCellValue(PAR_GEN_FIELD0), 0u);
    host_morph_view = 0u;

    /* MG-3: the commit merges into every edit-mask Scene of the same type and
     * leaves the other lane bits. */
    host_gen[0].lane[0][0] = 0x40u;   /* ofs 64 */
    host_gen[1].type[0] = 1u;
    host_gen[1].lane[0][0] = 0x40u;
    host_gen[2].type[0] = 1u;         /* outside the edit mask */
    host_gen[2].lane[0][0] = 0x40u;
    (void)menu_genCellCommit(PAR_GEN_FIELD0, 5u);
    expect(host_gen[0].lane[0][0] == 0x54u &&
           host_gen[1].lane[0][0] == 0x54u,
           "MG-3: both edit-mask Scenes take the field",
           host_gen[0].lane[0][0], host_gen[1].lane[0][0]);
    expect(host_gen[2].lane[0][0] == 0x40u,
           "MG-3: a Scene outside the mask is untouched",
           host_gen[2].lane[0][0], 0u);
    host_gen[1].type[0] = 0u;
    host_gen[1].lane[0][0] = 0x40u;
    (void)menu_genCellCommit(PAR_GEN_FIELD0, 7u);
    expect(host_gen[1].lane[0][0] == 0x40u,
           "MG-3: a Scene of another type is not written",
           host_gen[1].lane[0][0], 0u);

    /* MG-4: R12 clears the lane overlay and its restore bit. */
    r12_calls = 0u;
    (void)menu_genCellCommit(PAR_GEN_FIELD0, 3u);
    expect(r12_calls == 1u && r12_index == 8u,
           "MG-4: the lane's restore bit is cleared (index 8)", r12_index, 0u);

    /* MG-5: the type cell moves the browse candidate only while browsing and
     * clamps it to the registered count. */
    host_gen[0].type[0] = 1u;
    (void)menu_genCellCommit(PAR_GEN_TYPE, 1u);
    expect(host_gen[0].type[0] == 1u, "MG-5: a pot turn outside the browse",
           0u, 0u);
    menu_genBrowsing = 1u;
    editModeActive = 1u;
    (void)menu_genCellCommit(PAR_GEN_TYPE, 99u);
    expect(menu_genCandidate == (uint8_t)(gen_typeCount() - 1u),
           "MG-5: the candidate is clamped", menu_genCandidate, 0u);

    /*
     * MG-7 (assessment A2): a browse left by a page or sub-page switch (edit
     * mode cleared, the flag still set) is over: the cell shows the stored
     * type and a turn moves no candidate.
     */
    host_gen[0].type[0] = 0u;
    menu_genCandidate = 1u;
    editModeActive = 0u;
    expect(menu_genCellValue(PAR_GEN_TYPE) == 0u,
           "MG-7: an abandoned browse shows the stored type",
           (unsigned)menu_genCellValue(PAR_GEN_TYPE), 0u);
    (void)menu_genCellCommit(PAR_GEN_TYPE, 0u);
    expect(menu_genCandidate == 1u,
           "MG-7: an abandoned browse moves no candidate", menu_genCandidate, 1u);
    menu_genBrowsing = 0u;
    host_gen[0].type[0] = 1u;

    /* MG-8 (W4, W6): cell -> lane target. tst's one field ofs is lane 0:
     * cell 1 maps to (track, 0); the gen cell, a cell beyond the count and
     * type off map to nothing. */
    host_gen[0].type[2] = 1u;
    host_viewed = 0u;
    host_track = 2u;
    expect(menu_genCellLaneTarget(1u, 2u) == sceneModTarget_genLaneId(2u, 0u),
           "MG-8: field cell -> its lane", 0u, 0u);
    expect(menu_genCellLaneTarget(0u, 2u) == INSTRUMENT_PARAM_INVALID &&
           menu_genCellLaneTarget(2u, 2u) == INSTRUMENT_PARAM_INVALID,
           "MG-8: gen and hidden cells -> none", 0u, 0u);
    host_gen[0].type[2] = 0u;
    expect(menu_genCellLaneTarget(1u, 2u) == INSTRUMENT_PARAM_INVALID,
           "MG-8: type off -> none", 0u, 0u);

    /* MG-9 (L10, Q17): a held write keeps the step's other bits; with no
     * entry it starts from the stored Normal lane, never an overlay. ofs
     * is bits 2..5 of lane 0. */
    host_gen[0].type[2] = 1u;
    host_gen[0].lane[2][0] = 0x41u;
    expect(menu_genHeldLaneByte(1u, 1u, 0x43u, 5u) == 0x57u,
           "MG-9: merged into the step's own byte",
           menu_genHeldLaneByte(1u, 1u, 0x43u, 5u), 0u);
    gen_setStepOverride(2u, 0u, 0x7Fu);
    expect(menu_genHeldLaneByte(1u, 0u, 0u, 5u) == 0x55u,
           "MG-9: no entry -> the Normal lane",
           menu_genHeldLaneByte(1u, 0u, 0u, 5u), 0u);
    gen_clearAllStepOverrides();

    /* MG-10: stored lane byte -> the cell's field value; the Normal seed. */
    expect(menu_genStoredToCell(1u, 0x57u) == 5u, "MG-10: field of byte", 0u, 0u);
    expect(menu_genStoredToCell(0u, 0x57u) == 0x57u,
           "MG-10: identity off field", 0u, 0u);
    expect(menu_genNormalCellValue(1u) == 0u,
           "MG-10: Normal seed (0x41 -> 0)",
           menu_genNormalCellValue(1u), 0u);

    /* MG-11 (G32): search bit and hit. */
    expect(menu_genSearchBit(sceneModTarget_genLaneId(2u, 0u), 2u) == 0x01u &&
           menu_genSearchBit(sceneModTarget_genLaneId(3u, 0u), 2u) == 0u &&
           menu_genSearchBit(384u + 21u, 2u) == 0u,
           "MG-11: own lanes only", 0u, 0u);
    expect(menu_genCellSearchHit(1u, 0x01u) == 1u &&
           menu_genCellSearchHit(1u, 0x02u) == 0u,
           "MG-11: the cell's lane", 0u, 0u);

    /* MG-12 (SD-4): the clamp is the field's count - 1. */
    expect(menu_genFieldMax(PAR_GEN_FIELD0) == 15u &&
           menu_genFieldMax(PAR_GEN_FIELD1) == 0u,
           "MG-12: field max", menu_genFieldMax(PAR_GEN_FIELD0), 0u);
    host_track = 0u;   /* MG-6 works on track 0 */
    host_viewed = 0u;

    /* MG-6: ato flips bit 7 and keeps the type. */
    host_gen[0].type[0] = 0x01u;
    (void)menu_genCellCommit(PAR_GEN_ATO, 1u);
    expect(host_gen[0].type[0] == 0x81u, "MG-6: ato sets bit 7",
           host_gen[0].type[0], 0u);
    (void)menu_genCellCommit(PAR_GEN_ATO, 0u);
    expect(host_gen[0].type[0] == 0x01u, "MG-6: ato clears bit 7",
           host_gen[0].type[0], 0u);

    if (failures) {
        printf("menu_genfield: %d failure(s)\n", failures);
        return 1;
    }
    printf("menu_genfield: MG-1..MG-12 pass\n");
    return 0;
}
