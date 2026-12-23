'use strict';
// hazeHitMarker("hit|1.00|1.00|0") — kind|scale|opacity|style; kinds: hit, head, crit, crithead, kill.
// Restarts the animation on every call. opacity (0.1-1, missing = 1) is the peak of the fade animation.
// N2: style 0 = the original markers in index.html; 1-11 = the HUD preset markers (MCM [HitMarker] iStyle),
// rebuilt as plain SVG lines/polygons (no mask/use, for Ultralight). Colours keep the meaning of style 0: a normal hit in the
// style's own colour, head = red, critical = yellow, critical head = red with a yellow edge, kill = red.
(function(){
  const box=document.getElementById('marker'),kinds=['hit','head','crit','crithead','kill'];
  const original=box.innerHTML;
  const RED='#ff2b2b',YEL='#ffd21f',KILL='#e01b1b',EDGE='rgba(0,0,0,.35)';
  const quad=f=>[[1,1],[1,-1],[-1,1],[-1,-1]].map(([x,y])=>f(x,y));
  const axes=f=>[[0,-1],[1,0],[0,1],[-1,0]].map(([x,y])=>f(x,y));
  const xLines=(i,o,w)=>quad((x,y)=>({l:[x*i,y*i,x*o,y*o],w}));
  const plusLines=(i,o,w)=>axes((x,y)=>({l:[x*i,y*i,x*o,y*o],w}));
  // tip on the axis at `tip`, base at `base` with half width `half` (inward when tip < base)
  const axisTri=(tip,base,half,outline,w)=>axes((x,y)=>({p:[x*tip,y*tip,x*base+y*half,y*base+x*half,x*base-y*half,y*base-x*half],open:!!outline,closed:true,w}));
  const diagWedge=(tip,base,half)=>quad((x,y)=>({p:[x*tip,y*tip,x*base+y*half,y*base-x*half,x*base-y*half,y*base+x*half]}));
  // index = MCM option (0 is the original markup)
  const S=[null,
    {c:'#ffffff',s:()=>xLines(8,13,1.6)},                                            // 1 minimal
    {c:'#e0ecb8',s:()=>quad((x,y)=>({p:[x*14,y*7,x*14,y*14,x*7,y*14],open:true,w:2.4}))},   // 2 tactical brackets
    {c:'#efe8d6',s:()=>axisTri(8,16,4)},                                              // 3 Skyrim-style inward triangles
    {c:'#ffffff',s:()=>[{r:15,w:2}].concat(xLines(6,12,2.4))},                        // 4 ring + X
    {c:'#ffffff',s:()=>plusLines(10,17,2.4)},                                         // 5 short ticks
    {c:'#ffffff',s:()=>diagWedge(6,18,2.4)},                                          // 6 heavy wedges
    {c:'#8fe9ff',s:()=>axisTri(9,17,5,true,2)},                                       // 7 hologram outlined triangles
    {c:'#ffffff',s:()=>xLines(5,14,2.6)},                                             // 8 X
    {c:'#ffffff',s:()=>xLines(7,15,2.2),k:()=>[{r:19,w:2}]},                          // 9 X, kill ring
    {c:'#9fe870',s:()=>[{q:13,w:2.4,dash:'8 10',off:4}]},                             // 10 LCD dashed square
    {c:'#efe1c6',s:()=>axisTri(16,10,4)}                                              // 11 outward arrowheads
  ];
  const n=v=>(+v).toFixed(2);
  function draw(shapes,fill,edge,edgeWidth){
    let out='';
    for(const s of shapes){
      if(s.l){const [a,b,c,d]=s.l,line=(col,w)=>`<line x1="${n(a)}" y1="${n(b)}" x2="${n(c)}" y2="${n(d)}" stroke="${col}" stroke-width="${n(w)}"/>`;
        out+=line(edge,s.w+edgeWidth)+line(fill,s.w);}
      else if(s.p){const pts=s.p.map(n).join(' ');
        if(s.open){const tag=s.closed?'polygon':'polyline';
          out+=`<${tag} points="${pts}" fill="none" stroke="${edge}" stroke-width="${n(s.w+edgeWidth)}" stroke-linejoin="round"/><${tag} points="${pts}" fill="none" stroke="${fill}" stroke-width="${n(s.w)}" stroke-linejoin="round"/>`;}
        else out+=`<polygon points="${pts}" fill="${fill}" stroke="${edge}" stroke-width="${n(edgeWidth/2+.3)}" stroke-linejoin="round"/>`;}
      else if(s.r){const c=(col,w)=>`<circle r="${n(s.r)}" fill="none" stroke="${col}" stroke-width="${n(w)}"/>`;out+=c(edge,s.w+edgeWidth)+c(fill,s.w);}
      else if(s.q){const r=(col,w)=>`<rect x="${-s.q}" y="${-s.q}" width="${2*s.q}" height="${2*s.q}" fill="none" stroke="${col}" stroke-width="${n(w)}" stroke-dasharray="${s.dash}" stroke-dashoffset="${s.off}"/>`;out+=r(edge,s.w+edgeWidth)+r(fill,s.w);}
    }
    return out;
  }
  function build(style){
    const st=S[style],shapes=st.s();
    const g=(id,fill,edge,edgeWidth,extra,cls)=>`<svg id="${id}" class="mk" viewBox="-32 -32 64 64"><g${cls?` class="${cls}"`:''}>${draw(shapes.concat(extra||[]),fill,edge,edgeWidth)}</g></svg>`;
    return g('hit',st.c,EDGE,1.2)+g('head',RED,EDGE,1.2)+g('crit',YEL,EDGE,1.2)+g('crithead',RED,YEL,2)+g('kill',KILL,EDGE,1.2,st.k?st.k():[],'k');
  }
  let style=0,timer=0;
  function setStyle(next){
    if(next===style)return;
    clearTimeout(timer);box.innerHTML=next===0?original:build(next);style=next;
  }
  window.hazeHitMarker=function(arg){
    const parts=String(arg||'').split('|'),kind=parts[0],scale=Number(parts[1]),opacity=parts.length>2?Number(parts[2]):1;
    if(!kinds.includes(kind))return;
    const want=parts.length>3?Number(parts[3]):0;
    setStyle(Number.isInteger(want)&&want>=0&&want<S.length?want:0);
    box.style.setProperty('--s',Number.isFinite(scale)&&scale>=0.5&&scale<=3?scale:1);
    box.style.setProperty('--o',Number.isFinite(opacity)&&opacity>=0.1&&opacity<=1?opacity:1);
    box.hidden=false;
    for(const k of kinds){const el=document.getElementById(k);el.classList.remove('play');}
    const el=document.getElementById(kind);void el.getBoundingClientRect();el.classList.add('play');
    clearTimeout(timer);timer=setTimeout(()=>{el.classList.remove('play');},kind==='kill'?1450:950);
  };
})();
