Scriptname HazeMarksmanshipSSL extends SKI_QuestBase

; Optional SSL participant. The central SSL quest owns all shared-point
; accounting. This bridge validates and applies only custom Marksmanship.
; Existing variable types are retained for saved-game compatibility.
Bool Busy = False
Bool MenuReserved = False
Int AllocationLevel = -1
Int IncreasesThisLevel = 0
Int SnapshotLevel = 0
Int SnapshotLimit = 0
Int SnapshotCap = 0
Int SnapshotBudget = 0
Int[] SnapshotSkills
; Token and award journal survive reload while the central transaction is pending.
Int SnapshotToken = -1
Int SnapshotIncreases = 0
Int SnapshotAllocationLevel = -1
Int PreparedCount = -1
Int AwardToken = -1
Int AwardCount = 0
Bool SnapshotReady = False
StaticSkillLevelingQuestScript SSL
GlobalVariable SkillLevel
GlobalVariable SkillRatio

Event OnInit()
    OnGameReload()
EndEvent

Function OnGameReload()
    Busy = False
    SSL = Game.GetFormFromFile(3454, "StaticSkillLeveling.esp") as StaticSkillLevelingQuestScript
    SkillLevel = Game.GetFormFromFile(2048, "Haze_Arsenal_Marksmanship.esp") as GlobalVariable
    SkillRatio = Game.GetFormFromFile(2049, "Haze_Arsenal_Marksmanship.esp") as GlobalVariable
    GlobalVariable useXP = Game.GetFormFromFile(2052, "Haze_Arsenal_Marksmanship.esp") as GlobalVariable
    If useXP
        useXP.SetValue(0.0)
    EndIf
    ; A saved pending transaction may already have written the custom target.
    ; Keep its snapshot and stamp so recovery cannot award the same count twice.
    ; Do not synchronously query the controller during initialization/reload.
    ; Its OnGameReload may already be awaiting CompleteUI on this instance.
    ; The two separate Papyrus stacks would then wait on each other forever.
    ; Preserve the participant journal here. The controller owns its lifetime:
    ; CompleteUI clears an abandoned session, while pending final intent keeps
    ; the snapshot and award stamp until readback finishes. A fresh instance
    ; already has the same unreserved defaults without calling the controller.
    RegisterForModEvent("HazeSSLAllocate", "OnAllocate")
    RegisterForModEvent("HazeSSLStatus", "OnStatus")
EndFunction

Function RefreshLevel()
    Int current = Game.GetPlayer().GetLevel()
    If AllocationLevel != current
        AllocationLevel = current
        IncreasesThisLevel = 0
    EndIf
EndFunction

Int Function Limit()
    Int progression = SSL.GetClosestProgressionLevel()
    If progression > 0
        Return progression % 1000
    EndIf
    Return SSL.SkillLevelupsPerLevel.GetValueInt()
EndFunction

Int Function Cap()
    ; Use this environment's ranged-skill cap curve, never its current level.
    Int result = Experience.GetSkillCap(8) as Int
    If result > 100
        result = 100
    EndIf
    If result < 5
        result = 5
    EndIf
    Return result
EndFunction

Int Function Cost(Int level)
    If level < 25
        Return SSL.SkillPointCost0.GetValueInt()
    ElseIf level < 50
        Return SSL.SkillPointCost25.GetValueInt()
    ElseIf level < 75
        Return SSL.SkillPointCost50.GetValueInt()
    EndIf
    Return SSL.SkillPointCost75.GetValueInt()
EndFunction

Int Function AllocationCost(Int level, Int count, Int[] prices)
    Int total = 0
    Int remaining = count
    While remaining > 0
        Int band = 3
        Int boundary = level + remaining
        If level < 25
            band = 0
            boundary = 25
        ElseIf level < 50
            band = 1
            boundary = 50
        ElseIf level < 75
            band = 2
            boundary = 75
        EndIf
        Int span = boundary - level
        If span > remaining
            span = remaining
        EndIf
        If prices[band] < 0
            Return -1
        EndIf
        total += span * prices[band]
        level += span
        remaining -= span
    EndWhile
    Return total
EndFunction

Bool Function Available()
    Return SSL && SkillLevel && SkillRatio && !Busy
EndFunction

Function Award(Int count)
    ; Direct custom globals: no vanilla Marksman change and no player XP loop
    ; when spending points already earned from an Experience player level-up.
    If count > 0
        SkillLevel.SetValue(SkillLevel.GetValueInt() + count)
        SkillRatio.SetValue(0.0)
        IncreasesThisLevel += count
        CustomSkills.ShowSkillIncreaseMessage("HazeMarksmanship", SkillLevel.GetValueInt())
    EndIf
EndFunction

