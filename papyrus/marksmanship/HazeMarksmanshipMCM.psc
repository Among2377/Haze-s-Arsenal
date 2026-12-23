Scriptname HazeMarksmanshipMCM extends MCM_ConfigBase

Bool OpenRequested = False
Bool ResetBusy = False
Int TreeKey = -1
; Only confirmed removed ranks enter this balance. A failed/capped native
; point update is retained for the next reset request or normal game reload.
Int PendingResetRefund = 0
Int ResetEpoch = 0

GlobalVariable Function G(Int localID)
    Return Game.GetFormFromFile(localID, "Haze_Arsenal_Marksmanship.esp") as GlobalVariable
EndFunction

Event OnConfigInit()
    InitializeController()
EndEvent

Event OnGameReload()
    ResetEpoch += 1
    Int epoch = ResetEpoch
    OpenRequested = False
    ResetBusy = False
    TreeKey = -1
    InitializeController()
    If epoch != ResetEpoch
        Return
    EndIf
    If PendingResetRefund > 0
        ResetBusy = True
        PayPendingResetRefund()
        If epoch != ResetEpoch
            Return
        EndIf
        ResetBusy = False
        If PendingResetRefund > 0
            Debug.Notification("사격술 초기화 환급 대기: " + PendingResetRefund + "점. 퍽 포인트를 사용한 뒤 다시 초기화를 선택해 주세요.")
        EndIf
    EndIf
EndEvent

; Keep the existing script type and quest for saved games, but never register
; a second MCM. The main Haze MCM owns all controls and confirmation dialogs.
Function InitializeController()
    RegisterForModEvent("SKICP_configManagerReady", "OnConfigManagerReady")
    RegisterForModEvent("HazeMarksmanshipMCMAction", "OnMainAction")
    RefreshPowerKey()
    RefreshActivationVolumes()
    RefreshHUDStyles()
    RefreshNotificationMode()
EndFunction

Function OnConfigManagerReady(String eventName, String strArg, Float numArg, Form sender)
    SKI_ConfigManager manager = sender as SKI_ConfigManager
    If manager
        manager.UnregisterMod(Self)
    EndIf
    RefreshPowerKey()
    RefreshActivationVolumes()
    RefreshHUDStyles()
    RefreshNotificationMode()
EndFunction

Function OnMainAction(String eventName, String strArg, Float numArg, Form sender)
    Int actionID = numArg as Int
    If actionID == 1
        OpenTree()
    ElseIf actionID == 2
        ShowStatus()
    ElseIf actionID == 3
        SSLStatus()
    ElseIf actionID == 4
        SSLAllocate()
    ElseIf actionID == 5
        ResetTree()
    ElseIf actionID == 6
        OnConfigClose()
    ElseIf actionID == 7
        RefreshPowerKey()
    ElseIf actionID == 8
        RefreshActivationVolumes()
    ElseIf actionID == 9
        RefreshHUDStyles()
    ElseIf actionID == 10
        RefreshNotificationMode()
    EndIf
EndFunction

; Versioned migration uses distinct gain IDs: old 0/1/2 percent values must
; never be confused with new 0/1/2 multipliers. Legacy defaults are -1 (absent).
Function MigratePowerVolume(String oldID, String newID)
    Float oldValue = MCM.GetModSettingFloat("Haze_Arsenal", oldID)
    If oldValue >= 0.0 && oldValue <= 200.0
        MCM.SetModSettingFloat("Haze_Arsenal", newID, oldValue * 0.01)
    EndIf
EndFunction

