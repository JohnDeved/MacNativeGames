/* Homebrew mods for Tears of the Kingdom 1.4.3 on the Mac (this fork; docs/homebrew-mods.md, homebrew.h): the free camera
   with its minimap and world streaming (freecam.h), no shield wear while surfing on a cart and every Korok on the map,
   on the minimap too. Included once, by game_patches_v143.c, which calls homebrew_install after its own patches.

   Each mod has a switch on the settings panel's Homebrew page (homebrew_settings.h), in force at once: its veneers read
   g_homebrew_on (or, for the free camera's two, flags the camera side sets from it) every time they run and, switched
   off, do exactly what the game's own code does. The choices are saved in homebrew-mods.txt next to controls.txt (the
   mods switched off, joined by "+", or "none"). TOTK_FREECAM=0, TOTK_FREECAM_MAP=0, TOTK_FREECAM_WORLD=0,
   TOTK_CART_SURF=0, TOTK_KOROK_MAP=0 and TOTK_KOROK_MINIMAP=0 leave a mod out of the session altogether.

   The veneers live in main's patch area tail (the bytes after the module's file up to its data page), which main's own
   veneers share. Upstream keeps a table of them (text_padding_v143.h): main's stubs grow from the tail's bottom
   (PAD_V143_TAIL_USED: benchmark camera, LOD, far plane, FOV, shadows, depth of field, the sun's shadow map), its
   1024-byte veneer block and the VR head look's 64 bytes sit at the top (PAD_V143_BASE). homebrew_veneer hands out
   space from the middle of what is between, so upstream can grow at both ends; a veneer whose bytes are taken (or that
   no longer fits) turns its mod off with a message, never the game. */
#pragma once
#include "homebrew.h"
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
static void homebrew_install(Module *m) { (void)m; }
#else
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the switches ---- */
static const char *const homebrew_key[HOMEBREW_MODS] = {"freecam", "freecam_map", "freecam_world", "cart_surf", "korok_map", "korok_minimap", "ps_prompts", "bow_trigger"};
static const char *const homebrew_env[HOMEBREW_MODS] = {"TOTK_FREECAM", "TOTK_FREECAM_MAP", "TOTK_FREECAM_WORLD", "TOTK_CART_SURF", "TOTK_KOROK_MAP", "TOTK_KOROK_MINIMAP", "TOTK_PS_PROMPTS", "TOTK_BOW_TRIGGER"};
/* Read by the veneers (their literal points here): 1 the mod's behaviour, 0 the game's own. */
uint32_t g_homebrew_on[HOMEBREW_MODS];
/* The Korok minimap's veneer reads this one: its switch and the Korok map's both on (it is the map's sub-setting). */
uint32_t g_homebrew_korok_minimap;
static int homebrew_want[HOMEBREW_MODS];   /* the saved choice (1 unless homebrew-mods.txt names it), kept for a mod not in this session */
static int homebrew_in[HOMEBREW_MODS];     /* installed in this session */
static int homebrew_na[HOMEBREW_MODS];     /* not applicable to this player (no button icon mod): left out of the summary's count */
static const char *homebrew_why[HOMEBREW_MODS];

