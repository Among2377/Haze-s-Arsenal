Scriptname Haze_TIF_002642 extends TopicInfo Hidden
; Haze joins the player as a vanilla follower (Skyrim DialogueFollower).
; PotentialFollowerFaction keeps the vanilla "follow me" topic for later (no new roll after the first yes);
; her combat values come from her NPC_ record (vanilla hireling values), the same at the shop and as a follower.
Function Fragment_0(ObjectReference akSpeakerRef)
 Actor haze = akSpeakerRef as Actor
 if !haze
  return
 endif
 Faction potential = Game.GetFormFromFile(0x05C84D, "Skyrim.esm") as Faction
 if potential
  haze.AddToFaction(potential)
 endif
 DialogueFollowerScript follower = Game.GetFormFromFile(0x0750BA, "Skyrim.esm") as DialogueFollowerScript
 if follower
  follower.SetFollower(haze)
 endif
EndFunction
