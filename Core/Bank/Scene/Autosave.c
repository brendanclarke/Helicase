/*
 * Autosave.c -- binary working-Bank format, live payload projection, and
 * CRC32C validation.
 *
 * This module maps explicit BankData/SceneData/InstrumentManager fields into
 * the fixed record without copying C structs or querying DSP runtime state.
 * It owns the one retained mutation mask and transforms streamed chunks from
 * that canonical state. Filesystem scheduling, SD I/O, and transaction-local
 * captured-value patches remain exclusively owned by filesystem.c.
 */
#include "Autosave.h"
/* Supplies DEV_MODE_LOGGING, the trace-ring capacity, and the per-tick CRC cap. */
#include "config.h"
#include "AutosaveTrace.h"

#include "BankData.h"
#include "SceneData.h"
#include "InstrumentManager.h"
#include "EffectsManager.h"
/* Reads the filesystem-owned HCNAMES provenance register without doing I/O. */
#include "filesystem.h"
/* Supplies the TIM2 microsecond stamp used by Pattern quiet-window policy. */
#include "timebase.h"

#include <string.h>

/*
 * Cross-check the ordered Effect wire projection against EffectTypes.h.
 *
 * Autosave.h owns the storage offsets and SceneData.h supplies the data-only
 * Effect contract. These assertions keep the two owners synchronized without
 * making the public AutoSave header depend on DSP Effect definitions.
 */
_Static_assert(AUTOSAVE_EFFECT_PARAM_MORPH_BASE ==
                   AUTOSAVE_EFFECT_PARAM_NORMAL_BASE + EFFECT_PARAM_COUNT,
               "Effect normal image must contain 64 cells");
_Static_assert(AUTOSAVE_EFFECT_PARAM_STEPS_BASE ==
                   AUTOSAVE_EFFECT_PARAM_MORPH_BASE + EFFECT_PARAM_COUNT,
               "Effect Morph image must contain 64 cells");
_Static_assert(AUTOSAVE_EFFECT_STEP_BYTES ==
                   AUTOSAVE_EFFECT_STEP_VALUES_OFFSET + EFFECT_SEQ_LANE_COUNT,
               "Effect step must contain mask bytes plus 16 lanes");
_Static_assert(EFFECT_SEQ_STEP_COUNT == 16u,
               "Effect wire layout assumes 16 sequence steps");

_Static_assert(INSTRUMENT_PARAM_COUNT <=
                   AUTOSAVE_INSTRUMENT_PARAMETER_BYTES,
               "autosave endpoint allocation must cover descriptor storage");
_Static_assert(INSTRUMENT_SLOT_COUNT == AUTOSAVE_INSTRUMENTS_PER_KIT,
               "autosave Kit geometry must match resident Instrument slots");
_Static_assert(SCENE_COUNT == AUTOSAVE_SCENE_COUNT,
               "autosave Scene geometry must match resident Scene count");
/*
 * Bind every named Scene group width to its retained owner arrays.
 *
 * What/why: future parameters must append by extending the shared enum/getter,
 * not shift an existing group away from SceneData. Inputs are compile-time
 * Scene/track/slot counts; output is a build failure on ordering drift.
 * Affiliates: autosave_getSceneParameter() and SceneData scalar setters.
 */
_Static_assert(AUTOSAVE_SCENE_PARAM_RESERVED_7 -
                   AUTOSAVE_SCENE_PARAM_VOICE_MORPH_BASE ==
                   INSTRUMENT_SLOT_COUNT,
               "Scene voice Morph group must cover every instrument slot");
_Static_assert(AUTOSAVE_SCENE_PARAM_AUDIO_OUT_BASE ==
                   AUTOSAVE_SCENE_PARAM_RESERVED_7 + 1u,
               "Scene audio group must follow decimation");
_Static_assert(AUTOSAVE_SCENE_PARAM_FX_SEND_BASE -
                   AUTOSAVE_SCENE_PARAM_AUDIO_OUT_BASE ==
                   INSTRUMENT_SLOT_COUNT,
               "Scene audio group must cover every instrument slot");
_Static_assert(AUTOSAVE_SCENE_PARAM_FADER_BASE -
                   AUTOSAVE_SCENE_PARAM_FX_SEND_BASE ==
                   INSTRUMENT_SLOT_COUNT,
               "Scene FX-send group must cover every instrument slot");
_Static_assert(AUTOSAVE_SCENE_PARAM_MIDI_CHANNEL_BASE -
                   AUTOSAVE_SCENE_PARAM_FADER_BASE ==
                   INSTRUMENT_SLOT_COUNT,
               "Scene fader group must cover every instrument slot");
_Static_assert(AUTOSAVE_SCENE_PARAM_MIDI_NOTE_BASE -
                   AUTOSAVE_SCENE_PARAM_MIDI_CHANNEL_BASE == NUM_TRACKS,
               "Scene MIDI-channel group must cover every track");
/* Effect Morph follows, so the MIDI-note group ends at its explicit index. */
_Static_assert(AUTOSAVE_SCENE_PARAM_EFFECT_MORPH -
                   AUTOSAVE_SCENE_PARAM_MIDI_NOTE_BASE == NUM_TRACKS,
               "Scene MIDI-note group must cover every track");

/*
 * The S074 bus compressor group follows Effect Morph and closes the Scene
 * list. These asserts keep the AutoSave wire order aligned with SceneData.
 * Affiliates: autosave_getSceneParameter(), autosave_applyScenePayload(),
 * scene_setBusCompSetting().
 */
_Static_assert(AUTOSAVE_SCENE_PARAM_BUS_COMP_BASE ==
                   AUTOSAVE_SCENE_PARAM_EFFECT_MORPH + 1u,
               "Scene Effect Morph must remain one cell");
_Static_assert(AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE -
                   AUTOSAVE_SCENE_PARAM_BUS_COMP_BASE ==
                   SCENE_BUS_COMP_FIELD_COUNT,
               "Scene bus compressor group must cover every field");
/* S075 F2-H: the FX-send Morph group is followed by the S078 track groups. */
_Static_assert(AUTOSAVE_SCENE_PARAM_TRACK_MORPH_LENGTH_BASE -
                   AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE ==
                   INSTRUMENT_SLOT_COUNT,
               "Scene FX-send Morph group must cover every instrument slot");
/* S078 §5.4: the three per-track Morph endpoint groups close the live cells. */
_Static_assert(AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SCALE_BASE -
                   AUTOSAVE_SCENE_PARAM_TRACK_MORPH_LENGTH_BASE == NUM_TRACKS,
               "Scene track Morph length group must cover every track");
_Static_assert(AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SHUFFLE_BASE -
                   AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SCALE_BASE == NUM_TRACKS,
               "Scene track Morph scale group must cover every track");
_Static_assert(AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE -
                   AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SHUFFLE_BASE == NUM_TRACKS,
               "Scene track Morph shuffle group must cover every track");
/* S080 G: the two chain groups close the live cells. */
_Static_assert(AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE -
                   AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE ==
                   SCENE_CHAIN_SLOT_COUNT,
               "Scene chain condition group must cover both slots");
_Static_assert(AUTOSAVE_SCENE_PARAM_GEN_BASE -
                   AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE ==
                   SCENE_CHAIN_SLOT_COUNT,
               "Scene chain next group must cover both slots");
/* S106 P7: the generator block closes the live cells. */
_Static_assert(AUTOSAVE_SCENE_PARAM_COUNT - AUTOSAVE_SCENE_PARAM_GEN_BASE ==
                   SCENE_GEN_BYTES,
               "Scene generator group must cover the 77-byte block");
_Static_assert(AUTOSAVE_SCENE_PARAM_COUNT <=
                   AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES,
               "Scene live cells must fit the reserved Scene allocation");

/*
 * Eight-bit Hamming-weight table for atomic dirty-mask accounting.
 *
 * What: maps every possible mask byte to its number of set bits. Why: the
 * canonical mask's OR helper already owns the PRIMASK critical section, so a
 * lookup keeps the fresh-bit count update bounded without a loop in that
 * section. Inputs are any uint8_t value; output is 0..8. Owner: Autosave.c.
 * ROM cost: 256 bytes of read-only storage. Affiliate: autosave_maskByteOr()
 * and the DEV_MODE_LOGGING audit in autosave_maskHasDirty().
 */
static const uint8_t popcount8_lut[256] = {
    0,1,1,2,1,2,2,3,1,2,2,3,2,3,3,4,1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5,
    1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5,2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6,
    1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5,2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6,
    2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6,3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7,
    1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5,2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6,
    2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6,3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7,
    2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6,3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7,
    3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7,4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8
};

/*
 * Canonical retained autosave dirty record.
 *
 * What: one bit for every byte in the fixed Bank/Scene payload. Why: live SRAM
 * owns pending work; on-file masks are only recovery copies of incomplete
 * work, so filesystem transactions must not allocate, reset, or replace this
 * record. Inputs are OR-merged winner chunks, later retained-parameter change
 * producers, and rollback of captured offsets after an error. Outputs feed
 * bounded classification, transformed target chunks, and continuation
 * scheduling. Static BSS initialization clears it once at processor reset.
 */
static volatile uint8_t autosave_dirty_mask[AUTOSAVE_MASK_BYTES];
/*
 * Exact population count of autosave_dirty_mask[].
 *
 * What: tracks the number of currently set scalar dirty bits, from zero to
 * AUTOSAVE_MASK_BYTES * 8 (30,848). Why: autosave_maskHasDirty() can answer
 * the common clean-state query in O(1) instead of rescanning 3,856 bytes.
 * Inputs: fresh-bit popcount deltas from autosave_maskByteOr() and one-bit
 * decrements from autosave_maskBitTake(). Output: the maintained dirty-bit
 * population. Both update sites already run under PRIMASK, so the count and
 * mask byte change are one atomic ownership boundary. RAM: 2 bytes SRAM1.
 * Affiliate: filesystem.c scalar AutoSave admission and completion gates.
 */
static volatile uint16_t autosave_dirty_count;
static volatile uint8_t autosave_mutation_tracking_enabled;

/*
 * Boot-settle hold (S090 P2, decision Q2b). RAM: 1 byte, SRAM1 .bss, owner
 * Autosave.c. Requires user sign-off before implementation.
 *
 * What: nonzero after the pre-audio settle stage ended with start-up AutoSave
 * work still owed (an operation failed, stalled or hit the stage cap). While
 * set, filesystem's scalar, Pattern and non-semantic Pattern schedulers start
 * nothing. The first user-caused mutation clears it: an accepted mark in
 * autosave_markPayloadOffsetDirty() or autosave_maskPayloadRangeDirty() (the
 * two scalar funnels), autosave_markPatternDirty() (semantic Pattern edits),
 * or a tracking lifecycle change (autosave_setMutationTrackingEnabled()).
 * Why: R1 forbids AutoSave work after boot "unless the user does something",
 * and Q2b chose no autonomous retry after a boot-stage failure. The owed state
 * itself (dirty bits, recovery_pending) is kept, so the first drain after a
 * user action writes it together with the new change; the next boot retries
 * the stage. autosave_maskRestoreCaptured() (a drain's error restore) and
 * autosave_markNonSemanticPatternDirty() (repair relocations) are not user
 * actions and do not clear it.
 * Lifetime: set once at the end of boot or never; cleared by the first user
 * mutation. Accessors: autosave_setBootHold(), autosave_bootHoldActive().
 * Affiliates: filesystem_settleAutosaveBlocking() and the three schedulers.
 */
static volatile uint8_t autosave_boot_hold;
/*
 * Per-Scene dirty register for Pattern AutoSave.
 *
 * What: one bit per resident Scene whose Pattern region needs a complete
 * PAT4 drain. Why: Pattern payload bytes are outside the scalar parameter
 * record, so autosave_dirty_mask[] cannot represent their persistence state.
 * Inputs/outputs: set/read/clear through the public Pattern API; the mask is
 * volatile because mutation paths may be reached from recording/MIDI work.
 * Lifetime: static SRAM1 .bss, cleared at processor reset or policy discard.
 * Affiliates: PatternData.c mutation funnel and filesystem.c scheduler.
 */
static volatile uint16_t autosave_pattern_dirty_mask;

/*
 * TIM2 timestamp of the latest semantic Pattern mutation.
 *
 * What: records the global last-edit time used by filesystem.c's Pattern
 * AutoSave quiet window. Why: only one Scene is the active Pattern mutation
 * target at a time, so one timestamp coalesces rapid edits without adding a
 * per-Scene timer array. Input: timebase_tim2Now() at the semantic dirty
 * funnel. Output: read through autosave_lastPatternSemanticUs(). Lifetime:
 * static SRAM1 .bss, reset by autosave_discardDirtyMask(). RAM: 4 bytes.
 * Affiliate: filesystem_autosavePatternDrainSchedule_tick().
 */
static volatile uint32_t autosave_last_pattern_semantic_us;

/*
 * TIM2 timestamp of the latest accepted scalar mutation (S108).
 *
 * What: stamped by both scalar dirty funnels for every mark that passed their
 * tracking/range guards ((t - 1) | 1: 0 means "never", and the value is
 * never later than the TIM2 time it was taken at); read through
 * autosave_lastScalarMutationUs(). Why: the parameter writer's quiet window
 * (AUTOSAVE_SCALAR_QUIET_WINDOW_MS) must see every edit, whatever its source,
 * and the two funnels are the only user-edit producers of scalar bits.
 * Lifetime: static SRAM1 .bss, reset by autosave_discardDirtyMask().
 * RAM: 4 bytes (S108 sign-off). Affiliate:
 * filesystem_autosaveWriterSchedule_tick().
 */
static volatile uint32_t autosave_last_scalar_mutation_us;

/*
 * Per-Scene eligibility indicator for non-semantic Pattern AutoSave.
 *
 * What: one bit per Scene, set when a physical pool relocation completes,
 * cleared when a non-semantic AutoSave drain consumes it. Why: the scheduler
 * must distinguish a real Pattern edit pending in autosave_pattern_dirty_mask
 * from a physical relocation that belongs to the lower-priority maintenance
 * rung. Inputs/outputs: set by autosave_markNonSemanticPatternDirty(), read by
 * autosave_nonSemanticPatternDirtyMask(), cleared per Scene by
 * autosave_clearNonSemanticPatternDirty() and wholesale by
 * autosave_discardDirtyMask(). Lifetime: static SRAM1 .bss, cleared at
 * processor reset or policy discard. This mask does not clear the HCNAMES
 * refreshed witness; physical relocation is non-semantic and must never touch
 * HCNAMES provenance. Affiliate: filesystem.c non-semantic scheduler.
 */
static volatile uint16_t autosave_nonsemantic_pattern_dirty_mask;

_Static_assert(sizeof(autosave_dirty_mask) == AUTOSAVE_MASK_BYTES,
               "autosave canonical dirty record must match the wire mask");

/*
 * Protect one canonical-mask byte without extending the critical section.
 *
 * What: save PRIMASK, disable interrupts, then restore the caller's exact
 * prior interrupt state. Why: retained setters are reachable from sequencer
 * timer work while the foreground writer classifies the same mask. Inputs and
 * outputs: save returns the prior PRIMASK; restore consumes it. Affiliates are
 * the atomic OR and take helpers below; parameter gets, loops, CRC, and SD I/O
 * must remain outside this boundary.
 */
static uint32_t autosave_irqSave(void)
{
    uint32_t primask;

    __asm volatile("mrs %0, primask\ncpsid i"
                   : "=r"(primask) :: "memory");
    return primask;
}

static void autosave_irqRestore(uint32_t primask)
{
    __asm volatile("msr primask, %0" :: "r"(primask) : "memory");
}

/*
 * Mark one resident Scene's Pattern region dirty for AutoSave.
 *
 * Input: scene_index 0..15. Output: the corresponding bit is atomically set
 * only while runtime mutation tracking is enabled, and the Pattern HCNAMES
 * refreshed witness is cleared. Why: Pattern payloads live outside the
 * scalar record, while the refreshed bit must stop claiming that the prior
 * on-card image still matches SRAM after a user edit. No I/O occurs here.
 * Affiliates: PatternData.c mutation funnel and filesystem.c scheduler.
 */
