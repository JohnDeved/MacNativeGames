/* Free camera (Mac, Tears of the Kingdom 1.4.3). Key 0 (freecam-key.txt next to controls.txt names another key from
   keyboard.txt's list, such as "f6" or "grave") or the touchpad click of a DualSense / DualShock 4 (when the touchpad
   drives nothing else and is not the settings button) detaches the camera from Link and back; Plus (Esc) also leaves.
   TOTK_FREECAM=0 leaves it out; the settings panel's Homebrew page switches it off and on (homebrew_mods.h, which
   includes this file and hands out its veneers' space).

   The hook: the look-at camera update stores the frame's eye (doubles +0x60, floats +0x38), target (doubles +0x78,
   floats +0x44) and up (floats +0x50) into the camera in x20 and then builds the view matrix from d1,d2,d0 / d3,d4,d5 /
   s7,s16,s17; the controller in x19 keeps the vertical FOV in radians at +0x13c, which main+0x628c3c copies to the
   projection (game_patches_v143.c, the benchmark camera, the point UltraCam's camera controller hooks too). The adrp at
   main+0x628828 branches to a veneer in the rewriter's patch area tail (homebrew_veneer) that saves x16 / x17
   and jumps to totk_freecam_hook here. While the free camera is engaged that saves every register and calls
   totk_freecam_camera on the game's own thread with the saved vector registers, which it changes: the game builds the
   matrix from the free camera's eye, target and up, and its controller and camera keep their own state, so the view is
   Link's again as soon as the free camera lets go. Then back through the veneer, which runs the adrp it replaced.
   Not engaged, the hook only reads one word and returns.

   While the free camera is on, the game reads a controller at rest (runtime/input.c pad_states): the keys, the mouse
   and the controllers drive the camera through the player's own layout, as the Switch buttons they map to:
     left stick (W A S D)            fly forward / back along the view, sideways
     right stick (mouse, arrows)     look around (slower when zoomed in)
     R or X (R, Space)               rise           L or L3 (F, Control, C)    sink
     ZR / ZL (R2 / L2; Option, right click / Q)   fine speed: an analog trigger changes it as fast as it is pressed in
                                     (lightly: slowly; all the way: x4 a second); a digital one (keys, Switch pads) +10 % / -10 %
                                     a press, held it keeps going (x1.6 a second)
     d-pad up / down (3 / 5)         base speed x1.5 / /1.5
     B held (Shift)                  5x faster
     d-pad left / right (2 / 4)      zoom out / in (field of view)
     A (E, Return)                   the game's field of view and base speed again
     Plus (Esc)                      leave the free camera
   (user 2026-12-05: the shoulder buttons rise and sink, the triggers fine-tune the speed.)
   It is not checked against walls. While it flies the minimap follows it and the world streams in around it (freecam_map_install,
   freecam_world_install, each with its own switch on the Homebrew page); Link and everything that reacts to the player
   stay where he is. */
#pragma once
#include <TargetConditionals.h>
#if !TARGET_OS_IPHONE
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { FC_A = 1 << 0, FC_B = 1 << 1, FC_X = 1 << 2, FC_LSTICK = 1 << 4, FC_L = 1 << 6, FC_R = 1 << 7, FC_ZL = 1 << 8, FC_ZR = 1 << 9,
       FC_PLUS = 1 << 10, FC_DLEFT = 1 << 12, FC_DUP = 1 << 13, FC_DRIGHT = 1 << 14, FC_DDOWN = 1 << 15 };

/* Read by totk_freecam_hook: the veneer's return (its ldp x16, x17) and whether the camera needs the C side at all. */
uint64_t g_freecam_back = 0;
uint32_t g_freecam_engaged = 0;
/* 1 while the free camera flies, and where its eye is (world x, y, z); the map and world veneers read their own flags,
   1 while it flies and their switch on the Homebrew page is on (g_homebrew_on, homebrew_mods.h). */
