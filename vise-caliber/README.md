# vise-caliber

GTA VI 1.0.2.1 single-player plugin for VISE (used with 0.6.2 to 0.9.8). Gun damage follows the caliber's muzzle energy, so most rifles hit harder than
pistols.

- Install: copy `vise-caliber.asi` and `vise-caliber.ini` into the `plugins` folder. Remove: delete the `.asi`.
- Settings: `vise-caliber.ini` (on/off, strength, other people's guns, one multiplier per gun). Read at game start.
- Works together with vise-lethal: the game multiplies both.
- Spread was tried through `PLAYER::_SET_PLAYER_SHOT_INACCURACY_MODIFIER` and removed, because rifles spread more in game at both 0.30 and 2.0.
- Build: `cmake -S . -B build -G "Visual Studio 17 2022" -A x64`, `cmake --build build --config Release`,
  `ctest --test-dir build -C Release`. Needs a VISE checkout in `../VISE`.

Sources: base damage from Vonsek/AmericasM `docs/game/weapons.md`; calibers mostly from vice-city.app/weapons;
weapon hashes from VISE. Damage per caliber is 3.5 * sqrt(E / 519)
stat-card points, with E in joules (shotguns: one pellet, 300 J); energy sources are in `src/caliber.hpp`.
MIT. The plugin skeleton comes from vise-lethal by weedude12.