void autosave_markPatternDirty(uint8_t scene_index)
{
    uint32_t primask;

    if (!autosave_mutation_tracking_enabled || scene_index >= SCENE_COUNT)
        return;
    primask = autosave_irqSave();
    autosave_pattern_dirty_mask |= (uint16_t)(1u << scene_index);
    autosave_last_pattern_semantic_us = timebase_tim2Now();
    /* S090 P2: a semantic Pattern edit is a user action; release the
     * boot-settle hold so the owed and new Pattern work can be written. */
    autosave_boot_hold = 0u;
    /* Keep the dirty bit, quiet-window stamp, and HCNAMES witness clear in
     * one IRQ-safe boundary; recording/MIDI mutation work can reach this API. */
    (void)filesystem_clearResidentRefreshed(
        (uint16_t)(AUTOSAVE_HCNAMES_PATTERN_BASE + scene_index));
    autosave_irqRestore(primask);
}

/*
 * Read the pending Pattern Scene mask without consuming any bits.
 *
 * Input: none. Output: one bit per Scene requiring a Pattern drain. Why:
 * filesystem.c chooses the lowest pending Scene only after the parameter and
 * trace schedulers decline the shared facade. Affiliate:
 * filesystem_autosavePatternDrainSchedule_tick().
 */
uint16_t autosave_patternDirtyMask(void)
{
    return autosave_pattern_dirty_mask;
}

/*
 * Clear one Pattern dirty bit after its complete durable transaction.
 *
 * Input: scene_index 0..15. Output: one atomically cleared bit; a mutation
 * arriving after this boundary can set it again for the next drain. Why:
 * successful file and HCNAMES flush completion is the only point at which
 * Pattern SRAM may be considered persisted. Affiliate: Pattern drain callback.
 */
void autosave_clearPatternDirty(uint8_t scene_index)
{
    uint32_t primask;

    if (scene_index >= SCENE_COUNT)
        return;
    primask = autosave_irqSave();
    autosave_pattern_dirty_mask &= (uint16_t)~(1u << scene_index);
    autosave_irqRestore(primask);
}

/*
 * Read the latest semantic Pattern mutation timestamp.
 *
 * Input: none. Output: the aligned TIM2 microsecond value captured by the
 * most recent autosave_markPatternDirty() call, or zero after lifecycle
 * discard. Why: filesystem.c computes wrap-safe quiet-window elapsed time
 * without exposing the timestamp's storage or taking ownership of it.
 * Affiliate: filesystem_autosavePatternDrainSchedule_tick().
 */
uint32_t autosave_lastPatternSemanticUs(void)
{
    return autosave_last_pattern_semantic_us;
}

/* Contract in Autosave.h (S108). */
uint32_t autosave_lastScalarMutationUs(void)
{
    return autosave_last_scalar_mutation_us;
}

/*
 * Record one completed physical pool relocation in the non-semantic mask.
 *
 * What: sets the Scene's bit in autosave_nonsemantic_pattern_dirty_mask
 * without touching card-clean, semantic Pattern dirty, or the HCNAMES
 * refreshed witness. Why: a physical relocation changes pool-block addresses
 * and bitmap runs but does not change musical content; it must be
 * distinguishable from a real edit so the scheduler can run it at strictly
 * lower priority. Input: scene_index 0..15. Output: one atomically set bit
 * while mutation tracking is enabled; ignored otherwise. Affiliates:
 * PatternStackService.c relocation executor and filesystem.c scheduler.
 */
void autosave_markNonSemanticPatternDirty(uint8_t scene_index)
{
    uint32_t primask;

    if (!autosave_mutation_tracking_enabled || scene_index >= SCENE_COUNT)
        return;
    primask = autosave_irqSave();
    autosave_nonsemantic_pattern_dirty_mask |= (uint16_t)(1u << scene_index);
    autosave_irqRestore(primask);
}

/*
 * Read the pending non-semantic Pattern Scene mask without consuming bits.
 *
 * Input: none. Output: one bit per Scene requiring a non-semantic Pattern
 * drain. Why: filesystem.c chooses the next Scene only when no semantic or
 * parameter work is pending. Affiliate:
 * filesystem_autosaveNonSemanticPatternDrainSchedule_tick().
 */
uint16_t autosave_nonSemanticPatternDirtyMask(void)
{
    return autosave_nonsemantic_pattern_dirty_mask;
}

/*
 * Clear one non-semantic Pattern dirty bit after its durable transaction.
 *
 * Input: scene_index 0..15. Output: one atomically cleared bit; a relocation
 * arriving after this boundary can set it again for the next drain. Why: the
 * scheduler consumes one Scene's bit before snapshot and restores it on
 * failure; on success the bit stays clear until a later relocation. Affiliate:
 * filesystem.c non-semantic Pattern drain scheduler and completion callback.
 */
void autosave_clearNonSemanticPatternDirty(uint8_t scene_index)
{
    uint32_t primask;

    if (scene_index >= SCENE_COUNT)
        return;
    primask = autosave_irqSave();
    autosave_nonsemantic_pattern_dirty_mask &=
        (uint16_t)~(1u << scene_index);
    autosave_irqRestore(primask);
}

/*
 * Atomically OR one set of bits into one canonical mask byte.
 *
 * Inputs: bounded mask-byte index and set-bit pattern. Output: those bits are
 * retained without losing concurrent foreground/interrupt producers, while
 * autosave_dirty_count increases only for 0-to-1 transitions. Why: every
 * producer, recovery merge, and rollback has identical OR semantics, and the
 * count must remain an exact population of the canonical mask. The caller
 * performs range checks so this helper stays one-byte and bounded. Affiliate:
 * autosave_maskBitTake() is the balancing consume path.
 */
static void autosave_maskByteOr(uint16_t mask_byte, uint8_t bits)
{
    /* The fresh-bit delta is kept inside the same PRIMASK boundary as the
     * mask OR, so recovery merge and rollback re-ORs cannot double-count. */
    uint32_t primask = autosave_irqSave();
    uint8_t old = autosave_dirty_mask[mask_byte];
    uint8_t fresh = (uint8_t)(bits & (uint8_t)~old);

    autosave_dirty_mask[mask_byte] = (uint8_t)(old | bits);
    autosave_dirty_count = (uint16_t)(
        autosave_dirty_count + popcount8_lut[fresh]);
    autosave_irqRestore(primask);
}

/*
 * Set one payload bit for an ordinary retained mutation when tracking is live.
 *
 * Inputs: validated payload-relative offset. Output: its LSB-first bit is
 * atomically ORed and this helper returns one, or it returns zero without a
 * change while the tracking/range guard rejects it. Why: initialization/load
 * setup must not manufacture mutations, and owner modules must not know mask
 * geometry. Affiliates: every typed marker below and the filesystem
 * boot-lifecycle tracking gate.
 */
static uint8_t autosave_markPayloadOffsetDirty(uint16_t payload_offset)
{
    if (!autosave_mutation_tracking_enabled ||
        payload_offset >= AUTOSAVE_PAYLOAD_BYTES) {
        return 0u;
    }
    autosave_maskByteOr(
        (uint16_t)(payload_offset >> 3u),
        (uint8_t)(1u << (payload_offset & 7u)));
    /*
     * S090 P2: an accepted scalar mark is the user "doing something" (R1).
     * Release the boot-settle hold so the scheduler may write the owed and
     * the new work together. Only marks past the tracking/range guard reach
     * this point; the drain's error restore uses autosave_maskByteOr()
     * directly and never passes here.
     */
    autosave_boot_hold = 0u;
    /*
     * S108: stamp the scalar quiet window. Every accepted per-cell mark reaches
     * here: menu and pot edits, MIDI CC / NRPN / Learn / program change, Morph
     * and global Morph, generator and source changes, all through the typed
     * markers above. A re-mark of an already dirty cell still restamps (a sweep
     * keeps the window open). The drain's error restore and the winner merge
     * use autosave_maskByteOr() directly and do not restamp. One TIM2 read and
     * one aligned 32-bit store: atomic when a mark comes from TIM3 context.
     * The stamp is (t - 1) | 1: never 0 ("never"), and never after t. A plain
     * t | 1 is t + 1 when t is even, so a reader in the same microsecond saw
     * now - stamp wrap to 2^32 - 1 and took the edit as long past.
     */
    autosave_last_scalar_mutation_us = (timebase_tim2Now() - 1u) | 1u;
    /*
     * Record only dirty bits that passed this helper's tracking/range guard.
     * Input is the canonical payload offset just ORed into the retained mask;
     * output is a RAM-only trace point with no scheduler or filesystem side
     * effect. Why: this is the sole scalar dirty-production funnel, so it
     * proves an accepted Phase 1 mutation reached canonical autosave state.
     */
    autosaveTrace_record(AUTOSAVE_TRACE_STAGE_DIRTY, 0u,
                         (uint32_t)payload_offset);
    /*
     * Report the accepted publication to compound markers. Why: only this
     * scalar funnel can prove a requested cell survived both tracking and
     * range guards before the canonical mask was changed.
     */
    return 1u;
}

/*
 * Mark a contiguous payload range dirty in one short critical section
 * (S082 P2 fix 2).
 *
 * What: ORs every payload bit in [first, first + count) into the canonical
 * mask, whole mask bytes at a time (partial edge bytes masked), and adds each
 * newly set bit to autosave_dirty_count, all inside one IRQ save/restore. No
 * per-byte trace record is written; the caller emits one witness. Rejected
 * while tracking is disabled or when the range starts outside the payload;
 * an end past the payload is clamped.
 * Why: marking a whole replaced Scene byte-by-byte costs one IRQ round trip
 * and one DEV trace record per byte, about 20,000 of each for a 16-Scene Bank
 * load in one foreground call, which stalls audio rendering long enough to
 * underrun while Scene 17 plays. A whole Scene section is 239 mask bytes, so
 * one pass takes a few microseconds. The drain discards dirty bits that have
 * no live getter, so including reserved bytes is harmless.
 * Inputs: payload-relative first offset, byte count; tracking flag.
 * Outputs: autosave_dirty_mask and autosave_dirty_count; returns the number
 * of newly set bits (0 when rejected or already dirty).
 * Accessors: autosave_markSceneWithoutPatternDirty().
 * Affiliates: autosave_maskByteOr() (the single-byte form with the same
 * fresh-bit accounting), autosave_markPayloadOffsetDirty() (per-cell
 * producer), drain phase 56 / autosave_getLivePayloadByte().
 */
static uint16_t autosave_maskPayloadRangeDirty(uint16_t first, uint16_t count)
{
    uint16_t end;
    uint16_t offset;
    uint16_t fresh_total = 0u;
    uint32_t primask;

    if (!autosave_mutation_tracking_enabled || count == 0u ||
        first >= AUTOSAVE_PAYLOAD_BYTES)
        return 0u;
    end = (uint16_t)(first + count);
    if (end > AUTOSAVE_PAYLOAD_BYTES || end < first)
        end = AUTOSAVE_PAYLOAD_BYTES;
    primask = autosave_irqSave();
    offset = first;
    while (offset < end) {
        uint16_t mask_byte = (uint16_t)(offset >> 3u);
        uint8_t first_bit = (uint8_t)(offset & 7u);
        uint16_t span = (uint16_t)(8u - first_bit);
        uint8_t bits;
        uint8_t old;
        uint8_t fresh;

        if (span > (uint16_t)(end - offset))
            span = (uint16_t)(end - offset);
        bits = (uint8_t)(((1u << span) - 1u) << first_bit);
        old = autosave_dirty_mask[mask_byte];
        fresh = (uint8_t)(bits & (uint8_t)~old);
        autosave_dirty_mask[mask_byte] = (uint8_t)(old | bits);
        fresh_total = (uint16_t)(fresh_total + popcount8_lut[fresh]);
        offset = (uint16_t)(offset + span);
    }
    autosave_dirty_count = (uint16_t)(autosave_dirty_count + fresh_total);
    autosave_irqRestore(primask);
    /* S090 P2: an accepted range mark (Scene/Bank replacement by a load) is a
     * user action; release the boot-settle hold, as the per-cell funnel does. */
    autosave_boot_hold = 0u;
    /*
     * S108: an accepted range mark (a Scene or Bank replaced by a load) is an
     * edit for the scalar quiet window too; the parameter writer waits for
     * AUTOSAVE_SCALAR_QUIET_WINDOW_MS after the latest one. (t - 1) | 1 keeps
     * 0 meaning "never" and never lands after t (see the per-cell funnel).
     */
    autosave_last_scalar_mutation_us = (timebase_tim2Now() - 1u) | 1u;
    return fresh_total;
}

/* Return the validated payload-relative base for one resident Scene. */
static uint8_t autosave_scenePayloadBase(uint8_t scene_index,
                                         uint16_t *payload_base)
{
    if (!payload_base || scene_index >= AUTOSAVE_SCENE_COUNT ||
        !bank_scenePresent(scene_index)) {
        return 0u;
    }
    *payload_base = (uint16_t)(AUTOSAVE_BANK_SECTION_BYTES +
        ((uint16_t)scene_index * AUTOSAVE_SCENE_SECTION_BYTES));
    return 1u;
}

/* Return one little-endian byte after the owning field selected its width. */
static uint8_t autosave_u16Byte(uint16_t value, uint8_t byte_index)
{
    return (uint8_t)(value >> ((uint16_t)byte_index * 8u));
}

/* Return one little-endian byte after the owning field selected its width. */
static uint8_t autosave_u32Byte(uint32_t value, uint8_t byte_index)
{
    return (uint8_t)(value >> ((uint32_t)byte_index * 8u));
}

/*
 * Return one zero-padded display-name cell without temporary storage.
 *
 * Inputs: an eight-cell HCNAMES/BankData display field and byte index. Output:
 * embedded printable characters are retained while trailing spaces/NULs and
 * non-printable cells become zero. Affiliates: initial formatting and runtime
 * Bank-identity validation, which must normalize names identically.
 */
static uint8_t autosave_nameByte(const char name[AUTOSAVE_NAME_BYTES],
                                 uint8_t byte_index)
{
    uint8_t length = AUTOSAVE_NAME_BYTES;

    while (length > 0u &&
           (name == NULL || name[length - 1u] == '\0' ||
            name[length - 1u] == ' ')) {
        length--;
    }
    if (byte_index >= length)
        return 0u;
    if ((uint8_t)name[byte_index] < 0x20u ||
        (uint8_t)name[byte_index] > 0x7eu) {
        return 0u;
    }
    return (uint8_t)name[byte_index];
}

/*
 * Project one filesystem-owned HCNAMES source word into one record byte.
 *
 * Inputs: a fixed HCNAMES row and little-endian byte index 0..1. Output: the
 * masked 13-bit resident source byte, or zero for an invalid request. Why:
 * source provenance is not retained in SceneData/KitData/InstrumentManager;
 * filesystem_residentSource() is the public accessor that removes refreshed,
 * dirty, and reserved metadata bits. This helper performs no I/O or mutation.
 * Affiliates: source dispatch in autosave_getLivePayloadByte() and the Phase C
 * source-field geometry in Autosave.h.
 */
static uint8_t autosave_getSourceByte(uint16_t hcnames_row,
                                      uint8_t byte_index,
                                      uint8_t *value)
{
    uint16_t source;

    if (!value || byte_index >= AUTOSAVE_SOURCE_BYTES ||
        hcnames_row >= AUTOSAVE_HCNAMES_ROW_COUNT) {
        return 0u;
    }
    source = filesystem_residentSource(hcnames_row);
    *value = (uint8_t)(source >> ((uint16_t)byte_index * 8u));
    return 1u;
}

/*
 * Resolve one byte of a deterministic name-only baseline record.
 *
 * Inputs: absolute record offset, generation, Bank slot, CRC, Bank name, and
 * complete HCNAMES image. Output: the exact byte written during boot creation
 * or no-valid-record recovery. Mask/parameter/Effect/padding cells remain zero
 * by design; this milestone does not claim that a regenerated baseline is a
 * complete Bank snapshot.
 */