uint32_t g_freecam_flying = 0, g_freecam_map_on = 0, g_freecam_world_on = 0;
float g_freecam_where[3];
static int freecam_installed;
static _Atomic int freecam_want;
/* The controller as the game would have read it, while the free camera has it (pad_states, the game's input read). */
static _Atomic int32_t freecam_lx, freecam_ly, freecam_rx, freecam_ry;
static _Atomic uint64_t freecam_held, freecam_pressed, freecam_input_at;
/* The analog triggers (runtime_freecam_triggers): float bits, and when they were last read. */
static _Atomic uint32_t freecam_trig_l, freecam_trig_r;
static _Atomic uint64_t freecam_trig_at;

static uint64_t freecam_now(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
int runtime_freecam_on(void) { return atomic_load(&freecam_want); }
static void freecam_set(int on) {
    if (on && !freecam_installed) { fprintf(stderr, "[freecam] not available in this session (see the [freecam] line at start)\n"); return; }
    if (on && !__atomic_load_n(&g_homebrew_on[HOMEBREW_FREECAM], __ATOMIC_SEQ_CST)) { fprintf(stderr, "[freecam] switched off on the settings panel's Homebrew page\n"); return; }
    atomic_store(&freecam_want, on);
    if (on) __atomic_store_n(&g_freecam_engaged, 1, __ATOMIC_SEQ_CST);   /* off: the camera side lets go (it restores the FOV first) */
}
void runtime_freecam_toggle(void) { freecam_set(!atomic_load(&freecam_want)); }
/* The controller pressing a trigger keeps the say over the others (an idle second controller reads 0 on the same poll). */
void runtime_freecam_triggers(const void *controller, float left, float right) {
    static const void *owner; static uint64_t owner_at;
    const uint64_t now = freecam_now();
    if (!(left > 0.02f || right > 0.02f || controller == owner || now - owner_at > 100000000ull)) return;
    owner = controller; owner_at = now;
    uint32_t l, r; memcpy(&l, &left, 4); memcpy(&r, &right, 4);
    atomic_store(&freecam_trig_l, l); atomic_store(&freecam_trig_r, r); atomic_store(&freecam_trig_at, now);
}
void runtime_freecam_input(int32_t lx, int32_t ly, int32_t rx, int32_t ry, uint64_t buttons) {
    atomic_store(&freecam_lx, lx); atomic_store(&freecam_ly, ly); atomic_store(&freecam_rx, rx); atomic_store(&freecam_ry, ry);
    /* pressed: the buttons that went down since the camera last looked (a press steps the speed once, not once a frame) */
    const uint64_t before = atomic_exchange(&freecam_held, buttons); atomic_fetch_or(&freecam_pressed, buttons & ~before);
    atomic_store(&freecam_input_at, freecam_now());
}

/* The camera thread's own state. */
static struct {
    int active, restoring;
    double pos[3], vel[3], yaw, pitch, yaw_rate, pitch_rate, speed;
    float fov, game_fov, written_fov;
    uint64_t last, restore_until, since;
    unsigned calls, reported;
    double fine_held;   /* seconds a digital trigger has been held (fine speed) */
    int analog;         /* an analog trigger changed the speed (logged when it lets go) */
} fc = {.speed = 12};

static double fc_axis(int32_t v) {   /* -1..1 with a small dead zone */
    double a = v / 32767.0, d = 0.08;
    if (fabs(a) < d) return 0;
    return (a > 0 ? a - d : a + d) / (1 - d);
}
static double fc_get_d(const uint8_t *q, int reg) { double v; memcpy(&v, q + 16 * reg, 8); return v; }
static void fc_put_d(uint8_t *q, int reg, double v) { memcpy(q + 16 * reg, &v, 8); }
static void fc_put_s(uint8_t *q, int reg, float v) { memcpy(q + 16 * reg, &v, 4); }

static void freecam_camera_locked(uint64_t controller, uint64_t camera, uint8_t *q);
static pthread_mutex_t freecam_lock = PTHREAD_MUTEX_INITIALIZER;   /* cameras may update on more than one game thread */
/* x19 the camera controller, x20 the camera, q the saved q0..q31 (16 bytes each), as totk_freecam_hook passes them. */
__attribute__((used)) void totk_freecam_camera(uint64_t controller, uint64_t camera, uint8_t *q) {
    pthread_mutex_lock(&freecam_lock); freecam_camera_locked(controller, camera, q); pthread_mutex_unlock(&freecam_lock);
}
static void freecam_camera_locked(uint64_t controller, uint64_t camera, uint8_t *q) {
    /* Only the gameplay camera: the camera of the game's view 0, by its owner (game_patches_v143.c totk_vr_view_set, the
       head-look hook's g_vr_cam.cam). Others pass here too -- three in the Depths, one waiting at 0, 0, 10 -- and keep
       the game's view (2026-12-03: the first free camera took its start from such a one and flew from the map's origin). */
    if (!camera || camera != __atomic_load_n(&g_vr_cam.cam, __ATOMIC_RELAXED)) return;
    uint8_t *fovp = (uint8_t *)(uintptr_t)(controller + 0x13c);
    const uint64_t now = freecam_now();
    if (!atomic_load(&freecam_want)) {
        if (fc.active) {
            fc.active = 0; fc.restoring = 1; fc.restore_until = now + 500000000ull;
            __atomic_store_n(&g_freecam_flying, 0, __ATOMIC_SEQ_CST);   /* the map follows Link again */
            __atomic_store_n(&g_freecam_map_on, 0, __ATOMIC_SEQ_CST); __atomic_store_n(&g_freecam_world_on, 0, __ATOMIC_SEQ_CST);
            fprintf(stderr, "[freecam] off at %.1f %.1f %.1f\n", fc.pos[0], fc.pos[1], fc.pos[2]);
        }
        /* The game's field of view back where it still holds the free camera's (a controller that does not set it every
           frame); for half a second, so every camera this hook drove gets it. */
        if (fc.restoring && now < fc.restore_until) {
            float f; memcpy(&f, fovp, 4);
            if (f == fc.written_fov) memcpy(fovp, &fc.game_fov, 4);
            return;
        }
        fc.restoring = 0;
        __atomic_store_n(&g_freecam_engaged, 0, __ATOMIC_SEQ_CST);
        if (atomic_load(&freecam_want)) __atomic_store_n(&g_freecam_engaged, 1, __ATOMIC_SEQ_CST);   /* switched on meanwhile */
        return;
    }
    const double eye[3] = {fc_get_d(q, 1), fc_get_d(q, 2), fc_get_d(q, 0)}, at[3] = {fc_get_d(q, 3), fc_get_d(q, 4), fc_get_d(q, 5)};
    if (!fc.active) {   /* take over from the game's camera as it is this frame */
        double f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]}, l = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (!(l > 1e-6) || !isfinite(l)) return;   /* not a usable camera: the game's view this frame */
        for (int i = 0; i < 3; i++) { f[i] /= l; fc.pos[i] = eye[i]; fc.vel[i] = 0; }
        fc.yaw = atan2(f[0], f[2]); fc.pitch = asin(f[1] > 1 ? 1 : f[1] < -1 ? -1 : f[1]); fc.yaw_rate = fc.pitch_rate = 0;
        float f_now; memcpy(&f_now, fovp, 4);
        if (!(fc.restoring && f_now == fc.written_fov)) fc.game_fov = f_now;   /* back on before the restore: the game's from before */
        if (!(fc.game_fov > 0.05f && fc.game_fov < 3.0f)) fc.game_fov = 0.872665f;   /* 50 degrees */
        fc.fov = fc.game_fov; fc.restoring = 0;
        fc.last = fc.since = now; fc.calls = fc.reported = 0; fc.fine_held = 0;
        atomic_store(&freecam_pressed, 0);
        fc.active = 1;
        fprintf(stderr, "[freecam] on at %.1f %.1f %.1f, heading %.0f, pitch %.0f degrees, FOV %.1f degrees, base speed %.1f m/s\n",
                fc.pos[0], fc.pos[1], fc.pos[2], fc.yaw * 57.29578, fc.pitch * 57.29578, fc.game_fov * 57.29578f, fc.speed);
    }
    fc.calls++;
    if (!fc.reported && now - fc.since > 1000000000ull) {
        fc.reported = 1;
        fprintf(stderr, "[freecam] driving the gameplay camera %#llx, %u updates in the first second\n", (unsigned long long)camera, fc.calls);
    }

    double dt = (double)(int64_t)(now - fc.last) * 1e-9; fc.last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.1) dt = 0.1;
    const int fresh = now - atomic_load(&freecam_input_at) < 250000000ull;
    const double lx = fresh ? fc_axis(atomic_load(&freecam_lx)) : 0, ly = fresh ? fc_axis(atomic_load(&freecam_ly)) : 0;
    const double rx = fresh ? fc_axis(atomic_load(&freecam_rx)) : 0, ry = fresh ? fc_axis(atomic_load(&freecam_ry)) : 0;
    const uint64_t held = fresh ? atomic_load(&freecam_held) : 0, pressed = atomic_exchange(&freecam_pressed, 0);

    if (pressed & FC_PLUS) { atomic_store(&freecam_want, 0); fprintf(stderr, "[freecam] Plus: leaving\n"); }
    if (pressed & FC_DUP) { fc.speed = fmin(fc.speed * 1.5, 600); fprintf(stderr, "[freecam] base speed %.1f m/s\n", fc.speed); }
    if (pressed & FC_DDOWN) { fc.speed = fmax(fc.speed / 1.5, 0.25); fprintf(stderr, "[freecam] base speed %.1f m/s\n", fc.speed); }
    /* The triggers fine-tune it. Analog ones (a DualSense's, an Xbox controller's): the speed changes as fast as they are
       pressed in, squared so a light touch is fine -- a quarter in x1.09 a second, half x1.41, all the way x4. Digital ones
       (the keys, Switch-style pads): a press 10 % up (ZR) or down (ZL); held past a quarter second it keeps going smoothly,
       x1.6 a second, so a long hold dials in any speed and a tap nudges it. */
    float tl, tr; { uint32_t l = atomic_load(&freecam_trig_l), r = atomic_load(&freecam_trig_r); memcpy(&tl, &l, 4); memcpy(&tr, &r, 4); }
    const int analog = now - atomic_load(&freecam_trig_at) < 250000000ull && (tl > 0.05f || tr > 0.05f);
    if (analog) {
        const double v = (tr > 0.05f ? tr : 0) - (tl > 0.05f ? tl : 0);
        fc.speed = fmax(0.25, fmin(600, fc.speed * exp((v < 0 ? -1 : 1) * v * v * 1.3863 * dt)));
        fc.analog = 1; fc.fine_held = 0;
    } else if (fc.analog) {
        fc.analog = 0; fprintf(stderr, "[freecam] base speed %.1f m/s\n", fc.speed);
    }
    const int fine = analog ? 0 : ((held & FC_ZR) ? 1 : 0) - ((held & FC_ZL) ? 1 : 0);
    if (!analog && (pressed & (FC_ZR | FC_ZL))) {
        fc.speed = fmax(0.25, fmin(600, fc.speed * ((pressed & FC_ZR) ? 1.1 : 1 / 1.1)));
        fprintf(stderr, "[freecam] base speed %.1f m/s\n", fc.speed);
    }
    if (fine) {
        fc.fine_held += dt;
        if (fc.fine_held > 0.25) fc.speed = fmax(0.25, fmin(600, fc.speed * exp(fine * 0.47 * dt)));
    } else if (fc.fine_held > 0) {
        if (fc.fine_held > 0.25) fprintf(stderr, "[freecam] base speed %.1f m/s\n", fc.speed);
        fc.fine_held = 0;
    }
    if (pressed & FC_A) { fc.fov = fc.game_fov; fc.speed = 12; fprintf(stderr, "[freecam] the game's FOV, base speed 12 m/s\n"); }
    const float zoom = (float)(((held & FC_DLEFT) ? 1 : 0) - ((held & FC_DRIGHT) ? 1 : 0));
    if (zoom != 0) {
        fc.fov *= expf(zoom * 0.9f * (float)dt);   /* a steady zoom: x2.5 a second */
        if (fc.fov < 0.0873f) fc.fov = 0.0873f;     /* 5 degrees */
        if (fc.fov > 2.0944f) fc.fov = 2.0944f;     /* 120 degrees */
    }

    /* Look: up to 110 degrees a second (less zoomed in), eased in and out. */
    const double look = 1.92 * (fc.fov / fc.game_fov), ease = 1 - exp(-dt * 14);
    fc.yaw_rate += (-rx * look - fc.yaw_rate) * ease; fc.pitch_rate += (ry * look - fc.pitch_rate) * ease;
    fc.yaw = remainder(fc.yaw + fc.yaw_rate * dt, 2 * M_PI); fc.pitch += fc.pitch_rate * dt;
    if (fc.pitch > 1.553) fc.pitch = 1.553;     /* 89 degrees */
    if (fc.pitch < -1.553) fc.pitch = -1.553;
    const double cp = cos(fc.pitch), fwd[3] = {cp * sin(fc.yaw), sin(fc.pitch), cp * cos(fc.yaw)};
    const double right[3] = {-cos(fc.yaw), 0, sin(fc.yaw)};   /* forward x up: sead's view looks down -z, y up */

    /* Fly: along the view, sideways and straight up / down, eased in and out. */
    const double sp = fc.speed * ((held & FC_B) ? 5 : 1);
    const double rise = ((held & (FC_R | FC_X)) ? 1 : 0) - ((held & (FC_L | FC_LSTICK)) ? 1 : 0), glide = 1 - exp(-dt * 8);
    for (int i = 0; i < 3; i++) {
        const double want = (fwd[i] * ly + right[i] * lx + (i == 1 ? rise : 0)) * sp;
        fc.vel[i] += (want - fc.vel[i]) * glide;
        fc.pos[i] += fc.vel[i] * dt;
    }

    /* The view: eye, a target one metre along it (as UltraCam has it) and the world's up. */
    const double tgt[3] = {fc.pos[0] + fwd[0], fc.pos[1] + fwd[1], fc.pos[2] + fwd[2]};
    fc_put_d(q, 1, fc.pos[0]); fc_put_d(q, 2, fc.pos[1]); fc_put_d(q, 0, fc.pos[2]);
    fc_put_d(q, 3, tgt[0]); fc_put_d(q, 4, tgt[1]); fc_put_d(q, 5, tgt[2]);
    fc_put_s(q, 7, 0); fc_put_s(q, 16, 1); fc_put_s(q, 17, 0);
    uint8_t *cam = (uint8_t *)(uintptr_t)camera;
    const double dv[6] = {fc.pos[0], fc.pos[1], fc.pos[2], tgt[0], tgt[1], tgt[2]};
    const float fv[6] = {(float)dv[0], (float)dv[1], (float)dv[2], (float)dv[3], (float)dv[4], (float)dv[5]}, up[3] = {0, 1, 0};
    memcpy(cam + 0x60, dv, sizeof dv); memcpy(cam + 0x38, fv, sizeof fv); memcpy(cam + 0x50, up, sizeof up);
    memcpy(fovp, &fc.fov, 4); fc.written_fov = fc.fov;
    for (int i = 0; i < 3; i++) __atomic_store_n((uint32_t *)&g_freecam_where[i], ({ float v = (float)fc.pos[i]; uint32_t u; memcpy(&u, &v, 4); u; }), __ATOMIC_RELAXED);
    __atomic_store_n(&g_freecam_flying, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_freecam_map_on, __atomic_load_n(&g_homebrew_on[HOMEBREW_FREECAM_MAP], __ATOMIC_RELAXED), __ATOMIC_RELEASE);
    __atomic_store_n(&g_freecam_world_on, __atomic_load_n(&g_homebrew_on[HOMEBREW_FREECAM_WORLD], __ATOMIC_RELAXED), __ATOMIC_RELEASE);
}

