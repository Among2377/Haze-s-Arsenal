#pragma once
namespace ufg {
enum class AutoAmmo { none, standard, silver };
inline constexpr AutoAmmo chooseAutoAmmo(bool currentStandard,bool currentSilver,int standardStock,int silverStock,bool enabled=true,bool allowSilverFallback=true){
 if(!enabled)return AutoAmmo::none;
 if((currentStandard&&standardStock>0)||(currentSilver&&silverStock>0))return AutoAmmo::none;
 if(standardStock>0)return AutoAmmo::standard;
 if(allowSilverFallback&&silverStock>0)return AutoAmmo::silver;
 return AutoAmmo::none;
}
}
