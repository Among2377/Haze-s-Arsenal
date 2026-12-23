Scriptname UFGN_MCM extends MCM_ConfigBase

; The native engine dialog owns its callback. This script only consumes the
; exact ticket it requested; generic SkyUI message results cannot reset perks.
Bool HazeResetConfirmationPending = False
Float HazeResetConfirmationAt = 0.0
Int HazeResetConfirmationEpoch = 0
Int HazeResetConfirmationTicket = 0

Function CancelHazeResetConfirmation()
    HazeResetConfirmationEpoch += 1
    Int epoch = HazeResetConfirmationEpoch
    Int ticket = HazeResetConfirmationTicket
    HazeResetConfirmationPending = False
    HazeResetConfirmationAt = 0.0
    HazeResetConfirmationTicket = 0
    ; Never cancel a later request from a suspended old Papyrus stack.
    If ticket > 0
        UFGN_Settings.CancelOwnedPerkResetConfirmation(ticket)
    EndIf
    If epoch != HazeResetConfirmationEpoch || HazeResetConfirmationPending
        Return
    EndIf
    UnregisterForModEvent("HazePerkResetConfirmationResult")
    If epoch != HazeResetConfirmationEpoch || HazeResetConfirmationPending
        Return
    EndIf
    UnregisterForModEvent("HazePerkResetConfirmationFailed")
EndFunction

Function ShowHazeResetConfirmationFailure(Int reason)
    If reason == -1
        Debug.Notification("초기화 확인 작업을 예약할 수 없습니다. 본편 DLL과 SKSE가 함께 적용됐는지 확인해 주세요. 퍽은 변경하지 않았습니다.")
    ElseIf reason == -2
        Debug.Notification("MCM 화면을 찾을 수 없어 초기화 확인을 취소했습니다. MCM 사격술 페이지에서 다시 선택해 주세요. 퍽은 변경하지 않았습니다.")
    ElseIf reason == -3
        Debug.Notification("다른 게임 메시지 창이 열려 있어 초기화 확인을 열지 못했습니다. 해당 창을 닫고 다시 선택해 주세요. 퍽은 변경하지 않았습니다.")
    ElseIf reason == -4
        Debug.Notification("게임이 초기화 확인 창 생성을 거부했습니다. MCM을 다시 열어 선택해 주세요. 퍽은 변경하지 않았습니다.")
    ElseIf reason == -5
        Debug.Notification("초기화 확인 창의 표시를 확인하지 못해 요청을 취소했습니다. MCM을 다시 열어 선택해 주세요. 퍽은 변경하지 않았습니다.")
    ElseIf reason == -6
        Debug.Notification("이전 초기화 확인 요청이 아직 진행 중입니다. 확인 창이 열리면 선택을 완료해 주세요. 새 초기화는 시작하지 않았습니다.")
    Else
        Debug.Notification("초기화 확인 요청이 종료되었습니다. MCM 사격술 페이지에서 다시 선택해 주세요. 퍽은 변경하지 않았습니다.")
    EndIf
EndFunction

Function PollHazeResetConfirmation(Int ticket, Int epoch)
    If ticket <= 0 || epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending || ticket != HazeResetConfirmationTicket
        Return
    EndIf
    Int status = UFGN_Settings.PerkResetConfirmationStatus(ticket)
    If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending || ticket != HazeResetConfirmationTicket
        Return
    EndIf
    If !UI.IsMenuOpen("Journal Menu")
        CancelHazeResetConfirmation()
        Return
    EndIf
    If status == 1 || status == 2
        Float elapsed = Utility.GetCurrentRealTime() - HazeResetConfirmationAt
        If status == 1 && (elapsed < 0.0 || elapsed >= 10.0)
            CancelHazeResetConfirmation()
            ShowHazeResetConfirmationFailure(-5)
            Return
        EndIf
        ; Display observation is requested by the bounded menu-mode watchdog.
        ; A displayed owned dialog has no arbitrary 120s acceptance expiry.
        Return
    EndIf
    If status == 3
        UFGN_Settings.ConsumePerkResetConfirmation(ticket, False)
        If epoch == HazeResetConfirmationEpoch && ticket == HazeResetConfirmationTicket
            CancelHazeResetConfirmation()
        EndIf
        Return
    EndIf
    If status == 5
        Return ; Another callback owns the consumed result and must finish.
    EndIf
    If status != 4
        CancelHazeResetConfirmation()
        If status < 0
            ShowHazeResetConfirmationFailure(status)
        EndIf
        Return
    EndIf
    ; Only a native callback belonging to this actually displayed dialog can
    ; place the ticket in accepted state. Consume is exact-once in the DLL.
    Bool accepted = UFGN_Settings.ConsumePerkResetConfirmation(ticket, True)
    If !accepted
        Return ; A losing consumer must not invalidate the winning stack.
    EndIf
    If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending || ticket != HazeResetConfirmationTicket
        Return
    EndIf
    CancelHazeResetConfirmation()
    If !UI.IsMenuOpen("Journal Menu")
        Return
    EndIf
    If !Game.IsPluginInstalled("Haze_Arsenal_Marksmanship.esp")
        Debug.Notification("사격술 패치가 활성화되어 있지 않습니다. 초기화를 적용하지 않았습니다.")
        Return
    EndIf
    If HazeResetConfirmationEpoch != epoch + 1 || HazeResetConfirmationPending
        Return
    EndIf
    ; ResetTree retains its combat/power checks and verified partial refund path.
    SendModEvent("HazeMarksmanshipMCMAction", "", 5.0)
