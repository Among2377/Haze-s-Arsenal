Scriptname Haze_TIF_002615 extends TopicInfo Hidden
; INFO 002615 end fragment: after its final spoken response, without another line.
Function Fragment_0(ObjectReference akSpeakerRef)
 if akSpeakerRef == Game.GetFormFromFile(0x2208, "Haze_Arsenal.esp")
  Haze_Story.GiveIntroGift()
 endif
EndFunction
