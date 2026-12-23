Scriptname Haze_TIF_002643 extends TopicInfo Hidden
; Haze says no - the recruit topic hides for
; 7 game days (GLOB HazeRecruitRetryDay 002306 compared with GameDaysPassed in the topic's conditions).
Function Fragment_0(ObjectReference akSpeakerRef)
 GlobalVariable retry = Game.GetFormFromFile(0x2306, "Haze_Arsenal.esp") as GlobalVariable
 if retry
  retry.SetValue(Utility.GetCurrentGameTime() + 7.0)
 endif
EndFunction