EndFunction

Function ConfirmHazePerkReset()
    If HazeResetConfirmationPending
        Int pendingEpoch = HazeResetConfirmationEpoch
        Int pendingTicket = HazeResetConfirmationTicket
        If pendingTicket > 0
            PollHazeResetConfirmation(pendingTicket, pendingEpoch)
        EndIf
        ; A repeated click never opens or approves another confirmation.
        ; A stale request was cleared above, so the next click can retry.
        Return
    EndIf
    If !UI.IsMenuOpen("Journal Menu")
        Debug.Notification("MCM 사격술 페이지에서 퍽 초기화를 다시 선택해 주세요.")
        Return
    EndIf
    HazeResetConfirmationEpoch += 1
    Int epoch = HazeResetConfirmationEpoch
    HazeResetConfirmationPending = True
    HazeResetConfirmationAt = Utility.GetCurrentRealTime()
    HazeResetConfirmationTicket = 0
    RegisterForModEvent("HazePerkResetConfirmationResult", "OnHazeResetConfirmationClosed")
    If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending
        Return
    EndIf
    RegisterForModEvent("HazePerkResetConfirmationFailed", "OnHazeResetConfirmationFailed")
    If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending
        Return
    EndIf
    Int ticket = UFGN_Settings.BeginPerkResetConfirmation()
    If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending
        If ticket > 0
            UFGN_Settings.CancelOwnedPerkResetConfirmation(ticket)
        EndIf
        Return
    EndIf
    If ticket <= 0
        CancelHazeResetConfirmation()
        ShowHazeResetConfirmationFailure(ticket)
        Return
    EndIf
    HazeResetConfirmationTicket = ticket
    ; Query after Begin as well as on private events: an immediate native result
    ; may arrive before this Papyrus stack stores the returned ticket.
    PollHazeResetConfirmation(ticket, epoch)
    WatchHazeResetConfirmation(ticket, epoch)
EndFunction

Function OnHazeResetConfirmationFailed(String eventName, String strArg, Float numArg, Form sender)
    Int ticket = strArg as Int
    Int epoch = HazeResetConfirmationEpoch
    If !HazeResetConfirmationPending || ticket <= 0 || ticket != HazeResetConfirmationTicket
        Return
    EndIf
    Int status = UFGN_Settings.PerkResetConfirmationStatus(ticket)
    If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending || ticket != HazeResetConfirmationTicket
        Return
    EndIf
    If status >= 0 || numArg != status as Float
        Return ; Unowned or obsolete failure events cannot cancel this request.
    EndIf
    PollHazeResetConfirmation(ticket, epoch)
EndFunction

Function OnHazeResetConfirmationClosed(String eventName, String strArg, Float numArg, Form sender)
    Int ticket = strArg as Int
    Int epoch = HazeResetConfirmationEpoch
    If !HazeResetConfirmationPending || ticket <= 0 || ticket != HazeResetConfirmationTicket
        Return
    EndIf
    If numArg != 0.0 && numArg != 1.0
        Return
    EndIf
    Int status = UFGN_Settings.PerkResetConfirmationStatus(ticket)
    If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending || ticket != HazeResetConfirmationTicket
        Return
    EndIf
    If (numArg == 1.0 && status != 4) || (numArg == 0.0 && status != 3)
        Return ; A copied ticket string alone is not an accepted native result.
    EndIf
    PollHazeResetConfirmation(ticket, epoch)
EndFunction

Function WatchHazeResetConfirmation(Int ticket, Int epoch)
    ; OnUpdate can be delayed by a paused menu. WaitMenuMode advances while
    ; the MCM is open; only this request may own this bounded watchdog stack.
    Int attempts = 0
    While attempts < 40 && epoch == HazeResetConfirmationEpoch && HazeResetConfirmationPending && ticket == HazeResetConfirmationTicket
        Int status = UFGN_Settings.PerkResetConfirmationStatus(ticket)
        If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending || ticket != HazeResetConfirmationTicket
            Return
        EndIf
        If status == 2
            Return ; Actually displayed: its owned callback now handles choice.
        EndIf
        If status != 1
            PollHazeResetConfirmation(ticket, epoch)
            Return
        EndIf
        Utility.WaitMenuMode(0.25)
        If epoch != HazeResetConfirmationEpoch || !HazeResetConfirmationPending || ticket != HazeResetConfirmationTicket
            Return
        EndIf
        PollHazeResetConfirmation(ticket, epoch)
        attempts += 1
    EndWhile
    If epoch == HazeResetConfirmationEpoch && HazeResetConfirmationPending && ticket == HazeResetConfirmationTicket
        CancelHazeResetConfirmation()
        ShowHazeResetConfirmationFailure(-5)
    EndIf