static void homebrew_load(void) {
    char word[512];
    if (!runtime_setting_word("homebrew-mods.txt", word, sizeof word)) return;
    char *s = word; while (*s && isspace((unsigned char)*s)) s++;
    for (char *e = s + strlen(s); e > s && isspace((unsigned char)e[-1]); ) *--e = 0;
    if (!strcmp(s, "none")) return;
    for (char *tok = strtok(s, "+"); tok; tok = strtok(NULL, "+")) {
        int found = 0;
        for (int i = 0; i < HOMEBREW_MODS; i++) if (!strcmp(tok, homebrew_key[i])) { homebrew_want[i] = 0; found = 1; }
        if (!found) fprintf(stderr, "[homebrew] homebrew-mods.txt: \"%s\" is no mod of this build; ignored\n", tok);
    }
}
static void homebrew_save(void) {
    char word[512] = ""; size_t n = 0;
    for (int i = 0; i < HOMEBREW_MODS; i++)
        if (!homebrew_want[i]) n += (size_t)snprintf(word + n, sizeof word - n, "%s%s", n ? "+" : "", homebrew_key[i]);
    runtime_setting_save("homebrew-mods.txt", n ? word : "none", "homebrew mods");
}
/* 1 when the environment leaves the mod out (its variable is 0); the reason is kept for the settings page. */
static int homebrew_env_off(int mod) {
    const char *e = getenv(homebrew_env[mod]);
    if (!(e && !strcmp(e, "0"))) return 0;
    static char why[HOMEBREW_MODS][48];
    snprintf(why[mod], sizeof why[mod], "%s=0", homebrew_env[mod]); homebrew_why[mod] = why[mod];
    return 1;
}
static void homebrew_derive(void) {   /* the words the veneers read that follow from more than one switch */
    __atomic_store_n(&g_homebrew_korok_minimap, g_homebrew_on[HOMEBREW_KOROK_MAP] && g_homebrew_on[HOMEBREW_KOROK_MINIMAP], __ATOMIC_SEQ_CST);
}
static void homebrew_installed(int mod) {
    homebrew_in[mod] = 1; homebrew_why[mod] = NULL;
    __atomic_store_n(&g_homebrew_on[mod], (uint32_t)homebrew_want[mod], __ATOMIC_SEQ_CST);
    homebrew_derive();
}
static void freecam_set(int on);
int runtime_homebrew_state(int mod) {
    if (mod < 0 || mod >= HOMEBREW_MODS || !homebrew_in[mod]) return -1;
    return (int)__atomic_load_n(&g_homebrew_on[mod], __ATOMIC_SEQ_CST);
}
void runtime_homebrew_set(int mod, int on) {
    if (runtime_homebrew_state(mod) < 0) return;
    homebrew_want[mod] = !!on;
    __atomic_store_n(&g_homebrew_on[mod], (uint32_t)!!on, __ATOMIC_SEQ_CST);
    homebrew_derive();
    if (mod == HOMEBREW_FREECAM && !on) freecam_set(0);   /* switched off while it flies: back to Link */
    homebrew_save();
    fprintf(stderr, "[homebrew] %s %s\n", homebrew_key[mod], on ? "on" : "off");
}
const char *runtime_homebrew_note(int mod) {
    if (mod < 0 || mod >= HOMEBREW_MODS) return "no such mod";
    return homebrew_in[mod] ? NULL : homebrew_why[mod] ? homebrew_why[mod] : "not in this session";
}

/* ---- veneer space ---- */
static uint64_t homebrew_next;
/* size bytes (16-byte aligned) of main's patch area tail for who's veneer; 0 (and a message) when there is no room or
   the bytes are taken. */
static uint64_t homebrew_veneer(Module *m, unsigned size, const char *who) {
    const uint64_t tail = (m->file_size + 15) & ~15ULL;
#ifdef PAD_V143_BASE   /* upstream's table of the tail (text_padding_v143.h): main's stubs below, its veneer block and VR above */
    const uint64_t low = tail + PAD_V143_TAIL_USED, high = PAD_V143_BASE(m);
#else
    const uint64_t data = (m->file_size + 0x3fff) & ~0x3fffULL, low = tail + 0x400, high = (data - 64) & ~15ULL;
#endif
    if (!homebrew_next) homebrew_next = low + (((high > low ? high - low : 0) / 2) & ~15ULL);   /* the middle: room to grow at both ends */
    const uint64_t v = homebrew_next; size = (size + 15) & ~15u;
    if (v < m->patch_off || v < low || v + size > high) { fprintf(stderr, "[homebrew] %s: no room in main's patch area tail; off\n", who); return 0; }
    for (uint64_t i = v; i < v + size; i++)
        if (m->base[i]) { fprintf(stderr, "[homebrew] %s: patch area tail at +%#llx in use; off\n", who, (unsigned long long)i); return 0; }
    homebrew_next = v + size;
    return v;
}
/* A64 encodings with their offsets from the instruction's own place (at). */
static uint32_t hb_off19(uint64_t at, uint64_t to) { return ((uint32_t)(((int64_t)to - (int64_t)at) >> 2) & 0x7ffffu) << 5; }
static uint32_t hb_off14(uint64_t at, uint64_t to) { return ((uint32_t)(((int64_t)to - (int64_t)at) >> 2) & 0x3fffu) << 5; }
static uint32_t hb_ldr_lit(uint64_t at, uint64_t lit, unsigned xt) { return 0x58000000u | hb_off19(at, lit) | xt; }   /* ldr xt, lit */
static uint32_t hb_cbz(uint64_t at, uint64_t to, unsigned wt) { return 0x34000000u | hb_off19(at, to) | wt; }       /* cbz wt, to */
static uint32_t hb_bcond(uint64_t at, uint64_t to, unsigned cond) { return 0x54000000u | hb_off19(at, to) | cond; } /* b.cond to */
static uint32_t hb_tbz(uint64_t at, uint64_t to, unsigned bit, unsigned wt, int nz) {   /* tbz / tbnz wt, #bit (< 32), to */
    return (nz ? 0x37000000u : 0x36000000u) | (bit << 19) | hb_off14(at, to) | wt;
}
static void hb_put_lit(uint32_t *w, unsigned word, const void *p) { const uint64_t a = (uint64_t)(uintptr_t)p; memcpy(&w[word], &a, 8); }

