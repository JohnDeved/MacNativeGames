/* Homebrew mods (this fork, homebrew.h): the DualSense's bowstring builds up as Link draws (HOMEBREW_BOW_TRIGGER, the
   Homebrew page). Read by upstream's feedback_game.h, whose triggers_r2 hands R2's bowstring to homebrew_bowstring
   instead of setting it itself; this file sees that file's trigger state (triggerPad, r2Resists), so it is included
   after them.

   Upstream's R2 resists like a bowstring only while the game says Link draws the bow (bow_state.h), and the game only
   says so once R2 is held: by the time the resistance arrives (a frame, and 30-45 ms over Bluetooth) the finger is deep
   in the trigger's travel, and the slope's full strength there (0.8 at the end) shoves it back at once. With the switch
   on the same slope comes in over about half a second instead -- slack the moment the bow comes up, then the string's
   tension growing as Link pulls it, and held at upstream's strength while he aims. It lets go exactly as upstream's:
   triggers_r2 switches R2 off and clears r2Resists, and a step still waiting sees that and does nothing. Switched off
   (or in a build without the mods: runtime_homebrew_state -1), the slope is set at once, as upstream. */
#pragma once
#include "homebrew.h"

enum { HOMEBREW_BOW_STEPS = 12, HOMEBREW_BOW_STEP_MS = 40 };   /* 0.48 s, about a level of the trigger's 8 per step */
static unsigned homebrewBowRamp;   /* main queue: the build-up in progress; a new one (or none) makes the older steps stop */

/* 0..1, the share of the slope's strength at step i: a smoothstep, from barely there to all of it. */
static float homebrew_bow_share(int i) {
    const float x = (float)(i + 1) / HOMEBREW_BOW_STEPS;
    return x * x * (3 - 2 * x);
}
/* Step i of a build-up; later: from the timer (the first runs inside triggers_r2, before it sets r2Resists). */
static void homebrew_bow_step(GCDualSenseAdaptiveTrigger *r2, float start, float end, float lo, float hi, unsigned ramp, int i, int later) {
    if (ramp != homebrewBowRamp || (later && (!r2Resists || !triggerPad || triggerPad.rightTrigger != r2))) return;   /* let go, or a newer one */
    const float f = runtime_homebrew_state(HOMEBREW_BOW_TRIGGER) > 0 ? homebrew_bow_share(i) : 1;   /* switched off (meanwhile): all at once */
    [r2 setModeSlopeFeedbackWithStartPosition:start endPosition:end startStrength:lo * f endStrength:hi * f];
    if (f >= 1) {
        if (i && getenv("TOTK_TRIGGER_LOG")) fprintf(stderr, "[triggers] R2 bowstring at full strength after %d steps (homebrew)\n", i + 1);
        return;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)HOMEBREW_BOW_STEP_MS * NSEC_PER_MSEC), dispatch_get_main_queue(),
                   ^{ homebrew_bow_step(r2, start, end, lo, hi, ramp, i + 1, 1); });
}
/* main queue, from triggers_r2 when R2 starts to resist: upstream's slope (start / end position, strength there), built up. */
static void homebrew_bowstring(GCDualSenseAdaptiveTrigger *r2, float start, float end, float lo, float hi) {
    const unsigned ramp = ++homebrewBowRamp;
    if (runtime_homebrew_state(HOMEBREW_BOW_TRIGGER) > 0 && getenv("TOTK_TRIGGER_LOG"))
        fprintf(stderr, "[triggers] R2 bowstring builds up over %.2f s (homebrew)\n", HOMEBREW_BOW_STEPS * HOMEBREW_BOW_STEP_MS / 1000.0);
    homebrew_bow_step(r2, start, end, lo, hi, ramp, 0, 0);
}
