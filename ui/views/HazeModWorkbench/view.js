// Haze weapon modification window.
// C++ -> JS : hazeModState(json)
// JS -> C++ : hazeModInstall(partId) / hazeModRemove(slot) / hazeModSelect(token) / hazeModUpgrade() / hazeModReset() / hazeModClose()
// dropping on a filled slot of the same kind swaps (the old part returns);
// the upgrade button raises the held gun one tier (cost and reasons come from C++).
// Drag and double-click (slot: remove, part list: install) are implemented with plain mouse events (no HTML5 drag API),
// so they behave the same in PrismaUI's Ultralight engine and in a desktop browser.
(function(){
'use strict';
const SLOTS={mount:'마운트',muzzle:'총구',barrel:'배럴',magazine:'탄창',stock:'개머리판'};
const CLASS=['돌격소총','기관단총','권총','지정사수소총','저격소총','샷건'];
// use2048px PNGs baked from the approved inventory SVGs.
// This preserves white silhouettes, original128x128 proportions and cut-outs
// without requiring runtime SVG masks or complex-path rasterization.
// Class order and the native revolver visual subtype stay unchanged.
const GUN_ART_IDS=["AR1","SMG_REFERENCE","HG3","DMR3","SR1","SG1"];
const GUN=["artwork/AR1.png","artwork/SMG_REFERENCE.png","artwork/HG3.png","artwork/DMR3.png","artwork/SR1.png","artwork/SG1.png"];
const REVOLVER="artwork/REV2.png";
// machine guns (assault-rifle class) use their own artwork, from the approved MG Dear Diary vector.
const MACHINE_GUN="artwork/MG1.png";
// [slot box x/y, artwork attachment x/y] on the existing 800x400 plane.
// The unmodified selected icon occupies (240,40)-(560,360). Both 5px filled
// borders and drag targets retain their original screen-space sizing rules.
const GUN_LAYOUT=[
 {
  "mount": [
   480,
   48,
   453.29,
   184.41
  ],
  "muzzle": [
   190,
   70,
   282.36,
   86.93
  ],
  "barrel": [
   220,
   235,
   347.81,
   138.98
  ],
  "magazine": [
   375,
   345,
   373.19,
   214.84
  ],
  "stock": [
   640,
   255,
   506.72,
   295.29
  ]
 },
 {
  "mount": [
   480,
   48,
   437.5,
   195.0
  ],
  "muzzle": [
   190,
   70,
   315.0,
   85.0
  ],
  "barrel": [
   220,
   235,
   360.0,
   132.5
  ],
  "magazine": [
   305,
   345,
   327.5,
   232.5
  ],
  "stock": [
   650,
   275,
   500.0,
   310.0
  ]
 },
 {
  "mount": [
   470,
   65,
   425.03,
   157.56
  ],
  "muzzle": [
   200,
   100,
   338.43,
   109.56
  ],
  "barrel": [
   240,
   250,
   358.37,
   140.4
  ],
  "magazine": [
   425,
   350,
   404.59,
   274.34
  ],
  "stock": [
   665,
   220,
   404.59,
   274.34
  ]
 },
 {
  "mount": [
   480,
   48,
   455.58,
   174.84
  ],
  "muzzle": [
   190,
   70,
   279.26,
   87.2
  ],
  "barrel": [
   220,
   235,
   326.45,
   126.79
  ],
  "magazine": [
   375,
   345,
   372.65,
   208.64
  ],
  "stock": [
   640,
   255,
   514.06,
   289.96
  ]
 },
 {
  "mount": [
   480,
   48,
   463.67,
   195.99
  ],
  "muzzle": [
   190,
   70,
   279.53,
   90.3
  ],
  "barrel": [
   220,
   235,
   336.83,
   138.38
  ],
  "magazine": [
   430,
   345,
   412.82,
   239.48
  ],
  "stock": [
   625,
   250,
   489.75,
   315.51
  ]
 },
 {
  "mount": [
   495,
   60,
   443.06,
   210.29
  ],
  "muzzle": [
   190,
   70,
   286.6,
   81.87
  ],
  "barrel": [
   220,
   235,
   346.67,
   143.76
  ],
  "magazine": [
   400,
   345,
   348.03,
   159.26
  ],
  "stock": [
   625,
   250,
   493.99,
   310.46
  ]
 }
];
// No shoulder stock on a handgun: the stock attachment points to its grip.
const REVOLVER_LAYOUT={"mount": [480, 55, 434.71, 158.63], "muzzle": [200, 105, 334.62, 109.9], "barrel": [230, 260, 360.44, 142.13], "magazine": [380, 350, 414.88, 194.86], "stock": [670, 230, 435.28, 296.57]};
// Machine gun: AR slot boxes; attachment points at the MG muzzle, carry handle, handguard, ammo box and stock.
const MACHINE_GUN_LAYOUT={"mount": [480, 48, 420.14, 167.39], "muzzle": [190, 70, 303.25, 92.06], "barrel": [220, 235, 371.91, 161.71], "magazine": [375, 345, 380.11, 222.11], "stock": [640, 255, 479.68, 270.88]};
// White line icons per slot (viewBox 48x48).
const ICON={
 mount:'<rect x="8" y="14" width="32" height="12" rx="4"/><path d="M14 26v6h20v-6M4 20h4M40 20h4M18 14v-4h12v4"/>',
 muzzle:'<rect x="6" y="18" width="30" height="12" rx="2"/><path d="M36 21h6v6h-6M12 18v12M18 18v12M24 18v12"/>',
 barrel:'<path d="M4 22h40v4H4z"/><path d="M10 18v12M30 18v12M38 20v8"/>',
 magazine:'<path d="M16 8h14l-2 8 4 24H20l-4-24z"/><path d="M17 16h12"/>',
 stock:'<path d="M4 18h18l20-8v24l-6 4-14-10H4z"/><path d="M22 18v6"/>'
};
const $=id=>document.getElementById(id);
const call=(name,arg)=>{try{if(typeof window[name]==='function')window[name](arg===undefined?'':String(arg));}catch(e){}};
let state=null,drag=null,lastClick={slot:'',t:0},toastTimer=0;

function el(tag,cls,html){const e=document.createElement(tag);if(cls)e.className=cls;if(html!==undefined)e.innerHTML=html;return e;}
function text(s){return String(s==null?'':s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));}
function svg(slot){return '<svg viewBox="0 0 48 48">'+ICON[slot]+'</svg>';}

function render(){
 const s=state||{gun:null,slots:[],parts:[],guns:[]};
 $('root').classList.remove('hidden');
 // top bar
 const g=s.gun;
 $('gun-name').innerHTML=text(g?g.name:'총기를 선택하세요')+'<span class="caret">▾</span>';
 $('mods').textContent=g?g.mods:0;$('mods').classList.toggle('on',!!(g&&g.mods));
 $('ammo-name').textContent=g?(g.ammo||CLASS[g.cls]||''):'';
 $('loaded').textContent=g?g.loaded:'-';$('stock').textContent=g?g.stock:'-';
 const kind=g&&g.stats&&g.stats.art;
 const art=g?(kind==='revolver'?REVOLVER:kind==='machinegun'?MACHINE_GUN:(GUN[g.cls]||GUN[0])):'';
 if(art&&$('silhouette').getAttribute('src')!==art)$('silhouette').src=art;
 $('silhouette').classList.toggle('hidden',!art);
 if(!art)$('silhouette').removeAttribute('src');
 $('silhouette').dataset.art=g?(kind==='revolver'?'REV2':kind==='machinegun'?'MG1':(GUN_ART_IDS[g.cls]||GUN_ART_IDS[0])):'';
 renderTier(s.tier);
 renderReset(s.reset);
 renderLayout(g);
 renderStats(g);
 // slots
 const bySlot={};(s.slots||[]).forEach(x=>bySlot[x.slot]=x);
 document.querySelectorAll('.slot').forEach(box=>{
  const key=box.dataset.slot,info=bySlot[key]||{allowed:false,part:null};
  box.className='slot'+(info.part?' filled':'')+(!info.allowed&&!info.part?' off':'');
  box.dataset.label=info.part?info.part.name:SLOTS[key];
  box.innerHTML=svg(key);
  box.title=info.part?(info.part.name+' — '+info.part.desc+'\n(두 번 클릭: 해제)'):(info.allowed?SLOTS[key]+' — 비어 있음':'이 총기에는 해당 개조가 없습니다');
 });
 // parts
 const list=$('parts');list.innerHTML='';
 (s.parts||[]).forEach(p=>{
  const li=el('li',p.fits?'':'no');li.dataset.id=p.id;li.dataset.slot=p.slot;
  li.innerHTML='<div class="icon">'+svg(p.slot)+'</div><div><div class="pname">'+text(p.name)+'</div><div class="pdesc">'+text(SLOTS[p.slot]+(p.kit?' · '+p.kit+' 1개':'')+' · '+p.desc)+'</div>'+
   (p.fits?'':'<div class="pwhy">'+text(p.why)+'</div>')+'</div><div class="count" title="'+text((p.kit||'키트')+' 보유')+'">x'+p.count+'</div>';
  li.addEventListener('mousedown',e=>partDown(e,p));
  li.addEventListener('mouseenter',()=>{detail(p.name,SLOTS[p.slot]+' · '+p.desc);if(p.fits)previewOn(p.id);else previewOff();});
  list.appendChild(li);
 });
 $('parts-empty').classList.toggle('hidden',(s.parts||[]).length>0);
 list.onmouseleave=previewOff;previewKey='';   // a new state is the real stats
 renderExt(s.ext);   // P5a-2
 // gun list
 const guns=$('guns');guns.innerHTML='';
 (s.guns||[]).forEach(x=>{const li=el('li',x.equipped?'on':'',text(x.name));li.addEventListener('click',()=>{guns.classList.add('hidden');if(!x.equipped)call('hazeModSelect',x.token);});guns.appendChild(li);});
 if(!g)detail('총기를 선택하세요','총기 이름을 클릭하면 인벤토리의 헤이즈 총기 목록이 나옵니다');
 if(s.message)toast(s.message);
}
function renderLayout(g){
 const kind=g&&g.stats&&g.stats.art;
 const layout=kind==='revolver'?REVOLVER_LAYOUT:kind==='machinegun'?MACHINE_GUN_LAYOUT:(GUN_LAYOUT[g&&g.cls]||GUN_LAYOUT[0]);
 const slots={};((state&&state.slots)||[]).forEach(x=>slots[x.slot]=x);
 const links=[];
 document.querySelectorAll('.slot').forEach(box=>{
  const key=box.dataset.slot,p=layout[key],info=slots[key];
  box.style.left=(p[0]/8)+'%';box.style.top=(p[1]/4)+'%';
  links.push('<g'+(!info||(!info.allowed&&!info.part)?' class="off"':'')+'><path d="M'+p[0]+' '+p[1]+' L'+p[2]+' '+p[3]+'"/><circle cx="'+p[2]+'" cy="'+p[3]+'" r="2.5"/></g>');
 });
 $('slot-links').innerHTML=g?links.join(''):'';
 fitLayout();
}
function fitLayout(){
 const bench=$('bench'),layout=$('weapon-layout'),w=bench.clientWidth,h=bench.clientHeight;
 if(w<=0||h<=0)return;
 // wide enough for one-line labels and "value (change)" at 1080p.
 const reserve=Math.min(420,Math.max(165,w*.34));
 $('spec-panel').style.width=(reserve-30)+'px';
 const scale=Math.max(.1,Math.min((w-reserve-24)/800,(h-48)/400));
 const width=800*scale,height=400*scale;
 layout.style.left=(reserve+(w-reserve-width)/2)+'px';
 layout.style.top=Math.max(14,(h-height)/2-h*.025)+'px';
 layout.style.width=width+'px';layout.style.height=height+'px';
 layout.style.setProperty('--slot-size',Math.max(45,Math.min(92,70*scale))+'px');
 layout.style.setProperty('--slot-icon-size',Math.max(27,Math.min(59,45*scale))+'px');
 layout.style.setProperty('--slot-label-size',Math.max(10,Math.min(12,11*scale))+'px');
 fitStats();
}
// keep every stats row on one line; shrink the table font only when the panel is too narrow.
function fitStats(){
 const box=$('stats-scroll'),table=box&&box.querySelector('table');if(!table||box.clientWidth<=0)return;
 table.style.fontSize='';let size=parseFloat(getComputedStyle(table).fontSize)||12;
 while(box.scrollWidth>box.clientWidth+1&&size>9){size-=.5;table.style.fontSize=size+'px';}
}
// ResizeObserver is optional: older Ultralight builds still get window resize updates.
if(typeof ResizeObserver==='function')new ResizeObserver(fitLayout).observe($('bench'));
window.addEventListener('resize',fitLayout);
// Follow-up 3: the stats of the option under the cursor before it is installed; leaving the list restores.
let previewKey='';
function previewOn(key){if(key===previewKey)return;previewKey=key;call('hazeModPreview',key);}
function previewOff(){if(!previewKey)return;previewKey='';call('hazeModPreview','');renderStats(state&&state.gun);}
window.hazeModPreviewStats=function(json){
 if(!previewKey||!json){$('stats-scroll').classList.remove('previewing');if(!previewKey)renderStats(state&&state.gun);return;}
 let p;try{p=JSON.parse(json);}catch(e){return;}
 const g=state&&state.gun;if(!g)return;
 renderStats(Object.assign({},g,{stats:p}));$('stats-scroll').classList.add('previewing');
 // what the option changes, one per line above the blue note - "[외형 변화]" first
 const ch=(p.look?['<div class="preview-change look">[외형 변화]</div>']:[]).concat((Array.isArray(p.changes)?p.changes:[]).map(c=>
  '<div class="preview-change">'+text(c.label)+' '+text(c.mark)+'</div>'));
 $('effects-body').innerHTML='<div class="effect-none">미리보기 중: '+text(p.preview||'')+'</div>'+(ch.length?'<div class="preview-changes">'+ch.join('')+'</div>':'');
};
function renderStats(g){
 if(!(g&&g.stats&&g.stats.preview))$('stats-scroll').classList.remove('previewing');
 $('stats-class').textContent=g?(g.cls===2?(g.stats&&g.stats.art==='akimbo'?'아킴보 · 권총':g.stats&&g.stats.art==='revolver'?'권총 · 리볼버':'권총 · 탄창식'):(CLASS[g.cls]||'총기 사양')):'총기 사양';
 const stats=g&&g.stats,rows=stats&&Array.isArray(stats.rows)?stats.rows:[];
 // Native prepares real per-instance values; missing values never borrow preview numbers.
 // (change) = difference from the gun without parts, tier and constant perks.
 $('stats-body').innerHTML=rows.length?rows.map(row=>'<tr><th scope="row">'+text(row.label)+'</th><td>'+text(row.value==null?'—':row.value)+
  (row.delta?' <span class="delta">('+text(row.delta)+')</span>':'')+'</td></tr>').join(''):'<tr><td colspan="2" class="empty-value">—</td></tr>';
 const groups=stats&&Array.isArray(stats.effects)?stats.effects:[];
 $('effects-body').innerHTML=groups.length?groups.map(g=>'<div class="effect-group"><div class="effect-source">'+text(g.source)+'</div>'+
  (g.items||[]).map(i=>'<div class="effect-item"><span>'+text(i.label)+'</span><span>'+text(i.value)+'</span></div>').join('')+'</div>').join(''):
  '<div class="effect-none">적용 중인 추가 효과가 없습니다</div>';
 $('stats-effects').classList.toggle('hidden',!rows.length);
 fitStats();
 // one sentence per line (decimals such as 0.4 have no space after the dot).
 $('stats-note').textContent=String(stats&&stats.note||'').replace(/\.\s+/g,'.\n');
 $('stats-note').classList.toggle('hidden',!(stats&&stats.note));
}
function renderTier(t){
 const b=$('upgrade');
 if(!t||!t.current){b.classList.add('hidden');return;}
 b.classList.remove('hidden');
 if(!t.next){b.textContent='T'+t.current+' · '+(t.why||'강화 불가');b.classList.add('off');b.title=t.why||'';b.onmouseenter=()=>detail('T'+t.current,t.why||'');return;}
 const kit=t.kit||{},required=Number(kit.required)||1,kitName=kit.name||('T'+t.next+' 총기 개량 키트');
 b.textContent='강화 T'+t.current+' → T'+t.next+' · '+kitName+' '+required+'개';
 b.classList.toggle('off',!t.can);
 const changes=(t.changes||[]).map(c=>c.label+' '+(typeof c.pct==='number'?(c.pct>0?'+':'')+c.pct+'%':c.text||'변경')).join(' · ');
 b.title=(t.can?'':t.why+'\n')+'필요: '+kitName+' '+required+'개 · 보유 '+(Number(kit.count)||0)+'개'+(changes?'\n'+changes:'');
 b.onmouseenter=()=>detail('강화 T'+t.current+' → T'+t.next,'필요: '+kitName+' '+required+'개 · '+(changes||'변화 없음')+(t.can?'':' · '+t.why)+' · 개조 부품은 유지, 강화 후 장탄 0');
}
// the reset-mods button - grey while the gun is already at its base state; a confirmation first.
function renderReset(r){
 const b=$('reset-mods');
 if(!r){b.classList.add('hidden');$('confirm').classList.add('hidden');return;}
 b.classList.remove('hidden');b.classList.toggle('off',!r.can);
 b.title=r.can?'장착된 부품을 모두 해제하고 기본 상태로 되돌립니다':'이미 기본 상태입니다';
 if(!r.can)$('confirm').classList.add('hidden');
}
function detail(title,body){$('detail').innerHTML='<b>'+text(title)+'</b>'+text(body);}
function toast(msg){const t=$('toast');t.textContent=msg;t.classList.remove('hidden');clearTimeout(toastTimer);toastTimer=setTimeout(()=>t.classList.add('hidden'),2600);}

// ---- drag (mouse events) ----
// double click on a part in the list installs it (same as dropping it on its slot; a filled slot swaps).
let lastPart={id:'',t:0};
function partDown(e,p){
 if(e.button!==0)return;
 const now=Date.now();
 if(lastPart.id===p.id&&now-lastPart.t<380){lastPart={id:'',t:0};e.preventDefault();if(p.fits)call('hazeModInstall',p.id);else toast(p.why);return;}
 lastPart={id:p.id,t:now};startDrag(e,p);
}
function startDrag(e,p){
 if(e.button!==0)return;e.preventDefault();
 if(!p.fits){toast(p.why);return;}
 const ghost=el('div','icon',svg(p.slot));ghost.style.cssText='position:fixed;pointer-events:none;z-index:9;opacity:.85;border-color:#f2b544';
 document.body.appendChild(ghost);
 drag={part:p,ghost,li:e.currentTarget};drag.li.classList.add('dragging');moveDrag(e);
}
function slotAt(x,y){
 let hit=null;document.querySelectorAll('.slot').forEach(b=>{const r=b.getBoundingClientRect();if(x>=r.left&&x<=r.right&&y>=r.top&&y<=r.bottom)hit=b;});return hit;
}
function moveDrag(e){
 if(!drag)return;drag.ghost.style.left=(e.clientX-26)+'px';drag.ghost.style.top=(e.clientY-26)+'px';
 document.querySelectorAll('.slot').forEach(b=>b.classList.remove('target','reject'));
 const b=slotAt(e.clientX,e.clientY);if(b)b.classList.add(b.dataset.slot===drag.part.slot?'target':'reject');
}
function endDrag(e){
 if(!drag)return;const d=drag;drag=null;d.ghost.remove();d.li.classList.remove('dragging');
 document.querySelectorAll('.slot').forEach(b=>b.classList.remove('target','reject'));
 const b=slotAt(e.clientX,e.clientY);if(!b)return;
 if(b.dataset.slot!==d.part.slot){toast(SLOTS[d.part.slot]+' 부품입니다');return;}
 call('hazeModInstall',d.part.id);
}
function cancelDrag(){
 if(!drag)return;const d=drag;drag=null;d.ghost.remove();d.li.classList.remove('dragging');
 document.querySelectorAll('.slot').forEach(b=>b.classList.remove('target','reject'));
}
document.addEventListener('mousemove',moveDrag);
document.addEventListener('mouseup',endDrag);

// ---- slots: double click removes ----
document.querySelectorAll('.slot').forEach(b=>{
 b.addEventListener('click',()=>{
  const now=Date.now(),key=b.dataset.slot;
  if(lastClick.slot===key&&now-lastClick.t<380){lastClick={slot:'',t:0};if(b.classList.contains('filled'))call('hazeModRemove',key);return;}
  lastClick={slot:key,t:now};
 });
 b.addEventListener('mouseenter',()=>{if(b.title)detail(b.dataset.label,b.title.split('\n')[0].split(' — ')[1]||'');});
});
$('gun-name').addEventListener('click',()=>$('guns').classList.toggle('hidden'));
$('close').addEventListener('click',()=>call('hazeModClose'));
$('reset-mods').addEventListener('click',()=>{const r=state&&state.reset;if(r&&r.can)$('confirm').classList.remove('hidden');else toast('이미 기본 상태입니다');});
$('reset-mods').addEventListener('mouseenter',()=>detail('개조 초기화',$('reset-mods').title||''));
$('confirm-yes').addEventListener('click',()=>{$('confirm').classList.add('hidden');call('hazeModReset');});
$('confirm-no').addEventListener('click',()=>$('confirm').classList.add('hidden'));
$('upgrade').addEventListener('click',()=>{const t=state&&state.tier;if(t&&t.can)call('hazeModUpgrade');else if(t)toast(t.why||'강화할 수 없습니다');});
document.addEventListener('keydown',e=>{if(e.key==='Escape'||e.keyCode===27){if(!$('confirm').classList.contains('hidden'))$('confirm').classList.add('hidden');else if(!$('guns').classList.contains('hidden'))$('guns').classList.add('hidden');else call('hazeModClose');}});

// 1.0 final review: the native side closed the window (Esc / B / button) - nothing pending survives it.
window.hazeModClosed=function(){cancelDrag();lastPart={id:'',t:0};$('confirm').classList.add('hidden');$('guns').classList.add('hidden');};
window.hazeModState=function(json){try{state=JSON.parse(json);}catch(e){return;}render();};

// Outside the game (plain browser preview only) show sample data so the layout can be checked.
setTimeout(()=>{if(state||typeof window.hazeModInstall==='function')return;
 window.hazeModState(JSON.stringify({gun:{name:'Haze HK416 (T2) [Mod 2]',cls:0,mods:2,loaded:40,capacity:40,stock:230,ammo:'5.56mm',stats:{rows:[{label:'피해',value:'27.2',delta:'+5.2'},{label:'RPM',value:'375',delta:''},{label:'장탄수',value:'23발',delta:'+8'},{label:'반동',value:'1.62°',delta:'-0.18'},{label:'일반 퍼짐 · 기본 / 최대',value:'2.2 / 3.26°',delta:'0 / -0.34'},{label:'정조준 퍼짐 · 기본 / 최대',value:'0.22 / 1.63°',delta:'0 / -0.17'},{label:'발당 누적 퍼짐',value:'0.75°',delta:''},{label:'퍼짐 회복',value:'0.4°/초',delta:''},{label:'정조준 확대',value:'1.5배',delta:''},{label:'이동 속도 · 일반 / 정조준',value:'95 / 38%',delta:'-5 / -2'}],effects:[{source:'강화 T2 → T3',items:[{label:'피해',value:'+12.5%'},{label:'반동',value:'-10%'},{label:'일반 퍼짐 최대',value:'-9.4%'}]},{source:'대용량 탄창',items:[{label:'장탄수',value:'+50%'},{label:'이동 속도',value:'-5%'}]},{source:'퍽 · 총기 숙련',items:[{label:'피해',value:'+20%'},{label:'피해 (레벨 성장)',value:'+4%'}]}],note:'서서 정지한 상태 · 상시 효과만 반영. 괄호 안은 개조 부품·강화·상시 퍽이 없는 기본값 대비 변화량입니다. (브라우저 미리보기 예시 값)'}},
  reset:{can:true},tier:{current:2,next:3,cost:0,kit:{id:'3521',name:'T3 총기 개량 키트',count:1,required:1},can:true,why:'',changes:[{label:'피해',pct:5},{label:'기본 탄퍼짐',pct:-5},{label:'최대 탄퍼짐',pct:-9}]},
  slots:[{slot:'magazine',allowed:true,part:{id:'demo_magazine',name:'대용량 탄창(AR)',desc:'장탄수 증가, 기동성 감소'}},{slot:'muzzle',allowed:true,part:null},
   {slot:'barrel',allowed:true,part:null},{slot:'stock',allowed:true,part:{id:'part_013',name:'전술 개머리판',desc:'반동 및 정조준 탄퍼짐 감소, 기동성 감소'}},{slot:'mount',allowed:false,part:null}],
  parts:[{id:'part_009',name:'보정기',slot:'muzzle',count:1,desc:'반동 및 최대 탄퍼짐 감소, 연속 사격 시 탄퍼짐 증가',fits:true,why:''},
   {id:'part_010',name:'샤프 슈터 배럴',slot:'barrel',count:2,desc:'사격 안정성 증가, 데미지 감소',fits:true,why:''},
   {id:'part_006',name:'초크',slot:'muzzle',count:1,desc:'산탄 집중도 증가, 반동 증가',fits:false,why:'이 총기에는 장착할 수 없습니다'}],
  guns:[{token:'i:1',name:'Haze HK416 (T2) [Mod 2]',equipped:true},{token:'f:03000801',name:'Haze HK416 (T2)',equipped:false},{token:'f:0300101B',name:'Haze Remington 870 (T2)',equipped:false}],
  message:''}));},400);
// P5a-2: FO4-style pack gun - positions (each with its kit) and the looks of the selected position.
let extSel=-1,lastExt={key:'',t:0};
function extDouble(key){const now=Date.now();const hit=lastExt.key===key&&now-lastExt.t<380;lastExt=hit?{key:'',t:0}:{key:key,t:now};return hit;}
const legacyHint=$('parts-hint').innerHTML;
// approved design 3. Default identity and equipped state are separate.
const defaultTag='<span class="ext-default-tag">DEFAULT · 기본</span>';
// a free look (o.free) or a free position needs no kit; a paid look installed there gives its kit back.
function extCostHint(p,isDefault,on,o){
 const curPaid=!!(p.look&&!p.free&&!p.look.free);
 if(isDefault){
  if(on)return '기본 구성 · 제거 불가 · 추가 개조 효과 없음';
  return '기본으로 복귀 · 추가 개조 효과 없음'+(curPaid?' · '+(p.kit||'키트')+' 1개 반환':' · 재료 소모 없음');
 }
 if(p.free||(o&&o.free))return '무료 전환 · 재료 소모 없음'+(curPaid?' · 장착 중인 옵션의 '+(p.kit||'키트')+' 1개 반환':'');
 return '필요: '+(p.kit||'키트')+' 1개';
}
function renderExt(x){
 previewOff();   // follow-up 3: a rebuilt list ends the preview
 $('parts-hint').innerHTML=x?'왼쪽 옵션을 두 번 클릭하면 선택합니다. <span class="ext-default-tag">DEFAULT · 기본</span>은 원래 구성입니다.<br>장착한 대체 옵션을 두 번 클릭하면 기본으로 돌아갑니다. 유료 자리만 키트를 반환하며, 무료 자리는 재료 이동이 없습니다.':legacyHint;
 let panel=$('ext-panel');
 if(!panel){panel=el('div','');panel.id='ext-panel';$('weapon-layout').appendChild(panel);}
 document.querySelectorAll('.slot').forEach(box=>box.classList.toggle('hidden',!!x));
 $('slot-links').classList.toggle('hidden',!!x);
 // the pack gun keeps its gun-class artwork (set by render() like a Haze gun), above the position cards.
 $('weapon-layout').classList.toggle('ext',!!x);
 panel.classList.toggle('hidden',!x);
 if(!x){extSel=-1;return;}
 const positions=x.positions||[];
 if(extSel<0||extSel>=positions.length)extSel=positions.length?0:-1;
 panel.innerHTML='';
 positions.forEach(p=>{
  // a position with MODDEFAULT shows its default when nothing is installed; MODCOST free needs no kit.
  // Default entries use the approved cyan stripe; equipped status remains gold.
  const row=el('div','ext-pos'+(p.index===extSel?' on':'')+(p.look?' filled':'')+(!p.look&&p.default&&!p.blockedBy?' ext-default':'')+(p.free?' ext-free':'')+(p.blockedBy?' ext-blocked':''));
  // MODBLOCK: a position blocked by an installed look is greyed with the blocker's name.
  row.innerHTML='<div class="ext-name">'+text(p.name)+'</div><div class="ext-look">'+text(p.blockedBy?p.blockedBy+' 장착 중':p.look?p.look.name:p.default?p.default.name:'비어 있음')+(!p.look&&p.default&&!p.blockedBy?defaultTag:'')+'</div>'+
   '<div class="ext-kit">'+text(p.free?'무료':(p.kit||'키트')+' x'+p.kitCount)+'</div>';
  row.title=p.look?(p.look.name+(p.look.kind?' · '+p.look.kind:'')+(p.look.desc?' — '+p.look.desc:'')+(p.free||p.look.free?(p.default?'\n(두 번 클릭: 기본으로)':'\n(두 번 클릭: 해제)'):(p.default?'\n(두 번 클릭: 기본으로, 키트 반환)':'\n(두 번 클릭: 해제, 키트 반환)'))):'클릭해서 외형을 고르세요';
  row.addEventListener('click',()=>{if(extDouble('p'+p.index)&&p.look){call('hazeModRemove','ext:'+p.index);return;}extSel=p.index;renderExt(x);});
  panel.appendChild(row);
 });
 const list=$('parts');list.innerHTML='';
 const cur=positions[extSel];
 // a virtual default (MODDEFAULT -) first; a default entry = back to the default, never needs a kit.
 const opts=(cur&&cur.options||[]).slice();
 if(cur&&cur.default&&cur.default.index<0)opts.unshift({index:-1,id:'',name:cur.default.name,kind:'',desc:'',default:true});
 opts.forEach(o=>{
  const isDefault=!!o.default;
  const on=isDefault?!cur.look:!!(cur.look&&cur.look.index===o.index);
  const needKit=!isDefault&&!cur.free&&!o.free;   // a free look needs no kit
  // a look its parent does not allow now (o.locked) or a blocked position: listed, greyed, with the reason
  const lockText=!isDefault&&!on?(o.locked||(cur.blockedBy?'함께 쓸 수 없음: '+(cur.blockedAt?cur.blockedAt+'의 ':'')+cur.blockedBy:'')):'';
  const li=el('li',(on?'on':(!needKit||cur.kitCount>0?'':'no'))+(isDefault?' ext-default':'')+(cur.free||o.free?' ext-free':'')+(lockText?' ext-locked':''));
  li.innerHTML='<div class="icon">'+svg('mount')+'</div><div><div class="pname">'+text(isDefault?cur.default.name:o.name)+'</div>'+(isDefault?defaultTag:'')+'<div class="pdesc">'+text(isDefault?'기본 외형 · 추가 개조 효과 없음':cur.name+(o.kind?' · '+o.kind:'')+(o.desc?' · '+o.desc:''))+'</div>'+
   (lockText?'<div class="pwhy">'+text(lockText)+'</div>':!needKit||cur.kitCount>0||on?'':'<div class="pwhy">'+text((cur.kit||'키트')+'가 없습니다')+'</div>')+'</div><div class="count ext-status">'+(on?'장착':lockText?'잠김':(cur.free||o.free)&&!isDefault?'무료':'')+'</div>';
  if(lockText)li.title=lockText;
  li.addEventListener('click',()=>{if(!extDouble('o'+extSel+':'+o.index))return;if(on)return;
   if(lockText){toast(lockText);return;}   // locked (parent rule) / MODBLOCK
   if(isDefault){call('hazeModRemove','ext:'+extSel);return;}
   if(needKit&&cur.kitCount<1){toast((cur.kit||'키트')+'가 없습니다');return;}call('hazeModInstall','ext:'+extSel+':'+o.index);});
  li.addEventListener('mouseenter',()=>{detail(isDefault?cur.default.name:o.name,lockText?lockText:cur.name+' · '+extCostHint(cur,isDefault,on,o));
   if(on||lockText)previewOff();else previewOn('ext:'+extSel+':'+(isDefault?'-':o.index));});
  list.appendChild(li);
 });
 $('parts-empty').classList.toggle('hidden',opts.length>0);
 list.onmouseleave=previewOff;
}

})();
