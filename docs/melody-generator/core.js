var FM=(function(){
"use strict";
function mulberry32(a){return function(){a|=0;a=a+0x6D2B79F5|0;var t=Math.imul(a^a>>>15,1|a);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296}}
function gcd(a,b){return b?gcd(b,a%b):a}
function pmod(a,b){return((a%b)+b)%b}
function fdiv(a,b){return Math.floor(a/b)}
function ri(r,lo,hi){return lo+Math.floor(r()*(hi-lo+1))}
function pickOne(r,a){return a[Math.floor(r()*a.length)]}
function pickW(r,list){var t=0,i;for(i=0;i<list.length;i++)t+=list[i][1];var x=r()*t;for(i=0;i<list.length;i++){x-=list[i][1];if(x<0)return list[i][0]}return list[list.length-1][0]}
function coprime(r,m){var q=Math.max(1,m-1),a=1+Math.floor(r()*q);while(gcd(a,m)!==1)a=a%q+1;return a}

var SCALES={"Moll (natürlich)":[0,2,3,5,7,8,10],"Dur":[0,2,4,5,7,9,11],"Dorisch":[0,2,3,5,7,9,10],"Phrygisch":[0,1,3,5,7,8,10],"Harmonisch Moll":[0,2,3,5,7,8,11],"Lokrisch":[0,1,3,5,6,8,10],"Pentatonik Moll":[0,3,5,7,10],"Pentatonik Dur":[0,2,4,7,9],"Blues (Moll-Pentatonik + ♭5)":[0,3,5,6,7,10],"Hirajoshi (Pentatonik)":[0,2,3,7,8],"In-Sen (Pentatonik)":[0,1,5,7,10],"Ägyptisch (Pentatonik)":[0,2,5,7,10],"Ryukyu (Pentatonik)":[0,4,5,7,11],"Ganzton":[0,2,4,6,8,10],"Chromatische Zelle (0,1,3)":[0,1,3],"Chromatische Zelle (0,1,6)":[0,1,6]};

/* Profile: Zahlen aus Neons Analyse "Algorithmische Musiktheorie für Synthesizer" (Teil A, Techno-Profile).
   Das Profil "louis" stammt aus Louis' Projekt 1422 (Tempo, Tonart, Akkordstufen aus seinen MIDI-Spuren); sein Rhythmus ist noch ein Platzhalter. */
var PROFILES={
 louis:{name:"Louis 1422 (aus deinem Projekt)",
  info:"140 BPM, Fis dorisch (die Dorisch-Wahl stützt sich nur auf ein einziges Dis). Bass folgt deiner GMS-Spur (2 Takte pro Ton), die Melodie sitzt auf deiner 8-Takt-Linie aus GMS #3. Der Rhythmus ist noch ein Platzhalter, deine Drums habe ich noch nicht gelesen.",
  conf:"Quelle: dein Projekt 1422",
  loop:8,bpm:[140,140],roots:[6],scales:[["Dorisch",1]],
  chords:[[0,2,-2,0,-1,0,4,6]],bassLine:[4,4,3,3,2,2,7,7],
  rhy:{kList:[5,6,7,9],rot:[0,3]},swing:[50,50],gate:[0.35,0.6],
  mel:{P:[16,8,12],M:[4,7],u:[[1,3],[2,2]],t:[[0,1],[1,1]],longM:[4,5],accM:[4],slM:[0],octM:[0],lp:false},
  hold:0.5,bass:"drone",stab:null,hat:true,kick:true,fx:{hall:0.25,dist:0.1,echo:0.25}},
 peak:{name:"Techno: Peak-Time / Driving",
  info:"130 bis 140 BPM, Moll mit Phrygisch, Drone auf dem Grundton, selten i nach bII. Kurze Zellen über Euklid-Rhythmus E(5,16) oder E(7,16), Offbeat-Bass und Offbeat-Hats.",
  conf:"Tempo und Moll-Anteil belegt, Skalenmix und Patterns Konsens in der Praxis",
  loop:4,bpm:[130,140],roots:[0,5,7,9],scales:[["Phrygisch",0.45],["Moll (natürlich)",0.35],["Pentatonik Moll",0.20]],
  chords:[[0,0,0,0],[0,0,0,0],{c:[0,0,1,1],sc:["Phrygisch"]},{c:[0,0,5,5],sc:["Phrygisch","Moll (natürlich)"]}],
  rhy:{kList:[5,7],rot:{5:[1,3],7:[0,3]}},swing:[50,53],gate:[0.25,0.55],
  mel:{P:[4,6,8],M:[3,6],u:[[1,3],[2,1]],t:[[0,1]],longM:[6,8],accM:[4,5],slM:[0],octM:[0],lp:false},
  hold:0.15,bass:"offbeat",stab:null,hat:true,kick:true,fx:{hall:0.15,dist:0.1,echo:0.2}},
 melodic:{name:"Techno: Melodic / Progressive",
  info:"120 bis 126 BPM, Äolisch vor Dorisch, 2 Takte pro Akkord, Schleifen wie i–VI–III–VII. Luftige Arps mit 3/16-Echo, Stabs auf Offbeat-Schritten 6 und 14.",
  conf:"Moll-Anteil und Stimmführung belegt, Akkordschleifen Konsens in der Praxis",
  loop:8,bpm:[120,126],roots:[9,5,2,0],scales:[["Moll (natürlich)",0.60],["Dorisch",0.25],["Harmonisch Moll",0.15]],
  chords:[{c:[0,0,5,5,2,2,6,6],sc:["Moll (natürlich)"]},{c:[0,0,2,2,6,6,5,5],sc:["Moll (natürlich)"]},{c:[0,0,6,6,5,5,6,6],sc:["Moll (natürlich)"]},{c:[0,0,3,3,5,5,4,4],sc:["Moll (natürlich)"]},{c:[0,0,3,3,0,0,6,6],sc:["Dorisch"]},{c:[0,0,6,6,3,3,0,0],sc:["Dorisch"]},{c:[0,0,0,0,0,0,0,0],sc:["Harmonisch Moll"]}],
  rhy:{kList:[3,4,5,6],rot:[0,3]},swing:[52,56],gate:[0.35,0.65],
  mel:{P:[16,12,8],M:[5,8],u:[[1,5],[2,2]],t:[[0,2],[1,1]],longM:[3,4],accM:[4,6],slM:[0],octM:[0],lp:false},
  hold:0.45,bass:"long",stab:{steps:[6,14],voicing:"lead"},hat:true,kick:true,fx:{hall:0.35,dist:0,echo:0.35}},
 acid:{name:"Techno: Acid (TB-303)",
  info:"135 bis 148 BPM, Moll-Pentatonik und Phrygisch, eine Stimme. Muster mit 16, 15, 13, 12 oder 7 Schritten gegen die Kick, dazu Akzente, Slides und Oktavsprünge.",
  conf:"Schaltkreis belegt, Quoten für Akzent und Slide Konsens in der Praxis",
  loop:4,bpm:[135,148],roots:[9,4,2,7,0,6],scales:[["Pentatonik Moll",0.40],["Phrygisch",0.35],["Moll (natürlich)",0.25]],
  chords:[[0,0,0,0]],
  rhy:{kList:[11,12,13,14],rot:[0,0]},swing:[50,52],gate:[0.3,0.55],
  mel:{P:[16,15,13,12,7],M:[4,7],u:[[1,3],[2,2],[3,1]],t:[[0,2],[1,1]],longM:[0,8],accM:[4,5,8],slM:[5,7,8],octM:[6,7,9],lp:true},
  hold:0.2,bass:"drone",stab:null,hat:false,kick:true,fx:{hall:0.1,dist:0.35,echo:0.2}},
 detroit:{name:"Techno: Detroit",
  info:"124 bis 134 BPM, Dorisch und Äolisch. Ein festes m7-Paket wird parallel über 2 bis 4 Stufen verschoben (Parallel-Planing), Stabs als 3+3+2, leichter Swing.",
  conf:"Synkopierung belegt, Planing-Charakter Konsens in der Praxis, ungeprüft im Blindtest",
  loop:4,bpm:[124,134],roots:[0,11],scales:[["Dorisch",0.40],["Moll (natürlich)",0.35],["Pentatonik Moll",0.25]],
  chords:[[0,0,2,3],[0,0,0,0],[0,0,3,2],[0,0,2,2]],
  rhy:{kList:[7,8,9],rot:[0,3]},swing:[52,56],gate:[0.2,0.45],
  mel:{P:[8,12,16],M:[4,7],u:[[1,3],[2,2]],t:[[0,1],[1,1]],longM:[6,8],accM:[4],slM:[0],octM:[0],lp:false},
  hold:0.1,bass:"long",stab:{steps:[0,3,6,8,11,14],voicing:"plane",ints:[0,3,7,10]},hat:true,kick:true,fx:{hall:0.25,dist:0,echo:0.3}},
 hard:{name:"Techno: Hard / Industrial",
  info:"140 bis 155 BPM, Phrygisch, Lokrisch oder Zellen aus 3 Halbtönen. Drone, 1 bis 3 Töne Umfang, strikt gerade, starke Verzerrung, kurze Gates.",
  conf:"Dunkler Valenzpol belegt, Details Konsens in der Praxis",
  loop:4,bpm:[140,155],roots:[0,5,7,9,2],scales:[["Phrygisch",0.50],["Lokrisch",0.25],["Chromatische Zelle (0,1,3)",0.15],["Chromatische Zelle (0,1,6)",0.10]],
  chords:[[0,0,0,0],[0,0,0,1],[0,0,1,0]],
  rhy:{kList:[8,9,10,11,12],rot:[0,0]},swing:[50,50],gate:[0.2,0.4],
  mel:{P:[2,3,4],M:[2,4],u:[[1,4],[2,1]],t:[[0,1]],longM:[0],accM:[4],slM:[0],octM:[0],lp:false},
  hold:0,bass:"drone",stab:null,hat:false,kick:true,fx:{hall:0.2,dist:0.65,echo:0.1}},
 frei:{name:"Frei (wie bisher)",legacy:true,
  info:"Der erste Prototyp: Modulo-Rhythmus und freie Zahlenfolge, ohne Genre-Regeln. Alte Codes funktionieren hier weiter.",
  conf:"eigener Entwurf",
  loop:4,bpm:[104,104],roots:[9],scales:[["Moll (natürlich)",1]],
  swing:[50,50],gate:[0.9,0.9],hold:0,bass:"long",stab:null,hat:false,kick:true,fx:{hall:0.25,dist:0,echo:0.25}}
};
var PROV={neon:"Tempo, Skalengewichte, Akkordschleifen, Swing, Gate-Bereiche, Akzent-, Slide- und Oktavquoten, Euklid-Muster (aus Neons Analyse)",
 eigen:"Zellenlänge P, Umfang M, Schrittmultiplikatoren u und t, Auswahl der Euklid-k pro Profil und die Zuordnung Akkordschleife zu Skala sind eigene Übersetzung in den Generator und nicht belegt",
 louis:"Profil louis: Tempo, Tonart, Akkordstufen aus Louis' MIDI-Spuren GMS und GMS #3 (Projekt 1422); Rhythmus Platzhalter"};
var ORDER=["louis","peak","melodic","acid","detroit","hard","frei"];

function chordPool(P,scaleName){
  var out=[],i,e;
  for(i=0;i<P.chords.length;i++){e=P.chords[i];
    if(Array.isArray(e))out.push(e);else if(e.sc.indexOf(scaleName)>=0)out.push(e.c)}
  if(!out.length){var z=[],n=P.loop*16/16;for(i=0;i<P.loop;i++)z.push(0);out.push(z)}
  return out;
}
function rotRange(P,k){var R=P.rhy.rot;return Array.isArray(R)?R:(R[k]||[0,0])}

/* Grundton, Skala, Tempo und Effekt-Grundwerte eines Profils, aus einem Seed */
function pickSetup(profId,seed){
  var P=PROFILES[profId],r=mulberry32(seed*31+977);
  return {root:pickOne(r,P.roots),scale:pickW(r,P.scales),bpm:ri(r,P.bpm[0],P.bpm[1]),
    swing:ri(r,P.swing[0],P.swing[1])};
}

/* Parameter aus den beiden Seeds */
function derive(profId,rs,ts,scaleName){
  var P=PROFILES[profId],sc=SCALES[scaleName],L=sc.length,p;
  if(P.legacy){
    var ms=[5,7,8,9,11,13],r1=mulberry32(rs*7919+13);
    var m=ms[Math.floor(r1()*ms.length)];
    var k=2+Math.floor(r1()*Math.floor(m/2));
    var a=1+Math.floor(r1()*(m-1));
    while(gcd(a,m)!==1){a=a%(m-1)+1}
    var b=Math.floor(r1()*m);
    var r2=mulberry32(ts*104729+7);
    var u=1+Math.floor(r2()*4),t=Math.floor(r2()*4),c=[0];
    for(var i=0;i<3;i++)c.push(Math.floor(r2()*L));
    return {prof:profId,legacy:true,bars:4,len:64,L:L,sc:sc,rhy:{mode:"mod",m:m,k:k,a:a,b:b},
      gate:0.9,u:u,t:t,ch:c,M:2*L,P:64,lp:false,acc:{m:0},sld:{m:0},oct:{m:0},lng:{m:0},stab:null,bass:"long",hat:false};
  }
  var rr=mulberry32(rs*7919+13),rn=mulberry32(ts*104729+7);
  var kk=pickOne(rr,P.rhy.kList),rg=rotRange(P,kk),rot=ri(rr,rg[0],rg[1]);
  var gate=Math.round((P.gate[0]+rr()*(P.gate[1]-P.gate[0]))*20)/20;
  var uu=pickW(rn,P.mel.u),tt=pickW(rn,P.mel.t),cell=pickOne(rn,P.mel.P),M=ri(rn,P.mel.M[0],P.mel.M[1]);
  var ch=pickOne(rn,chordPool(P,scaleName)).slice();
  var am=pickOne(rn,P.mel.accM),sm=pickOne(rn,P.mel.slM),om=pickOne(rn,P.mel.octM);
  var rl=mulberry32(ts*7+rs*3+5),lm=pickOne(rl,P.mel.longM);
  p={prof:profId,legacy:false,bars:P.loop,len:P.loop*16,L:L,sc:sc,
    rhy:{mode:"euclid",k:kk,r:rot},gate:gate,u:uu,t:tt,ch:ch,M:Math.max(2,M),P:cell,lp:!!P.mel.lp,
    acc:{m:am,a:am?coprime(rn,am):1,b:am?Math.floor(rn()*am):0},
    sld:{m:sm,a:sm?coprime(rn,sm):1,b:sm?Math.floor(rn()*sm):0},
    oct:{m:om,a:om?coprime(rn,om):1,b:om?Math.floor(rn()*om):0},
    lng:{m:lm,a:lm?coprime(rl,lm):1,b:lm?Math.floor(rl()*lm):0},
    stab:(scaleName==='Harmonisch Moll'?null:P.stab),bass:P.bass,hat:P.hat,bl:P.bassLine||null};
  return p;
}

/* Muster aus Neons Tabelle (r=0): Four-on-the-Floor, Bossa Nova, E(7,16), E(9,16). Andere k: verankerte Formel, Schlag j bei ⌊16j/k⌋. */
var EUCLID_TAB={4:"1000100010001000",5:"1001001001001000",7:"1010100101010100",9:"1010101101010110"};
function euclidBits(k){
  var b=[],i,j;
  if(EUCLID_TAB[k]){for(i=0;i<16;i++)b.push(EUCLID_TAB[k].charAt(i)==="1");return b}
  for(i=0;i<16;i++)b.push(false);
  for(j=0;j<k;j++)b[Math.floor(16*j/k)]=true;
  return b;
}
function euclidOn(i,k,r){return euclidBits(k)[pmod(i-r,16)]}

function build(p,base){
  var L=p.L,sc=p.sc,LEN=p.len,pat=[],s,i;
  for(s=0;s<LEN;s++){
    var on,n,acc,cp,bar=fdiv(s,16)%p.bars;
    if(p.legacy){
      on=((p.rhy.a*s+p.rhy.b)%p.rhy.m)<p.rhy.k;
      n=(p.u*s+p.t*Math.floor(s/3)+p.ch[Math.floor(s/16)])%(2*L);
      acc=(s%4===0);
    }else{
      cp=s%p.P;
      on=euclidOn(p.lp?cp:(s%16),p.rhy.k,p.rhy.r);
      n=pmod(p.u*cp+p.t*fdiv(cp,3),p.M)+p.ch[bar];
      if(p.oct.m>0&&(p.oct.a*s+p.oct.b)%p.oct.m===0)n+=L;
      acc=p.acc.m>0?((p.acc.a*s+p.acc.b)%p.acc.m===0):(s%4===0);
    }
    pat.push({on:on,n:n,pitch:base+12*fdiv(n,L)+sc[pmod(n,L)],acc:acc,slide:false});
  }
  if(p.sld.m>0){
    for(s=0;s<LEN;s++){
      pat[s].sg=((p.sld.a*s+p.sld.b)%p.sld.m===0);
      pat[s].slide=pat[s].sg&&pat[s].on&&pat[(s+1)%LEN].on;
    }
  }
  for(s=0;s<LEN;s++){
    var g=1;
    while(g<LEN&&!pat[(s+g)%LEN].on)g++;
    pat[s].gap=g;
    pat[s].long=p.lng.m>0&&pat[s].on&&((p.lng.a*s+p.lng.b)%p.lng.m===0);
  }
  return pat;
}
/* Dauer einer Note in Sechzehntel-Schritten: Gate, mit Notenlänge h (0 bis 1) bis zur Lücke zum nächsten Ton aufgezogen; lange Noten halten ganz */
function noteSteps(e,gate,h){
  var full=Math.max(gate,e.gap*0.98);
  if(e.long)return full;
  return gate+(full-gate)*h;
}
function baseOf(root){return 52+((root-4+12)%12)}
function bassPitch(p,base,bar){
  var c=(p.bl||p.ch)[bar%p.bars];
  return base-12+12*fdiv(c,p.L)+p.sc[pmod(c,p.L)];
}
function stabPitches(p,base,s){
  var st=p.stab;if(!st)return null;
  if(st.steps.indexOf(s%16)<0)return null;
  var c=p.ch[fdiv(s,16)%p.bars],L=p.L,sc=p.sc,out=[],i,x,n;
  if(st.voicing==="plane"){
    var root=base+12*fdiv(c,L)+sc[pmod(c,L)];
    for(i=0;i<st.ints.length;i++)out.push(root+st.ints[i]);
  }else{
    for(i=0;i<4;i++){n=c+2*i;out.push(base+12*fdiv(n,L)+sc[pmod(n,L)])}
  }
  for(i=0;i<out.length;i++){x=out[i];while(x>base+12)x-=12;while(x<base-5)x+=12;out[i]=x}
  return out;
}

/* Zahl-Modus: die Melodie steckt als Ziffern (Basis 32) in einer einzigen Zahl N.
   Ziffer d = ⌊N / 32^s⌋ mod 32 für Schritt s. d = 31 oder 0 ist Pause, sonst Stufe n = d − 8 der Skala. */
var NUM_OFF=8,NUM_REST=31;
function encodeNumber(pat){
  var N=0n,s,d;
  for(s=pat.length-1;s>=0;s--){
    d=pat[s].on?Math.max(1,Math.min(30,pat[s].n+NUM_OFF)):NUM_REST;
    N=N*32n+BigInt(d);
  }
  return N;
}
function parseNumber(str){
  var t=String(str).replace(/[\s'_.,]/g,"");
  if(!/^\d+$/.test(t))return null;
  return BigInt(t);
}
function digitsOf(N,len){
  var out=[],s;
  for(s=0;s<len;s++){out.push(Number(N%32n));N=N/32n}
  return out;
}
function digitCount(N){var c=0;while(N>0n){N=N/32n;c++}return c}
/* legt die Zahl über ein per build() erzeugtes Muster: Töne und Pausen kommen aus N, Akzent, Slide und lange Noten bleiben aus Seed und Profil */
function fromNumber(p,pat,N,base){
  var LEN=pat.length,L=p.L,sc=p.sc,dg=digitsOf(N,LEN),out=[],s,d,e;
  for(s=0;s<LEN;s++){
    d=dg[s];e=pat[s];
    var on=!(d===0||d===NUM_REST),n=on?d-NUM_OFF:e.n;
    out.push({on:on,n:n,pitch:base+12*fdiv(n,L)+sc[pmod(n,L)],acc:e.acc,sg:e.sg,slide:false});
  }
  for(s=0;s<LEN;s++){
    out[s].slide=!!out[s].sg&&out[s].on&&out[(s+1)%LEN].on;
    var g=1;
    while(g<LEN&&!out[(s+g)%LEN].on)g++;
    out[s].gap=g;
    out[s].long=p.lng.m>0&&out[s].on&&((p.lng.a*s+p.lng.b)%p.lng.m===0);
  }
  return out;
}
/* neue Zufallszahl: Irrgang über die Stufen, etwa jede vierte Stelle Pause */
function randomNumber(seed,len,L){
  var r=mulberry32(seed),N=0n,ds=[],n=Math.floor(L*0.6),s,d,st;
  for(s=0;s<len;s++){
    if(s>0&&r()<0.27){ds.push(NUM_REST);continue}
    st=Math.floor(r()*5)-2;n=Math.max(-2,Math.min(L+3,n+st));
    ds.push(Math.max(1,Math.min(30,n+NUM_OFF)));
  }
  for(s=len-1;s>=0;s--)N=N*32n+BigInt(ds[s]);
  return N;
}

/* Zahlenquellen: bekannte Zahlenfolgen liefern die Stufen, der Rhythmus (Töne und Pausen) bleibt aus dem Profil */
var SOURCES={
  pi:{name:"π (Pi)",kind:"digits"},
  e:{name:"e (Eulersche Zahl)",kind:"digits"},
  w2:{name:"√2",kind:"digits"},
  fib:{name:"Fibonacci mod Stufenzahl",kind:"seq"},
  prim:{name:"Primzahlen mod Stufenzahl",kind:"seq"}
};
var _dig={};
function bigPi(n){
  var one=10n**BigInt(n+12);
  function at(x){var t=one/x,s=t,x2=x*x,k=1n,sg=-1n;while(t>0n){t=t/x2;s+=sg*(t/(2n*k+1n));sg=-sg;k++}return s}
  return (16n*at(5n)-4n*at(239n))/(10n**12n);
}
function bigE(n){
  var one=10n**BigInt(n+12),t=one,s=0n,k=0n;
  while(t>0n){s+=t;k++;t=t/k}
  return s/(10n**12n);
}
function isqrt(v){
  if(v<2n)return v;
  var x=v,y=(x+1n)/2n;
  while(y<x){x=y;y=(x+v/x)/2n}
  return x;
}
function constDigits(id){
  if(_dig[id])return _dig[id];
  var n=600,v;
  if(id==="pi")v=bigPi(n);else if(id==="e")v=bigE(n);else v=isqrt(2n*10n**BigInt(2*n));
  return _dig[id]=v.toString().slice(0,n);
}
var _pr=null;
function primes(){
  if(_pr)return _pr;
  var lim=6000,sv=[],i,j,out=[];
  for(i=0;i<=lim;i++)sv.push(true);
  for(i=2;i<=lim;i++){if(sv[i]){out.push(i);for(j=i*i;j<=lim;j+=i)sv[j]=false}}
  return _pr=out;
}
/* Stufen n für die Schritte 0..len-1 ab Stelle off */
function sourceDegrees(id,off,len,L){
  var out=[],s,d,a,b,t,i;
  off=Math.max(0,Math.floor(off)||0);
  if(id==="pi"||id==="e"||id==="w2"){
    d=constDigits(id);
    for(s=0;s<len;s++)out.push(Number(d.charAt((off+s)%d.length))); /* 0 bis 9 als Stufe */
  }else if(id==="fib"){
    a=0;b=1;
    for(i=0;i<off;i++){t=(a+b)%L;a=b;b=t}
    for(s=0;s<len;s++){out.push(a%L);t=(a+b)%L;a=b;b=t}
  }else if(id==="prim"){
    var pr=primes();
    for(s=0;s<len;s++)out.push(pr[(off+s)%pr.length]%L);
  }
  return out;
}
function numberFromSource(p,pat,id,off){
  var len=pat.length,dg=sourceDegrees(id,off,len,p.L),N=0n,s,d;
  for(s=len-1;s>=0;s--){
    d=pat[s].on?Math.max(1,Math.min(30,dg[s]+NUM_OFF)):NUM_REST;
    N=N*32n+BigInt(d);
  }
  return N;
}

/* Drums als Formeln: Kick = hyperbolischer Tonhöhen-Abfall (wie bei matharium), Hats = Gate (a·s+b) mod m plus Offbeat */
function drumPlan(seed){
  var r=mulberry32(seed*13+5);
  return {k:8+Math.floor(r()*13),f0:140+Math.floor(r()*41),f1:42+Math.floor(r()*9),tau:0.09+r()*0.05,
          ha:1+2*Math.floor(r()*4),hb:Math.floor(r()*16),hm:5+Math.floor(r()*4)};
}
function kickFreq(dp,t){return dp.f1+(dp.f0-dp.f1)/(1+dp.k*t/0.3)}
function ghostHat(dp,s){return s%4!==2&&((dp.ha*s+dp.hb)%dp.hm===0)}

/* Zahl-Modus, Lesart "Schritte": Ziffern zur Basis 16, jede Ziffer ist ein Schritt auf der Skala (d − 7, also −7 bis +7), 15 = Pause.
   Die Stufe wandert: n(s) = n(s−1) + Δ(s), an den Rändern gespiegelt. Idee aus dem Intervall-Video "Synth Orbit". */
var ST_REST=15,ST_OFF=7;
function digits16(N,len){var o=[],s;for(s=0;s<len;s++){o.push(Number(N%16n));N=N/16n}return o}
function count16(N){var c=0;while(N>0n){N=N/16n;c++}return c}
function foldDeg(n,L){var lo=-2,hi=2*L,g=0;while((n<lo||n>hi)&&g++<8){if(n>hi)n=2*hi-n;if(n<lo)n=2*lo-n}return Math.max(lo,Math.min(hi,n))}
function stepsToNumber(ds){var N=0n,s;for(s=ds.length-1;s>=0;s--)N=N*16n+BigInt(ds[s]);return N}
function encodeSteps(p,pat){
  var cur=Math.floor(p.L*0.6),ds=[],s,x,d;
  for(s=0;s<pat.length;s++){
    if(!pat[s].on){ds.push(ST_REST);continue}
    x=Math.max(-ST_OFF,Math.min(ST_OFF,pat[s].n-cur));
    ds.push(x+ST_OFF);cur=foldDeg(cur+x,p.L);
  }
  return stepsToNumber(ds);
}
function fromSteps(p,pat,N,base){
  var LEN=pat.length,L=p.L,sc=p.sc,dg=digits16(N,LEN),out=[],cur=Math.floor(L*0.6),s,d,e,on,n;
  for(s=0;s<LEN;s++){
    d=dg[s];e=pat[s];on=(d!==ST_REST);
    if(on)cur=foldDeg(cur+d-ST_OFF,L);
    n=cur;
    out.push({on:on,n:n,pitch:base+12*fdiv(n,L)+sc[pmod(n,L)],acc:e.acc,sg:e.sg,slide:false});
  }
  for(s=0;s<LEN;s++){
    out[s].slide=!!out[s].sg&&out[s].on&&out[(s+1)%LEN].on;
    var g=1;while(g<LEN&&!out[(s+g)%LEN].on)g++;
    out[s].gap=g;
    out[s].long=p.lng.m>0&&out[s].on&&((p.lng.a*s+p.lng.b)%p.lng.m===0);
  }
  return out;
}
function randomSteps(seed,len){
  var r=mulberry32(seed),ds=[],s,x,w=[0,1,1,2,2,3,4,5];
  for(s=0;s<len;s++){
    if(s>0&&r()<0.27){ds.push(ST_REST);continue}
    x=w[Math.floor(r()*w.length)]*(r()<0.5?-1:1);
    ds.push(x+ST_OFF);
  }
  return stepsToNumber(ds);
}
function stepsFromSource(p,pat,id,off){
  var dg=sourceDegrees(id,off,pat.length,p.L),mid=(id==="fib"||id==="prim")?Math.floor((p.L-1)/2):4,ds=[],s,x;
  for(s=0;s<pat.length;s++){
    if(!pat[s].on){ds.push(ST_REST);continue}
    x=Math.max(-ST_OFF,Math.min(ST_OFF,dg[s]-mid));ds.push(x+ST_OFF);
  }
  return stepsToNumber(ds);
}
/* Swing nach Roger-Linn-Art, die kurze zweite Sechzehntel soll nicht unter 100 ms fallen (Neons Regel T1, ungeprüft) */
function effSwing(pct,bpm){
  var spb=60/bpm/4,mx=(1-0.05/spb)*100;
  return Math.max(50,Math.min(pct,mx));
}
return {mulberry32:mulberry32,SCALES:SCALES,PROFILES:PROFILES,ORDER:ORDER,pickSetup:pickSetup,derive:derive,build:build,baseOf:baseOf,
  bassPitch:bassPitch,noteSteps:noteSteps,stabPitches:stabPitches,effSwing:effSwing,pmod:pmod,fdiv:fdiv,euclidOn:euclidOn,euclidBits:euclidBits,PROV:PROV,encodeNumber:encodeNumber,parseNumber:parseNumber,digitsOf:digitsOf,digitCount:digitCount,fromNumber:fromNumber,randomNumber:randomNumber,digits16:digits16,count16:count16,encodeSteps:encodeSteps,fromSteps:fromSteps,randomSteps:randomSteps,stepsFromSource:stepsFromSource,ST_OFF:ST_OFF,ST_REST:ST_REST,drumPlan:drumPlan,kickFreq:kickFreq,ghostHat:ghostHat,SOURCES:SOURCES,sourceDegrees:sourceDegrees,numberFromSource:numberFromSource,constDigits:constDigits,NUM_OFF:NUM_OFF,NUM_REST:NUM_REST};
})();
if(typeof module!=="undefined")module.exports=FM;