#include "freecam.h"   /* the free camera, its minimap and world streaming: veneers from homebrew_veneer, switches above */

/* ---- no shield wear while surfing on a cart (HOMEBREW_CART_SURF) ----
   The player's update adds the held shield's surf wear while it slides faster than 0.9 m/s: main+0x2b5050 loads the
   shield component's ShieldSurfingDamageRatio (+0x6f4, the component's copy of ShieldParam +0x1ac, made at main+0xe30a7c)
   into s0 and feeds it to the player's wear accumulator (+0x144c, main+0xabb6ec: += time step * ratio). The wear itself
   reaches the shield's life component as a request (bit 1 of the request byte +0x18, main+0x300fa0): main+0x301958 loads
   the same ratio as the hit's factor (bit 2, other wear, adds 1.0), and a factor above 0 takes durability
   (main+0x300fb8). Found with read and write watchpoints while Link surfed in Eldin Canyon: a Mine-Cart Shield took 1
   such hit in a 4.5 s surf, and still 2 with only the accumulator zeroed (the requests also come from the surf's
   landings), so both loads are patched.
   A fused shield (+0x50c) keeps its fuse's surf flags at +0x240: bit 8 is ShieldSurfingslipperinessUp (the friction code,
   main+0x1bf55e0, gives it friction 0.1; bit 9, slipperinessDown, 2.0). The game gives that sub-type to the Zonai Cart,
   Sled and Chaser, the mine carts (DgnObj_Train_*, FldObj_DeathMtArtifactTrain_*), ice blocks and frozen boards, chilled
   foods and two shields. Each load branches to a veneer that keeps the ratio unless the switch is on and the shield is
   fused with bit 8 set, when it is 0: nothing accumulates and a surf hit takes nothing. Guard damage and other wear are
   untouched. At the first x8 is free (main+0x2b505c sets it again); at the second w8 holds the request byte, so x10 is
   kept on the stack. The flags are not touched. */
