Scriptname UFGN_Bridge Hidden

; Compatibility entry for already queued calls from older native versions.
Function FireOnce(Weapon gun, Actor shooter, Ammo round, Int token) Global
    If UFGN_API.AuthorizeShot(token)
        gun.Fire(shooter, round)
    EndIf
    UFGN_API.FinishShot(token)
EndFunction

; The native callback completes this transaction after the script returns.
; Keep authorization immediately before the original engine Weapon.Fire call.
Function FireOnceOptimized(Weapon gun, Actor shooter, Ammo round, Int token) Global
    If UFGN_API.AuthorizeShot(token)
        gun.Fire(shooter, round)
    EndIf
EndFunction
