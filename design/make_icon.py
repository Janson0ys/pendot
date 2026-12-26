"""make_icon.py : icon.svg, icon-small.svg, ../SpeedyNote.ico and ../icon.h from one drawing. Needs Pillow."""
import os
os.chdir(os.path.dirname(os.path.abspath(__file__)))
from PIL import Image,ImageDraw
import math
def bez(p,n=80):
    out=[]
    for i in range(0,len(p)-1,3):
        a,b,c,d=p[i:i+4]
        for k in range(n+1):
            t=k/n;u=1-t
            out.append(tuple(u**3*a[j]+3*u*u*t*b[j]+3*u*t*t*c[j]+t**3*d[j] for j in (0,1)))
    return out
# S stroke that ends in a dot, on a 1024 grid
S1=[(676,318),(636,262),(566,236),(496,236),(398,236),(332,292),(332,368),(332,548),(640,470),(640,650),(640,736),(566,788),(470,788),(410,788),(362,770),(326,736)]
def icon(size,bg,ink,dot,width=92,r=224,dotc=(742,742),dotr=74,stroke=S1,pad=0):
    k=max(4,math.ceil(2048/size));N=size*k;im=Image.new('RGBA',(N,N),(0,0,0,0));d=ImageDraw.Draw(im);f=N/1024
    d.rounded_rectangle((pad*f,pad*f,N-1-pad*f,N-1-pad*f),r*f,fill=bg)
    w=width*f/2
    for x,y in bez(stroke):d.ellipse((x*f-w,y*f-w,x*f+w,y*f+w),fill=ink)
    d.ellipse(((dotc[0]-dotr)*f,(dotc[1]-dotr)*f,(dotc[0]+dotr)*f,(dotc[1]+dotr)*f),fill=dot)
    return im.resize((size,size),Image.LANCZOS)
import io,struct
def tr(p,s,dx,dy):return [((x-486)*s+dx,(y-512)*s+dy) for x,y in p]
BLUE='#1a73e8'
BIG=dict(stroke=tr(S1,1.12,440,512),width=104,dotc=(792,752),dotr=68,r=224)
SMALL=dict(stroke=tr(S1,1.22,418,512),width=138,dotc=(842,770),dotr=88,r=200)
SIZES=(16,20,24,32,40,48,64,96,128,256)
def one(s):return icon(s,bg=BLUE,ink='white',dot='white',**(SMALL if s<32 else BIG))
def svg(v,name):
    p=v['stroke'];d='M%.0f %.0f'%p[0]+''.join(' C%.0f %.0f %.0f %.0f %.0f %.0f'%(*p[i],*p[i+1],*p[i+2]) for i in range(1,len(p),3))
    open(name,'w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024"><rect width="1024" height="1024" rx="{v["r"]}" fill="{BLUE}"/><path d="{d}" fill="none" stroke="#fff" stroke-width="{v["width"]}" stroke-linecap="round" stroke-linejoin="round"/><circle cx="{v["dotc"][0]}" cy="{v["dotc"][1]}" r="{v["dotr"]}" fill="#fff"/></svg>\n')
if __name__=='__main__':
    svg(BIG,'icon.svg');svg(SMALL,'icon-small.svg')
    png={}
    for s in SIZES:
        b=io.BytesIO();one(s).save(b,'PNG',optimize=True);png[s]=b.getvalue()
    def dib(s):   # classic bitmap entries for everything but 256
        im=one(s);w=bytearray()
        for y in range(s-1,-1,-1):
            for x in range(s):
                r,g,b,a=im.getpixel((x,y));w+=bytes((b,g,r,a))
        mask=bytes(((s+31)//32)*4*s)
        return struct.pack('<IiiHHIIiiII',40,s,s*2,1,32,0,len(w)+len(mask),0,0,0,0)+bytes(w)+mask
    data=[(s,png[s] if s==256 else dib(s)) for s in SIZES]
    off=6+16*len(data);head=struct.pack('<HHH',0,1,len(data));body=b''
    for s,d in data:
        head+=struct.pack('<BBBBHHII',s%256,s%256,0,0,1,32,len(d),off+len(body));body+=d
    open('../SpeedyNote.ico','wb').write(head+body)
    keep=(16,20,24,32,40,48,64)
    h='#pragma once\n// Made from design/icon.svg and icon-small.svg by design/make_icon.py.\n'
    for s in keep:h+='static const unsigned char icon%d[]={%s};\n'%(s,','.join(map(str,png[s])))
    h+='static QIcon appIcon(){\n    static QIcon icon;\n    if(icon.isNull())for(const auto &[data,size]:std::initializer_list<std::pair<const unsigned char*,unsigned>>{%s}){\n        QPixmap p;p.loadFromData(data,size,"PNG");icon.addPixmap(p);\n    }\n    return icon;\n}\n'%','.join('{icon%d,sizeof icon%d}'%(s,s) for s in keep)
    open('../icon.h','w',newline='\n').write(h);print(len(h),len(head+body))
