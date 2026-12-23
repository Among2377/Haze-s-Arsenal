#pragma once
#include "ModRuntime.h"
#include "AkimboScenePolicy.h"
#include "DiagLog.h"
#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

// per-instance weapon visuals from installed parts (player only).
// No existing framework fits: IED attaches to third-person actor nodes, keeps its
// configuration in its co-save and cannot hide the engine's equipped weapon; Model
// Swapper / Base Object Swapper change base forms or world references, not one
// inventory instance. So Haze swaps only the 3D of the player's equipped weapon:
//  - the rule table is Data/SKSE/Plugins/HazeWeaponVisuals.txt (absent = inert);
//  - each update, for the first- and third-person biped weapon object whose item is the
//    equipped Haze weapon, the wanted model (from the equipped instance's parts) is
//    compared with the one attached under the weapon's own root (it moves with
//    draw/sheathe); on change the clone is replaced and the original geometry culled;
//  - the clone has its collision objects removed (no Havok bodies on the actor) and is
//    created from a cached BSModelDB handle on the main thread. Nothing is saved: the
//    visual is rebuilt from the saved loadout whenever the engine rebuilds the 3D.
// SHOW|<weapon>|<part>|<names> hides the named sub-parts (shape/node names of the active model)
// unless the part is installed; HIDE|... hides them while it is installed. Sub-parts are culled, never removed.
// ADD|<weapon>|<part>|<donor model>|<names> attaches clones of the donor's named sub-parts to the active
// model while the part is installed (the donor must share the weapon model's coordinate frame, e.g. DAR hk416/hk416sup).
// r9 (user placements from the 3D tool):
//  - <part> may list alternatives joined by '+' (the rule applies while any of them is installed);
//    "*" = always (e.g. HIDE|1005|*|<scope> keeps the L118A2 scope hidden with or without a sight part);
//  - ADD may carry a 6th column "r00,r01,r02,r10,r11,r12,r20,r21,r22,tx,ty,tz,scale": the piece is placed with that transform
//    in the weapon model's (3rd-person) frame instead of under its donor parent;
//  - FRAME|<weapon>|<13 numbers>: transform from the 3rd-person model frame to the weapon's separate 1st-person model
//    (WEAP WNAM). Swapped models and transformed pieces on the original model are moved by it. the player's
//    in-hand gun loads the WNAM model in BOTH views (3rd-person play showed the 1st-person mesh), so FRAME applies to both;
//  - several SHOW/HIDE rules on one name combine: the name is hidden if any rule hides it.
namespace hazeWeaponVisuals {
inline bool anyInstalled(const std::vector<std::string>& wanted,const std::vector<std::string>& parts){
 for(const auto& w:wanted)if(w=="*"||std::find(parts.begin(),parts.end(),w)!=parts.end())return true;
 return false;
}
struct Rule{RE::FormID weapon=0;std::vector<std::string> parts;std::string model;};
inline std::vector<Rule> rules;
struct Toggle{RE::FormID weapon=0;std::vector<std::string> parts;std::vector<std::string> names;bool showWithPart=true;};
inline std::vector<Toggle> toggles;
struct Attach{RE::FormID weapon=0;std::vector<std::string> parts;std::string model;std::vector<std::string> names;bool placed=false;RE::NiTransform xf{};bool left=false;};
inline std::vector<Attach> attaches;
inline std::atomic_bool resetLeftRequested=true;
inline std::unordered_map<RE::FormID,RE::NiTransform> frames;     // 3rd -> 1st person model frame
// "r00,...,r22,tx,ty,tz,scale" -> transform (rotation rows, translation, uniform scale > 0)
inline std::optional<RE::NiTransform> transformFrom(std::string_view text){
 std::array<float,13> v{};std::size_t n=0;
 for(;;){const auto c=text.find(',');const auto x=hazeMods::number(text.substr(0,c));if(!x||n>=v.size())return std::nullopt;v[n++]=*x;if(c==text.npos)break;text.remove_prefix(c+1);}
 if(n!=v.size()||!(v[12]>0.f))return std::nullopt;
 RE::NiTransform t{};
 for(int i=0;i<3;++i)for(int j=0;j<3;++j)t.rotate.entry[i][j]=v[static_cast<std::size_t>(i*3+j)];
 t.translate=RE::NiPoint3{v[9],v[10],v[11]};t.scale=v[12];return t;
}
inline std::vector<std::string> partList(std::string_view text){
 std::vector<std::string> out;
 for(;;){const auto c=text.find('+');auto p=text.substr(0,c);if(p.empty()||p.size()>64||out.size()>=32)return {};out.emplace_back(p);if(c==text.npos)break;text.remove_prefix(c+1);}
 return out;
}
// the source model cache has a limit. An entry = a loaded NIF (and through it its textures);
// shown models are clones holding their own references, so releasing a source never changes a shown gun (held, IED, preview).
// trimModels() runs at the start of update() only - before any source() call of that frame; no caller keeps a source
// pointer across frames. Unused for cacheIdle -> released; above cacheLimit the least recently used first, never one used in
// the last cacheRecent. touch() marks what the held gun / IED displays / preloaded favourites show as used.
struct CachedModel{RE::NiPointer<RE::NiNode> node;std::chrono::steady_clock::time_point used;};
inline std::unordered_map<std::string,CachedModel> models;
inline constexpr std::size_t cacheLimit=96;
inline constexpr auto cacheIdle=std::chrono::minutes(15);   // (1.0): was 180 s - a gun put away for a while loaded its models again
inline constexpr auto cacheRecent=std::chrono::seconds(10);
inline std::vector<std::string> pinned;   // the preloaded favourite looks (FavoriteLooks)
inline double loadMs=0,finishMs=0;inline unsigned loads=0;   // equip trace - cache-miss NIF loads / finish swaps
inline std::unordered_map<std::string,bool> failed;
inline constexpr std::string_view prefix="HazeVisual|";
inline constexpr std::string_view attachPrefix="HazeAttach|";   // never starts with prefix: sync() must not mistake it for a model clone

// VISUAL|<weapon local hex in Haze_Arsenal.esp>|<part id>|<model path under meshes\>
// the rules of this gun that apply with parts a but not with b (or the reverse) - the mod window's "[외형 변화]".
inline bool lookDiffers(const RE::TESForm* weapon,const std::vector<std::string>& a,const std::vector<std::string>& b){
 if(!weapon)return false;const auto id=weapon->GetFormID();
 for(const auto& r:rules)if(r.weapon==id&&anyInstalled(r.parts,a)!=anyInstalled(r.parts,b))return true;
 for(const auto& t:toggles)if(t.weapon==id&&anyInstalled(t.parts,a)!=anyInstalled(t.parts,b))return true;
 for(const auto& x:attaches)if(x.weapon==id&&anyInstalled(x.parts,a)!=anyInstalled(x.parts,b))return true;
 return false;
}
inline void init(){
 hazeModRuntime::corePartsLookDiffer=&lookDiffers;
 rules.clear();toggles.clear();attaches.clear();frames.clear();models.clear();failed.clear();pinned.clear();
 resetLeftRequested.store(true,std::memory_order_release); // scene cleanup is deferred to the engine-thread update
 std::ifstream in("Data/SKSE/Plugins/HazeWeaponVisuals.txt",std::ios::binary);std::string line;unsigned rejected=0;
 auto d=RE::TESDataHandler::GetSingleton();
 while(std::getline(in,line)){
  while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.pop_back();
  if(line.empty()||line.front()=='#')continue;
  const auto col=hazeMods::splitBar(line);
  const auto side=hazeAkimboScene::hand(col[0]);
  const bool visual=col[0]=="VISUAL",show=col[0]=="SHOW",hide=col[0]=="HIDE",add=side.has_value(),frame=col[0]=="FRAME";
  const auto local=(col.size()==4&&(visual||show||hide))||((col.size()==5||col.size()==6)&&add)||(col.size()==3&&frame)?hazeMods::hexLocal(col[1]):std::nullopt;
  auto weapon=local&&d?d->LookupForm<RE::TESObjectWEAP>(*local,"Haze_Arsenal.esp"):nullptr;
  if(frame){const auto f=weapon?transformFrom(col[2]):std::nullopt;if(!f||frames.contains(weapon->GetFormID())){++rejected;continue;}frames[weapon->GetFormID()]=*f;continue;}
  const bool left=side&&*side==hazeAkimboScene::Hand::left;
  if(left){const auto row=weapon?hazeRegistry::profileOf(weapon):std::nullopt;if(!row||!hazeGun::akimbo(variants[*row].id)){++rejected;continue;}}
  auto parts=weapon?partList(col[2]):std::vector<std::string>{};
  if(!weapon||parts.empty()||col[3].empty()||col[3].size()>200){++rejected;continue;}
  if(visual){rules.push_back({weapon->GetFormID(),std::move(parts),std::string(col[3])});continue;}
  if(add&&col[4].empty()){++rejected;continue;}
  std::optional<RE::NiTransform> placed;
  if(add&&col.size()==6){placed=transformFrom(col[5]);if(!placed){++rejected;continue;}}
  Toggle t{weapon->GetFormID(),std::move(parts),{},show};
  for(std::string_view list=add?col[4]:col[3];!list.empty();){const auto c=list.find(',');auto n=list.substr(0,c);if(!n.empty()&&n.size()<=64)t.names.emplace_back(n);if(c==list.npos)break;list.remove_prefix(c+1);}
  if(t.names.empty()||t.names.size()>32){++rejected;continue;}
  if(add){attaches.push_back({t.weapon,std::move(t.parts),std::string(col[3]),std::move(t.names),placed.has_value(),placed.value_or(RE::NiTransform{}),left});continue;}
  toggles.push_back(std::move(t));
 }
 SKSE::log::info("Weapon visuals: models={} toggles={} attaches={} frames={} rejected={}",rules.size(),toggles.size(),attaches.size(),frames.size(),rejected);
}
// Part ids installed (and effective) on the equipped instance.
inline std::vector<std::string> installed(const RE::TESForm* weapon){
 std::vector<std::string> out;if(!weapon)return out;
 std::scoped_lock guard(hazeModRuntime::lock);
 const auto& c=hazeModRuntime::catalog;const auto row=hazeModRuntime::rowOf(weapon);
 if(!c.valid()||!row)return out;
 for(auto index:hazeMods::effective(c,hazeModRuntime::loadoutOfEquipped(),*row).parts)if(index!=hazeMods::none)out.push_back(c.parts[static_cast<std::size_t>(index)].id);
 return out;
}
// The model rule for the equipped instance: the first rule whose part is installed and effective.
inline const Rule* wanted(const RE::TESForm* weapon,const std::vector<std::string>& parts){
 for(const auto& r:rules)if(weapon&&r.weapon==weapon->GetFormID()&&anyInstalled(r.parts,parts))return &r;
 return nullptr;
}
// r8: a node and a shape may share a name (DAR MP7: node 'Crossbow:0' holds every shape and the EOTech
// shape is also 'Crossbow:0'). Prefer geometry, so a rule never culls a whole model through its parent node.
inline RE::NiAVObject* findGeometry(RE::NiAVObject* object,const RE::BSFixedString& name){
 if(!object)return nullptr;
 if(object->name==name&&object->AsGeometry())return object;
 if(auto node=object->AsNode())for(auto& child:node->GetChildren())if(auto found=findGeometry(child.get(),name))return found;
 return nullptr;
}
inline RE::NiAVObject* findPart(RE::NiAVObject* model,const char* name){
 const RE::BSFixedString key(name);
 if(auto shape=findGeometry(model,key))return shape;
 return model?model->GetObjectByName(key):nullptr;
}
// Cull/uncull the named sub-parts of the active model (our clone when a model rule is active).
inline void applyToggles(RE::NiNode* root,const RE::TESForm* weapon,const std::vector<std::string>& parts){
 if(toggles.empty()||!weapon)return;
 RE::NiAVObject* model=root;
 for(auto& child:root->GetChildren())if(child&&child->name.c_str()&&std::string_view(child->name.c_str()).starts_with(prefix)){model=child.get();break;}
 std::vector<std::pair<std::string_view,bool>> want;   // r9: a name is hidden if any of its rules hides it
 for(const auto& t:toggles){
  if(t.weapon!=weapon->GetFormID())continue;
  const bool has=anyInstalled(t.parts,parts);
  const bool hidden=t.showWithPart?!has:has;
  for(const auto& name:t.names){
   auto at=std::find_if(want.begin(),want.end(),[&](const auto& w){return w.first==name;});
   if(at==want.end())want.emplace_back(name,hidden);else at->second=at->second||hidden;
  }
 }
 for(const auto& [name,hidden]:want)if(auto node=findPart(model,std::string(name).c_str());node&&node->GetAppCulled()!=hidden)node->SetAppCulled(hidden);
}
inline void stripCollision(RE::NiAVObject* object){
 if(!object)return;
 object->collisionObject.reset();
 if(auto node=object->AsNode())for(auto& child:node->GetChildren())stripCollision(child.get());
}
inline RE::NiNode* source(const std::string& path){
 const auto now=std::chrono::steady_clock::now();
 if(const auto at=models.find(path);at!=models.end()){at->second.used=now;return at->second.node.get();}
 if(failed.contains(path))return nullptr;
 RE::NiPointer<RE::NiNode> node;RE::BSModelDB::DBTraits::ArgsType args{};
 const auto error=RE::BSModelDB::Demand(path.c_str(),node,args);
 loadMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-now).count();++loads;   // equip trace
 if(error!=RE::BSResource::ErrorCode::kNone||!node){
  failed[path]=true;SKSE::log::warn("Weapon visuals: model {} failed to load (error={})",path,static_cast<int>(error));return nullptr;
 }
 models[path]={node,now};return node.get();
}
// mark a cached model as used (no load).
inline void touch(const std::string& path,std::chrono::steady_clock::time_point now){if(const auto at=models.find(path);at!=models.end())at->second.used=now;}
template<class Looks> void touchLooks(const hazePack::ModExt& e,const Looks& looks,std::chrono::steady_clock::time_point now){
 for(std::size_t p=0;p<e.positions.size()&&p<looks.size();++p){const auto li=looks[p];
  if(li>=0&&static_cast<std::size_t>(li)<e.looks.size()&&!e.looks[static_cast<std::size_t>(li)].nif.empty())touch(e.looks[static_cast<std::size_t>(li)].nif,now);}
}
// once per 5 s, at the start of update(): keep what is shown / pinned, release the rest by the cache rules.
inline std::chrono::steady_clock::time_point nextTrim{};
inline void trimModels(std::chrono::steady_clock::time_point now){
 nextTrim=now+std::chrono::seconds(5);
 for(const auto& p:pinned)touch(p,now);
 std::size_t released=0;
 for(auto it=models.begin();it!=models.end();)if(now-it->second.used>=cacheIdle){it=models.erase(it);++released;}else ++it;
 while(models.size()>cacheLimit){
  const auto old=std::min_element(models.begin(),models.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
  if(now-old->second.used<cacheRecent)break;
  models.erase(old);++released;}
 if(released)HAZE_DIAG_INFO("Weapon visuals: released {} cached model(s), {} kept",released,models.size());
}
inline bool ours(const RE::NiAVObject* object){
 return object&&object->name.c_str()&&std::string_view(object->name.c_str()).starts_with(prefix);
}
// Attach/detach donor sub-parts on the active model (our clone when a model rule is active, else the weapon root).
// A piece goes under the model's node named like its donor parent (same frame), else under the model with the
// piece's transform relative to the donor root.
inline bool attached(const RE::NiAVObject* object){return object&&object->name.c_str()&&std::string_view(object->name.c_str()).starts_with(attachPrefix);}
inline void collectAttached(RE::NiAVObject* object,RE::NiAVObject* skip,std::vector<RE::NiAVObject*>& out){
 if(!object||object==skip)return;
 if(attached(object)){out.push_back(object);return;}
 if(auto node=object->AsNode())for(auto& c:node->GetChildren())collectAttached(c.get(),skip,out);
}
inline void applyAttaches(RE::NiNode* root,const RE::TESForm* weapon,const std::vector<std::string>& parts,const RE::NiTransform* frame,bool left=false){
 if(attaches.empty()||!weapon)return;
 RE::NiNode* model=root;
 if(!left)for(auto& child:root->GetChildren())if(ours(child.get())&&child->AsNode()){model=child->AsNode();break;}
 if(model!=root){std::vector<RE::NiAVObject*> stale;collectAttached(root,model,stale);for(auto s:stale)if(s->parent)s->parent->DetachChild(s);}
 for(const auto& a:attaches){
  if(a.weapon!=weapon->GetFormID()||a.left!=left)continue;
  const bool want=anyInstalled(a.parts,parts);
  for(const auto& name:a.names){
   const std::string tag=std::string(hazeAkimboScene::attachPrefix(left?hazeAkimboScene::Hand::left:hazeAkimboScene::Hand::right))+a.model+"|"+name;
   auto have=model->GetObjectByName(RE::BSFixedString(tag.c_str()));
   if(want==(have!=nullptr))continue;
   if(!want){if(have->parent)have->parent->DetachChild(have);HAZE_DIAG_INFO("Weapon visuals: detached {}",tag);continue;}
   auto donor=source(a.model);auto piece=donor?findPart(donor,name.c_str()):nullptr;
   if(!piece){if(!failed.contains(tag)){failed[tag]=true;SKSE::log::warn("Weapon visuals: {} not found",tag);}continue;}
   auto copy=piece->Clone();RE::NiPointer<RE::NiAVObject> clone(copy?netimmerse_cast<RE::NiAVObject*>(copy):nullptr);
   if(!clone){SKSE::log::warn("Weapon visuals: clone of {} failed",tag);continue;}
   RE::NiNode* target=nullptr;RE::NiTransform local=piece->local;
   if(!a.placed&&piece->parent&&piece->parent!=donor&&piece->parent->name.c_str()&&*piece->parent->name.c_str())
    if(auto same=model->GetObjectByName(piece->parent->name))target=same->AsNode();
   if(!target){target=model;for(auto p=piece->parent;p&&p!=donor;p=p->parent)local=p->local*local;}
   if(a.placed){local=a.xf*local;if(frame&&model==root)local=*frame*local;}   // a swapped model already carries the frame
   stripCollision(clone.get());clone->name=tag.c_str();clone->local=local;
   target->AttachChild(clone.get(),true);RE::NiUpdateData update{};clone->Update(update);
   HAZE_DIAG_INFO("Weapon visuals: attached {} under {}",tag,target->name.c_str());
  }
 }
}
// P5b: the installed FO4 looks of a pack gun (hazePack::ModExt) on one weapon root. One container node
// "HazeLooks|<pos=look;...>" holds a clone of each installed look NIF; a look naming a parent node goes under that node
// (an earlier look's, else the base model's). The position's hide names are culled while a look is installed there.
inline constexpr std::string_view looksPrefix="HazeLooks|",lookPrefix="HazeLook|";
inline bool lookObject(const RE::NiAVObject* o){return o&&o->name.c_str()&&(std::string_view(o->name.c_str()).starts_with(looksPrefix)||std::string_view(o->name.c_str()).starts_with(lookPrefix));}
inline void collectLooks(RE::NiAVObject* object,std::vector<RE::NiAVObject*>& out){
 if(!object)return;
 if(lookObject(object)){out.push_back(object);return;}
 if(auto node=object->AsNode())for(auto& c:node->GetChildren())collectLooks(c.get(),out);
}
// A base-model object by name, outside our look clones.
inline RE::NiAVObject* findBase(RE::NiAVObject* object,const RE::BSFixedString& name){
 if(!object||lookObject(object))return nullptr;
 if(object->name==name)return object;
 if(auto node=object->AsNode())for(auto& c:node->GetChildren())if(auto f=findBase(c.get(),name))return f;
 return nullptr;
}
// (Z3-F01): MODFOLLOW base parts follow the shift of the look at their parent position. The
// translation added to each node is kept with it, so a pass adds only the difference (never twice) and a removed look
// takes it back; a fresh 3D has nothing applied. Only the gun root's own model (findBase: no look clones), never IED.
struct FollowedPart{RE::NiPointer<RE::NiAVObject> node;std::array<float,3> applied{};};
inline std::vector<FollowedPart> followed;
inline void applyFollows(RE::NiNode* root,const hazePack::ModExt& e,const std::array<std::int16_t,hazePack::maxExtPositions>& looks){
 std::erase_if(followed,[](const FollowedPart& f){return !f.node||f.node->GetRefCount()<=1;});   // its 3D is gone
 unsigned moved=0;
 for(const auto& f:e.follows){
  const auto want=hazePack::positionShift(e,looks,f.position);
  for(const auto& name:f.names){const RE::BSFixedString key(name.c_str());
   RE::NiAVObject* node=findBase(root,key);if(!node)continue;
   auto at=std::find_if(followed.begin(),followed.end(),[&](const FollowedPart& x){return x.node.get()==node;});
   if(at==followed.end()){followed.push_back({RE::NiPointer<RE::NiAVObject>(node),{}});at=std::prev(followed.end());}
   const auto d=hazePack::followStep(at->applied,want);
   if(at->applied==std::array<float,3>{})followed.erase(at);   // back home: nothing to remember
   if(d==std::array<float,3>{})continue;
   node->local.translate+=RE::NiPoint3{d[0],d[1],d[2]};++moved;
   RE::NiUpdateData update{};node->Update(update);
  }
 }
 if(moved)HAZE_DIAG_INFO("Weapon visuals: {} base part(s) follow the barrel",moved);
}
inline void applyLooks(RE::NiNode* root,const hazePack::ModExt& e,const std::array<std::int16_t,hazePack::maxExtPositions>& looks){
 if(!e.follows.empty())applyFollows(root,e,looks);   // before the early return below (looks unchanged, 3D rebuilt)
 std::string sig;
 for(std::size_t p=0;p<e.positions.size()&&p<looks.size();++p){const auto li=looks[p];
  if(li>=0&&static_cast<std::size_t>(li)<e.looks.size())sig+=e.positions[p].id+"="+e.looks[static_cast<std::size_t>(li)].id+";";}
 const std::string want=sig.empty()?std::string{}:std::string(looksPrefix)+sig;
 for(std::size_t p=0;p<e.positions.size();++p){   // hide / show the base parts of every position
  const bool hide=p<looks.size()&&(looks[p]>=0||hazePack::blockerOf(e,looks,p)>=0);   // MODBLOCK: a blocked position shows nothing
  for(const auto& name:e.positions[p].hides){const RE::BSFixedString key(name.c_str());
   RE::NiAVObject* node=nullptr;if(auto g=findGeometry(root,key);g&&!lookObject(g))node=g;if(!node)node=findBase(root,key);
   if(node&&node->GetAppCulled()!=hide)node->SetAppCulled(hide);}
 }
 RE::NiAVObject* current=nullptr;
 for(auto& child:root->GetChildren())if(child&&child->name.c_str()&&std::string_view(child->name.c_str()).starts_with(looksPrefix)){current=child.get();break;}
 if(current&&want==current->name.c_str())return;
 std::vector<RE::NiAVObject*> stale;collectLooks(root,stale);
 for(auto s:stale)if(s->parent)s->parent->DetachChild(s);
 if(want.empty()){HAZE_DIAG_INFO("Weapon visuals: FO4 looks removed");return;}
 RE::NiPointer<RE::NiNode> container(RE::NiNode::Create(0));if(!container)return;
 container->name=want.c_str();root->AttachChild(container.get(),true);
 unsigned attachedCount=0;
 for(std::size_t p=0;p<e.positions.size()&&p<looks.size();++p){
  const auto li=looks[p];if(li<0||static_cast<std::size_t>(li)>=e.looks.size())continue;
  const auto& look=e.looks[static_cast<std::size_t>(li)];if(look.nif.empty())continue;
  auto src=source(look.nif);if(!src)continue;
  auto copy=src->Clone();RE::NiPointer<RE::NiAVObject> clone(copy?netimmerse_cast<RE::NiAVObject*>(copy):nullptr);
  if(!clone){SKSE::log::warn("Weapon visuals: clone of look {} failed",look.nif);continue;}
  RE::NiNode* target=container.get();
  if(!look.parentNode.empty()){const RE::BSFixedString key(look.parentNode.c_str());
   auto at=container->GetObjectByName(key);if(!at)at=findBase(root,key);if(at&&at->AsNode())target=at->AsNode();
   else SKSE::log::warn("Weapon visuals: look {} parent node {} not found - placed at the gun root",look.id,look.parentNode);}
  RE::NiTransform local{};   // pre-placed in the gun frame, or the look's MODANCHOR place transform
  if(look.place){const auto& v=*look.place;for(int i=0;i<3;++i)for(int j=0;j<3;++j)local.rotate.entry[i][j]=v[static_cast<std::size_t>(i*3+j)];
   local.translate=RE::NiPoint3{v[9],v[10],v[11]};local.scale=v[12];}
  if(target==container.get()){const auto s=hazePack::followShift(e,looks,look);local.translate+=RE::NiPoint3{s[0],s[1],s[2]};}   // follows the barrel
  stripCollision(clone.get());clone->name=(std::string(lookPrefix)+e.positions[p].id+"|"+look.id).c_str();clone->local=local;
  target->AttachChild(clone.get(),true);++attachedCount;
 }
 RE::NiUpdateData update{};container->Update(update);
 HAZE_DIAG_INFO("Weapon visuals: FO4 looks {} ({} attached)",want,attachedCount);
}
// the installed laser looks - the beam shapes show only while the laser is on, the hide shapes
// (the fixed-distance end dot, replaced by the screen dot) never show. Searched in the look clone first, else the gun.
inline unsigned laserReports=0;
inline void applyLaser(RE::NiNode* root,const hazePack::ModExt& e,const std::array<std::int16_t,hazePack::maxExtPositions>& looks,bool turnedOn,bool first=false){
 bool used=false;   // one laser shows - the first installed in position order
 for(std::size_t p=0;p<e.positions.size()&&p<looks.size();++p){const auto li=looks[p];
  if(li<0||static_cast<std::size_t>(li)>=e.looks.size())continue;
  const auto& look=e.looks[static_cast<std::size_t>(li)];if(!look.laser)continue;
  const bool on=turnedOn&&!used;used=true;
  RE::NiAVObject* scope=root->GetObjectByName(RE::BSFixedString((std::string(lookPrefix)+e.positions[p].id+"|"+look.id).c_str()));
  // an off laser without its own clone is skipped - its beam names equal the shown laser's, and the whole
  // gun as the scope would hide the shown beam.
  const bool own=scope!=nullptr;
  if(!scope){if(!on)continue;scope=root;}
  for(const auto& name:look.laserBeams)if(auto n=findPart(scope,name.c_str());n&&n->GetAppCulled()==on)n->SetAppCulled(!on);
  if(on)for(const auto& name:look.laserBeams)if(auto found=findGeometry(scope,RE::BSFixedString(name.c_str())))if(auto bg=found->AsGeometry()){
   // log: the beam's bound centre lay ~320 units below the beam, so the 3P frustum test dropped it. Own origin, r 1000.
   auto& mb=bg->GetModelData().modelBound;
   if(mb.radius<1000.f||mb.center.x!=0.f||mb.center.y!=0.f||mb.center.z!=0.f){mb.center={0.f,0.f,0.f};mb.radius=1000.f;RE::NiUpdateData update{};bg->Update(update);}
  }
  if(on)for(const auto& name:look.laserBeams)if(auto found=findGeometry(scope,RE::BSFixedString(name.c_str())))if(auto g=found->AsGeometry())   // shader setup once
   if(RE::BSShaderProperty* sp=g->GetGeometryRuntimeData().shaderProperty.get()){
    // references, so a freed and reused address never counts as "already set up"; shapes only this list still holds go
    static std::vector<RE::NiPointer<RE::BSGeometry>> setup;if(setup.size()>64)std::erase_if(setup,[](const auto& x){return x->GetRefCount()<=1;});if(setup.size()>256)setup.clear();
    if(std::none_of(setup.begin(),setup.end(),[&](const auto& x){return x.get()==g;})){setup.emplace_back(g);sp->SetupGeometry(g);sp->FinishSetupGeometry(g);
     RE::NiUpdateData update{};g->Update(update);}
   }
  for(const auto& name:look.laserHides)if(auto n=findPart(scope,name.c_str());n&&!n->GetAppCulled())n->SetAppCulled(true);
  if(hazeDiagOn() &&on&&laserReports<32)for(const auto& name:look.laserBeams){   // test builds   // (3P beam missing): the state per view
   auto n=findPart(scope,name.c_str());bool hiddenAbove=false;
   for(auto a=n?n->parent:nullptr;a&&a!=root;a=a->parent)hiddenAbove|=a->GetAppCulled();
   ++laserReports;
   auto g=n?n->AsGeometry():nullptr;auto sp=g?g->GetGeometryRuntimeData().shaderProperty.get():nullptr;
   HAZE_DIAG_INFO("Laser beam {}P look={} shape={} ownClone={} found={} culled={} culledAncestor={} world=({:.1f},{:.1f},{:.1f}) shader={} bound=({:.1f},{:.1f},{:.1f} r{:.1f})",first?1:3,look.id,name,own,
    n!=nullptr,n&&n->GetAppCulled(),hiddenAbove,n?n->world.translate.x:0.f,n?n->world.translate.y:0.f,n?n->world.translate.z:0.f,
    !sp?"none":netimmerse_cast<RE::BSEffectShaderProperty*>(sp)?"effect":netimmerse_cast<RE::BSLightingShaderProperty*>(sp)?"lighting":"other",
    n?n->worldBound.center.x:0.f,n?n->worldBound.center.y:0.f,n?n->worldBound.center.z:0.f,n?n->worldBound.radius:0.f);
  }
 }
}
// the flashglow shapes of the shown flashlight look glow only while the flashlight is on. The changed
// properties keep their original emissive colour / multiplier / Own_Emit / External_Emittance to put back (per view).
// Both the property and its geometry are held, so a restore never touches freed memory; a geometry only we hold = its 3D is
// gone (the values still go back: the property may be shared with the cached source model).
struct GlowSaved{RE::NiPointer<RE::BSLightingShaderProperty> property;RE::NiPointer<RE::BSGeometry> geometry;RE::NiColor color{};float mult=1.f;bool own=false,external=false,first=false;};
inline std::vector<GlowSaved> glowSaved;
inline unsigned glowLogs=0;
inline void glowRestore(const GlowSaved& s){
 auto* sp=s.property.get();if(!sp)return;
 if(sp->emissiveColor)*sp->emissiveColor=s.color;sp->emissiveMult=s.mult;
 using F=RE::BSShaderProperty::EShaderPropertyFlag8;
 sp->SetFlags(F::kOwnEmit,s.own);sp->SetFlags(F::kExternalEmittance,s.external);
 if(s.geometry&&s.geometry->GetRefCount()>1){sp->SetupGeometry(s.geometry.get());sp->FinishSetupGeometry(s.geometry.get());}
}
// view: 1 = first person, 0 = third person, -1 = all (the held gun no longer has its flashlight on).
inline void glowRestoreAll(int view){
 std::erase_if(glowSaved,[&](const GlowSaved& s){if(view>=0&&s.first!=(view==1))return false;glowRestore(s);return true;});
}
inline void applyFlashGlow(RE::NiNode* root,const hazePack::ModExt& e,const std::array<std::int16_t,hazePack::maxExtPositions>& looks,bool turnedOn,bool first){
 std::erase_if(glowSaved,[](const GlowSaved& s){if(s.geometry&&s.geometry->GetRefCount()>1)return false;glowRestore(s);return true;});   // its 3D is gone
 std::vector<RE::BSLightingShaderProperty*> lit;
 if(turnedOn)for(std::size_t p=0;p<e.positions.size()&&p<looks.size();++p){const auto li=looks[p];
  if(li<0||static_cast<std::size_t>(li)>=e.looks.size())continue;
  const auto& look=e.looks[static_cast<std::size_t>(li)];if(!look.flashlight)continue;   // the first flashlight look (as the LIGH)
  if(auto scope=root->GetObjectByName(RE::BSFixedString((std::string(lookPrefix)+e.positions[p].id+"|"+look.id).c_str())))
   for(const auto& name:look.glowShapes)if(auto found=findGeometry(scope,RE::BSFixedString(name.c_str())))if(auto g=found->AsGeometry()){
    auto* sp=netimmerse_cast<RE::BSLightingShaderProperty*>(g->GetGeometryRuntimeData().shaderProperty.get());
    if(!sp){if(glowLogs<16){++glowLogs;SKSE::log::warn("Flash glow: {} shape {} has no lighting shader - not lit",look.id,name);}continue;}
    lit.push_back(sp);
    if(std::any_of(glowSaved.begin(),glowSaved.end(),[&](const GlowSaved& s){return s.property.get()==sp;}))continue;   // already lit
    using F=RE::BSShaderProperty::EShaderPropertyFlag;using F8=RE::BSShaderProperty::EShaderPropertyFlag8;
    GlowSaved s;s.property.reset(sp);s.geometry.reset(g);s.color=sp->emissiveColor?*sp->emissiveColor:RE::NiColor{};s.mult=sp->emissiveMult;
    s.own=sp->flags.any(F::kOwnEmit);s.external=sp->flags.any(F::kExternalEmittance);s.first=first;
    RE::NiColor c{1.f,1.f,1.f};
    if(look.glowColor)c=RE::NiColor{(*look.glowColor)[0],(*look.glowColor)[1],(*look.glowColor)[2]};
    else if(s.color.red>0.f||s.color.green>0.f||s.color.blue>0.f)c=s.color;
    if(sp->emissiveColor)*sp->emissiveColor=c;sp->emissiveMult=look.glowMult;
    sp->SetFlags(F8::kOwnEmit,true);sp->SetFlags(F8::kExternalEmittance,false);sp->SetupGeometry(g);sp->FinishSetupGeometry(g);
    glowSaved.push_back(std::move(s));
    if(glowLogs<16){++glowLogs;HAZE_DIAG_INFO("Flash glow on: {}P look={} shape={} x{:.1f}",first?1:3,look.id,name,look.glowMult);}
   }
  break;
 }
 std::erase_if(glowSaved,[&](const GlowSaved& s){   // this view's lit shapes that are no longer wanted go back
  if(s.first!=first||std::find(lit.begin(),lit.end(),s.property.get())!=lit.end())return false;glowRestore(s);return true;});
}
// P5c: finish texture swaps of the installed looks over the whole gun (base model and look clones).
// The original texture set and specular power of a swapped property are kept to put them back; a property only we still
// hold (its 3D was destroyed) is dropped.
struct SwappedProperty{RE::NiPointer<RE::BSLightingShaderProperty> property;RE::NiPointer<RE::BSTextureSet> original;float specular=1.f;std::string key;std::string applied;};
inline std::vector<SwappedProperty> swapped;
inline void setTextures(RE::BSGeometry* geometry,RE::BSLightingShaderProperty* shader,RE::BSTextureSet* set,float specular){
 auto material=static_cast<RE::BSLightingShaderMaterialBase*>(shader->material);if(!material||!set)return;
 auto copy=static_cast<RE::BSLightingShaderMaterialBase*>(material->Create());if(!copy)return;
 copy->CopyMembers(material);copy->ClearTextures();copy->OnLoadTextureSet(0,set);copy->specularPower=specular;
 shader->SetMaterial(copy,true);shader->SetupGeometry(geometry);shader->FinishSetupGeometry(geometry);
 copy->~BSLightingShaderMaterialBase();RE::free(copy);
}
inline void collectGeometry(RE::NiAVObject* o,std::vector<RE::BSGeometry*>& out){
 if(!o)return;if(auto g=o->AsGeometry()){out.push_back(g);return;}
 if(auto n=o->AsNode())for(auto& c:n->GetChildren())collectGeometry(c.get(),out);
}
inline void applyFinishes(RE::NiNode* root,const hazePack::ModExt& e,const std::array<std::int16_t,hazePack::maxExtPositions>& looks){
 struct Timed{std::chrono::steady_clock::time_point t=std::chrono::steady_clock::now();~Timed(){finishMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();}}timed;   // equip trace
 std::erase_if(swapped,[](const SwappedProperty& s){return !s.property||s.property->GetRefCount()<=1;});
 std::vector<const hazePack::TextureSwap*> active;   // later positions win
 for(std::size_t p=0;p<e.positions.size()&&p<looks.size();++p){const auto li=looks[p];
  if(li>=0&&static_cast<std::size_t>(li)<e.looks.size())for(const auto& s:e.looks[static_cast<std::size_t>(li)].swaps)active.push_back(&s);}
 std::vector<RE::BSGeometry*> shapes;collectGeometry(root,shapes);
 unsigned changed=0;
 for(auto g:shapes){
  auto shader=netimmerse_cast<RE::BSLightingShaderProperty*>(g->GetGeometryRuntimeData().shaderProperty.get());
  auto material=shader?static_cast<RE::BSLightingShaderMaterialBase*>(shader->material):nullptr;
  if(!material||!material->textureSet)continue;
  auto at=std::find_if(swapped.begin(),swapped.end(),[&](const SwappedProperty& s){return s.property.get()==shader;});
  // (CTD B4393): a lighting shader shape may have no diffuse path (null) - no key, never a string_view of null.
  const char* diffuse=at!=swapped.end()?nullptr:material->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);
  if(at==swapped.end()&&!diffuse)continue;
  const std::string key=at!=swapped.end()?at->key:hazePack::textureKey(diffuse);
  const hazePack::TextureSwap* want=nullptr;for(auto s:active)if(s->original==key)want=s;
  const std::string wantId=want?want->diffuse+"|"+want->normal:std::string{};
  if(at==swapped.end()&&!want)continue;
  if(at!=swapped.end()&&at->applied==wantId)continue;
  if(!want){setTextures(g,shader,at->original.get(),at->specular);swapped.erase(at);++changed;continue;}   // back to the original
  if(at==swapped.end()){swapped.push_back({RE::NiPointer<RE::BSLightingShaderProperty>(shader),material->textureSet,material->specularPower,key,{}});at=std::prev(swapped.end());}
  auto set=RE::BSShaderTextureSet::Create();if(!set)continue;
  for(auto t=0u;t<static_cast<unsigned>(RE::BSTextureSet::Texture::kTotal);++t){const auto slot=static_cast<RE::BSTextureSet::Texture>(t);
   if(const char* path=at->original->GetTexturePath(slot))set->SetTexturePath(slot,path);}
  set->SetTexturePath(RE::BSTextureSet::Texture::kDiffuse,want->diffuse.c_str());
  if(!want->normal.empty())set->SetTexturePath(RE::BSTextureSet::Texture::kNormal,want->normal.c_str());
  setTextures(g,shader,set,want->glossiness?*want->glossiness:at->specular);at->applied=wantId;++changed;
 }
 if(changed)HAZE_DIAG_INFO("Weapon visuals: FO4 finish textures changed on {} shape(s), {} swap rule(s) active",changed,active.size());
}
// P5d: the OAR globals of the drawn FO4-style gun (MODGLOBAL): the oar value of the look at that position.
// The globals set for the previous gun go back to 0 first.
inline std::vector<RE::TESGlobal*> oarSet;
inline void applyOarGlobals(const RE::TESForm* weapon,const std::shared_ptr<const hazeModRuntime::Active>& published){
 for(auto g:oarSet)if(g)g->value=0;
 oarSet.clear();
 const auto* e=weapon?hazeModRuntime::extOf(weapon):nullptr;if(!e||e->globals.empty())return;
 auto d=RE::TESDataHandler::GetSingleton();if(!d)return;
 const bool mine=published&&published->weapon==weapon->GetFormID();
 for(const auto& x:e->globals){
  auto glob=d->LookupForm<RE::TESGlobal>(x.local,x.plugin);if(!glob)continue;
  int value=0;
  for(std::size_t p=0;p<e->positions.size();++p)if(e->positions[p].id==x.position&&mine&&p<published->visual.size()){
   const auto li=published->visual[p];/* G07-RAIL-01: the shown look's OAR value */if(li>=0&&static_cast<std::size_t>(li)<e->looks.size()){const auto& l=e->looks[static_cast<std::size_t>(li)];
    value=published->altAim&&l.alt&&l.alt->oar?l.alt->oar:l.oar;
    if(l.fold&&l.fold->kind==hazePack::foldSight&&((published->folded>>hazePack::foldSight)&1u))value=0;}}   // the applied second sight's OAR value; a folded sight none
  glob->value=static_cast<float>(value);oarSet.push_back(glob);
 }
}
// Bring one weapon root to the wanted state. Cheap when it already matches.
inline void sync(RE::NiNode* root,const Rule* rule,bool firstPerson,const RE::NiTransform* frame){
 const std::string want=rule?std::string(prefix)+rule->model:std::string{};
 RE::NiAVObject* current=nullptr;
 for(auto& child:root->GetChildren())if(ours(child.get())){current=child.get();break;}
 const std::string have=current?current->name.c_str():"";
 if(have==want)return;
 RE::NiPointer<RE::NiAVObject> clone;
 if(rule)if(auto node=source(rule->model)){
  auto copy=node->Clone();clone.reset(copy?copy->AsNode():nullptr);
  if(!clone)SKSE::log::warn("Weapon visuals: clone of {} failed",rule->model);
 }
 if(rule&&!clone)return;                  // keep the original visible rather than an empty hand
 if(current)root->DetachChild(current);
 for(auto& child:root->GetChildren())if(child&&!ours(child.get()))child->SetAppCulled(clone!=nullptr);
 if(clone){
  stripCollision(clone.get());
  clone->name=want.c_str();clone->local=frame?*frame:RE::NiTransform{};
  root->AttachChild(clone.get(),true);
  RE::NiUpdateData update{};clone->Update(update);
 }
 HAZE_DIAG_INFO("Weapon visuals: {} {} -> {}",firstPerson?"1st":"3rd",have.empty()?"original":have,want.empty()?"original":want);
}
// (per-frame cost): the installed part list is rebuilt only when the published modification
// state or the held weapon changes, and a weapon root is visited only when its 3D, item or that state changed.
// A slow periodic pass (30 s) covers an engine rebuild of a 3D in place; mod window changes, equips and
// 3D rebuilds are applied at once. Nothing else changes in the rule semantics.
// which person a weapon root really belongs to, from its ancestry (player 1st/3rd person 3D), so the FRAME
// transform can never reach the third-person model whatever GetBiped(bool) means on this runtime.
inline bool descends(const RE::NiAVObject* object,const RE::NiAVObject* ancestor){
 if(!ancestor)return false;
 for(int depth=0;object&&depth<128;++depth,object=object->parent)if(object==ancestor)return true;
 return false;
}
inline unsigned personWarnings=0;
struct Seen{const RE::NiNode* root=nullptr;const RE::NiAVObject* first=nullptr;std::uint32_t children=0;const RE::TESForm* item=nullptr;std::uint64_t state=0;};
inline std::array<std::array<Seen,static_cast<std::size_t>(RE::BIPED_OBJECTS::kTotal)>,2> seen{};
inline std::shared_ptr<const hazeModRuntime::Active> seenPublished;
inline const RE::TESForm* seenWeapon=nullptr;
inline std::vector<std::string> seenParts;
inline std::uint64_t seenState=1;
inline std::chrono::steady_clock::time_point seenPass{};
inline Seen signature(RE::NiNode* root,const RE::TESForm* item){
 auto& kids=root->GetChildren();
 return {root,kids.empty()?nullptr:kids[0].get(),static_cast<std::uint32_t>(kids.size()),item,seenState};
}
inline bool same(const Seen& a,const Seen& b){return a.root==b.root&&a.first==b.first&&a.children==b.children&&a.item==b.item&&a.state==b.state;}
// Akimbo's other pistol is an engine Art Object (or our existing FP visual),
// not a biped weapon. Keep only that model strongly; never retain an actor's
// complete 3D. The scalar key invalidates attachments at each owner boundary.
struct LeftKey {
 const RE::NiAVObject* scene=nullptr;RE::FormID weapon=0;
 std::uint64_t session=0,equip=0;
 bool operator==(const LeftKey&)const=default;
};
struct LeftSeen {
 LeftKey key;RE::NiPointer<RE::NiNode> model;Seen applied;
 hazeAkimboScene::ProbeBudget probe;
};
inline std::array<LeftSeen,2> leftSeen{};
inline void collectLeftAttached(RE::NiAVObject* object,std::vector<RE::NiAVObject*>& out){
 if(!object)return;
 if(object->name.c_str()&&std::string_view(object->name.c_str()).starts_with(hazeAkimboScene::leftAttachPrefix)){out.push_back(object);return;}
 if(auto node=object->AsNode())for(auto& child:node->GetChildren())collectLeftAttached(child.get(),out);
}
inline void retireLeft(LeftSeen& cache){
 if(cache.model){
  std::vector<RE::NiAVObject*> own;collectLeftAttached(cache.model.get(),own);
  for(auto child:own)if(child->parent)child->parent->DetachChild(child);
 }
 cache.model.reset();cache.key={};cache.applied={};cache.probe.reset();
}
inline void forgetAkimboLeftModel(RE::NiNode* model){
 if(!model)return;
 for(auto& cache:leftSeen)if(cache.model.get()==model)retireLeft(cache);
}
inline bool heldLeftModel(RE::NiAVObject* model,RE::NiAVObject* scene){
 return hazeAkimboScene::underLeftMagic(model,scene,
  [](RE::NiAVObject* object)->RE::NiAVObject*{return object->parent;},
  [](RE::NiAVObject* object){return object->name.c_str()?std::string_view(object->name.c_str()):std::string_view{};});
}
// Called after FirstPersonVisual::update, outside the Haze state lock and on
// the engine thread. firstModel is its cached owned/observed actual LeftRoot.
inline void updateAkimboLeft(RE::PlayerCharacter* player,RE::NiNode* firstModel,bool sessionReady,std::uint64_t session,std::uint64_t equip){
 const auto main=RE::Main::GetSingleton();if(!main||main->threadID!=GetCurrentThreadId())return;
 if(resetLeftRequested.exchange(false,std::memory_order_acq_rel)){for(auto& cache:leftSeen)retireLeft(cache);}
 const auto item=player?player->GetEquippedObject(false):nullptr;
 const auto weapon=item?item->As<RE::TESObjectWEAP>():nullptr;
 const auto row=weapon?hazeRegistry::profileOf(weapon):std::nullopt;
 const bool wanted=player&&sessionReady&&row&&hazeGun::akimbo(variants[*row].id)&&player->IsWeaponDrawn()&&!player->IsDead();
 const auto now=hazeAkimboScene::ProbeBudget::Clock::now();
 for(unsigned view=0;view<leftSeen.size();++view){
  auto& cache=leftSeen[view];
  auto scene=wanted?player->Get3D(view!=0):nullptr;
  if(view&&scene&&scene==player->Get3D(false))scene=nullptr; // an unloaded FP rig is not a real first view
  if(!wanted||!scene){retireLeft(cache);continue;}
  const LeftKey key{scene,weapon->GetFormID(),session,equip};
  if(cache.key!=key){retireLeft(cache);cache.key=key;}
  if(cache.model&&(!heldLeftModel(cache.model.get(),scene)||(view&&cache.model.get()!=firstModel))){
   retireLeft(cache);cache.key=key;
  }
  if(!cache.model){
   RE::NiNode* model=nullptr;
   if(view){if(firstModel&&heldLeftModel(firstModel,scene))model=firstModel;}
   else if(cache.probe.acquire(now)){
    static const RE::BSFixedString magicName{hazeAkimboScene::leftMagicName.data()},rootName{hazeAkimboScene::leftRootName.data()};
    const auto magic=scene->GetObjectByName(magicName);
    const auto object=magic?magic->GetObjectByName(rootName):nullptr;
    if(object&&heldLeftModel(object,scene))model=object->AsNode();
   }
   if(!model)continue;
   cache.model.reset(model);cache.applied={};
  }
  if(same(signature(cache.model.get(),weapon),cache.applied))continue;
  // ADDL is authored in LeftRoot's model frame. The right-hand FRAME and
  // model swapping rules must never reposition this engine art/FP clone.
  applyAttaches(cache.model.get(),weapon,seenParts,nullptr,true);
  cache.applied=signature(cache.model.get(),weapon);
 }
}
// a bipod / stock look's open-fold state - its names for the current state hidden, the other state's shown.
inline void applyFold(RE::NiNode* root,const hazePack::ModExt& e,const std::array<std::int16_t,hazePack::maxExtPositions>& looks,std::uint8_t folded){
 for(std::size_t p=0;p<e.positions.size()&&p<looks.size();++p){
  const int li=hazePack::foldLookAt(e,looks,p);if(li<0)continue;   // installed, else MODDEFAULT (Uzi: the base model's stock)
  const auto& look=e.looks[static_cast<std::size_t>(li)];if(!look.fold)continue;
  RE::NiAVObject* scope=root->GetObjectByName(RE::BSFixedString((std::string(lookPrefix)+e.positions[p].id+"|"+look.id).c_str()));
  if(!scope)scope=root;
  const bool f=((folded>>look.fold->kind)&1u)!=0;
  const auto& hide=f?look.fold->foldedHides:look.fold->openHides;const auto& show=f?look.fold->openHides:look.fold->foldedHides;
  for(const auto& name:show)if(std::find(hide.begin(),hide.end(),name)==hide.end())if(auto n=findPart(scope,name.c_str());n&&n->GetAppCulled())n->SetAppCulled(false);
  for(const auto& name:hide)if(auto n=findPart(scope,name.c_str());n&&!n->GetAppCulled())n->SetAppCulled(true);
 }
}
// the folding sights of a core gun - the parts of the shown state visible, the others hidden.
inline void applyCoreFold(RE::NiNode* root,const hazeCoreView::Fold& f,bool folded){
 for(const auto& name:folded?f.down:f.up)if(auto n=findPart(root,name.c_str());n&&n->GetAppCulled())n->SetAppCulled(false);
 for(const auto& name:folded?f.up:f.down)if(auto n=findPart(root,name.c_str());n&&!n->GetAppCulled())n->SetAppCulled(true);
}
// Main thread, after the player's own update. Player only.
inline void update(RE::PlayerCharacter* player){
 if((rules.empty()&&toggles.empty()&&attaches.empty()&&!hazePacks::hasExt)||!player)return;   // FRAME lines alone change nothing (P5b: pack looks)
 auto equipped=player->GetEquippedObject(false);auto weapon=equipped?equipped->As<RE::TESObjectWEAP>():nullptr;
 auto published=std::atomic_load(&hazeModRuntime::published);
 if(weapon!=seenWeapon||!hazeModRuntime::sameLook(published.get(),seenPublished.get())){seenPublished=std::move(published);   // look key
 seenWeapon=weapon;seenParts=weapon?installed(weapon):std::vector<std::string>{};++seenState;
  if(hazePacks::hasExt)applyOarGlobals(weapon,seenPublished);}   // P5d
 else seenPublished=std::move(published);   // effects only (crouch_still brace): the newest state, nothing rescanned
 if(!glowSaved.empty()&&!(weapon&&seenPublished&&seenPublished->flash&&seenPublished->weapon==weapon->GetFormID()))glowRestoreAll(-1);   // flashlight off / gun changed
 // slow safety pass: every view once per 30 s (one view per 15 s, so both are never rebuilt in one frame)
 if(const auto now=std::chrono::steady_clock::now();now-seenPass>=std::chrono::seconds(15)){seenPass=now;static unsigned view=0;seen[view&1u].fill(Seen{});++view;}
 const auto& parts=seenParts;
 const Rule* rule=hazeRegistry::replaced(weapon)?nullptr:wanted(weapon,parts);   // no core model swap on a replaced model
 if(const auto now=std::chrono::steady_clock::now();now>=nextTrim){   // the held gun's shown models stay, then the cache rules
  if(weapon){
   if(const auto* e=hazeModRuntime::extOf(weapon);e&&seenPublished&&seenPublished->weapon==weapon->GetFormID())touchLooks(*e,seenPublished->visual,now);
   if(rule)touch(rule->model,now);
   for(const auto& a:attaches)if(a.weapon==weapon->GetFormID())touch(a.model,now);
  }
  trimModels(now);
 }
 for(bool firstPerson:{false,true}){
  const auto& biped=player->GetBiped(firstPerson);if(!biped)continue;
  for(auto i=static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee);i<static_cast<int>(RE::BIPED_OBJECTS::kTotal);++i){
   auto& object=biped->objects[i];
   auto root=object.partClone?object.partClone->AsNode():nullptr;
   if(!root||!object.item||!object.item->As<RE::TESObjectWEAP>())continue;
   auto& last=seen[firstPerson?1:0][static_cast<std::size_t>(i)];
   if(same(signature(root,object.item),last))continue;
   // r9: rules are authored in the 3rd-person model (WEAP MODL) frame; the player's gun is the WNAM model in both views,
   // so the fitted FRAME applies to both (Mosin/Hunting/Vector/Desert Eagle/SSG-08 were off in 3rd person).
   const bool inFirst=descends(root,player->Get3D(true))&&!descends(root,player->Get3D(false));
   const bool inThird=descends(root,player->Get3D(false));
   const bool first=inFirst?true:inThird?false:firstPerson;   // ancestry decides; the loop flag only when the 3D is detached
   if(first!=firstPerson&&personWarnings<4){++personWarnings;SKSE::log::warn("Weapon visuals: biped flag {} but the weapon 3D belongs to the {} person tree",firstPerson?"1st":"3rd",first?"1st":"3rd");}
   // a replaced core gun shows its new model - the core rules (VISUAL / SHOW / HIDE / ADD /
   // FRAME, authored on the old model) are off; its FO4 looks below come from the pack.
   const bool coreRules=!hazeRegistry::replaced(object.item);
   const auto fr=frames.find(object.item->GetFormID());
   const RE::NiTransform* frame=coreRules&&fr!=frames.end()?&fr->second:nullptr;
   // A non-equipped (or different) weapon always shows its original model.
   // The akimbo Right NIF preserves the original Skrub Colt geometry and
   // adds its muzzle marker, so its dedicated FP motion can use the same model.
   sync(root,object.item==weapon?rule:nullptr,first,frame);
   if(object.item==weapon&&coreRules)applyToggles(root,weapon,parts);
   applyAttaches(root,object.item,object.item==weapon&&coreRules?parts:std::vector<std::string>{},frame);   // an unequipped weapon loses its attachments
   if(const auto* e=hazeModRuntime::extOf(object.item))   // P5b: the equipped instance's looks, else the base model
    {const auto& lk=object.item==weapon&&seenPublished&&seenPublished->weapon==object.item->GetFormID()?seenPublished->visual:hazeModRuntime::noLooks;   // G07-RAIL-01: shown looks
     applyLooks(root,*e,lk);applyFinishes(root,*e,lk);   // P5c: finishes after the look clones exist
     applyLaser(root,*e,lk,object.item==weapon&&seenPublished&&seenPublished->weapon==object.item->GetFormID()&&seenPublished->laser,first);
     if(object.item==weapon)applyFlashGlow(root,*e,lk,seenPublished&&seenPublished->weapon==object.item->GetFormID()&&seenPublished->flash,first);
     applyFold(root,*e,lk,object.item==weapon&&seenPublished&&(seenPublished->weapon==object.item->GetFormID()||seenPublished->probe==object.item->GetFormID())?seenPublished->folded:hazeModRuntime::packFold(e,lk,0));}
   else if(const auto* v=coreRules?hazeCoreView::of(object.item):nullptr;v&&v->fold)
    applyCoreFold(root,*v->fold,object.item==weapon&&seenPublished&&(seenPublished->weapon==object.item->GetFormID()||seenPublished->probe==object.item->GetFormID())&&((seenPublished->folded>>hazePack::foldSight)&1u));
   last=signature(root,object.item);
  }
 }
}
}
