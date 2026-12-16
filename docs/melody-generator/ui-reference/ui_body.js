(function(){
"use strict";
var $=function(id){return document.getElementById(id)};
var SCALES=FM.SCALES,PROFILES=FM.PROFILES;
var NOTES=["C","C♯","D","D♯","E","F","F♯","G","G♯","A","A♯","B"];
var S={prof:"peak",rs:0,ts:0,scale:"Phrygisch",root:9,bpm:134,swing:50,hold:0.15,kick:true,bass:true,hat:true,stab:false,playing:false,hall:0.15,dist:0.1,echo:0.2,mode:"formel",num:"",src:"eigen",off:0,lart:"ton",view:"band",aufb:1,auto:false,sc:0};
var rnd9999=function(){return 1+Math.floor(Math.random()*9999)};
S.rs=rnd9999();S.ts=rnd9999();
var DP=FM.drumPlan(1),P=null,pat=[],base=57,LEN=64,BARS=4;

function applyProfile(){
  var D=PROFILES[S.prof],pk=FM.pickSetup(S.prof,S.rs*7+S.ts);
  if(!D.legacy){S.root=pk.root;S.scale=pk.scale}
  S.bpm=pk.bpm;
  S.swing=pk.swing;S.hold=D.hold||0;
  S.kick=D.kick;S.bass=true;S.hat=!!D.hat;S.stab=!!D.stab;
  S.hall=D.fx.hall;S.dist=D.fx.dist;S.echo=D.fx.echo;
  syncControls();
}
function syncControls(){
  $("root").value=S.root;$("scale").value=S.scale;
  $("bpm").value=S.bpm;$("bpmv").textContent=S.bpm;
  $("swing").value=S.swing;
  ["hall","dist","echo"].forEach(function(id){$(id).value=Math.round(S[id]*100);$(id+"v").textContent=Math.round(S[id]*100)});
  $("kick").checked=S.kick;$("bass").checked=S.bass;$("hat").checked=S.hat;$("stab").checked=S.stab;
  $("hold").value=Math.round(S.hold*100);$("holdv").textContent=Math.round(S.hold*100);
  swingLabel();applyFx();knobSync();
}
var KN=document.querySelectorAll(".knob");
function knobSync(){
  Array.prototype.forEach.call(KN,function(k){
    var id=k.getAttribute("data-for"),v=parseInt($(id).value,10)||0;
    k.querySelector(".kimg").style.transform="rotate("+(v*2.6)+"deg)";
    k.setAttribute("aria-valuenow",v);
  });
}
function knobSet(k,v){
  v=Math.max(0,Math.min(100,Math.round(v)));
  var el=$(k.getAttribute("data-for"));
  el.value=v;el.dispatchEvent(new Event("input"));knobSync();
}
Array.prototype.forEach.call(KN,function(k){
  var y0=0,v0=0,on=false;
  k.addEventListener("pointerdown",function(e){on=true;y0=e.clientY;v0=parseInt($(k.getAttribute("data-for")).value,10)||0;try{k.setPointerCapture(e.pointerId)}catch(_){}e.preventDefault()});
  k.addEventListener("pointermove",function(e){if(on)knobSet(k,v0+(y0-e.clientY)*0.7)});
  k.addEventListener("pointerup",function(){on=false});
  k.addEventListener("pointercancel",function(){on=false});
  k.addEventListener("keydown",function(e){
    var v=parseInt($(k.getAttribute("data-for")).value,10)||0;
    if(e.key==="ArrowUp"||e.key==="ArrowRight"){knobSet(k,v+5);e.preventDefault()}
    else if(e.key==="ArrowDown"||e.key==="ArrowLeft"){knobSet(k,v-5);e.preventDefault()}
  });
});
function swingLabel(){
  var e=FM.effSwing(S.swing,S.bpm);
  $("swingv").textContent=S.swing+" %"+(Math.round(e)<S.swing?" → "+Math.round(e):"");
}
function build(){
  P=FM.derive(S.prof,S.rs,S.ts,S.scale);
  base=FM.baseOf(S.root);LEN=P.len;BARS=P.bars;
  pat=FM.build(P,base);
  DP=FM.drumPlan(S.rs);
  S.numErr=false;
  if(S.mode==="zahl"){
    var N=FM.parseNumber(S.num);
    if(N===null){S.numErr=true;N=FM.parseNumber(S.lastNum||"0")||0n}else{S.lastNum=S.num}
    pat=(S.lart==="schritt"?FM.fromSteps:FM.fromNumber)(P,pat,N,base);
  }
}
function currentFormulaNumber(){
  var Pf=FM.derive(S.prof,S.rs,S.ts,S.scale);
  var pf=FM.build(Pf,FM.baseOf(S.root));
  return (S.lart==="schritt"?FM.encodeSteps(Pf,pf):FM.encodeNumber(pf)).toString();
}
function regenSource(){
  if(!FM.SOURCES[S.src])return;
  var Pf=FM.derive(S.prof,S.rs,S.ts,S.scale),pf=FM.build(Pf,FM.baseOf(S.root));
  S.num=(S.lart==="schritt"?FM.stepsFromSource(Pf,pf,S.src,S.off):FM.numberFromSource(Pf,pf,S.src,S.off)).toString();
  $("num").value=S.num;
}
function renderNumInfo(){
  var N=FM.parseNumber(S.num),t;
  if(N===null)t="Das ist keine Zahl. Erlaubt sind nur Ziffern 0 bis 9 (Leerzeichen werden ignoriert). Es klingt weiter die letzte gültige Zahl.";
  else{
    var st=S.lart==="schritt",dc=st?FM.count16(N):FM.digitCount(N);
    t="Die Zahl hat "+dc+" Stellen zur Basis "+(st?16:32)+", die Schleife braucht "+LEN+". "+(dc<LEN?"Die fehlenden Stellen am Ende der Schleife sind Pausen. ":"")+(dc>LEN?"Überzählige Stellen werden nicht gespielt. ":"")+"Der erste Schritt ist die Ziffer ganz rechts. "+(st?"Jede Ziffer ist ein Schritt auf der Skala, nach oben oder unten. ":"")+"Akzent, Slide und lange Noten kommen weiter aus Profil und Seed."+(FM.SOURCES[S.src]?" Die Stufen stammen aus der Quelle "+FM.SOURCES[S.src].name+", der Rhythmus aus dem Profil.":"");
  }
  $("numinfo").textContent=t;
}
function syncMode(){
  var z=S.mode==="zahl";
  $("mode").value=S.mode;$("lart").value=S.lart;$("numbox").hidden=!z;$("seedrow").hidden=z;
  if(z){$("num").value=S.num;renderNumInfo()}
  $("offrow").hidden=!(z&&FM.SOURCES[S.src]);
}

/* Formel-Anzeige */
function renderFormula(){
  var L=P.L,sc=P.sc,h="";
  h+="<i>s</i> = ⌊4<i>x</i>⌋ <span class='k'>x = Zeit in Schlägen, s = Sechzehntel-Schritt. Die Schleife hat "+BARS+" Takte ("+LEN+" Schritte).</span>";
  var Z=S.mode==="zahl";
  if(Z){
    if(S.lart==="schritt"){
      h+="<i>d</i>(<i>s</i>) = ⌊<i>N</i> / 16<sup><i>s</i></sup>⌋ mod 16<span class='k'>N ist die Melodie-Zahl. Jeder Schritt liest eine Ziffer zur Basis 16.</span>";
      h+="Pause, wenn <i>d</i> = 15,&nbsp; sonst <i>n</i>(<i>s</i>) = <i>n</i>(<i>s</i>−1) + <i>d</i> − "+FM.ST_OFF+"<span class='k'>Die Stufe wandert: Ziffer 7 bleibt stehen, kleinere gehen nach unten, größere nach oben. Am Rand der zwei Oktaven wird gespiegelt.</span>";
    }else{
    h+="<i>d</i>(<i>s</i>) = ⌊<i>N</i> / 32<sup><i>s</i></sup>⌋ mod 32<span class='k'>N ist die Melodie-Zahl (siehe oben). Jeder Schritt liest eine Ziffer zur Basis 32.</span>";
    h+="Pause, wenn <i>d</i> = 31 oder <i>d</i> = 0,&nbsp; sonst <i>n</i> = <i>d</i> − "+FM.NUM_OFF+"<span class='k'>Die Ziffer ist die Stufe der Skala, verschoben um "+FM.NUM_OFF+", damit auch Töne unter dem Grundton möglich sind.</span>";
    }
    h+="<i>y</i> = "+base+" + 12·⌊<i>n</i>/"+L+"⌋ + <i>S</i><sub><i>n</i> mod "+L+"</sub>,&nbsp; <i>S</i> = ("+sc.join(", ")+")<span class='k'>Tonhöhe in Halbtönen (MIDI), S ist die gewählte Skala.</span>";
  }else if(P.legacy){
    h+="<i>n</i>(<i>s</i>) = ("+P.u+"·<i>s</i> + "+P.t+"·⌊<i>s</i>/3⌋ + <i>c</i><sub>⌊<i>s</i>/16⌋</sub>) mod "+(2*L)+",&nbsp; <i>c</i> = ("+P.ch.join(", ")+")<span class='k'>Welche Stufe der Skala erklingt. c wechselt jeden Takt.</span>";
  }else{
    h+="<i>p</i> = <i>s</i> mod "+P.P+",&nbsp; <i>n</i>(<i>s</i>) = ("+P.u+"·<i>p</i> + "+P.t+"·⌊<i>p</i>/3⌋) mod "+P.M+" + <i>c</i><sub>⌊<i>s</i>/16⌋</sub>"+(P.oct.m>0?" + "+L+"·[("+P.oct.a+"·<i>s</i> + "+P.oct.b+") mod "+P.oct.m+" = 0]":"")+",&nbsp; <i>c</i> = ("+P.ch.join(", ")+")<span class='k'>Eine kurze Zelle (p) mit Umfang "+P.M+" Stufen sitzt auf der Akkordstufe c des jeweiligen Takts."+(P.oct.m>0?" Der Klammerterm setzt gelegentlich eine Oktave höher.":"")+(PROFILES[S.prof].bassLine?" Die Bass-Töne folgen separat ("+PROFILES[S.prof].bassLine.join(", ")+").":"")+"</span>";
  }
  if(!Z)h+="<i>y</i> = "+base+" + 12·⌊<i>n</i>/"+L+"⌋ + <i>S</i><sub><i>n</i> mod "+L+"</sub>,&nbsp; <i>S</i> = ("+sc.join(", ")+")<span class='k'>Tonhöhe in Halbtönen (MIDI), S ist die gewählte Skala.</span>";
  if(Z){}else if(P.rhy.mode==="mod"){
    h+="Ton an, wenn ("+P.rhy.a+"·<i>s</i> + "+P.rhy.b+") mod "+P.rhy.m+" &lt; "+P.rhy.k+"<span class='k'>Der Rhythmus: Rest einer Division entscheidet, welche Schritte klingen.</span>";
  }else{
    var bits=FM.euclidBits(P.rhy.k),str="",i;
    for(i=0;i<16;i++)str+=bits[FM.pmod(i-P.rhy.r,16)]?"x":"·";
    h+="Ton an nach Euklid <i>E</i>("+P.rhy.k+", 16), Drehung "+P.rhy.r+": <span style='font-family:monospace;letter-spacing:1px'>"+str+"</span><span class='k'>"+P.rhy.k+" Schläge möglichst gleichmäßig auf 16 Schritte verteilt"+(P.lp?"; hier läuft das Muster nur "+P.P+" Schritte lang und rutscht dadurch gegen die Kick":"")+". Gate-Länge "+Math.round(P.gate*100)+" % eines Schritts.</span>";
  }
  if(!P.legacy){
    var ex=[];
    if(P.acc.m>0)ex.push("Akzent, wenn ("+P.acc.a+"·<i>s</i> + "+P.acc.b+") mod "+P.acc.m+" = 0");
    if(P.sld.m>0)ex.push("Slide, wenn ("+P.sld.a+"·<i>s</i> + "+P.sld.b+") mod "+P.sld.m+" = 0 und der nächste Schritt klingt");
    if(ex.length)h+=ex.join("; ")+"<span class='k'>Akzent: lauter, heller. Slide: Tonhöhe gleitet in den nächsten Ton (Zeitkonstante etwa 88 ms, wie beim TB-303-Modell in Neons Analyse).</span>";
  }
  if(!P.legacy)h+="Dauer: <i>d</i>(<i>s</i>) = <i>g</i> + (<i>l</i> − <i>g</i>)·<i>h</i> Schritte"+(P.lng.m>0?", und Ton <i>s</i> hält ganz bis zum nächsten, wenn ("+P.lng.a+"·<i>s</i> + "+P.lng.b+") mod "+P.lng.m+" = 0":"")+"<span class='k'>g = Gate ("+Math.round(P.gate*100)+" %), l = Lücke bis zum nächsten Ton, h = Notenlänge ("+Math.round(S.hold*100)+" %). 0 % klingt kurz und abgesetzt, 100 % bindet jeden Ton an den nächsten.</span>";
  var e=FM.effSwing(S.swing,S.bpm);
  h+="Swing: jeder ungerade Sechzehntel um "+(Math.round((e-50)*10)/10)+" % einer Achtelnote nach hinten<span class='k'>Eingestellt "+S.swing+" %. Die kurze zweite Sechzehntel soll nicht unter 100 ms fallen"+(e<S.swing?", deshalb ist der Wert bei diesem Tempo auf "+Math.round(e)+" % begrenzt":"")+". Diese 100-ms-Grenze ist eine Annahme aus Neons Analyse und noch nicht im Blindtest geprüft.</span>";
  h+="Kick: <i>f</i>(<i>t</i>) = "+DP.f1+" + "+(DP.f0-DP.f1)+" / (1 + "+DP.k+"·<i>t</i>/0,3 s) Hz,&nbsp; Lautstärke ∝ e<sup>−<i>t</i>/"+Math.round(DP.tau*1000)+" ms</sup><span class='k'>Der Abfall der Tonhöhe ist hyperbolisch, nicht exponentiell, so wie in den matharium-Videos. Dadurch bleibt die Kick länger tief. Die Werte kommen aus dem Rhythmus-Seed ("+S.rs+").</span>";
  h+="Hats: Offbeat bei <i>s</i> mod 4 = 2, dazu leise Zwischenhats, wenn ("+DP.ha+"·<i>s</i> + "+DP.hb+") mod "+DP.hm+" = 0<span class='k'>Der Rest einer Division verteilt die leisen Hats über die Schleife, derselbe Trick wie bei Akzent und Slide.</span>";
  $("formula").innerHTML=h;
  $("rs").value=S.rs;$("ts").value=S.ts;
  var D=PROFILES[S.prof];
  $("pdesc").textContent=D.info;
  $("pconf").innerHTML="<span class='k'>"+D.conf+"</span>";
}

/* Audio */
var ctx=null,mel=null,drums=null,dly=null,dfb=null,timer=null,queue=[],nextT=0,step=0;
var distDry=null,distWet=null,preG=null,shaper=null,rvWet=null,echoWet=null,noiseBuf=null;
function makeIR(sec){
  var n=Math.floor(ctx.sampleRate*sec),buf=ctx.createBuffer(2,n,ctx.sampleRate);
  for(var ch=0;ch<2;ch++){
    var d=buf.getChannelData(ch),lp=0;
    for(var i=0;i<n;i++){var e=Math.pow(1-i/n,2.6),x=(Math.random()*2-1)*e;lp+=(x-lp)*(0.25+0.6*(1-i/n));d[i]=lp}
  }
  return buf;
}
function curve(k){var n=1024,c=new Float32Array(n),i,x;for(i=0;i<n;i++){x=i*2/(n-1)-1;c[i]=Math.tanh(k*x)}return c}
function applyFx(){
  if(!ctx)return;
  var d=S.dist;
  preG.gain.value=1+d*14;shaper.curve=curve(1+d*3);
  distWet.gain.value=d*0.22;distDry.gain.value=1-d;
  rvWet.gain.value=S.hall*0.9;echoWet.gain.value=S.echo*0.5;
}
function initAudio(){
  var AC=window.AudioContext||window.webkitAudioContext;
  ctx=new AC();
  var comp=ctx.createDynamicsCompressor(),master=ctx.createGain();master.gain.value=0.8;
  mel=ctx.createGain();drums=ctx.createGain();
  distDry=ctx.createGain();distWet=ctx.createGain();preG=ctx.createGain();
  shaper=ctx.createWaveShaper();shaper.oversample="4x";
  var post=ctx.createGain();
  mel.connect(distDry);mel.connect(preG);preG.connect(shaper);shaper.connect(distWet);
  distDry.connect(post);distWet.connect(post);
  dly=ctx.createDelay(1.5);dly.delayTime.value=0.3;
  dfb=ctx.createGain();dfb.gain.value=0.32;
  var lp=ctx.createBiquadFilter();lp.type="lowpass";lp.frequency.value=2400;
  echoWet=ctx.createGain();
  post.connect(comp);
  post.connect(dly);dly.connect(lp);lp.connect(dfb);dfb.connect(dly);lp.connect(echoWet);echoWet.connect(comp);
  var conv=ctx.createConvolver();conv.buffer=makeIR(2.4);rvWet=ctx.createGain();
  post.connect(conv);conv.connect(rvWet);rvWet.connect(comp);
  drums.connect(comp);comp.connect(master);master.connect(ctx.destination);
  var nb=ctx.createBuffer(1,Math.floor(ctx.sampleRate*0.2),ctx.sampleRate),nd=nb.getChannelData(0);
  for(var i=0;i<nd.length;i++)nd[i]=Math.random()*2-1;
  noiseBuf=nb;
  applyFx();
}
function hz(m){return 440*Math.pow(2,(m-69)/12)}
function playMelody(t,midi,dur,acc,from){
  var f=hz(midi),g=ctx.createGain(),fl=ctx.createBiquadFilter();
  var o1=ctx.createOscillator(),o2=ctx.createOscillator(),g1=ctx.createGain(),g2=ctx.createGain();
  o1.type="sawtooth";o2.type="square";
  if(from!==null){
    var f0=hz(from);
    o1.frequency.setValueAtTime(f0,t);o1.frequency.setTargetAtTime(f,t,0.088);
    o2.frequency.setValueAtTime(f0*1.006,t);o2.frequency.setTargetAtTime(f*1.006,t,0.088);
  }else{o1.frequency.value=f;o2.frequency.value=f*1.006}
  g1.gain.value=0.55;g2.gain.value=0.3;
  fl.type="lowpass";fl.Q.value=5;
  fl.frequency.setValueAtTime(350,t);
  fl.frequency.exponentialRampToValueAtTime(acc?3000:2200,t+0.012);
  fl.frequency.exponentialRampToValueAtTime(acc?1400:1000,t+Math.max(dur,0.05));
  var v=acc?0.17:0.12;
  g.gain.setValueAtTime(0.0001,t);
  g.gain.linearRampToValueAtTime(v,t+0.006);
  g.gain.setTargetAtTime(v*0.7,t+0.01,0.1);
  g.gain.setValueAtTime(v*0.7,t+dur);
  g.gain.exponentialRampToValueAtTime(0.0001,t+dur+0.1);
  o1.connect(g1);o2.connect(g2);g1.connect(fl);g2.connect(fl);fl.connect(g);g.connect(mel);
  o1.start(t);o2.start(t);o1.stop(t+dur+0.15);o2.stop(t+dur+0.15);
}
function playStab(t,midis,dur){
  var fl=ctx.createBiquadFilter(),g=ctx.createGain(),i;
  fl.type="lowpass";fl.Q.value=3;
  fl.frequency.setValueAtTime(2600,t);fl.frequency.exponentialRampToValueAtTime(600,t+0.13);
  g.gain.setValueAtTime(0.0001,t);g.gain.linearRampToValueAtTime(0.07,t+0.006);
  g.gain.exponentialRampToValueAtTime(0.0001,t+dur);
  fl.connect(g);g.connect(mel);
  for(i=0;i<midis.length;i++){
    var o=ctx.createOscillator(),o2=ctx.createOscillator();
    o.type="sawtooth";o2.type="sawtooth";o.frequency.value=hz(midis[i]);o2.frequency.value=hz(midis[i])*1.007;
    o.connect(fl);o2.connect(fl);o.start(t);o2.start(t);o.stop(t+dur+0.05);o2.stop(t+dur+0.05);
  }
}
function playKick(t){
  var o=ctx.createOscillator(),g=ctx.createGain(),n=48,cv=new Float32Array(n),i;
  for(i=0;i<n;i++)cv[i]=FM.kickFreq(DP,0.4*i/(n-1));
  o.type="sine";o.frequency.setValueCurveAtTime(cv,t,0.4);
  g.gain.setValueAtTime(0.9,t);g.gain.setTargetAtTime(0.0001,t,DP.tau);
  o.connect(g);g.connect(drums);o.start(t);o.stop(t+0.45);
}
function playHat(t,vol,dec){
  vol=vol||0.16;dec=dec||0.06;
  var src=ctx.createBufferSource(),hp=ctx.createBiquadFilter(),g=ctx.createGain();
  src.buffer=noiseBuf;hp.type="highpass";hp.frequency.value=7000;
  g.gain.setValueAtTime(0.0001,t);g.gain.linearRampToValueAtTime(vol,t+0.002);g.gain.exponentialRampToValueAtTime(0.0001,t+dec);
  src.connect(hp);hp.connect(g);g.connect(drums);src.start(t);src.stop(t+dec+0.02);
}
function playBass(t,midi,dur){
  var o=ctx.createOscillator(),o2=ctx.createOscillator(),g=ctx.createGain(),fl=ctx.createBiquadFilter();
  o.type="triangle";o2.type="sine";o.frequency.value=hz(midi);o2.frequency.value=hz(midi)*0.5;
  fl.type="lowpass";fl.frequency.value=700;
  g.gain.setValueAtTime(0.0001,t);g.gain.linearRampToValueAtTime(0.28,t+0.01);
  g.gain.setTargetAtTime(0.0001,t+dur*0.7,0.08);
  o.connect(fl);o2.connect(fl);fl.connect(g);g.connect(drums);
  o.start(t);o2.start(t);o.stop(t+dur+0.4);o2.stop(t+dur+0.4);
}
var TH={hat:0.08,kick:0.2,bass:0.38,mel:0.55,stab:0.75};
function aufbLabel(v){return v>=0.98?"Drop":v<0.08?"Intro":Math.round(v*100)+" %"}
function aufbSync(){
  $("aufb").value=Math.round(S.aufb*100);$("aufbv").textContent=aufbLabel(S.aufb);
  var m={kick:TH.kick,bass:TH.bass,hat:TH.hat,stab:TH.stab},k;
  for(k in m){var l=$(k).closest(".fl");if(l)l.classList.toggle("wait",$(k).checked&&S.aufb<m[k])}
}
function playStep(s,t,spb){
  if(S.auto&&S.playing){
    var cyc=LEN*6,pos=S.sc%cyc;S.aufb=Math.min(1,pos/(LEN*4));S.sc++;
  }
  var A=S.aufb;
  var p=pat[s],tt=t;
  if(s%2===1)tt=t+(FM.effSwing(S.swing,S.bpm)-50)/100*2*spb;
  if(p.on&&A>=TH.mel){
    var prev=pat[(s+LEN-1)%LEN],from=(prev.slide&&prev.on)?prev.pitch:null;
    playMelody(tt,p.pitch,spb*Math.max(FM.noteSteps(p,P.gate,S.hold),p.slide?1.15*P.gate:0),p.acc,from);
  }
  if(S.kick&&A>=TH.kick&&s%4===0)playKick(t);
  if(S.hat&&A>=TH.hat&&s%4===2)playHat(t);
  if(S.hat&&A>=TH.hat+0.2&&FM.ghostHat(DP,s))playHat(tt,0.06,0.035);
  if(S.stab&&A>=TH.stab&&P.stab){var sp=FM.stabPitches(P,base,s);if(sp)playStab(tt,sp,spb*1.6)}
  if(S.bass&&A>=TH.bass){
    var bar=Math.floor(s/16),bp=FM.bassPitch(P,base,bar);
    if(P.bass==="drone"&&s%16===0)playBass(t,bp,spb*15);
    else if(P.bass==="offbeat"&&s%4===2)playBass(t,bp,spb*1.8);
    else if(P.bass==="long"&&s%8===0)playBass(t,bp,spb*7);
  }
}
function sched(){
  var spb=60/S.bpm/4;
  dly.delayTime.value=Math.min(1.4,spb*3);
  while(nextT<ctx.currentTime+0.15){
    playStep(step,nextT,spb);
    queue.push({t:nextT,s:step});
    step=(step+1)%LEN;nextT+=spb;
  }
  while(queue.length>3&&queue[1].t<ctx.currentTime-0.5)queue.shift();
}
function start(){
  S.sc=0;
  if(!ctx)initAudio();
  if(ctx.resume)ctx.resume();
  queue=[];step=0;nextT=ctx.currentTime+0.08;
  timer=setInterval(sched,25);sched();
  S.playing=true;setPlayUI(true);loop();
}
function setPlayUI(on){$("play").querySelector("img").src=on?"art/stop.png":"art/play.png";$("playl").textContent=on?"Anhalten":"Spielen";$("play").setAttribute("aria-label",on?"Anhalten":"Spielen")}
function stop(){clearInterval(timer);timer=null;S.playing=false;if(S.auto){S.aufb=0}aufbSync();setPlayUI(false);draw()}

/* Grafik */
function playBeat(){
  if(!S.playing||!ctx||!queue.length)return -1;
  var now=ctx.currentTime,e=null;
  for(var i=0;i<queue.length;i++){if(queue[i].t<=now)e=queue[i]}
  if(!e)return -1;
  var spb=60/S.bpm/4;
  return (e.s+Math.min(1,(now-e.t)/spb))/4;
}
var BIRDS=[0,1,2].map(function(i){var im=new Image();im.onload=function(){draw()};im.src="art/bird"+i+".png";return im});
function bird(g,f,cx,cy,w,al){
  var im=BIRDS[f];
  if(im&&im.complete&&im.naturalWidth){var h=w*im.naturalHeight/im.naturalWidth;g.globalAlpha=al;g.drawImage(im,cx-w/2,cy-h/2,w,h)}
  else{g.globalAlpha=al;g.fillStyle="#fff";g.beginPath();g.arc(cx,cy,w/4,0,6.2832);g.fill()}
  g.globalAlpha=1;
}
var parts=[],lastKS=-1,lastNow=0;
function rr(a,b){return a+Math.random()*(b-a)}
function spawn(kind,W,H){
  var i,a,v,ring=(S.view==="ring"),ox,oy;
  var Rb=Math.min(W*0.46,H*0.46)*0.45;
  function org(){if(ring){a=rr(0,6.2832);return {x:W/2+Math.cos(a)*Rb,y:H*0.55+Math.sin(a)*Rb}}return {x:W*rr(0.12,0.88),y:H*rr(0.9,1.0)}}
  function vel(sp){if(ring)return {x:Math.cos(a)*sp*0.8,y:Math.sin(a)*sp*0.8};return {x:rr(-18,18),y:-sp}}
  var o,u;
  if(kind==="k"){
    o=org();parts.push({t:"ring",x:ring?W/2:o.x,y:ring?H*0.55:o.y,l:0,life:1.1,r:ring?Rb:6,gr:ring?45:90});
  }
  if(parts.length>24)parts.splice(0,parts.length-24);
}
function wob(g,cx,cy,r,ph){
  var n=22,i,a,k;g.beginPath();
  for(i=0;i<=n;i++){a=6.2832*i/n;k=r*(1+0.07*Math.sin(a*3+ph)+0.04*Math.sin(a*5+ph*2));if(i===0)g.moveTo(cx+Math.cos(a)*k,cy+Math.sin(a)*k);else g.lineTo(cx+Math.cos(a)*k,cy+Math.sin(a)*k)}
  g.stroke();
}
function drawSpray(g,dt){
  var i,q,k,al,x,y;
  g.lineCap="round";g.lineJoin="round";
  for(i=parts.length-1;i>=0;i--){
    q=parts[i];q.l+=dt/q.life;
    if(q.l>=1){parts.splice(i,1);continue}
    k=q.l;al=k<0.12?k/0.12:(k>0.6?(1-k)/0.4:1);
    if(q.t==="ring"){
      q.r+=q.gr*dt*(1-k*0.6);
      g.strokeStyle="rgba(250,246,230,"+(al*0.5).toFixed(2)+")";g.lineWidth=1.6;wob(g,q.x,q.y,q.r,q.x);
      g.strokeStyle="rgba(250,246,230,"+(al*0.22).toFixed(2)+")";g.lineWidth=1;wob(g,q.x+1.5,q.y-1,q.r*0.93,q.x+2);
      continue;
    }
    q.vx*=1-0.7*dt;q.vy*=1-0.7*dt;
    q.x+=q.vx*dt;q.y+=q.vy*dt;q.rot+=q.w*dt;
    x=q.x+Math.sin(q.ph+q.l*q.life*q.f)*q.sw*0.5;y=q.y;
    g.save();g.translate(x,y);g.rotate(q.rot);
    g.strokeStyle="rgba(250,246,230,"+(al*0.85).toFixed(2)+")";g.fillStyle="rgba(250,246,230,"+(al*0.5).toFixed(2)+")";
    if(q.t==="bloom"){
      var s=q.s*(0.6+0.4*Math.min(1,k*4)),j;g.lineWidth=1.3;
      for(j=0;j<5;j++){g.save();g.rotate(j*1.2566);g.beginPath();g.ellipse(0,-s*0.62,s*0.34,s*0.62,0,0,6.2832);g.stroke();g.restore()}
      g.beginPath();g.arc(0,0,s*0.2,0,6.2832);g.fill();
    }else if(q.t==="seed"){
      var s2=q.s;g.lineWidth=1.2;
      g.beginPath();g.moveTo(0,-s2*1.6);g.bezierCurveTo(s2*1.1,-s2*0.3,s2*0.9,s2,0,s2);g.bezierCurveTo(-s2*0.9,s2,-s2*1.1,-s2*0.3,0,-s2*1.6);g.stroke();
      g.beginPath();g.moveTo(0,s2);g.lineTo(0,s2*2.4);g.stroke();
    }else{
      var s3=q.s;g.lineWidth=1.4;g.beginPath();g.moveTo(-s3,0);g.quadraticCurveTo(0,-s3*0.9,s3,0);g.stroke();
    }
    g.restore();
  }
}
function drawRing(g,W,H,now,ph){
  var cx=W/2,cy=H*0.55,R=Math.min(W*0.46,H*0.46),r0=R*0.42,lo=1e9,hi=-1e9,s,p,i;
  for(s=0;s<LEN;s++){if(pat[s].on){lo=Math.min(lo,pat[s].pitch);hi=Math.max(hi,pat[s].pitch)}}
  if(lo>hi){lo=base;hi=base+12}
  lo-=2;hi+=2;
  var A=function(st){return -1.5708+6.2832*st/LEN};
  var Rr=function(pt){return r0+(R-r0)*(pt-lo)/(hi-lo)};
  g.lineCap="round";
  g.strokeStyle="rgba(255,255,255,.14)";g.lineWidth=1;
  g.beginPath();g.arc(cx,cy,r0,0,6.2832);g.stroke();
  g.beginPath();g.arc(cx,cy,R,0,6.2832);g.stroke();
  for(i=0;i<BARS;i++){var a=A(i*16);g.beginPath();g.moveTo(cx+Math.cos(a)*r0,cy+Math.sin(a)*r0);g.lineTo(cx+Math.cos(a)*(R+6),cy+Math.sin(a)*(R+6));g.stroke()}
  var cur=-1,bw=W*0.04;
  for(s=0;s<LEN;s++){
    p=pat[s];if(!p.on)continue;
    if(ph>=0&&s/4<=ph)cur=s;
    var rr=Rr(p.pitch),len=FM.noteSteps(p,P.gate,S.hold);
    g.strokeStyle="rgba(255,255,255,.30)";g.lineWidth=2.2;
    if(len>0.3){g.beginPath();g.arc(cx,cy,rr,A(s),A(s+len));g.stroke()}
    if(p.slide&&pat[(s+1)%LEN].on){g.strokeStyle="rgba(255,255,255,.16)";g.lineWidth=1;g.beginPath();g.moveTo(cx+Math.cos(A(s))*rr,cy+Math.sin(A(s))*rr);var q=pat[(s+1)%LEN],r2=Rr(q.pitch);g.lineTo(cx+Math.cos(A(s+1))*r2,cy+Math.sin(A(s+1))*r2);g.stroke()}
  }
  if(ph>=0){var ap=-1.5708+6.2832*(ph*4)/LEN;g.strokeStyle="rgba(255,255,255,.2)";g.lineWidth=1.2;g.beginPath();g.moveTo(cx+Math.cos(ap)*r0*0.6,cy+Math.sin(ap)*r0*0.6);g.lineTo(cx+Math.cos(ap)*(R+8),cy+Math.sin(ap)*(R+8));g.stroke();
    g.fillStyle="rgba(255,255,255,.5)";g.font=Math.round(R*0.5)+"px 'Segoe Print','Bradley Hand','Noteworthy','Marker Felt',cursive";g.textAlign="center";g.textBaseline="middle";g.fillText(String(1+Math.floor(ph/4/4)%BARS),cx,cy)}
  for(s=0;s<LEN;s++){
    p=pat[s];if(!p.on)continue;
    var a2=A(s),rr2=Rr(p.pitch),bx=cx+Math.cos(a2)*rr2,by=cy+Math.sin(a2)*rr2,f=S.playing?Math.floor(now*6+s*0.37)%3:1,big=(s===cur);
    if(big){var gr=g.createRadialGradient(bx,by,0,bx,by,bw*1.6);gr.addColorStop(0,"rgba(255,255,255,.55)");gr.addColorStop(1,"rgba(255,255,255,0)");g.fillStyle=gr;g.beginPath();g.arc(bx,by,bw*1.6,0,6.2832);g.fill()}
    bird(g,f,bx,by,(p.acc?bw*1.18:bw)*(big?1.35:1),p.acc?0.96:0.8);
  }
}
function draw(){
  var c=$("plot"),r=c.getBoundingClientRect(),dpr=Math.min(window.devicePixelRatio||1,2);
  var w=Math.round(r.width*dpr),h=Math.round(r.height*dpr);
  if(!w||!h)return;
  if(c.width!==w||c.height!==h){c.width=w;c.height=h}
  var g=c.getContext("2d");g.setTransform(dpr,0,0,dpr,0,0);
  var W=r.width,H=r.height,pad=W*0.07,top=H*0.10,bot=H*0.90,now=performance.now()/1000;
  g.clearRect(0,0,W,H);
  var dt=Math.min(0.05,Math.max(0,now-lastNow));lastNow=now;
  var ph0=playBeat();
  if(ph0>=0){var ks=Math.floor(ph0*4);if(ks!==lastKS){lastKS=ks;if(S.kick&&S.aufb>=TH.kick&&ks%4===0)spawn("k",W,H);else if(S.hat&&S.aufb>=TH.hat&&ks%4===2)spawn("h",W,H)}}
  else{lastKS=-1;if(!S.playing)parts.length=0}
  if(S.view==="ring"){drawRing(g,W,H,now,ph0);drawSpray(g,dt);return}
  var BEATS=LEN/4,lo=1e9,hi=-1e9,i;
  for(i=0;i<LEN;i++){if(pat[i].on){lo=Math.min(lo,pat[i].pitch);hi=Math.max(hi,pat[i].pitch)}}
  if(lo>hi){lo=base;hi=base+12}
  lo-=2;hi+=2;
  var X=function(b){return pad+(W-2*pad)*b/BEATS};
  var Y=function(p){return bot-(p-lo)/(hi-lo)*(bot-top)};
  var ph=playBeat(),cur=-1,s,p,bw=W*0.046;
  g.lineCap="round";
  for(s=0;s<LEN;s++){
    p=pat[s];if(!p.on)continue;
    var x=X(s/4),y=Y(p.pitch);
    if(ph>=0&&s/4<=ph)cur=s;
    var len=Math.max(0,X(FM.noteSteps(p,P.gate,S.hold)/4)-X(0)-bw*0.4);
    if(len>1){g.strokeStyle="rgba(255,255,255,.30)";g.lineWidth=2.2;g.beginPath();g.moveTo(x+bw*0.4,y);g.lineTo(x+bw*0.4+len,y);g.stroke()}
    if(p.slide&&pat[(s+1)%LEN].on){g.strokeStyle="rgba(255,255,255,.16)";g.lineWidth=1;g.beginPath();g.moveTo(x+bw*0.4,y);g.lineTo(X((s+1)/4),Y(pat[(s+1)%LEN].pitch));g.stroke()}
  }
  if(ph>=0){g.strokeStyle="rgba(255,255,255,.16)";g.lineWidth=1.2;g.beginPath();g.moveTo(X(ph),top-6);g.lineTo(X(ph),bot+6);g.stroke()}
  for(s=0;s<LEN;s++){
    p=pat[s];if(!p.on)continue;
    var bx=X(s/4)+bw*0.4,by=Y(p.pitch),f=S.playing?Math.floor(now*6+s*0.37)%3:1;
    var big=(s===cur);
    if(big){
      var gr=g.createRadialGradient(bx,by,0,bx,by,bw*1.6);gr.addColorStop(0,"rgba(255,255,255,.55)");gr.addColorStop(1,"rgba(255,255,255,0)");
      g.fillStyle=gr;g.beginPath();g.arc(bx,by,bw*1.6,0,6.2832);g.fill();
    }
    bird(g,f,bx,by,(p.acc?bw*1.18:bw)*(big?1.35:1),p.acc?0.96:0.8);
  }
  drawSpray(g,dt);
}
function loop(){if(S.auto)aufbSync();draw();if(S.playing)requestAnimationFrame(loop)}

/* Bedienung */
function refresh(){build();renderFormula();if(S.mode==="zahl")renderNumInfo();draw()}
function fillSelects(){
  var r=$("root"),s=$("scale"),p=$("prof"),i;
  FM.ORDER.forEach(function(id){var o=document.createElement("option");o.value=id;o.textContent=PROFILES[id].name;p.appendChild(o)});
  for(i=0;i<12;i++){var o=document.createElement("option");o.value=i;o.textContent="Grundton "+NOTES[i];r.appendChild(o)}
  Object.keys(SCALES).forEach(function(k){var o=document.createElement("option");o.value=k;o.textContent=k;s.appendChild(o)});
  p.value=S.prof;
}
function clampSeed(v){v=parseInt(v,10);if(!(v>=1))v=1;if(v>9999)v=9999;return v}
function setView(v){S.view=v;$("view").textContent=v==="ring"?"Als Band zeigen":"Als Ring zeigen";draw()}
$("view").onclick=function(){setView(S.view==="ring"?"band":"ring")};
$("plot").onclick=function(){setView(S.view==="ring"?"band":"ring")};
$("prof").onchange=function(){S.prof=this.value;applyProfile();if(S.mode==="zahl"&&FM.SOURCES[S.src])regenSource();refresh()};
$("dr").onclick=function(){S.rs=rnd9999();refresh()};
$("dt").onclick=function(){S.ts=rnd9999();refresh()};
$("da").onclick=function(){
  if(S.mode==="zahl"){
    if(FM.SOURCES[S.src]){S.off=Math.floor(Math.random()*300);$("off").value=S.off;regenSource()}
    else{S.src="eigen";$("src").value="eigen";S.num=(S.lart==="schritt"?FM.randomSteps(rnd9999(),LEN):FM.randomNumber(rnd9999(),LEN,P.L)).toString();$("num").value=S.num}
    syncMode();renderNumInfo();refresh()}
  else{S.rs=rnd9999();S.ts=rnd9999();refresh()}
};
$("mode").onchange=function(){
  S.mode=this.value;
  if(S.mode==="zahl"&&!FM.parseNumber(S.num))S.num=currentFormulaNumber();
  syncMode();refresh();
};
$("num").oninput=function(){S.num=this.value;S.src="eigen";$("src").value="eigen";$("offrow").hidden=true;renderNumInfo();refresh()};
(function(){
  var s=$("src"),o=document.createElement("option");
  o.value="eigen";o.textContent="Eigene Zahl";s.appendChild(o);
  Object.keys(FM.SOURCES).forEach(function(k){var q=document.createElement("option");q.value=k;q.textContent=FM.SOURCES[k].name;s.appendChild(q)});
  s.value=S.src;
})();
$("lart").onchange=function(){
  S.lart=this.value;
  if(FM.SOURCES[S.src])regenSource();else S.num=currentFormulaNumber();
  syncMode();renderNumInfo();refresh();
};
$("src").onchange=function(){
  S.src=this.value;
  if(FM.SOURCES[S.src])regenSource();
  syncMode();renderNumInfo();refresh();
};
$("off").oninput=function(){S.off=Math.max(0,parseInt(this.value,10)||0);regenSource();renderNumInfo();refresh()};
$("numfreeze").onclick=function(){S.src="eigen";$("src").value="eigen";S.num=currentFormulaNumber();syncMode();$("num").value=S.num;renderNumInfo();refresh()};
$("numcopy").onclick=function(){
  var b=this;
  try{navigator.clipboard.writeText(S.num).then(function(){b.textContent="Kopiert";setTimeout(function(){b.textContent="Zahl kopieren"},1400)},function(){b.textContent="Markieren und kopieren"})}catch(e){b.textContent="Markieren und kopieren"}
};
$("rs").onchange=function(){S.rs=clampSeed(this.value);refresh()};
$("ts").onchange=function(){S.ts=clampSeed(this.value);refresh()};
$("root").onchange=function(){S.root=parseInt(this.value,10);refresh()};
$("scale").onchange=function(){S.scale=this.value;refresh()};
$("bpm").oninput=function(){S.bpm=parseInt(this.value,10);$("bpmv").textContent=S.bpm;swingLabel();renderFormula()};
Array.prototype.forEach.call(document.querySelectorAll(".fl input"),function(i){i.addEventListener("change",aufbSync)});
$("aufb").oninput=function(){S.aufb=parseInt(this.value,10)/100;if(S.auto){S.auto=false;$("auto").textContent="Von selbst aufbauen: aus"}aufbSync()};
$("auto").onclick=function(){
  S.auto=!S.auto;this.textContent="Von selbst aufbauen: "+(S.auto?"an":"aus");
  S.sc=0;if(!S.auto){S.aufb=1}aufbSync();
};
$("hold").oninput=function(){S.hold=parseInt(this.value,10)/100;$("holdv").textContent=this.value;renderFormula();draw()};
$("swing").oninput=function(){S.swing=parseInt(this.value,10);swingLabel();renderFormula()};
["hall","dist","echo"].forEach(function(id){
  $(id).oninput=function(){S[id]=parseInt(this.value,10)/100;$(id+"v").textContent=this.value;applyFx()};
});
$("kick").onchange=function(){S.kick=this.checked;draw()};
$("bass").onchange=function(){S.bass=this.checked};
$("hat").onchange=function(){S.hat=this.checked};
$("stab").onchange=function(){S.stab=this.checked};
$("play").onclick=function(){if(S.playing)stop();else start()};
$("copy").onclick=function(){
  var txt=(S.mode==="zahl"?"Zahl"+(S.lart==="schritt"?" (Schritte) ":" ")+S.num+" · "+S.prof+" R"+S.rs+" T"+S.ts:S.prof+" R"+S.rs+" T"+S.ts)+" · "+NOTES[S.root]+" "+S.scale+" · "+S.bpm+" BPM · Swing "+S.swing;
  var b=this;
  try{
    navigator.clipboard.writeText(txt).then(function(){b.textContent="Kopiert";setTimeout(function(){b.textContent="Code kopieren"},1400)},function(){b.textContent=txt});
  }catch(e){b.textContent=txt}
};
window.addEventListener("resize",draw);
fillSelects();applyProfile();syncMode();refresh();aufbSync();
})();
