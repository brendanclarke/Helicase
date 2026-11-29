/*
 * Core/Menu/menuGenerator.c - the Generator page owner (S106 P1).
 * Contract: menuGenerator.h.
 */
#include "menuGenerator.h"
#include "GeneratorEngine.h"
#include "SceneData.h"
#include "SceneModTargets.h"
#include "BankData.h"
#include "LiveRecord.h"
#include "sequencer.h"
#include "ledHandler.h"
#include "buttonHandler.h"
#include "menu.h"
#include "MenuText.h"
#include <string.h>

/*
 * Page state (S106 P1; RAM 6 B SRAM1, approved row M).
 *
 * menuGenerator_typeEdit / _typeCandidate: the open `gen` browse (as the
 * Effect `typ`): the candidate is shown, and committed on click-out only
 * (plan G13). menuGenerator_showMorphView: SHIFT held (plan §5.3).
 * menuGenerator_commitState: 0 idle, 1 running ("..."), 2 refused ("--").
 * A refusal at the click or at the job's start shows "--" until the cell is
 * clicked again, the track changes or the page is entered (schedule SD15).
 * menuGenerator_lastType: the track's type at the last paint (a type change
 * elsewhere repairs the cursor).
 */
static uint8_t menuGenerator_typeEdit;
static uint8_t menuGenerator_typeCandidate;
static uint8_t menuGenerator_showMorphView;
static uint8_t menuGenerator_commitState;
static uint8_t menuGenerator_lastType;
static uint8_t menuGenerator_ledValid;

static uint8_t mg_track(void)  { return menu_getActiveVoice(); }
static uint8_t mg_scene(void)  { return scene_getActiveIndex(); }
static uint8_t mg_type(void)   { return scene_getGenType(mg_scene(), mg_track()); }
static const gen_type_desc_t *mg_desc(void) { return gen_typeDesc(mg_type()); }

static void mg_copyField(char *dst, const char *src, uint8_t width)
{
    uint8_t i = 0u;

    while (src && i < width && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    while (i < width)
        dst[i++] = ' ';
}

/* The lane image shown (Normal, or Morph endpoints while SHIFT is held). */
static void mg_lanes(uint8_t scene, uint8_t track, uint8_t morph,
                     uint8_t out[GEN_LANES])
{
    uint8_t l;

    for (l = 0u; l < GEN_LANES; l++)
        out[l] = morph ? scene_getGenLaneMorph(scene, track, l)
                       : scene_getGenLane(scene, track, l);
}

void menuGenerator_enter(void)
{
    menuGenerator_typeEdit = 0u;
    menuGenerator_showMorphView = 0u;
    menuGenerator_commitState = 0u;
    menuGenerator_lastType = mg_type();
    menuGenerator_ledValid = 0u;
}

void menuGenerator_leave(void)
{
    /* Leaving abandons an open browse and the Morph view (as menuEffects). */
    menuGenerator_typeEdit = 0u;
    menuGenerator_showMorphView = 0u;
}

uint8_t menuGenerator_resolveCell(uint8_t sub_page, uint8_t position,
                                  menuGenerator_cell_t *out)
{
    const gen_type_desc_t *d = mg_desc();
    const uint8_t type = menuGenerator_typeEdit ? menuGenerator_typeCandidate
                                                : mg_type();
    uint16_t at = (uint16_t)(sub_page * 8u + position);

    out->kind = MENU_GEN_CELL_NONE;
    out->index = 0u;
    if (at == 0u) {
        out->kind = MENU_GEN_CELL_TYPE;
        return 1u;
    }
    /* While browsing, or for type off, only `gen` exists (plan G12). */
    if (menuGenerator_typeEdit || type == GEN_TYPE_OFF)
        return 0u;
    at--;
    if (at < d->field_count) {
        out->kind = MENU_GEN_CELL_FIELD;
        out->index = (uint8_t)at;
        return 1u;
    }
    at = (uint16_t)(at - d->field_count);
    if (at < d->fixed_count) {
        out->kind = MENU_GEN_CELL_FIXED;
        out->index = (uint8_t)at;
        return 1u;
    }
    at = (uint16_t)(at - d->fixed_count);
    if (at == 0u) {
        out->kind = MENU_GEN_CELL_ATO;
        return 1u;
    }
    if (at == 1u) {
        out->kind = MENU_GEN_CELL_COMMIT;
        return 1u;
    }
    return 0u;
}

uint16_t menuGenerator_cellValue(const menuGenerator_cell_t *cell)
{
    uint8_t lanes[GEN_LANES];

    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE:
        return menuGenerator_typeEdit ? menuGenerator_typeCandidate : mg_type();
    case MENU_GEN_CELL_FIELD:
        mg_lanes(mg_scene(), mg_track(), menuGenerator_showMorphView, lanes);
        return gen_fieldGet(&mg_desc()->fields[cell->index], lanes);
    case MENU_GEN_CELL_FIXED:
        return scene_getGenFixed(mg_scene(), mg_track(), cell->index);
    case MENU_GEN_CELL_ATO:
        return scene_getGenAto(mg_scene(), mg_track());
    default:
        return 0u;
    }
}

