#ifndef HIHAT_PARAMETERS_H_
#define HIHAT_PARAMETERS_H_

#include "InstrumentManager.h"

/*
 * Compile-time registry counts.
 *
 * InstrumentManager's static registry initializer needs constant expressions,
 * while the exported *_count variables remain useful for runtime checks and
 * diagnostics. Keep these macros aligned with the descriptor/page arrays in
 * HiHatParameters.c whenever rows/pages are added.
 */
#define HIHAT_PARAM_DESCRIPTOR_COUNT 44u /* S088: + osc1_run. S089 P2: + voice_chain. S109: + spc_tone. */
#define HIHAT_MENU_PAGE_COUNT       8u
/* S094 P2 (user): Basic (choke kept). The Advanced class (two per Scene,
** instrumentManager_typeSelectableForSceneSlot()) is kept for future types. */
#define HIHAT_INSTRUMENT_TYPE_FLAGS \
    (INSTRUMENT_FLAG_BASIC | INSTRUMENT_FLAG_CHOKE)

extern const ParamDescriptor hihat_param_descriptors[];
extern const uint8_t hihat_param_descriptor_count;
extern const instrument_menu_page_t hihat_menu_pages[];
extern const uint8_t hihat_menu_page_count;
extern const char hihat_instrument_display_label[];
extern const uint8_t hihat_instrument_type_flags;
/* S101 P3: the voice_chain row's descriptor index, for the Spc chain's unit
 * claim at a slot reset (instrumentManager_unitsWanted()); asserted against
 * HIHAT_PARAM_VOICE_CHAIN in HiHatParameters.c. */
#define HIHAT_IDX_VOICE_CHAIN 42u
/* S109: the Spc tone row's index, for its reset seed
 * (InstrumentManager.c instrumentManager_rowSeeds[]); asserted against the enum. */
#define HIHAT_IDX_SPC_TONE 43u

#endif
