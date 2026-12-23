Scriptname Haze_Story Hidden Native

int Function GetStoryStage() global native
bool Function IsMigration() global native
Function CompleteIntro() global native
Function GiveIntroGift() global native
Function UnlockSilver() global native
Function Trace(string message) global native

Function Protect() global
 Actor haze = Game.GetFormFromFile(0x2208, "Haze_Arsenal.esp") as Actor
 if haze
  haze.SetRelationshipRank(Game.GetPlayer(), 4)
  haze.IgnoreFriendlyHits(true)
  haze.SetActorValue("Aggression", 0)
  haze.SetActorValue("Assistance", 0)
  if haze.IsInCombat()
   haze.StopCombat()
   haze.StopCombatAlarm()
  endif
 endif
EndFunction

Function Sync() global
 int target = GetStoryStage()
 if target < 0
  return
 endif
 Quest dialogue = Game.GetFormFromFile(0x2304, "Haze_Arsenal.esp") as Quest
 if !dialogue.IsRunning() && !dialogue.IsStarting()
  dialogue.Start()
 endif
 Quest intro = Game.GetFormFromFile(0x2303, "Haze_Arsenal.esp") as Quest
 if IsMigration()
  ; Existing users skip the journal entirely, without replaying quest notifications.
  return
 endif
 if target >= 10 && !intro.IsCompleted()
  bool changed = intro.GetStage() < target
  if changed
   intro.SetStage(target)
  endif
  ; Re-read native state after latent SetStage: no old task may regress objectives.
  target = GetStoryStage()
  if target == 10
   intro.SetObjectiveDisplayed(10)
   if changed
    intro.SetActive()
   endif
  elseif target == 20
   intro.SetObjectiveCompleted(10)
   intro.SetObjectiveDisplayed(20)
   if changed
    intro.SetActive()
   endif
  elseif target == 100
   intro.SetObjectiveCompleted(10)
   intro.SetObjectiveCompleted(20)
   intro.CompleteQuest()
  endif
 endif
EndFunction
