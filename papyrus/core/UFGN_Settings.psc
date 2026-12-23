Scriptname UFGN_Settings Hidden Native
Function ApplySettings(Float[] values) Global Native
String Function Status() Global Native
Function RecoverEquippedMagazine(Weapon equippedGun) Global Native
Bool Function RequestMarksmanshipMenu() Global Native
String Function MarksmanshipIntegrationStatus() Global Native
; Owned native MessageBox confirmation. Existing Boolean API stays compatible.
Int Function BeginPerkResetConfirmation() Global Native
Int Function PerkResetConfirmationStatus(Int ticket) Global Native
Bool Function ConsumePerkResetConfirmation(Int ticket, Bool accepted) Global Native
Function CancelOwnedPerkResetConfirmation(Int ticket) Global Native
Bool Function RequestPerkResetConfirmation() Global Native
Bool Function PerkResetConfirmationShown() Global Native
Bool Function PerkResetConfirmationFailed() Global Native
Bool Function ConsumePerkResetConfirmationResult(String callbackTicket, Float result) Global Native
Function CancelPerkResetConfirmation() Global Native
Function WriteReport() Global Native
String Function CompatibilityStatus(Int kind) Global Native

Bool Function BoltCrosshairAvailable() Global Native
Function SetBoltCrosshairAppearance(Int style, Float scale) Global Native

; 0.99.5 transient third-person ADS state (independent of the pose-tail global).
Bool Function IsThirdPersonAiming() Global Native
