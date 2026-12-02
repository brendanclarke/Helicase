/*
 * library_init.c - host laws LI-* for the S107 P3 `-init-` Instrument source
 * and the Instrument Load browser's `-init-` row.
 *
 * What:       compiles the extracted firmware text and checks:
 *               LI-VAL  FS_RESIDENT_SOURCE_INSTRUMENT_INIT lies in the 13-bit
 *                       value field, apart from every other source and the
 *                       Bank-child range, and is valid on the 96 Instrument
 *                       rows (33..128) and on no other row;
 *               LI-TOK  the card token `i` parses to INSTRUMENT_INIT on every
 *                       Instrument row and is refused on every other row;
 *                       `@` still parses to INSTRUMENT_DIRECT;
 *               LI-FMT  the HCNAMES line of an `i` row is
 *                       `-init-<TAB>i<TAB><type>[<TAB>R]`: a nameless row
 *                       writes `-init-`, a named row keeps its name, the
 *                       refreshed witness is kept, a non-Instrument row is
 *                       refused, and the written token parses back to
 *                       INSTRUMENT_INIT (round trip);
 *               LI-RES  an `i` row resolves to itself (INSTRUMENT_INIT,
 *                       resolved_row = the row), flags ignored, and does not
 *                       walk up to its Kit even when the Kit row has a slot;
 *               LI-ROW  the browser row count is the file count, or 1 when a
 *                       type has no file and `-init-` is offered, never 1
 *                       when it is not offered.
 * Why:        the token decides how the boot readers rebuild a slot (D6); a
 *             wrong parse, format or resolution loads a file or a Kit member
 *             where a reset Instrument belongs, or empties the Scene (Case 3).
 *             The Makefile break builds remove the parser's `i` branch (LI-TOK
 *             must fail) and the resolver's INSTRUMENT_INIT test (LI-RES must
 *             fail).
 * Inputs:     build/gen/li_fsh.h (filesystem.h macros), build/gen/li_fs.c
 *             (filesystem.c macros and functions), build/gen/li_menu.c
 *             (menu_instrumentRowCount()). Stand-ins below replace the
 *             firmware types and calls those functions reach (one Drum slot,
 *             the type token table, the AutoSave capture query).
 * Outputs:    one line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test library_init.
 * Affiliates: filesystem.c filesystem_residentSourceValid(),
 *             _parseResidentSourceToken(), _resolveResidentSource(),
 *             _formatResidentNameLine(); menu.c menu_instrumentRowCount().
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Stand-ins for the firmware context of the extracted functions. */
#define DEV_MODE_LOGGING              0
#define STORAGE_BANK_SCENE_MAX_SLOTS  16u
#define STORAGE_KIT_SLOT_COUNT        6u
#define SCENE_OBJECT_DISPLAY_NAME_LEN 8u
#define INSTRUMENT_TYPE_DRM           0u
#define LI_ROW_COUNT                  161u
/* filesystem.h's anonymous enum: FS_IDENTITY_BANK_ROW = 0u (HCNAMES row 0). */
#define FS_IDENTITY_BANK_ROW          0u

typedef uint8_t storage_instrument_type_t;
typedef struct { uint8_t type; } kit_instrument_slot_t;
enum { FS_INTERNAL_OP_NONE = 0, FS_INTERNAL_OP_AUTOSAVE_PARAMETER_DRAIN = 1 };

static kit_instrument_slot_t li_slot = { INSTRUMENT_TYPE_DRM };
static uint16_t fs_resident_source[LI_ROW_COUNT];
static uint8_t current_op = FS_INTERNAL_OP_NONE;
static uint8_t op_file_version = 0u;

static const kit_instrument_slot_t *scene_instrumentSlotConst(uint8_t scene,
                                                              uint8_t slot)
{
    (void)scene;
    (void)slot;
    return &li_slot;
}

static const char *storage_instrumentTypeToText(storage_instrument_type_t t)
{
    return (t == 0u) ? "drm" : (t == 1u) ? "snr" : NULL;
}

static uint8_t autosave_objectFullyCaptured(uint16_t row)
{
    (void)row;
    return 0u;
}