EndFunction

Function Apply()
    ; New tail only: missing settings in an older MCM must preserve live defaults.
    If GetModSettingInt("iVersion:GameplaySettings") < 1
        SetModSettingFloat("fParts:Prices", 1.0)
        SetModSettingFloat("fEffectsVolume:Audio", 100.0)
        SetModSettingBool("bEnabled:TDMPitch", True)
        SetModSettingFloat("fStrength:TDMPitch", 50.0)
        SetModSettingInt("iVersion:GameplaySettings", 1)
    EndIf
    ; Initialize only the two new settings once; preserve existing user values.
    If GetModSettingInt("iCombatNoticeVersion:HUD") < 1
        SetModSettingBool("bHeadshotNotice:HUD", True)
        SetModSettingBool("bCriticalNotice:HUD", True)
        SetModSettingInt("iCombatNoticeVersion:HUD", 1)
    EndIf
    ; Initialize only the new shotgun switch. Existing head/critical/user settings stay intact.
    If GetModSettingInt("iShotgunHeadshotNoticeVersion:HUD") < 1
        SetModSettingBool("bShotgunHeadshotNotice:HUD", True)
        SetModSettingInt("iShotgunHeadshotNoticeVersion:HUD", 1)
    EndIf
    If GetModSettingInt("iVersion:ADSCost") < 1
        SetModSettingFloat("fMovementReduction:ADS", 60.0)
        SetModSettingFloat("fStaminaPerSecond:ADS", 10.0)
        SetModSettingInt("iVersion:ADSCost", 1)
    EndIf
    If GetModSettingInt("iVersion:ADS") < 1
        SetModSettingBool("bEnabled:ADS", True)
        SetModSettingInt("iMode:ADS", 0)
        SetModSettingFloat("fTimeout:ADS", 5.0)
        SetModSettingInt("iMelee:ADS", -1)
        SetModSettingInt("iVersion:ADS", 1)
    EndIf
    If GetModSettingInt("iVersion:ADSCrosshair") < 1
        ; Preserve the player's current appearance for the new ADS profile.
        ; Wait for initialized MCM values instead of copying a missing zero scale.
        Int priorStyle = GetModSettingInt("iStyle:Crosshair")
        Float priorScale = GetModSettingFloat("fScale:Crosshair")
        If priorStyle >= 0 && priorStyle <= 13 && priorScale >= 0.5 && priorScale <= 10.0
            SetModSettingInt("iStyle:ADSCrosshair", priorStyle)
            SetModSettingFloat("fScale:ADSCrosshair", priorScale)
            SetModSettingInt("iVersion:ADSCrosshair", 1)
        EndIf
    EndIf
    ; the reload key must be a keyboard key or gamepad button (the DLL ignores mouse buttons) - back to X with a notice.
    Int reloadKey = GetModSettingInt("iReload:Keys")
    If !((reloadKey >= 2 && reloadKey <= 254 && reloadKey != 41) || (reloadKey >= 266 && reloadKey <= 281))
        SetModSettingInt("iReload:Keys", 45)
        Debug.Notification("장전 키는 키보드 키 또는 게임패드 버튼으로 지정해 주세요. 기본값(X)으로 되돌렸습니다.")
        RefreshMenu()
    EndIf
    Int melee = GetModSettingInt("iMelee:ADS")
    If !((melee >= 2 && melee <= 254 && melee != 41) || (melee >= 266 && melee <= 281))
        If melee != -1 && melee != 0
            SetModSettingInt("iMelee:ADS", -1)
            Debug.Notification("근접공격은 비어 있는 키보드 키 또는 게임패드 버튼으로 지정해 주세요.")
            RefreshMenu()
        EndIf
        melee = 0
    ElseIf melee == GetModSettingInt("iReload:Keys") || melee == GetModSettingInt("iPower:Marksmanship") || melee == GetModSettingInt("iTree:Marksmanship")
        SetModSettingInt("iMelee:ADS", -1)
        melee = 0
        Debug.Notification("근접공격 키가 헤이즈의 다른 단축키와 겹칩니다. 다른 키를 지정해 주세요.")
        RefreshMenu()
    EndIf
    RegisterForModEvent("HazeADSMeleeKeyApplied", "OnHazeADSMeleeKeyApplied")
    Float[] values = new Float[64]
    values[0] = GetModSettingBool("bEnabled:HUD") as Float
    values[1] = GetModSettingBool("bHideVanilla:HUD") as Float
    values[2] = GetModSettingFloat("fRight:HUD")
    values[3] = GetModSettingFloat("fBottom:HUD")
    values[4] = GetModSettingFloat("fScale:HUD")
    values[5] = GetModSettingFloat("fOpacity:HUD")
    values[6] = GetModSettingBool("bEnabled:Recoil") as Float
    values[7] = GetModSettingFloat("fMultiplier:Recoil")
    values[8] = GetModSettingFloat("fMultiplier:Spread")
    values[9] = GetModSettingBool("bSwap:Keys") as Float
    values[10] = GetModSettingInt("iReload:Keys") as Float
    values[11] = 0.0 ; Diagnostic hotkey retired; explicit MCM/console report remains.
    values[12] = GetModSettingFloat("fGuns:Prices")
    values[13] = GetModSettingFloat("fAmmo:Prices")
    values[14] = GetModSettingBool("bAutoEquip:Ammo") as Float
    values[15] = GetModSettingBool("bAllowSilverFallback:Ammo") as Float
    values[16] = GetModSettingInt("iVisibility:HUD") as Float
    values[17] = GetModSettingInt("iStyle:Crosshair") as Float
    values[18] = GetModSettingFloat("fScale:Crosshair")
    values[19] = GetModSettingInt("iReloadStyle:ActionHUD") as Float
    values[20] = GetModSettingInt("iCycleStyle:ActionHUD") as Float
    values[21] = GetModSettingFloat("fScale:ActionHUD")
    values[22] = GetModSettingBool("bHeadshotNotice:HUD") as Float
    values[23] = GetModSettingBool("bCriticalNotice:HUD") as Float
    values[24] = GetModSettingBool("bShotgunHeadshotNotice:HUD") as Float
    values[25] = GetModSettingBool("bEnabled:ADS") as Float
    values[26] = GetModSettingInt("iMode:ADS") as Float
    values[27] = GetModSettingFloat("fTimeout:ADS")
    values[28] = melee as Float
    values[29] = GetModSettingInt("iStyle:ADSCrosshair") as Float
    values[30] = GetModSettingFloat("fScale:ADSCrosshair")
    values[31] = GetModSettingInt("iColor:Crosshair") as Float
    values[32] = GetModSettingInt("iColor:ADSCrosshair") as Float
    values[33] = 0.0 ; Reserved legacy 3D color slot; preserve the settings packet ABI.
    values[34] = GetModSettingFloat("fMovementReduction:ADS")
    values[35] = GetModSettingFloat("fStaminaPerSecond:ADS")
    values[36] = (GetModSettingInt("iHipAssault:ClassCrosshair") - 1) as Float
    values[37] = (GetModSettingInt("iHipSMG:ClassCrosshair") - 1) as Float
    values[38] = (GetModSettingInt("iHipPistol:ClassCrosshair") - 1) as Float
    values[39] = (GetModSettingInt("iHipDMR:ClassCrosshair") - 1) as Float
    values[40] = (GetModSettingInt("iHipSniper:ClassCrosshair") - 1) as Float
    values[41] = (GetModSettingInt("iHipShotgun:ClassCrosshair") - 1) as Float
    values[42] = (GetModSettingInt("iADSAssault:ClassCrosshair") - 1) as Float
    values[43] = (GetModSettingInt("iADSSMG:ClassCrosshair") - 1) as Float
    values[44] = (GetModSettingInt("iADSPistol:ClassCrosshair") - 1) as Float
    values[45] = (GetModSettingInt("iADSDMR:ClassCrosshair") - 1) as Float
    values[46] = (GetModSettingInt("iADSSniper:ClassCrosshair") - 1) as Float
    values[47] = (GetModSettingInt("iADSShotgun:ClassCrosshair") - 1) as Float
    values[48] = GetModSettingFloat("fHipScaleAssault:ClassCrosshair")
    values[49] = GetModSettingFloat("fHipScaleSMG:ClassCrosshair")
    values[50] = GetModSettingFloat("fHipScalePistol:ClassCrosshair")
    values[51] = GetModSettingFloat("fHipScaleDMR:ClassCrosshair")
    values[52] = GetModSettingFloat("fHipScaleSniper:ClassCrosshair")
    values[53] = GetModSettingFloat("fHipScaleShotgun:ClassCrosshair")
    values[54] = GetModSettingFloat("fADSScaleAssault:ClassCrosshair")
    values[55] = GetModSettingFloat("fADSScaleSMG:ClassCrosshair")
    values[56] = GetModSettingFloat("fADSScalePistol:ClassCrosshair")
    values[57] = GetModSettingFloat("fADSScaleDMR:ClassCrosshair")
    values[58] = GetModSettingFloat("fADSScaleSniper:ClassCrosshair")
    values[59] = GetModSettingFloat("fADSScaleShotgun:ClassCrosshair")
    values[60] = GetModSettingFloat("fParts:Prices")
    values[61] = GetModSettingFloat("fEffectsVolume:Audio")
    values[62] = GetModSettingBool("bEnabled:TDMPitch") as Float
    values[63] = GetModSettingFloat("fStrength:TDMPitch")
    UFGN_Settings.ApplySettings(values)