Function OnStatus(String eventName, String strArg, Float numArg, Form sender)
    If !Available()
        Return
    EndIf
    ; Hold the participant lock while choosing the status snapshot. A menu
    ; cannot reserve custom allocation between this check and RefreshLevel.
    Busy = True
    Bool pending = MenuReserved || SSL.HasPendingHazeTransaction()
    If !pending
        RefreshLevel()
    EndIf
    Int shownCap = Cap()
    Int shownLimit = Limit()
    If pending && SnapshotReady
        shownCap = SnapshotCap
        shownLimit = SnapshotLimit + SnapshotIncreases
    EndIf
    String status = "사격술 " + SkillLevel.GetValueInt() + "/" + shownCap + "\nSSL 잔여 포인트: " + SSL.SSL_PointsLeftAfterLvlUp.GetValueInt() + "\n다음 1레벨 비용: " + Cost(SkillLevel.GetValueInt()) + "\n이번 레벨 배분: " + IncreasesThisLevel + "/" + shownLimit
    If pending
        status += "\nSSL 배분 확인 중: 현재 기록은 변경하지 않았습니다."
    EndIf
    Busy = False
    Debug.MessageBox(status)
EndFunction

Function OnAllocate(String eventName, String strArg, Float numArg, Form sender)
    If !Available()
        LogFailure("MCM allocation unavailable: missing SSL/custom globals or bridge busy")
        Debug.Notification("레벨업 배분을 마친 뒤 다시 시도해 주세요.")
        Return
    EndIf
    If MenuReserved || SSL.HasPendingHazeTransaction() || UI.IsMenuOpen("LevelUp Menu")
        LogFailure("MCM allocation blocked while the central SSL session is active")
        Debug.Notification("레벨업 배분을 마친 뒤 다시 시도해 주세요.")
        Return
    EndIf
    Busy = True
    RefreshLevel()
    Int level = SkillLevel.GetValueInt()
    Int price = Cost(level)
    Int points = SSL.SSL_PointsLeftAfterLvlUp.GetValueInt()
    If level >= Cap() || IncreasesThisLevel >= Limit()
        Debug.Notification("이번 레벨의 사격술 배분 상한입니다.")
    ElseIf price < 0 || points < price
        Debug.Notification("SSL 포인트가 부족합니다.")
    Else
        SSL.SSL_PointsLeftAfterLvlUp.SetValue(points - price)
        Award(1)
        Debug.Notification("사격술 " + SkillLevel.GetValueInt() + " · SSL 잔여 " + SSL.SSL_PointsLeftAfterLvlUp.GetValueInt())
    EndIf
    Busy = False
EndFunction

Bool Function ReserveUI(Int token)
    If token <= 0
        LogFailure("ReserveUI rejected a non-positive token")
        Return False
    EndIf
    If !Available()
        LogFailure("ReserveUI unavailable: missing SSL/custom globals or bridge busy")
        Return False
    EndIf
    If MenuReserved
        If SnapshotToken == token
            Return True
        EndIf
        LogFailure("ReserveUI rejected another active token")
        Return False
    EndIf
    If AwardToken == token
        LogFailure("ReserveUI rejected an already awarded token")
        Return False
    EndIf
    SnapshotToken = token
    MenuReserved = True
    SnapshotReady = False
    PreparedCount = -1
    Return True
EndFunction

Int[] Function BeginUI(Int budget)
    Int[] result = new Int[4]
    If !Available()
        LogFailure("BeginUI unavailable: custom row stays disabled")
        ; Never discard a prepared journal if another callback is still applying.
        If !SnapshotReady && !Busy
            MenuReserved = False
            SnapshotToken = -1
        EndIf
        Return result
    EndIf
    If !MenuReserved || SnapshotToken <= 0
        LogFailure("BeginUI requires ReserveUI for the current token")
        Return result
    EndIf
    If PreparedCount >= 0
        LogFailure("BeginUI cannot replace a prepared snapshot")
        Return result
    EndIf
    Busy = True
    RefreshLevel()
    SnapshotBudget = budget
    SnapshotLevel = SkillLevel.GetValueInt()
    SnapshotCap = Cap()
    SnapshotIncreases = IncreasesThisLevel
    SnapshotAllocationLevel = AllocationLevel
    SnapshotLimit = Limit() - SnapshotIncreases
    If SnapshotLimit < 0
        SnapshotLimit = 0
    EndIf
    ; SnapshotSkills retains its original saved type; vanilla snapshots and
    ; prices now belong exclusively to the central SSL transaction.
    SnapshotReady = True
    result[0] = SnapshotLevel
    result[1] = SnapshotCap
    result[2] = SnapshotLimit
    result[3] = 1
    Busy = False
    Return result
EndFunction

