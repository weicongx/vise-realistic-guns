# vise-realistic-guns

Five [VISE](https://github.com/letilav0/VISE) mods for GTA VI (game build 1.0.2.1, single player) that work together to make
guns behave more like their real-life counterparts. Used with VODKA 0.9.2 and VISE 0.9.10.

| Folder | Type | What it does |
|---|---|---|
| [vise-caliber](vise-caliber) | plugin | Damage of each gun follows its caliber's muzzle energy |
| [vise-gunstats](vise-gunstats) | plugin | Accuracy, shotgun pellet spread and range, burst fire |
| [vise-armor](vise-armor) (Armor Pierce) | Luau script | Part of a bullet's damage gets through a vest; solid shotgun blasts knock people down |
| [vise-headshot](vise-headshot) (Headshot Lethal) | Luau script | Headshots always kill; body hits can be fatal, by caliber; arms and legs cost less; wounded people limp and back off |
| [vise-lethal](vise-lethal) | plugin, **by [weedude12](https://github.com/weedude12/vise-lethal)** | Overall damage: your bullets and the bullets that hit you |

## How they fit together

- vise-caliber sets how the guns compare with each other. vise-lethal scales all of them. The game multiplies both.
- vise-armor uses vise-caliber's damage values (the `AMMO` table). If you change a caliber there, change it here too.
- vise-armor's `bullet_scale = 2.5` and `blast_scale = 1.25` are set for `your_bullets` 2.5. If you change `your_bullets`, scale both with it.
- vise-headshot decides who dies of a wound and when. It has its own list of guns and calibers (`CALIBER`).
- vise-headshot makes a shotgun pellet that no vest stops cost three times what the game takes (`pellet`), set for `your_bullets` 2.5 too.
- vise-gunstats only touches damage through how fast shotgun pellets weaken with distance. Each mod also works without the others.

## Armor Pierce

The vest still wears down. The person also takes a share of what the vest lost: the part of the bullet that goes through a
soft vest, plus the blow of the energy it stops.

| Ammunition | Gets through |
|---|---|
| .22, .380, .38, 9 mm, .45, .357 | 9 to 18% |
| .44 Magnum, .50 AE | 25 to 29% |
| 5.7 mm (armor-piercing SS190) | 83% |
| 5.56, 7.62x39 | 86 to 89% |
| .308, 6.5 Creedmoor | 94% |
| .338, .50 BMG | 100% |
| 12 gauge | 4.5 health per pellet the vest stops, about 11 for a close blast: one vest part stops two or three. The other pellets do their own damage. Five or more pellets knock them down for 5 to 9 s; a solid blast (seven or more) keeps half of them down for good, and the next knockdown after one always does |

A part of a vest is used up after about six stopped handgun hits (`handgun_hits`; the game: one). Rifles use it up at once.

These are shares of the damage the vest would otherwise stop. One part of a vest stops about 73 health at most (50 points of
armor, each worth about 1.45 health in the logs); anything above that passes in full. A 5.56 hit then costs about 83 health
instead of 98, a .308 about 134 instead of 142, a 9 mm about 12 to 15 instead of 53. These numbers are estimates, not measurements. Every vest counts as soft armor, and only the player's guns are covered.
Settings are at the top of `armor_pierce.luau`.

## Headshot Lethal

- Any gunshot to the head kills, also when another mod gives people hidden health.
- One chest hit from a .308, 6.5 Creedmoor, .338 or .50 BMG is fatal, vest or not: half die within 4 s, the rest in 10 to 30 s.
- Other chest hits have a chance to be fatal. They go down after 5 to 30 s (rifles) or 10 to 40 s, and die 5 to 20 s later.

| Ammunition | Chance per chest hit |
|---|---|
| .22 | 10% |
| .380, .38 Special, 9 mm, 5.7 mm | 20% |
| 12 gauge | 20% per pellet |
| .45, .357 | 35% |
| .44 Magnum, .50 AE | 50% |
| 5.56, 7.62x39 | 75% |

A neck hit counts as a chest hit. A belly hit has half the chest chance (.308 and up: 50%) and kills in 30 to 90 s. Handgun bullets and pellets that a vest stops
do not count; the 5.7 mm goes through and does. The steps between the handgun calibers follow the odds of death in
[Braga and Cook 2018](https://jamanetwork.com/journals/jamanetworkopen/fullarticle/10.1001/jamanetworkopen.2018.0845); the
starting 10%, the other chances and all times are estimates. 
- An arm or leg hit costs 60% of a body hit. It can open an artery: 15% for a thigh, less further down and for the arms. That kills
  in 40 to 120 s.
- A shotgun pellet that no vest stops costs about 40 health (24 in an arm or leg), so about four to the body kill.
  When a vest catches only part of a blast, the pellets that miss it still cost this much (0.5.2, not tried in game yet).
- Survivors limp and can't sprint. Someone fighting you backs off for 6 to 12 s (65% per hit; always, and twice as long, below 40%
  health), then fights again.

Story characters are left out, except for headshots at the game's own full damage.

## Install

1. Have VISE installed.
2. Build the three plugins (below). Copy each `.asi` and its `.ini` into the `plugins` folder beside `vodka.exe`.
3. Copy `vise-armor/armor_pierce.luau` and `vise-headshot/headshot_lethal.luau` into the `scripts` folder beside `vodka.exe`.
4. Start the game. `vise.log` has lines starting with `caliber:`, `gunstats:`, `lethal:`, `armor pierce:` and `headshot:`.

To remove a mod, close the game and delete its `.asi` or `.luau`.

## Build

Visual Studio 2022 with C++ and CMake 3.24 or newer. Put a VISE checkout in `VISE` inside this folder, then for each of
`vise-caliber`, `vise-gunstats` and `vise-lethal`:

```
cmake -S vise-caliber -B vise-caliber/build -G "Visual Studio 17 2022" -A x64
cmake --build vise-caliber/build --config Release
ctest --test-dir vise-caliber/build -C Release
```

The plugin is in `build/modules/Release`. vise-lethal has no tests. For the scripts, run `vise-mod-test vise-armor --seconds 3600` (or `vise-headshot`) with the
offline runner from VISE's Developer SDK.

## Status

Versions: vise-caliber 1.3.2, vise-gunstats 0.6.0, vise-lethal 1.0.0, Armor Pierce 0.4.11, Headshot Lethal 0.5.2.

Used in game together on 2026-12-25 on VODKA 0.9.2. The logs confirmed headshots, 9 mm and 5.56 hits with and without vests, arm and
leg hits, wounded people backing off, and shotgun blasts with and without vests. The 5.7 mm on vests was not tried in game. The .22
and most handgun chances were not checked one by one. The game draws little or no blood for the first rifle hit on an unbroken
vest, though the damage goes through.

## Credits and license

MIT, see [LICENSE](LICENSE) and the license in each folder. vise-lethal is by weedude12, version 1.0.0; the only change here
is three values in its ini (`your_bullets` 2.5, `enemy_bullets` 2, `one_shot_you` 0; the original has 1000, 1000 and 0.5).
Built on VISE by letilav0.
