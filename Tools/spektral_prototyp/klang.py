from analyse import *;import subprocess,os
from scipy.signal import fftconvolve
os.makedirs('out',exist_ok=True);rng=np.random.default_rng(5)
def load(i,a,b):
    x=np.frombuffer(subprocess.check_output(['ffmpeg','-v','error','-i',f'in/r{i}.wav','-f','f32le','-']),np.float32).astype(float)[int(a*SR):int(b*SR)]
    x=sosfilt(butter(2,50,'high',fs=SR,output='sos'),x);n=480;x[:n]*=np.linspace(0,1,n);x[-2400:]*=np.linspace(1,0,2400);return x/np.abs(x).max()*.7
hz=lambda n:440*2**((n-69)/12)
FG=np.geomspace(60,20000,260);LG=np.log(FG)
def model(i,a,b):
    x=load(i,a,b);m=analyse(x,P=110);f0=np.clip(m['f0'],m['fr']*.7,m['fr']*1.4);nF=len(f0);E=np.zeros((nF,len(FG)))
    for q in range(nF):
        A=m['A'][q];k=np.arange(1,111)*f0[q];ok=(k<21000);l=20*np.log10(A[ok]+1e-6);E[q]=np.interp(FG,k[ok],l,right=-120)
    g=np.hanning(5);g/=g.sum();m['E']=np.apply_along_axis(lambda v:np.convolve(np.pad(v,2,'edge'),g,'valid'),0,E);m['dev']=np.log2(f0/m['fr']);m['src']=x
    # Anschlag: nur Rest (Original minus Teiltoene ist hier nicht phasengleich) -> Rauschbaender der ersten Frames genuegen
    return m
def env(m,p,f,shift=0.):
    """Pegel (linear) an Position p (Frames, Array auf Kontrollraster) und Frequenz f"""
    q=np.clip(p,0,len(m['E'])-1.001);i=q.astype(int);r=q-i;u=np.clip((np.log(np.maximum(f*2**(-shift/12),60))-LG[0])/(LG[1]-LG[0]),0,len(FG)-1.001);j=u.astype(int);s=u-j;E=m['E']
    return 10**(((E[i,j]*(1-r)+E[i+1,j]*r)*(1-s)+(E[i,(j+1)]*(1-r)+E[i+1,j+1]*r)*s)/20)
CR=64
def note(m,n,dur,rel=.1,att=.01,pos=(0,1),shift=(0,0),stretch=(1,1),noise=1.,dev=.5,vib=(0,.6),det=0.,m2=None,mor=(0,0),tilt=0.,seed=0,odd=1.,bright=None,glide=None):
    N=int((dur+rel)*SR);C=N//CR+2;tc=np.arange(C)*CR/SR;u=np.clip(tc/dur,0,1);ln=lambda ab:ab[0]+(ab[1]-ab[0])*u
    p=ln(pos)*(len(m['E'])-3)+1;f=np.full(C,hz(n))*2**(det/1200)
    if glide is not None:f*=2**(((glide-n)/12)*np.exp(-tc/.035))
    f*=2**(dev*np.interp(p,np.arange(len(m['dev'])),m['dev'])+vib[0]/1200*np.clip((tc-vib[1])/.5,0,1)*np.sin(2*np.pi*5.3*tc))
    r=np.random.default_rng(int(seed+n));t=np.arange(N);y=np.zeros(N);ph0=np.cumsum(np.interp(t,np.arange(C)*CR,f))/SR;sh=ln(shift);st=ln(stretch);mu=ln(mor);K=min(200,int(20500/f.min()))
    for k in range(1,K+1):
        fk=f*k**st;a=env(m,p,fk,sh)
        if m2 is not None:a=np.exp((1-mu)*np.log(a+1e-7)+mu*np.log(env(m2,p/len(m['E'])*len(m2['E']),fk,sh)+1e-7))
        a=a*np.clip((22000-fk)/2000,0,1)*(np.maximum(fk,50)/500)**(tilt/6)
        if k%2==0:a=a*odd
        if bright is not None:a=a*10**(-k*u*bright/20)
        phk=ph0*k if stretch==(1,1) else np.cumsum(np.interp(t,np.arange(C)*CR,fk))/SR
        y+=np.interp(t,np.arange(C)*CR,a)*np.sin(2*np.pi*phk+r.uniform(-.7,.7))
    # Harmonische bei hoeherem Ton sind duenner gesaet -> gleiche Energie
    y*=np.sqrt(hz(n)/m['fr'])
    if noise>0:
        w=r.normal(size=N);z=np.zeros(N)
        for b in range(16):
            q=sosfilt(butter(2,[BANDS[b],min(BANDS[b+1],23000)],'band',fs=SR,output='sos'),w);z+=q/q.std()*np.interp(t,np.arange(C)*CR,np.interp(p,np.arange(len(m['N'])),m['N'][:,b]))
        y+=noise*z
    e=np.minimum(1,t/SR/att)*np.where(t/SR<dur,1,np.exp(-(t/SR-dur)/(rel/5)));return y*e