static void homebrew_cart_surf(Module *m) {
    if (homebrew_env_off(HOMEBREW_CART_SURF)) { fprintf(stderr, "[totk] 1.4.3 cart surfing: off (TOTK_CART_SURF=0)\n"); return; }
    const uint64_t site = 0x2b5050, back = 0x2b5054, site2 = 0x301958, back2 = 0x30195c;
    uint32_t got, got2; memcpy(&got, m->base + site, 4); memcpy(&got2, m->base + site2, 4);
    if (got != 0xbd46f400u || got2 != 0xbd46f520u) {
        fprintf(stderr, "[totk] 1.4.3 cart surfing: the surf wear code is not 1.4.3's (%08x %08x); off\n", got, got2);
        homebrew_why[HOMEBREW_CART_SURF] = "the game's code is not 1.4.3's"; return;
    }
    const uint64_t v = homebrew_veneer(m, 48 + 56, "cart surfing"), v2 = v + 48;
    if (!v) { homebrew_why[HOMEBREW_CART_SURF] = "no room for its code"; return; }
    uint32_t w[12] = {   /* the accumulator: x0 the shield component, x8 free */
        0xbd46f400u,                        /* ldr s0, [x0, #0x6f4]: the shield's surf wear ratio (the instruction replaced) */
        hb_ldr_lit(v + 4, v + 40, 8),       /* ldr x8, the switch */
        0xb9400108u,                        /* ldr w8, [x8] */
        hb_cbz(v + 12, v + 36, 8),          /* cbz w8, out: off, the game's wear */
        0x39543008u,                        /* ldrb w8, [x0, #0x50c]: fused? */
        hb_cbz(v + 20, v + 36, 8),          /* cbz w8, out */
        0xb9424008u,                        /* ldr w8, [x0, #0x240]: the fuse's surf flags */
        hb_tbz(v + 28, v + 36, 8, 8, 0),    /* tbz w8, #8, out: not slipperinessUp */
        0x1e2703e0u,                        /* fmov s0, wzr: no wear */
        branch(v + 36, back), 0, 0};        /* out: b on; the switch's address */
    hb_put_lit(w, 10, &g_homebrew_on[HOMEBREW_CART_SURF]);
    uint32_t w2[14] = {   /* the surf hit's factor: x9 the shield component, w8 the request byte (live) */
        0xbd46f520u,                        /* ldr s0, [x9, #0x6f4] (the instruction replaced) */
        0xf81f0feau,                        /* str x10, [sp, #-16]! */
        hb_ldr_lit(v2 + 8, v2 + 48, 10),    /* ldr x10, the switch */
        0xb940014au,                        /* ldr w10, [x10] */
        hb_cbz(v2 + 16, v2 + 40, 10),       /* cbz w10, restore */
        0x3954312au,                        /* ldrb w10, [x9, #0x50c]: fused? */
        hb_cbz(v2 + 24, v2 + 40, 10),       /* cbz w10, restore */
        0xb942412au,                        /* ldr w10, [x9, #0x240]: the fuse's surf flags */
        hb_tbz(v2 + 32, v2 + 40, 8, 10, 0), /* tbz w10, #8, restore */
        0x1e2703e0u,                        /* fmov s0, wzr: the hit takes nothing */
        0xf84107eau,                        /* restore: ldr x10, [sp], #16 */
        branch(v2 + 44, back2), 0, 0};
    hb_put_lit(w2, 12, &g_homebrew_on[HOMEBREW_CART_SURF]);
    memcpy(m->base + v, w, sizeof w); memcpy(m->base + v2, w2, sizeof w2);
    const uint32_t jump = branch(site, v), jump2 = branch(site2, v2);
    memcpy(m->base + site, &jump, 4); memcpy(m->base + site2, &jump2, 4);
    homebrew_installed(HOMEBREW_CART_SURF);
    fprintf(stderr, "[totk] 1.4.3 cart surfing: no shield wear while surfing on a cart, sled, mine cart or ice fuse (main+%#llx and +%#llx, veneers +%#llx; TOTK_CART_SURF=0 turns it off)\n",
            (unsigned long long)site, (unsigned long long)site2, (unsigned long long)v);
}