extern void totk_freecam_hook(void);
__asm__(".text\n.p2align 4\n.globl _totk_freecam_hook\n_totk_freecam_hook:\n"
        "  adrp x16, _g_freecam_engaged@PAGE\n  ldr w16, [x16, _g_freecam_engaged@PAGEOFF]\n  cbz w16, 9f\n"
        "  sub sp, sp, #688\n"
        "  stp x0, x1, [sp, #0]\n  stp x2, x3, [sp, #16]\n  stp x4, x5, [sp, #32]\n  stp x6, x7, [sp, #48]\n"
        "  stp x8, x9, [sp, #64]\n  stp x10, x11, [sp, #80]\n  stp x12, x13, [sp, #96]\n  stp x14, x15, [sp, #112]\n"
        "  stp x16, x17, [sp, #128]\n  stp x18, x30, [sp, #144]\n  mrs x16, nzcv\n  str x16, [sp, #160]\n"
        "  stp q0, q1, [sp, #176]\n  stp q2, q3, [sp, #208]\n  stp q4, q5, [sp, #240]\n  stp q6, q7, [sp, #272]\n"
        "  stp q8, q9, [sp, #304]\n  stp q10, q11, [sp, #336]\n  stp q12, q13, [sp, #368]\n  stp q14, q15, [sp, #400]\n"
        "  stp q16, q17, [sp, #432]\n  stp q18, q19, [sp, #464]\n  stp q20, q21, [sp, #496]\n  stp q22, q23, [sp, #528]\n"
        "  stp q24, q25, [sp, #560]\n  stp q26, q27, [sp, #592]\n  stp q28, q29, [sp, #624]\n  stp q30, q31, [sp, #656]\n"
        "  mov x0, x19\n  mov x1, x20\n  add x2, sp, #176\n"
        "  bl _totk_freecam_camera\n"
        "  ldp q0, q1, [sp, #176]\n  ldp q2, q3, [sp, #208]\n  ldp q4, q5, [sp, #240]\n  ldp q6, q7, [sp, #272]\n"
        "  ldp q8, q9, [sp, #304]\n  ldp q10, q11, [sp, #336]\n  ldp q12, q13, [sp, #368]\n  ldp q14, q15, [sp, #400]\n"
        "  ldp q16, q17, [sp, #432]\n  ldp q18, q19, [sp, #464]\n  ldp q20, q21, [sp, #496]\n  ldp q22, q23, [sp, #528]\n"
        "  ldp q24, q25, [sp, #560]\n  ldp q26, q27, [sp, #592]\n  ldp q28, q29, [sp, #624]\n  ldp q30, q31, [sp, #656]\n"
        "  ldr x16, [sp, #160]\n  msr nzcv, x16\n  ldp x18, x30, [sp, #144]\n"
        "  ldp x0, x1, [sp, #0]\n  ldp x2, x3, [sp, #16]\n  ldp x4, x5, [sp, #32]\n  ldp x6, x7, [sp, #48]\n"
        "  ldp x8, x9, [sp, #64]\n  ldp x10, x11, [sp, #80]\n  ldp x12, x13, [sp, #96]\n  ldp x14, x15, [sp, #112]\n"
        "  add sp, sp, #688\n"
        "9:\n  adrp x16, _g_freecam_back@PAGE\n  ldr x16, [x16, _g_freecam_back@PAGEOFF]\n  br x16\n");