static uint8_t autosave_initialRecordByte(
    uint32_t record_offset,
    uint32_t generation,
    uint16_t bank_slot,
    uint32_t crc32c,
    const char bank_name[AUTOSAVE_NAME_BYTES],
    const char resident_names[AUTOSAVE_HCNAMES_ROW_COUNT]
                             [AUTOSAVE_HCNAMES_ROW_BYTES])
{
    uint8_t scene;

    if (record_offset < AUTOSAVE_HEADER_BYTES) {
        switch (record_offset) {
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 0u: return 'H';
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 1u: return 'C';
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 2u: return 'P';
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 3u: return 'R';
        case AUTOSAVE_HEADER_VERSION_OFFSET:
            return AUTOSAVE_HEADER_FORMAT_VERSION;
        case AUTOSAVE_HEADER_COMMIT_OFFSET:
            return AUTOSAVE_HEADER_COMMIT_VALID;
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 0u:
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 1u:
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 2u:
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 3u:
            return autosave_u32Byte(
                generation,
                (uint8_t)(record_offset - AUTOSAVE_HEADER_GENERATION_OFFSET));
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 0u:
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 1u:
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 2u:
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 3u:
            return autosave_u32Byte(
                crc32c,
                (uint8_t)(record_offset - AUTOSAVE_HEADER_CRC32C_OFFSET));
        case AUTOSAVE_HEADER_PROBE_COUNTER_OFFSET:
            /* New baselines begin with the diagnostic writer witness at zero. */
            return 0u;
        default:
            return 0u;
        }
    }

    if (record_offset >= AUTOSAVE_BANK_SLOT_OFFSET &&
        record_offset < AUTOSAVE_BANK_SLOT_OFFSET + 2u) {
        return autosave_u16Byte(
            bank_slot,
            (uint8_t)(record_offset - AUTOSAVE_BANK_SLOT_OFFSET));
    }
    if (record_offset >= AUTOSAVE_BANK_NAME_OFFSET &&
        record_offset < AUTOSAVE_BANK_NAME_OFFSET + AUTOSAVE_NAME_BYTES) {
        return autosave_nameByte(
            bank_name, (uint8_t)(record_offset - AUTOSAVE_BANK_NAME_OFFSET));
    }

    if (!resident_names)
        return 0u;

    for (scene = 0u; scene < AUTOSAVE_SCENE_COUNT; scene++) {
        uint32_t scene_offset = AUTOSAVE_SCENES_OFFSET +
            ((uint32_t)scene * AUTOSAVE_SCENE_SECTION_BYTES);
        uint32_t kit_name_offset = scene_offset + AUTOSAVE_KIT_OFFSET +
            AUTOSAVE_KIT_NAME_OFFSET;
        uint8_t instrument;

        if (record_offset >= scene_offset + AUTOSAVE_SCENE_NAME_OFFSET &&
            record_offset < scene_offset + AUTOSAVE_SCENE_NAME_OFFSET +
                            AUTOSAVE_NAME_BYTES) {
            return autosave_nameByte(
                resident_names[AUTOSAVE_HCNAMES_SCENE_BASE + scene],
                (uint8_t)(record_offset - scene_offset -
                          AUTOSAVE_SCENE_NAME_OFFSET));
        }
        if (record_offset >= kit_name_offset &&
            record_offset < kit_name_offset + AUTOSAVE_NAME_BYTES) {
            return autosave_nameByte(
                resident_names[AUTOSAVE_HCNAMES_KIT_BASE + scene],
                (uint8_t)(record_offset - kit_name_offset));
        }
        /* Effect names are baseline-only identity cells (Session 072 ST6). */
        {
            uint32_t effect_name_offset = scene_offset +
                AUTOSAVE_EFFECT_OFFSET + AUTOSAVE_EFFECT_NAME_OFFSET;

            if (record_offset >= effect_name_offset &&
                record_offset < effect_name_offset + AUTOSAVE_NAME_BYTES) {
                return autosave_nameByte(
                    resident_names[AUTOSAVE_HCNAMES_EFFECT_BASE + scene],
                    (uint8_t)(record_offset - effect_name_offset));
            }
        }
        for (instrument = 0u;
             instrument < AUTOSAVE_INSTRUMENTS_PER_KIT;
             instrument++) {
            uint16_t name_row = (uint16_t)(
                AUTOSAVE_HCNAMES_INSTRUMENT_BASE +
                ((uint16_t)scene * AUTOSAVE_INSTRUMENTS_PER_KIT) +
                instrument);
            uint32_t instrument_name_offset = scene_offset +
                AUTOSAVE_KIT_OFFSET + AUTOSAVE_KIT_INSTRUMENTS_OFFSET +
                ((uint32_t)instrument * AUTOSAVE_INSTRUMENT_RECORD_BYTES) +
                AUTOSAVE_INSTRUMENT_NAME_OFFSET;

            if (record_offset >= instrument_name_offset &&
                record_offset <
                    instrument_name_offset + AUTOSAVE_NAME_BYTES) {
                return autosave_nameByte(
                    resident_names[name_row],
                    (uint8_t)(record_offset - instrument_name_offset));
            }
        }
    }
    return 0u;
}

/* CRC32C (Castagnoli, reflected) update with no table or retained RAM. */
static uint32_t autosave_crc32cUpdate(uint32_t crc, uint8_t value)
{
    uint8_t bit;

    crc ^= value;
    for (bit = 0u; bit < 8u; bit++) {
        crc = (crc & 1u) ? ((crc >> 1u) ^ 0x82f63b78u) : (crc >> 1u);
    }
    return crc;
}

uint32_t autosave_recordCrcBegin(void)
{
    /* CRC32C starts inverted; callers retain this scalar between SD chunks. */
    return 0xffffffffu;
}

uint32_t autosave_recordCrcUpdate(uint32_t crc32c,
                                  uint32_t absolute_offset,
                                  const uint8_t *src,
                                  uint16_t byte_count)
{
    uint16_t i;

    /*
     * Apply the wire-level CRC exception in one place.
     *
     * Inputs: running accumulator and one record interval. Output: updated
     * accumulator with stored CRC bytes logically zero. Why: validation,
     * initial formatting, and transformed copy-forward must never diverge on
     * the checksum's self-reference rule. Oversized input is rejected without
     * advancing any state so an accidental caller cannot conceal unbounded
     * foreground CRC work behind this low-level helper.
     */
    if (!src || byte_count > AUTOSAVE_CRC_BYTES_PER_TICK)
        return crc32c;
    for (i = 0u; i < byte_count; i++) {
        uint32_t record_offset = absolute_offset + i;
        uint8_t value = src[i];

        if (record_offset >= AUTOSAVE_HEADER_CRC32C_OFFSET &&
            record_offset < AUTOSAVE_HEADER_CRC32C_OFFSET + 4u) {
            value = 0u;
        }
        crc32c = autosave_crc32cUpdate(crc32c, value);
    }
    return crc32c;
}

uint32_t autosave_recordCrcFinish(uint32_t crc32c)
{
    return ~crc32c;
}

uint32_t autosave_crc32cByteUpdate(uint32_t crc32c, uint8_t value)
{
    /* See Autosave.h: this is the raw-byte diagnostic view of the same
     * table-free CRC32C primitive used by the fixed AutoSave record. */
    return autosave_crc32cUpdate(crc32c, value);
}

uint32_t autosave_initialRecordCrcUpdate(
    uint32_t crc32c,
    uint32_t absolute_offset,
    uint16_t byte_count,
    uint32_t generation,
    uint16_t bank_slot,
    const char bank_name[AUTOSAVE_NAME_BYTES],
    const char resident_names[AUTOSAVE_HCNAMES_ROW_COUNT]
                             [AUTOSAVE_HCNAMES_ROW_BYTES])
{
    uint16_t i;

    /*
     * Synthesize only one bounded initial-image interval for the CRC stream.
     *
     * Inputs: the caller-retained accumulator/cursor and immutable creation
     * identity. Output: the accumulator after no more than the configured
     * CPU-work budget. Why: creation and recovery must yield between CRC
     * intervals instead of monopolizing a foreground pass; neither path needs
     * a record-sized image. The stored CRC field is synthesized as zero here,
     * matching autosave_recordCrcUpdate()'s wire exception.
     */
    if (!bank_name || !resident_names ||
        absolute_offset >= AUTOSAVE_RECORD_BYTES)
        return crc32c;
    if (byte_count > AUTOSAVE_CRC_BYTES_PER_TICK)
        byte_count = AUTOSAVE_CRC_BYTES_PER_TICK;
    if (byte_count > AUTOSAVE_RECORD_BYTES - absolute_offset)
        byte_count = (uint16_t)(AUTOSAVE_RECORD_BYTES - absolute_offset);

    for (i = 0u; i < byte_count; i++) {
        uint8_t value = autosave_initialRecordByte(
            absolute_offset + i, generation, bank_slot, 0u,
            bank_name, resident_names);

        crc32c = autosave_recordCrcUpdate(
            crc32c, absolute_offset + i, &value, 1u);
    }
    return crc32c;
}

void autosave_formatInitialChunk(
    uint8_t *dst,
    uint32_t absolute_offset,
    uint16_t byte_count,
    uint32_t generation,
    uint16_t bank_slot,
    uint32_t crc32c,
    const char bank_name[AUTOSAVE_NAME_BYTES],
    const char resident_names[AUTOSAVE_HCNAMES_ROW_COUNT]
                             [AUTOSAVE_HCNAMES_ROW_BYTES])
{
    uint32_t chunk_end;
    uint16_t i;

    /*
     * Recreate one bounded interval without a record-sized buffer.
     *
     * Inputs are the identity/control values used for the precomputed CRC.
     * Output is deterministic for any accepted subrange. Affiliates:
     * filesystem boot creation and no-valid-record recovery writers.
     */
    if (!dst || byte_count == 0u || absolute_offset >= AUTOSAVE_RECORD_BYTES)
        return;
    chunk_end = absolute_offset + byte_count;
    if (chunk_end > AUTOSAVE_RECORD_BYTES)
        byte_count = (uint16_t)(AUTOSAVE_RECORD_BYTES - absolute_offset);

    for (i = 0u; i < byte_count; i++) {
        dst[i] = autosave_initialRecordByte(
            absolute_offset + i, generation, bank_slot, crc32c,
            bank_name, resident_names);
    }
}

void autosave_streamValidationBegin(autosave_stream_validation_t *state)
{
    /*
     * Initialize one caller-owned candidate pass.
     *
     * Output begins optimistic and is invalidated by malformed, discontinuous,
     * short, or overlong input. No hidden state survives between A and B.
     */
    if (!state)
        return;
    memset(state, 0, sizeof(*state));
    state->crc32c = autosave_recordCrcBegin();
    state->header_valid = 1u;
}

void autosave_streamValidationUpdate(autosave_stream_validation_t *state,
                                     uint32_t absolute_offset,
                                     const uint8_t *src,
                                     uint16_t byte_count)
{
    uint16_t i;

    /*
     * Parse one strictly sequential candidate interval.
     *
     * Inputs must begin exactly at bytes_seen and remain within the fixed
     * record. Output accumulates header/Bank identity and CRC. Discontinuity
     * fails closed rather than accepting a reordered or partially sought file.
     */
    if (!state || !src || absolute_offset != state->bytes_seen ||
        absolute_offset > AUTOSAVE_RECORD_BYTES ||
        byte_count > AUTOSAVE_CRC_BYTES_PER_TICK ||
        byte_count > AUTOSAVE_RECORD_BYTES - absolute_offset) {
        if (state)
            state->header_valid = 0u;
        return;
    }

    for (i = 0u; i < byte_count; i++) {
        uint32_t record_offset = absolute_offset + i;
        uint8_t value = src[i];

        switch (record_offset) {
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 0u:
            if (value != 'H') state->header_valid = 0u;
            break;
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 1u:
            if (value != 'C') state->header_valid = 0u;
            break;
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 2u:
            if (value != 'P') state->header_valid = 0u;
            break;
        case AUTOSAVE_HEADER_MAGIC_OFFSET + 3u:
            if (value != 'R') state->header_valid = 0u;
            break;
        case AUTOSAVE_HEADER_VERSION_OFFSET:
            if (value != AUTOSAVE_HEADER_FORMAT_VERSION)
                state->header_valid = 0u;
            break;
        case AUTOSAVE_HEADER_COMMIT_OFFSET:
            if (value != AUTOSAVE_HEADER_COMMIT_VALID)
                state->header_valid = 0u;
            break;
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 0u:
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 1u:
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 2u:
        case AUTOSAVE_HEADER_GENERATION_OFFSET + 3u:
            state->generation |= (uint32_t)value <<
                ((record_offset - AUTOSAVE_HEADER_GENERATION_OFFSET) * 8u);
            break;
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 0u:
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 1u:
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 2u:
        case AUTOSAVE_HEADER_CRC32C_OFFSET + 3u:
            state->stored_crc32c |= (uint32_t)value <<
                ((record_offset - AUTOSAVE_HEADER_CRC32C_OFFSET) * 8u);
            break;
        case AUTOSAVE_HEADER_PROBE_COUNTER_OFFSET:
            state->probe_counter = value;
            break;
        default:
            break;
        }

        if (record_offset >= AUTOSAVE_BANK_SLOT_OFFSET &&
            record_offset < AUTOSAVE_BANK_SLOT_OFFSET + 2u) {
            state->bank_slot |= (uint16_t)value <<
                ((record_offset - AUTOSAVE_BANK_SLOT_OFFSET) * 8u);
        } else if (record_offset >= AUTOSAVE_BANK_NAME_OFFSET &&
                   record_offset <
                       AUTOSAVE_BANK_NAME_OFFSET + AUTOSAVE_NAME_BYTES) {
            state->bank_name[record_offset - AUTOSAVE_BANK_NAME_OFFSET] =
                (char)value;
        }
    }
    state->crc32c = autosave_recordCrcUpdate(
        state->crc32c, absolute_offset, src, byte_count);
    state->bytes_seen += byte_count;
}

uint8_t autosave_streamValidationFinish(
    const autosave_stream_validation_t *state)
{
    /*
     * Accept only after the exact final byte and CRC have arrived.
     *
     * This prevents a plausible header/early commit marker from accepting a
     * torn or old-size file before its fixed-length checksum is proven.
     */
    if (!state || !state->header_valid ||
        state->bytes_seen != AUTOSAVE_RECORD_BYTES) {
        return 0u;
    }
    return (uint8_t)(autosave_recordCrcFinish(state->crc32c) ==
                     state->stored_crc32c);
}

uint8_t autosave_streamValidationMatchesBank(
    const autosave_stream_validation_t *state,
    uint16_t bank_slot,
    const char bank_name[AUTOSAVE_NAME_BYTES])
{
    uint8_t i;

    /*
     * Bind one validated candidate to the current resident Bank.
     *
     * Inputs are the parsed little-endian slot/name and BankData identity.
     * Output rejects either mismatch before copy-forward. Name normalization is
     * shared with baseline creation so display-space padding cannot disagree.
     */
    if (!state || state->bank_slot != bank_slot)
        return 0u;
    for (i = 0u; i < AUTOSAVE_NAME_BYTES; i++) {
        if ((uint8_t)state->bank_name[i] != autosave_nameByte(bank_name, i))
            return 0u;
    }
    return 1u;
}

/*
 * Project one existing Scene setting into its ordered binary parameter index.
 *
 * Inputs: retained Scene and a named index below AUTOSAVE_SCENE_PARAM_COUNT.
 * Output: one byte and success.
 * Affiliates: sceneset.scg's identical logical field order and the public live
 * payload getter below. No C struct layout is serialized.
 */