/* ---- every Korok on the map, the found ones marked (HOMEBREW_KOROK_MAP), on the minimap too (HOMEBREW_KOROK_MINIMAP) ----
   The map keeps one 32-byte entry per Korok of Banc/<field>/HiddenKorok (808 hidden seeds, 100 Korok pairs): +0x10 /
   +0x14 its map position, +0x18 its GameData flag, +0x1c its layer, +0x1d its kind (0 a hidden seed, 1 a pair),
   +0x1e..0x1f unused (zero in every entry). main+0x20fc6c8 decides whether an entry gets an icon: the right layer, on
   screen, close enough to the cursor at this zoom, and found -- a seed's bool flag set (main+0x20fc7fc), a pair's enum
   flag at its last state (main+0x20fc858); not found, no icon. Twenty pooled icons (PaMapIconKorok_00) go to the entries
   that pass; a new one gets the entry's kind as the frame of its Type animation (frame 0 one Korok, 1 the pair;
   main+0x734670 in the icon loop at main+0x734554, main+0x91cfd0 in the one at main+0x91caac; the setter,
   main+0x5e17ac, stores it as given). The community's "show all Koroks" cheat for this build skips the flag test and
   marks nothing.
   Here both outcomes of the flag test pass, and a veneer writes the icon's frame to the entry's spare byte +0x1e: -1 a
   found seed, 0 a missing one, 1 a missing pair, 2 a found pair; the two frame loads take it from there as a signed byte
   (ldrsb + scvtf, the ucvtf after them a nop). Switched off, the veneers hide a missing Korok and give a found one its
   kind as the frame, as the game does. The game's own Type animation has keys at 0 and 1 and holds its first and last
   keys outside them, so without the layout mod -1 draws one Korok and 2 the pair, exactly as the game;
   scripts/make_korok_map_icons.py adds the cave icon's check mark at -1 and 2. A failed flag lookup still hides the
   entry. x9 is free at both tests (nothing after them reads it before the function returns).
   The game sets the frame only when an icon is handed to an entry; an entry keeps its icon while it stays shown, so a
   Korok found while the minimap shows it (or the switch flipped while the map is open) would keep its old frame until
   the icons are handed out again (the pause menu). So each icon loop's "already has an icon" test (main+0x734574 and
   main+0x91cad0, both cbz x21 with x22 the entry, x21 its icon) goes through a veneer that compares the icon animator's
   frame ([x21 +0x40] +0x20, where the setter keeps it) with the entry's +0x1e and calls the setter when they differ.
   Nothing after it reads the caller-saved registers it uses before setting them: the game's own path for a new icon
   calls the setter and comes back to the same place. */
