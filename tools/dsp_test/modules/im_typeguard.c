/*
 * im_typeguard.c - host laws TG-1 .. TG-5 for the shared runtime-type guard
 * (S106 P7, E6/E8).
 *
 * What:       compiles the extracted firmware helper
 *             instrumentManager_descriptorInEntry() (build/gen/
 *             im_typeguard_funcs.c) over stand-ins of the two types it
 *             reads, and checks:
 *               TG-1  a row of the slot's own table passes;
 *               TG-2  a row of another type's table is refused;
 *               TG-3  an Advanced entry (same table, longer count) accepts
 *                     a Basic row;
 *               TG-4  one past the end is refused;
 *               TG-5  a NULL entry or descriptor is refused.
 * Why:        in the Scene-switch window a descriptor of the incoming type
 *             could read or write an offset of another struct (S106 P5
 *             revisions §9.4). The read path (E6) and the write path (G2)
 *             share this one test. The break build makes the range test
 *             inclusive and must fail TG-4.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test im_typeguard.
 * Affiliates: Core/DSP/Instruments/InstrumentManager.c.
 */
#include <stdint.h>
#include <stdio.h>

/* The two members the helper reads; the row itself is opaque. */
typedef struct { uint32_t word; } ParamDescriptor;
typedef struct {
	const ParamDescriptor *descriptors;
	uint16_t descriptor_count;
} instrument_registry_entry_t;

#include "im_typeguard_funcs.c"

static int failures;

static void expect(int cond, const char *msg)
{
	if (!cond) {
		printf("FAIL: %s\n", msg);
		failures++;
	}
}

int main(void)
{
	static const ParamDescriptor basic[6];
	static const ParamDescriptor other[4];
	const instrument_registry_entry_t basicEntry = { basic, 4u };
	const instrument_registry_entry_t advancedEntry = { basic, 6u };
	const instrument_registry_entry_t otherEntry = { other, 4u };

	/* TG-1 */
	expect(instrumentManager_descriptorInEntry(&basicEntry, &basic[0]) != 0u,
	       "TG-1: a row of the slot's table passes");
	expect(instrumentManager_descriptorInEntry(&basicEntry, &basic[3]) != 0u,
	       "TG-1: the last row passes");

	/* TG-2 */
	expect(instrumentManager_descriptorInEntry(&basicEntry, &other[0]) == 0u,
	       "TG-2: a row of another type's table is refused");
	expect(instrumentManager_descriptorInEntry(&otherEntry, &basic[0]) == 0u,
	       "TG-2: the reverse direction is refused too");

	/* TG-3 */
	expect(instrumentManager_descriptorInEntry(&advancedEntry,
	                                           &basic[3]) != 0u,
	       "TG-3: an Advanced entry accepts its Basic rows");
	expect(instrumentManager_descriptorInEntry(&advancedEntry,
	                                           &basic[5]) != 0u,
	       "TG-3: and every row of the longer count");

	/* TG-4 */
	expect(instrumentManager_descriptorInEntry(&basicEntry, &basic[4]) == 0u,
	       "TG-4: one past the end is refused");
	expect(instrumentManager_descriptorInEntry(&basicEntry, &basic[5]) == 0u,
	       "TG-4: two past the Basic count are refused");

	/* TG-5 */
	expect(instrumentManager_descriptorInEntry(0, &basic[0]) == 0u,
	       "TG-5: a NULL entry is refused");
	expect(instrumentManager_descriptorInEntry(&basicEntry, 0) == 0u,
	       "TG-5: a NULL descriptor is refused");

	if (failures) {
		printf("im_typeguard: %d failure(s)\n", failures);
		return 1;
	}
	printf("im_typeguard: TG-1..TG-5 pass\n");
	return 0;
}