void menuGenerator_clampValue(const menuGenerator_cell_t *cell, uint16_t *value)
{
    uint16_t max = 0u;

    switch (cell->kind) {
    case MENU_GEN_CELL_FIELD:
        max = (uint16_t)(mg_desc()->fields[cell->index].count - 1u);
        break;
    case MENU_GEN_CELL_FIXED:
        max = (uint16_t)(mg_desc()->fixed[cell->index].count - 1u);
        break;
    case MENU_GEN_CELL_ATO:
        max = 1u;
        break;
    case MENU_GEN_CELL_TYPE:
        max = (uint16_t)(GEN_TYPE_COUNT - 1u);
        break;
    default:
        break;
    }
    if (*value > max)
        *value = max;
}

/*
 * Commit a field value (S106 P1; plan §5.2, Q9, R12, G30).
 *
 * What: for every Scene in bank_editTargetMask() whose track has the active
 * Scene's type, rewrites the field's bits in that Scene's Normal lanes (or
 * Morph lanes in the Morph view) through scene_setGenLane*(). Then, for the
 * active Scene's lanes it touched: the R12 clear (the step overlay and its
 * restore bit), and in LATCH/OVERDUB the live-record report of each lane
 * (liveRec_paramIn(), panel source 0 or MIDI), which records to rtk as every
 * menu edit does. Morph-view edits are not recorded (as menu.c's
 * menu_liveRecRecordCell()). Returns nonzero when a byte changed.
 */
static uint8_t mg_commitField(uint8_t track, uint8_t type, uint8_t field,
                              uint8_t value, uint8_t panel)
{
    const gen_type_desc_t *d = gen_typeDesc(type);
    const uint8_t morph = (uint8_t)(panel && menuGenerator_showMorphView);
    const uint32_t mask = bank_editTargetMask();
    uint8_t touchedActive = 0u;
    uint8_t changed = 0u;
    uint8_t m;
    uint8_t l;

    if (field >= d->field_count)
        return 0u;
    for (m = 0u; m < SCENE_SLOT_TOTAL; m++) {
        uint8_t lanes[GEN_LANES];
        uint8_t before[GEN_LANES];
        uint8_t touched;

        if (((mask >> m) & 1u) == 0u || scene_getGenType(m, track) != type)
            continue;
        mg_lanes(m, track, morph, lanes);
        memcpy(before, lanes, GEN_LANES);
        touched = gen_fieldSet(&d->fields[field], value, lanes);
        for (l = 0u; l < GEN_LANES; l++) {
            if (((touched >> l) & 1u) == 0u || lanes[l] == before[l])
                continue;
            if (morph)
                scene_setGenLaneMorph(m, track, l, lanes[l]);
            else
                scene_setGenLane(m, track, l, lanes[l]);
            changed = 1u;
        }
        if (m == mg_scene())
            touchedActive = touched;
    }
    for (l = 0u; l < GEN_LANES; l++) {
        const uint16_t id = sceneModTarget_genLaneId(track, l);
        uint8_t index;

        if (((touchedActive >> l) & 1u) == 0u)
            continue;
        if (!morph) {
            gen_clearStepOverride(track, l);
            if (sceneModTarget_indexFromId(id, &index))
                seq_clearSceneAutomationBit(index);
            liveRec_paramIn(id, panel ? 0u : LIVEREC_SRC_MIDI);
        }
    }
    return changed;
}