/* The veneer at k for an icon loop's cbz x21, fresh (back: the instruction after it). */
static void homebrew_korok_keep(uint32_t w[12], uint64_t k, uint64_t fresh, uint64_t back) {
    const uint32_t keep[12] = {
        0xb5000000u | hb_off19(k, k + 8) | 21,   /* cbnz x21, has one */
        branch(k + 4, fresh),               /* none yet: the game's hand-out (its frame from the LIVE / OPEN veneer) */
        0xf94022a0u,                        /* ldr x0, [x21, #0x40]: the icon's Type animator */
        0x39c07ac8u,                        /* ldrsb w8, [x22, #0x1e]: the frame the entry wants */
        0x1e220100u,                        /* scvtf s0, w8 */
        0xbd402001u,                        /* ldr s1, [x0, #0x20]: the frame it shows */
        0x1e212000u,                        /* fcmp s0, s1 */
        hb_bcond(k + 28, k + 44, 0),        /* b.eq on */
        0xf9400008u,                        /* ldr x8, [x0] */
        0xf9406908u,                        /* ldr x8, [x8, #0xd0]: the setter */
        0xd63f0100u,                        /* blr x8 */
        branch(k + 44, back)};              /* on: the icon's update */
    memcpy(w, keep, sizeof keep);
}
static void homebrew_korok_map(Module *m) {
    if (homebrew_env_off(HOMEBREW_KOROK_MAP)) { fprintf(stderr, "[totk] 1.4.3 Korok map: off (TOTK_KOROK_MAP=0)\n"); return; }
    enum { SEED = 0, PAIR = 1, LIVE = 2, OPEN = 3, KEEP = 4, KEEP_MINI = 5, SITES = 6 };
    static const uint64_t site[SITES] = {0x20fc7fc, 0x20fc858, 0x734670, 0x91cfd0, 0x734574, 0x91cad0},
                          back[SITES] = {0x20fc85c, 0x20fc85c, 0x734674, 0x91cfd4, 0x734578, 0x91cad4},
                          fresh[2] = {0x734638, 0x91cec4}, conv[2] = {0x734678, 0x91cfdc}, shown = 0x20fc85c, hidden = 0x20fc724;
    static const uint32_t want[SITES] = {0x35000308u, 0x54fff661u, 0x3d407500u, 0x3d4076c0u, 0xb4000635u, 0xb4001fb5u};   /* cbnz w8 / b.ne / ldr b0 #0x1d x2 / cbz x21 */
    for (int i = 0; i < SITES; i++) {
        uint32_t got; memcpy(&got, m->base + site[i], 4);
        if (got != want[i]) {
            fprintf(stderr, "[totk] 1.4.3 Korok map: main+%#llx is %08x, not 1.4.3's; off\n", (unsigned long long)site[i], got);
            homebrew_why[HOMEBREW_KOROK_MAP] = "the game's code is not 1.4.3's"; return;
        }
    }
    for (int i = 0; i < 2; i++) {
        uint32_t got; memcpy(&got, m->base + conv[i], 4);
        if (got != 0x7e21d800u) {
            fprintf(stderr, "[totk] 1.4.3 Korok map: main+%#llx is %08x, not ucvtf s0, s0; off\n", (unsigned long long)conv[i], got);
            homebrew_why[HOMEBREW_KOROK_MAP] = "the game's code is not 1.4.3's"; return;
        }
    }
    const uint64_t base = homebrew_veneer(m, 56 + 56 + 16 + 16 + 48 + 48, "Korok map");
    if (!base) { homebrew_why[HOMEBREW_KOROK_MAP] = "no room for its code"; return; }
    const uint64_t v[SITES] = {base, base + 56, base + 112, base + 128, base + 144, base + 192}, s = v[SEED], p = v[PAIR];
    uint32_t seed[14] = {   /* w8: the seed's bool flag; x20 the entry */
        hb_ldr_lit(s, s + 48, 9),           /* ldr x9, the switch */
        0xb9400129u,                        /* ldr w9, [x9] */
        hb_cbz(s + 8, s + 28, 9),           /* cbz w9, off */
        0x7100011fu,                        /* cmp w8, #0 */
        0x5a9f03e8u,                        /* csetm w8, ne: found -1, missing 0 */
        0x39007a88u,                        /* strb w8, [x20, #0x1e] */
        branch(s + 24, shown),              /* b: on to the distance test (an icon) */
        hb_cbz(s + 28, s + 40, 8),          /* off: cbz w8, hide (the game's: a missing seed has no icon) */
        0x39007a9fu,                        /* strb wzr, [x20, #0x1e]: frame 0, one Korok */
        branch(s + 36, shown),
        branch(s + 40, hidden),             /* hide */
        0, 0, 0};                           /* pad; the switch's address */
    hb_put_lit(seed, 12, &g_homebrew_on[HOMEBREW_KOROK_MAP]);
    uint32_t pair[14] = {   /* flags: the pair's enum flag compared with its last state; w9 that state, free after it */
        hb_ldr_lit(p, p + 48, 9),           /* ldr x9, the switch (ldr and cbz leave the flags alone) */
        0xb9400129u,                        /* ldr w9, [x9] */
        hb_cbz(p + 8, p + 28, 9),           /* cbz w9, off */
        0x1a9f17e8u,                        /* cset w8, eq */
        0x11000508u,                        /* add w8, w8, #1: missing 1, found 2 */
        0x39007a88u,                        /* strb w8, [x20, #0x1e] */
        branch(p + 24, shown),
        hb_bcond(p + 28, p + 44, 1),        /* off: b.ne hide */
        0x52800028u,                        /* mov w8, #1: frame 1, the pair */
        0x39007a88u,                        /* strb w8, [x20, #0x1e] */
        branch(p + 40, shown),
        branch(p + 44, hidden),             /* hide */
        0, 0};                              /* the switch's address */
    hb_put_lit(pair, 12, &g_homebrew_on[HOMEBREW_KOROK_MAP]);
    const uint32_t live[3] = {0x39c07908u, 0x1e220100u, branch(v[LIVE] + 8, back[LIVE])};   /* ldrsb w8, [x8, #0x1e]; scvtf s0, w8 */
    const uint32_t open[3] = {0x39c07ac8u, 0x1e220100u, branch(v[OPEN] + 8, back[OPEN])};   /* ldrsb w8, [x22, #0x1e]; scvtf s0, w8 */
    memcpy(m->base + v[SEED], seed, sizeof seed); memcpy(m->base + v[PAIR], pair, sizeof pair);
    uint32_t keep[2][12];
    for (int i = 0; i < 2; i++) homebrew_korok_keep(keep[i], v[KEEP + i], fresh[i], back[KEEP + i]);
    memcpy(m->base + v[LIVE], live, sizeof live); memcpy(m->base + v[OPEN], open, sizeof open);
    memcpy(m->base + v[KEEP], keep[0], sizeof keep[0]); memcpy(m->base + v[KEEP_MINI], keep[1], sizeof keep[1]);
    const uint32_t nop = 0xd503201fu;
    for (int i = 0; i < SITES; i++) { const uint32_t jump = branch(site[i], v[i]); memcpy(m->base + site[i], &jump, 4); }
    for (int i = 0; i < 2; i++) memcpy(m->base + conv[i], &nop, 4);
    homebrew_installed(HOMEBREW_KOROK_MAP);
    fprintf(stderr, "[totk] 1.4.3 Korok map: every Korok on the map, found ones at frame -1 / 2 of their Type animation, "
            "kept current on a shown icon (main+0x20fc7fc, +0x20fc858, +0x734670, +0x91cfd0, +0x734574, +0x91cad0; veneers +%#llx; "
            "TOTK_KOROK_MAP=0 turns it off)\n", (unsigned long long)base);

    /* The minimap too. A map's icon kinds are a mask at map +0x1028 (bit 24: the Korok loop, main+0x7338fc); main+0xb9ff88
       gives the minimap 0x3fef7bffe, every kind but bit 24 and a few others, so movk x8, #0xfef7, lsl #16 -> #0xfff7 adds
       the Koroks. Then main+0x20fc720 still lets a Korok through only at the zoom level 0 ([state +8]; the minimap's is
       1, as the map's first one): a veneer also lets it through when the switch is on (and the Korok map's, whose
       sub-setting it is: g_homebrew_korok_minimap) and bit 0 of the state's flags
       (+0x51) is set -- the minimap, where the Korok check also keeps the icon within the minimap's circle
       (main+0x20fc85c). The map keeps its own zoom rule; switched off, the minimap's Koroks fail the zoom test as in the
       game (the mask's extra kind then only runs the Korok loop to no icon). */
    if (homebrew_env_off(HOMEBREW_KOROK_MINIMAP)) { fprintf(stderr, "[totk] 1.4.3 Korok map: not on the minimap (TOTK_KOROK_MINIMAP=0)\n"); return; }
    uint32_t mask_hi, zoom; memcpy(&mask_hi, m->base + 0xb9ff8c, 4); memcpy(&zoom, m->base + 0x20fc720, 4);
    if (mask_hi != 0xf2bfdee8u || zoom != 0x34000128u) {
        fprintf(stderr, "[totk] 1.4.3 Korok map: not on the minimap (main+0xb9ff8c %08x, +0x20fc720 %08x not 1.4.3's)\n", mask_hi, zoom);
        homebrew_why[HOMEBREW_KOROK_MINIMAP] = "the game's code is not 1.4.3's"; return;
    }
    const uint64_t z = homebrew_veneer(m, 40, "Korok minimap");
    if (!z) { homebrew_why[HOMEBREW_KOROK_MINIMAP] = "no room for its code"; return; }
    uint32_t mini[10] = {   /* w8: the zoom level; x19 the map state */
        hb_cbz(z, z + 28, 8),               /* cbz w8, ok: the map's closest zoom */
        hb_ldr_lit(z + 4, z + 32, 8),       /* ldr x8, the switch */
        0xb9400108u,                        /* ldr w8, [x8] */
        hb_cbz(z + 12, z + 24, 8),          /* cbz w8, fail */
        0x39414668u,                        /* ldrb w8, [x19, #0x51] */
        hb_tbz(z + 20, z + 28, 0, 8, 1),    /* tbnz w8, #0, ok: the minimap */
        branch(z + 24, 0x20fc724),          /* fail: no icon */
        branch(z + 28, 0x20fc744),          /* ok: on to the position test */
        0, 0};
    hb_put_lit(mini, 8, &g_homebrew_korok_minimap);
    memcpy(m->base + z, mini, sizeof mini);
    const uint32_t mask = 0xf2bffee8u, jump = branch(0x20fc720, z);
    memcpy(m->base + 0xb9ff8c, &mask, 4); memcpy(m->base + 0x20fc720, &jump, 4);
    homebrew_installed(HOMEBREW_KOROK_MINIMAP);
    fprintf(stderr, "[totk] 1.4.3 Korok map: on the minimap too (main+0xb9ff8c, +0x20fc720; TOTK_KOROK_MINIMAP=0 leaves it out)\n");
}

