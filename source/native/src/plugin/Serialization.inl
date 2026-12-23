constexpr std::uint32_t akimboLeftRecord=0x48414B4C; // HAKL, one left magazine per base-form owner
struct Saved {std::uint32_t gunID;std::int32_t loaded;std::uint32_t sequence,shots,fault;};
struct SavedV2 {Saved magazine;std::uint32_t ammoID;};
struct SavedV3 {SavedV2 v2;std::uint32_t needsCycle;};
static_assert(sizeof(Saved)==20&&sizeof(SavedV2)==24&&sizeof(SavedV3)==28);
void save(SKSE::SerializationInterface* s) {
    requireMain("save");   // thread contract evidence (log only)
    hazeThreadProbe::sampleSave();   // save thread + VM frozen flag (diagnostic)
    std::scoped_lock guard(lock);
    hazeStory::save(s); // preserve an explicit unstarted marker even when gameplay never became ready
    if(!ready){ // shop receipts also survive a partial-core/missing-ammo session
        // (1.0): so do the loaded modification records and magazines - nothing plays in such a session, so
        // what load() restored is what is written back (dropping the records lost them for good with this save).
        hazeMerchant::save(s);hazeModRuntime::save(s,{});
        // 1.0 final review: the supply record restored by load() is written back too (same records and order as
        // a ready save). The marksmanship calls write nothing here: hazeSkill::init (level, modules) runs only once the core is ready
        // - harmless, kept so both paths call the same savers.
        hazeNpc::save(s);hazeSupply::save(s);hazeSkill::save(s);hazeSkill::saveEffects(s);hazeSkill::saveShotgunCooldowns(s);
        unsigned written=0;
        for(std::size_t i=0;i<guns.size();++i){
            const auto bound=magazineAmmo[i]?magazineAmmo[i]:normalAmmo;if(!guns[i]||!bound)continue;
            const auto& m=ledger[i];
            SavedV3 v3{{{guns[i]->GetFormID(),m.loaded,m.sequence,m.shots,m.fault?1u:0u},bound->GetFormID()},(m.needsCycle?1u:0u)|(m.cycleBlocked?2u:0u)|(m.needsCycle&&m.afterLoadOwed?4u:0u)};
            if(s->OpenRecord(recordID,4)&&s->WriteRecordData(&v3,sizeof(v3)))++written;
            if(hazeAkimbo::weapon(profileRow(i).id)){
                hazeAkimbo::SavedLeft left{guns[i]->GetFormID(),hazeAkimbo::saveMagazine(leftLedger[i]),bound->GetFormID()};
                if(s->OpenRecord(akimboLeftRecord,1))s->WriteRecordData(&left,sizeof(left));
            }
        }
        SKSE::log::warn("Saved while the Haze core is not ready: modification records and {} magazine(s) written back as loaded",written);
        return;
    }
    // final settle — a VM-claimed shot is committed and an unclaimed one revoked, so
    // no AuthorizeShot can succeed after this point whatever the engine does with the VM during a save. Then the save
    // records the in-flight committed shot as completed (ShotSave.h: pump/bolt obligation, deferred overflow trim).
    // Only the recorded copy changes; the live magazine and its later completion are untouched.
    if(akimboPreparation.active||akimboBurst.active){clearAkimboPreparation();akimboPresses.clear();}
    settleArmed(true);
    const bool knownWorkingWeapon=activeIndex<guns.size()&&gun&&gun==guns[activeIndex];
    const bool leftHand=activeHand==hazeAkimbo::Hand::left;
    auto savedMagazine=mag;
    hazeModRuntime::WorkingMagazineView instanceView;
    if(knownWorkingWeapon){
        const auto action=pumpWeapon()?ufg::CycleAction::pump:
            profileRow(activeIndex).mode==ufg::FireMode::bolt?ufg::CycleAction::bolt:ufg::CycleAction::none;
        savedMagazine=ufg::savedView(mag,action);
        // R02: a pack gun saved after its proved seat keeps the seated rounds and the owed action.
        if(mag.reloading&&!mag.cycling&&reloadSeated&&reloadKind!=hazeChamber::Reload::normal&&hazeRegistry::packModel(gun)&&!akimboWeapon()){
            const auto r=hazeChamber::afterSeatedCancel(reloadKind,reloadCharged,mag.capacity,hazeAkimbo::available(stock(),akimboOtherLoaded()),mag.chamber());
            savedMagazine.loaded=r.loaded;savedMagazine.needsCycle=r.owed;savedMagazine.cycleBlocked=r.owed;
        }
        if(activeInstance){
            const auto c=effectiveAmmo(activeIndex);
            const auto bound=ammo&&(ammo==standards[c]||ammo==silvers[c])?ammo->GetFormID():0;
            // The working magazine still belongs to the tracked instance if
            // an equipment event has not switched it yet, or hands are empty.
            // ModRuntime also checks the instance ID and its stored weapon.
            instanceView={activeInstance,gun->GetFormID(),bound,&savedMagazine,leftHand};
        }
    }
    hazeModRuntime::save(s,instanceView);
    hazeMerchant::save(s);hazeNpc::save(s);hazeSupply::save(s);
    hazeSkill::save(s);
    hazeSkill::saveEffects(s);hazeSkill::saveShotgunCooldowns(s);
    for(std::size_t i=0;i<guns.size();++i) {
        if(!guns[i])continue; // unused extra slot
        const bool working=knownWorkingWeapon&&!activeInstance&&i==activeIndex;
        const auto& m=working&&!leftHand?savedMagazine:ledger[i];
        Saved data{guns[i]->GetFormID(),m.loaded,m.sequence,m.shots,m.fault?1u:0u};
        SavedV2 v2{data,magazineAmmo[i]?magazineAmmo[i]->GetFormID():normalAmmo->GetFormID()};
        SavedV3 v3{v2,(m.needsCycle?1u:0u)|(m.cycleBlocked?2u:0u)|(m.needsCycle&&m.afterLoadOwed?4u:0u)};   // bit 4 afterload close
        if(!s->OpenRecord(recordID,4)||!s->WriteRecordData(&v3,sizeof(v3)))SKSE::log::error("save failed");
        if(hazeAkimbo::weapon(profileRow(i).id)){
            const auto& left=working&&leftHand?savedMagazine:leftLedger[i];
            hazeAkimbo::SavedLeft savedLeft{guns[i]->GetFormID(),hazeAkimbo::saveMagazine(left),v2.ammoID};
            if(!s->OpenRecord(akimboLeftRecord,1)||!s->WriteRecordData(&savedLeft,sizeof(savedLeft)))SKSE::log::error("akimbo left save failed");
        }
    }
}
void load(SKSE::SerializationInterface* s) {
    cancelSessionStartup();
    requireMain("load");hazeThreadProbe::sample(hazeThreadProbe::load);
    std::scoped_lock guard(lock);std::uint32_t type,version,length;
    ++fireSession;fireCompletions.clear();armedShot.clear();shotTx.clear();publishSession();hazeActionHUD::release();
    shellReload.cancel();shellFeed.clear();shellExit.clear();shellClip={};pumpClip={};shellStarting=shellStartEndPending=shellEndPending=pumpEndPending=shellInsertPending=shellAfterPump=shellHudCompleting=false;
    for(auto& pump:shotgunPumps)pump.restore(hazeShotgun::ActionType::Automatic,false,{});
    akimboReloadProof.clear();akimboPreparation.clear();akimboBurst.clear();akimboPlayback.clear();akimboPresses.clear();akimboReloadChain=akimboReloadNext=false;activeHand=hazeAkimbo::Hand::right;clearAkimboAction();akimboAbilityState.clear();
    resetGunInput();
    refillBonus=0;refillBonusWeapon=0;refillBonusInstance=0;
    deferredPosture.cancel();swallowedSneak.clear();swallowedBash.clear();swallowedCycle.clear();bashPending=bashReleasePending=cycleResumeRequested=false;bashObserve=0;hazeCarry::reset();hazeIEDVisuals::reset();clearDmrPose();
    vanillaAmmo::requested=false;hud::hide();hudStockDirty=true;ballistics::reset();for(std::size_t i=0;i<guns.size();++i)magazineAmmo[i]=standards[effectiveAmmo(i)];
    auto previous=mag.sequence;
    for(auto& m:ledger)m.restore(0,previous,0,false);
    for(auto& m:leftLedger)m.restore(0,previous,0,false);
    held=armed=reloadRequested=soundPending=startPending=false;seatCommitBefore=-1;bumpGeneration();
    hazeStory::reset();hazeMerchant::reset();hazeNpc::reset();hazeSupply::reset();hazeSkill::reset();hazeSkill::resetEffects();hazeModRuntime::reset();
    hazeSkill::audio::clear();hazeSkill::movement::clear();hazeSkill::resetArcheryGraph();
    hazeSkill::refreshRanks();
    // Loading earned overflow uses ownership, not transient CSF readiness.
    for(std::size_t i=0;i<guns.size();++i)ledger[i].chamberLimit=leftLedger[i].chamberLimit=hazeChamber::rounds(chamberTraits(i));   // before any restore (4c)
    for(std::size_t i=0;i<guns.size();++i)ledger[i].overflowLimit=hazeSkill::type(guns[i])==haze::marksmanship::WeaponClass::assault?static_cast<int>(haze::marksmanship::rankValue(hazeSkill::ownedRank(40),hazePerkValues::p40_rounds)):0;
    while(s->GetNextRecordInfo(type,version,length)) {
        hazeStory::observeRecord(type,version,length);
        if(type==hazeSkill::record){hazeSkill::load(s,version,length);continue;}
        if(type==hazeSkill::shotgunRecord){hazeSkill::loadShotgunCooldowns(s,version,length);continue;}
        if(type==hazeSkill::effectsRecord){hazeSkill::loadEffects(s,version,length);continue;}
        if(type==hazeStory::record){hazeStory::load(s,version,length);continue;}
        if(type==hazeSupply::record){hazeSupply::load(s,version,length);continue;}
        if(type==hazeNpc::record){hazeNpc::load(s,version,length);continue;}
        if(type==hazeMerchant::record){hazeMerchant::load(s,version,length);continue;}
        if(type==hazeModRuntime::record){hazeModRuntime::load(s,version,length);continue;}
        if(type==hazeModRuntime::attachRecord){hazeModRuntime::loadAttachments(s,version);continue;}
        if(type==hazeModRuntime::kitRecord){hazeModRuntime::loadKits(s,version);continue;}
        if(type==akimboLeftRecord){
            if(version!=1||length!=sizeof(hazeAkimbo::SavedLeft))continue;
            hazeAkimbo::SavedLeft data{};std::uint32_t resolved=0,resolvedAmmo=0;
            if(s->ReadRecordData(&data,sizeof(data))!=sizeof(data)||!s->ResolveFormID(data.weapon,resolved))continue;
            auto bound=s->ResolveFormID(data.ammo,resolvedAmmo)?RE::TESForm::LookupByID<RE::TESAmmo>(resolvedAmmo):nullptr;
            for(std::size_t i=0;i<guns.size();++i)if(guns[i]&&resolved==guns[i]->GetFormID()&&hazeAkimbo::weapon(profileRow(i).id)){
                const auto c=effectiveAmmo(i);
                const bool proven=bound&&(bound==standards[c]||bound==silvers[c])&&bound==magazineAmmo[i];
                leftLedger[i].capacity=hazeModRuntime::formCapacity(guns[i],profileRow(i).capacity);
                hazeAkimbo::restoreMagazine(leftLedger[i],data.magazine,proven,previous);
            }
            continue;
        }
        if(type!=recordID||!((version==1&&length==sizeof(Saved))||(version==2&&length==sizeof(SavedV2))||((version==3||version==4)&&length==sizeof(SavedV3))))continue;
        Saved data{};std::uint32_t resolved=0;
        if(s->ReadRecordData(&data,sizeof(data))!=sizeof(data)||!s->ResolveFormID(data.gunID,resolved))continue;
        RE::TESAmmo* bound=standards[0];
        if(version>=2){std::uint32_t savedAmmo=0,resolvedAmmo=0;if(s->ReadRecordData(&savedAmmo,4)!=4||!s->ResolveFormID(savedAmmo,resolvedAmmo))bound=nullptr;else bound=RE::TESForm::LookupByID<RE::TESAmmo>(resolvedAmmo);}
        std::uint32_t needsCycle=0;if(version>=3&&s->ReadRecordData(&needsCycle,4)!=4)continue;
        for(std::size_t i=0;i<guns.size();++i)if(guns[i]&&resolved==guns[i]->GetFormID()) {
            auto c=effectiveAmmo(i);
            if(version==1)bound=standards[c];
            if(bound!=standards[c]&&bound!=silvers[c])bound=nullptr;
            ledger[i].restore(bound?data.loaded:0,std::max(data.sequence,previous),data.shots,data.fault!=0,(needsCycle&1)!=0&&(profileRow(i).mode==ufg::FireMode::bolt||hazeChamber::chargeAction(chamberTraits(i))),version>=4&&(needsCycle&2)!=0);magazineAmmo[i]=bound?bound:standards[c];
            ledger[i].afterLoadOwed=ledger[i].needsCycle&&(needsCycle&4)!=0;
            if(hazeShotgun::pumpAction(shotgunOfSlot(i))){
                ledger[i].needsCycle=bound&&(needsCycle&1)!=0;
                ledger[i].cycleBlocked=ledger[i].needsCycle&&version>=4&&(needsCycle&2)!=0;
                shotgunPumps[i].restore(hazeShotgun::ActionType::Pump,ledger[i].needsCycle,
                    {fireSession,guns[i]->GetFormID(),hazeShotgun::View::FirstPerson,false});
            }
        }
    }
    activeIndex=0;activeInstance=0;gun=guns[0];mag=ledger[0];normalAmmo=standards[0];activeSilver=silvers[0];caliber=calibers[0];ammo=magazineAmmo[0];
    for(auto& m:ledger)mag.sequence=std::max(mag.sequence,m.sequence);
    for(auto& m:leftLedger)mag.sequence=std::max(mag.sequence,m.sequence);
}
void revert(SKSE::SerializationInterface*) {
    cancelSessionStartup();
    owedCount=0;owedAmmo=nullptr;   // a load drops the owed rounds (that session's inventory is gone)
    ownedShotRecovery={};   // F8: no owed-shot cleanup crosses a load
    requireMain("revert");hazeThreadProbe::sample(hazeThreadProbe::revert);
    std::scoped_lock guard(lock);
    ++fireSession;fireCompletions.clear();armedShot.clear();shotTx.clear();publishSession();hazeActionHUD::release();
    shellReload.cancel();shellFeed.clear();shellExit.clear();shellClip={};pumpClip={};shellStarting=shellStartEndPending=shellEndPending=pumpEndPending=shellInsertPending=shellAfterPump=shellHudCompleting=false;
    for(auto& pump:shotgunPumps)pump.restore(hazeShotgun::ActionType::Automatic,false,{});
    akimboReloadProof.clear();akimboPreparation.clear();akimboBurst.clear();akimboPlayback.clear();akimboPresses.clear();akimboReloadChain=akimboReloadNext=false;activeHand=hazeAkimbo::Hand::right;clearAkimboAction();akimboAbilityState.clear();
    resetGunInput();
    refillBonus=0;refillBonusWeapon=0;refillBonusInstance=0;
    hazeSkill::reset();
    hazeSkill::resetEffects();
    hazeSkill::audio::clear();hazeSkill::movement::clear();hazeSkill::resetArcheryGraph();
    session=false;publishSession();overheatAudioTestRequested=false;hazeStory::reset();hazeMerchant::reset();hazeNpc::reset();hazeSupply::reset();
    deferredPosture.cancel();swallowedSneak.clear();swallowedBash.clear();swallowedCycle.clear();bashPending=bashReleasePending=cycleResumeRequested=false;bashObserve=0;hazeCarry::reset();hazeIEDVisuals::reset();clearDmrPose();
    vanillaAmmo::requested=false;
    hud::hide();hudStockDirty=true;
    for(auto& m:ledger)m.restore(0,mag.sequence,0,false);
    for(auto& m:leftLedger)m.restore(0,mag.sequence,0,false);
    hazeModRuntime::reset();activeInstance=0;
    activeIndex=0;mag=ledger[0];gun=guns[0];normalAmmo=standards[0];activeSilver=silvers[0];caliber=calibers[0];for(std::size_t i=0;i<guns.size();++i)magazineAmmo[i]=standards[effectiveAmmo(i)];ammo=normalAmmo;ballistics::reset();trigger={};
    held=armed=reloadRequested=soundPending=startPending=false;seatCommitBefore=-1;bumpGeneration();
    adsCycleHold=boltWaitArmed=false;   // review L7
    afterLoadCycleActive=0;shellLoadedAtStart=-1;shellChargePending=false;adsZoomReturn.reset();
    drawCycleWasDrawn=false;mcm::sightCalibrationMode.store(false);offMainWarnings.store(0);hazePerf::slowFrameLogs=0;   // L1 / L19 (2)
    clearSpin();   // a load starts idle
}