EndFunction

Event OnConfigInit()
    CancelHazeResetConfirmation()
    UpdateCompatibility()
    ModName = "Haze_Arsenal"
    Apply()
    UpdateMarksmanshipPage()
    SendModEvent("HazeMarksmanshipMCMAction", "", 8.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 9.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 10.0)
EndEvent

Event OnGameReload()
    CancelHazeResetConfirmation()
    ModName = "Haze_Arsenal"
    Parent.OnGameReload()
    Apply()
    UpdateMarksmanshipPage()
    SendModEvent("HazeMarksmanshipMCMAction", "", 7.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 8.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 9.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 10.0)
EndEvent

Event OnSettingChange(String a_ID)
    If a_ID == "iPower:Marksmanship" || a_ID == "iTree:Marksmanship"
        SendModEvent("HazeMarksmanshipMCMAction", "", 7.0)
    ElseIf a_ID == "fOverheatGain:Marksmanship" || a_ID == "fCurtainGain:Marksmanship" || a_ID == "fDeadEyeGain:Marksmanship" || a_ID == "fFailureGain:Marksmanship" || a_ID == "fDeadEyeChargeGain:Marksmanship" || a_ID == "fDeadEyeShotGain:Marksmanship" || a_ID == "fCurtainShotGain:Marksmanship"
        SendModEvent("HazeMarksmanshipMCMAction", "", 8.0)
    ElseIf a_ID == "iOverheatStyle:Marksmanship" || a_ID == "iCurtainStyle:Marksmanship" || a_ID == "iDeadEyeStyle:Marksmanship"
        SendModEvent("HazeMarksmanshipMCMAction", "", 9.0)
    ElseIf a_ID == "iNoticeMode:Marksmanship"
        SendModEvent("HazeMarksmanshipMCMAction", "", 10.0)
    Else
        Apply()
    EndIf
