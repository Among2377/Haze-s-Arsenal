# Adding guns with a gun pack

A gun pack is a normal plugin (ESP/ESL) with your weapon records plus one text file. Haze's DLL reads the text file when the game
loads and gives your weapons its firing, reloading, aiming, HUD, perk and merchant systems. You do not need to write code.

[한국어](GUN_PACKS_KO.md) · [All records](GUN_PACK_RECORDS.md) · [Form IDs](FORMS.md)

## The idea: every gun has a base

A pack gun names one core gun as its **base**. Values you do not describe (timing, sounds, recoil, distance falloff) come from the
base. A weapon record and one `GUN` line are enough to register a gun; you then add records for what differs.

**Animations are the exception in version 1.2.1.** The Open Animation Replacer sets of the core guns are tied to those guns, so an
added gun does not get the reload, aiming and holding animations of its base. Your pack needs its own sets for the weapon (step 3).
The same is true for a gun changed with `REPLACE`.

The muzzle position, the first-person sight line and the resting pose are not taken from the base either. If your gun keeps the base
gun's model, copy the ready-made lines from [BASE_GUN_DATA.md](BASE_GUN_DATA.md).

## 1. Make the plugin

1. In xEdit or the Creation Kit, make a plugin with `Haze_Arsenal.esp` as a master.
2. Copy the weapon record of the base gun into it **as a new record**, and copy its first-person `STAT` (the `WNAM` field) too if you
   use another model.
3. Change the editor ID, name, damage, weight and model. Keep the crossbow weapon type (another type is
   refused) and the keywords copied from the base: perks, ammunition checks and shared animation sets read them.

Some core models contain sights and other parts that Haze hides on the core gun until they are installed. On an added gun these parts
always show; use a model without them if you do not want them.

Use your own model or one you have permission for. To reuse a core model, point at its path; do not copy the file into your mod.

## 2. Write the text file

Save it as UTF-8: `Data/SKSE/Plugins/HazeArsenal/Guns/<your pack>.txt`

```text
PACK|haze-gun-pack/v1|My Pack
GUN|MyPack.esp|0x800|0x1000|assault|0|automatic|30|1.0|0|My Rifle
SHOP|MyPack.esp|0x800|4000|1|0
```

Fields of `GUN`:

| Field | Meaning |
|---|---|
| plugin, form | Your weapon. The form ID is local (without the load order prefix) |
| base | Form ID of a core gun, see [FORMS.md](FORMS.md). The akimbo gun cannot be a base |
| perk class | `assault` `smg` `pistol` `dmr` `sniper` `shotgun`: which Marksmanship perks apply |
| ammo | `0` assault, `1` SMG, `2` pistol, `3` DMR, `4` sniper, `5` shotgun |
| mode | `automatic` `semi` `bolt` `lever` |
| capacity | Rounds in the magazine, 1 to 500 |
| rate | Fire rate as a multiple of 600 rounds per minute |
| semi interval | Seconds between shots in `semi` mode; 0 uses the rate |
| name | Name on the HUD, 1 to 100 characters |

Damage comes from the weapon record, not from this file.

## 3. Add what your gun needs

| You want | Records |
|---|---|
| Different recoil, spread, zoom, projectile speed | `STAT` |
| Sale by the Haze merchant, tier, price | `SHOP` |
| The base gun's parts and upgrades (same attachment points only). | `MODS` |
| Your own upgrade targets per tier | `TIER` |
| Damage falloff over distance | `FALLOFF` |
| Reload and bolt timing of your own animations | `TIME`, `CLIP`, `CHAMBER` |
| Muzzle flash position (without it the flash is not at the muzzle) | `MUZZLE` |
| Your own fire and reload sounds | `SOUND`, `CUE` |
| Shotgun pellets and shell loading | `SHOTGUN`, `FEED` |
| Sight line for aiming down sights | `SIGHTLINE`, `SIGHTEYE` |
| A falling magazine | `VISUAL`, `MAGAZINE`, `MAGPIECE` |
| Selectable parts with their own models | `MODSTYLE`, `MODSLOT`, `MODLOOK` and the other `MOD...` records |
| Moving bolt, slide or trigger | a part motion file |

`REPLACE` gives a core gun a new model instead of adding a gun. Your plugin must then hold the winning override of that weapon.

Animations are Open Animation Replacer sets of your own, for first and third person, with an `IsEquipped` condition on your weapon
form. Use animations you made or have permission for.

Without a `CHAMBER` line a pack gun always plays the full reload. For the shorter reload with a round in the chamber, add `CHAMBER` and
the two `CLIP` lines, and a set for each clip.

## 4. Check it

Build the checker once ([BUILDING.md](BUILDING.md)) and run it on your file:

```text
HazePackCheck MyPack.txt
```

It uses the same parser as the game and prints each rejected line with the reason. It cannot see your plugin, so also look in
`Documents/My Games/Skyrim Special Edition/SKSE/UFGNative.log` after loading the game:

- `Gun pack '...'`: the file was read, with the number of guns and rejected lines.
- `Gun pack rejected`: a line is wrong.
- `Gun pack refused`: the line is fine but the weapon was not accepted, for example because its weapon type differs from the base.

## Rules

- `PACK` must be the first record. Records about a gun come after its `GUN` or `REPLACE` line.
- A wrong line is skipped alone. A wrong `PACK` line rejects the file.
- Unknown record types are ignored, so a pack made for a newer Haze still loads its known records on an older one.
- Lines starting with `#` are comments.
- At most 64 added guns can be registered in one game, from all packs together.
- Do not change the form ID of a published gun: saves refer to it.

## Example

[HazePack_Example.txt](../examples/gun_pack/HazePack_Example.txt) has two guns on core bases. It needs a plugin
`HazePack_Example.esp` with weapons `0x800` and `0x801`, which you make as in step 1.
