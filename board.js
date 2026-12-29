// SPDX-License-Identifier: Apache-2.0
'use strict';
const $=s=>document.querySelector(s),all=s=>[...document.querySelectorAll(s)];
for(const btn of all('.terminal button')){
 const code=btn.parentNode.querySelector('code');
 btn.setAttribute('aria-label','Copy '+code.textContent.split('\n')[0]);
 btn.onclick=async()=>{
   try{await navigator.clipboard.writeText(code.textContent);btn.textContent='Copied'}
   catch{let range=document.createRange();range.selectNodeContents(code);getSelection().removeAllRanges();getSelection().addRange(range);btn.textContent='Selected'}
   setTimeout(()=>btn.textContent='Copy',1700)
 }
}
const canvas=$('#scene'),ctx=canvas.getContext('2d'),frame=$('.frame'),tour=$('#tour');
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
const articles=all('.copy article'),meters=all('.meter');
// Measured flash and static RAM for Cortex-M4 run 52460257529.
const results=[[1076,260],[1124,260],[1124,260],[60,260],[1076,68],[1124,68],[1124,68],[60,68]];
const scenes=[
 [null,'Board overview','Cortex-M4  /  Demo board','An illustrative 3D printed circuit board with a central microcontroller'],
 [0,'Over budget','Cortex-M4  /  Build 000','The baseline exceeds flash by 564 bytes and RAM by 132 bytes'],
 [0,'Over budget','ELF  /  Memory layout','Exploded view of code, a 1024-byte lookup table and static RAM'],
 [0,'Baseline','Git HEAD  /  8 builds','Eight combinations of three edits. Only 111 fits both budgets'],
 [1,'48 B larger','Build 001  /  Dependencies','Packet switches to a loop. Record still needs the table'],
 [3,'Flash fits','Build 011  /  Dependencies','Both functions now use the loop. The linker can remove the table'],
 [7,'Both fit','Build 111  /  Queue','Four of sixteen queue slots remain, freeing 192 bytes'],
 [7,'Rebuilt','Build 111  /  Host tests','The three approved edits in fit.patch, summary.md and report.json'],
 [null,'11.40% less flash','Klipper  /  ATmega2560','Three measured flash sizes. Original 33158, size-only 31008, selected 29378 bytes'],
 [null,'Transcript matched','MicroPython  /  Cortex-M4','Reference and candidate transcripts match in the emulator. Rebuild matches the selected image']
];
for(const row of scenes) $('.ticks').append(document.createElement('i'));
const ticks=all('.ticks i');
let current=-1;
function chapter(i){
 if(i===current)return;
 current=i;
 const [mask,state,caption,description]=scenes[i];
 articles.forEach((a,k)=>{a.hidden=k!==i});
 ticks.forEach((tick,k)=>tick.classList.toggle('done',k<=i));
 $('#diagram').textContent=caption;canvas.setAttribute('aria-label',description);
 $('#state').textContent=state;$('#state').classList.toggle('ok',!i||i>=5);
 $('#caption').textContent=i>7?'Upstream firmware':i?'Cortex-M4 example':'3D walkthrough';
 $('#page').textContent=String(i+1).padStart(2,'0')+' / '+scenes.length;
 $('#scroll span').textContent=i===9?'See results':i?'Next step':'Scroll to explore';
 $('#scroll').href=i===9?'#benchmarks':'#walkthrough';
 $('#meters').hidden=mask===null;
 if(mask===null)return;
 meters.forEach((node,j)=>{
   const n=results[mask][j],lim=j?128:512;
   node.classList.toggle('ok',n<=lim);
   node.querySelector('strong').textContent=n.toLocaleString('en-US')+' / '+lim+' B';
   node.querySelector('i').style.width=Math.min(100,n*100/lim)+'%';
 });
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
const dark='#172523',blue='#185b53',red='#c53c15',green='#007856';
const paint={
 blue:['#39877c','#176059','#0c4640','#072e29','#65998d'],
 navy:['#45504e','#202825','#101916','#101413','#536760'],
 ice:['#ffffff','#c6d4d0','#a7bfb9','#829b97','#f7fbff'],
 white:['#ffffff','#e7edea','#cad6ce','#b0bdb7','#fff'],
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
 ctx.save();ctx.globalAlpha*=alpha;ctx.shadowColor='#162320';ctx.shadowBlur=23*scale;ctx.shadowOffsetY=10*scale;
 box(x,y,z,w,d,.01,'#16302b',dark,dark,null,10);ctx.restore()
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
    wire([[x,103,top+10],[x,103,top+24]],i%4?'#96dcc488':'#d0e9e2',.85);
 }
 let z=top+29.2;
 outline(-132,-91,z,264,182,'#ddffed99');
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
 grid(-146,-117,-32,292,234,18,16,'#9fc3ae77');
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
// Components in board coordinates. Copper, solder mask, package and leads
// rotate together. The lid lifts into the memory breakdown on scroll.
function pcb(t){
 view(.55+.14*t,.77+.15*t,485-30*t,362,.51+.13*t);
 const white='#d5e2da',amber='#ff5a16',gold='#ddb57b';
 function metal(x,y,z,w,d,h,cut=1){
   const g=ctx.createLinearGradient(...P(x,y,z+h),...P(x+w,y+d,z+h));
   ['#83928f','#edf4ef','#aab5b4','#f7f8f8','#707e7d'].forEach((v,i)=>g.addColorStop(i/4,v));
   box(x,y,z,w,d,h,g,'#697574','#485654','#e3e9e788',cut)
 }
 ctx.save();ctx.shadowColor='#17292070';ctx.shadowBlur=20*scale;ctx.shadowOffsetY=20*scale;
 box(-176,-124,-13,352,248,4,'#25423c','#23372f','#132820',null,17);ctx.restore();
 box(-176,-124,-10,352,248,2,'#ae864c','#be965b','#b58956',null,17);
 box(-176,-124,-8,352,248,8,'#1b3d36','#0e2924','#09211b','#456259',17);
 box(-175,-123,0,350,246,.3,'#173b33','#112c29','#153930','#517368',16);
 function via(x,y,r=1.7){
   disk(x,y,.7,r,'#a4a77d');disk(x,y,.8,r*.62,'#081f19')
 }
 for(let side of [-1,1]){
   for(let k=0;k<24;k++){
     let u=-54+k*4.7,v=u*1.64,q=side*(76+Math.abs(u)*.27);
     wire([[side*58,u,1],[q,u,1],[q+side*Math.abs(v-u),v,1],[side*152,v,1]],k%3?'#3a6051':'#57806a',.9*scale);
     via(side*152,v);
     wire([[u,side*58,1],[u,side*76,1],[u*1.4,side*(76+Math.abs(u)*.4),1],[u*1.4,side*110,1]],'#416653',.95*scale);
   }
   for(let i=0;i<17;i++){
     let u=-88+11*i;
     box(u-4,side*112-4,1,8,8,1,gold,'#ac9455','#d6ad76',null,1);
     disk(u,side*112,2.1,2.85,'#172721');
   }
   for(let end of [-1,1]){
     let x=side*154,y=end*103;
     disk(x,y,1,12.5,'#bcc1a2');disk(x,y,1.2,10,'#dfb477');
     disk(x,y,1.3,7.9,'#091711');disk(x,y+1.5,1.4,6.2,'#a5afa8');
     for(let k=0;k<10;k++)via(x+15*Math.sin(k*.628),y+15*Math.cos(k*.628),1.1)
   }
 }
 for(let i=0;i<3;i++){
   let u=i*5;
   wire([[-167,46+u,1],[-124+u,46+u,1],[-87+u,9+u,1],[-60,9+u,1]],'#e79655',1.35*scale);
   wire([[59,-30-u,1],[83,-30-u,1],[113,-60-u,1],[147,-60-u,1]],'#f49142',1.5*scale)
 }
 function resistor(x,y,tone='#292e2b'){
   metal(x-1,y-1,1,14,6,2);
   box(x+1,y,3,10,4,2.4,tone,'#272a25','#2a352c',null,.3);
   for(let i of [0,10])metal(x+i,y,3,2,4,2.8,.25)
 }
 function chip(x,y,w,d,n){
   for(let i=0;i<n;i++)for(let s of [-1,1])metal(x+s*(w/2+2)-4,y-d*.4+i*d*.8/(n-1)-1,2,8,2.2,3,.3);
   box(x-w/2,y-d/2,3,w,d,8,'#262b2a','#101714','#111813','#58625f',1.6);
   disk(x-w/2+4,y-d/2+4,11.2,1.2,'#adbab1')
 }
 chip(-122,-35,26,47,9);chip(115,49,29,33,6);
 ink('U2',-133,-6,1,6,white);ink('REV 1.4',-156,89,1,6,white);
 ink('CORTEX-M4',82,-87,1,7,white);ink('SWD',144,83,1,6,white);
 for(let i=0;i<7;i++){resistor(-94,-68+i*8,i%3?'#d0a469':'#424640');resistor(82,5+i*9,i%2?'#c6a674':'#283231')}
 for(let i=0;i<6;i++){resistor(-145+i*17,-84);resistor(-94+i*16,84,'#b9a26e')}
 for(let i=0;i<5;i++){resistor(99,-43+i*9,'#cbb27d');resistor(119,-43+i*9)}
 for(let i=0;i<3;i++){
   metal(-128+i*14,12,2,8,15,3);
   box(-127+i*14,14,5,6,11,3,i?'#cddbc1':amber,'#984714','#775533',null,1);
 }
 for(let i=0;i<2;i++){disk(98+i*27,86,2,11,'#121b1a');for(let h=3;h<=15;h+=1)disk(98+i*27,86,h,10,'#5f6866');disk(98+i*27,86,16,10,'#d1d8d2');ink('47',98+i*27,88,16.1,6,'#4f5754',true)}
 for(let i=0;i<11;i++){
   const y=-52+i*11;
   box(142,y,1,22,11,11,'#29302f','#111b19','#0e1210','#404642',1);
   for(let x of [146,157])box(x,y+4,12,3,3,12,'#ffdf8a','#c29853','#906725',null,.3)
 }
 metal(-185,-14,1,36,39,14,3);
 box(-178,-7,15,20,24,1,'#93a09a','#777','#888',null,2);
 for(let i=0;i<2;i++)metal(-173,4+i*8,16,10,3,1,.5);
 const base=4+smooth(t)*96;
 if(t>.05)dashed(()=>{for(let x of [-61,61])for(let y of [-61,61])wire([[x,y,1],[x,y,base]],'#678477')});
 shadow(-64,-64,2,128,128,.36);
 for(let i=0;i<24;i++){
   let u=i*4.6-54;
   for(let side of [-1,1]){
     let a=side===1?60:-73;
     metal(a,u,base-2,13,2.7,3,.4);metal(u,a,base-2,2.7,13,3,.4);
     metal(side===1?60:-67,u,base,7,2.7,6,.3);metal(u,side===1?60:-67,base,2.7,7,6,.3)
   }
 }
 slab(-62,-62,base,124,124,14,'navy',6);
 box(-60,-60,base+14,120,120,3,'#212624','#303735','#080e0b','#525856',5);
 let top=base+17.5;
 disk(-50,-50,top,3,'#121715','#505851');
 for(let i=0;i<3;i++){
   const y=-36+i*7;
   poly([[-45,y],[-22,y],[-18,y-5],[-41,y-5]].map(([x,y])=>P(x,y,top)),amber)
 }
 ink('Snipfit',-46,6,top,21,'#f7fbfa');
 ink('ARM   M4',-44,26,top,9,'#bec9c3');
 ink('SF  /  001',-44,42,top,6,'#94a39e');
 for(let i=0;i<17;i++)wire([[17+i*1.8,29,top],[17+i*1.8,43,top]],'#adb6b2',(i%3?.8:1.6)*scale)
}
function guided(t){
 view(.38-.17*t,.55,478,350,.65);
 const sizes=[33158,31008,29378];
 for(let i=0;i<3;i++){
  const x=-180+i*126,top=-45+sizes[i]/200;
  shadow(x,-70,-48,108,140);
  slab(x,-70,-45,108,140,top+45,['navy','blue','mint'][i]);
  for(let k=1;k<8;k++)wire([[x,70,-45+k*18],[x+108,70,-45+k*18],[x+108,-70,-45+k*18]],'#ffffff4a');
  ink(['-O2','-Os','BEST'][i],x+54,9,top+.4,24,i===2?dark:'#fff',true);
  const [a,b]=P(x+54,0,top);
  ctx.font='bold '+Math.max(11,Math.min(19,scale*16))+'px monospace';ctx.fillStyle=dark;ctx.textAlign='center';ctx.fillText(sizes[i].toLocaleString('en-US')+' B',a,b-63*scale)
 }
}
function verify(t){
 view(.38-.25*t,.85,440,335,.55);
 shadow(-161,-113,-50,322,226);
 slab(-161,-113,-43,322,226,13,'navy',10);
 for(let j=0;j<2;j++){
   let x=j?8:-151;
   slab(x,-104,-29,143,168,30,j?'blue':'white');
   ink(j?'SELECTED':'BASELINE',x+71,-75,2,15,j?'white':dark,true);
   for(let k=0;k<18;k++)for(let b=0;b<3;b++){
     const col=(k%3)*42+b*11;
     slab(x+13+col,-58+Math.floor(k/3)*19,2,8,12,5,'mint',1)
   }
 }
 ink('54 / 54  MATCHED',0,96,-29,18,'#c0fadd',true);
}
const drawings=[pcb,stack,stack,variants,paths,paths,queue,patch,guided,verify];
const end=drawings.length-1;
function paintFrame(pos){
 const i=Math.round(pos);
 chapter(i);
 ctx.clearRect(0,0,width,height);
 function draw(k,alpha,shift){
   if(alpha<=0)return;
   ctx.save();
   ctx.globalAlpha=alpha;
   ctx.translate(width*.5,height*(.5+shift*.12));
   ctx.scale(1-.16*Math.abs(shift),1-.16*Math.abs(shift));ctx.translate(-width*.5,-height*.5);
   if(k===0)pcb(smooth(pos*1.4));
   else if(k===1||k===2)stack(smooth((pos-1.08)/.84));
   else if(k===4||k===5)paths(smooth((pos-4.08)/.84));
   else drawings[k](clamp((pos-k+.42)*1.5));
   ctx.restore();
 }
 const a=Math.floor(pos),b=Math.min(end,a+1);
 const mix=drawings[a]===drawings[b]?0:smooth((pos-a-.31)/.38);
 draw(a,1-mix,-mix);draw(b,mix,1-mix);
}
let raf=0,last=-1,scrollTime=0;
const range=()=>tour.offsetHeight-frame.offsetHeight;
function update(now){
 raf=0;
 if(!width||!height||!active)return;
 const t=clamp((document.querySelector('header').offsetHeight-tour.getBoundingClientRect().top)/range());
 let pos=Math.min(end,t*(end+.36));
 const settle=reduced.matches?1:smooth((now-scrollTime-115)/245);
 pos+=(Math.round(pos)-pos)*settle;
 if(settle<1)request();
 if(last!==pos){paintFrame(pos);last=pos}
}
function request(){if(!raf)raf=requestAnimationFrame(update)}
let active=false;
function resize(){
 const enable=!!ctx && innerHeight>=540 && (innerWidth<761||innerHeight>=575);
 if(enable!==active){
   active=enable;current=-1;last=-1;
   document.documentElement.classList.toggle('enhanced',active);
   if(active)chapter(0);
   else articles.forEach(a=>a.hidden=false);
 }
 if(!active)return;
 const rect=canvas.getBoundingClientRect(),d=Math.min(devicePixelRatio||1,2.25);
 if(width===rect.width&&height===rect.height&&canvas.width===Math.round(rect.width*d)&&last!==-1)return;
 width=rect.width;height=rect.height;
 canvas.width=Math.round(width*d);canvas.height=Math.round(height*d);ctx.setTransform(d,0,0,d,0,0);
 if(raf)cancelAnimationFrame(raf);
 last=-1;update(performance.now())
}
function moveChapter(i){
 window.scrollTo(0,tour.getBoundingClientRect().top+scrollY-$('header').offsetHeight+i*range()/(end+.36))
}
$('nav a').addEventListener('click',e=>{if(active){e.preventDefault();moveChapter(1)}});
$('#scroll').addEventListener('click',e=>{if(active&&current<end){e.preventDefault();moveChapter(current+1)}});
new ResizeObserver(resize).observe(canvas);
window.addEventListener('scroll',()=>{scrollTime=performance.now();request()},{passive:true});
window.addEventListener('resize',resize);
reduced.addEventListener('change',request);
resize();
if(location.hash==='#walkthrough'&&active)moveChapter(1);