EndEvent

Event OnConfigClose()
    CancelHazeResetConfirmation()
    Apply()
    SendModEvent("HazeMarksmanshipMCMAction", "", 6.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 8.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 9.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 10.0)
EndEvent

Function ShowStatus()
    Debug.MessageBox(UFGN_Settings.Status())
    UFGN_Settings.WriteReport()
EndFunction

Function RecoverEquippedMagazine()
    UFGN_Settings.RecoverEquippedMagazine(Game.GetPlayer().GetEquippedWeapon())
    Debug.MessageBox("MCM을 닫으면 장착 총기의 상태를 확인하고 필요한 경우 복구합니다.")
EndFunction

Function ResetDefaults()
    If !ShowMessage("헤이즈 설정을 기본값으로 되돌릴까요? 무기 꺼내기·넣기와 장전 키 교환도 해제됩니다.", True)
        Return
    EndIf
    SetModSettingBool("bEnabled:LocationalDamage", True)
    SetModSettingBool("bDiagnostics:LocationalDamage", False)
    SetModSettingBool("bHitMessages:LocationalDamage", False)
    SetModSettingBool("bEnabled:SniperScope", True)
    SetModSettingInt("iStyle:SniperScope", 0)
    SetModSettingFloat("fViewSize:SniperScope", 70.0)
    SetModSettingFloat("fMaskOpacity:SniperScope", 100.0)
    SetModSettingFloat("fReticleOpacity:SniperScope", 100.0)
    SetModSettingFloat("fReticleSize:SniperScope", 100.0)
    SetModSettingFloat("fOverheatGain:Marksmanship", 2.0)
    SetModSettingFloat("fCurtainGain:Marksmanship", 2.0)
    SetModSettingFloat("fDeadEyeGain:Marksmanship", 2.0)
    SetModSettingFloat("fFailureGain:Marksmanship", 2.0)
    SetModSettingFloat("fDeadEyeChargeGain:Marksmanship", 2.0)
    SetModSettingFloat("fDeadEyeShotGain:Marksmanship", 2.0)
    SetModSettingFloat("fCurtainShotGain:Marksmanship", 2.0)
    SetModSettingInt("iSoundGainVersion:Marksmanship", 1)
    SetModSettingBool("bAutoEquip:Ammo", True)
    SetModSettingBool("bAllowSilverFallback:Ammo", True)
    SetModSettingInt("iVisibility:HUD", 0)
    SetModSettingInt("iStyle:Crosshair", 0)
    SetModSettingFloat("fScale:Crosshair", 1.0)
    SetModSettingBool("bDynamicSpread:Crosshair", True)
    SetModSettingFloat("fBaseGap:Crosshair", 0.0)
    SetModSettingFloat("fSpreadDisplayScale:Crosshair", 1.0)
    SetModSettingInt("iReloadStyle:ActionHUD", 1)
    SetModSettingInt("iCycleStyle:ActionHUD", 1)
    SetModSettingFloat("fScale:ActionHUD", 1.0)
    SetModSettingFloat("fGuns:Prices", 1.0)
    SetModSettingFloat("fAmmo:Prices", 1.0)
    SetModSettingFloat("fParts:Prices", 1.0)
    SetModSettingFloat("fEffectsVolume:Audio", 100.0)
    SetModSettingBool("bEnabled:TDMPitch", True)
    SetModSettingFloat("fStrength:TDMPitch", 50.0)
    SetModSettingInt("iVersion:GameplaySettings", 1)
    SetModSettingBool("bHeadshotNotice:HUD", True)
    SetModSettingBool("bShotgunHeadshotNotice:HUD", True)
    SetModSettingInt("iShotgunHeadshotNoticeVersion:HUD", 1)
    SetModSettingBool("bCriticalNotice:HUD", True)
    SetModSettingInt("iCombatNoticeVersion:HUD", 1)
    SetModSettingBool("bEnabled:HUD", True)
    SetModSettingBool("bHideVanilla:HUD", True)
    SetModSettingFloat("fRight:HUD", 4.0)
    SetModSettingFloat("fBottom:HUD", 12.0)
    SetModSettingFloat("fScale:HUD", 1.0)
    SetModSettingFloat("fOpacity:HUD", 0.92)
    SetModSettingBool("bEnabled:Recoil", True)
    SetModSettingFloat("fMultiplier:Recoil", 1.0)
    SetModSettingFloat("fMultiplier:Spread", 1.0)
    SetModSettingBool("bSwap:Keys", False)
    SetModSettingInt("iReload:Keys", 45)
    SetModSettingInt("iDiagnostic:Keys", -1)
    SetModSettingBool("bEnabled:ADS", True)
    SetModSettingInt("iMode:ADS", 0)
    SetModSettingFloat("fTimeout:ADS", 5.0)
    SetModSettingInt("iMelee:ADS", -1)   ; review C-L18: no key by default
    SetModSettingInt("iVersion:ADS", 1)
    SetModSettingFloat("fMovementReduction:ADS", 60.0)
    SetModSettingFloat("fStaminaPerSecond:ADS", 10.0)
    SetModSettingFloat("fThirdNormal:AdsSensitivity", 1.0)
    SetModSettingFloat("fThirdHigh:AdsSensitivity", 1.0)
    SetModSettingFloat("fFirstNormal:AdsSensitivity", 1.0)
    SetModSettingFloat("fFirstHigh:AdsSensitivity", 1.0)
    SetModSettingFloat("fVerticalRatio:AdsSensitivity", 1.0)   
    SetModSettingInt("iVersion:ADSCost", 1)
    SetModSettingInt("iStyle:ADSCrosshair", 0)
    SetModSettingFloat("fScale:ADSCrosshair", 1.0)
    SetModSettingInt("iColor:ADSCrosshair", 0)
    SetModSettingInt("iColor:Crosshair", 0)
    SetModSettingInt("iVersion:ADSCrosshair", 1)
    If Game.IsPluginInstalled("Haze_Arsenal_Marksmanship.esp")
        SetModSettingInt("iTree:Marksmanship", -1)
        SendModEvent("HazeMarksmanshipMCMAction", "", 7.0)
        SendModEvent("HazeMarksmanshipMCMAction", "", 8.0)
        SetModSettingInt("iNoticeMode:Marksmanship", 1)
        SetModSettingInt("iSupplyDays:Marksmanship", 7)
        SetModSettingFloat("fDamageGrowth:Marksmanship", 0.2)
        SendModEvent("HazeMarksmanshipMCMAction", "", 10.0)
        SetModSettingInt("iPower:Marksmanship", 46)
        SetModSettingInt("iOverheatStyle:Marksmanship", 1)
        SetModSettingInt("iCurtainStyle:Marksmanship", 1)
        SetModSettingInt("iDeadEyeStyle:Marksmanship", 1)
        SetModSettingFloat("fNoticeTop:Marksmanship", 72.0)
        SetModSettingFloat("fNoticeSize:Marksmanship", 18.0)
        SetModSettingBool("bNoticePersistent:Marksmanship", True)
    EndIf
    SetModSettingInt("iHipAssault:ClassCrosshair", 0)
    SetModSettingInt("iHipSMG:ClassCrosshair", 0)
    SetModSettingInt("iHipPistol:ClassCrosshair", 0)
    SetModSettingInt("iHipDMR:ClassCrosshair", 0)
    SetModSettingInt("iHipSniper:ClassCrosshair", 0)
    SetModSettingInt("iHipShotgun:ClassCrosshair", 0)
    SetModSettingInt("iADSAssault:ClassCrosshair", 0)
    SetModSettingInt("iADSSMG:ClassCrosshair", 0)
    SetModSettingInt("iADSPistol:ClassCrosshair", 0)
    SetModSettingInt("iADSDMR:ClassCrosshair", 0)
    SetModSettingInt("iADSSniper:ClassCrosshair", 0)
    SetModSettingInt("iADSShotgun:ClassCrosshair", 0)
    SetModSettingFloat("fHipScaleAssault:ClassCrosshair", 0.0)
    SetModSettingFloat("fHipScaleSMG:ClassCrosshair", 0.0)
    SetModSettingFloat("fHipScalePistol:ClassCrosshair", 0.0)
    SetModSettingFloat("fHipScaleDMR:ClassCrosshair", 0.0)
    SetModSettingFloat("fHipScaleSniper:ClassCrosshair", 0.0)
    SetModSettingFloat("fHipScaleShotgun:ClassCrosshair", 0.0)
    SetModSettingFloat("fADSScaleAssault:ClassCrosshair", 0.0)
    SetModSettingFloat("fADSScaleSMG:ClassCrosshair", 0.0)
    SetModSettingFloat("fADSScalePistol:ClassCrosshair", 0.0)
    SetModSettingFloat("fADSScaleDMR:ClassCrosshair", 0.0)
    SetModSettingFloat("fADSScaleSniper:ClassCrosshair", 0.0)
    SetModSettingFloat("fADSScaleShotgun:ClassCrosshair", 0.0)
    ; settings added after the first ResetDefaults (values = settings.ini defaults)
    SetModSettingInt("iModMenu:Keys", 21)
    SetModSettingFloat("fRecovery:Recoil", 0.0)
    SetModSettingBool("bEnabled:EquipMove", True)
    SetModSettingBool("bAutoAfterShot:Cycle", True)
    SetModSettingBool("bEnabled:WeaponRest", True)
    SetModSettingBool("bCantedFire:Akimbo", True)
    SetModSettingBool("bLogs:Diagnostics", False)
    SetModSettingBool("bFirstPerson:AimLock", True)
    SetModSettingBool("bThirdPerson:AimLock", True)
    SetModSettingBool("bEnabled:AimPredict", True)
    SetModSettingBool("bEnabled:AutoPressOwned", True)
    SetModSettingBool("bEnabled:SightCalibration", False)
    SetModSettingBool("bEnabled:AdsEyeRelief", True)
    SetModSettingFloat("fDistance:AdsEyeRelief", 12.0)
    SetModSettingFloat("fSightDistance:AdsEyeRelief", 12.0)
    SetModSettingInt("iModeKey:SightCalibration", 37)
    SetModSettingBool("bEnabled:ShoulderAds", True)
    SetModSettingBool("bEnabled:FixedAdsReticle1P", True)
    SetModSettingBool("bEnabled:HitMarker", True)
    SetModSettingBool("bKill:HitMarker", True)
    SetModSettingBool("bHeadshot:HitMarker", True)
    SetModSettingBool("bScope:HitMarker", True)
    SetModSettingFloat("fScale:HitMarker", 1.0)
    SetModSettingFloat("fOpacity:HitMarker", 100.0)
    SetModSettingFloat("fKillScale:HitMarker", 1.0)
    SetModSettingFloat("fKillOpacity:HitMarker", 100.0)
    SetModSettingBool("bEnabled:Casings", True)
    SetModSettingInt("iMaxCount:Casings", 12)
    SetModSettingFloat("fLifetime:Casings", 10.0)
    SetModSettingBool("bMagazineDrop:Casings", True)
    SetModSettingInt("iMagazineMaxCount:Casings", 4)
    SetModSettingFloat("fMagazineLifetime:Casings", 10.0)
    ; N1: NPC gun AI
    SetModSettingBool("bEnabled:NpcGun", True)
    SetModSettingInt("iAmmoMode:NpcGun", 0)
    SetModSettingFloat("fSpread:NpcGun", 2.0)
    SetModSettingFloat("fSpreadFollower:NpcGun", 2.0)
    SetModSettingInt("iMaxActors:NpcGun", 24)
    SetModSettingBool("bPartMotion:NpcGun", False)
    SetModSettingBool("bMagazines:NpcGun", False)
    SetModSettingBool("bCasings:NpcGun", False)
    ; N2: HUD style presets
    SetModSettingInt("iStyle:HUD", 0)
    SetModSettingInt("iStyle:HitMarker", 0)
    Apply()
    RefreshMenu()
