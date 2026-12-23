from analyse import *;import time
n=3*SR;t=np.arange(n)/SR;r=np.random.default_rng(3)
# Kunst-Stimme A->O, 140 Hz, Vibrato, Hauch
f=140*2**(.25/12*np.sin(2*np.pi*5.2*t));ph=2*np.pi*np.cumsum(f)/SR;mix=t/3
fo=lambda a,o:a+(o-a)*mix
F=[(fo(800,450),90),(fo(1150,800),110),(fo(2900,2830),170),(fo(3500,3500),220)];g=[1,.6,.25,.12]
v=np.zeros(n)
for k in range(1,150):
    fk=k*f;a=sum(gg*(bw**2/((fk-fc)**2+bw**2))**.5 for (fc,bw),gg in zip(F,g))/k**.8;v+=a*np.sin(k*ph)*(fk<22000)
s=butter(2,[1500,9000],'band',fs=SR,output='sos');voice=v/np.abs(v).max()+sosfilt(s,r.normal(size=n))*.03;voice*=np.clip(t/.04,0,1)*np.clip((3-t)/.1,0,1)
# Kunst-Glas
gl=sum(a*np.exp(-t/d)*np.sin(2*np.pi*fq*t+i) for i,(fq,a,d) in enumerate([(1210,1,.9),(2790,.6,.6),(4915,.4,.4),(7480,.3,.25),(10350,.15,.15)]))+r.normal(size=n)*np.exp(-t/.004)*.6
for nm,x in(('Stimme',voice),('Glas',gl)):
    for free in(False,True):
        T=time.time();m=analyse(x,free=free);T=time.time()-T;y=synth(m);print(nm,'frei' if free else 'harmonisch','Grundton %.1f Hz, Konfidenz %.2f, LSD %.1f dB, Analyse %.1f s'%(m['fr'],np.median(m['conf']),lsd(m['x'],y),T))
m=analyse(voice);m2={**m};yb=synth(m,note_hz=280,track=0.);print('Transponiert ok',np.isfinite(yb).all())
z=synth(m,dur=4,pos=[.5,.5]);w=[20*np.log10(z[int(i*SR):int((i+1)*SR)].std()) for i in(0,3)];print('Freeze Sek 1 gegen 4: %.2f dB'%abs(w[0]-w[1]))
b=m['x'][:2880];fb,cb=f0_track(np.pad(m['x'][960:5056+960],(0,0)));print('Anschlag-Stueck enthaelt Originalton: %.0f Hz, Konfidenz %.2f'%(np.median(fb),np.median(cb)))
