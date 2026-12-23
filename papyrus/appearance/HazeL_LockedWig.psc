Scriptname HazeL_LockedWig extends Actor

Armor Property FixedWig Auto
bool maintaining = false
int wardrobeRevision = 0
int bodyRevision = 0

Function MigrateWardrobe()
    if wardrobeRevision >= 1
        return
    endif
    ; Preserve either already-installed plugin name. The ESP bytes are identical.
    String patchName = "Haze_Arsenal_HazeRe.esp"
    if !Game.IsPluginInstalled(patchName)
        patchName = "Haze_Arsenal_LindaAppearance.esp"
    endif
    Outfit newOutfit = Game.GetFormFromFile(0x920, patchName) as Outfit
    if !newOutfit
        return
    endif
    SetOutfit(newOutfit, false)
    ; Only the twelve private Linda clothing items. Keep weapons/ammo/quest items.
    int oldID = 0x836
    while oldID <= 0x841
        Form oldItem = Game.GetFormFromFile(oldID, patchName)
        if oldItem
            int count = GetItemCount(oldItem)
            if count > 0
                RemoveItem(oldItem, count, true)
            endif
        endif
        oldID += 1
    endwhile
    int itemID = 0x910
    while itemID <= 0x916
        Armor newItem = Game.GetFormFromFile(itemID, patchName) as Armor
        if newItem
            if GetItemCount(newItem) < 1
                AddItem(newItem, 1, true)
            endif
            EquipItem(newItem, false, true)
        endif
        itemID += 2
    endwhile
    wardrobeRevision = 1
    Debug.Trace("Haze appearance wardrobe 0.17.1 applied: Hermos suit/shoes, RAT tie, MMO headset")
EndFunction

Function InitializeBody()
    if bodyRevision >= 1 || Game.GetModByName("OBody.esp") == 255
        return
    endif
    ; One-time migration of old random assignments. Missing preset must NOT randomize.
    if OBodyNative.AssignPresetToActor(self, "Haze - Linda Base (UBE)", true, false)
        bodyRevision = 1
        Debug.Trace("Haze appearance: Linda base UBE preset assigned")
    else
        Debug.Trace("Haze appearance: named UBE preset unavailable; preserving current body")
    endif
EndFunction

Function MaintainWig()
    if maintaining || !FixedWig || !Is3DLoaded()
        return
    endif
    maintaining = true
    MigrateWardrobe()
    InitializeBody()
    if GetItemCount(FixedWig) < 1
        AddItem(FixedWig, 1, true)
    endif
    if !IsEquipped(FixedWig)
        EquipItem(FixedWig, true, true)
    endif
    maintaining = false
EndFunction

Event OnInit()
    MaintainWig()
EndEvent

Event OnLoad()
    MaintainWig()
EndEvent

Event OnCellAttach()
    MaintainWig()
EndEvent

Event OnObjectUnequipped(Form akBaseObject, ObjectReference akReference)
    if akBaseObject == FixedWig && !maintaining
        RegisterForSingleUpdate(0.2)
    endif
EndEvent

Event OnUpdate()
    MaintainWig()
EndEvent
