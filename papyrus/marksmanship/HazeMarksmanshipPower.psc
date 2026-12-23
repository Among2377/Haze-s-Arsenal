Scriptname HazeMarksmanshipPower extends ActiveMagicEffect
Int Property PowerID Auto
Event OnEffectStart(Actor target, Actor caster)
    If target == Game.GetPlayer() && caster == target
        HazeMarksmanshipNative.Activate(PowerID)
    EndIf
EndEvent
