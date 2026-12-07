# Homebrew mods (this fork; Tears of the Kingdom 1.4.3, Mac)

This fork adds a few mods of its own to the runtime: a **free camera** (whose minimap follows it and around which the
world loads), **no shield wear while surfing on a cart**, **every Korok on the map**, the found ones checked, on the
minimap too, **PlayStation button prompts as a button icon mod draws them** and **a DualSense bow trigger that builds up
instead of kicking back**. Each has a switch on the settings panel's **Homebrew** page (key **1**, the tab after Ocarina;
L1 / R1 with a controller), in sections (Free camera, Koroks, Shield surfing, Button prompts, DualSense); a sub-setting (↳) follows its parent and greys out while the parent is off. A
switch is in force at once and kept for the next start (`homebrew-mods.txt` next to `controls.txt`: the mods switched
off, joined by `+`, or `none`). A mod that is not in the session shows why instead of a switch. The environment
variables below leave a mod out of a session altogether.

| Mod | Switch | Leave it out |
| --- | --- | --- |
| Free camera (key 0 / touchpad) | `freecam` | `TOTK_FREECAM=0` |
| Minimap follows the free camera | `freecam_map` | `TOTK_FREECAM_MAP=0` |
| World loads around the free camera | `freecam_world` | `TOTK_FREECAM_WORLD=0` |
| No shield wear surfing on carts, sleds, ice | `cart_surf` | `TOTK_CART_SURF=0` |
| Every Korok on the map (found ones checked) | `korok_map` | `TOTK_KOROK_MAP=0` |
| ↳ On the minimap too | `korok_minimap` | `TOTK_KOROK_MINIMAP=0` |
| PlayStation buttons as the icon mod draws them | `ps_prompts` | `TOTK_PS_PROMPTS=0` |
| R2's bowstring builds up as Link draws (no kick) | `bow_trigger` | `TOTK_BOW_TRIGGER=0` |

## Free camera

Key **0** -- or the touchpad click on a DualSense or DualShock 4 -- detaches the camera from Link; press it again, or Plus (Esc on the keyboard, Options on a PlayStation controller), to come back. While it is on, the game sees a controller at rest (Link stands still) and your keys, mouse and controller fly the camera through your own layout:

| Switch button (default keys / PlayStation) | Free camera |
| --- | --- |
| Left stick (W A S D) | fly forward / back along the view, sideways |
| Right stick (mouse in mouse mode, arrow keys) | look around (slower when zoomed in) |
| R or X (R, Space / R1, Triangle) | rise |
| L or L3 (F, Control, C / L1, L3) | sink |
| ZR / ZL (R2 / L2; Option or right click / Q) | fine speed: an analog trigger changes it as fast as you press it in (lightly: slowly; all the way: ×4 a second); a key or a digital trigger +10 % / −10 % a press, held it keeps changing (×1.6 a second) |
| D-pad up / down (3 / 5) | base speed ×1.5 / ÷1.5 |
| B held (Shift / Cross) | 5× faster |
| D-pad left / right (2 / 4) | zoom out / in |
| A (E, Return / Circle) | the game's field of view and base speed again |

`freecam-key.txt` next to `controls.txt` names another key with a name from `keyboard.txt`'s list (`f6`, `grave`, `mouse4` ...); a key your layout gives to a game action does not toggle it. The touchpad toggles it only while it drives no Switch button and is not the settings button. The free camera starts where the game's camera is and does not collide with walls. The minimap follows it while it flies. While it flies the world streams in around the camera instead of Link, so far from him the scenery and objects load as if he were there; only the game's streaming hears where the camera is -- Link stays where he stood, and nothing that reacts to the player (prompts, areas, enemies) sees it. After it lets go the world streams in around Link again, which takes a few seconds. The HUD stays; the game's own HUD mode "Pro" hides most of it. Switching the free camera off on the Homebrew page while it flies brings the view back to Link. It uses the game's look-at camera update, the same place as the benchmark camera of survey sessions, which takes precedence there.

## Shield surfing on a cart

A shield fused with something the game itself treats as slippery for shield surfing -- a Zonai Cart, Sled or Homing Cart, a mine cart, an ice block or the ice plate frozen water makes, Icy Meat, Icy Prime Meat, a frozen fish or Frozen Crab -- takes no durability from surfing, on any ground. (Icy Gourmet Meat, the frozen bird meats and Frozen River Snail are not slippery in the game and wear as usual.) Anything else (a plain shield, other fuses) wears as in the game, and blocking still costs durability.

## Every Korok on the map

The map shows every hidden Korok and every Korok pair you carry to a friend, not only the ones you found; zoomed in, as the game's own Korok icons. The minimap shows the ones within its circle too. With the layout mod below, the found ones carry the check mark a cleared cave has, so the plain icons are the ones still missing:

```sh
python3.14 games/totk/scripts/make_korok_map_icons.py "$HOME/Library/Application Support/MacNativeGames/TOTK/mods/v143" \
  --app "/Applications/Tears of the Kingdom.app"
```

