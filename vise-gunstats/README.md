# vise-gunstats 0.6.0

Makes guns shoot tighter by changing three floats in a gun's loaded accuracy data, the shotguns' pellet spread, and the burst of the two guns that have one. Memory only: no game file is edited.
All 40 guns can be set. Variants that share their data with another gun (the KZ-59 and the Hind, for example) change
together, so only the first one is listed. The shipped ini sets every gun after its real-life counterpart: pistols and
revolvers about 7 to 18 MOA, SMGs 5 to 24, rifles 2.5 to 4.7, snipers 0.75 to 1.5, machine guns 6 to 8, shotguns about 9 (stock aim error, pellets set in `[pellet_spread]`). Many
targets are estimates (marked `est.` in the ini), because no measured figure was found.

- `spread` (+0x24, `AccuracySpread`): how far the bullets scatter. `alt3` (+0x38, it replaces the spread while the gun's
  owner is in one state) is scaled by the same factor, so a spread of 0.5 gives alt3 0.45 on the KZ-59. Shotguns have no
  alt3 (-1 = not set); it stays -1.
- `aimError` (+0x4C): when you aim without firing, the game's accuracy is 1 minus this number (before other
  multipliers), and that sets the size of the resting reticle. Lower = tighter.
- `alt4` (+0x34) is checked on every gun (snipers 0.01, all others -1) and never written.
- `BatchSpread` (+0x130 in the gun's weapon data, the data its info points to at +0x10): the pellet spread of a shotgun. Only
  the 7 shotguns have a value above 0 there (stock 0.05 to 0.09); every other gun reads 0 and has no pellets. It is
  written as an absolute value, separately from the accuracy floats (see `[pellet_spread]` below).
- Set both per gun in `vise-gunstats.ini`, in the sections `[spread]` and `[aim_error]`. The key is the in-game gun name;
  the value is a number or `stock`, which leaves it alone. A gun that is not in the ini stays stock. Spread is clamped to
  0.1..10, aim error to 0.01..1. A gun line before any section counts as `[spread]`, so 0.1.x ini files keep working.
  Restart the game after a change.
- `[pellet_spread]` (new in 0.4.0): `Gun name = value`, one line per shotgun, absolute (not a factor). Allowed: 0.005 to
  0.2, or `stock`. A line for a gun that has no pellets (anything but the 7 shotguns) is not understood and counts as a
  bad line; a shotgun without a line keeps its pellets. The shipped ini sets 0.0175 for every
  shotgun: one pattern of about 1 inch per yard (cylinder / improved cylinder). Measured in game: the stock
  KVGA-12 with attachments is about 2.8 in/yd. Variants (Gorse 425, Verro, Shortstraw, Hobo) share their gun's value.
  The comments in the ini give the stock values, the real-life gun and the target group
  in MOA (1 MOA is about 1 inch at 100 yards): 120 * spread * (1 - (1 - aim_error)^2).
- `[burst]` (new in 0.5.0): `Gun name = rounds`, whole numbers 2 to 30. Only two guns have a burst mode, the Deever Tech DSG
  and the Hillinger Heathen (both stock 3 rounds with a 0.3 s pause between bursts); every other gun has none. The mod
  changes two fields of the gun's weapon data (the data its info points to at +0x10): `BurstCount` (+0x40, uint32, rounds
  per burst) is set to the ini value and `BurstPause` (+0x44, float, seconds between bursts) to 0. The pause is never
  negative (a negative pause was tried in game and the gun stopped firing). The result: holding the trigger keeps firing
  in bursts of that size with only a slight gap, and a tap fires one burst. Do not use 0 (the gun goes silent after 3 shots) or 1
  (every other shot is silent): they are not allowed. A gun that is named is always a target, also with 3 (that only
  removes the pause). A line for a gun without a burst, or a value that is not a whole number from 2 to 30 (also `stock`),
  is not understood and counts as a bad line. The shipped ini sets only the DSG to 2 (B&T MP9, which is full auto in real
  life); the Heathen is not enabled.
- `[pellet_falloff]` (new in 0.6.0): `loss_per_m`, 0.001 to 0.1, shotguns only. The share of its speed, and so of its damage in these
  mods, that a pellet loses every meter. The mod turns it into the damage left at the gun's own maximum range and only ever raises
  that. The shipped 0.0075 is about 25% less at 40 yards. Without the line the game's own drop-off stays.
