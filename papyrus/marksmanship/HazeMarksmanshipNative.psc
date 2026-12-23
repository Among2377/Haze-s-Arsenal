Scriptname HazeMarksmanshipNative Hidden Native
; 0: match currently equipped Haze gun; 1: Overheat; 2: Curtain Call; 3: Dead Eye.
Function Activate(Int power = 0) Global Native
; Activation sounds only. Percentages 0..100; 0 mutes without disabling powers.
Function SetActivationVolumes(Float overheat, Float curtain, Float deadEye) Global Native
; A=0, B=1 (default), C=2, None=3. Does not change any game's crosshair.
Function SetHUDStyles(Int overheat, Int curtain, Int deadEye) Global Native
; Both=0 (default), center=1, engine notification=2, disabled=3.
Function SetNotificationMode(Int mode) Global Native

Function SetSoundVolumes(Float overheat, Float curtain, Float deadEye, Float failure, Float charge, Float shot, Float finale) global native