static uint8_t autosave_getSceneParameter(const scene_t *scene,
                                          uint8_t parameter_index,
                                          uint8_t *value)
{
    if (!scene || !value ||
        parameter_index >= AUTOSAVE_SCENE_PARAM_COUNT) {
        return 0u;
    }
    if (parameter_index == AUTOSAVE_SCENE_PARAM_MORPH_AMOUNT) {
        *value = scene->settings.morph_amount;
    } else if (parameter_index >= AUTOSAVE_SCENE_PARAM_VOICE_MORPH_BASE &&
               parameter_index < AUTOSAVE_SCENE_PARAM_RESERVED_7) {
        *value = scene->settings.voice_morph_amount[
            parameter_index - AUTOSAVE_SCENE_PARAM_VOICE_MORPH_BASE];
    } else if (parameter_index == AUTOSAVE_SCENE_PARAM_RESERVED_7) {
        /* S075: retired global decimation; neutral constant for old readers. */
        *value = 127u;
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_FX_SEND_BASE) {
        *value = scene->settings.audio_out[
            parameter_index - AUTOSAVE_SCENE_PARAM_AUDIO_OUT_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_FADER_BASE) {
        *value = scene->settings.fx_send_amount[
            parameter_index - AUTOSAVE_SCENE_PARAM_FX_SEND_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_MIDI_CHANNEL_BASE) {
        *value = scene->settings.fader_setting[
            parameter_index - AUTOSAVE_SCENE_PARAM_FADER_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_MIDI_NOTE_BASE) {
        *value = scene->settings.midi_channel[
            parameter_index - AUTOSAVE_SCENE_PARAM_MIDI_CHANNEL_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_EFFECT_MORPH) {
        *value = scene->settings.midi_note[
            parameter_index - AUTOSAVE_SCENE_PARAM_MIDI_NOTE_BASE];
    } else if (parameter_index == AUTOSAVE_SCENE_PARAM_EFFECT_MORPH) {
        /* Index 40 is the retained Scene Effect Morph amount. */
        *value = scene->settings.effect_morph_amount;
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE) {
        /* Indices 41..44 are the S074 bus compressor settings (cmp..csc). */
        *value = scene->settings.bus_comp[
            parameter_index - AUTOSAVE_SCENE_PARAM_BUS_COMP_BASE];
    } else if (parameter_index <
               AUTOSAVE_SCENE_PARAM_TRACK_MORPH_LENGTH_BASE) {
        /* Indices 45..50 are the FX-send Morph endpoints (S075 F2-H). */
        *value = scene->settings.fx_send_morph[
            parameter_index - AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE];
    } else if (parameter_index <
               AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SCALE_BASE) {
        /* Indices 51..57 are the S078 track Morph length endpoints. */
        *value = scene->settings.track_morph_length[
            parameter_index - AUTOSAVE_SCENE_PARAM_TRACK_MORPH_LENGTH_BASE];
    } else if (parameter_index <
               AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SHUFFLE_BASE) {
        /* Indices 58..64 are the S078 track Morph scale endpoints. */
        *value = scene->settings.track_morph_scale[
            parameter_index - AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SCALE_BASE];
    } else if (parameter_index <
               AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE) {
        /* Indices 65..71 are the S078 track Morph shuffle endpoints. */
        *value = scene->settings.track_morph_shuffle[
            parameter_index - AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SHUFFLE_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE) {
        /* Indices 72..73 are the S080 Scene chain conditions. */
        *value = scene->settings.chain_condition[
            parameter_index - AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_BASE) {
        /* Indices 74..75 are the S080 Scene chain next-scene values. */
        *value = scene->settings.chain_next[
            parameter_index - AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE];
    } else {
        /* Indices 76..152 are the S106 P7 generator block, in byte order. */
        *value = ((const uint8_t *)&scene->settings.gen)[
            parameter_index - AUTOSAVE_SCENE_PARAM_GEN_BASE];
    }
    return 1u;
}

/*
 * Project one live Effect cell into its ordered wire index.
 *
 * Inputs: resident Scene, Effect-relative parameter index, and result cell.
 * Output: one byte and success, or 0 for the reserved tail. The 16-bit lock
 * mask is emitted little-endian. Explicit projection prevents C padding or
 * field order from becoming a file-format dependency. Affiliates: the
 * SceneData Effect setters and autosave_applyEffectPayload()
 * (the boot reader).
 */
static uint8_t autosave_getEffectParameter(const scene_t *scene,
                                           uint16_t parameter_index,
                                           uint8_t *value)
{
    const effect_record_t *effect;

    if (!scene || !value ||
        parameter_index >= AUTOSAVE_EFFECT_PARAM_COUNT) {
        return 0u;
    }
    effect = &scene->effect;
    if (parameter_index == AUTOSAVE_EFFECT_PARAM_SEQ_RUN_MODE) {
        *value = effect->seq_run_mode;
    } else if (parameter_index == AUTOSAVE_EFFECT_PARAM_SEQ_LENGTH) {
        *value = effect->seq_length;
    } else if (parameter_index == AUTOSAVE_EFFECT_PARAM_SEQ_STEP_SCALE) {
        *value = effect->seq_step_scale;
    } else if (parameter_index < AUTOSAVE_EFFECT_PARAM_MORPH_BASE) {
        *value = effect->normal[
            parameter_index - AUTOSAVE_EFFECT_PARAM_NORMAL_BASE];
    } else if (parameter_index < AUTOSAVE_EFFECT_PARAM_STEPS_BASE) {
        *value = effect->morph[
            parameter_index - AUTOSAVE_EFFECT_PARAM_MORPH_BASE];
    } else {
        uint16_t step_relative = (uint16_t)(
            parameter_index - AUTOSAVE_EFFECT_PARAM_STEPS_BASE);
        const effect_seq_step_t *step = &effect->steps[
            step_relative / AUTOSAVE_EFFECT_STEP_BYTES];
        uint8_t field = (uint8_t)(step_relative % AUTOSAVE_EFFECT_STEP_BYTES);

        if (field == AUTOSAVE_EFFECT_STEP_MASK_LO_OFFSET)
            *value = (uint8_t)(step->lock_mask & 0xffu);
        else if (field == AUTOSAVE_EFFECT_STEP_MASK_HI_OFFSET)
            *value = (uint8_t)(step->lock_mask >> 8);
        else
            *value = step->value[field - AUTOSAVE_EFFECT_STEP_VALUES_OFFSET];
    }
    return 1u;
}

/*
 * Which Instrument cells the AutoSave record carries (S107 P2).
 *
 * What:       1 when a type stores the Normal (morph 0) or Morph (morph 1)
 *             endpoint of descriptor_index: index below
 *             instrumentManager_storageRowCount(type) (and the 64-cell
 *             image), and for Morph only a morphable descriptor; else 0.
 * Why:        one rule for the live getter, the record apply and the dirty
 *             markers, so a Basic Colloid / Alkaline's held effect rows
 *             (59..62 / 31..34) are written, restored and marked like every
 *             other stored cell (R-HOLD; before S107 the bound was the type's
 *             own descriptor_count). An Advanced type and every other type
 *             keep their previous cell set.
 * Inputs:     the slot's type, descriptor index, endpoint flag.
 * Outputs:    1 stored / 0 not stored. Pure.
 * Accessors:  autosave_getLivePayloadByte(), autosave_applyInstrumentPayload(),
 *             autosave_instrumentMarkerBase() and the whole-instrument loops.
 * Affiliates: the Instrument text writer's [params] / [morph] rule
 *             (storage_formatInstrumentLineView()), host law SF-HOLD-AS.
 */
static uint8_t autosave_instrumentCellStored(instrument_type_t type,
                                             uint8_t descriptor_index,
                                             uint8_t morph)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);

    if (!entry || descriptor_index >= INSTRUMENT_PARAM_COUNT ||
        descriptor_index >= instrumentManager_storageRowCount(type))
        return 0u;
    if (morph && (entry->descriptors[descriptor_index].flags &
                  INSTRUMENT_PARAM_FLAG_MORPHABLE) == 0u)
        return 0u;
    return 1u;
}

uint8_t autosave_getLivePayloadByte(uint16_t payload_offset, uint8_t *value)
{
    uint16_t relative;
    uint8_t scene_index;
    const scene_t *scene;

    /*
     * Map every currently existing Bank-owned byte before repeated Scenes.
     *
     * Inputs are payload-relative positions 0..127. Outputs use explicit
     * little-endian BankData getters for the restore/presence/edit masks and
     * the same zero-padding normalization as creation/validation for the live
     * BankData display name. Why: a dirty Bank-name cell must capture an
     * in-system rename without reading HCNAMES, while reserved Bank padding
     * still reports nonexistent and can be closed by the drain.
     */
    if (!value || payload_offset >= AUTOSAVE_PAYLOAD_BYTES)
        return 0u;
    if (payload_offset < AUTOSAVE_BANK_SECTION_BYTES) {
        uint16_t bank_value;

        if (payload_offset < 2u) {
            *value = autosave_u16Byte(
                bank_restoreBankSlot(), (uint8_t)payload_offset);
            return 1u;
        }
        if (payload_offset >= 2u &&
            payload_offset < 2u + AUTOSAVE_NAME_BYTES) {
            *value = autosave_nameByte(
                bank_displayName(), (uint8_t)(payload_offset - 2u));
            return 1u;
        }
        if (payload_offset >= 10u && payload_offset < 12u) {
            bank_value = bank_scenePresentMask();
            /*
             * Witness the live present-mask value exactly when the drain
             * captures the field's first byte.
             *
             * Inputs: payload_offset and the resident mask. Output: one B
             * record with the drain-site flag set; value32 packs the resident
             * mask in bits 16..31 and payload offset 10 in bits 0..15. Why:
             * this is the boundary where SRAM becomes captured record bytes,
             * so the trace separates a zero resident value from later copy or
             * offset loss. The first-byte condition avoids duplicate records.
             * Affiliate: filesystem.c's patch application.
             */
            if (payload_offset ==
                (AUTOSAVE_BANK_SCENE_PRESENT_MASK_OFFSET -
                 AUTOSAVE_PAYLOAD_OFFSET)) {
                autosaveTrace_record(
                    AUTOSAVE_TRACE_STAGE_BANK_PRESENT,
                    AUTOSAVE_TRACE_BANK_PRESENT_FLAG_DRAIN,
                    ((uint32_t)bank_value <<
                     AUTOSAVE_TRACE_BANK_PRESENT_MASK_SHIFT) |
                        payload_offset);
            }
            *value = autosave_u16Byte(
                bank_value, (uint8_t)(payload_offset - 10u));
            return 1u;
        }
        if (payload_offset == 12u) {
            *value = bank_activeSceneSlot();
            return 1u;
        }
        if (payload_offset >= 13u &&
            payload_offset < (13u + AUTOSAVE_BANK_VOICE_EDIT_MASK_BYTES)) {
            uint8_t relative = (uint8_t)(payload_offset - 13u);

            /*
             * Capture one byte from one indexed Scene's VOICE edit mask.
             *
             * Inputs: payload-relative offset 13..44. Output: the low/high
             * byte of Scene ((offset - 13) / 2), matching the expanded dirty
             * region and the bank payload apply layout. This read is indexed so
             * capturing one Scene cannot silently duplicate the active entry.
             * Affiliate: AUTOSAVE_BANK_VOICE_EDIT_MASK_BYTES and
             * bank_sceneMaskVoiceEditForScene().
             */
            bank_value = bank_sceneMaskVoiceEditForScene(
                (uint8_t)(relative / 2u));
            *value = autosave_u16Byte(bank_value,
                                      (uint8_t)(relative % 2u));
            return 1u;
        }
        return 0u;
    }

    relative = (uint16_t)(payload_offset - AUTOSAVE_BANK_SECTION_BYTES);
    scene_index = (uint8_t)(relative / AUTOSAVE_SCENE_SECTION_BYTES);
    relative = (uint16_t)(relative % AUTOSAVE_SCENE_SECTION_BYTES);

    /*
     * An absent Scene has no logical parameter owner even though SceneData
     * retains initialized storage for every slot.
     *
     * Input is BankData's presence mask. Output closes any fixture/stale dirty
     * bit for an unavailable Scene without sampling defaults that are not part
     * of the resident Bank.
     */
    if (scene_index >= AUTOSAVE_SCENE_COUNT ||
        !bank_scenePresent(scene_index)) {
        return 0u;
    }
    scene = scene_getConst(scene_index);
    if (!scene)
        return 0u;

    /* Scene bytes 8..9 are HCNAMES source; parameters begin at byte 10. */
    if (relative >= AUTOSAVE_SCENE_SOURCE_OFFSET &&
        relative < AUTOSAVE_SCENE_SOURCE_OFFSET + AUTOSAVE_SOURCE_BYTES) {
        return autosave_getSourceByte(
            (uint16_t)(AUTOSAVE_HCNAMES_SCENE_BASE + scene_index),
            (uint8_t)(relative - AUTOSAVE_SCENE_SOURCE_OFFSET),
            value);
    }
    if (relative >= AUTOSAVE_SCENE_PARAMETERS_OFFSET &&
        relative < AUTOSAVE_SCENE_PARAMETERS_OFFSET +
                   AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES) {
        return autosave_getSceneParameter(
            scene,
            (uint8_t)(relative - AUTOSAVE_SCENE_PARAMETERS_OFFSET),
            value);
    }

    /*
     * Project the live Effect type token (Session 072 step 4).
     *
     * Inputs: Scene-relative bytes 128..130. Output: the registry's three
     * token bytes. The name bytes 131..138 are baseline-only, like every
     * identity name; the source at Scene-relative 558..559 is projected below.
     */
    if (relative >= AUTOSAVE_EFFECT_OFFSET + AUTOSAVE_EFFECT_TYPE_OFFSET &&
        relative < AUTOSAVE_EFFECT_OFFSET + AUTOSAVE_EFFECT_TYPE_OFFSET +
                   AUTOSAVE_EFFECT_TYPE_BYTES) {
        const char *token = effects_typeToken(scene->effect.type);

        if (!token)
            return 0u;
        *value = (uint8_t)token[relative - AUTOSAVE_EFFECT_OFFSET -
                                AUTOSAVE_EFFECT_TYPE_OFFSET];
        return 1u;
    }

    /* Effect source is a live provenance witness after the 419 cells. */
    if (relative >= AUTOSAVE_EFFECT_OFFSET + AUTOSAVE_EFFECT_SOURCE_OFFSET &&
        relative < AUTOSAVE_EFFECT_OFFSET + AUTOSAVE_EFFECT_SOURCE_OFFSET +
                   AUTOSAVE_SOURCE_BYTES) {
        return autosave_getSourceByte(
            (uint16_t)(AUTOSAVE_HCNAMES_EFFECT_BASE + scene_index),
            (uint8_t)(relative - AUTOSAVE_EFFECT_OFFSET -
                      AUTOSAVE_EFFECT_SOURCE_OFFSET),
            value);
    }

    /* Type/name gaps and the live Effect interval are explicit wire regions. */
    if (relative >= AUTOSAVE_EFFECT_OFFSET +
                        AUTOSAVE_EFFECT_PARAMETERS_OFFSET &&
        relative < AUTOSAVE_EFFECT_OFFSET +
                       AUTOSAVE_EFFECT_PARAMETERS_OFFSET +
                       AUTOSAVE_EFFECT_PARAM_COUNT) {
        return autosave_getEffectParameter(
            scene,
            (uint16_t)(relative - AUTOSAVE_EFFECT_OFFSET -
                       AUTOSAVE_EFFECT_PARAMETERS_OFFSET),
            value);
    }
    if (relative < AUTOSAVE_KIT_OFFSET)
        return 0u;

    relative = (uint16_t)(relative - AUTOSAVE_KIT_OFFSET);
    /* Kit bytes 8..9 are HCNAMES source; parameters begin at byte 10. */
    if (relative >= AUTOSAVE_KIT_SOURCE_OFFSET &&
        relative < AUTOSAVE_KIT_SOURCE_OFFSET + AUTOSAVE_SOURCE_BYTES) {
        return autosave_getSourceByte(
            (uint16_t)(AUTOSAVE_HCNAMES_KIT_BASE + scene_index),
            (uint8_t)(relative - AUTOSAVE_KIT_SOURCE_OFFSET),
            value);
    }
    if (relative >= AUTOSAVE_KIT_PARAMETERS_OFFSET &&
        relative < AUTOSAVE_KIT_PARAMETERS_OFFSET +
                   AUTOSAVE_KIT_PARAMETER_ALLOC_BYTES) {
        uint8_t kit_parameter =
            (uint8_t)(relative - AUTOSAVE_KIT_PARAMETERS_OFFSET);

        /*
         * The eight track-7 decay cells (S104 P1: index = 2 x layer +
         * image). Inputs: Kit parameter indices 0..117. Output: indices 0..7
         * sample the retained endpoints; later reserved indices report absent.
         */
        if (kit_parameter < AUTOSAVE_KIT_PARAM_COUNT) {
            const uint8_t layer = (uint8_t)(kit_parameter / 2u);

            *value = (kit_parameter & 1u)
                ? scene->kit.settings.slot6_track7_morph_decay[layer]
                : scene->kit.settings.slot6_track7_decay[layer];
            return 1u;
        }
        return 0u;
    }

    if (relative >= AUTOSAVE_KIT_INSTRUMENTS_OFFSET) {
        uint16_t instrument_relative =
            (uint16_t)(relative - AUTOSAVE_KIT_INSTRUMENTS_OFFSET);
        uint8_t instrument_index = (uint8_t)(
            instrument_relative / AUTOSAVE_INSTRUMENT_RECORD_BYTES);
        uint8_t field_offset = (uint8_t)(
            instrument_relative % AUTOSAVE_INSTRUMENT_RECORD_BYTES);
        const kit_instrument_slot_t *instrument;
        const instrument_registry_entry_t *entry;
        uint8_t descriptor_index;

        if (instrument_index >= AUTOSAVE_INSTRUMENTS_PER_KIT)
            return 0u;
        instrument = &scene->kit.instruments[instrument_index];
        entry = instrumentManager_registryEntry(instrument->type);
        if (!entry || !entry->type_text)
            return 0u;

        /*
         * The type token is resident registry metadata, not HCNAMES.
         *
         * Inputs: Instrument-relative bytes 0..2. Output: the registered
         * lowercase three-character type text required to interpret both
         * endpoint images. Unknown types were rejected above.
         */
        if (field_offset < AUTOSAVE_INSTRUMENT_TYPE_BYTES) {
            if (entry->type_text[field_offset] == '\0')
                return 0u;
            *value = (uint8_t)entry->type_text[field_offset];
            return 1u;
        }

        /* Instrument bytes 11..12 are HCNAMES source after type and name. */
        if (field_offset >= AUTOSAVE_INSTRUMENT_SOURCE_OFFSET &&
            field_offset < AUTOSAVE_INSTRUMENT_SOURCE_OFFSET +
                           AUTOSAVE_SOURCE_BYTES) {
            return autosave_getSourceByte(
                (uint16_t)(AUTOSAVE_HCNAMES_INSTRUMENT_BASE +
                    ((uint16_t)scene_index * AUTOSAVE_INSTRUMENTS_PER_KIT) +
                    instrument_index),
                (uint8_t)(field_offset - AUTOSAVE_INSTRUMENT_SOURCE_OFFSET),
                value);
        }

        /*
         * Normal endpoint cells map directly by descriptor/enum index.
         *
         * Inputs: the fixed 72-byte normal allocation. Output: a byte only
         * when the live type owns that descriptor index; reserve cells beyond
         * descriptor_count report nonexistent without reading array padding.
         */
        if (field_offset >= AUTOSAVE_INSTRUMENT_NORMAL_OFFSET &&
            field_offset < AUTOSAVE_INSTRUMENT_NORMAL_OFFSET +
                           AUTOSAVE_INSTRUMENT_PARAMETER_BYTES) {
            descriptor_index = (uint8_t)(
                field_offset - AUTOSAVE_INSTRUMENT_NORMAL_OFFSET);
            /* S107 P2: the storage rows (held rows included). */
            if (!autosave_instrumentCellStored(instrument->type,
                                               descriptor_index, 0u)) {
                return 0u;
            }
            *value = instrument->parameter_images
                .instrument_parameters[descriptor_index];
            return 1u;
        }

        /*
         * Morph endpoint cells use the same descriptor index and flag policy
         * as the Instrument text writer's [morph] section.
         *
         * Inputs: fixed Morph cell plus registry metadata. Output: retained
         * Morph endpoint only for an in-range Morphable descriptor. Selector
         * rows and reserve cells report nonexistent; derived interpolation is
         * never stored.
         */
        if (field_offset >= AUTOSAVE_INSTRUMENT_MORPH_OFFSET &&
            field_offset < AUTOSAVE_INSTRUMENT_MORPH_OFFSET +
                           AUTOSAVE_INSTRUMENT_PARAMETER_BYTES) {
            descriptor_index = (uint8_t)(
                field_offset - AUTOSAVE_INSTRUMENT_MORPH_OFFSET);
            /* S107 P2: the storage rows (held rows included). */
            if (!autosave_instrumentCellStored(instrument->type,
                                               descriptor_index, 1u)) {
                return 0u;
            }
            *value = instrument->parameter_images
                .morph_instrument_parameters[descriptor_index];
            return 1u;
        }
    }
    return 0u;
}

/*
 * Apply a validated winner record's Bank section to resident BankData.
 *
 * What: the inverse of the Bank portion of autosave_getLivePayloadByte().
 * Reads payload bytes 0..14 and writes them into BankData via the same
 * setters the runtime mutation path uses. Inputs: pointer to the 128-byte
 * Bank section (payload-relative offset 0). Outputs: bank_setRestoreBankSlot,
 * bank_setDisplayName, bank_setScenePresentMask, bank_setActiveSceneSlot,
 * bank_setSceneMaskVoiceEdit all updated. Reserved bytes 15..127 ignored.
 * Why: Case 1 restore populates BankData from the winner with tracking OFF.
 * Affiliates: autosave_getLivePayloadByte() lines 707-759, BankData.h,
 * §10 S061_AUTOSAVE_READER.md.
 */
void autosave_applyBankPayload(const uint8_t *bank_section)
{
    uint16_t bank_value;
    char name_buf[AUTOSAVE_NAME_BYTES + 1u];
    uint8_t i;

    if (!bank_section)
        return;
    bank_value = (uint16_t)(bank_section[0u] |
                            ((uint16_t)bank_section[1u] << 8u));
    bank_setRestoreBankSlot(bank_value);
    for (i = 0u; i < AUTOSAVE_NAME_BYTES; i++)
        name_buf[i] = (char)bank_section[2u + i];
    name_buf[AUTOSAVE_NAME_BYTES] = '\0';
    bank_setDisplayName(name_buf);
    bank_value = (uint16_t)(bank_section[10u] |
                            ((uint16_t)bank_section[11u] << 8u));
    bank_setScenePresentMask(bank_value);
    bank_setActiveSceneSlot(bank_section[12u]);
    /*
     * Restore all per-Scene VOICE edit masks from the Bank payload.
     *
     * Inputs: bytes 13..44, two little-endian bytes for each resident Scene.
     * Output: each indexed BankData entry is restored independently; the
     * active Scene was applied immediately before this loop, so its invariant
     * repair is evaluated against the correct active slot. Old-format records
     * are intentionally not migrated in this product revision.
     *
     * Affiliate: autosave_getLivePayloadByte() emits the same layout and
     * autosave_markBankFieldDirty() dirties the complete 32-byte region.
     */
    {
        uint8_t scene_i;
        for (scene_i = 0u; scene_i < BANK_SCENE_SLOT_COUNT; scene_i++) {
            uint8_t offset = (uint8_t)(13u + scene_i * 2u);
            bank_value = (uint16_t)(bank_section[offset] |
                                    ((uint16_t)bank_section[offset + 1u] << 8u));
            bank_setSceneMaskVoiceEditForScene(scene_i, bank_value);
        }
    }
}

/*
 * Apply a validated winner record's Scene parameters to resident SceneData.
 *
 * What: the inverse of autosave_getSceneParameter(). Reads the 51 live
 * Scene-parameter bytes from the payload and writes them into
 * scene->settings through SceneData's change-aware setters (their dirty
 * notifications no-op while boot tracking is disabled). Inputs: scene_index
 * (0..15), pointer to the 1920-byte Scene section. Outputs: morph_amount,
 * voice_morph_amount[6], reserved cell 7, audio_out[6], fx_send_amount[6],
 * fader_setting[6], midi_channel[7], midi_note[7], effect_morph_amount, the
 * S074 bus_comp[4] and the S075 F2 fx_send_morph[6] all updated in
 * scene_get(scene_index)->settings. Why: each field's payload index must
 * mirror the getter's autosave_scene_parameter_t enum chain. Affiliates:
 * autosave_getSceneParameter() line 634, autosave_scene_parameter_t,
 * SceneData.h scene_settings_t.
 */
void autosave_applyScenePayload(uint8_t scene_index,
                                const uint8_t *scene_section)
{
    uint8_t parameter_index;

    if (!scene_section || scene_index >= AUTOSAVE_SCENE_COUNT)
        return;
    for (parameter_index = 0u;
         parameter_index < AUTOSAVE_SCENE_PARAM_COUNT;
         parameter_index++) {
        uint8_t value = scene_section[AUTOSAVE_SCENE_PARAMETERS_OFFSET +
                                      parameter_index];

        if (parameter_index == AUTOSAVE_SCENE_PARAM_MORPH_AMOUNT) {
            scene_setMorphAmount(scene_index, value);
        } else if (parameter_index >=
                       AUTOSAVE_SCENE_PARAM_VOICE_MORPH_BASE &&
                   parameter_index < AUTOSAVE_SCENE_PARAM_RESERVED_7) {
            scene_setVoiceMorphAmount(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_VOICE_MORPH_BASE),
                value);
        } else if (parameter_index ==
                   AUTOSAVE_SCENE_PARAM_RESERVED_7) {
            /* S075: retired global decimation byte; ignored on restore. */
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_FX_SEND_BASE) {
            scene_setVoiceAudioOut(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_AUDIO_OUT_BASE),
                value);
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_FADER_BASE) {
            scene_setVoiceFxSendAmount(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_FX_SEND_BASE),
                value);
        } else if (parameter_index <
                   AUTOSAVE_SCENE_PARAM_MIDI_CHANNEL_BASE) {
            scene_setVoiceFaderSetting(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_FADER_BASE),
                value);
        } else if (parameter_index <
                   AUTOSAVE_SCENE_PARAM_MIDI_NOTE_BASE) {
            scene_setTrackMidiChannel(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_MIDI_CHANNEL_BASE),
                value);
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_EFFECT_MORPH) {
            scene_setTrackMidiNote(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_MIDI_NOTE_BASE),
                value);
        } else if (parameter_index == AUTOSAVE_SCENE_PARAM_EFFECT_MORPH) {
            /* Index 40 restores the retained Scene Effect Morph amount. */
            scene_setEffectMorphAmount(scene_index, value);
        } else if (parameter_index <
                   AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE) {
            /*
             * Indices 41..44 restore the S074 bus compressor through its
             * clamping, change-aware setter. A pre-S074 record's zero-filled
             * reserved cells therefore restore a safe off/cam0/ctm0/csc off.
             */
            scene_setBusCompSetting(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_BUS_COMP_BASE),
                value);
        } else if (parameter_index <
                   AUTOSAVE_SCENE_PARAM_TRACK_MORPH_LENGTH_BASE) {
            /* Indices 45..50 restore FX-send Morph endpoints (S075 F2-H). */
            scene_setVoiceFxSendMorph(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE),
                value);
        } else if (parameter_index <
                   AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SCALE_BASE) {
            /* Indices 51..57 restore the S078 track Morph length endpoints. */
            if (value == 0u) {
                /*
                 * A pre-S078 record leaves this cell zero-filled. Zero is not a
                 * valid length endpoint, so skip it and keep the fresh-Scene
                 * default rather than clamping to the unreachable minimum.
                 * S080 P2: continue, not return - later cells (track Morph
                 * scale/shuffle, Scene chain) must still restore.
                 */
                continue;
            }
            scene_setTrackMorphLength(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_TRACK_MORPH_LENGTH_BASE),
                value);
        } else if (parameter_index <
                   AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SHUFFLE_BASE) {
            /* Indices 58..64 restore the S078 track Morph scale endpoints. */
            scene_setTrackMorphScale(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SCALE_BASE),
                value);
        } else if (parameter_index <
                   AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE) {
            /* Indices 65..71 restore the S078 track Morph shuffle endpoints. */
            scene_setTrackMorphShuffle(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SHUFFLE_BASE),
                value);
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE) {
            /*
             * Indices 72..73 restore the S080 chain conditions through the
             * clamping setter; pre-S080 records hold zero (nul).
             */
            scene_setChainCondition(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE),
                value);
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_BASE) {
            /* Indices 74..75 restore the S080 chain next-scene values. */
            scene_setChainNext(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE),
                value);
        } else {
            /* Indices 76..152 restore the S106 P7 generator block. */
            scene_setGenByte(scene_index,
                             (uint8_t)(parameter_index -
                                       AUTOSAVE_SCENE_PARAM_GEN_BASE),
                             value);
        }
    }
}

