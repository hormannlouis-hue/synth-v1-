#include <stdio.h>
#include <math.h>
#include <time.h>
#include <stdlib.h>
typedef struct{float re[64],im[64],c[64],s[64],a[64],d[64];float z1[16],z2[16];}V;
static float B0[16],A1[16],A2[16],G[16];
int main(){static V v[16];static float out[16];for(int j=0;j<16;j++){float w=6.2831853f*60*powf(300,(j+.5f)/16)/48000,al=sinf(w)/4;B0[j]=al/(1+al);A1[j]=-2*cosf(w)/(1+al);A2[j]=(1-al)/(1+al);G[j]=.1;}
for(int k=0;k<16;k++)for(int i=0;i<64;i++){v[k].re[i]=1;v[k].a[i]=.01;}unsigned r=1;clock_t t=clock();float acc=0;int S=48000*10/16;
for(int q=0;q<S;q++)for(int k=0;k<16;k++){V*p=&v[k];float ph[64];for(int i=0;i<64;i++)ph[i]=.0143f*(i+1)*(1+1e-5f*(q&255));for(int i=0;i<64;i++){float x=ph[i],x2=x*x;p->c[i]=1-x2*(.5f-x2*(1/24.f-x2*(1/720.f-x2/40320)));p->s[i]=x*(1-x2*(1/6.f-x2*(1/120.f-x2*(1/5040.f-x2/362880))));float n=1.5f-.5f*(p->re[i]*p->re[i]+p->im[i]*p->im[i]);p->re[i]*=n;p->im[i]*=n;p->d[i]=(.01f-p->a[i])/16;}
for(int n=0;n<16;n++){float o=0;for(int i=0;i<64;i++){float a=p->re[i]*p->c[i]-p->im[i]*p->s[i],b=p->re[i]*p->s[i]+p->im[i]*p->c[i];p->re[i]=a;p->im[i]=b;p->a[i]+=p->d[i];o+=b*p->a[i];}r=r*1664525u+1013904223u;float w=(int)r*4.6e-10f;for(int j=0;j<16;j++){float y=B0[j]*w+p->z1[j];p->z1[j]=p->z2[j]-A1[j]*y;p->z2[j]=-B0[j]*w-A2[j]*y;o+=y*G[j];}acc+=o;}}
printf("16 Stimmen x 64 Teiltoene + 16 Baender: %.1f %% eines Kerns (%g)\n",(double)(clock()-t)/CLOCKS_PER_SEC/10*100,acc);}
