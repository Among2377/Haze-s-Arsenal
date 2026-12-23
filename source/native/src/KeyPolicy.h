#pragma once
#include "HardwareInputPolicy.h"
namespace ufg {
inline constexpr unsigned defaultReloadKey=45; // X
inline constexpr unsigned fallbackReloadKey(bool defaultOccupied){return defaultOccupied?0u:defaultReloadKey;}
enum class DrawRoute {unchanged,draw,suppress};
inline DrawRoute routeDraw(bool active,bool gameplay,bool keyboard,bool ownsMapping,unsigned key,unsigned drawKey,unsigned reloadKey,bool readyEvent){
 if(!active||!gameplay||!keyboard||!ownsMapping)return DrawRoute::unchanged;
 if(key==drawKey)return DrawRoute::draw;
 if(key==reloadKey&&readyEvent)return DrawRoute::suppress;
 return DrawRoute::unchanged;
}
struct KeyLayout {unsigned draw,reload,status;};
inline bool keyboardKey(unsigned key){return key>1&&key<255&&key!=41;}
inline bool bindableKey(unsigned key){return keyboardKey(key)||hazeHardware::gamepadKey(key);}
inline bool validKeys(unsigned draw,unsigned reload,unsigned status,bool occupiedReload,bool occupiedStatus){
 return (draw==0||keyboardKey(draw))&&bindableKey(reload)&&(status==0||bindableKey(status))&&draw!=reload&&(status==0||(draw!=status&&reload!=status))&&!occupiedReload&&(status==0||!occupiedStatus);
}
inline KeyLayout keyLayout(bool swap,unsigned draw,unsigned reload,unsigned status){return swap?KeyLayout{reload,draw,status}:KeyLayout{draw,reload,status};}
}