- It applies to every copy of the gun in the game, also the ones other people carry.
- The startup line in `vise.log` shows all counts: `N gun(s) set to change, M pellet spread(s) set to change, K burst
  setting(s) set to change`.

Safety:

- First it logs all 40 guns and compares all three values and alt4 of every gun with the stock values read from the live
  game. A gun that is not ours and not at stock, or has another alt4, means no write at all, on any gun.
- All checks of all guns (sharing, writable pages, write count) come before the first write. Per gun the three values are
  written together and read back; if that fails, that gun's stock values are put back and the mod stops.
- If two of the 40 guns use one accuracy block, nothing is written. If other guns share a block, nothing is written
  unless the ini has `allow_shared = 1`.
- If the game reloads a gun's data, only that gun is rewritten, and only when its three values are stock again.
- Unloading the mod puts stock back, gun by gun, where the block still holds our three values.
- The pellet spread is a separate path with its own stop flag. All its checks come before its first write: the weapon data is
  readable, the value is stock (or ours from the last write), no other of the 40 guns uses the same weapon data, the
  float is writable, and the per-gun rewrite cap is not used up. Any failure logs one warning and stops the pellets for
  the session, without a pellet written in that pass; the accuracy writes are never stopped or changed by it. A value
  that reads exactly 0 is taken as "not loaded yet": it waits quietly (one warning after 10 waits) and neither stops
  nor delays the accuracy path. Each write is read back; if it does not hold, stock is put back and the pellets stop.
  Unload puts the stock pellet spread back only where the same weapon data still holds our value. If the accuracy path
  stops, the pellets are not written either.
- The burst is a third separate path with its own stop flag, built the same way as the pellets. Per gun: our values from
  the last write (same weapon data, count = ini value, pause 0) mean nothing to do; count 0 and pause 0 is taken as "not
  loaded yet" and waits quietly (one warning after 10 waits); exactly stock (3 and 0.3) is written; anything else stops
  only the burst path with one warning. Before the first write: no other of the 40 guns uses the same weapon data, both
  fields are writable, and the rewrite cap is not used up (all guns checked before any is written). The pause is written
  first, then the count, both are read back, and if either is off both stock values are put back and the burst stops.
  Unload puts the stock count and pause back only where the same weapon data still holds our two values. Trouble in the
  burst never touches the accuracy or pellet path, and trouble in the pellets never blocks the burst; like the pellets,
  the burst is only written after the accuracy path went through without stopping.
- The rewrite cap (10 per gun, per path) only counts rewrites in a row. Loading a save resets the weapon data to stock
  and the mod writes it again; in 0.4.0 every such rewrite counted towards the cap for good, so after about 9 save
  reloads in one session the mod gave up for the rest of the session. Now a gun's count goes back to 0 once its values
  were found in place on 5 checks in a row. A game that puts stock back again and again still ends at 10 and the path
  stops. The totals of writes are unchanged.
- It never changes page protection, never patches code and calls no game function besides the player lookup. If the
  game's code at three known places differs, nothing is touched.

**Status:** confirmed in game:

- All 48 values (40 guns' accuracy, 7 shotguns' pellets, the DSG's burst) are written, and written again after a save is
  loaded.
- KZ-59: spread 0.5 works (10 visibly widened the bullets), and aim error 0.04 shrinks the resting reticle to about half
  the width of the stock Duke 556's.
- Shotguns: the tighter pellet pattern, tried on a wall with one shotgun.
- Deever Tech DSG: holding the trigger keeps firing with full sound; a slight pause between the 2-round bursts remains.

The other guns' values are applied, but their groups were not measured one by one. The Heathen's burst setting is untested.
Fire rates are stock: the mod does not change them.

Needs GTA VI Xbox 1.0.2.1 running in [VODKA](https://github.com/skuza-oss/vodka) with VISE 0.6.2. On any other game build
it does nothing.

Install: close the game and the launcher, then copy `vise-gunstats.asi` and `vise-gunstats.ini` to the launcher's
`plugins` folder. To remove it, delete both files. The result is in `vise.log`, on the lines starting with `gunstats:`.

The build needs the VISE SDK headers: put a VISE checkout next to this folder, or pass
`-DVISE_SDK_INCLUDE_DIR=<path to sdk/include>`.

Build: `cmake -S . -B build -A x64`, then `cmake --build build --config Release`. Test: `ctest --test-dir build -C Release`.
The files to install are in `build/modules/Release`.

MIT license. The plugin skeleton comes from vise-lethal by weedude12.
