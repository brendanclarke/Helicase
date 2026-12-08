#ifndef CYMBAL_PARAMETERS_H_
#define CYMBAL_PARAMETERS_H_

#include "InstrumentManager.h"

/*
 * Compile-time registry counts.
 *
 * InstrumentManager's static registry initializer needs constant expressions,
 * while the exported *_count variables remain useful for runtime checks and
 * diagnostics. Keep these macros aligned with the descriptor/page arrays in
 * CymbalParameters.c whenever rows/pages are added.
 */
#define CYMBAL_PARAM_DESCRIPTOR_COUNT 44u /* S088: + osc1_run. S089 P2: + voice_chain. S109: + spc_tone. */
#define CYMBAL_MENU_PAGE_COUNT       8u
/* S094 P2 (user): Basic. The Advanced class (two per Scene,
** instrumentManager_typeSelectableForSceneSlot()) is kept for future types. */
#define CYMBAL_INSTRUMENT_TYPE_FLAGS INSTRUMENT_FLAG_BASIC

extern const ParamDescriptor cymbal_param_descriptors[];
extern const uint8_t cymbal_param_descriptor_count;
extern const instrument_menu_page_t cymbal_menu_pages[];
extern const uint8_t cymbal_menu_page_count;
extern const char cymbal_instrument_display_label[];
extern const uint8_t cymbal_instrument_type_flags;
/* S101 P3: the voice_chain row's descriptor index, for the Spc chain's unit
 * claim at a slot reset (instrumentManager_unitsWanted()); asserted against
 * CYMBAL_PARAM_VOICE_CHAIN in CymbalParameters.c. */
#define CYMBAL_IDX_VOICE_CHAIN 42u
/* S109: the Spc tone row's index, for its reset seed
 * (InstrumentManager.c instrumentManager_rowSeeds[]); asserted against the enum. */
#define CYMBAL_IDX_SPC_TONE 43u

#endif
