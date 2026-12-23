#pragma once
#include <charconv>
#include "HardwareInputPolicy.h"
#include <cstdint>
#include <string_view>

// MCM Helper writes ordinary INI, including spaces around '='. Keep the
// modification hotkey parser independent of engine input / UI state.
namespace hazeMods {
// the window key only works while no other window takes input (it opened while typing in Modex and
// RaceMenu). A menu takes input when it pauses the game, uses or updates the cursor, is modal, uses the menu input
// context, or is an item / application menu (RE::IMenu::Flag bits 0, 2, 3, 4, 10, 13, 17). Always-open menus (bit 1) are
// skipped: HUD, TrueHUD and widget overlays carry it; the always-open menus that take input (Console, MessageBox,
// Loading) pause the game and are also checked by name.
constexpr std::uint32_t menuInputFlags=(1u<<0)|(1u<<2)|(1u<<3)|(1u<<4)|(1u<<10)|(1u<<13)|(1u<<17);
constexpr std::uint32_t menuAlwaysOpenFlag=1u<<1;
constexpr bool menuTakesInput(std::uint32_t flags){return !(flags&menuAlwaysOpenFlag)&&(flags&menuInputFlags)!=0;}
constexpr std::string_view trimModIni(std::string_view value){
 const auto whitespace=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
 while(!value.empty()&&whitespace(value.front()))value.remove_prefix(1);
 while(!value.empty()&&whitespace(value.back()))value.remove_suffix(1);
 return value;
}
inline void readModMenuKeyLine(std::string_view line,bool& keys,std::uint32_t& key){
 line=trimModIni(line);
 if(line.starts_with("\xEF\xBB\xBF"))line=trimModIni(line.substr(3));
 if(const auto comment=line.find_first_of(";#");comment!=line.npos)line=trimModIni(line.substr(0,comment));
 if(line.empty())return;
 if(line.front()=='['){
  keys=line.back()==']'&&trimModIni(line.substr(1,line.size()-2))=="Keys";
  return;
 }
 if(!keys)return;
 const auto equals=line.find('=');
 if(equals==line.npos||trimModIni(line.substr(0,equals))!="iModMenu")return;
 const auto value=trimModIni(line.substr(equals+1));
 unsigned parsed=0;const auto result=std::from_chars(value.data(),value.data()+value.size(),parsed);
 key=result.ec==std::errc{}&&result.ptr==value.data()+value.size()&&((parsed>0&&parsed<256)||hazeHardware::gamepadKey(parsed))?parsed:0;
}
}