/* Write one ordered Effect wire cell into a retained record. */
static void autosave_setEffectParameter(effect_record_t *record,
                                        uint16_t parameter_index,
                                        uint8_t value)
{
    if (parameter_index == AUTOSAVE_EFFECT_PARAM_SEQ_RUN_MODE) {
        record->seq_run_mode = value;
    } else if (parameter_index == AUTOSAVE_EFFECT_PARAM_SEQ_LENGTH) {
        record->seq_length = value;
    } else if (parameter_index == AUTOSAVE_EFFECT_PARAM_SEQ_STEP_SCALE) {
        record->seq_step_scale = value;
    } else if (parameter_index < AUTOSAVE_EFFECT_PARAM_MORPH_BASE) {
        record->normal[parameter_index -
                       AUTOSAVE_EFFECT_PARAM_NORMAL_BASE] = value;
    } else if (parameter_index < AUTOSAVE_EFFECT_PARAM_STEPS_BASE) {
        record->morph[parameter_index -
                      AUTOSAVE_EFFECT_PARAM_MORPH_BASE] = value;
    } else if (parameter_index < AUTOSAVE_EFFECT_PARAM_COUNT) {
        uint16_t step_relative = (uint16_t)(
            parameter_index - AUTOSAVE_EFFECT_PARAM_STEPS_BASE);
        effect_seq_step_t *step =
            &record->steps[step_relative / AUTOSAVE_EFFECT_STEP_BYTES];
        uint8_t field = (uint8_t)(step_relative % AUTOSAVE_EFFECT_STEP_BYTES);

        if (field == AUTOSAVE_EFFECT_STEP_MASK_LO_OFFSET)
            step->lock_mask = (uint16_t)((step->lock_mask & 0xff00u) | value);
        else if (field == AUTOSAVE_EFFECT_STEP_MASK_HI_OFFSET)
            step->lock_mask = (uint16_t)((step->lock_mask & 0x00ffu) |
                                         ((uint16_t)value << 8));
        else
            step->value[field - AUTOSAVE_EFFECT_STEP_VALUES_OFFSET] = value;
    }
}

/* Apply one validated winner-record Effect region while boot tracking is off. */
void autosave_applyEffectPayload(uint8_t scene_index,
                                 const uint8_t *effect_section)
{
    effect_record_t *record;
    effect_type_id_t type;
    uint16_t index;

    if (!effect_section || scene_index >= AUTOSAVE_SCENE_COUNT)
        return;
    record = scene_effectRecordForWholeCommit(scene_index);
    if (!record)
        return;
    if (!effects_typeFromToken(
            (const char *)(effect_section + AUTOSAVE_EFFECT_TYPE_OFFSET),
            &type)) {
        effects_recordDefaultsForType(record, EFFECT_TYPE_OFF);
    } else {
        record->type = type;
        for (index = 0u; index < AUTOSAVE_EFFECT_PARAM_COUNT; index++) {
            autosave_setEffectParameter(
                record, index,
                effect_section[AUTOSAVE_EFFECT_PARAMETERS_OFFSET + index]);
        }
    }
    scene_finishEffectWholeCommit(scene_index);
}

/*
 * Apply a validated winner record's Kit parameters to resident SceneData.
 *
 * What: the inverse of the Kit portion of autosave_getLivePayloadByte().
 * Reads the 8 live Kit-parameter bytes. Inputs: scene_index, pointer to
 * the Kit sub-section (scene_section + AUTOSAVE_KIT_OFFSET). Outputs:
 * slot6_track7_decay[] and slot6_track7_morph_decay[] (S104 P1: four layers).
 * Why: these Choke-related Kit parameters are the only live Kit-level
 * payload bytes. Affiliates: autosave_getLivePayloadByte() lines 831-854,
 * autosave_kit_parameter_t, SceneData.h kit_settings_t.
 */
void autosave_applyKitPayload(uint8_t scene_index,
                              const uint8_t *kit_section)
{
    uint8_t layer;

    if (!kit_section || scene_index >= AUTOSAVE_SCENE_COUNT)
        return;
    for (layer = 0u; layer < SCENE_TRACK7_DECAY_LAYERS; layer++) {
        scene_setSlot6Track7Decay(scene_index, layer,
            kit_section[AUTOSAVE_KIT_PARAMETERS_OFFSET +
                        AUTOSAVE_KIT_PARAM_T7(layer, 0u)]);
        scene_setSlot6Track7MorphDecay(scene_index, layer,
            kit_section[AUTOSAVE_KIT_PARAMETERS_OFFSET +
                        AUTOSAVE_KIT_PARAM_T7(layer, 1u)]);
    }
}

