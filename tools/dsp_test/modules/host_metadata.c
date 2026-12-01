/*
 * host_metadata.c - host laws HM-1 .. HM-4 for fat_isHostMetadataName() (S107).
 *
 * What:       compiles the extracted firmware text (build/gen/hm_func.c, the
 *             whole predicate from Core/Hardware/SD/asyncfatfs/fat_standard.c)
 *             and checks:
 *               HM-1  every host-OS metadata name on the S107 list is hidden,
 *                     in its own case and in folded case;
 *               HM-2  every product name stays visible: the dot-files,
 *                     Instrument/sample names (including `com.drm`, `com.wav`
 *                     and the front-panel-typable `com.ab.drm`), numbered
 *                     folders, root files, `.` and `..`;
 *               HM-3  exact names match only whole (a longer name that starts
 *                     with one stays visible);
 *               HM-4  NULL and the empty name are visible (0).
 * Why:        the predicate decides what every product scanner can see; a
 *             wrong entry either leaks host files into the browser and the
 *             installer or hides user content. The Makefile break builds turn
 *             every hit into 0 (HM-1 must fail) and every exact entry into a
 *             prefix (HM-3 must fail).
 * Inputs:     none.  Outputs: one line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test host_metadata.
 * Affiliates: fat_standard.c/.h (the predicate), asyncfatfs.c
 *             afatfs_findNextObject(), filesystem.c filesystem_scanScenes_tick(),
 *             tools/smpload_decode.py (mirrors the same list).
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>

#include "hm_func.c"

static unsigned failures;

static void expect(const char *law, const char *name, uint8_t want)
{
    uint8_t got = fat_isHostMetadataName(name);

    if (got != want) {
        printf("FAIL %s: \"%s\" -> %u, want %u\n",
               law, name ? name : "(null)", (unsigned)got, (unsigned)want);
        failures++;
    }
}

int main(void)
{
    static const char *const hidden[] = {
        "._", "._x", "._choir_00.wav", "._kick.drm", "._Kit 001",
        ".Trash-1000", ".trash-501",
        "com.apple.quarantine", "COM.APPLE.metadata",
        ".com.apple.timemachine.donotpresent",
        ".DS_Store", ".ds_store", ".Spotlight-V100", ".SPOTLIGHT-v100",
        ".fseventsd", ".Trashes", ".TemporaryItems", ".apdisk",
        ".VolumeIcon.icns", "__MACOSX", "__macosx",
        "System Volume Information", "SYSTEM VOLUME INFORMATION",
        "$RECYCLE.BIN", "$Recycle.Bin", "Thumbs.db", "THUMBS.DB",
        "desktop.ini", "Desktop.INI"
    };
    static const char *const visible[] = {
        ".hcindex", ".hcnames", ".hcnamtmp", ".hcprms1", ".hcprms2",
        ".pat00a", ".pat15b", ".hctmp.drm", ".hctmp.col",
        "com.drm", "com.wav", "com.ab.drm", "com.appl.drm",
        "kick_01.wav", "AKWF_hvoice_0001.wav", "choir_00.wav",
        "000 FluxTime", "001 Kit", "Kit 001", "00",
        "settings.cfg", "midilrn.cfg", "LXRV2_lxr02.img", "smpload.bin",
        "bootlog.bin", "asavetrc.bin", "pattrace.bin",
        "samples", "wavetables", "Instrument", "Scene", "Bank", "Pattern",
        ".", "..", "_CHOIR~1.WAV", "_x", ".x", ".Trash", "Trash-1"
    };
    static const char *const notExact[] = {
        ".DS_Store2", ".fseventsd.bak", "Thumbs.dbx", "desktop.ini.txt",
        "__MACOSX_", "$RECYCLE.BIN2", ".apdisks"
    };
    unsigned i;

    for (i = 0u; i < sizeof(hidden) / sizeof(hidden[0]); i++)
        expect("HM-1", hidden[i], 1u);
    for (i = 0u; i < sizeof(visible) / sizeof(visible[0]); i++)
        expect("HM-2", visible[i], 0u);
    for (i = 0u; i < sizeof(notExact) / sizeof(notExact[0]); i++)
        expect("HM-3", notExact[i], 0u);
    expect("HM-4", NULL, 0u);
    expect("HM-4", "", 0u);

    if (failures != 0u) {
        printf("host_metadata: %u failure(s)\n", failures);
        return 1;
    }
    printf("host_metadata: HM-1..HM-4 pass\n");
    return 0;
}