/* ---- PlayStation button prompts as the icon mod draws them (HOMEBREW_PS_PROMPTS; homebrew_prompts.h does the work) ----
   Upstream's live button prompts redraw every button glyph of the icon font with a generic keycap of their own; a
   player with a button icon mod (its Font/Font.Nin_NX_NVN.bfarc.zs: the font's button glyphs drawn as PlayStation
   buttons) gets those over the mod's artwork. With this switch the live prompts keep the font's own glyph wherever
   they would draw a PlayStation button the glyph already shows (the default controller layout), so the mod's icons
   stay, and still draw keyboard keys and remapped buttons. No code patch: available whenever the mods folder has that font. */
static void homebrew_ps_prompts(void) {
    if (homebrew_env_off(HOMEBREW_PS_PROMPTS)) { fprintf(stderr, "[homebrew] PlayStation prompts: off (TOTK_PS_PROMPTS=0)\n"); return; }
    const char *mods = getenv("TOTK_ROMFS_MODS"); char path[4096];
    if (!mods || !*mods || !strcmp(mods, "0") || snprintf(path, sizeof path, "%s/Font/Font.Nin_NX_NVN.bfarc.zs", mods) >= (int)sizeof path ||
        access(path, R_OK) != 0) {
        homebrew_na[HOMEBREW_PS_PROMPTS] = 1; homebrew_why[HOMEBREW_PS_PROMPTS] = "no button icon mod in the mods folder";
        fprintf(stderr, "[homebrew] PlayStation prompts: no button icon mod (Font/Font.Nin_NX_NVN.bfarc.zs) in the mods folder; the live prompts draw their own\n");
        return;
    }
    homebrew_installed(HOMEBREW_PS_PROMPTS);
    fprintf(stderr, "[homebrew] PlayStation prompts: the icon mod's own buttons where the live prompts would draw PlayStation ones (TOTK_PS_PROMPTS=0 leaves it out)\n");
}