/*
 * Apply a validated winner record's Instrument parameters to SceneData.
 *
 * What: the inverse of the Instrument portion of
 * autosave_getLivePayloadByte(). Resolves the 3-byte type token via
 * instrumentManager_typeFromText(), then copies descriptor-indexed Normal
 * and Morph endpoint bytes. Inputs: scene_index, slot (0..5), pointer to
 * the 192-byte Instrument record. Outputs: instrument->type set from type
 * text; Normal endpoints copied for indices 0..descriptor_count-1; Morph
 * endpoints copied only for Morphable descriptors. Returns nonzero on
 * success, zero if type token unrecognized (P1: caller invalidates Scene).
 * Why: type resolved by extension text, not enum ordinal (§10.1 forward
 * compatibility). The Choke slot-6 rule is implicit: the type's descriptor
 * layout determines which cells are live. Affiliates:
 * autosave_getLivePayloadByte() lines 856-945,
 * instrumentManager_typeFromText(), instrumentManager_registryEntry(),
 * SceneData.h kit_instrument_slot_t/instrument_parameter_images_t.
 */
uint8_t autosave_applyInstrumentPayload(uint8_t scene_index,
                                        uint8_t instrument_slot,
                                        const uint8_t *instrument_record)
{
    char type_buf[AUTOSAVE_INSTRUMENT_TYPE_BYTES + 1u];
    instrument_type_t type;
    const instrument_registry_entry_t *entry;
    kit_instrument_slot_t *instrument;
    scene_t *scene;
    uint8_t descriptor_index;

    if (!instrument_record ||
        scene_index >= AUTOSAVE_SCENE_COUNT ||
        instrument_slot >= AUTOSAVE_INSTRUMENTS_PER_KIT) {
        return 0u;
    }
    type_buf[0u] = (char)instrument_record[AUTOSAVE_INSTRUMENT_TYPE_OFFSET +
                                           0u];
    type_buf[1u] = (char)instrument_record[AUTOSAVE_INSTRUMENT_TYPE_OFFSET +
                                           1u];
    type_buf[2u] = (char)instrument_record[AUTOSAVE_INSTRUMENT_TYPE_OFFSET +
                                           2u];
    type_buf[AUTOSAVE_INSTRUMENT_TYPE_BYTES] = '\0';
    type = instrumentManager_typeFromText(type_buf);
    if (type == INSTRUMENT_TYPE_UNKNOWN)
        return 0u;
    entry = instrumentManager_registryEntry(type);
    if (!entry)
        return 0u;
    scene = scene_get(scene_index);
    if (!scene)
        return 0u;
    instrument = &scene->kit.instruments[instrument_slot];
    instrument->type = type;
    /*
     * S107 P2: restore every cell the record carries
     * (autosave_instrumentCellStored()), held rows included. This apply does
     * not reset the slot first, so a narrower bound would leave a Basic
     * slot's held rows as the boot-time file load set them, not as the
     * record (the live state at the last mark) has them.
     */
    for (descriptor_index = 0u;
         autosave_instrumentCellStored(type, descriptor_index, 0u);
         descriptor_index++) {
        instrument->parameter_images.instrument_parameters[descriptor_index] =
            (instrument_param_value_t)instrument_record[
                AUTOSAVE_INSTRUMENT_NORMAL_OFFSET + descriptor_index];
        if (autosave_instrumentCellStored(type, descriptor_index, 1u)) {
            instrument->parameter_images
                .morph_instrument_parameters[descriptor_index] =
                (instrument_param_value_t)instrument_record[
                    AUTOSAVE_INSTRUMENT_MORPH_OFFSET + descriptor_index];
        }
    }
    return 1u;
}

/*
 * Extract the embedded Phase C source value from a payload section.
 *
 * What: reads the 2-byte LE source field at a known offset within a Scene,
 * Kit, Instrument, or Effect sub-section. Inputs: pointer to section start,
 * section-relative source offset (AUTOSAVE_SCENE_SOURCE_OFFSET = 8,
 * AUTOSAVE_KIT_SOURCE_OFFSET = 8, or AUTOSAVE_INSTRUMENT_SOURCE_OFFSET
 * = 11, or AUTOSAVE_EFFECT_SOURCE_OFFSET = 430). Output: 16-bit source value
 * (value bits only; flag bits are not
 * stored in the payload). Why: boot reader cross-checks this against
 * .hcnames' live source column for Case 1 defense-in-depth (§5.2).
 * Affiliates: autosave_getSourceByte() (the getter inverse), Phase C
 * source geometry in Autosave.h.
 */
uint16_t autosave_extractPayloadSource(const uint8_t *section,
                                       uint16_t source_offset)
{
    if (!section || source_offset + AUTOSAVE_SOURCE_BYTES >
        AUTOSAVE_EFFECT_SECTION_BYTES) {
        return FS_RESIDENT_SOURCE_UNKNOWN;
    }
    return (uint16_t)(section[source_offset] |
                      ((uint16_t)section[source_offset + 1u] << 8u));
}

void autosave_setMutationTrackingEnabled(uint8_t enabled)
{
    uint32_t primask;

    /*
     * Publish the retained-owner producer gate as one atomic lifecycle change.
     *
     * Input: nonzero after successful boot autosave setup, zero before setup,
     * reset, no-Bank fallback, or setup failure. Output: ordinary Bank/Scene/
     * Preset markers are accepted or ignored; recovery merge and rollback are
     * deliberately unaffected. Why: boot population must not be mistaken for
     * user mutation. Affiliate: filesystem_ensureAutosaveFilesBlocking().
     */
    primask = autosave_irqSave();
    autosave_mutation_tracking_enabled = enabled ? 1u : 0u;
    /* S090 P2: a tracking lifecycle change (AutoSave OFF/ON, Bank lifecycle)
     * starts a new session; any boot-settle hold from an earlier one ends. */
    autosave_boot_hold = 0u;
    autosave_irqRestore(primask);
}

void autosave_setBootHold(uint8_t hold)
{
    /*
     * Set or clear the boot-settle hold (S090 P2; contract in Autosave.h).
     * Single-byte store: readers in foreground schedulers and the clearing
     * markers (some called from interrupt context) see it atomically.
     */
    autosave_boot_hold = hold ? 1u : 0u;
}

uint8_t autosave_bootHoldActive(void)
{
    /* Read the boot-settle hold (S090 P2). */
    return autosave_boot_hold;
}

void autosave_discardDirtyMask(void)
{
    /*
     * Clear the sole canonical record after producers and transforms stop.
     *
     * Inputs: filesystem lifecycle has disabled tracking and verified that no
     * autosave operation is consuming mask chunks. Output: every pending
     * scalar, semantic Pattern, and non-semantic Pattern bit is discarded in
     * SRAM; SD records remain untouched. The derived dirty-bit count and
     * semantic Pattern timestamp are reset with their source registers. Why:
     * stale work from an intentionally disabled/retired Bank session must not
     * reappear after re-enable.
     * Affiliates: filesystem's immediate/deferred OFF transition.
     */
    memset((void *)autosave_dirty_mask, 0, sizeof(autosave_dirty_mask));
    autosave_dirty_count = 0u;
    autosave_last_pattern_semantic_us = 0u;
    /* S108: the scalar quiet-window stamp goes with its dirty record. */
    autosave_last_scalar_mutation_us = 0u;
    autosave_pattern_dirty_mask = 0u;
    autosave_nonsemantic_pattern_dirty_mask = 0u;
}

void autosave_markBankFieldDirty(autosave_bank_field_t field)
{
    uint16_t payload_offset;
    uint8_t width;
    uint8_t i;

    /*
     * Convert one logical Bank field to its existing serialized byte range.
     *
     * Input: format-owned field identifier. Output: every byte of that field
     * is atomically marked, or an invalid identifier is ignored. Why: BankData
     * must not duplicate offsets/widths for the two-byte masks, slot, or
     * eight-byte name. Affiliates: BankData setters and Bank getter branches.
     */
    switch (field) {
    case AUTOSAVE_BANK_FIELD_RESTORE_SLOT:
        payload_offset = (uint16_t)(AUTOSAVE_BANK_SLOT_OFFSET -
                                    AUTOSAVE_PAYLOAD_OFFSET);
        width = 2u;
        break;
    case AUTOSAVE_BANK_FIELD_DISPLAY_NAME:
        payload_offset = (uint16_t)(AUTOSAVE_BANK_NAME_OFFSET -
                                    AUTOSAVE_PAYLOAD_OFFSET);
        width = AUTOSAVE_NAME_BYTES;
        break;
    case AUTOSAVE_BANK_FIELD_SCENE_PRESENT_MASK:
        payload_offset = (uint16_t)(AUTOSAVE_BANK_SCENE_PRESENT_MASK_OFFSET -
                                    AUTOSAVE_PAYLOAD_OFFSET);
        width = 2u;
        break;
    case AUTOSAVE_BANK_FIELD_ACTIVE_SCENE:
        payload_offset = (uint16_t)(AUTOSAVE_BANK_ACTIVE_SCENE_OFFSET -
                                    AUTOSAVE_PAYLOAD_OFFSET);
        width = 1u;
        break;
    case AUTOSAVE_BANK_FIELD_VOICE_EDIT_MASK:
        payload_offset = (uint16_t)(AUTOSAVE_BANK_VOICE_EDIT_MASK_OFFSET -
                                    AUTOSAVE_PAYLOAD_OFFSET);
        /*
         * Dirty the complete indexed mask region.
         *
         * Inputs: one logical per-Scene mask mutation. Output: all 16 mask
         * entries are copy-forwarded because the mutation bitmap tracks bytes
         * rather than individual array entries. The region is still bounded
         * to 32 bytes inside the existing 128-byte Bank section.
         */
        width = AUTOSAVE_BANK_VOICE_EDIT_MASK_BYTES;
        break;
    default:
        return;
    }
    for (i = 0u; i < width; i++)
        autosave_markPayloadOffsetDirty((uint16_t)(payload_offset + i));
}

void autosave_markSceneParameterDirty(uint8_t scene_index,
                                      uint8_t parameter_index)
{
    uint16_t scene_base;

    /*
     * Mark one named Scene-settings byte after validating its resident owner.
     *
     * Inputs: present Scene index and parameter index below the shared count.
     * Output: exactly SceneBase+8+index becomes dirty, otherwise no-op. Why:
     * the marker and getter must share ordering as future fields are appended.
     * Affiliates: SceneData's change-aware scalar store helper.
     */
    if (parameter_index >= AUTOSAVE_SCENE_PARAM_COUNT ||
        !autosave_scenePayloadBase(scene_index, &scene_base)) {
        return;
    }
    autosave_markPayloadOffsetDirty((uint16_t)(
        scene_base + AUTOSAVE_SCENE_PARAMETERS_OFFSET + parameter_index));
}

void autosave_markKitParameterDirty(uint8_t scene_index,
                                    uint8_t parameter_index)
{
    uint16_t scene_base;

    /*
     * Mark one named Kit-settings byte inside its owning Scene.
     *
     * Inputs: present Scene and Kit index below AUTOSAVE_KIT_PARAM_COUNT.
     * Output: exactly KitBase+8+index becomes dirty. Why: the two generated
     * track-7 endpoints and future Kit fields share one append/count contract.
     * Affiliate: SceneData's Kit scalar store helper.
     */
    if (parameter_index >= AUTOSAVE_KIT_PARAM_COUNT ||
        !autosave_scenePayloadBase(scene_index, &scene_base)) {
        return;
    }
    autosave_markPayloadOffsetDirty((uint16_t)(
        scene_base + AUTOSAVE_KIT_OFFSET +
        AUTOSAVE_KIT_PARAMETERS_OFFSET + parameter_index));
}

/*
 * Resolve a live Instrument coordinate for both endpoint marker variants.
 *
 * Inputs: present Scene, slot, and descriptor index. Outputs: payload base and
 * registry entry only when the destination type owns that descriptor. Why:
 * descriptor enums/tables are the canonical per-type order; Autosave must not
 * add type-specific maps. Affiliates: Preset's validated endpoint setters and
 * the 64-cell generic image/72-cell wire-capacity assertions.
 */
static const instrument_registry_entry_t *autosave_instrumentMarkerBase(
    uint8_t scene_index,
    uint8_t slot,
    uint8_t descriptor_index,
    uint16_t *instrument_base)
{
    uint16_t scene_base;
    const kit_instrument_slot_t *instrument;
    const instrument_registry_entry_t *entry;

    if (!instrument_base || slot >= AUTOSAVE_INSTRUMENTS_PER_KIT ||
        !autosave_scenePayloadBase(scene_index, &scene_base)) {
        return NULL;
    }
    instrument = scene_instrumentSlotConst(scene_index, slot);
    if (!instrument)
        return NULL;
    entry = instrumentManager_registryEntry(instrument->type);
    /* S107 P2: the storage rows (held rows included). */
    if (!entry ||
        !autosave_instrumentCellStored(instrument->type, descriptor_index, 0u))
        return NULL;
    *instrument_base = (uint16_t)(
        scene_base + AUTOSAVE_KIT_OFFSET +
        AUTOSAVE_KIT_INSTRUMENTS_OFFSET +
        ((uint16_t)slot * AUTOSAVE_INSTRUMENT_RECORD_BYTES));
    return entry;
}

void autosave_markInstrumentNormalParameterDirty(uint8_t scene_index,
                                                  uint8_t slot,
                                                  uint8_t descriptor_index)
{
    uint16_t instrument_base;

    /*
     * Mark one active-type normal endpoint descriptor.
     *
     * Inputs: Scene/slot/descriptor coordinates validated against the current
     * registry. Output: its fixed normal-image cell becomes dirty. Why: every
     * current and future descriptor uses Preset's generic setter and therefore
     * needs no per-instrument Autosave switch. Affiliate: normal live getter.
     */
    if (!autosave_instrumentMarkerBase(
            scene_index, slot, descriptor_index, &instrument_base)) {
        return;
    }
    autosave_markPayloadOffsetDirty((uint16_t)(
        instrument_base + AUTOSAVE_INSTRUMENT_NORMAL_OFFSET +
        descriptor_index));
}

void autosave_markInstrumentMorphParameterDirty(uint8_t scene_index,
                                                 uint8_t slot,
                                                 uint8_t descriptor_index)
{
    uint16_t instrument_base;
    const instrument_registry_entry_t *entry;

    /*
     * Mark one active-type Morph endpoint descriptor.
     *
     * Inputs: Scene/slot/descriptor coordinates. Output: its Morph-image cell
     * is set only when the registry owns and flags that descriptor Morphable;
     * selectors and reserve cells are ignored. Why: this exactly mirrors the
     * live getter/file policy. Affiliate: Preset's Morph endpoint setter.
     */
    entry = autosave_instrumentMarkerBase(
        scene_index, slot, descriptor_index, &instrument_base);
    if (!entry ||
        (entry->descriptors[descriptor_index].flags &
         INSTRUMENT_PARAM_FLAG_MORPHABLE) == 0u) {
        return;
    }
    autosave_markPayloadOffsetDirty((uint16_t)(
        instrument_base + AUTOSAVE_INSTRUMENT_MORPH_OFFSET +
        descriptor_index));
}

void autosave_markEffectParameterDirty(uint8_t scene_index,
                                       uint16_t parameter_index)
{
    uint16_t scene_base;
    uint16_t live_count = AUTOSAVE_EFFECT_PARAM_COUNT;

    /*
     * Mark one live Effect cell dirty (Session 072 step 3).
     *
     * Inputs: Scene and ordered Effect parameter index. Output: one bit at
     * SceneBase + Effect offset + 11 + index, when tracking and Scene presence
     * permit it. Callers are SceneData's scalar setters and whole-record
     * marker; out-of-range indices are ignored.
     */
    if (parameter_index >= live_count ||
        !autosave_scenePayloadBase(scene_index, &scene_base)) {
        return;
    }
    autosave_markPayloadOffsetDirty((uint16_t)(
        scene_base + AUTOSAVE_EFFECT_OFFSET +
        AUTOSAVE_EFFECT_PARAMETERS_OFFSET + parameter_index));
}

/*
 * Mark the source bytes belonging to one HCNAMES row.
 *
 * Input: fixed row 0..160. Output: both source bytes for a present Scene,
 * Kit, Instrument, or Effect are sent through the canonical tracking/range funnel;
 * Bank row zero and invalid/absent rows are no-ops. Why: source ownership
 * stays in filesystem.c, while the autosave record needs the same atomic dirty
 * semantics as retained parameter bytes. The row arithmetic mirrors
 * autosave_objectFullyCaptured() and the getter's HCNAMES mapping, so a Save
 * or compound marker cannot dirty a different wire object than the drain reads.
 * Affiliates: filesystem_setResidentSource(), compound markers, and
 * autosave_markPayloadOffsetDirty().
 */