def sample(m,n,dur,rel=.1,att=.01):
    """fairer Vergleich: normaler Sampler mit weicher Schleife im Mittelteil"""
    x=m['src'];N=int((dur+rel)*SR);L0,L1=int(.35*len(x)),int(.85*len(x));xf=int(.12*SR);lp=x.copy();w=np.linspace(0,1,xf);lp[L1-xf:L1]=x[L1-xf:L1]*np.sqrt(1-w)+x[L0-xf:L0]*np.sqrt(w)
    q=np.arange(N)*hz(n)/m['fr'];q=np.where(q<L1,q,L0+(q-L0)%(L1-L0));y=np.interp(q,np.arange(len(x)),lp);t=np.arange(N)/SR;return y*np.minimum(1,t/att)*np.where(t<dur,1,np.exp(-(t-dur)/(rel/5)))
def ir(T,seed=1):
    n=int(T*1.2*SR);t=np.arange(n)/SR;r=np.random.default_rng(seed);o=[]
    for c in range(2):
        z=r.normal(size=n)*10**(-3*t/T);z=sosfilt(butter(1,[250,6500],'band',fs=SR,output='sos'),z)*np.minimum(1,t/.02);o.append(z/np.sqrt((z**2).sum()))
    return np.array(o).T
IR=ir(2.6);IRS=ir(1.1,2)
def rev(x,mix,I=IR):
    x=np.vstack([x,np.zeros((int(1.5*SR),2))]);w=np.stack([fftconvolve(x[:,c],I[:,c])[:len(x)] for c in(0,1)],1);return x+mix*w
def tiltf(x,t):
    n=len(x);F=np.fft.rfft(x,axis=0);f=np.fft.rfftfreq(n,1/SR);g=(np.clip(f,50,9000)/500)**(t/6);return np.fft.irfft(F*(g[:,None] if x.ndim>1 else g),n,axis=0)
def lpf(x,f):return sosfilt(butter(4,f,fs=SR,output='sos'),x,axis=0)
def mixs(ev,T):
    y=np.zeros((int(T*SR)+SR,2))
    for t0,x,pan,g in ev:
        i=int(t0*SR);n=min(len(x),len(y)-i);l,r=np.cos((pan+1)*np.pi/4),np.sin((pan+1)*np.pi/4);y[i:i+n,0]+=x[:n]*l*g;y[i:i+n,1]+=x[:n]*r*g
    return y
import re
def save(nm,y,L=-17):
    from scipy.io import wavfile
    y=y/np.abs(y).max()*.5;wavfile.write('t.wav',SR,y.astype(np.float32));o=subprocess.run('ffmpeg -hide_banner -i t.wav -af ebur128 -f null -',shell=True,capture_output=True,text=True).stderr;I=float(re.findall(r'I:\s+(-[\d.]+)',o)[-1])
    subprocess.run(f"ffmpeg -y -v error -i t.wav -af volume={L-I}dB,alimiter=limit=0.84:level=false,afade=t=out:st={len(y)/SR-.4}:d=0.4 -b:a 192k out/{nm}.mp3",shell=True,check=True);print(nm,'%.1f s'%(len(y)/SR),flush=True)
