"""Draws a run as our own block figure (no game artwork) with Pillow + ffmpeg.
usage: build/pose run.txt > pose.txt && python3 tools/render.py pose.txt out.mp4
Body sizes match sim/sim.cpp."""
import math,subprocess,sys
from PIL import Image,ImageDraw,ImageFont
W,H,S=1280,720,26
F=lambda n:ImageFont.truetype('DejaVuSans-Bold.ttf',n)
f1,f2,f3=F(44),F(26),F(20)
hx=[2.65,1.35,2.5,1.95,2.225,1.35,2.5,1.85,2.525,1.75,1.075,3.275,.5375,1.675]; hy=[1,.725,.75,.75,.675,.675,.75,.625,1,.55,1.325,1.425,3.65,.3]
skin=(214,160,120); dk=(170,118,84); red=(200,60,55); shoe=(245,245,245); shoe2=(200,205,215); wood=(150,105,60)
order=[(3,dk),(4,dk),(6,dk),(5,shoe2),(8,dk),(10,skin),(11,red),(0,skin),(2,skin),(1,shoe),(7,skin),(9,skin),(13,wood),(12,wood)]
# right limbs in front, left limbs behind
order=[(7,dk),(9,dk),(6,dk),(5,shoe2),(8,dk),(10,skin),(11,red),(0,skin),(2,skin),(1,shoe),(3,skin),(4,skin),(13,wood),(12,wood)]
PT=[0]
K=['','q','w','o','p','qo','qp','wo','wp']; rows=[l.split() for l in open(sys.argv[1])]; TK=[int(r[43]) for r in rows]; gy=9.143
p=subprocess.Popen(['ffmpeg','-y','-loglevel','error','-f','rawvideo','-pix_fmt','rgb24','-s',f'{W}x{H}','-r','30','-i','-','-c:v','libx264','-crf','20','-pix_fmt','yuv420p','-movflags','+faststart',sys.argv[2]],stdin=subprocess.PIPE)
def frame(n,done=False):
    r=rows[n]; v=list(map(float,r[1:43])); pn=int(r[43]); PT[0]=sum(TK[:n+1]); B=[v[i*3:i*3+3] for i in range(14)]; cam=B[11][0]+4
    im=Image.new('RGB',(W,H),(36,48,68)); d=ImageDraw.Draw(im); G=560; X=lambda x:(x-cam)*S+W/2; Y=lambda y:(y-gy)*S+G
    d.rectangle([0,G-90,W,G],fill=(52,92,64)); d.rectangle([0,G,W,H],fill=(178,84,52)); d.line([0,G,W,G],fill=(240,240,240),width=3)
    for m in range(int(cam/10)-3,int(cam/10)+4):
        if 0<=m<=101:
            x=X(m*10); d.line([x,G,x,G+(40 if m%10 else 70)],fill=(255,235,220),width=2); 
            d.text((x+6,G+16),f'{m} m',font=f3,fill=(255,235,220))
    d.rectangle([X(1000)-4,G-90,X(1000)+4,G+70],fill=(255,215,60))
    for i,c in order:
        x,y,a=B[i]; ca,sa=math.cos(a),math.sin(a); P=[(X(x+ca*u-sa*w),Y(y+sa*u+ca*w)) for u,w in((-hx[i],-hy[i]),(hx[i],-hy[i]),(hx[i],hy[i]),(-hx[i],hy[i]))]; d.polygon(P,fill=c,outline=(30,30,30))
    d.text((40,28),f'{(n+1)/30:6.2f} s',font=f1,fill='white'); d.text((W//2-90,28),f'{max(0,B[11][0]/10):5.1f} m',font=f1,fill='white')
    i=max(0,n-15); dx=(B[11][0]-float(rows[i][1+33]))/10; d.text((W//2-90,84),f'{dx/((n-i)/30) if n>i else 0:.1f} m/s',font=f2,fill=(190,205,225))
    for j,k in enumerate('qwop'):
        x=W-300+j*66; on=k in K[int(r[0])]; d.rounded_rectangle([x,28,x+56,84],8,fill=(255,215,60) if on else (70,84,108)); d.text((x+16,38),k.upper(),font=f2,fill=(20,20,20) if on else (190,200,215))
    d.text((40,84),f'help screen: {PT[0]:,} ticks banked',font=f3,fill=(255,215,60) if pn else (150,165,185))
    if pn: d.text((40,110),f'+{pn:,}',font=f3,fill=(255,215,60))
    d.text((40,H-40),'Simulation render of the inputs (own drawing, not game footage)',font=f3,fill=(255,235,220))
    if done: d.rounded_rectangle([W//2-250,230,W//2+250,330],14,fill=(20,26,38)); d.text((W//2-205,256),f'FINISH  {len(rows)/30:.3f} s',font=f1,fill=(255,215,60))
    return im.tobytes()
for n in range(len(rows)): p.stdin.write(frame(n))
e=frame(len(rows)-1,True)
for _ in range(75): p.stdin.write(e)
p.stdin.close(); p.wait()