void autosave_markSourceDirty(uint16_t hcnames_row)
{
    uint16_t payload_base;
    uint8_t byte;

    if (hcnames_row == AUTOSAVE_HCNAMES_BANK_ROW)
        return;
    if (hcnames_row >= AUTOSAVE_HCNAMES_SCENE_BASE &&
        hcnames_row < AUTOSAVE_HCNAMES_KIT_BASE) {
        uint8_t scene_index = (uint8_t)(
            hcnames_row - AUTOSAVE_HCNAMES_SCENE_BASE);

        if (!autosave_scenePayloadBase(scene_index, &payload_base))
            return;
        payload_base = (uint16_t)(
            payload_base + AUTOSAVE_SCENE_SOURCE_OFFSET);
    } else if (hcnames_row >= AUTOSAVE_HCNAMES_KIT_BASE &&
               hcnames_row < AUTOSAVE_HCNAMES_INSTRUMENT_BASE) {
        uint8_t scene_index = (uint8_t)(
            hcnames_row - AUTOSAVE_HCNAMES_KIT_BASE);

        if (!autosave_scenePayloadBase(scene_index, &payload_base))
            return;
        payload_base = (uint16_t)(
            payload_base + AUTOSAVE_KIT_OFFSET +
            AUTOSAVE_KIT_SOURCE_OFFSET);
    } else if (hcnames_row >= AUTOSAVE_HCNAMES_EFFECT_BASE &&
               hcnames_row < AUTOSAVE_HCNAMES_ROW_COUNT) {
        /* Effect provenance lives in the Scene's Effect region (step 6). */
        uint8_t scene_index = (uint8_t)(
            hcnames_row - AUTOSAVE_HCNAMES_EFFECT_BASE);

        if (!autosave_scenePayloadBase(scene_index, &payload_base))
            return;
        payload_base = (uint16_t)(
            payload_base + AUTOSAVE_EFFECT_OFFSET +
            AUTOSAVE_EFFECT_SOURCE_OFFSET);
    } else if (hcnames_row >= AUTOSAVE_HCNAMES_PATTERN_BASE) {
        /* Pattern provenance is carried by its separate PAT4 file. */
        return;
    } else if (hcnames_row >= AUTOSAVE_HCNAMES_INSTRUMENT_BASE &&
               hcnames_row < AUTOSAVE_HCNAMES_ROW_COUNT) {
        uint16_t instrument_index = (uint16_t)(
            hcnames_row - AUTOSAVE_HCNAMES_INSTRUMENT_BASE);
        uint8_t scene_index = (uint8_t)(
            instrument_index / AUTOSAVE_INSTRUMENTS_PER_KIT);
        uint8_t slot = (uint8_t)(
            instrument_index % AUTOSAVE_INSTRUMENTS_PER_KIT);

        if (!autosave_scenePayloadBase(scene_index, &payload_base))
            return;
        payload_base = (uint16_t)(
            payload_base + AUTOSAVE_KIT_OFFSET +
            AUTOSAVE_KIT_INSTRUMENTS_OFFSET +
            ((uint16_t)slot * AUTOSAVE_INSTRUMENT_RECORD_BYTES) +
            AUTOSAVE_INSTRUMENT_SOURCE_OFFSET);
    } else {
        return;
    }
    for (byte = 0u; byte < AUTOSAVE_SOURCE_BYTES; byte++)
        autosave_markPayloadOffsetDirty((uint16_t)(payload_base + byte));
}

void autosave_markInstrumentNormalDirty(uint8_t scene_index, uint8_t slot)
{
    const kit_instrument_slot_t *instrument =
        scene_instrumentSlotConst(scene_index, slot);
    const instrument_registry_entry_t *entry;
    uint8_t descriptor_index;

    /*
     * Mark a future same-type normal-endpoint copy destination.
     *
     * Inputs: destination Scene/slot after copy code has verified source and
     * destination types match. Output: every live normal descriptor is dirty;
     * type/name/Morph remain untouched. Why: endpoint-only copy is not license
     * to reinterpret descriptor indices across types. Affiliate: future copy.
     */
    if (!instrument)
        return;
    entry = instrumentManager_registryEntry(instrument->type);
    if (!entry)
        return;
    for (descriptor_index = 0u;   /* S107 P2: the storage rows */
         descriptor_index < instrumentManager_storageRowCount(instrument->type);
         descriptor_index++) {
        autosave_markInstrumentNormalParameterDirty(
            scene_index, slot, descriptor_index);
    }
}

void autosave_markInstrumentMorphDirty(uint8_t scene_index, uint8_t slot)
{
    const kit_instrument_slot_t *instrument =
        scene_instrumentSlotConst(scene_index, slot);
    const instrument_registry_entry_t *entry;
    uint8_t descriptor_index;

    /*
     * Mark one committed same-type Morph-endpoint import.
     *
     * Inputs: destination Scene/slot after a successful InstrumentMrp or KitMrp
     * matching-type Morph copy commit. Output: every Morphable endpoint
     * becomes dirty; Normal/type/name/HCNAMES provenance do not. Why: selectors
     * have no serialized Morph owner, and the marker must match exactly the
     * endpoint domain that the commit changed. Affiliates:
     * preset_startInstrumentMorphApply() and
     * preset_commitStagedKitNormalToMorph().
     */
    if (!instrument)
        return;
    entry = instrumentManager_registryEntry(instrument->type);
    if (!entry)
        return;
    for (descriptor_index = 0u;   /* S107 P2: the storage rows */
         descriptor_index < instrumentManager_storageRowCount(instrument->type);
         descriptor_index++) {
        autosave_markInstrumentMorphParameterDirty(
            scene_index, slot, descriptor_index);
    }
}

void autosave_markWholeInstrumentDirty(uint8_t scene_index, uint8_t slot)
{
    uint16_t instrument_base;
    const instrument_registry_entry_t *entry;
    uint8_t type_byte;
    uint8_t descriptor_index;
    uint8_t expected_count = 0u;
    uint8_t published_count = 0u;
    uint8_t trace_flags = 0u;
    uint32_t trace_value;

    /*
     * Mark one committed root-pool whole-Instrument replacement.
     *
     * Inputs: destination Scene/slot. Output: three type-token bytes, two
     * source bytes, and every live normal/Morphable endpoint are dirty; the
     * HCNAMES-owned name is deliberately excluded. Why: type is required to
     * interpret endpoints, while HCNAMES remains the identity/provenance
     * authority whose source value is snapshotted into the record. The marker
     * only records the already-committed SceneData/source image; it copies no
     * data and performs no I/O.
     * It also emits one RAM-only I summary after every request, including a
     * rejected request, so field traces retain its outcome after D-record
     * wrap. Affiliate: preset_startInstrumentApplyImage() after a root pool
     * commit.
     */
    entry = autosave_instrumentMarkerBase(scene_index, slot, 0u,
                                          &instrument_base);
    if (entry) {
        trace_flags |= AUTOSAVE_TRACE_INSTRUMENT_MARK_FLAG_BASE_VALID;
        expected_count = (uint8_t)(AUTOSAVE_INSTRUMENT_TYPE_BYTES +
                                   AUTOSAVE_SOURCE_BYTES);
        /*
         * S107 P2: both loops run to the storage rows, so a whole-instrument
         * replacement (an Instrument Load) marks a Basic slot's held effect
         * cells with the rest; the trace's expected and published counts
         * stay equal.
         */
        for (descriptor_index = 0u;
             descriptor_index < instrumentManager_storageRowCount(entry->type);
             descriptor_index++) {
            expected_count++;
            if ((entry->descriptors[descriptor_index].flags &
                 INSTRUMENT_PARAM_FLAG_MORPHABLE) != 0u) {
                expected_count++;
            }
        }
        for (type_byte = 0u; type_byte < AUTOSAVE_INSTRUMENT_TYPE_BYTES;
             type_byte++) {
            published_count = (uint8_t)(published_count +
                autosave_markPayloadOffsetDirty((uint16_t)(instrument_base +
                                                           type_byte)));
        }
        /* The whole-image marker owns provenance as well as type/endpoints. */
        for (type_byte = 0u; type_byte < AUTOSAVE_SOURCE_BYTES; type_byte++) {
            published_count = (uint8_t)(published_count +
                autosave_markPayloadOffsetDirty((uint16_t)(instrument_base +
                    AUTOSAVE_INSTRUMENT_SOURCE_OFFSET + type_byte)));
        }
        for (descriptor_index = 0u;   /* S107 P2: the storage rows */
             descriptor_index < instrumentManager_storageRowCount(entry->type);
             descriptor_index++) {
            published_count = (uint8_t)(published_count +
                autosave_markPayloadOffsetDirty((uint16_t)(instrument_base +
                    AUTOSAVE_INSTRUMENT_NORMAL_OFFSET + descriptor_index)));
            if ((entry->descriptors[descriptor_index].flags &
                 INSTRUMENT_PARAM_FLAG_MORPHABLE) != 0u) {
                published_count = (uint8_t)(published_count +
                    autosave_markPayloadOffsetDirty((uint16_t)(instrument_base +
                        AUTOSAVE_INSTRUMENT_MORPH_OFFSET + descriptor_index)));
            }
        }
    }
    if (autosave_mutation_tracking_enabled)
        trace_flags |= AUTOSAVE_TRACE_INSTRUMENT_MARK_FLAG_TRACKING_ENABLED;
    if (expected_count != 0u && published_count == expected_count)
        trace_flags |= AUTOSAVE_TRACE_INSTRUMENT_MARK_FLAG_ALL_PUBLISHED;
    /*
     * Keep one terminal outcome even when the marker's D records exceed the
     * 64-record RAM ring. Why: a field capture must reveal whether the root
     * load called this marker, passed its map gate, and published every byte
     * instead of forcing diagnosis from the absence of wrapped D records.
     */
    trace_value = ((uint32_t)scene_index <<
                   AUTOSAVE_TRACE_INSTRUMENT_MARK_SCENE_SHIFT) |
                  ((uint32_t)slot <<
                   AUTOSAVE_TRACE_INSTRUMENT_MARK_SLOT_SHIFT) |
                  ((uint32_t)expected_count <<
                   AUTOSAVE_TRACE_INSTRUMENT_MARK_EXPECTED_SHIFT) |
                  ((uint32_t)published_count <<
                   AUTOSAVE_TRACE_INSTRUMENT_MARK_PUBLISHED_SHIFT);
    autosaveTrace_record(AUTOSAVE_TRACE_STAGE_INSTRUMENT_MARK, trace_flags,
                         trace_value);
}

void autosave_markKitDirty(uint8_t scene_index)
{
    uint8_t parameter_index;
    uint8_t slot;

    /*
     * Mark the implemented payload of one committed normal whole-Kit load.
     *
     * Input: destination Scene. Output: the Kit source, all live Kit settings,
     * and six complete Instrument data regions including their source fields
     * are dirty; HCNAMES-owned Kit/Instrument names remain excluded. Why:
     * compound copy/load code needs one post-commit hook.
     * Affiliates: normal Kit Load completion, future Kit copy, and the six
     * complete Instrument scopes below.
     */
    /* Pack the terminal LOAD_MARK in locals only; no persistent state is added. */
    uint8_t trace_flags = 0u;
    uint32_t trace_value;

    for (parameter_index = 0u; parameter_index < AUTOSAVE_KIT_PARAM_COUNT;
         parameter_index++) {
        autosave_markKitParameterDirty(scene_index, parameter_index);
    }
    /* A whole Kit commit changes the Kit's source before its six members. */
    autosave_markSourceDirty(
        (uint16_t)(AUTOSAVE_HCNAMES_KIT_BASE + scene_index));
    for (slot = 0u; slot < AUTOSAVE_INSTRUMENTS_PER_KIT; slot++)
        autosave_markWholeInstrumentDirty(scene_index, slot);

    /* Emit the durable whole-Kit witness after nested D/I records may wrap the ring. */
    if (autosave_mutation_tracking_enabled)
        trace_flags |= AUTOSAVE_TRACE_LOAD_MARK_FLAG_TRACKING_ENABLED;
    trace_value = ((uint32_t)AUTOSAVE_TRACE_LOAD_MARK_KIND_KIT <<
                   AUTOSAVE_TRACE_LOAD_MARK_KIND_SHIFT) |
                  ((uint32_t)scene_index << AUTOSAVE_TRACE_LOAD_MARK_SCENE_SHIFT);
    autosaveTrace_record(AUTOSAVE_TRACE_STAGE_LOAD_MARK, trace_flags,
                         trace_value);
}

void autosave_markEffectDirty(uint8_t scene_index)
{
    uint16_t parameter_index = 0u;
    uint16_t live_count = AUTOSAVE_EFFECT_PARAM_COUNT;
    uint16_t scene_base;
    uint8_t token_byte;

    /*
     * Mark the live Effect token and parameter cells of one Scene (Step 4).
     *
     * Input: destination Scene. Output: the three registry-token bytes plus
     * all 419 live parameter bits plus the Effect source bytes. Names remain
     * baseline-only identity cells.
     * Using the same Scene-base gate as scalar markers ensures an Effect token
     * cannot be captured for an absent Scene or while tracking is disabled.
     */
    if (autosave_scenePayloadBase(scene_index, &scene_base)) {
        for (token_byte = 0u; token_byte < AUTOSAVE_EFFECT_TYPE_BYTES;
             token_byte++) {
            (void)autosave_markPayloadOffsetDirty((uint16_t)(
                scene_base + AUTOSAVE_EFFECT_OFFSET +
                AUTOSAVE_EFFECT_TYPE_OFFSET + token_byte));
        }
        autosave_markSourceDirty(
            (uint16_t)(AUTOSAVE_HCNAMES_EFFECT_BASE + scene_index));
    }
    while (parameter_index < live_count) {
        autosave_markEffectParameterDirty(scene_index, parameter_index);
        parameter_index++;
    }
}

void autosave_markSceneWithoutPatternDirty(uint8_t scene_index)
{
    uint16_t scene_base;
    /* Pack the outer terminal LOAD_MARK in locals only; no persistent state is added. */
    uint8_t trace_flags = 0u;
    uint32_t trace_value;

    /*
     * Mark the whole live payload of one replaced Scene in one range
     * (S082 P2 fix 2).
     *
     * What: one contiguous range from the Scene source field to the end of
     * the Scene section (Scene source and settings, Effect type/source/
     * parameters, Kit source/parameters and all six Instruments) becomes
     * dirty; the eight Scene-name bytes and Pattern are excluded, exactly as
     * before. One LOAD_MARK witness is recorded; the former per-byte DIRTY
     * records and the nested Kit/Instrument witnesses are no longer emitted
     * for whole-Scene marks.
     * Why: the per-scope, per-byte markers cost one IRQ round trip and one DEV
     * trace record per byte; a 16-Scene Bank load completion stalled the
     * foreground long enough to underrun audio while Scene 17 plays. The drain
     * keeps a patch only for bytes with a live getter, so the range captures
     * the same live set; reserved bytes are taken and dropped.
     * Inputs: resident Scene index (present, tracking enabled).
     * Outputs: canonical mask range; one LOAD_MARK trace record.
     * Accessors: autosave_markSceneWithPatternDirty() (Bank and Scene Load
     * completion, copy/paste of a whole Scene), autosave_markResidentBankDirty(),
     * and the filesystem baseline/ensure paths (Bank ensure completion, boot
     * fallback and runtime-enable seeding).
     * Affiliates: autosave_maskPayloadRangeDirty(), autosave_scenePayloadBase(),
     * autosave_getLivePayloadByte(), drain phase 56.
     */
    if (autosave_scenePayloadBase(scene_index, &scene_base)) {
        (void)autosave_maskPayloadRangeDirty(
            (uint16_t)(scene_base + AUTOSAVE_SCENE_SOURCE_OFFSET),
            (uint16_t)(AUTOSAVE_SCENE_SECTION_BYTES -
                       AUTOSAVE_SCENE_SOURCE_OFFSET));
    }

    /* Emit the durable whole-Scene witness after the range is published. */
    if (autosave_mutation_tracking_enabled)
        trace_flags |= AUTOSAVE_TRACE_LOAD_MARK_FLAG_TRACKING_ENABLED;
    trace_value = ((uint32_t)AUTOSAVE_TRACE_LOAD_MARK_KIND_SCENE <<
                   AUTOSAVE_TRACE_LOAD_MARK_KIND_SHIFT) |
                  ((uint32_t)scene_index << AUTOSAVE_TRACE_LOAD_MARK_SCENE_SHIFT);
    autosaveTrace_record(AUTOSAVE_TRACE_STAGE_LOAD_MARK, trace_flags,
                         trace_value);
}

