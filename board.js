// SPDX-License-Identifier: Apache-2.0
'use strict';
const $=s=>document.querySelector(s),all=s=>[...document.querySelectorAll(s)];
const canvas=$('#scene'),ctx=canvas.getContext('2d'),frame=$('.frame'),tour=$('#tour');
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
const articles=all('.copy article'),meters=all('.meter');
// Bit order: queue, record, packet. Cortex-M4 cross-link measurements from run 52460257529.
const results=[[1076,260],[1124,260],[1124,260],[60,260],[1076,68],[1124,68],[1124,68],[60,68]];
const scenes=[
 [0,'Over budget','Baseline','Cortex-M4   /   demo.elf','A layered firmware image with a highlighted flash overflow'],
 [0,'Over budget','Linked image','ELF   /   memory layout','An exploded view separates code, the shared table and RAM'],
 [0,'1 of 8 fits','Baseline shown','Git HEAD   /   clean builds','Eight build variants. Only 111 fits both budgets'],
 [1,'48 B larger','Packet loop','Build 001   /   dependencies','Packet calls the loop while record still references the table'],
 [3,'Flash fits','Both loops','Build 011   /   dependencies','Both functions call the loop. The table drops out of the image'],
 [7,'Both fit','Smaller queue','Build 111   /   static RAM','Twelve of sixteen queue blocks disappear, leaving four 16-byte blocks'],
 [7,'Fit confirmed','Clean rebuild','Build 111   /   host tests passed','Three review files with a patch enabling all three edits']
];
for(let i=0;i<scenes.length;i++)$('.ticks').append(document.createElement('i'));
const ticks=all('.ticks i');
let current=-1;
function chapter(i){
 if(i===current)return;
 current=i;
 const [mask,state,title,caption,description]=scenes[i];
 articles.forEach((a,k)=>{a.hidden=k!==i});
 ticks.forEach((tick,k)=>tick.classList.toggle('done',k<=i));
 $('#diagram').textContent=caption;canvas.setAttribute('aria-label',description);
 $('#state').textContent=state;$('#state').classList.toggle('ok',i>=5);
 $('#caption').textContent='Cortex-M4 · '+title;
 $('#page').textContent='0'+(i+1)+' / 07';
 $('#scroll span').textContent=i===6?'Install below':i?'Keep scrolling':'Scroll to explore';
 meters.forEach((node,j)=>{
   const n=results[mask][j],lim=j?128:512;
   node.classList.toggle('ok',n<=lim);
   node.querySelector('strong').textContent=n.toLocaleString('en-US');
   node.querySelector('i').style.width=Math.min(100,n*100/lim)+'%';
 });
}
for(const btn of all('.row button')){
 const code=btn.previousElementSibling;
 btn.setAttribute('aria-label','Copy '+code.textContent);
 btn.onclick=async()=>{
   try{await navigator.clipboard.writeText(code.textContent);btn.textContent='Copied'}
   catch{let range=document.createRange();range.selectNodeContents(code);getSelection().removeAllRanges();getSelection().addRange(range);btn.textContent='Selected'}
   setTimeout(()=>btn.textContent='Copy',1700)
 }
}
// Orthographic 3D renderer. Units are in scene space, independent of pixel ratio.
let width=0,height=0,scale=1,cx,cy,sn,cs,up,flat,theta=.61,pitch=.63;
const P=(x,y,z)=>[cx+scale*(x*cs-y*sn),cy+scale*((x*sn+y*cs)*flat-z*up)];
function poly(v,fill,line,weight=1,close=true){
 ctx.beginPath();v.forEach((p,i)=>i?ctx.lineTo(...p):ctx.moveTo(...p));if(close)ctx.closePath();
 if(fill){ctx.fillStyle=fill;ctx.fill()}if(line){ctx.strokeStyle=line;ctx.lineWidth=weight;ctx.stroke()}
}
function wire(pts,c,w=1){ poly(pts.map(p=>P(...p)),null,c,w,false) }
function box(x,y,z,w,d,h,top,side,front,edge,cut=0){
 let X=x+w,Y=y+d;
 let corners=cut?[[x+cut,y],[X-cut,y],[X,y+cut],[X,Y-cut],[X-cut,Y],[x+cut,Y],[x,Y-cut],[x,y+cut]]:[[x,y],[X,y],[X,Y],[x,Y]];
 let a=corners.map(([i,j])=>P(i,j,z)),b=corners.map(([i,j])=>P(i,j,z+h));
 for(let k=0;k<a.length;k++) {
    let j=(k+1)%a.length;
    if(b[j][0]<b[k][0]) poly([a[k],a[j],b[j],b[k]],k===(cut?4:2)?front:side,edge,.45);
 }
 poly(b,top,edge,.65);
}
function disk(x,y,z,r,c,line){
 const [a,b]=P(x,y,z);ctx.beginPath();ctx.ellipse(a,b,r*scale,r*flat*scale,0,0,Math.PI*2);
 ctx.fillStyle=c;ctx.fill();if(line){ctx.lineWidth=.8;ctx.strokeStyle=line;ctx.stroke()}
}
function ink(t,x,y,z,size,color,center=false){
 let p=P(x,y,z);ctx.save();ctx.setTransform(...transform(scale*cs,scale*sn*flat,-scale*sn,scale*cs*flat,p));
 ctx.fillStyle=color;ctx.textAlign=center?'center':'left';ctx.font='bold '+size+'px monospace';ctx.fillText(t,0,0);ctx.restore()
}
function transform(a,b,c,d,p){const f=canvas.width/width;return [f*a,f*b,f*c,f*d,p[0]*f,p[1]*f]}
const clamp=t=>Math.max(0,Math.min(1,t)),smooth=t=>(t=clamp(t),t*t*(3-2*t));
const dark='#111d3d',blue='#143ae3',red='#c53c15',green='#007856';
const paint={
 blue:['#688afa','#244cff','#163ee9','#0825b6','#496ffe'],
 navy:['#344585','#172965','#101e50','#061039','#6474ad'],
 ice:['#ffffff','#c9d7fc','#b0c4fa','#8ca4e2','#f7fbff'],
 white:['#ffffff','#e7edff','#cdd6ed','#b0bdd7','#fff'],
 hot:['#ffac79','#ff5729','#ec450e','#d8360b','#ffb081'],
 mint:['#84f6d0','#10bc8e','#008367','#04674d','#9dfff0']
};
function slab(x,y,z,w,d,h,tone,cut=5){
 let c=paint[tone];let a=P(x,y,z+h),b=P(x+w,y+d,z+h),g=ctx.createLinearGradient(...a,...b);
 g.addColorStop(0,c[0]);g.addColorStop(1,c[1]);
 box(x,y,z,w,d,h,g,c[2],c[3],c[4],cut);
}
function outline(x,y,z,w,d,color,weight=1){
 wire([[x,y,z],[x+w,y,z],[x+w,y+d,z],[x,y+d,z],[x,y,z]],color,weight)
}
function shadow(x,y,z,w,d,alpha=.24){
 ctx.save();ctx.globalAlpha*=alpha;ctx.shadowColor='#24367f';ctx.shadowBlur=23*scale;ctx.shadowOffsetY=10*scale;
 box(x,y,z,w,d,.01,'#344c9f',dark,dark,null,10);ctx.restore()
}
function label(x,y,z,str,right,color,offset){
 const [a,b]=P(x,y,z),s=width<480||height<370?10:12;
 ctx.font='bold '+s+'px monospace';ctx.textAlign='center';
 const w=ctx.measureText(str).width+18,h=s+14,end=right?width-6-w:6;
 const y1=Math.max(height*.12+h/2,Math.min(height-h/2-6,b+offset*scale)),u=right?1:-1;
 const joint=right?end:end+w;
 poly([[a,b],[a+u*Math.min(26*scale,Math.abs(joint-a)*.4),y1],[joint,y1]],null,color+'aa',1,false);
 ctx.beginPath();ctx.arc(a,b,3,0,Math.PI*2);ctx.fillStyle=color;ctx.fill();
 ctx.fillStyle='#ffffffef';ctx.strokeStyle=color+'4a';ctx.lineWidth=1;
 ctx.beginPath();ctx.roundRect(end,y1-h/2,w,h,5);ctx.fill();ctx.stroke();
 ctx.fillStyle=color;ctx.fillText(str,end+w/2,y1+s*.33)
}
function view(angle,tilt,w,h,base=.57){
 theta=angle;pitch=tilt;cs=Math.cos(theta);sn=Math.sin(theta);
 flat=Math.sin(pitch);up=Math.cos(pitch);
 cx=width/2;cy=height*base;scale=Math.min(width/w,height/h);ctx.lineJoin='round';
}
function dashed(fn){ctx.save();ctx.setLineDash([4,4]);fn();ctx.restore()}
function grid(x,y,z,w,d,n,m,line){
 for(let i=0;i<=n;i++)wire([[x+i*w/n,y,z],[x+i*w/n,y+d,z]],line,.65);
 for(let i=0;i<=m;i++)wire([[x,y+i*d/m,z],[x+w,y+i*d/m,z]],line,.65)
}
function stack(t){
 const lift=smooth(t),spread=lift*62;
 view(.60-.23*lift+.10*t,.66+.07*lift,445+lift*30,390+lift*96,.60);
 const bottom=-53-lift*29,mid=bottom+44+spread,top=mid+52+spread;
 shadow(-139,-100,bottom-13,278,200);
 dashed(()=>{for(let x of [-129,129])for(let y of [-88,88])wire([[x,y,bottom-18],[x,y,top+41]],'#65779d')});
 // RAM, a bank of 16 front-facing queue slots.
 slab(-144,-103,bottom,288,206,16,'navy',10);
 slab(-143,-102,bottom+16,286,204,3,'ice',9);
 for(let j=0;j<4;j++)for(let i=0;i<16;i++){
    slab(-136+17*i,-92+j*47,bottom+19,15.6,44,13,j<3?'blue':'navy',1);
 }
 const base=mid+8;
 slab(-144,-103,mid,288,206,8,'white',10);
 // A 16 x 16 lookup table. Each cell represents one 32-bit word.
 for(let j=0;j<16;j++)for(let i=0;i<16;i++){
   let x=-136+i*17,y=-96+12*j;
   box(x,y,base,16.4,11.6,24,(j+i)%4?'#ff8c55':'#ffab74','#f2521c','#eb4511','#ffcaac',1)
 }
 slab(-144,-103,mid+32,288,206,4,'hot',9);
 grid(-136,-96,mid+36,272,192,16,16,'#fff8');
 ink('CRC   /   256 × 4 B',-118,77,mid+36.5,14,'#762300');
 // Machined lid with a fine rim, an engraved label and an index stripe.
 slab(-144,-103,top,288,206,9,'navy',10);
 slab(-144,-103,top+9,288,206,17,'blue',10);
 slab(-144,-103,top+26,288,206,3,'blue',10);
 for(let i=0;i<64;i++){
    let x=-132+i*4.15;
    wire([[x,103,top+10],[x,103,top+24]],i%4?'#8ca6ff88':'#b7d6ff',.85);
 }
 let z=top+29.2;
 outline(-132,-91,z,264,182,'#ddedff99');
 ink('SNIPFIT    /    ARM   M4',-113,-60,z,10,'#e7efff');
 ink('demo.elf',-116,15,z,38,'#fff');
 ink('01   /   LINKED IMAGE',-113,72,z,9,'#f4faff');
 for(let i=0;i<32;i++)wire([[43+i*2.2,55,z],[43+i*2.2,74,z]],'#fff',i%3===0?2*scale:.75*scale);
 for(let i=0;i<3;i++){
   let y=-73+i*8;poly([[90,y],[117,y],[112,y+5],[85,y+5]].map(([x,y])=>P(x,y,z)), '#fff')
 }
 if(lift<.48){
   label(112,-85,z,'FLASH +564 B',true,red,-58);
   label(-99,103,bottom+13,'RAM +132 B',false,red,55);
 }else{
   label(100,-56,z,'CODE',true,blue,-32);
   label(-89,65,mid+36,'TABLE  1,024 B',false,red,-57);
   label(72,90,bottom+33,'RAM  260 B',true,dark,34);
 }
}
function variants(t){
 view(.24+.16*t,.82,544,408,.56);
 for(let j=0;j<2;j++)for(let i=0;i<4;i++){
   const n=j*4+i,x=(i-1.5)*110,y=(j-.5)*119,z=n===7?23+12*t:-8;
   const [f,r]=results[n];
   shadow(x-45,y-42,-29,90,84);
   slab(x-46,y-42,-23,92,84,7,'navy');
   if(n===7)dashed(()=>{for(const a of [-37,37])wire([[x+a,y+38,-17],[x+a,y+38,z]],'#008667')});
   slab(x-46,y-42,z-8,92,84,9,n===7?'mint':'white');
   ink(n.toString(2).padStart(3,'0'),x,y-8,z+2,22,dark,true);
   for(let k=0;k<2;k++){
     let num=k?r:f,max=k?128:512;
     slab(x-32,y+4+k*13,z+1,64,8,1,'ice',1);
     slab(x-32,y+4+k*13,z+2,64*Math.min(1,num/max),8,3,num>max?'hot':'blue',1)
   }
 }
 label(-160,-70,4,'000  ORIGINAL',false,dark,-61);label(165,64,30,'111  FITS',true,green,-90)
}
function paths(t){
 let release=smooth(t);
 view(.32-.24*release,.76+.18*release,468,399,.56);
 shadow(-152,-123,-49,304,246);
 slab(-155,-126,-44,310,252,12,'ice',10);
 grid(-146,-117,-32,292,234,18,16,'#9faecd77');
 function route(points,c){
    wire(points,'#f7f9ff',9*scale);wire(points,c,4*scale);
    for(let p of points)disk(...p,3.5,c)
 }
 const a=-31;
 route([[-83,-64,a],[-83,48,a]],blue);
 if(release<.5)route([[83,-64,a],[83,48,a]],red);
 else route([[83,-64,a],[83,-10,a],[-56,-10,a],[-56,48,a]],blue);
 for(let j=0;j<2;j++){
   let x=j?83:-83;
   slab(x-61,-109,-31,122,63,30,'blue',6);
   ink(j?'record()':'packet()',x,-73,0,17,'white',true);
 }
 slab(-144,33,-31,122,75,24,'navy');
 ink('LOOP',-83,78,-6,21,'#fff',true);
 dashed(()=>outline(22,33,-31,122,75,red));
 ctx.save();ctx.globalAlpha*=1-release;
 for(let x of [22,144])wire([[x,33,-31],[x,33,37+release*70]],'#d2440b99');
 slab(22,33,-31+release*70,122,75,66,'hot');
 grid(27,38,36+release*70,112,65,8,6,'#fff7');
 ink('TABLE',83,78,37+release*70,20,'#77220a',true);
 ctx.restore();
 label(-104,-90,1,'PACKET',false,blue,-65);
 label(108,-90,1,'RECORD',true,blue,-68);
 if(release<.55)label(93,101,36,'STILL USED',true,red,87);
 else label(90,97,-31,'UNLINKED',true,green,43);
}
function queue(t){
 view(.46+.12*t,.68,468,396,.56);
 shadow(-148,-97,-48,296,194);
 slab(-151,-100,-41,302,200,13,'navy',10);
 slab(-148,-97,-28,296,194,4,'ice',8);
 for(let j=0;j<4;j++)for(let i=0;i<4;i++){
   let x=-139+i*70,y=-88+j*45;
   outline(x,y,-24,67,42,'#899bc8');
   if(!i){
     slab(x,y,-23,67,42,50,'blue');
     ink('16 B',x+33,y+26,28,12,'#fff',true)
   }else{
     let rise=smooth((t-(i-1)*.06-j*.03)*3.6);
     ctx.save();ctx.globalAlpha*=1-rise;
     slab(x,y,-23+rise*95,67,42,50,'hot');ctx.restore()
   }
 }
 label(-115,-80,27,'64 B KEPT',false,blue,-59);
 label(97,47,-23,'192 B FREED',true,green,45)
}
function patch(t){
 view(.34-.12*t,.93+.08*t,434,412,.57);
 shadow(-146,-110,-93,292,220);
 for(let i=0;i<3;i++){
   let z=-89+i*(62+t*13);
   slab(-146,-110,z,292,220,9,['navy','blue','white'][i],8);
   if(i<2)ink(i?'report.json':'summary.md',-124,96,z+10,11,'#fff');
   else{
     ink('fit.patch',-124,-68,z+10,24,dark);
     ink('demo.cpp',47,-68,z+10,13,blue);
     wire([[-123,-51,z+10],[123,-51,z+10]],'#aab7db');
     ['PACKET_TINY','RECORD_TINY','SMALL_QUEUE'].forEach((name,j)=>{
       const y=-32+j*42;
       box(-126,y,z+9,252,35,1,'#c8f4e6',green,green,null);
       ink('+ #define '+name+' 1',-116,y+23,z+11,14,'#03634e')
     })
   }
 }
 label(115,-102,48,'REBUILD ✓',true,green,-46);
 label(-105,107,-76,'3 FILES',false,blue,24)
}
const drawings=[stack,stack,variants,paths,paths,queue,patch];
function paintFrame(pos){
 const i=Math.round(pos),v=pos-i;
 chapter(i);
 ctx.clearRect(0,0,width,height);
 const start=i>0&&drawings[i-1]!==drawings[i],end=i<6&&drawings[i+1]!==drawings[i];
 const fade=smooth(((v<0?start:end)?Math.abs(v)-.28:0)/.22);
 ctx.save();
 ctx.globalAlpha=1-.52*fade;
 ctx.translate(width/2,height/2+height*fade*(v<0?.08:-.08));
 ctx.scale(1-.25*fade,1-.25*fade);ctx.translate(-width/2,-height/2);
 if(i<=1)stack(smooth((pos-.12)/.76));
 else if(i===3||i===4)paths(smooth((pos-3.08)/.84));
 else drawings[i](clamp(v+.5));
 ctx.restore();
}
let raf=0,last=-1,scrollTime=0;
function update(now){
 raf=0;
 if(!width||!height)return;
 let t=clamp(-tour.getBoundingClientRect().top/(tour.offsetHeight-frame.offsetHeight));
 let pos=Math.min(6,t*6.35);
 // Settle at a readable keyframe even if the wheel stops mid-transition.
 const settle=reduced.matches?1:smooth((now-scrollTime-95)/250);
 pos+=(Math.round(pos)-pos)*settle;
 if(settle<1)request();
 if(last!==pos){paintFrame(pos);last=pos}
}
function request(){if(!raf)raf=requestAnimationFrame(update)}
function resize(){
 let rect=canvas.getBoundingClientRect(),d=Math.min(devicePixelRatio||1,2.25);
 width=rect.width;height=rect.height;
 canvas.width=Math.round(width*d);canvas.height=Math.round(height*d);ctx.setTransform(d,0,0,d,0,0);
 last=-1;request()
}
new ResizeObserver(resize).observe(canvas);
window.addEventListener('scroll',()=>{scrollTime=performance.now();request()},{passive:true});
window.addEventListener('resize',resize);
reduced.addEventListener('change',request);
resize();
