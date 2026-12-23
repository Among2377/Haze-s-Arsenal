Scriptname Haze_StoryBridge Hidden

; Keep executable Papyrus separate from the native API type.
Function Protect() global
 Actor haze = Game.GetFormFromFile(0x2208, "Haze_Arsenal.esp") as Actor
 if haze
  haze.SetRelationshipRank(Game.GetPlayer(), 4)
  haze.IgnoreFriendlyHits(true)
  ; no Aggression / Assistance writes and no StopCombat - Haze fights like a vanilla
  ; follower with the values of her NPC_ record (Haze_Arsenal.esp 002200 AIDT), at her shop too.
 endif
EndFunction

Function StartDialogue() global
 Quest dialogue = Game.GetFormFromFile(0x2304, "Haze_Arsenal.esp") as Quest
 if !dialogue
  Haze_Story.Trace("Dialogue quest form missing")
  return
 endif
 if !dialogue.IsRunning() && !dialogue.IsStarting()
  Haze_Story.Trace("Dialogue Start requested")
  bool started = dialogue.Start()
  Haze_Story.Trace("Dialogue Start returned " + started)
 endif
EndFunction

Function Sync() global
 int target = Haze_Story.GetStoryStage()
 if target < 10 || Haze_Story.IsMigration()
  return
 endif
 Quest intro = Game.GetFormFromFile(0x2303, "Haze_Arsenal.esp") as Quest
 if !intro
  Haze_Story.Trace("Intro quest form missing")
  return
 endif
 if intro.IsCompleted()
  return
 endif
 if !intro.IsRunning()
  Haze_Story.Trace("Intro Start requested; target=" + target)
  bool started = intro.Start()
  Haze_Story.Trace("Intro Start returned " + started)
  if !started
   return
  endif
 endif
 ; Optional targets cannot veto quest startup. Bind the exact existing refs now.
 ReferenceAlias innAlias = intro.GetAlias(0) as ReferenceAlias
 ReferenceAlias hazeAlias = intro.GetAlias(1) as ReferenceAlias
 ObjectReference innRef = Game.GetFormFromFile(0x2207, "Haze_Arsenal.esp") as ObjectReference
 ObjectReference hazeRef = Game.GetFormFromFile(0x2208, "Haze_Arsenal.esp") as ObjectReference
 if innAlias && innRef
  if innAlias.GetReference() != innRef
   innAlias.ForceRefTo(innRef)
   Haze_Story.Trace("Intro inn target assigned=" + innAlias.GetReference())
  endif
 else
  Haze_Story.Trace("Intro inn target missing; journal remains available")
 endif
 if hazeAlias && hazeRef
  if hazeAlias.GetReference() != hazeRef
   hazeAlias.ForceRefTo(hazeRef)
   Haze_Story.Trace("Intro Haze target assigned=" + hazeAlias.GetReference())
  endif
 else
  Haze_Story.Trace("Intro Haze target missing; journal remains available")
 endif
 target = Haze_Story.GetStoryStage()
 if target < 10 || Haze_Story.IsMigration()
  return
 endif
 if intro.GetCurrentStageID() < target
  Haze_Story.Trace("Intro SetCurrentStageID requested=" + target)
  bool applied = intro.SetCurrentStageID(target)
  Haze_Story.Trace("Intro SetCurrentStageID returned " + applied)
  if !applied
   return
  endif
 endif
 target = Haze_Story.GetStoryStage()
 if target == 10
  if !intro.IsObjectiveDisplayed(10)
   intro.SetObjectiveDisplayed(10)
   intro.SetActive(true)
   Haze_Story.Trace("Intro objective 10 displayed; actual stage=" + intro.GetCurrentStageID())
  endif
 elseif target == 20
  intro.SetObjectiveCompleted(10)
  if !intro.IsObjectiveDisplayed(20)
   intro.SetObjectiveDisplayed(20)
   intro.SetActive(true)
   Haze_Story.Trace("Intro objective 20 displayed; actual stage=" + intro.GetCurrentStageID())
  endif
 elseif target == 100
  intro.SetObjectiveCompleted(10)
  intro.SetObjectiveCompleted(20)
  intro.CompleteQuest()
  Haze_Story.Trace("Intro quest complete")
 endif
EndFunction
