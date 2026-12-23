'use strict';
// Decorative perimeter only; this view never draws or replaces a crosshair.
// SVG is built only on style changes; normal updates change existing gauges.
const byId=id=>document.getElementById(id);
const text=(id,value)=>{const el=byId(id);if(el.textContent!==value)el.textContent=value;};
const fraction=value=>Number.isFinite(value)?Math.max(0,Math.min(1,value)):0;
const path=(d,cls='')=>`<path class="${cls}" d="${d}"/>`;
const circle=(r,cls='',extra='')=>`<circle cx="50" cy="50" r="${r}" class="${cls}" ${extra}/>`;
function ticks(){
  let out='';
  for(let i=0;i<60;i++){
    const a=i*Math.PI/30,inner=i%15===0?39:43,outer=46;
    out+=path(`M${(50+Math.sin(a)*inner).toFixed(2)} ${(50-Math.cos(a)*inner).toFixed(2)}L${(50+Math.sin(a)*outer).toFixed(2)} ${(50-Math.cos(a)*outer).toFixed(2)}`,i%15===0?'':'fine');
  }
  return out;
}
const dialTicks=ticks();
const brackets=path('M14 5H5V14 M86 5H95V14 M5 86V95H14 M95 86V95H86','fine');
function shape(power,style){
  let out='';
  if(power===2){
    if(style===0)out=path('M6 30V6H30 M70 6H94V30 M94 70V94H70 M30 94H6V70');
    if(style===1){
      out=path('M6 32V6H32 M68 6H94V32 M94 68V94H68 M32 94H6V68')+
          path('M39 6H61 M94 39V61 M61 94H39 M6 61V39','fine');
      for(let i=0;i<4;i++)out+=path(`M${39+i*7} 6V9 M94 ${39+i*7}H91 M6 ${39+i*7}H9`,'fine');
      out+=path('M50 2V12 M2 50H12 M88 50H98');
      for(let i=0;i<4;i++)out+=`<rect class="round" data-round="${i}" x="${40+i*6}" y="83" width="3" height="7"/>`;
    }
    if(style===2)out=path('M6 37V16L16 6H39 M61 6H84L94 16V39 M94 61V84L84 94H61 M39 94H16L6 84V63')+
       path('M6 16L16 6 M84 94L94 84','strong')+path('M76 9L81 14 M82 9L87 14 M88 9L92 13','accent');
  }else{
    if(style===0){
      out=circle(44,'','pathLength="100" stroke-dasharray="21 4" transform="rotate(-85 50 50)"');
      if(power===3)out=path('M20 18A44 44 0 0 0 20 82 M80 18A44 44 0 0 1 80 82')+brackets;
    }
    if(style===1)out=dialTicks+circle(39,'fine','pathLength="100" stroke-dasharray="21 4" transform="rotate(-85 50 50)"');
    if(style===2){
      out=path('M8 39A43 43 0 0 1 42 8L46 12H54L58 8A43 43 0 0 1 92 39 M92 61A43 43 0 0 1 58 92L54 88H46L42 92A43 43 0 0 1 8 61')+
          path('M8 43L12 48L8 53 M92 43L88 48L92 53','accent')+path('M15 28A38 38 0 0 1 34 14 M66 86A38 38 0 0 1 85 72','fine');
      if(power===3)out=path('M29 9H22L9 22V78L22 91H29 M71 9H78L91 22V78L78 91H71')+
          path('M23 18L15 26V74L23 82 M77 18L85 26V74L77 82','accent')+path('M6 39V44 M6 48V53 M94 47V52 M94 56V61','fine');
    }
    // Inset arc shows duration (Overheat) or charge (Dead Eye). Center stays empty.
    out+=circle(style===1?35:40,'progress-arc accent','pathLength="100" stroke-dasharray="100 100" stroke-dashoffset="100" transform="rotate(-90 50 50)"');
  }
  return `<svg viewBox="0 0 100 100" aria-hidden="true">${out}</svg>`;
}
const frames=[null,byId('overheat'),byId('curtain'),byId('deadeye')];
function setStyle(power,style){
  const el=frames[power];if(!el)return;
  style=Number.isInteger(style)&&style>=0&&style<=3?style:1;
  if(el.dataset.style===String(style))return;
  el.dataset.style=String(style);el.querySelector('.frame').innerHTML=style===3?'':shape(power,style);
}
for(let i=1;i<=3;i++)setStyle(i,1);
window.hazeSkillUpdate=function(raw){
  const data=typeof raw==='string'?JSON.parse(raw):raw;
  const power=Number.isInteger(data.power)?data.power:0;
  setStyle(power,data.style);
  const enabled=data.style!==3;
  const fired=data.fired===true;
  const p=fired&&power===3?1:data.charging?fraction(data.progress):0;
  const f=fraction(data.fraction);
  const seconds=Number.isFinite(data.remaining)?Math.max(0,data.remaining):0;
  const rounds=Number.isFinite(data.shots)?Math.max(0,Math.min(4,Math.floor(data.shots))):0;
  frames[1].hidden=!enabled||power!==1;
  frames[2].hidden=!enabled||power!==2||(!fired&&rounds===0);
  frames[3].hidden=!enabled||power!==3;
  frames[2].classList.toggle('finale',rounds===1||(fired&&power===2));
  for(let i=1;i<=3;i++)frames[i].classList.toggle('fired',fired&&power===i);
  frames[3].classList.toggle('ready',p>=1);
  byId('charge').classList.toggle('ready',p>=1);
  text('percent',`${Math.floor(p*100)}%`);
  text('hint',p>=1?'정조준을 해제해 발사':data.charging?'정조준 유지':'정조준을 2초 유지해 충전');
  text('curtain-rounds',String(rounds));text('curtain-name',rounds===1?'커튼콜 · 피날레':'커튼콜');
  for(const id of ['seconds','curtain-seconds','deadeye-seconds'])text(id,`${seconds.toFixed(1)}초`);
  byId('duration-fill').style.transform=`scaleX(${f})`;
  byId('curtain-fill').style.transform=`scaleX(${f})`;
  byId('fill').style.transform=`scaleX(${p})`;
  const frame=frames[power];
  if(frame){
    const arc=frame.querySelector('.progress-arc');
    if(arc)arc.style.strokeDashoffset=String(100*(1-(power===3?p:f)));
    for(const mark of frame.querySelectorAll('.round'))mark.classList.toggle('spent',Number(mark.dataset.round)>=rounds);
  }
  const notice=String(data.notice||'');
  const el=byId('notice');
  // (1.0): MCM position (% from the top) and text size; many rows still shrink to stay above the bottom edge.
  const top=Number(data.noticeTop)>=5&&Number(data.noticeTop)<=95?Number(data.noticeTop):72;
  const size=Number(data.noticeSize)>=10&&Number(data.noticeSize)<=40?Number(data.noticeSize):18;
  const key=`${notice}|${top}|${size}`;
  if(el.dataset.key!==key){
    el.dataset.key=key;
    el.textContent=notice;
    el.style.top=`${top}%`;
    const rows=notice?notice.split('\n').length:0;
    el.style.fontSize=`${Math.min(size,window.innerHeight*Math.max(.05,.99-top/100)/Math.max(1,rows)/1.65)}px`;
  }
  el.hidden=!notice;
};