EndFunction

String Property CompatSmooth Auto
; Keep the serialized property name; it now shows native CIF/Haze status.
String Property CompatALD Auto
String Property CompatIED Auto
String Property CompatRyn Auto
String Property CompatAppearance Auto

Bool Property SSLInstalled Auto
; Haze's Supplies settings need the optional skill module (skill level source).
Bool Property MarksmanshipInstalled Auto
; a gun pack is loaded (the pack-only ADS options are greyed out without one).
Bool Property PackInstalled Auto
; Retain the serialized field for existing saves; no menu or runtime reads it.
Bool Property BoltCrosshairAvailable Auto

Function UpdateCompatibility()
    SSLInstalled = Game.IsPluginInstalled("Haze_Arsenal_Marksmanship_SSL.esp")
    MarksmanshipInstalled = Game.IsPluginInstalled("Haze_Arsenal_Marksmanship.esp")
    PackInstalled = UFGN_Settings.CompatibilityStatus(6) == "1"
    CompatSmooth = UFGN_Settings.CompatibilityStatus(0)
    CompatALD = UFGN_Settings.CompatibilityStatus(1)
    CompatIED = UFGN_Settings.CompatibilityStatus(2)
    CompatRyn = UFGN_Settings.CompatibilityStatus(3)
    CompatAppearance = UFGN_Settings.CompatibilityStatus(4)
