import os
os.makedirs('n',exist_ok=True); B=60/130
def w(name,ns): open(f'n/{name}.txt','w').write('\n'.join(f'{t*B:.5f} {d*B:.5f} {n} {v}' for t,d,n,v in sorted(ns)))
# Moll-Akkorde C3 Eb3 G3 | Ab2.. | F.. | G.. (Stabs auf off-beats)
ch=[[48,51,55,60],[44,48,51,56],[41,44,48,53],[43,46,50,55]]
stab=[]
for b in range(4):
    for p in (0,.75,1.5,2.5,3.25): stab+=[(4*b+p,.38,n,110 if p in(0,2.5) else 92) for n in ch[b]]
w('stab',stab)
pad=[(4*b,3.9,n,95) for b in range(4) for n in [ch[b][0],ch[b][1]+12,ch[b][2]+12,ch[b][3]+12]]
w('pad',pad)
arp=[];pat=[0,2,1,3,2,4,3,5]; vel=[118,60,84,70,124,58,96,74]
for b in range(4):
    c=ch[b]; l=[n+12 for n in c]+[c[1]+24,c[2]+24]
    for s in range(16): arp.append((4*b+s*.25,.2,l[pat[s%8]],vel[(s*3)%8]))
w('arp',arp)
w('arphi',[(t,d,n+12 if n<62 else n,v) for t,d,n,v in arp])
plain=[(4*b+s*.25,.17,[n+12 for n in ch[b]][s%4],100) for b in range(4) for s in range(16)]
w('plain',plain)
# Muster: Pausen, Oktavspruenge, Akzente, Ratsche, Bindung; Laenge 14 gegen 16 verschiebt sich
P=[(0,0,122,1,.9),(2,0,64,1,.6),None,(1,12,96,1,.6),(3,0,80,1,.6),None,(0,12,118,2,.5),(2,0,60,1,.6),(1,0,88,1,.9),None,(3,12,110,1,.6),(2,12,70,1,.6),(0,0,100,3,.5),(3,0,76,1,.6)]
pt=[]
for i in range(64):
    q=P[i%14]; b=i//16
    if not q: continue
    k,o,v,r,g=q; n=ch[b][k]+12+o
    for j in range(r): pt.append((i*.25+j*.25/r,.25/r*g,n,max(30,v-14*j)))
w('muster',pt)
bass=[]
for b,r in enumerate([36,32,29,31]):
    for p,d,o in ((0,1.4,0),(1.5,.45,0),(2,.9,12),(3,.45,0),(3.5,.45,0)): bass.append((4*b+p,d,r+o,110))
w('bass',bass)
w('zupf',[(4*b+p,.2,r+o,v) for b,r in enumerate([36,32,29,31]) for p,o,v in ((0,0,120),(.75,12,90),(1.5,0,110),(2.25,12,84),(2.5,0,100),(3,0,118),(3.5,12,96))])
lead=[(0,1.4,72,112),(1.5,.45,70,90),(2,1.9,67,110),(4,.9,68,100),(5,.9,70,96),(6,1.9,72,115),(8,1.4,75,112),(9.5,.45,72,90),(10,1.9,68,105),(12,.9,67,100),(13,.45,70,92),(13.5,.45,71,96),(14,1.9,67,112)]
w('lead',lead); w('leadlow',[(t,d,n-12,v) for t,d,n,v in lead])
