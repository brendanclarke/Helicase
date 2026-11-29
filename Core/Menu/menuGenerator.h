/*
 * Core/Menu/menuGenerator.h - the Generator page owner (S106 P1).
 *
 * What: resolves the Generator page's cells for the active track (the
 * `gen` type cell, the type's field cells, its fixed cells, `ato` and the
 * `cmt` commit cell), their values, names, clamps and commits, the `gen`
 * browse transaction, the SHIFT Morph view, the commit action and the SEQ
 * row (the generated output, plan G29).
 * Why a module: as menuEffects.c, so menu.c keeps only the generic renderer,
 * encoder and pot plumbing and delegates through MENU_CELL_GENERATOR.
 * Layout (schedule SD1): linear cell index L = sub_page * 8 + position;
 * L 0 = gen, 1..F = fields, then fixed, then ato, then cmt. For the arp:
 * SELECT 1 = gen in1 in2 in3 | oct dir vel stp, SELECT 2 = nln ato cmt.
 * Type off shows `gen` only (plan G12).
 * Scene: the active Scene (scene_getActiveIndex()); edits fan out through
 * bank_editTargetMask() to the Scenes whose track has the same type (Q9,
 * schedule SD2). Track: menu_getActiveVoice().
 * Context: foreground only. Affiliates: menu.c (GENERATOR_PAGE branches),
 * GeneratorEngine.c, buttonHandler.c (mode 6), MidiLearn.c (field rows).
 */
#ifndef MENU_GENERATOR_H_
#define MENU_GENERATOR_H_

#include <stdint.h>

typedef enum {
    MENU_GEN_CELL_NONE = 0,
    MENU_GEN_CELL_TYPE,      /* `gen`: browse on click-in, commit on click-out */
    MENU_GEN_CELL_FIELD,     /* index = field 0..field_count-1 */
    MENU_GEN_CELL_FIXED,     /* index = fixed 0..fixed_count-1 */
    MENU_GEN_CELL_ATO,       /* `ato` */
    MENU_GEN_CELL_COMMIT     /* `cmt`: click starts the commit job */
} menuGenerator_cell_kind_t;

typedef struct {
    uint8_t kind;
    uint8_t index;
} menuGenerator_cell_t;

/* menuGenerator_editModeChanged() / _service() action bits. */
#define MENU_GEN_ACT_REPAIR     0x01u   /* layout changed: reset the cursor */
#define MENU_GEN_ACT_EXIT_EDIT  0x02u   /* leave the clicked-in view */
#define MENU_GEN_ACT_REPAINT    0x04u   /* repaint the page */
#define MENU_GEN_ACT_LEDS       0x08u   /* repaint the SEQ row */

void menuGenerator_enter(void);
void menuGenerator_leave(void);
uint8_t menuGenerator_resolveCell(uint8_t sub_page, uint8_t position,
                                  menuGenerator_cell_t *out);
uint16_t menuGenerator_cellValue(const menuGenerator_cell_t *cell);
void menuGenerator_clampValue(const menuGenerator_cell_t *cell, uint16_t *value);
uint8_t menuGenerator_cellCommit(const menuGenerator_cell_t *cell,
                                 uint16_t value, uint8_t panel);
uint8_t menuGenerator_formatValue3(const menuGenerator_cell_t *cell,
                                   uint8_t value, char *dst);
void menuGenerator_shortName(const menuGenerator_cell_t *cell, char *dst);
uint8_t menuGenerator_paintEditView(const menuGenerator_cell_t *cell);
uint8_t menuGenerator_editModeChanged(uint8_t edit_active,
                                      const menuGenerator_cell_t *cell);
void menuGenerator_typeBrowse(int8_t inc);
void menuGenerator_setShowMorph(uint8_t on);
uint8_t menuGenerator_showMorph(void);
uint8_t menuGenerator_service(void);
void menuGenerator_renderSeqLeds(void);
void menuGenerator_onTrackChanged(void);

/*
 * Field lanes and held-step edits (menu.c's gn_* overlay family).
 * menuGenerator_fieldLanes(): the Scene target IDs of a field's one or two
 *   lanes (ids[0] = part 0); returns the count (0 for non-field cells).
 * menuGenerator_heldValue(): the field's new value: its value in the seed
 *   image `seed` (the newest held step's stored lanes, else the effective
 *   lanes) plus `delta`, clamped to the field's range.
 * menuGenerator_heldPut(): writes `value` into the field's bits of one held
 *   step's own lane image `lanes` (that step's stored lanes, else the
 *   effective lanes) and returns the mask of the lanes it touched. The caller
 *   applies it to each held step separately, so a lane shared with another
 *   field keeps that step's own bits of the other field (plan Q16).
 */
uint8_t menuGenerator_fieldLanes(const menuGenerator_cell_t *cell,
                                 uint16_t ids[2]);
uint8_t menuGenerator_heldValue(const menuGenerator_cell_t *cell,
                                const uint8_t seed[4], int16_t delta);
uint8_t menuGenerator_heldPut(const menuGenerator_cell_t *cell, uint8_t value,
                              uint8_t lanes[4]);

/*
 * MIDI Learn of a field (plan G33, FQ11; schedule SD6).
 * menuGenerator_learnTag(): 0x80 | type << 3 | field for a field cell, else
 *   0. MidiLearn stores it in a Scene row's type byte.
 * menuGenerator_commitFieldFromMidi(): a CC on a field row: the 7-bit value
 *   scaled onto the field's range, committed as a menu edit (fan-out, R12,
 *   recording) on `track`; refused when the track's type is not `type`.
 */
uint8_t menuGenerator_learnTag(const menuGenerator_cell_t *cell);
uint8_t menuGenerator_commitFieldFromMidi(uint8_t track, uint8_t type,
                                          uint8_t field, uint8_t value7);

#endif /* MENU_GENERATOR_H_ */
