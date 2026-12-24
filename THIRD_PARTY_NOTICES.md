# Third-party notices

## Headers included in this repository

| File | Origin | Terms |
|---|---|---|
| `source/native/src/CIF/ModAPI.h` | Core Impact Framework | GPL-3.0 with a modding exception: [LICENSE](source/native/src/CIF/LICENSE), [EXCEPTIONS](source/native/src/CIF/EXCEPTIONS) |
| `source/native/src/thirdparty/QuickLootAPI.h` | [QuickLoot IE](https://github.com/MissCorruption/QuickLootIE) | MIT (stated in the header) |
| `source/native/src/MagelightUI_API.h` | [Magelight UI](https://github.com/Severause/MagelightUI), Severause | [MIT](licenses/MagelightUI_API.txt) |
| `source/marksmanship/references/CustomSkills` | Custom Skills Framework, Parapets | [MIT](licenses/CustomSkillsFramework.txt) |
| `PrismaUI_API.h` | Prisma UI | Header offered by its authors for copying into other projects (stated in the header) |
| `SmoothCamAPI.h` | SmoothCam | Header offered by its author for copying into other projects (stated in the header) |
| `TrueDirectionalMovementAPI.h` | True Directional Movement | Header offered by its author for copying into other projects (stated in the header) |

These files are not covered by the MIT licence of this repository.

## Modified Wheeler DLL in the Nexus release (source provided separately)

The optional Perfected Wheeler compatibility module of the Nexus release contains a modified `wheeler.dll`. It is not built from this
repository and is not covered by its MIT licence.

- Based on [Wheeler Refined / Perfected Wheeler](https://github.com/ApocryphaRealm/Wheeler-Refined) 1.3.9 by ApocryphaRealm, GPL-3.0-only,
  which is based on [Wheeler](https://github.com/D7ry/wheeler) by D7ry, BSD-3-Clause.
- Corresponding source, build steps and changes: [Wheeler compatibility source](https://github.com/Among2377/Haze-s-Arsenal/releases/tag/wheeler-compat-1.3.9-source)

| Game version | Shipped `wheeler.dll` (SHA-256) | Source archive |
|---|---|---|
| 1.6.1170 | `25d788b8f8b0e8f37e66ea121db17f45befb6e67dd734a9af26d447bcfe69405` | `PerfectedWheeler-1.3.9-Haze_Source_1.6.1170.zip` |
| 1.5.97 | `0c11bb1738d0556a259da8b3dcadee8dd7baca8cca06e38a4dd016b8fd3a06e1` | `PerfectedWheeler-1.3.9-Haze_Source_1.5.97.zip` |

## Libraries needed to build (not included)

| Library | Licence |
|---|---|
| [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) 9.0.1 | [GPL-3.0-or-later](licenses/CommonLibSSE-NG.txt); parts from the original [MIT](licenses/CommonLibSSE-NG_original-CommonLibSSE-MIT.txt) CommonLibSSE |
| [MinHook](https://github.com/TsudaKageyu/minhook) with hde64 | [BSD-2-Clause](licenses/MinHook.txt) |
| [spdlog](https://github.com/gabime/spdlog) 1.14.1 | [MIT](licenses/spdlog.txt) |
| [rapidcsv](https://github.com/d99kris/rapidcsv) 8.84 | [BSD-3-Clause](licenses/rapidcsv.txt) |
| [DirectXTK](https://github.com/microsoft/DirectXTK) July 2025 | [MIT](licenses/DirectXTK.txt) |

Because CommonLibSSE-NG is linked into the DLLs, a DLL built from this source may only be distributed under the terms of the GPL,
together with its corresponding source.
