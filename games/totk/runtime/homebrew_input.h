/* Homebrew mods (this fork, homebrew.h): their part of runtime/input.c, which includes this file once, after its keymap
   helpers. input.c itself only calls homebrew_key_press for a pressed key or mouse button and homebrew_pad_locked for
   the controller state the game reads; everything else of the fork's input is here.

   Defaults for the builds without the mods (other game versions and games built from games/totk, iOS): weak, so
   Tears of the Kingdom 1.4.3's own (freecam.h, homebrew_mods.h) take their place where they are linked. */
#pragma once
#include "homebrew.h"

__attribute__((weak)) int runtime_freecam_on(void){return 0;}
__attribute__((weak)) void runtime_freecam_toggle(void){}
__attribute__((weak)) void runtime_freecam_input(int32_t lx,int32_t ly,int32_t rx,int32_t ry,uint64_t buttons){(void)lx;(void)ly;(void)rx;(void)ry;(void)buttons;}
__attribute__((weak)) void runtime_freecam_triggers(const void *controller,float left,float right){(void)controller;(void)left;(void)right;}
__attribute__((weak)) int runtime_homebrew_state(int mod){(void)mod;return -1;}
__attribute__((weak)) void runtime_homebrew_set(int mod,int on){(void)mod;(void)on;}
__attribute__((weak)) const char *runtime_homebrew_note(int mod){(void)mod;return "not in this game version";}

/* The free camera's key: 0 (Mac key code 29), or the input freecam-key.txt names (a name from keyboard.txt's list: "f6",
   "grave", "mouse4" ...). An input the player's layout gives to a game action does not toggle it. */
enum { FREECAM_KEY_DEFAULT = 29 };
static int freecamKey=-1;
static int freecam_key_locked(void){
 if(freecamKey>=0)return freecamKey;freecamKey=FREECAM_KEY_DEFAULT;
 char word[64];if(!runtime_setting_word("freecam-key.txt",word,sizeof word))return freecamKey;
 int input=keymap_input_parse(word,strlen(word));
 if(input<0||!keymap_bindable(input))fprintf(stderr,"[totk-input] freecam-key.txt: \"%s\" is no key name of keyboard.txt; the free camera keeps key 0\n",word);
 else{freecamKey=input;fprintf(stderr,"[totk-input] free camera key: %s (freecam-key.txt)\n",word);}
 return freecamKey;
}
/* inputLock held: input pressed now toggles the free camera. */
static int freecam_press_locked(int input){
 if(input!=freecam_key_locked())return 0;
 keymap_load_locked();int slot,action=keymap_action_of(&keyMap,input,&slot);
 if(action>=0){static int told;if(!told++)fprintf(stderr,"[totk-input] the free camera's key drives %s in the keyboard layout; it does not toggle the free camera\n",keymap_action_name(action));return 0;}
 return 1;
}
/* A key (0..127, the window's or the input file's) or mouse button (KEYMAP_MOUSE_FIRST + n) just pressed; inputLock not held. */
static void homebrew_key_press(int input){
 pthread_mutex_lock(&inputLock);int toggle=freecam_press_locked(input);pthread_mutex_unlock(&inputLock);
 if(toggle)runtime_freecam_toggle();
}
/* inputLock held, the controller state the game is about to read. While the free camera has the controller it gets what
   the game would have read, the game a controller at rest. The buttons still held when it let go stay away from the game
   until they are released (Plus leaves the free camera and must not open the game's menu; Space held to rise must not jump). */
static int freecamWas;static uint64_t freecamMask;
static void homebrew_pad_locked(NpadState *state){
 if(runtime_freecam_on()){runtime_freecam_input(state->lx,state->ly,state->rx,state->ry,state->buttons);state->buttons=0;state->lx=state->ly=state->rx=state->ry=0;freecamWas=1;}
 else{if(freecamWas){freecamWas=0;freecamMask=state->buttons;}freecamMask&=state->buttons;state->buttons&=~freecamMask;}
}