/* The veneer (homebrew_veneer): stp x16, x17, [sp, #-16]! / ldr x16, hook / br x16 / (back here)
   ldp x16, x17, [sp], #16 / the replaced adrp x9 / b main+0x62882c / the hook's address. */
static void freecam_install(Module *m) {
    if (homebrew_env_off(HOMEBREW_FREECAM)) { fprintf(stderr, "[freecam] off (TOTK_FREECAM=0)\n"); return; }
    if (!g_vr_headlook) {
        fprintf(stderr, "[freecam] not available: it finds the gameplay camera through the head-look hook, which is off (TOTK_VR_HEADLOOK=0 or not 1.4.3's code)\n");
        homebrew_why[HOMEBREW_FREECAM] = "the head-look hook is off (TOTK_VR_HEADLOOK=0)"; return;
    }
    const uint64_t site = 0x628828, back = 0x62882c, page = 0x396f000;
    uint32_t got; memcpy(&got, m->base + site, 4);
    if (got != 0xf0019a29) {
        fprintf(stderr, "[freecam] not available: the camera code at main+%#llx is taken (the survey's benchmark camera) or not 1.4.3's (%08x)\n", (unsigned long long)site, got);
        homebrew_why[HOMEBREW_FREECAM] = "the camera code is taken (a benchmark session) or not 1.4.3's"; return;
    }
    const uint64_t v = homebrew_veneer(m, 32, "free camera");
    if (!v) { homebrew_why[HOMEBREW_FREECAM] = "no room for its code"; return; }
    uint32_t w[8] = {0xa9bf47f0u /* stp x16, x17, [sp, #-16]! */, 0x580000b0u /* ldr x16, #20 */, 0xd61f0200u /* br x16 */,
                     0xa8c147f0u /* ldp x16, x17, [sp], #16 */, adrp(9, (uintptr_t)m->base + v + 16, (uintptr_t)m->base + page),
                     branch(v + 20, back), 0, 0};
    const uint64_t hook = (uint64_t)(uintptr_t)totk_freecam_hook; memcpy(&w[6], &hook, 8);
    memcpy(m->base + v, w, sizeof w);
    g_freecam_back = (uint64_t)(uintptr_t)(m->base + v + 12);
    const uint32_t jump = branch(site, v); memcpy(m->base + site, &jump, 4);
    freecam_installed = 1; homebrew_installed(HOMEBREW_FREECAM);
    fprintf(stderr, "[freecam] ready: camera hook at main+%#llx, veneer +%#llx (key 0 or the touchpad click; TOTK_FREECAM=0 turns it off)\n",
            (unsigned long long)site, (unsigned long long)v);
}

