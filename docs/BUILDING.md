# Building

Needs Windows, Visual Studio 2022 with the C++ workload, CMake 3.24 or newer, and Ninja. The project uses C++23.

## Dependencies

Put these in a folder named `external` next to `source`, or pass another folder with `-DTOOLS=<folder>`:

| Folder | Content |
|---|---|
| `external/CommonLibSSE-NG-ng` | [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) 9.0.1, source |
| `external/minhook` | [MinHook](https://github.com/TsudaKageyu/minhook), source |
| `external/hde64` | also the MinHook source: CommonLibSSE-NG reads its `src/hde` folder |
| `external/rapidcsv-8.84` | [rapidcsv](https://github.com/d99kris/rapidcsv) 8.84, source |
| `external/install` | install prefix with spdlog 1.14.1 and DirectXTK (July 2025), so that `find_package(spdlog)` and `find_package(directxtk)` work |

To fill `external/install`, configure spdlog and DirectXTK with `-DCMAKE_INSTALL_PREFIX=<repository>/external/install` and run
their `install` targets. Use the same static or dynamic runtime setting for all of them.

## DLLs and tests

From an x64 Native Tools prompt:

```bat
cmake -S source/project -B build/1170 -G Ninja -DCMAKE_BUILD_TYPE=Release -DHAZE_RUNTIME=1170 -DCMAKE_CXX_FLAGS=/bigobj
cmake --build build/1170 --parallel
ctest --test-dir build/1170 --output-on-failure
```

`HAZE_RUNTIME` is `1170`, `1597` or `17104`; use one build folder for each. Results: `UFGNative.dll`, `HazeSmoothCamCrosshair.dll`.

`HAZE_TEST_DIAG` adds diagnostic logs. Leave it off in anything you publish.

## Gun pack checker only

```bat
cmake --build build/1170 --target HazePackCheck
build\1170\HazePackCheck.exe examples\gun_pack\HazePack_Example.txt
```

Or without CMake and without any dependency, from the same prompt:

```bat
cl /std:c++latest /EHsc /utf-8 /bigobj source\project\pack_check\pack_check.cpp /Fe:HazePackCheck.exe
```

## Papyrus

Compile the `papyrus` scripts with the Creation Kit compiler. They need the script sources of the game, SKSE, SkyUI and MCM Helper;
`marksmanship_ssl` also needs those of Static Skill Leveling and its requirements.

`source/ssl` holds the source of `HazeSSLNative.dll`. It uses the same CommonLibSSE-NG, but this repository has no CMake target for it.
The modified Static Skill Leveling script and menu are not included, because they are based on that mod's own files.