#include "li_fsh.h"
#include "li_fs.c"
#include "li_menu.c"

_Static_assert(FS_RESIDENT_NAMES_ROW_COUNT == LI_ROW_COUNT,
               "stand-in register size must match the firmware's");

static unsigned failures;

#define CHECK(law, cond, ...)                                       \
    do {                                                            \
        if (!(cond)) {                                              \
            printf("FAIL %s: ", law);                               \
            printf(__VA_ARGS__);                                    \
            printf("\n");                                           \
            failures++;                                             \
        }                                                           \
    } while (0)

static uint8_t li_isInstrumentRow(uint16_t row)
{
    return (uint8_t)(row >= FS_RESIDENT_NAMES_INSTRUMENT_BASE &&
                     row < FS_RESIDENT_NAMES_PATTERN_BASE);
}

static void li_val(void)
{
    static const uint16_t others[] = {
        FS_RESIDENT_SOURCE_INHERIT, FS_RESIDENT_SOURCE_UNKNOWN,
        FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT,
        FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE, FS_RESIDENT_SOURCE_EMPTY
    };
    const uint16_t init = FS_RESIDENT_SOURCE_INSTRUMENT_INIT;
    uint16_t row;
    unsigned i;

    CHECK("LI-VAL", (init & FS_RESIDENT_SOURCE_VALUE_MASK) == init,
          "0x%04x outside the value field", init);
    CHECK("LI-VAL", (init & (FS_RESIDENT_SOURCE_REFRESHED_FLAG |
                             FS_RESIDENT_SOURCE_DIRTY_FLAG)) == 0u,
          "0x%04x overlaps a flag", init);
    CHECK("LI-VAL", init >= FS_RESIDENT_SOURCE_BANK_CHILD_END &&
                    init >= FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT,
          "0x%04x inside a slot or Bank-child range", init);
    for (i = 0u; i < sizeof(others) / sizeof(others[0]); i++)
        CHECK("LI-VAL", init != others[i], "0x%04x equals another source",
              init);
    CHECK("LI-VAL", strlen(FS_INSTRUMENT_INIT_NAME) == 8u &&
                    memcmp(FS_INSTRUMENT_INIT_NAME, "-init-", 6u) == 0,
          "name \"%s\" is not the eight-cell -init-", FS_INSTRUMENT_INIT_NAME);
    for (row = 0u; row < FS_RESIDENT_NAMES_ROW_COUNT; row++)
        CHECK("LI-VAL",
              filesystem_residentSourceValid(row, init) ==
                  li_isInstrumentRow(row),
              "row %u valid=%u", (unsigned)row,
              (unsigned)filesystem_residentSourceValid(row, init));
}

static void li_tok(void)
{
    uint16_t row;

    for (row = 0u; row < FS_RESIDENT_NAMES_ROW_COUNT; row++) {
        uint16_t value = 0xffffu;
        uint8_t ok = filesystem_parseResidentSourceToken("i", row, &value);

        if (li_isInstrumentRow(row))
            CHECK("LI-TOK", ok && value == FS_RESIDENT_SOURCE_INSTRUMENT_INIT,
                  "row %u: ok=%u value=0x%04x", (unsigned)row, (unsigned)ok,
                  value);
        else
            CHECK("LI-TOK", !ok, "row %u accepted i", (unsigned)row);
    }
    {
        uint16_t value = 0u;
        uint8_t ok = filesystem_parseResidentSourceToken(
            "@", FS_RESIDENT_NAMES_INSTRUMENT_BASE, &value);

        CHECK("LI-TOK", ok && value == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT,
              "@ on an Instrument row: ok=%u value=0x%04x", (unsigned)ok,
              value);
    }
}

/* Format one row and return the source token field (between the tabs). */
static void li_tokenOf(const char *line, char *out, size_t cap)
{
    const char *tab = strchr(line, '\t');
    size_t n = 0u;

    out[0] = '\0';
    if (!tab)
        return;
    tab++;
    while (tab[n] && tab[n] != '\t' && tab[n] != '\n' && n + 1u < cap) {
        out[n] = tab[n];
        n++;
    }
    out[n] = '\0';
}

