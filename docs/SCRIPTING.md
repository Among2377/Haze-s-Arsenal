# Papyrus and SKSE interfaces

Most scripts in [`papyrus`](../papyrus) belong to the mod's own MCM and quests. The calls below are the ones useful to other mods.
There is no promise that they stay the same between versions, so check for them before use.

## Papyrus

```papyrus
; Marksmanship powers. 0: the one matching the equipped gun, 1: Overheat, 2: Curtain Call, 3: Dead Eye
HazeMarksmanshipNative.Activate(1)

; Introduction quest progress
Int stage = Haze_Story.GetStoryStage()
```

To test for a Haze gun, use its keywords instead of names: `HazeClass_Assault`, `HazeClass_SMG`, `HazeClass_Pistol` and so on.
All keywords and globals are in [FORMS.md](FORMS.md).

`UFGN_API` and `UFGN_Bridge` are part of the firing code. Do not call them.

## Mod events

| Event | Direction | Use |
|---|---|---|
| `HazeMarksmanshipMCMAction` | main MCM to Marksmanship MCM | internal |
| `HazePerkResetConfirmationResult`, `HazePerkResetConfirmationFailed` | DLL to MCM | answer of the perk reset window |

## Exports of `UFGNative.dll`

Get them with `GetModuleHandle` and `GetProcAddress` after `kDataLoaded`.

| Export | Result |
|---|---|
| `bool HazeIsThirdPersonAiming(uint32_t weaponFormID)` | the player is aiming this gun down sights in third person |
| `unsigned HazeThirdPersonADSContextWeapon()` | form ID of the gun being aimed, or 0 |
| `float HazeADSZoomFactor(uint32_t weaponFormID)` | current zoom factor, 1 when not aiming |
| `bool HazeForeignCameraOwner()` | another mod controls the camera |
| `uint32_t HazeOriginalWeapons(const RE::TESObjectWEAP** forms, uint32_t* locals, uint32_t capacity)` | core guns in this load order |
| `uint32_t HazeRegisteredWeapons(const RE::TESObjectWEAP** forms, uint32_t* locals, uint32_t capacity)` | guns added by packs and keywords |

The other exports connect Haze's own DLLs.
