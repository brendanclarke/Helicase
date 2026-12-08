#ifndef SNARE_PARAMETERS_H_
#define SNARE_PARAMETERS_H_

#include "InstrumentManager.h"

/*
 * Compile-time registry counts.
 *
 * InstrumentManager's static registry initializer needs constant expressions,
 * while the exported *_count variables remain useful for runtime checks and
 * diagnostics. Keep these macros aligned with the descriptor/page arrays in
 * SnareParameters.c whenever rows/pages are added.
 */
#define SNARE_PARAM_DESCRIPTOR_COUNT 43u /* S088: + osc1_run. S089 P2: + voice_chain. S109: + spc_tone. */
#define SNARE_MENU_PAGE_COUNT       8u
#define SNARE_INSTRUMENT_TYPE_FLAGS INSTRUMENT_FLAG_BASIC

extern const ParamDescriptor snare_param_descriptors[];
extern const uint8_t snare_param_descriptor_count;
extern const instrument_menu_page_t snare_menu_pages[];
extern const uint8_t snare_menu_page_count;
extern const char snare_instrument_display_label[];
extern const uint8_t snare_instrument_type_flags;
/* S101 P3: the voice_chain row's descriptor index, for the Spc chain's unit
 * claim at a slot reset (instrumentManager_unitsWanted()); asserted against
 * SNARE_PARAM_VOICE_CHAIN in SnareParameters.c. */
#define SNARE_IDX_VOICE_CHAIN 41u
/* S109: the Spc tone row's index, for its reset seed
 * (InstrumentManager.c instrumentManager_rowSeeds[]); asserted against the enum. */
#define SNARE_IDX_SPC_TONE 42u

#endif
