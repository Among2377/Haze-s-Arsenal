(function(){
  'use strict';
  const panel=document.getElementById('hud');
  const notice=document.getElementById('combatNotice');
  const headshotRow=document.getElementById('headshotNotice'),criticalRow=document.getElementById('criticalNotice');
  const labels=['','Reloading..','탄종 불일치','Need Reloading!!','탄약 없음','작동 중지','Need Cycling!!'];
  const number=(value,min,max,fallback)=>Number.isFinite(Number(value))?Math.max(min,Math.min(max,Number(value))):fallback;
  const parse=raw=>{try{const value=typeof raw==='string'?JSON.parse(raw):raw;return value&&typeof value==='object'&&!Array.isArray(value)?value:null;}catch(_){return null;}};
  let visible=false,headshotEnabled=true,criticalEnabled=true,headshotUntil=0,criticalUntil=0,timer=null,generation=0;
  const clock=()=>performance.now();
  // One replaceable debug row in the existing view. Created only when used;
  // no notification queue, new view, animation loop or damage event.
  let locationDebug=null,locationDebugTimer=null;
  function clearLocationDebug(){
    if(locationDebugTimer!==null)clearTimeout(locationDebugTimer);locationDebugTimer=null;
    if(locationDebug){locationDebug.hidden=true;locationDebug.textContent='';}
  }
  window.ufgLocationDebugClear=clearLocationDebug;
  window.ufgLocationDebug=function(raw){
    const data=parse(raw);if(!visible||panel.hidden||!data||typeof data.text!=='string')return;
    if(!locationDebug){
      locationDebug=document.createElement('div');locationDebug.id='locationDebug';
      locationDebug.style.cssText='position:fixed;left:2%;top:6%;max-width:80%;padding:8px 14px;background:rgba(0,0,0,.72);color:#fff;font:20px/1.4 sans-serif;text-shadow:0 1px 3px #000;pointer-events:none;white-space:pre-wrap;z-index:100';
      document.body.appendChild(locationDebug);
    }
    clearLocationDebug();locationDebug.textContent=data.text.slice(0,300);locationDebug.hidden=false;
    locationDebugTimer=setTimeout(clearLocationDebug,number(data.ttl,300,5000,1800));
  };
  function clearNotice(){
    generation++;if(timer!==null)clearTimeout(timer);timer=null;headshotUntil=0;criticalUntil=0;
    notice.hidden=true;headshotRow.hidden=true;criticalRow.hidden=true;
  }
  function renderNotice(){
    const now=clock(),head=visible&&headshotEnabled&&headshotUntil>now,critical=visible&&criticalEnabled&&criticalUntil>now;
    headshotRow.hidden=!head;criticalRow.hidden=!critical;notice.hidden=!head&&!critical;
  }
  function scheduleExpiry(){
    const ticket=++generation;if(timer!==null)clearTimeout(timer);timer=null;
    const expire=()=>{
      if(ticket!==generation)return;
      timer=null;renderNotice();scheduleExpiry();
    };
    const now=clock(),active=[headshotEnabled?headshotUntil:0,criticalEnabled?criticalUntil:0].filter(until=>until>now);
    if(visible&&active.length)timer=setTimeout(expire,Math.max(1,Math.min(...active)-now));
  }
  // Prisma visibility alone does not reset DOM timers. Native hide/reopen
  // transitions call these even when the cached ammo payload is unchanged.
  window.ufgHide=function(){visible=false;clearNotice();clearLocationDebug();panel.hidden=true;};
  window.ufgShow=function(){visible=true;panel.hidden=false;};
  window.ufgCombatNoticeClear=function(){clearNotice();};
  window.ufgCombatNoticeSettings=function(raw){
    const data=parse(raw);if(!data)return;
    if(typeof data.headshot==='boolean')headshotEnabled=data.headshot;
    if(typeof data.critical==='boolean')criticalEnabled=data.critical;
    if(!headshotEnabled)headshotUntil=0;if(!criticalEnabled)criticalUntil=0;
    renderNotice();scheduleExpiry();
  };
  window.ufgCombatNotice=function(raw){
    const data=parse(raw);if(!data||!visible||panel.hidden)return;
    // Native delivery is authoritative even if a previous settings task was
    // invalidated by a menu hide before it reached this view.
    if(typeof data.headshotEnabled==='boolean')headshotEnabled=data.headshotEnabled;
    if(typeof data.criticalEnabled==='boolean')criticalEnabled=data.criticalEnabled;
    if(!headshotEnabled)headshotUntil=0;if(!criticalEnabled)criticalUntil=0;
    const head=data.headshot===true&&headshotEnabled,critical=data.critical===true&&criticalEnabled;
    if(!head&&!critical)return;
    // Each kind owns one fixed row and deadline. A headshot and a delayed
    // critical can both remain visible without asserting they are the same hit.
    const until=clock()+number(data.ttl,300,5000,1600);
    if(head)headshotUntil=until;if(critical)criticalUntil=until;
    renderNotice();scheduleExpiry();
  };
  // N2: 12 ammo HUD styles (MCM [HUD] iStyle) and the held gun's full name.
  // Name rule: "Haze"/"Haze*" prefix dropped; "(T3)", "[Mod 2]", "[AR]" become whole chips on the second line;
  // the base name stays on one line - it shrinks to 75 % of the style size, then ends with an ellipsis.
  const weaponEl=document.getElementById('weapon'),tagsEl=document.getElementById('tags'),roundsEl=document.getElementById('singleRounds');
  const magEl=document.getElementById('mag'),magFill=document.getElementById('magFill');
  const arc=document.getElementById('arc'),arcTicks=document.getElementById('arcTicks'),arcCount=document.getElementById('arcCount');
  const styleCount=12,magStyles={2:1,4:1,8:1,11:1};
  let shownStyle=-1,shownName=null,magKey='',arcKey='',needFit=false;
  function splitName(raw){
    let s=String(raw||'').trim();const tags=[];
    s=s.replace(/^Haze\*?\s+/,'');
    s=s.replace(/\s*\((T\d+)\)/g,(m,t)=>{tags.push(t);return ' ';});
    s=s.replace(/\s*\[([^\]]+)\]/g,(m,t)=>{tags.push(t);return ' ';});
    s=s.replace(/\s+/g,' ').trim();
    return {base:s||String(raw||''),tags};
  }
  function fitName(){
    weaponEl.style.fontSize='';
    const base=parseFloat(getComputedStyle(weaponEl).fontSize)||12;
    for(let size=base;weaponEl.scrollWidth>weaponEl.clientWidth+1&&size>base*.75;){size=Math.max(base*.75,size-.5);weaponEl.style.fontSize=size+'px';}
  }
  function renderName(raw,style){
    if(raw===shownName&&style===shownStyle)return;
    const n=splitName(raw);
    weaponEl.textContent=n.base;
    while(tagsEl.firstChild)tagsEl.removeChild(tagsEl.firstChild);
    for(const t of n.tags){const c=document.createElement('span');c.className='tag';c.textContent=t;tagsEl.appendChild(c);}
    shownName=raw;needFit=true;
  }
  function segments(capacity){return Math.max(1,Math.min(capacity,40));}
  function renderMag(style,loaded,capacity,dual){
    const on=!dual&&magStyles[style]===1,count=segments(capacity),lit=Math.round(Math.min(1,loaded/capacity)*count);
    const key=on?count+':'+lit:'';
    if(key===magKey)return;magKey=key;
    while(magEl.firstChild)magEl.removeChild(magEl.firstChild);
    if(!on)return;
    for(let i=0;i<count;i++){const p=document.createElement('i');if(i>=lit)p.className='off';magEl.appendChild(p);}
  }
  function renderArc(style,loaded,capacity,dual,opacity,scale){
    const on=visible&&style===5&&!dual;setArc(on);if(!on){arcKey='';return;}
    const count=segments(capacity),lit=Math.round(Math.min(1,loaded/capacity)*count),key=count+':'+lit;
    arc.style.opacity=String(opacity);arc.style.transform='scale('+scale+')';arcCount.textContent=String(loaded);
    if(key===arcKey)return;arcKey=key;
    const ns='http://www.w3.org/2000/svg',span=Math.min(120,count*4),step=count>1?span/(count-1):0,start=-span/2;
    while(arcTicks.firstChild)arcTicks.removeChild(arcTicks.firstChild);
    for(let i=0;i<count;i++){
      const t=(start+i*step)*Math.PI/180,c=Math.cos(t),s=Math.sin(t),l=document.createElementNS(ns,'line');
      l.setAttribute('x1',(c*42).toFixed(2));l.setAttribute('y1',(s*42).toFixed(2));l.setAttribute('x2',(c*49).toFixed(2));l.setAttribute('y2',(s*49).toFixed(2));
      if(i>=lit)l.setAttribute('class','off');arcTicks.appendChild(l);
    }
  }
  // an <svg> has no .hidden property: toggle the attribute
  function setArc(on){if(on)arc.removeAttribute('hidden');else arc.setAttribute('hidden','');}
  const hideArc=()=>setArc(false);
  const baseHide=window.ufgHide;window.ufgHide=function(){baseHide();hideArc();};
  // review C-M3: native shows an unchanged payload with ufgShow only - bring the arc back from the last update
  let lastArc=null;
  const baseShow=window.ufgShow;window.ufgShow=function(){baseShow();if(lastArc)renderArc(...lastArc);};
  window.ufgUpdate=function(raw){
    let data;try{data=typeof raw==='string'?JSON.parse(raw):raw;}catch(_){return;}
    if(!data||typeof data!=='object')return;
    const capacity=Math.trunc(number(data.capacity,1,500,30));
    const overflow=Math.trunc(number(data.overflowLimit,0,10,0));
    const loaded=Math.trunc(number(data.loaded,0,capacity+overflow,0));
    const state=Math.trunc(number(data.status,0,6,0));
    const variant=Math.trunc(number(data.variant,0,18,0));
    // review C-L16: an unknown style number falls back to the default look (0), not the last one
    const styleRaw=Number(data.style),style=Number.isInteger(styleRaw)&&styleRaw>=0&&styleRaw<styleCount?styleRaw:0;
    if(style!==shownStyle){panel.dataset.style=String(style);needFit=true;}
    renderName(typeof data.weaponName==='string'?data.weaponName:'HK416',style);shownStyle=style;
    document.getElementById('ammoName').textContent=typeof data.ammoName==='string'&&data.ammoName.trim()?data.ammoName:'일반탄';
    const dual=data.akimbo===true;
    document.getElementById('singleRounds').hidden=dual;
    document.getElementById('akimboRounds').hidden=!dual;
    if(dual){
      document.getElementById('loadedRight').textContent=String(Math.trunc(number(data.loadedRight,0,capacity+overflow,0)));
      document.getElementById('loadedLeft').textContent=String(Math.trunc(number(data.loadedLeft,0,capacity+overflow,0)));
      document.getElementById('capacityRight').textContent=String(capacity);
      document.getElementById('capacityLeft').textContent=String(capacity);
    }
    document.getElementById('loaded').textContent=String(loaded);
    document.getElementById('capacity').textContent=String(capacity);
    document.getElementById('stock').textContent=String(Math.trunc(number(data.stock,0,2147483647,0)));
    document.getElementById('status').textContent=data.cycling&&state===1?'Cycling..':labels[state];
    panel.dataset.state=String(state);
    panel.style.right=number(data.right,0,70,4)+'%';panel.style.bottom=number(data.bottom,0,70,12)+'%';
    const scale=number(data.scale,.6,1.8,1),opacity=number(data.opacity,.2,1,.92);
    panel.style.transform='scale('+scale+')';panel.style.opacity=String(opacity);
    roundsEl.dataset.ghost='8'.repeat(String(loaded).length)+'/'+'8'.repeat(String(capacity).length);
    renderMag(style,loaded,capacity,dual);
    magFill.style.width=(dual?0:Math.min(100,loaded/capacity*100)).toFixed(1)+'%';
    window.ufgShow();
    if(needFit){needFit=false;fitName();}
    lastArc=[style,loaded,capacity,dual,opacity,scale];
    renderArc(style,loaded,capacity,dual,opacity,scale);
  };
})();
