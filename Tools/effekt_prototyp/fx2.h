// Prototyp der neuen Effekte (nach Neons Bericht, eigene Umsetzung), 48 kHz, float
#pragma once
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <complex>
namespace fx{
constexpr double SR=48000, PI=3.14159265358979323846;
struct Lin{std::vector<float> b;int w=0,m=0;void init(int n){int s=1;while(s<n+8)s<<=1;b.assign(s,0);m=s-1;w=0;}void put(float x){b[w]=x;w=(w+1)&m;}float at(int d)const{return b[(w-d)&m];}// at(1)=letzter
 float cub(double d)const{int i=(int)d;float f=(float)(d-i);float p0=at(i-1<1?1:i-1),p1=at(i),p2=at(i+1),p3=at(i+2);float c1=.5f*(p2-p0),c2=p0-2.5f*p1+2*p2-.5f*p3,c3=.5f*(p3-p0)+1.5f*(p1-p2);return((c3*f+c2)*f+c1)*f+p1;}};
struct Ap{Lin l;int d;float g;void init(int D,float G){d=D;g=G;l.init(D+2);}float run(float x){float z=l.at(d),w=x-g*z;l.put(w);return z+g*w;}};
struct Hp4{float s[4]{};float a;void set(double f){a=1-std::exp(-2*PI*f/SR);}float run(float x){for(auto&z:s){z+=a*(x-z);x-=z;}return x;}};
struct Lp1{float z=0,a=1;void set(double f){a=1-std::exp(-2*PI*f/SR);}float run(float x){return z+=a*(x-z);}};
struct Dc{float x1=0,y=0;float run(float x){y=x-x1+.9987f*y;x1=x;return y;}};
struct Bq{double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;double run(double x){double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
 void bw(double f,bool hp){double k=std::tan(PI*f/SR),q=std::sqrt(2.),n=1/(1+q*k+k*k);if(hp){b0=n;b1=-2*n;b2=n;}else{b0=k*k*n;b1=2*b0;b2=b0;}a1=2*(k*k-1)*n;a2=(1-q*k+k*k)*n;}};
struct Lr4{Bq l1,l2,h1,h2;void set(double f){l1.bw(f,0);l2.bw(f,0);h1.bw(f,1);h2.bw(f,1);}void run(double x,double&lo,double&hi){lo=l2.run(l1.run(x));hi=h2.run(h1.run(x));}};
// Tonhoehenversatz mit zwei Koepfen
struct Shift{Lin l;double ph=0;void init(){l.init(8200);}float run(float x,double r,double L=2048){l.put(x);ph+=(1-r)/L;ph-=std::floor(ph);double p2=ph+.5;p2-=std::floor(p2);return (float)(std::sin(PI*ph)*l.cub(2+ph*L)+std::sin(PI*p2)*l.cub(2+p2*L));}};
// ---------------------------------------------------------------- Hall 2
struct Hall2{
 int N=16;Lin d[16],s1[16],s2[16];int D[16];float gm[16];struct Sh{float b0,b1,a1,x=0,y=0;float run(float v){y=b0*v+b1*x-a1*y;x=v;return y;}}hi[16],lo[16];
 Ap ia[2][4],ea[2][2];Hp4 hp[2];Lin pre[2],er[2];int preS=0;float erAmt=.45f,mod=.35f,shim=0;int stages=2;double ph1[16],ph2[16];float c1[8],si1[8],c2[8],si2[8];int cnt=0;float fb[16]{};Shift ps[4];Dc dc[4];bool freeze=false;
 static void wht(float*v){for(int h=1;h<16;h<<=1)for(int i=0;i<16;i+=2*h)for(int j=i;j<i+h;++j){float a=v[j],b=v[j+h];v[j]=a+b;v[j+h]=a-b;}for(int i=0;i<16;++i)v[i]*=.25f;}
 void init(double size,double T,double loR,double hiR,double hiHz,float ERa,float apg,float modRad,float shimmer,double preMs,double lowHz,int st=2){
  static const int B[16]={1481,1637,1811,2011,2221,2467,2729,3023,3347,3709,4099,4547,5023,5569,6163,6829};
  static const int S1[16]={0,5,11,17,23,29,37,41,47,53,59,61,67,71,73,79},S2[16]={0,13,29,43,59,73,89,103,113,127,139,149,163,173,179,191};
  stages=st;erAmt=ERa;mod=modRad;shim=shimmer;double sb=42.0625+(st==2?102.6875:0);
  for(int j=0;j<16;++j){D[j]=std::max(64,(int)std::lround(B[j]*size));d[j].init(D[j]+4);s1[j].init(S1[j]+4);s2[j].init(S2[j]+4);double e=D[j]+sb;auto g=[&](double t){return std::pow(10.,-3*e/(t*SR));};
   double m=g(T),H=g(T*hiR),L=g(T*loR);gm[j]=m;double Gr=H/m,K=std::tan(PI*hiHz/SR),s=std::sqrt(Gr),a0=1+K*s;hi[j].b0=(Gr+K*s)/a0;hi[j].b1=(K*s-Gr)/a0;hi[j].a1=(K*s-1)/a0;
   double Gl=L/m,Kl=std::tan(PI*250/SR),sl=std::sqrt(Gl),al=1+Kl/sl;lo[j].b0=(1+Kl*sl)/al;lo[j].b1=(Kl*sl-1)/al;lo[j].a1=(Kl/sl-1)/al;ph1[j]=j*.137;ph2[j]=j*.211+.05;}
  static const int A[2][4]={{73,131,211,313},{83,149,229,337}};static const float gg[4]={.65f,.62f,.60f,.58f};for(int c=0;c<2;++c){for(int k=0;k<4;++k)ia[c][k].init(A[c][k],gg[k]*apg/.6f);hp[c].set(lowHz);pre[c].init(6000);er[c].init(1300);}
  ea[0][0].init(59,.6f);ea[0][1].init(103,.55f);ea[1][0].init(67,.6f);ea[1][1].init(113,.55f);preS=1+(int)(preMs*48);for(auto&p:ps)p.init();upd();}
 void upd(){for(int p=0;p<8;++p){double a=mod*std::sin(2*PI*ph1[p]),b=mod*std::sin(2*PI*ph2[p]);c1[p]=std::cos(a);si1[p]=std::sin(a);c2[p]=std::cos(b);si2[p]=std::sin(b);ph1[p]+=(.13+.0375*p)*16/SR;ph2[p]+=(.15+.0400*p)*16/SR;}}
 void run(float l,float r,float&ol,float&orr){
  static const int S1[16]={0,5,11,17,23,29,37,41,47,53,59,61,67,71,73,79},S2[16]={0,13,29,43,59,73,89,103,113,127,139,149,163,173,179,191};
  static const float n1[16]={1,-1,1,1,-1,1,-1,-1,1,-1,-1,1,1,-1,1,-1},n2[16]={-1,1,1,-1,1,-1,1,1,-1,1,-1,-1,1,-1,-1,1};
  static const int eT[2][8]={{168,298,427,547,677,806,946,1109},{197,336,470,605,734,874,1027,1195}};static const float eG[2][8]={{.48f,-.41f,.36f,-.31f,.27f,-.23f,.19f,-.15f},{-.46f,.40f,-.35f,.30f,-.26f,.22f,-.18f,.14f}};
  if(cnt==0)upd();cnt=(cnt+1)&15;float x[2]={hp[0].run(l),hp[1].run(r)},e[2],ee[2];
  for(int c=0;c<2;++c){pre[c].put(x[c]);x[c]=pre[c].at(preS);er[c].put(x[c]);float s=0;for(int k=0;k<8;++k)s+=eG[c][k]*er[c].at(eT[c][k]);e[c]=s*.42f;}
  ee[0]=e[0]+.18f*e[1];ee[1]=e[1]+.18f*e[0];for(int c=0;c<2;++c){float q=ea[c][1].run(ea[c][0].run(ee[c]));ee[c]=.45f*ee[c]+.55f*q;for(auto&a:ia[c])x[c]=a.run(x[c]);if(freeze)x[c]=0;}
  float v[16];for(int j=0;j<16;++j){float t=d[j].at(D[j]);if(!freeze){t=lo[j].run(hi[j].run(t*gm[j]));}v[j]=t;}
  if(shim>0)for(int k=0;k<4;++k){float p=dc[k].run(ps[k].run(v[12+k],2.0));v[12+k]=4*std::tanh(.25f*(v[12+k]*std::cos(shim*1.5708f)+p*std::sin(shim*1.5708f)));}
  static const float cl[16]={1,1,1,1,-1,-1,-1,-1,1,1,-1,-1,-1,-1,1,1},cr[16]={1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1};float wl=0,wr=0;for(int j=0;j<16;++j){wl+=cl[j]*v[j];wr+=cr[j]*v[j];}
  wht(v);for(int j=0;j<16;++j){s1[j].put(v[j]);v[j]=n1[j]*s1[j].at(1+S1[j]);}wht(v);if(stages==2){for(int j=0;j<16;++j){s2[j].put(v[j]);v[j]=n2[j]*s2[j].at(1+S2[j]);}wht(v);}
  for(int p=0;p<8;++p){float a=v[2*p],b=v[2*p+1];v[2*p]=a*c1[p]-b*si1[p];v[2*p+1]=a*si1[p]+b*c1[p];}for(int p=0;p<8;++p){int i=2*p+1,k=(2*p+2)%16;float a=v[i],b=v[k];v[i]=a*c2[p]-b*si2[p];v[k]=a*si2[p]+b*c2[p];}
  for(int j=0;j<16;++j){float q=((j/2)&1)?-.353553f:.353553f;d[j].put(v[j]+q*x[j&1]);}
  ol=.25f*wl+erAmt*ee[0];orr=.25f*wr+erAmt*ee[1];}
};
// ---------------------------------------------------------------- Modenbank (Klangkoerper / Akkord). norm 0 = Neon (Energie), 1 = Dauerton, dazwischen gemischt
struct Modes{struct M{double f=0,a=0,T=1,fB=0,aB=0,TB=1;std::complex<double> y{0,0},p{0,0},g{0,0};double tgt=1,amp=1;};std::vector<M> m;double norm=0;double mu=0;
 void coef(double tune=1){double na=0;for(auto&k:m){double a=(1-mu)*k.a+mu*k.aB;na+=a*a;}na=std::sqrt(na)+1e-12;int i=0;for(auto&k:m){double f=std::pow(k.f,1-mu)*std::pow(k.fB,mu)*tune,T=(1-mu)*k.T+mu*k.TB,a=((1-mu)*k.a+mu*k.aB)/na;double r=std::exp(-6.9077553/(T*SR));k.p=std::polar(r,2*PI*f/SR);double e=std::sqrt(1-r*r),s=(1-r)*2;k.g=a*std::pow(e,1-norm)*std::pow(s,norm)*std::polar(1.,2*PI*i++/m.size());}}
 void run(double x,double&l,double&r){std::complex<double> s=0;for(auto&k:m){k.amp+=.001*(k.tgt-k.amp);k.y=k.y*k.p+k.g*(x*k.amp);s+=k.y;}l=s.real()*1.41421356;r=s.imag()*1.41421356;}};
}
