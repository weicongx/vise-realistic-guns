# vise-lethal

A [VISE](https://github.com/letilav0/VISE) plugin for GTA VI (game build 1.0.2.1):
bullets are deadly. By default one bullet kills, both ways: your shots and shots
that hit you.

Only bullets change. Your health stays normal, so fist fights, car crashes and
falls feel the same as before.

## How it works
It uses the game's own per-damage-type multipliers (no memory patching):

- `PED::_SET_DAMAGE_MODIFIER_FOR_DAMAGE_TYPE` on your ped: damage your bullets do.
- `PLAYER::_SET_PLAYER_DEFENSE_TYPE_MODIFIER` and `PED::_SET_PED_DAMAGE_TYPE_MODIFIER`:
  damage bullets do to you.

It re-applies them every couple of seconds, so a respawn picks them up again. In
1.0.2.1 bullets are damage type **4** (not 3 as in GTA V). The game can leave you a
sliver of health after one huge hit, so with `one_shot_you` a single hit that takes
half your max health or more finishes you.

## Install
1. Have VISE installed (`vise_core.dll` + `xinput1_4.dll` beside the game / `vodka.exe`).
2. Download `vise-lethal.zip` from Releases and copy its `plugins` folder beside
   `vodka.exe` (so you get `plugins\vise-lethal.asi` and `plugins\vise-lethal.ini`).
3. Start the game. `vise.log` shows `lethal:` lines when it applies.

To remove it, delete `plugins\vise-lethal.asi`.

## Settings
`plugins\vise-lethal.ini` (read when the game starts):

```ini
[lethal]
your_bullets=1000    ; damage your bullets do, 1.0 = normal (up to 1000)
enemy_bullets=1000   ; damage bullets do to you, 1.0 = normal (up to 1000)
types=4              ; damage type(s) counted as bullets: "4", "4,5" or "all" (melee 2 never)
one_shot_you=0.5     ; a single hit taking this share of max health or more kills you, 0 = off
probe=0              ; 1 = PageUp/PageDown cycle one damage type at a time, shown on screen
```

For "deadly but not instant", try `3` to `5` for the two multipliers and
`one_shot_you=0`.

## Building
Visual Studio 2022 ("Desktop development with C++") and CMake 3.24+. Needs the VISE
SDK headers (`vise.hpp`, `vise_game.hpp`, `vise_natives.hpp`), from a VISE checkout
beside this folder (`../VISE/sdk/include`) or passed in:

```
cmake -S . -B build -DVISE_SDK_INCLUDE_DIR=<path to VISE>/sdk/include
cmake --build build --config Release
```

Output: `build/modules/Release/vise-lethal.asi`.

## Credits and license
Built on VISE by letilav0 (MIT); the native hashes and damage-modifier notes come from
VISE's 1.0.2.1 research. This plugin is MIT, see LICENSE. Single player only.
