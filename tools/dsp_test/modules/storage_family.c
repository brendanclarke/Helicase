/*
 * storage_family.c - host laws SF-* for one file type per Colloid / Alkaline
 * family (S107 P2).
 *
 * What:       compiles the extracted firmware text (build/gen/sf_*.c / .h:
 *             the registry object and the file family table with their
 *             accessors, the reset seed, the Instrument file parser and
 *             writer, the AutoSave stored-cell rule and record apply, the
 *             per-folder name cache) over host stand-ins for the types the
 *             64-bit host can't take from the firmware headers
 *             (ParamDescriptor holds a pointer) and for the other eight
 *             types' tables, and checks:
 *               SF-FAM        clx -> col, alx -> alk, every other type
 *                             itself; storage rows 63 / 63 / 35 / 35 and the
 *                             own count elsewhere; a member's registry row
 *                             has the root's extension, folder and table;
 *               SF-NAME       the built extension is the family's; ".col"
 *                             matches clx, ".clx" matches nothing;
 *               SF-HDR        the writer's header is the root token; the
 *                             parser takes only the expected family's root;
 *               SF-SEED       every family member's reset seeds 0/40/0/64
 *                             in all three images; other types untouched;
 *               SF-HOLD-LOAD  a Basic slot stores an Advanced file's effect
 *                             rows, with and without a [morph] section;
 *               SF-HOLD-SAVE  it writes them back as loaded, on a Morph Save
 *                             too, and a load / save round trip is stable;
 *               SF-HOLD-USE   the use-scope lookups don't reach a held row;
 *               SF-HOLD-AS    AutoSave stores, restores and bounds the held
 *                             cells;
 *               SF-KIT        a clx Kit member must be a .col file;
 *               SF-CACHE      the name cache is per folder.
 * Why:        a Basic Colloid / Alkaline must carry an Advanced file's effect
 *             through load, AutoSave and save unchanged without ever using
 *             it (R-HOLD), and both classes must share one folder and file.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test storage_family.
 * Affiliates: InstrumentManager.c/.h, ColloidParameters.c/.h,
 *             AlkalineParameters.c/.h, storageTypes.c/.h, Autosave.c/.h,
 *             filesystem.c, S107_P2_COLLOID_ALKALINE_COMBI_FILE.md §6.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>

/* --- firmware enums and macros (extracted) ---------------------------- */
#include "sf_imh.h"
typedef uint8_t instrument_param_value_t;   /* InstrumentManager.h, one line */
#include "sf_scene.h"
#include "sf_colh.h"
#include "sf_alkh.h"

/* --- stand-ins for the types the host can't take from the headers ----- */
typedef struct {
    const char *file_key;
    uint8_t flags;
    struct { instrument_binding_kind_t kind; } runtime;
} ParamDescriptor;
typedef struct { uint8_t descriptor_index[16]; } instrument_menu_page_t;
typedef struct {                 /* field order as InstrumentManager.h */
    instrument_type_t type;
    const char *type_text;
    const char *display_label;
    const char *extension;
    const char *storage_directory;
    uint8_t type_flags;
    const ParamDescriptor *descriptors;
    uint8_t descriptor_count;
    const instrument_menu_page_t *menu_pages;
    uint8_t menu_page_count;
    uint8_t switch_row_plus1;
} instrument_registry_entry_t;
typedef instrument_type_t storage_instrument_type_t;

/* The other eight types' rows: three-row stand-in tables. */
#define SF_OTHER_ROWS 3u
#define SF_STUB(lc)                                                      \
    static const char lc##_instrument_display_label[] = #lc;              \
    static ParamDescriptor lc##_param_descriptors[SF_OTHER_ROWS];        \
    static const instrument_menu_page_t lc##_menu_pages[1];