It edits the Korok icon in the mod folder's own copy of the common layout archive (or the game's), from your own game files, and writes the manifest again; other mods in the folder stay as they are. Without it every Korok shows the plain icon. A Korok you find while the minimap shows it gets its check mark at once (the game itself only sets an icon's look when it hands the icon out, which for the minimap means the next time you pause). Switched off, the map shows the Koroks you found, as the game does.

## PlayStation buttons as the icon mod draws them

Upstream's live button prompts (Settings › Input › Button prompts, Auto by default) redraw every button glyph with a generic keycap of their own: a white pill the size of the original glyph's box with a bold label in it. Over a button icon mod's PlayStation artwork that shows squashed ovals and a stick's tilt as "R3". With this switch on, wherever the live prompts would draw a PlayStation button that the glyph already shows -- the default controller layout -- the icon mod's own glyph stays; keyboard keys still change live, and a remapped controller button is drawn in the mod's proportions (a round disc, thin ✕ ○ □ △, rounded L1 / R1). It needs a button icon mod in the mods folder (its `Font/Font.Nin_NX_NVN.bfarc.zs`); without one the row says so and the live prompts draw their own.

## The DualSense bow trigger builds up

Upstream's DualSense support makes R2 resist like a bowstring while Link draws the bow (Settings › Input › DualSense bow trigger (R2), on by default). The game only says he draws once R2 is held, so the resistance used to arrive all at once with the trigger already pressed deep -- at nearly full strength there -- and shoved the finger back the moment the bow came up. With this switch the same resistance comes in over about half a second: R2 is slack as the bow comes up, the string's tension grows as Link pulls it, and it holds at upstream's strength while he aims; it lets go when the arrow flies or the draw ends, as before. The row greys out while upstream's bow trigger is off. Switched off, the resistance comes all at once, as upstream.

## How the fork is laid out

Everything of the mods is in files of their own, so a merge of upstream rarely meets them:

| File | What |
| --- | --- |
| `games/totk/runtime/homebrew.h` | the switches' interface (`runtime_homebrew_state` / `_set` / `_note`) and the free camera's |
| `games/totk/runtime/homebrew_mods.h` | the switches and their file, the veneer space, cart surfing, the Korok map, `homebrew_install` |
| `games/totk/runtime/freecam.h` | the free camera, its minimap and world streaming |
| `games/totk/runtime/homebrew_input.h` | the free camera's key and controller hand-off; defaults for the builds without the mods |
| `games/totk/runtime/homebrew_settings.h` | the Homebrew page's sections and rows |
| `games/totk/runtime/homebrew_prompts.h` | PlayStation prompts as the icon mod draws them |
| `games/totk/runtime/homebrew_triggers.h` | the DualSense bowstring's build-up |
| `games/totk/scripts/make_korok_map_icons.py` | the Korok icon's check mark (the layout mod) |
| `homebrew/` | the checks, the benchmark and the upstream sync (below) |

Upstream's files only carry the lines that call into them, each marked `homebrew`: two in `game_patches_v143.c` (the include and `homebrew_install`), two in `input_prompts.m`, two in `feedback_game.h`, five in `input.c`, six in `gamepad_game.h` (the include, the analog triggers, the touchpad click), three each in `shared/runtime/gamepad.m` and `gamepad_core.h` (the touchpad click), the page in `shared/runtime/settings_panel.h` (two changed lines: the page list and its names, and three small blocks) and three blocks in `settings_game.h`.

The veneers live in main's patch-area tail, which upstream shares and keeps a table of (`text_padding_v143.h`: main's stubs from the bottom, its veneer block and VR's at the top). `homebrew_veneer` takes space from the middle of what lies between, and the mods install after main's own patches; a veneer whose space is taken turns its mod off with a message instead of stopping the game.

## Keeping up with upstream

```sh
python3.14 homebrew/sync.py            # merge upstream, build, test, install, push to the fork
python3.14 homebrew/sync.py --bench    # also benchmark the new build against the installed app (about 25 minutes more)
python3.14 homebrew/sync.py --no-install   # everything up to the install
python3.14 homebrew/sync.py --no-upstream  # a homebrew change only: check, install and push main without upstream's new commits
```

It merges `origin/main` on a branch of its own, builds, updates a test copy of the app (an APFS clone) and checks the loader's probe, runs `homebrew/check.py` in a session on the test copy (every mod in place, the free camera flying and letting go, screenshots of the HUD, the map's Koroks, a flight and the Homebrew page), optionally benchmarks it (`homebrew/bench.py`: the installed app against the test copy, A B B A, on `homebrew/bench_route.json`), then backs up the app and the game data folder, fast-forwards `main`, updates the installed app, compares its binary with the tested one and pushes `main` to the fork. Any failure stops it before `main` or the app change; a merge conflict lists the files (resolve them on `main`, commit, run it again). Close the game first: the sessions use its game slot.

To go back to an earlier app, move the installed one aside and copy a backup back (`cp -Rc ~/Developer/TOTK-backups/sync-<time>/"Tears of the Kingdom.app" /Applications/`); `TOTK-data` beside it holds the saves, mods and settings of that time.