uint8_t menuGenerator_cellCommit(const menuGenerator_cell_t *cell,
                                 uint16_t value, uint8_t panel)
{
    const uint8_t track = mg_track();
    const uint32_t mask = bank_editTargetMask();
    uint8_t m;

    switch (cell->kind) {
    case MENU_GEN_CELL_FIELD:
        return mg_commitField(track, mg_type(), cell->index, (uint8_t)value,
                              panel);
    case MENU_GEN_CELL_FIXED:
        for (m = 0u; m < SCENE_SLOT_TOTAL; m++)
            if (((mask >> m) & 1u) && scene_getGenType(m, track) == mg_type())
                scene_setGenFixed(m, track, cell->index, (uint8_t)value);
        return 1u;
    case MENU_GEN_CELL_ATO:
        for (m = 0u; m < SCENE_SLOT_TOTAL; m++)
            if ((mask >> m) & 1u)
                scene_setGenAto(m, track, (uint8_t)(value != 0u));
        return 1u;
    default:
        return 0u;   /* `gen` commits on click-out; `cmt` acts on click */
    }
}

uint8_t menuGenerator_formatValue3(const menuGenerator_cell_t *cell,
                                   uint8_t value, char *dst)
{
    const gen_type_desc_t *d = mg_desc();
    const gen_field_desc_t *f = 0;

    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE:
        mg_copyField(dst, gen_typeDesc(value)->short3, 3u);
        return 1u;
    case MENU_GEN_CELL_ATO:
        mg_copyField(dst, value ? "on" : menuText_off, 3u);
        return 1u;
    case MENU_GEN_CELL_COMMIT:
        mg_copyField(dst, (menuGenerator_commitState == 1u) ? "..." :
                          (menuGenerator_commitState == 2u) ? " --" :
                          menuText_ok, 3u);
        return 1u;
    case MENU_GEN_CELL_FIELD:
        f = &d->fields[cell->index];
        break;
    case MENU_GEN_CELL_FIXED:
        f = &d->fixed[cell->index];
        break;
    default:
        return 0u;
    }
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    if (f->names) {
        mg_copyField(dst, f->names[value], 3u);
    } else {
        numtostrpu(dst, f->numbers ? f->numbers[value] : value, ' ');
    }
    return 1u;
}

void menuGenerator_shortName(const menuGenerator_cell_t *cell, char *dst)
{
    const gen_type_desc_t *d = mg_desc();

    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE:   mg_copyField(dst, "gen", 3u); break;
    case MENU_GEN_CELL_FIELD:  mg_copyField(dst, d->fields[cell->index].name3, 3u); break;
    case MENU_GEN_CELL_FIXED:  mg_copyField(dst, d->fixed[cell->index].name3, 3u); break;
    case MENU_GEN_CELL_ATO:    mg_copyField(dst, "ato", 3u); break;
    case MENU_GEN_CELL_COMMIT: mg_copyField(dst, "cmt", 3u); break;
    default:                   mg_copyField(dst, "", 3u); break;
    }
}

/*
 * The clicked-in view (S106 P1; plan §5.2, G13).
 *
 * `gen`: row 0 "Generatr" / "Type", row 1 the candidate's 8-letter name
 * and its 3-letter name at column 13. A field: row 0 the type's name /
 * the field's long name, row 1 the value text at column 13. `ato`, `cmt`:
 * row 0 "Generatr" / "ReadAuto" or "Commit"; `cmt` shows the Load/Save
 * arrow and `ok` (menu.c:14358-14364 idiom). Returns 1 when painted.
 */