Function RefreshActivationVolumes()
    If MCM.GetModSettingInt("Haze_Arsenal", "iSoundGainSchema:Marksmanship") != 1
        Return ; MCM files not initialized: retain native defaults.
    EndIf
    If MCM.GetModSettingInt("Haze_Arsenal", "iSoundGainVersion:Marksmanship") < 1
        MigratePowerVolume("fOverheatVolume:Marksmanship", "fOverheatGain:Marksmanship")
        MigratePowerVolume("fCurtainVolume:Marksmanship", "fCurtainGain:Marksmanship")
        MigratePowerVolume("fDeadEyeVolume:Marksmanship", "fDeadEyeGain:Marksmanship")
        MigratePowerVolume("fFailureVolume:Marksmanship", "fFailureGain:Marksmanship")
        MigratePowerVolume("fDeadEyeChargeVolume:Marksmanship", "fDeadEyeChargeGain:Marksmanship")
        MigratePowerVolume("fDeadEyeShotVolume:Marksmanship", "fDeadEyeShotGain:Marksmanship")
        MigratePowerVolume("fCurtainShotVolume:Marksmanship", "fCurtainShotGain:Marksmanship")
        MCM.SetModSettingInt("Haze_Arsenal", "iSoundGainVersion:Marksmanship", 1)
    EndIf
    Float Overheat = MCM.GetModSettingFloat("Haze_Arsenal", "fOverheatGain:Marksmanship") * 100.0
    Float Curtain = MCM.GetModSettingFloat("Haze_Arsenal", "fCurtainGain:Marksmanship") * 100.0
    Float DeadEye = MCM.GetModSettingFloat("Haze_Arsenal", "fDeadEyeGain:Marksmanship") * 100.0
    Float Failure = MCM.GetModSettingFloat("Haze_Arsenal", "fFailureGain:Marksmanship") * 100.0
    Float DeadEyeCharge = MCM.GetModSettingFloat("Haze_Arsenal", "fDeadEyeChargeGain:Marksmanship") * 100.0
    Float DeadEyeShot = MCM.GetModSettingFloat("Haze_Arsenal", "fDeadEyeShotGain:Marksmanship") * 100.0
    Float CurtainShot = MCM.GetModSettingFloat("Haze_Arsenal", "fCurtainShotGain:Marksmanship") * 100.0
    HazeMarksmanshipNative.SetSoundVolumes(Overheat, Curtain, DeadEye, Failure, DeadEyeCharge, DeadEyeShot, CurtainShot)
EndFunction

Function RefreshHUDStyles()
    Int overheat = MCM.GetModSettingInt("Haze_Arsenal", "iOverheatStyle:Marksmanship")
    Int curtain = MCM.GetModSettingInt("Haze_Arsenal", "iCurtainStyle:Marksmanship")
    Int deadEye = MCM.GetModSettingInt("Haze_Arsenal", "iDeadEyeStyle:Marksmanship")
    HazeMarksmanshipNative.SetHUDStyles(overheat, curtain, deadEye)
EndFunction

Function RefreshNotificationMode()
    Int mode = MCM.GetModSettingInt("Haze_Arsenal", "iNoticeMode:Marksmanship")
    HazeMarksmanshipNative.SetNotificationMode(mode)
EndFunction

; Main 0.23.15 exposes the EFFECTIVE reload key through its existing status
; API, including the original draw key after R/V exchange. Keep this one
; versioned parser isolated; do not infer the active key from the MCM value.
; Fail closed if a future status format no longer supplies this field.
Int Function ActiveReloadKey()
    String report = UFGN_Settings.Status()
    String label = "장전 키 코드: "
    Int first = StringUtil.Find(report, label)
    If first < 0
        Return -1
    EndIf
    first += StringUtil.GetLength(label)
    Int last = StringUtil.Find(report, " |", first)
    Int digitCount = last - first
    If digitCount < 1 || digitCount > 3
        Return -1
    EndIf
    String digits = StringUtil.Substring(report, first, digitCount)
    Int i = 0
    While i < digitCount
        If !StringUtil.IsDigit(StringUtil.GetNthChar(digits, i))
            Return -1
        EndIf
        i += 1
    EndWhile
    Int result = digits as Int
    If result < 1 || result > 281
        Return -1
    EndIf
    Return result
EndFunction