/* ---- the DualSense's bowstring builds up as Link draws (HOMEBREW_BOW_TRIGGER; homebrew_triggers.h does the work) ----
   Upstream's R2 bowstring (Settings > Input > DualSense bow trigger) switches on at full strength once the game says Link
   draws, when R2 is already held deep, and shoves the finger back; with this switch it comes in over half a second. No
   code patch: always available (it does something with a DualSense and upstream's bow trigger on). */
static void homebrew_bow_trigger(void) {
    if (homebrew_env_off(HOMEBREW_BOW_TRIGGER)) { fprintf(stderr, "[homebrew] bow trigger: off (TOTK_BOW_TRIGGER=0)\n"); return; }
    homebrew_installed(HOMEBREW_BOW_TRIGGER);
    fprintf(stderr, "[homebrew] bow trigger: the DualSense's R2 bowstring builds up as Link draws (TOTK_BOW_TRIGGER=0 leaves it out)\n");
}

/* After main's own patches (game_patches_v143.c): those stop the game when their space is taken, these only turn off. */
static void homebrew_install(Module *m) {
    for (int i = 0; i < HOMEBREW_MODS; i++) { homebrew_why[i] = "not 1.4.3 on the Mac"; homebrew_want[i] = 1; }
    if (getenv("TOTK_EXPORT_IOS")) return;   /* the iPhone / iPad export carries no Mac runtime to call */
    homebrew_load();
    freecam_install(m);          /* after the benchmark camera, which takes the same site in survey sessions */
    homebrew_cart_surf(m);
    homebrew_korok_map(m);
    freecam_map_install(m);
    freecam_world_install(m);
    homebrew_ps_prompts();
    homebrew_bow_trigger();
    int on = 0, in = 0, total = 0;
    for (int i = 0; i < HOMEBREW_MODS; i++) { total += !homebrew_na[i]; in += homebrew_in[i]; on += homebrew_in[i] && g_homebrew_on[i]; }
    fprintf(stderr, "[homebrew] %d of %d mods in this session, %d switched on (settings panel, Homebrew page; homebrew-mods.txt)\n", in, total, on);
}
#endif