SF_STUB(drum) SF_STUB(snare) SF_STUB(cymbal) SF_STUB(hihat)
SF_STUB(tetrakt) SF_STUB(katran)
#define DRUM_INSTRUMENT_TYPE_FLAGS     1u
#define DRUM_PARAM_DESCRIPTOR_COUNT    SF_OTHER_ROWS
#define DRUM_MENU_PAGE_COUNT           1u
#define SNARE_INSTRUMENT_TYPE_FLAGS    1u
#define SNARE_PARAM_DESCRIPTOR_COUNT   SF_OTHER_ROWS
#define SNARE_MENU_PAGE_COUNT          1u
#define CYMBAL_INSTRUMENT_TYPE_FLAGS   1u
#define CYMBAL_PARAM_DESCRIPTOR_COUNT  SF_OTHER_ROWS
#define CYMBAL_MENU_PAGE_COUNT         1u
#define HIHAT_INSTRUMENT_TYPE_FLAGS    1u
#define HIHAT_PARAM_DESCRIPTOR_COUNT   SF_OTHER_ROWS
#define HIHAT_MENU_PAGE_COUNT          1u
#define TETRAKT_INSTRUMENT_TYPE_FLAGS  1u
#define TETRAKT_PARAM_DESCRIPTOR_COUNT SF_OTHER_ROWS
#define TETRAKT_MENU_PAGE_COUNT        1u
#define TETRAKT_PARAM_LAYER_ON_INDEX   0u
#define KATRAN_INSTRUMENT_TYPE_FLAGS   1u
#define KATRAN_PARAM_DESCRIPTOR_COUNT  SF_OTHER_ROWS
#define KATRAN_MENU_PAGE_COUNT         1u
/* S109: the Spc tone rows' real firmware indices (the reset seed table). */
#define DRUM_IDX_SPC_TONE    45u
#define SNARE_IDX_SPC_TONE   42u
#define CYMBAL_IDX_SPC_TONE  43u
#define HIHAT_IDX_SPC_TONE   43u

/* The two families' shared tables: the real row counts (extracted), keys
 * filled in main(): own rows "c00".. / "a00".., then the four fx_* rows. */
static ParamDescriptor colloid_param_descriptors[COLLOID_ADV_PARAM_DESCRIPTOR_COUNT];
static ParamDescriptor alkaline_param_descriptors[ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT];
static const char colloid_instrument_display_label[] = "Colloid";
static const char colloid_adv_instrument_display_label[] = "ColAdv";
static const char alkaline_instrument_display_label[] = "Alkaline";
static const char alkaline_adv_instrument_display_label[] = "AlkAdv";
static const instrument_menu_page_t colloid_menu_pages[1];
static const instrument_menu_page_t colloid_adv_menu_pages[1];
static const instrument_menu_page_t alkaline_menu_pages[1];
static const instrument_menu_page_t alkaline_adv_menu_pages[1];
#define COLLOID_INSTRUMENT_TYPE_FLAGS      1u
#define COLLOID_ADV_INSTRUMENT_TYPE_FLAGS  2u
#define COLLOID_MENU_PAGE_COUNT            1u
#define ALKALINE_INSTRUMENT_TYPE_FLAGS     1u
#define ALKALINE_ADV_INSTRUMENT_TYPE_FLAGS 2u
#define ALKALINE_MENU_PAGE_COUNT           1u

/* AutoSave: one Scene's Kit; filesystem: the shared name cache. */
#include "sf_ash.h"
typedef struct { struct { kit_instrument_slot_t instruments[6]; } kit; } scene_t;
static scene_t host_scenes[AUTOSAVE_SCENE_COUNT];
static scene_t *scene_get(uint8_t index)
{
    return (index < AUTOSAVE_SCENE_COUNT) ? &host_scenes[index] : NULL;
}
enum { FS_NAME_CACHE_NONE = 0, FS_NAME_CACHE_INSTRUMENT = 1 };
enum { FS_STATUS_IDLE = 0, FS_STATUS_BUSY = 1 };
#define FS_LIBRARY_NAME_CACHE_MAX 1000u
static uint8_t fs_list_cache_kind;
static instrument_type_t fs_list_cache_type = INSTRUMENT_TYPE_UNKNOWN;
static uint16_t fs_list_cache_count;
static char fs_list_cache_name[FS_LIBRARY_NAME_CACHE_MAX][9];
static uint8_t status;
static int8_t fat_compareDisplayName(const char *a, const char *b,
                                     bool case_sensitive)
{
    int r = case_sensitive ? strcmp(a, b) : strcasecmp(a, b);
    return (int8_t)((r > 0) - (r < 0));
}