Function RefreshPowerKey()
    UnregisterForAllKeys()
    TreeKey = -1
    Int key = MCM.GetModSettingInt("Haze_Arsenal", "iPower:Marksmanship")
    If (key > 0 && key < 256) || (key >= 266 && key <= 281)
        RegisterForKey(key)
    EndIf
    ; Missing settings on an older installation must not become key code 0.
    If MCM.GetModSettingInt("Haze_Arsenal", "iTreeKeySchema:Marksmanship") != 1
        Return
    EndIf
    Int candidate = MCM.GetModSettingInt("Haze_Arsenal", "iTree:Marksmanship")
    If candidate == -1
        Return
    EndIf
    Int activeReload = ActiveReloadKey()
    If activeReload < 1
        Debug.Trace("Haze tree hotkey: effective reload key unavailable; tree binding suspended, saved setting retained.")
        Return
    EndIf
    If !((candidate > 1 && candidate < 255 && candidate != 41) || (candidate >= 266 && candidate <= 281)) || candidate == key || candidate == activeReload || candidate == MCM.GetModSettingInt("Haze_Arsenal", "iReload:Keys") || candidate == Input.GetMappedKey("Ready Weapon", 0) || Input.GetMappedControl(candidate) != ""
        MCM.SetModSettingInt("Haze_Arsenal", "iTree:Marksmanship", -1)
        Debug.Notification("사격술 트리 단축키: 비어 있는 키보드 키 또는 게임패드 버튼을 지정해 주세요.")
        Return
    EndIf
    TreeKey = candidate
    RegisterForKey(TreeKey)
EndFunction

Event OnSettingChange(String id)
    If id == "iPower:Marksmanship" || id == "iTree:Marksmanship"
        RefreshPowerKey()
    EndIf
EndEvent

Event OnKeyDown(Int key)
    If TreeKey > 1 && key == TreeKey
        If TreeInputAllowed()
            ; Vanilla control bindings can change without a Haze setting event.
            Int activeReload = ActiveReloadKey()
            If activeReload < 1 || key == activeReload || Input.GetMappedControl(key) != "" || key == MCM.GetModSettingInt("Haze_Arsenal", "iPower:Marksmanship") || key == MCM.GetModSettingInt("Haze_Arsenal", "iReload:Keys") || key == Input.GetMappedKey("Ready Weapon", 0)
                RefreshPowerKey()
            Else
                UFGN_Settings.RequestMarksmanshipMenu()
            EndIf
        EndIf
        Return
    EndIf
    If !Utility.IsInMenuMode() && key == MCM.GetModSettingInt("Haze_Arsenal", "iPower:Marksmanship")
        HazeMarksmanshipNative.Activate(0)
    EndIf
EndEvent

; Only inspect UI state on a matching key event. No update loop or hit script.
Bool Function TreeInputAllowed()
    If Utility.IsInMenuMode() || UI.IsTextInputEnabled() || !Game.IsMenuControlsEnabled() || !UI.IsMenuOpen("HUD Menu")
        Return False
    EndIf
    Actor player = Game.GetPlayer()
    If !player || player.IsDead()
        Return False
    EndIf
    ; Unpaused-menu mods may not report IsInMenuMode, so check common menus too.
    If UI.IsMenuOpen("Console") || UI.IsMenuOpen("Console Native UI Menu") || UI.IsMenuOpen("Journal Menu") || UI.IsMenuOpen("CustomMenu") || UI.IsMenuOpen("MessageBoxMenu") || UI.IsMenuOpen("Dialogue Menu")
        Return False
    EndIf
    If UI.IsMenuOpen("InventoryMenu") || UI.IsMenuOpen("MagicMenu") || UI.IsMenuOpen("ContainerMenu") || UI.IsMenuOpen("BarterMenu") || UI.IsMenuOpen("GiftMenu") || UI.IsMenuOpen("FavoritesMenu")
        Return False
    EndIf
    If UI.IsMenuOpen("StatsMenu") || UI.IsMenuOpen("MapMenu") || UI.IsMenuOpen("TweenMenu") || UI.IsMenuOpen("Loading Menu") || UI.IsMenuOpen("Main Menu") || UI.IsMenuOpen("Book Menu")
        Return False
    EndIf
    If UI.IsMenuOpen("Crafting Menu") || UI.IsMenuOpen("Training Menu") || UI.IsMenuOpen("Lockpicking Menu") || UI.IsMenuOpen("RaceSex Menu") || UI.IsMenuOpen("Sleep/Wait Menu") || UI.IsMenuOpen("LevelUp Menu")
        Return False
    EndIf
    Return True
EndFunction

Function OpenTree()
    OpenRequested = True
    Debug.MessageBox("MCM을 닫으면 사격술 트리가 열립니다.")
EndFunction