static void li_fmt(void)
{
    const uint16_t row = (uint16_t)(FS_RESIDENT_NAMES_INSTRUMENT_BASE + 7u);
    char line[64];
    char token[8];
    uint16_t back = 0u;
    uint8_t len;

    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, row);
    CHECK("LI-FMT", len != 0u && strcmp(line, "-init-\ti\tdrm\n") == 0,
          "blank name: \"%s\"", len ? line : "(refused)");
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 0u,
        (uint16_t)(FS_RESIDENT_SOURCE_INSTRUMENT_INIT |
                   FS_RESIDENT_SOURCE_REFRESHED_FLAG |
                   FS_RESIDENT_SOURCE_DIRTY_FLAG), row);
    CHECK("LI-FMT", len != 0u && strcmp(line, "-init-\ti\tdrm\tR\n") == 0,
          "absent, refreshed: \"%s\"", len ? line : "(refused)");
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "Foo     ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, row);
    CHECK("LI-FMT", len != 0u && strcmp(line, "Foo\ti\tdrm\n") == 0,
          "named: \"%s\"", len ? line : "(refused)");
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, FS_RESIDENT_NAMES_KIT_BASE);
    CHECK("LI-FMT", len == 0u, "Kit row accepted: \"%s\"", line);
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, row);
    li_tokenOf(line, token, sizeof(token));
    CHECK("LI-FMT",
          len != 0u &&
          filesystem_parseResidentSourceToken(token, row, &back) &&
          back == FS_RESIDENT_SOURCE_INSTRUMENT_INIT,
          "round trip: token \"%s\" -> 0x%04x", token, back);
}

static void li_res(void)
{
    const uint16_t row = (uint16_t)(FS_RESIDENT_NAMES_INSTRUMENT_BASE + 13u);
    const uint16_t kit_row = (uint16_t)(FS_RESIDENT_NAMES_KIT_BASE +
        (row - FS_RESIDENT_NAMES_INSTRUMENT_BASE) / STORAGE_KIT_SLOT_COUNT);
    uint16_t resolved_row = 0u;
    uint16_t source;

    memset(fs_resident_source, 0, sizeof(fs_resident_source));
    fs_resident_source[kit_row] = 5u;   /* a Kit slot the walk could reach */
    fs_resident_source[row] = (uint16_t)(FS_RESIDENT_SOURCE_INSTRUMENT_INIT |
                                         FS_RESIDENT_SOURCE_REFRESHED_FLAG |
                                         FS_RESIDENT_SOURCE_DIRTY_FLAG);
    source = filesystem_resolveResidentSource(row, &resolved_row);
    CHECK("LI-RES", source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT &&
                    resolved_row == row,
          "i row: source=0x%04x resolved_row=%u", source,
          (unsigned)resolved_row);
    fs_resident_source[row] = FS_RESIDENT_SOURCE_INHERIT;
    source = filesystem_resolveResidentSource(row, &resolved_row);
    CHECK("LI-RES", source == 5u && resolved_row == kit_row,
          "inherit row (control): source=0x%04x resolved_row=%u", source,
          (unsigned)resolved_row);
}

static void li_row(void)
{
    CHECK("LI-ROW", menu_instrumentRowCount(0u, 1u) == 1u, "0 files, offered");
    CHECK("LI-ROW", menu_instrumentRowCount(0u, 0u) == 0u,
          "0 files, not offered");
    CHECK("LI-ROW", menu_instrumentRowCount(3u, 1u) == 3u, "3 files, offered");
    CHECK("LI-ROW", menu_instrumentRowCount(3u, 0u) == 3u,
          "3 files, not offered");
    CHECK("LI-ROW", menu_instrumentRowCount(1000u, 1u) == 1000u,
          "1000 files, offered");
}

int main(void)
{
    li_val();
    li_tok();
    li_fmt();
    li_res();
    li_row();
    if (failures != 0u) {
        printf("library_init: %u failure(s)\n", failures);
        return 1;
    }
    printf("library_init: LI-VAL .. LI-ROW pass\n");
    return 0;
}