EndFunction

Event OnConfigOpen()
    CancelHazeResetConfirmation()
    UpdateCompatibility()
    UpdateMarksmanshipPage()
    SendModEvent("HazeMarksmanshipMCMAction", "", 8.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 9.0)
    SendModEvent("HazeMarksmanshipMCMAction", "", 10.0)
EndEvent

Event OnPageSelect(String a_page)
    If a_page != "사격술"
        CancelHazeResetConfirmation()
    EndIf
    If a_page == "모드 상태•유지•보수" || a_page == "부위별 데미지"
        UpdateCompatibility()
    EndIf
EndEvent

Function RefreshCompatibility()
    UpdateCompatibility()
    RefreshMenu()
EndFunction

Function CompatibilityDetails()
    Debug.MessageBox(UFGN_Settings.CompatibilityStatus(5))
EndFunction

; Only the optional patch supplies the matching JSON page. No ESP dependency
; or native call to the optional skill module is required by the main script.
Function UpdateMarksmanshipPage()
    ; Rebuild page names on init/reload/open; settings IDs and values stay intact.
    ; keep this list in step with config.json pages (히트마커 was missing, so its tab never showed).
    If Game.IsPluginInstalled("Haze_Arsenal_Marksmanship.esp")
        Pages = new String[13]
        Pages[0] = "Haze HUD 설정"
        Pages[1] = "크로스헤어"
        Pages[2] = "키 설정"
        Pages[3] = "모드 기본 설정"
        Pages[4] = "정조준"
        Pages[5] = "정조준 - 저격소총"
        Pages[6] = "정조준 감도"
        Pages[7] = "부위별 데미지"
        Pages[8] = "사격술"
        Pages[9] = "소리 설정"
        Pages[10] = "히트마커"
        Pages[11] = "탄피 연출"
        Pages[12] = "모드 상태•유지•보수"
    Else
        Pages = new String[12]
        Pages[0] = "Haze HUD 설정"
        Pages[1] = "크로스헤어"
        Pages[2] = "키 설정"
        Pages[3] = "모드 기본 설정"
        Pages[4] = "정조준"
        Pages[5] = "정조준 - 저격소총"
        Pages[6] = "정조준 감도"
        Pages[7] = "부위별 데미지"
        Pages[8] = "소리 설정"
        Pages[9] = "히트마커"
        Pages[10] = "탄피 연출"
        Pages[11] = "모드 상태•유지•보수"
    EndIf