Bool Function ValidateUI(Int token, Int count)
    If !Available()
        LogFailure("ValidateUI unavailable: missing SSL/custom globals or bridge busy")
        Return False
    EndIf
    If !MenuReserved || !SnapshotReady || token != SnapshotToken
        LogFailure("ValidateUI rejected a missing or stale reservation")
        Return False
    EndIf
    If count < 0 || count > SnapshotLimit || SnapshotLevel < 0
        LogFailure("ValidateUI rejected a count outside the snapshot limit")
        Return False
    EndIf
    If count > 0 && SnapshotLevel + count > SnapshotCap
        LogFailure("ValidateUI rejected a custom skill cap violation")
        Return False
    EndIf
    If PreparedCount >= 0 && PreparedCount != count
        LogFailure("ValidateUI rejected a changed prepared count")
        Return False
    EndIf
    If SkillLevel.GetValueInt() != SnapshotLevel || IncreasesThisLevel != SnapshotIncreases || AllocationLevel != SnapshotAllocationLevel
        LogFailure("ValidateUI rejected custom state changed since the snapshot")
        Return False
    EndIf
    PreparedCount = count
    Return True
EndFunction

Bool Function ApplyUIAward(Int token, Int count)
    If !Available()
        LogFailure("ApplyUIAward unavailable: missing SSL/custom globals or bridge busy")
        Return False
    EndIf
    If !MenuReserved || !SnapshotReady || token != SnapshotToken || PreparedCount != count
        LogFailure("ApplyUIAward rejected an unprepared or stale token/count")
        Return False
    EndIf
    If count < 0 || count > SnapshotLimit || (count > 0 && SnapshotLevel + count > SnapshotCap)
        LogFailure("ApplyUIAward rejected a count outside the prepared cap/limit")
        Return False
    EndIf
    Int target = SnapshotLevel + count
    Int increasesTarget = SnapshotIncreases + count
    Int current = SkillLevel.GetValueInt()
    StaticSkillLevelingQuestScript.LogInfo("HazeSSL V3 custom readback token=" + token + " before=" + SnapshotLevel + " count=" + count + " target=" + target + " actual=" + current)
    If current != SnapshotLevel && current != target
        LogFailure("ApplyUIAward rejected custom level drift; transaction remains pending")
        Return False
    EndIf
    If IncreasesThisLevel != SnapshotIncreases && IncreasesThisLevel != increasesTarget
        LogFailure("ApplyUIAward rejected allocation-counter drift; transaction remains pending")
        Return False
    EndIf
    If AllocationLevel != SnapshotAllocationLevel
        LogFailure("ApplyUIAward rejected allocation-level drift; transaction remains pending")
        Return False
    EndIf
    If AwardToken == token
        If AwardCount == count && current == target && IncreasesThisLevel == increasesTarget
            Return True
        EndIf
        LogFailure("ApplyUIAward found an inconsistent existing award stamp")
        Return False
    EndIf
    Busy = True
    ; Absolute targets let a reload resume after either of these writes. Never
    ; add count to a global that may already contain this transaction's award.
    If current != target
        SkillLevel.SetValue(target)
    EndIf
    If SkillLevel.GetValueInt() != target
        Busy = False
        LogFailure("ApplyUIAward custom target readback failed; no award stamp committed")
        Return False
    EndIf
    If count > 0
        SkillRatio.SetValue(0.0)
    EndIf
    IncreasesThisLevel = increasesTarget
    ; Commit the token last, after the count and all authoritative writes.
    AwardCount = count
    AwardToken = token
    Busy = False
    StaticSkillLevelingQuestScript.LogInfo("HazeSSL V3 custom applied token=" + token + " actual=" + SkillLevel.GetValueInt() + " increases=" + IncreasesThisLevel)
    ; Cosmetic native notification follows the stamp. Failure to show it does
    ; not invalidate or repeat the committed custom value and counter.
    If count > 0
        CustomSkills.ShowSkillIncreaseMessage("HazeMarksmanship", target)
    EndIf
    Return True
EndFunction

Function CompleteUI(Int token)
    If token != SnapshotToken
        LogFailure("CompleteUI ignored a stale token")
        Return
    EndIf
    MenuReserved = False
    SnapshotReady = False
    PreparedCount = -1
    SnapshotToken = -1
EndFunction

Bool Function CommitUI(String[] diffs, Int remaining)
    ; Retain the old signature for callers compiled against earlier packages.
    ; It cannot debit points or bypass the central tokenized transaction.
    LogFailure("Legacy CommitUI ignored: the central SSL quest owns shared points")
    Return False
EndFunction

Function ReleaseUI()
    ; Legacy release cannot abandon an accepted allocation or open MCM spending
    ; while the central transaction is still pending.
    If SSL
        If SSL.HasPendingHazeTransaction()
            LogFailure("Legacy ReleaseUI ignored while the central session is active")
            Return
        EndIf
    EndIf
    MenuReserved = False
    SnapshotReady = False
    PreparedCount = -1
    SnapshotToken = -1
EndFunction

Function LogFailure(String reason)
    Debug.Trace("[HazeMarksmanshipSSL] " + reason, 1)
EndFunction
