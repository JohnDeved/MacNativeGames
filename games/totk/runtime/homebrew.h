/* Homebrew mods (this fork, docs/homebrew-mods.md): what the rest of the runtime sees of them. The mods themselves are in
   homebrew_mods.h (Tears of the Kingdom 1.4.3 on the Mac, included by game_patches_v143.c), their key and controller
   glue in homebrew_input.h (runtime/input.c), their page of the settings panel in homebrew_settings.h. Elsewhere (other
   versions and games, iOS) input.c's weak defaults say "not in this game". Everything of the fork stays in those files;
   upstream's files only carry the lines that call into them, so a merge of upstream rarely meets this code. */
#pragma once
#include <stdint.h>

/* The mods (homebrew-mods.txt names them by homebrew_key, so the order can change). HOMEBREW_PS_PROMPTS and
   HOMEBREW_BOW_TRIGGER are no code patches: the live button prompts (input_prompts.m) keep the player's button icon mod's
   own PlayStation glyphs (homebrew_prompts.h); the DualSense's bowstring builds up as Link draws (homebrew_triggers.h). */
enum { HOMEBREW_FREECAM, HOMEBREW_FREECAM_MAP, HOMEBREW_FREECAM_WORLD, HOMEBREW_CART_SURF, HOMEBREW_KOROK_MAP,
       HOMEBREW_KOROK_MINIMAP, HOMEBREW_PS_PROMPTS, HOMEBREW_BOW_TRIGGER, HOMEBREW_MODS };

/* -1: not in this session (runtime_homebrew_note says why), 0 off, 1 on. */
int runtime_homebrew_state(int mod);
/* On or off at once (the veneers read the switch each time), and saved for the next start (homebrew-mods.txt next to
   controls.txt). Nothing happens for a mod that is not in this session. */
void runtime_homebrew_set(int mod, int on);
/* Why a mod is not in this session (an environment switch, another game version, its code not as expected); NULL when it is. */
const char *runtime_homebrew_note(int mod);

/* The free camera (freecam.h): on while it has the controller; toggled by its key (input.c through homebrew_input.h)
   and the touchpad click (gamepad.m through gamepad_game.h); fed the controller as the game would have read it. */
int runtime_freecam_on(void);
void runtime_freecam_toggle(void);
void runtime_freecam_input(int32_t lx, int32_t ly, int32_t rx, int32_t ry, uint64_t buttons);
/* A controller's analog triggers, 0..1, on every poll (gamepad_game.h's pad hook): how far they are pressed sets how fast
   the free camera's speed changes. controller tells several controllers apart. */
void runtime_freecam_triggers(const void *controller, float left, float right);