/* The minimap follows the free camera (TOTK_FREECAM_MAP=0 leaves it on Link). main+0x91a954 is where the map asks where the
   player is (out: x0, a world x, y, z): the minimap's HUD (main+0x919e98) centres on its x and -z every frame, the minimap's
   icons are kept within its circle around that point, and the map screen opens there. A veneer at its entry answers with
   the free camera's eye while it flies with this switch on (g_freecam_map_on, g_freecam_where; written by the camera hook each frame) and else
   runs the function as it is. Found 2026-12-05 with a store watchpoint on the minimap's centre (the map's +0x1008 points
   at it; written at main+0x919eb4 from that call). */
static void freecam_map_install(Module *m) {
    if (!freecam_installed) { homebrew_why[HOMEBREW_FREECAM_MAP] = "needs the free camera"; return; }
    if (homebrew_env_off(HOMEBREW_FREECAM_MAP)) { fprintf(stderr, "[freecam] the minimap stays on Link (TOTK_FREECAM_MAP=0)\n"); return; }
    const uint64_t site = 0x91a954, back = 0x91a958;
    uint32_t got; memcpy(&got, m->base + site, 4);
    if (got != 0x6db82beb) {
        fprintf(stderr, "[freecam] the minimap stays on Link: main+%#llx is %08x, not 1.4.3's\n", (unsigned long long)site, got);
        homebrew_why[HOMEBREW_FREECAM_MAP] = "the game's code is not 1.4.3's"; return;
    }
    const uint64_t v = homebrew_veneer(m, 72, "the free camera's minimap");
    if (!v) { homebrew_why[HOMEBREW_FREECAM_MAP] = "no room for its code"; return; }
    uint32_t w[18] = {
        0x58000000u | (14u << 5) | 16,   /* ldr x16, map_on (word 14) */
        0xb9400211u,                     /* ldr w17, [x16] */
        0x34000000u | (9u << 5) | 17,    /* cbz w17, the function (word 11) */
        0x58000000u | (13u << 5) | 16,   /* ldr x16, where (word 16) */
        0xb9400211u, 0xb9000011u,        /* ldr w17, [x16]; str w17, [x0]: x */
        0xb9400611u, 0xb9000411u,        /* y */
        0xb9400a11u, 0xb9000811u,        /* z */
        0xd65f03c0u,                     /* ret */
        0x6db82beb,                      /* the function: stp d11, d10, [sp, #-0x80]! (replaced) */
        branch(v + 48, back), 0,         /* b on; pad */
        0, 0, 0, 0};                     /* the two addresses */
    const uint64_t flying = (uint64_t)(uintptr_t)&g_freecam_map_on, where = (uint64_t)(uintptr_t)g_freecam_where;
    memcpy(&w[14], &flying, 8); memcpy(&w[16], &where, 8);
    memcpy(m->base + v, w, sizeof w);
    const uint32_t jump = branch(site, v); memcpy(m->base + site, &jump, 4);
    homebrew_installed(HOMEBREW_FREECAM_MAP);
    fprintf(stderr, "[freecam] the minimap follows the free camera (main+%#llx, veneer +%#llx; TOTK_FREECAM_MAP=0 keeps it on Link)\n",
            (unsigned long long)site, (unsigned long long)v);
}