EndFunction

Function MarksmanshipAction(Int actionID)
    If !Game.IsPluginInstalled("Haze_Arsenal_Marksmanship.esp")
        Debug.MessageBox("사격술 패치가 활성화되어 있지 않습니다.")
        Return
    EndIf
    If actionID == 1
        If UFGN_Settings.RequestMarksmanshipMenu()
            Debug.MessageBox("MCM을 닫으면 사격술 트리가 열립니다.")
        Else
            Debug.MessageBox(UFGN_Settings.MarksmanshipIntegrationStatus())
        EndIf
        Return
    ElseIf actionID == 2
        Debug.MessageBox(UFGN_Settings.MarksmanshipIntegrationStatus())
        UFGN_Settings.WriteReport()
        Return
    EndIf
    If actionID == 5
        ConfirmHazePerkReset()
        Return
    EndIf
    SendModEvent("HazeMarksmanshipMCMAction", "", actionID as Float)
EndFunction


; Acknowledge the game-thread validation, not just the stored MCM selection.
; A late reply for an older selection must never erase a newer selection.
Function OnHazeADSMeleeKeyApplied(String eventName, String reason, Float requested, Form sender)
    Int key = requested as Int
    If GetModSettingInt("iMelee:ADS") != key
        Return
    EndIf
    If reason != ""
        SetModSettingInt("iMelee:ADS", -1)
        Debug.Notification("근접공격 키 적용 안 됨: " + reason)
    EndIf
    Debug.Trace("[HazeADS] melee key requested=" + key + " result=" + reason)
    RefreshMenu()
EndFunction
