# Haze's Arsenal

Source code and modding documentation of **Haze's Arsenal**, a modern firearms mod for Skyrim Special Edition / Anniversary Edition.
This repository matches version **1.2.1**. [한국어 안내](README_KO.md)

The mod itself (plugins, models, textures, sounds, animations, installer) is on [Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/197797). This repository has no game assets and
is not an installable mod.

## Adding your own gun

**Start with [docs/GUN_PACKS.md](docs/GUN_PACKS.md).** It explains step by step how to add a gun with a plugin and one text file, without
writing code. Use the other files along the way:

1. [Example pack](examples/gun_pack/HazePack_Example.txt): a small pack file to copy and edit.
2. [docs/FORMS.md](docs/FORMS.md): form ID of the core gun you use as the base.
3. [docs/BASE_GUN_DATA.md](docs/BASE_GUN_DATA.md): muzzle position and sight line of each core gun, ready to copy if your gun keeps that
   gun's model. With your own model, measure your own values.
4. [docs/GUN_PACK_RECORDS.md](docs/GUN_PACK_RECORDS.md): every line a pack file can have.

## I want to...

| Goal | Read |
|---|---|
| Add my own gun without writing code | [docs/GUN_PACKS.md](docs/GUN_PACKS.md) and the [example pack](examples/gun_pack/HazePack_Example.txt) |
| Copy the muzzle and sight data of a core gun | [docs/BASE_GUN_DATA.md](docs/BASE_GUN_DATA.md) |
| Look up a record of the gun pack format | [docs/GUN_PACK_RECORDS.md](docs/GUN_PACK_RECORDS.md) |
| Make a balance, translation or compatibility patch | [docs/PATCHING.md](docs/PATCHING.md) |
| Find form IDs, keywords and globals | [docs/FORMS.md](docs/FORMS.md) |
| Find MCM settings and defaults | [docs/SETTINGS.md](docs/SETTINGS.md) |
| Call Haze from Papyrus or another SKSE plugin | [docs/SCRIPTING.md](docs/SCRIPTING.md) |
| Build the DLLs | [docs/BUILDING.md](docs/BUILDING.md) |

## Layout

| Folder | Content |
|---|---|
| `source/native` | `UFGNative.dll`: firing, reloading, aiming, modification, merchants, gun packs. Tests in `tests` |
| `source/marksmanship` | Marksmanship skill tree logic (compiled into `UFGNative.dll`) |
| `source/smoothcam` | `HazeSmoothCamCrosshair.dll`: optional SmoothCam integration |
| `source/ssl` | `HazeSSLNative.dll`: optional Static Skill Leveling integration |
| `source/shared` | Headers shared by the DLLs |
| `source/project` | CMake project, value tables used by the tests, gun pack checker |
| `papyrus`, `mcm`, `ui`, `config`, `localization` | Scripts, MCM Helper files, HUD pages, INI files, text tables |
| `licenses` | Licences of third-party code |

UI and MCM source text is Korean; `localization` holds the English text. Some file and function names start with `UFG`, the mod's
earlier internal name.

## Supported game versions

1.6.1170. Builds for 1.5.97 and 1.7.104 are experimental. 1.6.640 and VR are not supported.

## Licence

- Code written for this mod (C++, Papyrus, UI, build files): [MIT](LICENSE).
- Third-party code keeps its own licence: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The compiled DLLs link CommonLibSSE-NG
  (GPL-3.0-or-later), so **a distributed DLL is covered by the GPL** and must come with its source.
- The modified `wheeler.dll` of the optional Perfected Wheeler module is GPL-3.0-only and not part of this repository:
  [source download](https://github.com/Among2377/Haze-s-Arsenal/releases/tag/wheeler-compat-1.3.9-source).
- Plugins and assets of the Nexus release are not in this repository. You may make and publish patches and add-ons for them;
  you may not re-upload the originals. See [ASSET_PERMISSIONS.md](ASSET_PERMISSIONS.md).