/* The world loads around the free camera (TOTK_FREECAM_WORLD=0 keeps it around Link). Once a frame main+0x7216f0 copies
   the player's transform out of his actor into a snapshot on its stack (position at sp+0x58) and passes it on: to a list
   of managers that each keep "where the player is", to its own probes (the ground probe behind the action guide's Glide),
   and by address to one virtual call, main+0x722324 (blr x8, x1 = the snapshot): the world streaming's centre. Just
   before it the function takes a stored override instead when that is not NaN (main+0x7287e4: x1 = x22), the game's own
   way of loading around somewhere else for warps and events. While the free camera flies the call gets the camera's eye:
   a veneer puts it into the snapshot for that one call and puts Link's position back after it, so nothing else in the
   game hears of the camera -- not the player-info position, the managers or the probes (which the first try, the whole
   snapshot, also moved: the action guide showed Glide while Link stood on the ground). Found 2026-12-05 by bisecting the
   function's uses of the snapshot with the draw count at a place 500 m from Link: 780 draws a frame, 2,040 with this call
   given the eye (the whole snapshot gave 1,820; its 91 direct loads together and the other call 780). When the camera
   lets go the world streams in around Link again (about ten seconds; he waits where he stood). Entered with b and left
   with b, so x30 stays the call's; x16 / x17 are free at a call. */