void autosave_markSceneWithPatternDirty(uint8_t scene_index)
{
    /*
     * Mark a complete Scene replacement, including its separate Pattern file.
     *
     * Inputs: destination Scene after a successful Scene/Bank commit. Output:
     * the scalar Scene scope and the independent Pattern dirty bit are offered
     * together, preserving the commit boundary without putting Pattern bytes
     * into the scalar record. Affiliate: Preset Scene/Bank load completion.
     */
    autosave_markSceneWithoutPatternDirty(scene_index);
    autosave_markPatternDirty(scene_index);
}

void autosave_markResidentBankDirty(void)
{
    uint8_t field;
    uint8_t scene_index;
    uint16_t present_mask = bank_scenePresentMask();

    /*
     * Seed one complete live resident Bank snapshot into the canonical mask.
     *
     * Inputs: enabled mutation tracking, every typed Bank field, and the
     * current resident Scene-present mask. Outputs: all gettable Bank bytes and
     * every present Scene's implemented scopes, including Pattern, become dirty. Why: AutoSave OFF
     * intentionally ignores intervening mutations, so runtime re-enable needs
     * an explicit convergence boundary. Affiliates: BankData, the existing
     * whole-Scene marker, and filesystem runtime ensure completion.
     */
    for (field = 0u; field < AUTOSAVE_BANK_FIELD_COUNT; field++)
        autosave_markBankFieldDirty((autosave_bank_field_t)field);
    for (scene_index = 0u; scene_index < AUTOSAVE_SCENE_COUNT;
         scene_index++) {
        if ((present_mask & (uint16_t)(1u << scene_index)) != 0u)
            autosave_markSceneWithPatternDirty(scene_index);
    }
}

void autosave_maskMergeChunk(uint16_t mask_byte_offset,
                             const uint8_t *src,
                             uint16_t byte_count)
{
    uint16_t i;

    /*
     * Recover file-carried incomplete work without replacing live SRAM state.
     *
     * Inputs: one mask-relative interval streamed through filesystem.c's
     * existing 512-byte buffer. Output: set file bits are ORed into the one
     * canonical record; prior SRAM bits and every byte outside the interval
     * remain unchanged. Why: either side saying "dirty" must keep the payload
     * cell pending. Affiliates: drain phase 54 and power-loss recovery.
     */
    if (!src || mask_byte_offset >= AUTOSAVE_MASK_BYTES ||
        byte_count > AUTOSAVE_MASK_BYTES - mask_byte_offset) {
        return;
    }
    for (i = 0u; i < byte_count; i++) {
        autosave_maskByteOr((uint16_t)(mask_byte_offset + i), src[i]);
    }
}

uint8_t autosave_maskHasDirty(void)
{
    /*
     * Test the canonical SRAM completeness register without changing it.
     *
     * Input is the maintained population count for the retained AutoSave
     * record. Output is nonzero when any scalar mutation requires a parameter
     * get or ping-pong write. Why: generation/copy work must not run merely to
     * reproduce an already-empty record, and the common clean-state query no
     * longer scans all 3,856 mask bytes. Affiliates: filesystem drain phase 55
     * and the autonomous-writer completion callback.
     *
     * DEV_MODE_LOGGING audit: every 1,000th call performs a coherent full
     * popcount while interrupts are masked and emits Z on mismatch. This is a
     * diagnostic-only drift check; production builds retain the O(1) query.
     */
#if DEV_MODE_LOGGING
    {
        static uint16_t audit_calls;

        if (++audit_calls >= 1000u) {
            uint16_t byte_index;
            uint16_t full_count = 0u;
            uint16_t maintained_count;
            uint32_t primask;

            audit_calls = 0u;
            primask = autosave_irqSave();
            for (byte_index = 0u; byte_index < AUTOSAVE_MASK_BYTES;
                 byte_index++) {
                full_count = (uint16_t)(
                    full_count + popcount8_lut[autosave_dirty_mask[byte_index]]);
            }
            maintained_count = autosave_dirty_count;
            autosave_irqRestore(primask);
            if (full_count != maintained_count) {
                autosaveTrace_record(
                    AUTOSAVE_TRACE_STAGE_DIRTY_COUNT_MISMATCH,
                    (uint8_t)(maintained_count >> 8u),
                    (uint32_t)(((uint32_t)full_count << 16u) |
                               maintained_count));
            }
        }
    }
#endif
    return (uint8_t)(autosave_dirty_count != 0u);
}

uint8_t autosave_objectFullyCaptured(uint16_t hcnames_row)
{
    uint32_t payload_start;
    uint32_t payload_end;
    uint32_t payload_offset;

    /*
     * Map one HCNAMES identity row to its complete current autosave scope.
     *
     * Inputs: the fixed Bank/Scene/Kit/Instrument row coordinate and the
     * canonical mask owned by this module. Output: nonzero only when every
     * byte in that object's reserved wire interval is clean. The intervals
     * intentionally include reserved bytes: current marker APIs never set
     * those cells, and a future owner can only make this test more
     * conservative without adding a second object bitmap or SRAM allocation.
     * Affiliates: filesystem.c's post-drain refreshed-bit publication.
     */
    if (hcnames_row == AUTOSAVE_HCNAMES_BANK_ROW) {
        payload_start = 0u;
        payload_end = AUTOSAVE_BANK_SECTION_BYTES;
    } else if (hcnames_row < AUTOSAVE_HCNAMES_KIT_BASE) {
        payload_start = AUTOSAVE_BANK_SECTION_BYTES +
            ((uint32_t)(hcnames_row - AUTOSAVE_HCNAMES_SCENE_BASE) *
             AUTOSAVE_SCENE_SECTION_BYTES);
        payload_end = payload_start + AUTOSAVE_SCENE_SECTION_BYTES;
    } else if (hcnames_row < AUTOSAVE_HCNAMES_INSTRUMENT_BASE) {
        payload_start = AUTOSAVE_BANK_SECTION_BYTES +
            ((uint32_t)(hcnames_row - AUTOSAVE_HCNAMES_KIT_BASE) *
             AUTOSAVE_SCENE_SECTION_BYTES) + AUTOSAVE_KIT_OFFSET;
        payload_end = payload_start + AUTOSAVE_KIT_SECTION_BYTES;
    } else if (hcnames_row >= AUTOSAVE_HCNAMES_EFFECT_BASE) {
        /* Effect rows own the complete scalar Effect wire region. */
        if (hcnames_row >= AUTOSAVE_HCNAMES_ROW_COUNT)
            return 0u;
        payload_start = AUTOSAVE_BANK_SECTION_BYTES +
            ((uint32_t)(hcnames_row - AUTOSAVE_HCNAMES_EFFECT_BASE) *
             AUTOSAVE_SCENE_SECTION_BYTES) + AUTOSAVE_EFFECT_OFFSET;
        payload_end = payload_start + AUTOSAVE_EFFECT_SECTION_BYTES;
    } else if (hcnames_row >= AUTOSAVE_HCNAMES_PATTERN_BASE) {
        /* Pattern provenance has no scalar-record payload interval. */
        return 1u;
    } else if (hcnames_row < AUTOSAVE_HCNAMES_ROW_COUNT) {
        uint16_t instrument_index = (uint16_t)(
            hcnames_row - AUTOSAVE_HCNAMES_INSTRUMENT_BASE);
        uint16_t scene_index = (uint16_t)(
            instrument_index / AUTOSAVE_INSTRUMENTS_PER_KIT);
        uint16_t slot = (uint16_t)(
            instrument_index % AUTOSAVE_INSTRUMENTS_PER_KIT);

        payload_start = AUTOSAVE_BANK_SECTION_BYTES +
            ((uint32_t)scene_index * AUTOSAVE_SCENE_SECTION_BYTES) +
            AUTOSAVE_KIT_OFFSET + AUTOSAVE_KIT_INSTRUMENTS_OFFSET +
            ((uint32_t)slot * AUTOSAVE_INSTRUMENT_RECORD_BYTES);
        payload_end = payload_start + AUTOSAVE_INSTRUMENT_RECORD_BYTES;
    } else {
        return 0u;
    }

    for (payload_offset = payload_start;
         payload_offset < payload_end;
         payload_offset++) {
        if ((autosave_dirty_mask[payload_offset >> 3u] &
             (uint8_t)(1u << (payload_offset & 7u))) != 0u) {
            return 0u;
        }
    }
    return 1u;
}

uint8_t autosave_maskBitTake(uint16_t payload_offset)
{
    uint16_t mask_byte;
    uint8_t bit;
    uint8_t was_set;
    uint32_t primask;

    /*
     * Atomically claim one LSB-first dirty cell for foreground classification.
     *
     * Input: payload offset. Output: its prior bit state; a set bit is cleared
     * in the same critical section and decrements the exact population count.
     * Why: a later interrupt mutation re-sets the bit and survives for
     * continuation, eliminating the former test/get/clear loss window.
     * Parameter get remains outside this section. Affiliate: filesystem
     * AutoSave phase 56; counterpart: autosave_maskByteOr().
     */
    if (payload_offset >= AUTOSAVE_PAYLOAD_BYTES)
        return 0u;
    mask_byte = (uint16_t)(payload_offset >> 3u);
    bit = (uint8_t)(1u << (payload_offset & 7u));
    primask = autosave_irqSave();
    was_set = (uint8_t)((autosave_dirty_mask[mask_byte] & bit) != 0u);
    autosave_dirty_mask[mask_byte] = (uint8_t)(
        autosave_dirty_mask[mask_byte] & (uint8_t)~bit);
    if (was_set)
        autosave_dirty_count = (uint16_t)(autosave_dirty_count - 1u);
    autosave_irqRestore(primask);
    return was_set;
}

uint8_t autosave_maskByteClean(uint16_t payload_offset)
{
    if (payload_offset >= AUTOSAVE_PAYLOAD_BYTES)
        return 1u;
    return (uint8_t)(autosave_dirty_mask[payload_offset >> 3u] == 0u);
}

void autosave_maskRestoreCaptured(const uint16_t *payload_offsets,
                                  uint16_t patch_count)
{
    uint16_t i;

    /*
     * Roll captured work back into the canonical record after writer failure.
     *
     * Inputs: the transaction's sorted captured offsets and valid count.
     * Output: every bounded offset is dirty again; duplicate/already-dirty
     * positions remain harmless. Why: classification atomically takes a bit
     * before its get, so a failed target must restore every successfully
     * captured SRAM-only offset. This is writer rollback, not a retained-
     * parameter mutation hook.
     */
    if (!payload_offsets)
        return;
    for (i = 0u; i < patch_count; i++) {
        uint16_t payload_offset = payload_offsets[i];

        if (payload_offset < AUTOSAVE_PAYLOAD_BYTES) {
            autosave_maskByteOr(
                (uint16_t)(payload_offset >> 3u),
                (uint8_t)(1u << (payload_offset & 7u)));
        }
    }
}

uint8_t autosave_generationIsNewer(uint32_t candidate, uint32_t reference)
{
    /* Two records cannot advance by half the uint32_t space between scans. */
    return (uint8_t)((int32_t)(candidate - reference) > 0);
}

/*
 * Apply only the control-header fields owned by the target transaction.
 *
 * Inputs: one mutable chunk plus next generation/probe. Output: intersecting
 * header cells describe the prospective valid record with CRC bytes zero;
 * mask and payload remain untouched for the drain-aware wrapper below. Why:
 * filesystem.c calculates CRC from this final logical header, then clears the
 * physical commit byte until data and CRC publication are durable.
 */
static void autosave_transformHeaderChunk(uint8_t *chunk,
                                          uint32_t absolute_offset,
                                          uint16_t byte_count,
                                          uint32_t generation,
                                          uint8_t probe_counter)
{
    uint16_t i;

    if (!chunk || absolute_offset >= AUTOSAVE_RECORD_BYTES ||
        byte_count > AUTOSAVE_RECORD_BYTES - absolute_offset) {
        return;
    }
    for (i = 0u; i < byte_count; i++) {
        uint32_t record_offset = absolute_offset + i;

        if (record_offset == AUTOSAVE_HEADER_COMMIT_OFFSET) {
            chunk[i] = AUTOSAVE_HEADER_COMMIT_VALID;
        } else if (record_offset >= AUTOSAVE_HEADER_GENERATION_OFFSET &&
                   record_offset < AUTOSAVE_HEADER_GENERATION_OFFSET + 4u) {
            chunk[i] = autosave_u32Byte(
                generation,
                (uint8_t)(record_offset - AUTOSAVE_HEADER_GENERATION_OFFSET));
        } else if (record_offset >= AUTOSAVE_HEADER_CRC32C_OFFSET &&
                   record_offset < AUTOSAVE_HEADER_CRC32C_OFFSET + 4u) {
            chunk[i] = 0u;
        } else if (record_offset == AUTOSAVE_HEADER_PROBE_COUNTER_OFFSET) {
            chunk[i] = probe_counter;
        }
    }
}

void autosave_transformDrainChunk(
    uint8_t *chunk,
    uint32_t absolute_offset,
    uint16_t byte_count,
    uint32_t generation,
    uint8_t probe_counter,
    const uint16_t *patch_offsets,
    const uint8_t *patch_values,
    uint16_t patch_count,
    uint16_t *patch_cursor)
{
    uint32_t chunk_end;
    uint32_t mask_begin;
    uint32_t mask_end;
    uint16_t cursor;

    /*
     * Produce the exact target bytes from a streamed winner interval.
     *
     * Inputs: one source chunk, canonical mask, and immutable captured patch
     * list. Output: prospective final header, complete intersecting canonical
     * mask bytes, and captured live payload patches. Why: filesystem.c updates
     * CRC from this exact one-pass output before clearing only the physical
     * commit marker in the unpublished target.
     */
    if (!chunk || byte_count == 0u ||
        absolute_offset >= AUTOSAVE_RECORD_BYTES ||
        byte_count > AUTOSAVE_RECORD_BYTES - absolute_offset ||
        !patch_cursor ||
        (patch_count > 0u && (!patch_offsets || !patch_values))) {
        return;
    }

    chunk_end = absolute_offset + byte_count;
    autosave_transformHeaderChunk(
        chunk, absolute_offset, byte_count, generation, probe_counter);

    mask_begin = (absolute_offset > AUTOSAVE_MASK_OFFSET)
        ? absolute_offset : AUTOSAVE_MASK_OFFSET;
    mask_end = (chunk_end <
                AUTOSAVE_MASK_OFFSET + AUTOSAVE_MASK_BYTES)
        ? chunk_end : AUTOSAVE_MASK_OFFSET + AUTOSAVE_MASK_BYTES;
    if (mask_begin < mask_end) {
        uint32_t record_offset;

        /*
         * Snapshot each volatile canonical byte into the stable write chunk.
         *
         * Inputs: this chunk's intersecting mask interval. Output: one ordinary
         * staging byte per current volatile mask byte. Why: memcpy cannot
         * express volatile source ownership, and a later producer must remain
         * in SRAM for continuation without changing bytes already fed to CRC.
         * Affiliates: atomic producers and filesystem's streamed CRC/write.
         */
        for (record_offset = mask_begin; record_offset < mask_end;
             record_offset++) {
            chunk[record_offset - absolute_offset] =
                autosave_dirty_mask[
                    record_offset - AUTOSAVE_MASK_OFFSET];
        }
    }

    /*
     * Consume the sorted patch list monotonically for this complete pass.
     *
     * Input cursor is reset once by filesystem.c before the copy stream. Output
     * cursor advances past patches below/inside the current chunk while patches
     * above it remain for later chunks.
     */
    cursor = *patch_cursor;
    while (cursor < patch_count) {
        uint32_t patch_record_offset =
            AUTOSAVE_PAYLOAD_OFFSET + patch_offsets[cursor];

        if (patch_record_offset >= chunk_end)
            break;
        if (patch_record_offset >= absolute_offset) {
            chunk[patch_record_offset - absolute_offset] =
                patch_values[cursor];
        }
        cursor++;
    }
    *patch_cursor = cursor;
}