Function SSLAllocate()
    If Game.IsPluginInstalled("Haze_Arsenal_Marksmanship_SSL.esp")
        SendModEvent("HazeSSLAllocate")
    Else
        Debug.MessageBox("스태틱 스킬 레벨링(SSL) 호환 패치가 필요합니다.")
    EndIf
EndFunction

Function SSLStatus()
    If Game.IsPluginInstalled("Haze_Arsenal_Marksmanship_SSL.esp")
        SendModEvent("HazeSSLStatus")
    Else
        Debug.MessageBox("스태틱 스킬 레벨링(SSL) 호환 패치가 필요합니다.")
    EndIf
EndFunction

Event OnConfigClose()
    RefreshPowerKey()
    If OpenRequested
        OpenRequested = False
        G(2050).SetValue(1.0)
    EndIf
EndEvent

Function ShowStatus()
    Int level = G(2048).GetValueInt()
    If G(2051).GetValueInt() == 0
        Debug.MessageBox("사격술 " + level + " / 100\n현재 개발본은 검증 중이므로 퍽 습득이 잠겨 있습니다.")
    Else
        Debug.MessageBox("사격술 " + level + " / 100\n퍽 포인트: " + Game.GetPerkPoints())
    EndIf
EndFunction

; Compute each family's highest rank before removal. Do not sum linked rank
; records: an engine/CSF version may retain the earlier records as well.
Int Function FamilyRank(Perk first, Actor player)
    Perk cursor = first
    Int rank = 1
    Int highest = 0
    While cursor && rank <= 5
        If player.HasPerk(cursor)
            highest = rank
        EndIf
        cursor = cursor.GetNextPerk()
        rank += 1
    EndWhile
    Return highest
EndFunction

