# vise-realistic-guns

Four [VISE](https://github.com/letilav0/VISE) mods for GTA VI (game build 1.0.2.1, single player) that work together to make
guns behave more like their real-life counterparts. Used with VODKA 0.9.0 and VISE 0.9.7.

| Folder | Type | What it does |
|---|---|---|
| [vise-caliber](vise-caliber) | plugin | Damage of each gun follows its caliber's muzzle energy |
| [vise-gunstats](vise-gunstats) | plugin | Accuracy, shotgun pellet spread and burst fire |
| [vise-armor](vise-armor) (Armor Pierce) | Luau script | Part of a bullet's damage gets through a vest; solid shotgun blasts knock people down |
| [vise-lethal](vise-lethal) | plugin, **by [weedude12](https://github.com/weedude12/vise-lethal)** | Overall damage: your bullets and the bullets that hit you |

## How they fit together

- vise-caliber sets how the guns compare with each other. vise-lethal scales all of them. The game multiplies both.
- vise-armor uses vise-caliber's damage values (the `AMMO` table). If you change a caliber there, change it here too.
- vise-armor's `blast_blow = 36` is 2400 J x 0.006 x `your_bullets` 2.5. If you change `your_bullets`, scale it with it.
- vise-gunstats does not touch damage. Each mod also works without the others.

## Armor Pierce

The vest still wears down. The person also takes a share of what the vest lost: the part of the bullet that goes through a
soft vest, plus the blow of the energy it stops.

| Ammunition | Gets through |
|---|---|
| .22, .380, .38, 9 mm, .45, .357 | 9 to 18% |
| .44 Magnum, 5.7 mm, .50 AE | 25 to 29% |
| 5.56, 7.62x39 | 85 to 89% |
| .308, 6.5 Creedmoor | 94% |
| .338, .50 BMG | 100% |
| 12 gauge | up to 36 health per blast, and a solid blast knocks them down |

These numbers are estimates, not measurements. Every vest counts as soft armor, and only the player's guns are covered.
Settings are at the top of `armor_pierce.luau`.

## Install

1. Have VISE installed.
2. Build the three plugins (below). Copy each `.asi` and its `.ini` into the `plugins` folder beside `vodka.exe`.
3. Copy `vise-armor/armor_pierce.luau` into the `scripts` folder beside `vodka.exe`.
4. Start the game. `vise.log` has lines starting with `caliber:`, `gunstats:`, `lethal:` and `armor pierce:`.

To remove a mod, close the game and delete its `.asi` or `.luau`.

## Build

Visual Studio 2022 with C++ and CMake 3.24 or newer. Put a VISE checkout in `VISE` inside this folder, then for each of
`vise-caliber`, `vise-gunstats` and `vise-lethal`:

```
cmake -S vise-caliber -B vise-caliber/build -G "Visual Studio 17 2022" -A x64
cmake --build vise-caliber/build --config Release
ctest --test-dir vise-caliber/build -C Release
```

The plugin is in `build/modules/Release`. vise-lethal has no tests. For vise-armor, run `vise-mod-test vise-armor` with the
offline runner from VISE's Developer SDK.

## Status

- Used in game: vise-caliber's damage, vise-gunstats, vise-lethal, and Armor Pierce 0.2.0 (vests, pass-through, knockdown).
- Not yet confirmed in game: the 36-health shotgun blow new in Armor Pierce 0.2.1.
- Shotguns are not in vise-caliber yet. They keep the game's own damage.

## Credits and license

MIT, see [LICENSE](LICENSE) and the license in each folder. vise-lethal is by weedude12, version 1.0.0; the only change here
is three values in its ini (`your_bullets` 2.5, `enemy_bullets` 2, `one_shot_you` 0; the original has 1000, 1000 and 0.5).
Built on VISE by letilav0.
