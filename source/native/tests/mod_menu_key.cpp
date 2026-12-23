#include "../src/ModKeyPolicy.h"
#include <cassert>
#include <initializer_list>
#include <string>
#include <iostream>

static unsigned read(std::initializer_list<const char*> lines,unsigned initial=0){
 bool keys=false;
 for(auto line:lines)hazeMods::readModMenuKeyLine(line,keys,initial);
 return initial;
}
// IMenu::Flag values from CommonLibSSE-NG (vanilla menu comments) and from the menu constructors of the
// user's Modex 3.0.0, PrismaUI, TrueHUD, QuickLoot IE and SkyParkour DLLs (read only).
enum:std::uint32_t{kPausesGame=1u<<0,kAlwaysOpen=1u<<1,kUsesCursor=1u<<2,kUsesMenuContext=1u<<3,kModal=1u<<4,kDisablePauseMenu=1u<<7,
 kRequiresUpdate=1u<<8,kTopmostRenderedMenu=1u<<9,kUpdateUsesCursor=1u<<10,kAllowSaving=1u<<11,kRendersOffscreenTargets=1u<<12,
 kInventoryItemMenu=1u<<13,kDontHideCursorWhenTopmost=1u<<14,kCustomRendering=1u<<15,kAssignCursorToRenderer=1u<<16,
 kApplicationMenu=1u<<17,kAdvancesUnderPauseMenu=1u<<20,kRendersUnderPauseMenu=1u<<21};
static int menuChecks(){
 int n=0;
 const auto take=[&](std::uint32_t f){assert(hazeMods::menuTakesInput(f));++n;};
 const auto pass=[&](std::uint32_t f){assert(!hazeMods::menuTakesInput(f));++n;};
 pass(kAlwaysOpen|kRequiresUpdate|kAllowSaving|kCustomRendering|kAssignCursorToRenderer);              // HUD Menu
 pass(kAlwaysOpen|kAllowSaving|kCustomRendering);                                                       // Fader Menu
 pass(kAllowSaving|kCustomRendering);                                                                   // Cursor Menu
 pass(kDisablePauseMenu|kAllowSaving|kDontHideCursorWhenTopmost);                                       // Mist Menu
 pass(kAlwaysOpen|kRequiresUpdate|kAllowSaving);                                                        // TrueHUD, widgets, Haze scope
 pass(kAlwaysOpen|kRequiresUpdate|kAllowSaving|kRendersOffscreenTargets);                               // SkyParkour
 pass(kAllowSaving);                                                                                    // QuickLoot IE LootMenu
 pass(kAlwaysOpen|kPausesGame|kUsesCursor|kAllowSaving);                                                // Console: pause / name check
 take(kPausesGame|kUsesMenuContext|kRequiresUpdate|kTopmostRenderedMenu|kUpdateUsesCursor);             // RaceSex Menu (RaceMenu)
 take(kUsesCursor|kUsesMenuContext|kUpdateUsesCursor|kCustomRendering);                                 // ModexGUIMenu, pause off
 take(kUsesCursor|kUsesMenuContext|kUpdateUsesCursor|kCustomRendering|kPausesGame|kDisablePauseMenu);   // ModexGUIMenu, pause on
 take(kUsesCursor|kModal|kAllowSaving|kAdvancesUnderPauseMenu|kRendersUnderPauseMenu);                  // PrismaUI_FocusMenu
 take(kUpdateUsesCursor|kDontHideCursorWhenTopmost);                                                    // Dialogue Menu
 take(kUsesMenuContext|kDisablePauseMenu|kUpdateUsesCursor|kInventoryItemMenu|kDontHideCursorWhenTopmost);  // Crafting Menu
 take(kPausesGame|kDisablePauseMenu|kRequiresUpdate);                                                   // Lockpicking Menu
 take(kUsesMenuContext|kCustomRendering|kApplicationMenu);                                              // an application menu
 take(kDisablePauseMenu|kUpdateUsesCursor|kInventoryItemMenu|kCustomRendering);                         // inventory without pause
 return n;
}
int main(){
 const int menus=menuChecks();
 // Actual user MCM Helper line from the read-only installed INI.
 assert(read({"[Keys]","iModMenu = 21"})==21);
 assert(read({"[Keys]","iModMenu=21"})==21);
 assert(read({"\xEF\xBB\xBF \t[ Keys ]\r","\tiModMenu\t=\t21 \r"})==21);
 assert(read({";[Keys]","iModMenu = 21"})==0);
 assert(read({"[Keys] # controls","iModMenu = 21 ; assigned"})==21);
 assert(read({"[Other]","iModMenu=50","[Keys]","iModMenu=21"})==21);
 assert(read({"[Keys]","iModMenu=21","[Other]","iModMenu=50"})==21);
 assert(read({"[Keys]","iModMenu = 0"},21)==0);
 assert(read({"[Keys]","iModMenu = -1"},21)==0);
 assert(read({"[Keys]","iModMenu=255"})==255);
 assert(read({"[Keys]","iModMenu=256"},21)==0);
 for(unsigned k=266;k<282;++k){bool keys=false;unsigned out=0;hazeMods::readModMenuKeyLine("[Keys]",keys,out);hazeMods::readModMenuKeyLine("iModMenu="+std::to_string(k),keys,out);assert(out==k);}
 assert(read({"[Keys]","iModMenu=282"},21)==0);
 assert(read({"[Keys]","iModMenu=21garbage"},50)==0);
 assert(read({"[Keys]","iModMenu=21","iOtherKey=51"})==21);
 assert(read({"[Keys]","iModMenu=21","[","iModMenu=50"})==21);
 assert(read({"[Keys]","iModMenu="},21)==0);
 // Config is read first, user settings second; an omitted setting preserves it.
 unsigned key=read({"[Keys]","iModMenu=50"});
 assert(read({"[Keys]","iModMenu = 21"},key)==21);
 assert(read({"[Other]","unrelated=1"},key)==50);
 std::cout<<"mod_menu_key: 17 key checks and "<<menus<<" menu checks passed\n";
}
