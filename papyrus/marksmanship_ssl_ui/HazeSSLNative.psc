Scriptname HazeSSLNative Hidden Native

; Query-only SKSE helper. Native implementation supports Skyrim 1.6.1170.
Int Function GetInterfaceVersion() Global Native

; Returns the engine's current cached rank threshold, or -1 when unavailable.
; Valid actor values are the 18 vanilla skills (6 through 23).
Float Function GetCachedSkillThreshold(Int actorValue) Global Native

; Conservative check of owned EP22 entries: only finite, non-negative,
; fixed MultiplyValue entries are accepted. This does not modify any perk.
Bool Function IsRankStagingSafe() Global Native

; Interface2: explicit asynchronous preparation. Existing getters stay read-only.
; Request returns acceptance, not completion; callers must query readiness.
Bool Function RequestSkillDataPreparation() Global Native
Bool Function IsSkillDataReady() Global Native
; 0 unready, 1 queued, 2 ready, -1 unsupported, -2 invariant failure.
Int Function GetSkillDataPreparationStatus() Global Native

; Interface3: the player's 18 base skills (actor values 6..23)
; as "GetBaseActorValue as Int", in one call. Empty when unavailable.
Int[] Function GetPlayerBaseSkills() Global Native
