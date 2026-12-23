"""Prototyp: Aufnahme -> 64 Teiltoene + 16 Rauschbaender + Anschlag (Rest) -> spielbar. Eigener Code."""
import numpy as np
from scipy.signal import get_window, butter, sosfilt, lfilter
SR=48000;HOP=512
def f0_track(x,lo=60,hi=1200):
    W=4096;out=[];conf=[]
    for s in range(0,len(x)-W,HOP):
        f=x[s:s+W];n=W//2;F=np.fft.rfft(f,2*W);G=np.fft.rfft(f[:n],2*W);ac=np.fft.irfft(F*np.conj(G))[:n]
        e=np.cumsum(np.r_[0,f**2]);d=e[n]+(e[np.arange(n)+n]-e[np.arange(n)])-2*ac
        cm=np.ones(n);cs=np.cumsum(d[1:]);cm[1:]=d[1:]*np.arange(1,n)/(cs+1e-12)
        a,b=int(SR/hi),min(n-2,int(SR/lo));c=np.where((cm[a:b]<.15)&(cm[a:b]<=cm[a+1:b+1]))[0];t=a+(c[0] if len(c) else cm[a:b].argmin())
        y0,y1,y2=cm[t-1:t+2];q=y0-2*y1+y2;t2=t+(.5*(y0-y2)/q if abs(q)>1e-9 else 0);out.append(SR/t2);conf.append(1-cm[t])
    f=np.array(out);f=np.array([np.median(f[max(0,i-2):i+3]) for i in range(len(f))]);return f,np.array(conf)
BANDS=np.geomspace(60,20000,17)
def analyse(x,P=64,free=False):
    x=x/np.abs(x).max()*.7;f0,c=f0_track(x);fr=np.median(f0[c>.5]) if (c>.5).any() else 220.
    M=2048
    while M<6*SR/fr:M*=2
    w=get_window('blackmanharris',M);nf=2*M;nF=len(f0);A=np.zeros((nF,P));Fq=np.zeros((nF,P));N=np.zeros((nF,16));xp=np.pad(x,(M//2,M+4096));df=SR/nf
    L=np.abs(np.fft.rfft(w,nf*8));lob=lambda d:np.interp(np.abs(d)*8,np.arange(len(L)),L)/w.sum()
    fixed=None
    if free:
        s0=int(.08*len(x));X=np.abs(np.fft.rfft(x[s0:s0+32768]*np.hanning(min(32768,len(x)-s0)),131072));fx=np.arange(len(X))*SR/131072;pk=[i for i in range(3,len(X)-3) if X[i]==X[max(0,i-60):i+61].max() and X[i]>X.max()*1e-3 and fx[i]>80];pk=sorted(pk,key=lambda i:-X[i])[:P];fixed=np.sort(fx[pk]);P2=len(fixed)
    for m in range(nF):
        X=np.abs(np.fft.rfft(xp[m*HOP+0:m*HOP+M]*w,nf))*2/w.sum();S=np.zeros(len(X))
        T=fixed if free else np.arange(1,P+1)*f0[m]
        for k,ft in enumerate(T):
            if ft>SR*.46:break
            r=.25*f0[m] if not free else 12.;a,b=max(1,int((ft-r)/df)),int((ft+r)/df)+2;i=a+X[a:b].argmax();i=min(max(i,1),len(X)-2);l=20*np.log10(X[i-1:i+2]+1e-9);q=l[0]-2*l[1]+l[2];p=.5*(l[0]-l[2])/q if abs(q)>1e-6 else 0;p=np.clip(p,-.5,.5)
            A[m,k]=10**((l[1]-.25*(l[0]-l[2])*p)/20);Fq[m,k]=(i+p)*df;j=np.arange(max(0,i-10),min(len(X),i+11));S[j]+=(A[m,k]*lob(j-(i+p)))**2
        R=np.sqrt(np.maximum(0,X**2-S));fx=np.arange(len(X))*df
        for b in range(16):
            z=(fx>=BANDS[b])&(fx<BANDS[b+1]);N[m,b]=np.sqrt((R[z]**2).sum()/2/ (1.0*nf/M* (w**2).sum()*M/w.sum()**2)) if z.any() else 0
    return dict(A=A,F=Fq,N=N,f0=f0,fr=fr,conf=c,free=free,fixed=fixed,x=x)
def synth(m,note_hz=None,dur=None,pos=None,balance=(1,1),stretch=1.,track=1.,P=64,seed=1):
    nF=len(m['A']);dur=dur or nF*HOP/SR;n=int(dur*SR);t=np.arange(n)
    p=np.clip((t/HOP if pos is None else np.interp(t/n,np.linspace(0,1,len(pos)),pos)*(nF-1)),0,nF-1.001);g=np.arange(nF);fr=m['fr'];note=note_hz or fr;y=np.zeros(n);k=np.arange(1,P+1)
    env=None
    if track<1 and not m['free']:
        lf=np.log2(np.arange(1,P+1)*fr);la=20*np.log10(m['A'].mean(0)[:P]+1e-6)
        env=lambda f:np.interp(np.log2(np.maximum(f,20)),lf,np.convolve(np.pad(la,1,'edge'),[.25,.5,.25],'valid'))
    rng=np.random.default_rng(seed)
    for i in range(P):
        if m['free']:
            if i>=len(m['fixed']):break
            f=np.full(n,m['fixed'][i]*note/fr)
        else:f=(i+1)**stretch*note*np.interp(p,g,m['f0']/fr)**(1. if pos is None else 0.)
        a=np.interp(p,g,m['A'][:,i])
        if env is not None:a=a*10**(np.clip(env(f.mean()*(fr/note)**0)-env((i+1)*fr),-18,18)*(1-track)/20)
        a=a*np.clip((.95*SR/2-f)/(.1*SR/2),0,1);y+=a*np.sin(2*np.pi*np.cumsum(f)/SR+rng.uniform(0,2*np.pi))
    y*=balance[0];ns=np.zeros(n);wn=rng.normal(size=n)
    for b in range(16):
        s=butter(2,[BANDS[b],min(BANDS[b+1],23000)],'band',fs=SR,output='sos');z=sosfilt(s,wn);z/=z.std();ns+=z*np.interp(p,g,m['N'][:,b])
    return y+balance[1]*ns
def lsd(a,b,lo=80,hi=8000):
    n=min(len(a),len(b));o=[];ed=np.geomspace(lo,hi,41);f=np.fft.rfftfreq(4096,1/SR);w=np.hanning(4096)
    B=lambda x:np.array([10*np.log10((np.abs(np.fft.rfft(x*w))**2)[(f>=ed[i])&(f<max(ed[i+1],ed[i]+13))].sum()+1e-6) for i in range(40)])
    for s in range(4096,n-8192,2048):
        A=B(a[s:s+4096]);C=B(b[s:s+4096]);k=A>A.max()-50;o.append(np.sqrt(((A-C)[k]**2).mean()))
    return np.mean(o)