static uint64_t freecam_world_save[2];
static void freecam_world_install(Module *m) {
    if (!freecam_installed) { homebrew_why[HOMEBREW_FREECAM_WORLD] = "needs the free camera"; return; }
    if (homebrew_env_off(HOMEBREW_FREECAM_WORLD)) { fprintf(stderr, "[freecam] the world stays around Link (TOTK_FREECAM_WORLD=0)\n"); return; }
    const uint64_t site = 0x722324, back = 0x722328;
    uint32_t got; memcpy(&got, m->base + site, 4);
    if (got != 0xd63f0100u) {
        fprintf(stderr, "[freecam] the world stays around Link: main+%#llx is %08x, not 1.4.3's\n", (unsigned long long)site, got);
        homebrew_why[HOMEBREW_FREECAM_WORLD] = "the game's code is not 1.4.3's"; return;
    }
    const uint64_t v = homebrew_veneer(m, 112, "the free camera's world streaming");
    if (!v) { homebrew_why[HOMEBREW_FREECAM_WORLD] = "no room for its code"; return; }
    uint32_t w[28] = {
        0x58000000u | (22u << 5) | 16,                     /* ldr x16, world_on (word 22) */
        0xb9400211u,                                       /* ldr w17, [x16] */
        0x34000000u | (18u << 5) | 17,                     /* cbz w17, plain (word 20) */
        0x58000000u | (21u << 5) | 16,                     /* ldr x16, save (word 24) */
        0xf9402ff1u, 0xf9000211u, 0xb94063f1u, 0xb9000a11u,   /* Link's x, y, z into save */
        0x58000000u | (18u << 5) | 16,                     /* ldr x16, where (word 26) */
        0xf9400211u, 0xf9002ff1u, 0xb9400a11u, 0xb90063f1u,   /* the eye into the snapshot */
        0xd63f0100u,                                       /* blr x8 (the call) */
        0x58000000u | (10u << 5) | 16,                     /* ldr x16, save (word 24) */
        0xf9400211u, 0xf9002ff1u, 0xb9400a11u, 0xb90063f1u,   /* Link's position back */
        branch(v + 76, back),
        0xd63f0100u, branch(v + 84, back),                 /* plain: the call; back */
        0, 0, 0, 0, 0, 0};
    const uint64_t flying = (uint64_t)(uintptr_t)&g_freecam_world_on, save = (uint64_t)(uintptr_t)freecam_world_save,
                   where = (uint64_t)(uintptr_t)g_freecam_where;
    memcpy(&w[22], &flying, 8); memcpy(&w[24], &save, 8); memcpy(&w[26], &where, 8);
    memcpy(m->base + v, w, sizeof w);
    const uint32_t jump = branch(site, v); memcpy(m->base + site, &jump, 4);
    homebrew_installed(HOMEBREW_FREECAM_WORLD);
    fprintf(stderr, "[freecam] the world loads around the free camera while it flies (main+%#llx, veneer +%#llx; TOTK_FREECAM_WORLD=0 keeps it around Link)\n",
            (unsigned long long)site, (unsigned long long)v);
}
#endif