uint8_t menuGenerator_paintEditView(const menuGenerator_cell_t *cell)
{
    const gen_type_desc_t *d = mg_desc();
    char v3[3];

    memset(&editDisplayBuffer[0][0], ' ', 16u);
    memset(&editDisplayBuffer[1][0], ' ', 16u);
    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE: {
        const gen_type_desc_t *c = gen_typeDesc(
            (uint8_t)menuGenerator_cellValue(cell));

        mg_copyField(&editDisplayBuffer[0][0], "Generatr", 8u);
        mg_copyField(&editDisplayBuffer[0][8], "Type", 8u);
        mg_copyField(&editDisplayBuffer[1][0], c->full8, 8u);
        mg_copyField(&editDisplayBuffer[1][13], c->short3, 3u);
        return 1u; }
    case MENU_GEN_CELL_FIELD:
        mg_copyField(&editDisplayBuffer[0][0], d->full8, 8u);
        mg_copyField(&editDisplayBuffer[0][8], d->fields[cell->index].long8, 8u);
        break;
    case MENU_GEN_CELL_FIXED:
        mg_copyField(&editDisplayBuffer[0][0], d->full8, 8u);
        mg_copyField(&editDisplayBuffer[0][8], d->fixed[cell->index].long8, 8u);
        break;
    case MENU_GEN_CELL_ATO:
        mg_copyField(&editDisplayBuffer[0][0], "Generatr", 8u);
        mg_copyField(&editDisplayBuffer[0][8], "ReadAuto", 8u);
        break;
    case MENU_GEN_CELL_COMMIT:
        mg_copyField(&editDisplayBuffer[0][0], "Generatr", 8u);
        mg_copyField(&editDisplayBuffer[0][8], "Commit", 8u);
        editDisplayBuffer[1][13] = ARROW_SIGN;
        mg_copyField(&editDisplayBuffer[1][14], menuText_ok, 2u);
        return 1u;
    default:
        return 0u;
    }
    (void)menuGenerator_formatValue3(cell,
                                     (uint8_t)menuGenerator_cellValue(cell), v3);
    memcpy(&editDisplayBuffer[1][13], v3, 3u);
    return 1u;
}

/*
 * The `gen` transaction and the `cmt` action (S106 P1; plan §5.2, §5.5).
 *
 * `gen`: click-in opens a browse on the current type; turning steps the
 * candidate without wrapping (menuGenerator_typeBrowse()); click-out commits
 * only a changed type. For every Scene in the edit mask it then writes the
 * type (scene_setGenType(); ato kept) and the new type's default lanes,
 * Morph lanes and fixed bytes (plan Q6), and returns REPAIR (the cell list
 * changed). `cmt`: a click-in requests the commit job (gen_requestCommit(),
 * step 10) and returns EXIT_EDIT, so the click is one action; a refusal
 * shows " --" (FQ2/FQ4).
 */
uint8_t menuGenerator_editModeChanged(uint8_t edit_active,
                                      const menuGenerator_cell_t *cell)
{
    if (edit_active) {
        if (cell && cell->kind == MENU_GEN_CELL_TYPE) {
            menuGenerator_typeEdit = 1u;
            menuGenerator_typeCandidate = mg_type();
        } else if (cell && cell->kind == MENU_GEN_CELL_COMMIT) {
            menuGenerator_commitState =
                gen_requestCommit(mg_track(), mg_scene()) ? 1u : 2u;
            return (uint8_t)(MENU_GEN_ACT_EXIT_EDIT | MENU_GEN_ACT_REPAINT);
        }
        return 0u;
    }
    if (!menuGenerator_typeEdit)
        return 0u;
    menuGenerator_typeEdit = 0u;
    if (menuGenerator_typeCandidate == mg_type())
        return MENU_GEN_ACT_REPAIR;
    {
        const uint8_t track = mg_track();
        const uint8_t type = menuGenerator_typeCandidate;
        const uint32_t mask = bank_editTargetMask();
        uint8_t lanes[GEN_LANES];
        uint8_t fixed[GEN_FIXED_PARAMS];
        uint8_t m, l;

        gen_typeDefaults(type, lanes, fixed);
        for (m = 0u; m < SCENE_SLOT_TOTAL; m++) {
            if (((mask >> m) & 1u) == 0u)
                continue;
            scene_setGenType(m, track, type);
            for (l = 0u; l < GEN_LANES; l++) {
                scene_setGenLane(m, track, l, lanes[l]);
                scene_setGenLaneMorph(m, track, l, lanes[l]);
            }
            for (l = 0u; l < GEN_FIXED_PARAMS; l++)
                scene_setGenFixed(m, track, l, fixed[l]);
        }
        menuGenerator_lastType = type;
    }
    return (uint8_t)(MENU_GEN_ACT_REPAIR | MENU_GEN_ACT_LEDS);
}

void menuGenerator_typeBrowse(int8_t inc)
{
    if (!menuGenerator_typeEdit)
        return;
    if (inc > 0 && menuGenerator_typeCandidate + 1u < GEN_TYPE_COUNT)
        menuGenerator_typeCandidate++;
    else if (inc < 0 && menuGenerator_typeCandidate > 0u)
        menuGenerator_typeCandidate--;
}

void menuGenerator_setShowMorph(uint8_t on)  { menuGenerator_showMorphView = (uint8_t)(on != 0u); }
uint8_t menuGenerator_showMorph(void)        { return menuGenerator_showMorphView; }

