Scriptname HazeMarksmanshipSSL extends SKI_QuestBase

; Legacy MCM-only SSL participant for both runtime builds. The central SSL
; Fix3 UI supplies its own participant and overrides this one only on AE.
Bool Busy = False
Bool MenuReserved = False
Int AllocationLevel = -1
Int IncreasesThisLevel = 0
Int SnapshotLevel = 0
Int SnapshotLimit = 0
Int SnapshotCap = 0
Int SnapshotBudget = 0
Int[] SnapshotSkills
StaticSkillLevelingQuestScript SSL
GlobalVariable SkillLevel
GlobalVariable SkillRatio

Event OnInit()
    OnGameReload()
EndEvent

Function OnGameReload()
    Busy = False
    MenuReserved = False
    SSL = Game.GetFormFromFile(3454, "StaticSkillLeveling.esp") as StaticSkillLevelingQuestScript
    SkillLevel = Game.GetFormFromFile(2048, "Haze_Arsenal_Marksmanship.esp") as GlobalVariable
    SkillRatio = Game.GetFormFromFile(2049, "Haze_Arsenal_Marksmanship.esp") as GlobalVariable
    GlobalVariable useXP = Game.GetFormFromFile(2052, "Haze_Arsenal_Marksmanship.esp") as GlobalVariable
    If useXP
        useXP.SetValue(0.0)
    EndIf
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
    ; Original SSL reads element zero before checking an absent/empty array.
    ; No progression rule means the normal global limit, not a fake rank award.
    Int progression = -1
    If SSL && SSL.SkillCostsProgression && SSL.SkillCostsProgression.Length > 0
        progression = SSL.GetClosestProgressionLevel()
    EndIf
    If progression > 0
        Return progression % 1000
    EndIf
    If SSL && SSL.SkillLevelupsPerLevel
        Return SSL.SkillLevelupsPerLevel.GetValueInt()
    EndIf
    Return 0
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
    RefreshLevel()
    Debug.MessageBox("사격술 " + SkillLevel.GetValueInt() + "/" + Cap() + "\nSSL 잔여 포인트: " + SSL.SSL_PointsLeftAfterLvlUp.GetValueInt() + "\n다음 1레벨 비용: " + Cost(SkillLevel.GetValueInt()) + "\n이번 레벨 배분: " + IncreasesThisLevel + "/" + Limit())
EndFunction

Function OnAllocate(String eventName, String strArg, Float numArg, Form sender)
    If !Available() || MenuReserved || UI.IsMenuOpen("LevelUp Menu")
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

Int[] Function BeginUI(Int budget)
    Int[] result = new Int[4]
    If !Available()
        Return result
    EndIf
    RefreshLevel()
    MenuReserved = True
    SnapshotBudget = budget
    SnapshotLevel = SkillLevel.GetValueInt()
    SnapshotCap = Cap()
    SnapshotLimit = Limit() - IncreasesThisLevel
    If SnapshotLimit < 0
        SnapshotLimit = 0
    EndIf
    SnapshotSkills = new Int[18]
    Int i = 0
    Actor player = Game.GetPlayer()
    While i < 18
        SnapshotSkills[i] = player.GetBaseActorValue(StaticSkillLevelingQuestScript.GetSkillNameById(i + 6)) as Int
        i += 1
    EndWhile
    result[0] = SnapshotLevel
    result[1] = SnapshotCap
    result[2] = SnapshotLimit
    result[3] = 1
    Return result
EndFunction

Bool Function CommitUI(String[] diffs, Int remaining)
    If !Available() || !MenuReserved || diffs.Length != 19
        Return False
    EndIf
    Busy = True
    Bool valid = SkillLevel.GetValueInt() == SnapshotLevel && remaining >= 0 && SnapshotBudget >= 0
    Int[] prices = new Int[4]
    prices[0] = SSL.SkillPointCost0.GetValueInt()
    prices[1] = SSL.SkillPointCost25.GetValueInt()
    prices[2] = SSL.SkillPointCost50.GetValueInt()
    prices[3] = SSL.SkillPointCost75.GetValueInt()
    Int i = 0
    Int totalCost = 0
    Int customCount = diffs[18] as Int
    While i < 19 && valid
        Int count = diffs[i] as Int
        Int base = SnapshotLevel
        Int allowed = SnapshotLimit
        Int maxLevel = SnapshotCap
        If i < 18
            base = SnapshotSkills[i]
            allowed = SSL.LevelingSettings[1]
            maxLevel = SSL.SkillCaps[i]
        EndIf
        If count < 0 || count > allowed || base < 0 || (count > 0 && base + count > maxLevel)
            valid = False
        Else
            Int price = AllocationCost(base, count, prices)
            If price < 0
                valid = False
            Else
                totalCost += price
            EndIf
        EndIf
        i += 1
    EndWhile
    If totalCost > SnapshotBudget || remaining != SnapshotBudget - totalCost
        valid = False
    EndIf
    If valid
        SSL.SSL_PointsLeftAfterLvlUp.SetValue(remaining)
        Award(customCount)
        MenuReserved = False
    Else
        Debug.MessageBox("SSL 배분 검증 실패. 이번 배분은 적용하지 않았습니다.")
    EndIf
    Busy = False
    Return valid
EndFunction

Function ReleaseUI()
    MenuReserved = False
EndFunction