/* --- the firmware text under test (extracted) ------------------------- */
#include "sf_sth.h"
#include "sf_colc.c"
#include "sf_alkc.c"
#include "sf_im.c"
#include "sf_st.c"
#include "sf_as.c"
#include "sf_fs.c"

static unsigned failures;
#define CHECK(law, cond) do { if (!(cond)) { \
    printf("FAIL %s: %s (line %d)\n", law, #cond, __LINE__); failures++; } } while (0)

static char col_keys[COLLOID_PARAM_DESCRIPTOR_COUNT][8];
static char alk_keys[ALKALINE_PARAM_DESCRIPTOR_COUNT][8];
static char other_keys[SF_OTHER_ROWS][4];

/* Own rows: morphable, except row 0 (a selector-like single-endpoint row);
 * then fx_type (not morphable) and fx_rate / fx_depth / fx_mix (morphable),
 * the flags of the @advanced-rows macros. */
static void fill_table(ParamDescriptor *t, uint8_t own, uint8_t rows,
                       char (*keys)[8], char prefix)
{
    static const char *const fx[4] = { "fx_type", "fx_rate", "fx_depth", "fx_mix" };
    uint8_t i;

    for (i = 0u; i < own; i++) {
        snprintf(keys[i], 8, "%c%02u", prefix, (unsigned)i);
        t[i].file_key = keys[i];
        t[i].flags = (i == 0u) ? 0u : INSTRUMENT_PARAM_FLAG_MORPHABLE;
    }
    for (i = own; i < rows; i++) {
        t[i].file_key = fx[i - own];
        t[i].flags = (i == own) ? 0u : INSTRUMENT_PARAM_FLAG_MORPHABLE;
    }
}

static void setup(void)
{
    ParamDescriptor *others[] = { drum_param_descriptors, snare_param_descriptors,
                                  cymbal_param_descriptors, hihat_param_descriptors,
                                  tetrakt_param_descriptors, katran_param_descriptors };
    uint8_t t, i;

    fill_table(colloid_param_descriptors, COLLOID_PARAM_DESCRIPTOR_COUNT,
               COLLOID_ADV_PARAM_DESCRIPTOR_COUNT, col_keys, 'c');
    fill_table(alkaline_param_descriptors, ALKALINE_PARAM_DESCRIPTOR_COUNT,
               ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT, alk_keys, 'a');
    for (i = 0u; i < SF_OTHER_ROWS; i++)
        snprintf(other_keys[i], sizeof(other_keys[i]), "k%u", (unsigned)i);
    for (t = 0u; t < 6u; t++)
        for (i = 0u; i < SF_OTHER_ROWS; i++) {
            others[t][i].file_key = other_keys[i];
            others[t][i].flags = INSTRUMENT_PARAM_FLAG_MORPHABLE;
        }
}

/* Parse a NUL-separated list of lines into a freshly reset slot. */
static storage_status_t load(kit_instrument_slot_t *slot, instrument_type_t type,
                             const char *const *lines, unsigned n)
{
    storage_instrument_state_t st;
    unsigned i;

    instrumentManager_resetSlot(slot, type);
    storage_instrumentStateInit(&st, type, 1u);
    for (i = 0u; i < n; i++) {
        storage_status_t r = storage_instrumentParseLine(&st, lines[i], slot);
        if (r != STORAGE_STATUS_OK)
            return r;
    }
    return storage_instrumentFinalize(&st);
}

/* Write a slot through the firmware writer into one text buffer. */
static void save(const kit_instrument_slot_t *slot, instrument_type_t type,
                 storage_instrument_save_mode_t mode, uint8_t amount,
                 char *out, size_t cap)
{
    storage_instrument_write_view_t view = { slot, type, 1u, amount, mode };
    char line[96];
    uint16_t idx;

    out[0] = '\0';
    for (idx = 0u; storage_formatInstrumentLineView(line, sizeof(line), &view, idx); idx++)
        strncat(out, line, cap - strlen(out) - 1u);
}

/* Split a writer buffer into lines (newlines removed) for the parser. */
static unsigned split(char *text, const char **lines, unsigned cap)
{
    unsigned n = 0u;
    char *p = text;

    while (*p && n < cap) {
        char *nl = strchr(p, '\n');
        lines[n++] = p;
        if (!nl)
            break;
        *nl = '\0';
        p = nl + 1;
    }
    return n;
}

/* Value of key=... inside one section of a writer buffer, or -1. */
static int value_in(const char *text, const char *section, const char *key)
{
    const char *s = strstr(text, section);
    char pat[40];
    const char *k;

    if (!s)
        return -1;
    snprintf(pat, sizeof(pat), "\n%s=", key);
    k = strstr(s, pat);
    if (!k)
        return -1;
    if (strcmp(section, "[params]") == 0) {
        const char *m = strstr(s, "[morph]");
        if (m && k > m)
            return -1;
    }
    return atoi(k + strlen(pat));
}

static unsigned count_lines(const char *from, const char *to)
{
    unsigned n = 0u;

    for (; from < to && *from; from++)
        n += (*from == '=');
    return n;
}

int main(void)
{
    static kit_instrument_slot_t slot, again;
    static char text[8192], text2[8192], scratch[8192];
    const char *lines[160];
    char adv[160][24];
    unsigned n, i;
    const instrument_type_t col = INSTRUMENT_TYPE_COL, clx = INSTRUMENT_TYPE_CLX;
    const instrument_type_t alk = INSTRUMENT_TYPE_ALK, alx = INSTRUMENT_TYPE_ALX;
    const uint8_t C0 = COLLOID_PARAM_DESCRIPTOR_COUNT;   /* 59: fx_type */
    const uint8_t A0 = ALKALINE_PARAM_DESCRIPTOR_COUNT;  /* 31: fx_type */

    setup();

    /* SF-FAM */
    CHECK("SF-FAM", instrumentManager_typeFileFamily(clx) == col);
    CHECK("SF-FAM", instrumentManager_typeFileFamily(alx) == alk);
    for (i = 0u; i < INSTRUMENT_TYPE_UNKNOWN; i++)
        if (i != clx && i != alx)
            CHECK("SF-FAM", instrumentManager_typeFileFamily((instrument_type_t)i) == i);
    CHECK("SF-FAM", instrumentManager_typeFileFamily(INSTRUMENT_TYPE_UNKNOWN) ==
                    INSTRUMENT_TYPE_UNKNOWN);
    CHECK("SF-FAM", instrumentManager_storageRowCount(col) == 63u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(clx) == 63u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(alk) == 35u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(alx) == 35u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(INSTRUMENT_TYPE_DRM) == SF_OTHER_ROWS);
    CHECK("SF-FAM", instrumentManager_storageRowCount(INSTRUMENT_TYPE_UNKNOWN) == 0u);
    for (i = 0u; i < INSTRUMENT_TYPE_UNKNOWN; i++) {
        const instrument_registry_entry_t *m = instrumentManager_registryEntry((instrument_type_t)i);
        const instrument_registry_entry_t *r = instrumentManager_registryEntry(
            instrumentManager_typeFileFamily((instrument_type_t)i));
        CHECK("SF-FAM", m && r && m->descriptors == r->descriptors);
        CHECK("SF-FAM", m && r && strcmp(m->extension, r->extension) == 0);
        CHECK("SF-FAM", m && r && strcmp(m->storage_directory, r->storage_directory) == 0);
        CHECK("SF-FAM", m && r && r->descriptor_count <= m->descriptor_count);
        CHECK("SF-FAM", instrumentManager_typeFileFamily((instrument_type_t)i) <= i);
    }
    CHECK("SF-FAM", strcmp(instrumentManager_storageDirectory(clx), "Colloid") == 0);
    CHECK("SF-FAM", strcmp(instrumentManager_storageDirectory(alx), "Alkaline") == 0);

    /* SF-NAME */
    CHECK("SF-NAME", strcmp(storage_instrumentTypeExtension(clx), "col") == 0);
    CHECK("SF-NAME", strcmp(storage_instrumentTypeExtension(alx), "alk") == 0);
    CHECK("SF-NAME", strcmp(storage_instrumentTypeExtension(INSTRUMENT_TYPE_DRM), "drm") == 0);
    storage_makeSavedInstrumentDisplayFilename(scratch, 32u, "Pad", clx, 1u, 1u);
    CHECK("SF-NAME", strlen(scratch) > 4u &&
                     strcmp(scratch + strlen(scratch) - 4u, ".col") == 0);
    CHECK("SF-NAME", instrumentManager_filenameMatchesType("name1.col", clx) == 1u);
    CHECK("SF-NAME", instrumentManager_filenameMatchesType("name1.clx", clx) == 0u);
    CHECK("SF-NAME", instrumentManager_filenameMatchesType("x.alk", alx) == 1u);

    /* SF-SEED */
    {
        const instrument_type_t fams[4] = { col, clx, alk, alx };
        for (i = 0u; i < 4u; i++) {
            const uint8_t b = (fams[i] == col || fams[i] == clx) ? C0 : A0;
            instrumentManager_resetSlot(&slot, fams[i]);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b] == 0u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 1u] == 40u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 2u] == 0u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 3u] == 64u);
            CHECK("SF-SEED", slot.parameter_images.morph_instrument_parameters[b + 1u] == 40u);
            CHECK("SF-SEED", slot.parameter_images.morph_instrument_parameters[b + 3u] == 64u);
            CHECK("SF-SEED", slot.parameter_images.morph_interpolation[b + 3u] == 64u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 4u] == 0u);
        }
        instrumentManager_resetSlot(&slot, INSTRUMENT_TYPE_DRM);
        for (i = 0u; i < INSTRUMENT_PARAM_COUNT; i++)
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[i] ==
                              ((i == DRUM_IDX_SPC_TONE) ? 63u : 0u));
    }

    /* SF-ROWSEED (S109): a reset of a drum-family type writes 63 at its
     * spc_tone row in all three images; other types keep 0 there. */
    {
        const instrument_type_t fams[4] = { INSTRUMENT_TYPE_DRM, INSTRUMENT_TYPE_SNR,
                                            INSTRUMENT_TYPE_CYM, INSTRUMENT_TYPE_HAT };
        const uint8_t rows[4] = { DRUM_IDX_SPC_TONE, SNARE_IDX_SPC_TONE,
                                  CYMBAL_IDX_SPC_TONE, HIHAT_IDX_SPC_TONE };

        for (i = 0u; i < 4u; i++) {
            instrumentManager_resetSlot(&slot, fams[i]);
            CHECK("SF-ROWSEED", slot.parameter_images.instrument_parameters[rows[i]] == 63u);
            CHECK("SF-ROWSEED",
                  slot.parameter_images.morph_instrument_parameters[rows[i]] == 63u);
            CHECK("SF-ROWSEED", slot.parameter_images.morph_interpolation[rows[i]] == 63u);
        }
        instrumentManager_resetSlot(&slot, INSTRUMENT_TYPE_DRM);
        CHECK("SF-ROWSEED", slot.parameter_images.instrument_parameters[SNARE_IDX_SPC_TONE] == 0u);
    }

    /* SF-HOLD-LOAD: an Advanced file (effect 1/77/2/99, Morph rate 50) into
     * a Basic Colloid. */
    n = 0u;
    lines[n++] = "format=helicase.instrument";
    lines[n++] = "version=1";
    lines[n++] = "type=col";
    lines[n++] = "[params]";
    for (i = 0u; i < C0; i++) {
        snprintf(adv[i], sizeof(adv[i]), "%s=%u", col_keys[i], (unsigned)(i + 1u));
        lines[n++] = adv[i];
    }
    lines[n++] = "fx_type=1";
    lines[n++] = "fx_rate=77";
    lines[n++] = "fx_depth=2";
    lines[n++] = "fx_mix=99";
    lines[n++] = "[morph]";
    lines[n++] = "c05=100";
    lines[n++] = "fx_rate=50";
    lines[n++] = "fx_mix=90";
    CHECK("SF-HOLD-LOAD", load(&slot, col, lines, n) == STORAGE_STATUS_OK);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0] == 1u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0 + 1u] == 77u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0 + 2u] == 2u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0 + 3u] == 99u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.morph_instrument_parameters[C0 + 1u] == 50u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.morph_instrument_parameters[C0 + 3u] == 90u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[5] == 6u);
    CHECK("SF-HOLD-LOAD", load(&again, clx, lines, n) == STORAGE_STATUS_OK);
    CHECK("SF-HOLD-LOAD", memcmp(&again.parameter_images, &slot.parameter_images,
                                 sizeof(slot.parameter_images)) == 0);
    /* no [morph] section: the fallback copies the held morphable rows too */
    CHECK("SF-HOLD-LOAD", load(&again, col, lines, n - 4u) == STORAGE_STATUS_OK);
    storage_instrumentCopyMainToMorphFallback(col, 1u, &again);
    CHECK("SF-HOLD-LOAD", again.parameter_images.morph_instrument_parameters[C0 + 1u] == 77u);
    CHECK("SF-HOLD-LOAD", again.parameter_images.morph_instrument_parameters[C0 + 3u] == 99u);

    /* SF-HDR */
    save(&slot, clx, STORAGE_INSTRUMENT_SAVE_NORMAL, 0u, text, sizeof(text));
    CHECK("SF-HDR", strstr(text, "\ntype=col\n") != NULL);
    {
        const char *hdr[3] = { "format=helicase.instrument", "version=1", "type=clx" };
        CHECK("SF-HDR", load(&again, clx, hdr, 3u) == STORAGE_STATUS_BAD_TYPE);
        CHECK("SF-HDR", load(&again, col, hdr, 3u) == STORAGE_STATUS_BAD_TYPE);
        hdr[2] = "type=alk";
        CHECK("SF-HDR", load(&again, col, hdr, 3u) == STORAGE_STATUS_BAD_TYPE);
        CHECK("SF-HDR", load(&again, alx, hdr, 3u) != STORAGE_STATUS_BAD_TYPE);
    }

    /* SF-HOLD-SAVE */
    save(&slot, col, STORAGE_INSTRUMENT_SAVE_NORMAL, 0u, text, sizeof(text));
    CHECK("SF-HOLD-SAVE", strstr(text, "\ntype=col\n") != NULL);
    CHECK("SF-HOLD-SAVE", count_lines(strstr(text, "[params]"), strstr(text, "[morph]")) == 63u);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_type") == 1);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_rate") == 77);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_depth") == 2);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_mix") == 99);
    CHECK("SF-HOLD-SAVE", value_in(text, "[morph]", "fx_rate") == 50);
    CHECK("SF-HOLD-SAVE", value_in(text, "[morph]", "fx_type") == -1);
    /* Morph Save at half: own morphable rows interpolate, held rows don't */
    save(&slot, col, STORAGE_INSTRUMENT_SAVE_MORPH, 128u, text2, sizeof(text2));
    CHECK("SF-HOLD-SAVE", value_in(text2, "[params]", "c05") != 6);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[params]", "fx_rate") == 77);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[morph]", "fx_rate") == 50);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[params]", "fx_mix") == 99);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[morph]", "fx_mix") == 90);
    /* round trip: load the written file, write it again, byte for byte */
    memcpy(scratch, text, sizeof(scratch));
    n = split(scratch, lines, 160u);
    CHECK("SF-HOLD-SAVE", load(&again, col, lines, n) == STORAGE_STATUS_OK);
    save(&again, col, STORAGE_INSTRUMENT_SAVE_NORMAL, 0u, text2, sizeof(text2));
    CHECK("SF-HOLD-SAVE", strcmp(text, text2) == 0);

    /* SF-HOLD-USE */
    CHECK("SF-HOLD-USE", instrumentManager_descriptor(col, C0) == NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptor(clx, C0) != NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorIndexByKey(col, "fx_type", NULL) == NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorIndexByKey(alk, "fx_mix", NULL) == NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorInEntry(
              instrumentManager_registryEntry(col), &colloid_param_descriptors[C0]) == 0u);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorInEntry(
              instrumentManager_registryEntry(clx), &colloid_param_descriptors[C0]) != 0u);

    /* SF-HOLD-AS */
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0, 0u) == 1u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0, 1u) == 0u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0 + 1u, 1u) == 1u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0 + 4u, 0u) == 0u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(alk, A0 + 3u, 0u) == 1u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(INSTRUMENT_TYPE_DRM, SF_OTHER_ROWS, 0u) == 0u);
    {
        uint8_t record[192];
        kit_instrument_slot_t *dst = &host_scenes[2].kit.instruments[3];

        memset(record, 0, sizeof(record));
        memcpy(record + AUTOSAVE_INSTRUMENT_TYPE_OFFSET, "col", 3u);
        for (i = 0u; i < 63u; i++) {
            record[AUTOSAVE_INSTRUMENT_NORMAL_OFFSET + i] = (uint8_t)(i + 1u);
            record[AUTOSAVE_INSTRUMENT_MORPH_OFFSET + i] = (uint8_t)(200u - i);
        }
        memset(dst, 0, sizeof(*dst));
        CHECK("SF-HOLD-AS", autosave_applyInstrumentPayload(2u, 3u, record) == 1u);
        CHECK("SF-HOLD-AS", dst->type == col);
        CHECK("SF-HOLD-AS", dst->parameter_images.instrument_parameters[C0] == C0 + 1u);
        CHECK("SF-HOLD-AS", dst->parameter_images.instrument_parameters[C0 + 3u] == C0 + 4u);
        CHECK("SF-HOLD-AS", dst->parameter_images.morph_instrument_parameters[C0 + 1u] ==
                            (uint8_t)(200u - (C0 + 1u)));
        CHECK("SF-HOLD-AS", dst->parameter_images.morph_instrument_parameters[C0] == 0u);
        CHECK("SF-HOLD-AS", dst->parameter_images.instrument_parameters[C0 + 4u] == 0u);
    }

    /* SF-KIT */
    {
        storage_kitset_t kit;

        memset(&kit, 0, sizeof(kit));
        kit.seen_format = 1u;
        kit.seen_version = 1u;
        kit.seen_type_mask = (uint8_t)((1u << STORAGE_KIT_SLOT_COUNT) - 1u);
        kit.seen_file_mask = kit.seen_type_mask;
        for (i = 0u; i < STORAGE_KIT_SLOT_COUNT; i++) {
            kit.instrument_type[i] = clx;
            snprintf(kit.instrument_file[i], STORAGE_KIT_MEMBER_FILENAME_MAX,
                     "name%u.col", (unsigned)(i + 1u));
        }
        CHECK("SF-KIT", storage_kitsetFinalize(&kit) == STORAGE_STATUS_OK);
        strcpy(kit.instrument_file[0], "name1.clx");
        CHECK("SF-KIT", storage_kitsetFinalize(&kit) == STORAGE_STATUS_BAD_TYPE);
    }

    /* SF-CACHE */
    CHECK("SF-CACHE", filesystem_instrumentTypeFromFilename("PAD.COL") == col);
    CHECK("SF-CACHE", filesystem_instrumentTypeFromFilename("pad.alk") == alk);
    CHECK("SF-CACHE", filesystem_instrumentTypeFromFilename("pad.clx") == INSTRUMENT_TYPE_UNKNOWN);
    fs_list_cache_kind = FS_NAME_CACHE_INSTRUMENT;
    fs_list_cache_type = col;
    fs_list_cache_count = 2u;
    strcpy(fs_list_cache_name[0], "Pad     ");
    strcpy(fs_list_cache_name[1], "Strings ");
    status = FS_STATUS_IDLE;
    CHECK("SF-CACHE", filesystem_cachedInstrumentCount(clx) == 2u);
    CHECK("SF-CACHE", filesystem_cachedInstrumentCount(col) == 2u);
    CHECK("SF-CACHE", filesystem_cachedInstrumentCount(alx) == 0u);
    CHECK("SF-CACHE", filesystem_instrumentCacheStemMatches(clx, 0u, "pad     ") == 1u);
    CHECK("SF-CACHE", filesystem_instrumentNameCacheLoaded(clx) == 1u);
    CHECK("SF-CACHE", filesystem_instrumentNameCacheLoaded(alk) == 0u);

    if (failures != 0u) {
        printf("storage_family: %u failure(s)\n", failures);
        return 1;
    }
    printf("storage_family: SF-FAM .. SF-CACHE pass\n");
    return 0;
}
