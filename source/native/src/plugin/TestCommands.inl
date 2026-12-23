void stopSound();
#ifdef HAZE_DEVELOPMENT_COMMANDS
bool spawnTest(int kind,float health) {
    auto d=RE::TESDataHandler::GetSingleton();auto base=d->LookupForm<RE::TESNPC>(kind==1?0x820:0x821,plugin);
    auto console=RE::ConsoleLog::GetSingleton();if(!base){if(console)console->Print("UFG: test actor base missing");return false;}
    auto pos=player()->GetPosition();float yaw=player()->GetAngleZ();float side=kind==1?-70.f:70.f;
    pos.x+=std::sin(yaw)*250.f+std::cos(yaw)*side;pos.y+=std::cos(yaw)*250.f-std::sin(yaw)*side;
    // Create at the final position; do not teleport a newly initializing actor.
    auto handle=d->CreateReferenceAtLocation(base,pos,player()->GetAngle(),player()->GetParentCell(),player()->GetWorldspace(),nullptr,nullptr,RE::ObjectRefHandle(),false,true);
    auto ref=handle.get();auto a=ref?ref->As<RE::Actor>():nullptr;
    if(!a){if(console)console->Print("UFG: target spawn failed");return false;}
    a->SetBaseActorValue(RE::ActorValue::kHealth,health);
    a->SetBaseActorValue(RE::ActorValue::kHealRate,0);
    a->SetBaseActorValue(RE::ActorValue::kHealRateMult,0);
    a->SetBaseActorValue(RE::ActorValue::kDamageResist,0);
    a->RestoreActorValue(RE::ActorValue::kHealth,100000.f);
    if(console)console->Print("UFG %s target: ref %08X; HP %.2f. Select using prid %08X; change HP using forceav health <number>.",kind==1?"Human":"Undead",a->GetFormID(),a->GetActorValue(RE::ActorValue::kHealth),a->GetFormID());
    SKSE::log::info("Test target kind={} ref={:08X} health={:.3f}",kind,a->GetFormID(),a->GetActorValue(RE::ActorValue::kHealth));
    return true;
}
#endif
#ifdef HAZE_TEST_DIAG
// N1 test (test with spawned NPCs; test builds only - HAZE_TEST_DIAG OFF drops all of it,
// no test plugin or asset exists). Wootest 22 <v>: 1 hostile bandit + the held Haze gun + token, 2 hostile bandit + the gun
// without book / token (must not fire it), 3 friendly gunner with the book + a hostile melee bandit for it to fight,
// 0 status + remove every spawned test NPC. The gun is the player's equipped Haze gun (its current ammunition), else HK416.
std::vector<RE::ObjectRefHandle> npcTestSpawns;
RE::Actor* npcTestSpawn(RE::TESNPC* base,float forward,float side){
    auto d=RE::TESDataHandler::GetSingleton();auto pos=player()->GetPosition();const float yaw=player()->GetAngleZ();
    pos.x+=std::sin(yaw)*forward+std::cos(yaw)*side;pos.y+=std::cos(yaw)*forward-std::sin(yaw)*side;
    auto handle=d->CreateReferenceAtLocation(base,pos,player()->GetAngle(),player()->GetParentCell(),player()->GetWorldspace(),nullptr,nullptr,RE::ObjectRefHandle(),false,true);
    auto ref=handle.get();auto a=ref?ref->As<RE::Actor>():nullptr;if(a)npcTestSpawns.push_back(handle);return a;
}
bool npcGunTest(int variant){
    auto console=RE::ConsoleLog::GetSingleton();auto d=RE::TESDataHandler::GetSingleton();
    if(variant==0){
        hazeNpc::report();unsigned removed=0;
        for(auto& h:npcTestSpawns)if(auto r=h.get()){r->Disable();r->SetDelete(true);++removed;}
        npcTestSpawns.clear();if(console)console->Print("Haze NPC test: %u spawned test NPC(s) removed.",removed);return true;
    }
    auto bandit=d->LookupForm<RE::TESNPC>(0x1BCD8,"Skyrim.esm");auto banditFaction=d->LookupForm<RE::TESFaction>(0x1BCC0,"Skyrim.esm");
    auto playerFaction=d->LookupForm<RE::TESFaction>(0xDB1,"Skyrim.esm");
    if(!bandit||!banditFaction||!playerFaction){if(console)console->Print("Haze NPC test: Skyrim.esm bandit / factions missing");return false;}
    auto weapon=hazeNpc::held(player());auto round=player()->GetCurrentAmmo();
    if(!hazeNpc::hazeGunForm(weapon)||!round||!combat::bullets.contains(round)){
        weapon=d->LookupForm<RE::TESObjectWEAP>(hazeGun::npcGun(),"Haze_Arsenal.esp");round=d->LookupForm<RE::TESAmmo>(hazeAmmo::standard(0),"Haze_Arsenal.esp");
    }
    if(!weapon||!round){if(console)console->Print("Haze NPC test: Haze gun / ammunition missing");return false;}
    auto gunner=npcTestSpawn(bandit,variant==3?200.f:900.f,variant==2?150.f:-150.f);
    if(!gunner){if(console)console->Print("Haze NPC test: spawn failed");return false;}
    const auto spec=hazeNpc::specOf(weapon);const int rounds=std::max(120,spec?3*spec->capacity:0);   // V8: three magazines (a minigun was dry after 120)
    gunner->AddObjectToContainer(weapon,nullptr,1,nullptr);gunner->AddObjectToContainer(round,nullptr,rounds,nullptr);
    if(variant==1)gunner->AddObjectToContainer(hazeNpc::token,nullptr,1,nullptr);
    if(variant==3){
        // (test: the "friendly" gunner attacked the player): really leave the bandit faction, join the player's,
        // unaggressive + teammate (it fights the player's enemies, never the player); again next frame after the spawn settles.
        gunner->AddObjectToContainer(hazeNpc::guide,nullptr,1,nullptr);
        auto befriend=[banditFaction,playerFaction](RE::Actor* g){
            g->RemoveFromFaction(banditFaction);g->AddToFaction(playerFaction,0);g->AsActorValueOwner()->SetBaseActorValue(RE::ActorValue::kAggression,0.f);
            if(!g->GetActorRuntimeData().boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate)){g->GetActorRuntimeData().boolBits.set(RE::Actor::BOOL_BITS::kPlayerTeammate);++player()->GetPlayerRuntimeData().teammateCount;}
            g->StopCombat();
        };
        befriend(gunner);const auto handle=gunner->GetHandle();
        SKSE::GetTaskInterface()->AddTask([handle,befriend]{if(auto g=handle.get())befriend(g.get());});
    }
    if(auto em=RE::ActorEquipManager::GetSingleton()){em->EquipObject(gunner,round,nullptr,static_cast<std::uint32_t>(rounds),nullptr,true,true,false);em->EquipObject(gunner,weapon,nullptr,1,nullptr,true,true,false);}
    RE::Actor* foe=nullptr;
    if(variant==3)foe=npcTestSpawn(bandit,1400.f,0.f);
    if(console)console->Print("Haze NPC test %d: gunner %08X (%s) gun %08X ammo %08X x%d%s. Wootest 10 = status, Wootest 22 0 = status + remove.",variant,gunner->GetFormID(),
        variant==1?"hostile, token":variant==2?"hostile, no book":"friendly, book",weapon->GetFormID(),round->GetFormID(),rounds,foe?" + hostile melee bandit":"");
    SKSE::log::info("Haze NPC test variant={} gunner={:08X} gun={:08X} ammo={:08X} foe={:08X}",variant,gunner->GetFormID(),weapon->GetFormID(),round->GetFormID(),foe?foe->GetFormID():0);
    return true;
}
#endif
bool giveTestKit(const RE::SCRIPT_PARAMETER* params, RE::SCRIPT_FUNCTION::ScriptData* scriptData, RE::TESObjectREFR* self, RE::TESObjectREFR* containing, RE::Script* script, RE::ScriptLocals* locals, double& result, std::uint32_t& offset) {
    std::scoped_lock guard(lock);result=0;
    auto console=RE::ConsoleLog::GetSingleton();
    if(!ready||!session||!player()) {
        if(console)console->Print("UFG: load a game with Haze_Arsenal.esp enabled first.");return true;
    }
    std::int32_t mode=0;float health=39.f;
    if(!RE::Script::ParseParameters(params,scriptData,offset,self,containing,script,locals,&mode,&health))return false;
#ifdef HAZE_TEST_DIAG
    if(mode==22){result=std::isfinite(health)&&health>=0&&health<=3&&npcGunTest(static_cast<int>(health))?1:0;return true;}   // N1 test NPCs
#endif
#ifndef HAZE_DEVELOPMENT_COMMANDS
    if(mode!=4&&mode!=10&&mode!=11&&mode!=13&&mode!=14&&mode!=16&&mode!=17&&mode!=18&&mode!=19&&mode!=20&&mode!=21){
        if(console)console->Print("Haze release: 4=recovery, 10=NPC status, 11=story status, 13=reset cooldowns, 14=power status, 16=movement and location status, 17=verbose, 18=performance, 19 [0/1]=zero cooldown test, 20=Haze supplies status, 21=resend undelivered supply letters. Other development commands excluded.");
        return true;
    }
#endif
#ifdef HAZE_DEVELOPMENT_COMMANDS
    if(((mode>=1&&mode<=3)||mode==5)&&!ballistics::ready.load()){if(console)console->Print("UFG ballistics is unavailable. Check UFGNative.log before damage testing.");return true;}
    if(mode==1||mode==2){if(!std::isfinite(health)||health<=0||health>1000000)return false;result=spawnTest(mode,health)?1:0;return true;}
#endif
    if(mode==17){hazePerf::verbose=!hazePerf::verbose.load();hazePerf::report();if(console)console->Print("Haze detailed hit logging: %s (default OFF). Wootest 18 prints timing counters.",hazePerf::verbose?"ON":"OFF");result=1;return true;}
    if(mode==18&&health==0){
        hazePerf::fireTiming={};hazePerf::updates={};hazePerf::authorizeWait={};hazePerf::fireWait={};hazePerf::frameIntervals={};hazePerf::lateCompletions=0;hazeNativeFire::direct=hazeNativeFire::fallback=hazeNativeFire::contextFallback=0;
        if(console)console->Print("Haze timing counters reset. Hold automatic fire, then Wootest 18 to record this sample.");
        SKSE::log::info("Haze timing sample reset (Wootest 18 0)");result=1;return true;
    }
    if(mode==18){hazeLocation::report();hazeNativeFire::report();hazePerf::report();hazeActionHUD::report();if(console)console->Print("Haze 0.24.3: update avg %.1f us / max %.1f us; authorize wait avg %.1f ms; completion avg %.1f ms. HUD ready=%d style=%u/%u. See UFGNative.log.",hazePerf::updates.average(),hazePerf::updates.maximum,hazePerf::authorizeWait.average(),hazePerf::fireWait.average(),hazeActionHUD::domReady.load()?1:0,hazeActionHUD::reloadStyle,hazeActionHUD::cycleStyle);result=1;return true;}
#ifdef HAZE_DEVELOPMENT_COMMANDS
    if(mode==3){auto damage=ballistics::calibratedDamage(player()->GetEquippedObject(false));if(damage<=0){if(console)console->Print("No settled ordinary hit: Wootest 1 10000, hit its body once while standing, then reopen console. Keep the same gun; avoid sneak/critical hits.");SKSE::log::warn("Wootest 3: no eligible settled health sample");return true;}ballistics::comparisonHealth=damage*.75f;ballistics::comparisonWeapon=player()->GetEquippedObject(false)->GetFormID();result=spawnTest(1,ballistics::comparisonHealth)?1:0;if(console)console->Print("UFG measured ordinary damage %.3f; comparison HP %.3f. Only Human spawned. Wootest 5 creates Undead with the same HP; use the same gun.",damage,ballistics::comparisonHealth);return true;}
    if(mode==5){
        auto selected=player()->GetEquippedObject(false);
        if(ballistics::comparisonHealth<=0||!selected||selected->GetFormID()!=ballistics::comparisonWeapon){if(console)console->Print("UFG: run Wootest 3 after an ordinary body hit first, and keep the same gun. Calibration resets on load.");return true;}
        result=spawnTest(2,ballistics::comparisonHealth)?1:0;return true;
    }
#endif
    if(mode==4){
        if(!equipped()||mag.pending){if(console)console->Print("Equip a Haze gun and wait for any pending shot before recovery.");return true;}
        stopSound();player()->NotifyAnimationGraph("attackStop");
        mag.restore(0,mag.sequence,mag.shots,false);reloadGlobal->value=0;
        held=armed=reloadRequested=soundPending=startPending=false;bumpGeneration();hudStockDirty=true;
        if(console)console->Print("UFG fault cleared; magazine empty. Inventory unchanged. Close console and press your reload key to reload.");
        SKSE::log::info("Wootest 4: explicit fault recovery; inventory unchanged");result=1;return true;
    }
#ifdef HAZE_DEVELOPMENT_COMMANDS
    if(mode==6){int rounds=0;for(auto item:silvers){int n=std::max(0,100-inventoryCount(item));if(n)player()->AddObjectToContainer(item,nullptr,n,nullptr);rounds+=n;}if(console)console->Print("Haze: five Silver ammo classes topped up to 100 each (+%d). Equip the class matching your gun, then reload.",rounds);result=1;return true;}
#endif
    if(mode==19){
        std::scoped_lock skillGuard(hazeSkill::mutex);
        if(!hazeSkill::enabled()){if(console)console->Print("Haze Marksmanship patch is not active.");return true;}
        if(!std::isfinite(health)||(health!=0&&health!=1)){if(console)console->Print("Wootest 19 1 = zero power cooldowns ON; Wootest 19 0 = OFF. Resets on load.");return true;}
        hazeSkill::powers.setZeroCooldowns(health==1);
        if(console)console->Print("Haze zero power cooldowns: %s (session only). Magicka, ammo and active-power rules still apply.",health==1?"ON":"OFF");
        SKSE::log::info("Wootest 19: zero power cooldown test={} (session only)",health==1);result=1;return true;
    }
    if(mode>=13&&mode<=16){
        std::scoped_lock skillGuard(hazeSkill::mutex);
        if(!hazeSkill::enabled()){if(console)console->Print("Haze Marksmanship patch is not active.");return true;}
        using namespace haze::marksmanship;
        auto& powers=hazeSkill::powers;const auto now=hazeSkill::clock;
        if(mode==13){
            powers.resetCooldowns();
            if(console)console->Print("Haze: all three power cooldowns reset. Active effect, magazine, ammunition and magicka unchanged.");
            SKSE::log::info("Wootest 13: explicit power cooldown reset; active={} loaded={}",static_cast<unsigned>(powers.kind()),mag.loaded);
        }else if(mode==16){
            hazeSkill::movement::report("Wootest 16");
            if(console)console->Print("Movement ranks AR=%u SMG=%u Pistol=%u DMR=%u Sniper=%u. Movement details written to UFGNative.log.",hazeSkill::rank(43),hazeSkill::rank(36),hazeSkill::rank(103),hazeSkill::rank(171),hazeSkill::rank(169));
            hazeLocation::report();
            if(console)console->Print("Haze native location status=%u (5=active); ALD must be disabled. See UFGNative.log.",static_cast<unsigned>(hazeLocation::state.load()));
            SKSE::log::info("Wootest 16: Haze location status={} BloodMoneyRank={} skill={}",static_cast<unsigned>(hazeLocation::state.load()),hazeSkill::rank(159),hazeSkill::level->value);
        }else if(mode==15){
            overheatAudioTestRequested=true;
            if(console)console->Print("Overheat AUDIO ONLY queued. Close console to hear it; then Wootest 14 for playback status. No resources consumed.");
        }else{
            if(console){
                console->Print("Power ranks: Overheat=%u CurtainCall=%u DeadEye=%u; active=%u time=%.1f shots=%d",hazeSkill::rank(49),hazeSkill::rank(131),hazeSkill::rank(160),static_cast<unsigned>(powers.kind()),powers.remainingSeconds(now),powers.remainingShots());
                console->Print("Cooldown seconds: Overheat=%.1f CurtainCall=%.1f DeadEye=%.1f; mana=%.1f magazine=%d/%d stock=%d",powers.cooldown(Power::overheat,now),powers.cooldown(Power::curtainCall,now),powers.cooldown(Power::deadEye,now),player()->GetActorValue(RE::ActorValue::kMagicka),mag.loaded,mag.capacity,stock());
                console->Print("Zero power cooldown test: %s (session only)",powers.zeroCooldownsEnabled()?"ON":"OFF");
                console->Print("Audio last cue=%d accepted=%d (0=Overheat, 1=CurtainCall, 2=DeadEye, 3=Failure, 4=Charge, 5=Shot)",hazeSkill::audio::lastCue,hazeSkill::audio::lastAccepted);
            }
            SKSE::log::info("Wootest 14: Widowmaker rank={} charging={} active={} remaining={:.2f} held={} EndlessRank={}",hazeSkill::rank(164),hazeSkill::widow.charging,hazeSkill::widow.active(now),std::max(0.0,hazeSkill::widow.expires-now),held,hazeSkill::rank(51));
            SKSE::log::info("Wootest 14: power ranks={}/{}/{} active={} time={:.2f} cooldowns={:.2f}/{:.2f}/{:.2f} mana={:.1f} loaded={} stock={} audio={}/{}",hazeSkill::rank(49),hazeSkill::rank(131),hazeSkill::rank(160),static_cast<unsigned>(powers.kind()),powers.remainingSeconds(now),powers.cooldown(Power::overheat,now),powers.cooldown(Power::curtainCall,now),powers.cooldown(Power::deadEye,now),player()->GetActorValue(RE::ActorValue::kMagicka),mag.loaded,stock(),hazeSkill::audio::lastCue,hazeSkill::audio::lastAccepted);
        }
        result=1;return true;
    }
    if(mode==10){hazeNpc::report();result=1;return true;}
    if(mode>=11&&mode<=12){result=hazeStory::command(mode)?1:0;return true;}
    if(mode==20){hazeSupply::report(console);result=1;return true;}
    if(mode==21){const auto n=hazeSupply::resend();if(console)console->Print("Haze supplies: %u undelivered letter(s) queued for the courier again. Delivered or claimed supplies are never resent.",n);result=1;return true;}
#ifdef HAZE_DEVELOPMENT_COMMANDS
    if(mode>=7&&mode<=9){result=hazeMerchant::command(mode)?1:0;return true;}
    if(mode!=0){if(console)console->Print("Wootest [0=kit / 1=human / 2=undead / 3=calibrated human / 4=fault recovery / 5=calibrated undead / 6=silver ammo kit / 7=hostile Haze / 8=summon merchant / 9=return merchant / 10=NPC status / 11=story status / 12=unlock silver / 13=reset power cooldowns / 14=power status / 15=Overheat audio test / 16=movement and location status / 20=supplies status / 21=resend supply letters] [health=39]");return true;}
    int added=0;
    for(std::size_t i=0;i<hazeRegistry::originals;++i)if(auto item=guns[i];item&&inventoryCount(item)==0) {player()->AddObjectToContainer(item,nullptr,1,nullptr);++added;}
    auto data=RE::TESDataHandler::GetSingleton();
    for(auto f:{data->LookupForm<RE::TESBoundObject>(0x13985,"Skyrim.esm"),data->LookupForm<RE::TESBoundObject>(0x801,"Dawnguard.esm")})
        if(f&&inventoryCount(f)==0)player()->AddObjectToContainer(f,nullptr,1,nullptr);
    for(auto f:{data->LookupForm<RE::TESBoundObject>(0x1397D,"Skyrim.esm"),data->LookupForm<RE::TESBoundObject>(0xBB3,"Dawnguard.esm")})
        if(f&&inventoryCount(f)<100)player()->AddObjectToContainer(f,nullptr,100-inventoryCount(f),nullptr);
    int rounds=0;for(auto item:standards){int n=std::max(0,300-inventoryCount(item));if(n)player()->AddObjectToContainer(item,nullptr,n,nullptr);rounds+=n;}
    result=1;
    if(console)console->Print("Haze Wootest: 29 selected guns (%d added), Standard ammunition only, up to 300 per ammo class (+%d). No Silver added. Equip matching ammunition, then reload.",added,rounds);
    SKSE::log::info("Wootest: weaponsAdded={} ammoAdded={} stock={}",added,rounds,stock());
#endif
    return true;
}
void registerTestCommand() {
    // The inspected 1.6.1170 command record 0x10E7 is unused: no execute function
    // or parameters. Preserve its opcode/compiler and refuse another mod's slot.
    auto entry=RE::SCRIPT_FUNCTION::LocateScriptCommand("UnusedFunction1");
    if(!entry||entry->executeFunction||entry->conditionFunction||entry->numParams||
       (entry->shortName&&entry->shortName[0])||!entry->compileFunction||
       RE::SCRIPT_FUNCTION::LocateScriptCommand("Wootest")||RE::SCRIPT_FUNCTION::LocateConsoleCommand("Wootest")) {
        SKSE::log::error("Wootest registration skipped: unused command slot unavailable");return;
    }
    auto replacement=*entry;
    replacement.functionName="Wootest";replacement.shortName="";
    replacement.helpString="Haze diagnostics and empty-magazine fault recovery";
    static RE::SCRIPT_PARAMETER parameters[]={{"mode",RE::SCRIPT_PARAM_TYPE::kInt,true},{"health",RE::SCRIPT_PARAM_TYPE::kFloat,true}};
    replacement.referenceFunction=false;replacement.SetParameters(parameters);replacement.executeFunction=giveTestKit;
    REL::safe_write(reinterpret_cast<std::uintptr_t>(entry),&replacement,sizeof(replacement));
    SKSE::log::info("Wootest console command registered");
}
void stopSound() {
    if(reloadSound.soundID!=RE::BSSoundHandle::kInvalidID){
        reloadSound.SetVolume(0.f);
        auto stopped=reloadSound.Stop();reloadSound.FadeOutAndRelease(0);
        SKSE::log::info("Reload/cycle audio stopped handle={} accepted={}",reloadSound.soundID,stopped);
    }
    reloadSound=RE::BSSoundHandle{};
}