Function ResetTree()
    If ResetBusy
        Debug.Notification("사격술 퍽 초기화를 처리 중입니다.")
        Return
    EndIf
    Int epoch = ResetEpoch
    Actor player = Game.GetPlayer()
    GlobalVariable activePower = G(2054)
    GlobalVariable resetRequest = G(2055)
    If !player || !activePower || !resetRequest
        Debug.MessageBox("사격술 초기화에 필요한 기록을 찾을 수 없습니다. 초기화를 적용하지 않았습니다.")
        Return
    EndIf
    If player.IsInCombat() || activePower.GetValueInt() != 0
        Debug.MessageBox("전투 또는 특수능력이 끝난 뒤 초기화해 주세요.")
        Return
    EndIf
    ; The visible main MCM confirms before dispatching action 5. Recheck combat
    ; and active powers here so a state change during the dialog stays safe.
    ResetBusy = True
    PayPendingResetRefund()
    If epoch != ResetEpoch
        Return ; A restored older stack must not unlock a newer reset.
    EndIf
    If PendingResetRefund > 0
        ResetBusy = False
        Debug.MessageBox("이전 초기화의 환급 " + PendingResetRefund + "점이 대기 중입니다. 퍽 포인트를 사용한 뒤 다시 시도해 주세요. 추가 퍽은 제거하지 않았습니다.")
        Return
    EndIf
    FormList roots = Game.GetFormFromFile(2081, "Haze_Arsenal_Marksmanship.esp") as FormList
    Int i = 0
    Int refund = 0
    If !roots
        ResetBusy = False
        Debug.MessageBox("사격술 퍽 목록을 찾을 수 없습니다. 초기화를 적용하지 않았습니다.")
        Return
    EndIf
    Int families = roots.GetSize()
    If families < 1 || families > 128
        ResetBusy = False
        Debug.MessageBox("사격술 퍽 목록의 크기가 올바르지 않습니다. 초기화를 적용하지 않았습니다.")
        Return
    EndIf
    While i < families
        If epoch != ResetEpoch
            Return
        EndIf
        Perk root = roots.GetAt(i) as Perk
        Perk check = root
        Int count = 0
        While check && count < 5
            check = check.GetNextPerk()
            count += 1
        EndWhile
        If !root || check
            ResetBusy = False
            Debug.MessageBox("사격술 퍽의 랭크 연결이 올바르지 않습니다. 초기화를 적용하지 않았습니다.")
            Return
        EndIf
        refund += FamilyRank(root, player)
        i += 1
    EndWhile
    If refund + Game.GetPerkPoints() > 255
        Debug.MessageBox("환불 후 퍽 포인트가 255를 초과합니다. 포인트를 사용한 뒤 다시 시도해 주세요. 아직 퍽을 제거하지 않았습니다.")
        ResetBusy = False
        Return
    EndIf
    Int plannedRefund = refund
    refund = 0
    Int failedFamilies = 0
    i = 0
    While i < families
        If epoch != ResetEpoch
            Return
        EndIf
        Perk first = roots.GetAt(i) as Perk
        Int beforeRank = FamilyRank(first, player)
        Perk[] chain = new Perk[5]
        Perk cursor = first
        Int rank = 0
        While cursor && rank < 5
            chain[rank] = cursor
            cursor = cursor.GetNextPerk()
            rank += 1
        EndWhile
        ; Highest first: if removal fails, lower owned ranks remain together.
        rank -= 1
        Int lastOwnedRank = beforeRank
        While rank >= 0
            If epoch != ResetEpoch
                Return
            EndIf
            If player.HasPerk(chain[rank])
                player.RemovePerk(chain[rank])
                ; a removal can become visible a moment later. Re-check before calling it failed.
                Int settleTries = 0
                While player.HasPerk(chain[rank]) && settleTries < 10
                    Utility.WaitMenuMode(0.05)
                    settleTries += 1
                EndWhile
                If player.HasPerk(chain[rank])
                    failedFamilies += 1
                    rank = -1
                Else
                    ; Persist each verified decrease immediately, before the
                    ; next removal. Retrying never recounts an absent rank.
                    Int remainingRank = FamilyRank(first, player)
                    If lastOwnedRank > remainingRank
                        PendingResetRefund += lastOwnedRank - remainingRank
                        lastOwnedRank = remainingRank
                    EndIf
                    rank -= 1
                EndIf
            Else
                rank -= 1
            EndIf
        EndWhile
        ; refund every rank of this family that is actually gone, including one that landed late.
        Int settledRank = FamilyRank(first, player)
        If lastOwnedRank > settledRank
            PendingResetRefund += lastOwnedRank - settledRank
            lastOwnedRank = settledRank
        EndIf
        Int afterRank = FamilyRank(first, player)
        If beforeRank > afterRank
            refund += beforeRank - afterRank
        EndIf
        i += 1
    EndWhile
    If epoch != ResetEpoch
        Return
    EndIf
    resetRequest.SetValue(1.0)
    PayPendingResetRefund()
    If epoch != ResetEpoch
        Return ; A resumed old stack must not release a newer reset's lock.
    EndIf
    ResetBusy = False
    Debug.Trace("[HazePerkReset] planned=" + plannedRefund + "; removed=" + refund + "; failedFamilies=" + failedFamilies + "; pending=" + PendingResetRefund)
    If failedFamilies > 0
        Debug.MessageBox("일부 사격술 퍽을 제거하지 못했습니다. 실제 제거된 랭크 " + refund + "점만 환급 대상으로 처리했습니다. 환급 대기: " + PendingResetRefund + "점. 남은 퍽은 다음 초기화에서 다시 시도할 수 있습니다.")
    ElseIf PendingResetRefund > 0
        Debug.MessageBox("사격술 퍽을 제거했습니다. 환급 " + PendingResetRefund + "점이 대기 중입니다. 퍽 포인트를 사용한 뒤 다시 초기화를 선택해 주세요.")
    Else
        Debug.MessageBox("사격술 초기화 완료. 환불: " + refund + "점")
    EndIf
EndFunction

Function PayPendingResetRefund()
    If PendingResetRefund <= 0
        Return
    EndIf
    Int beforePoints = Game.GetPerkPoints()
    Int grant = PendingResetRefund
    Int room = 255 - beforePoints
    If grant > room
        grant = room
    EndIf
    If grant <= 0
        Return
    EndIf
    Game.ModPerkPoints(grant)
    Int paid = Game.GetPerkPoints() - beforePoints
    If paid < 0
        paid = 0
    ElseIf paid > grant
        paid = grant
    EndIf
    PendingResetRefund -= paid
    Debug.Trace("[HazePerkReset] requested refund=" + grant + "; verified=" + paid + "; pending=" + PendingResetRefund)
EndFunction
