# Making patches

Ship a patch as its own mod that overrides Haze's Arsenal. Do not include original files your patch does not change.

## Balance

| Value | Where |
|---|---|
| Damage, weight, critical damage | Weapon record in a patch plugin |
| Capacity, fire rate, timing, shop price, ammunition price | `Data/SKSE/Plugins/HazeGunTable.txt` ([source](../source/project/ads_settings/SKSE/Plugins/HazeGunTable.txt)) |
| Recoil, spread, projectile speed, movement speed | `UFGGunTuning.txt` ([source](../source/project/ads_settings/SKSE/Plugins/UFGGunTuning.txt)) |
| Aiming down sights | `HazeADS.ini` ([source](../source/project/ads_settings/SKSE/Plugins/HazeADS.ini)) |
| Perk values | `HazePerkValues.txt` ([source](../source/project/ads_settings/SKSE/Plugins/HazePerkValues.txt)) |
| Parts and upgrade targets | `HazeWeaponMods.txt` ([source](../source/project/weapon_mods/output/HazeWeaponMods.txt)) |

The text tables are read once when the game loads. In `HazeGunTable.txt` and `HazePerkValues.txt`, a missing or wrong line keeps the
value built into the DLL. Each table explains its columns at the top.

When you override a weapon record, keep all Haze keywords. The game log warns about missing ones
(`Weapon registry: original ... keywords`), which usually means the patch was made from an older version.

## Text and translation

- Messages of the DLL: `Data/SKSE/Plugins/HazeText.txt`, one `original<TAB>translation` per line. Keys are the Korean texts in
  [HazeText_ko.txt](../localization/HazeText_ko.txt); the English texts are in [HazeText_en.json](../localization/HazeText_en.json).
- MCM: `Data/MCM/Config/Haze_Arsenal/config.json`. Page names are also used by the MCM script, so translate the script's page list the
  same way. Change only display text, never `id` values.
- HUD pages: `Data/PrismaUI/views`.
- Item, perk and spell names, dialogue subtitles: plugin records.

## MCM defaults

Put your changed copy of `settings.ini` at `Data/MCM/Config/Haze_Arsenal/settings.ini`. All keys: [SETTINGS.md](SETTINGS.md).
Never ship `Data/MCM/Settings/Haze_Arsenal.ini`: it is the player's own file.

## Adding a weapon by keyword only

A weapon that behaves exactly like a core gun needs no text file. Give it the keyword `HazeGun_Managed` (`003400`) and exactly one
`HazeBase_...` keyword of the core gun, with the same weapon type. In version 1.2.1 it still needs its own animation sets, as
described in [GUN_PACKS.md](GUN_PACKS.md). It also has no muzzle
position or first-person sight line, so a gun pack is the better choice for most guns.