/*
 * Per-pass page service (S106 P1).
 *
 * What: a rebuild of the active track repaints the SEQ row; a type change
 * from elsewhere (AutoSave restore, MIDI-driven copy, Scene switch) repairs
 * the cursor; a finished commit (gen_commitState(), step 10) clears the
 * "..." state. Output: MENU_GEN_ACT_* bits for menu.c.
 */
uint8_t menuGenerator_service(void)
{
    uint8_t act = 0u;
    const uint8_t type = mg_type();

    if ((gen_takeUiChanged() >> mg_track()) & 1u || !menuGenerator_ledValid)
        act |= MENU_GEN_ACT_LEDS;
    if (type != menuGenerator_lastType && !menuGenerator_typeEdit) {
        menuGenerator_lastType = type;
        act |= (uint8_t)(MENU_GEN_ACT_REPAIR | MENU_GEN_ACT_REPAINT);
    }
    /*
     * A finished commit sets the type off (G42). If the type is still on
     * when the job is gone, the job refused at its start (the Scene switched
     * or the type changed while queued): show "--" (SD15).
     */
    if (menuGenerator_commitState == 1u && !gen_commitRunning()) {
        menuGenerator_commitState = (type == GEN_TYPE_OFF) ? 0u : 2u;
        act |= MENU_GEN_ACT_REPAINT;
    }
    return act;
}

/*
 * The SEQ row: the generated output of the active track for the viewed bar
 * (S106 P1; plan G29, §5.4). Every other mode shows the Pattern (unchanged).
 * The chase is drawn by the ledHandler chase layer (M-8).
 */
void menuGenerator_renderSeqLeds(void)
{
    const uint8_t track = mg_track();
    const uint8_t start = (uint8_t)(menu_currentBar * NUM_STEPS_PER_BAR);
    uint8_t i;

    for (i = 0u; i < NUM_STEPS_PER_BAR; i++)
        led_setValue(gen_outputBit(track, (uint8_t)(start + i)),
                     (uint8_t)(LED_STEP1 + i));
    menuGenerator_ledValid = 1u;
}

void menuGenerator_onTrackChanged(void)
{
    menuGenerator_typeEdit = 0u;
    menuGenerator_commitState = 0u;
    menuGenerator_lastType = mg_type();
    menuGenerator_ledValid = 0u;
}

uint8_t menuGenerator_fieldLanes(const menuGenerator_cell_t *cell,
                                 uint16_t ids[2])
{
    const gen_field_desc_t *f;
    uint8_t p;

    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    f = &mg_desc()->fields[cell->index];
    for (p = 0u; p < f->parts && p < 2u; p++)
        ids[p] = sceneModTarget_genLaneId(mg_track(), f->part[p].lane);
    return f->parts;
}

uint8_t menuGenerator_heldValue(const menuGenerator_cell_t *cell,
                                const uint8_t seed[4], int16_t delta)
{
    const gen_field_desc_t *f;
    int16_t v;

    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    f = &mg_desc()->fields[cell->index];
    v = (int16_t)((int16_t)gen_fieldGet(f, seed) + delta);
    if (v < 0)
        v = 0;
    if (v >= (int16_t)f->count)
        v = (int16_t)(f->count - 1u);
    return (uint8_t)v;
}

uint8_t menuGenerator_heldPut(const menuGenerator_cell_t *cell, uint8_t value,
                              uint8_t lanes[4])
{
    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    return gen_fieldSet(&mg_desc()->fields[cell->index], value, lanes);
}

uint8_t menuGenerator_learnTag(const menuGenerator_cell_t *cell)
{
    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    return (uint8_t)(0x80u | ((mg_type() & 0x0Fu) << 3u) | (cell->index & 7u));
}

uint8_t menuGenerator_commitFieldFromMidi(uint8_t track, uint8_t type,
                                          uint8_t field, uint8_t value7)
{
    const gen_type_desc_t *d = gen_typeDesc(type);

    if (track >= NUM_TRACKS ||
        scene_getGenType(scene_getActiveIndex(), track) != type ||
        field >= d->field_count)
        return 0u;
    /* Scale 0..127 onto 0..count-1 (the field's own range). */
    return mg_commitField(track, type, field,
        (uint8_t)(((uint16_t)value7 * d->fields[field].count) / 128u), 0u);
}
