"""Pasting a picture from outside, and the pen tools that fold away.   python par.py tool_cases.py"""
import cases
from cases import *
S.clear()
V="key V c\nwait 300\n"
def CLIP(w=120,h=80,c='#00aa00'): return f"clip {w} {h} {c}\nwait 100\n"
def held(script): return "lock\n"+script+"unlock\n"   # the clipboard is shared by all copies under test
def one(cx,cy,book='QaA',t=8):   # one new picture, by its centre, wholly on the page
    def c(r,o):
        q=imgs(r,'end',book)
        return noerr(o)+ex(len(q)==1 and near(q[0]['cx'],cx,t) and near(q[0]['cy'],cy,t),f'picture {[(round(a["cx"]),round(a["cy"])) for a in q]} want {(cx,cy)}')
    return c
def on_page(r,o): return sum((ex(a['x']>=-1 and a['y']>=-1 and a['x']+a['w']<=795 and a['y']+a['h']<=1124,f'off the page {a}') for a in imgs(r)),[])
def count(n,book='QaA'): return lambda r,o:noerr(o)+ex(len(imgs(r,'end',book))==n,f'{len(imgs(r,"end",book))} pictures want {n}')
def no_ink(r,o): return ex(not inks(r),f'{len(inks(r))} stray strokes')
def tools(o):   # one dict for every "tools" command
    out=[]
    for l in o.split('\n'):
        if not l.startswith('  tools '): continue
        d={m[1]:dict(on=bool(m[2]),x=int(m[3]),w=int(m[4]),shown=m[5]=='1') for m in re.finditer(r'\b([A-Z])(\*)?:(-?\d+)/(\d+)/(\d)',l)}
        m=re.search(r'dash=(\S)/(\d)/(\d)',l);d['dash']=(m[1],m[2]=='1',m[3]=='1');out.append(d)
    return out
def opened(*want):   # which tool is open at every "tools", '' for none
    def c(r,o):
        got=[''.join(k for k in 'BMET' if k in t and t[k]['w']>36) for t in tools(o)]
        return noerr(o)+ex(got==list(want),f'open {got} want {list(want)}')+sum((ex(t[k]['shown']==(t[k]['w']>36),f'{k} width {t[k]["w"]} but shown {t[k]["shown"]}') for t in tools(o) for k in 'BMET' if k in t),[])
    return c
def still(k): return lambda r,o:ex(len({t[k]['x'] for t in tools(o)})==1,f'{k} moved: {[t[k]["x"] for t in tools(o)]}')
def said(t,n=-1): return lambda r,o:ex(t in toast(states(o)[n]),f'no "{t}" in "{toast(states(o)[n])}"')
def using(*want): return lambda r,o:ex([btn(s).split()[0] for s in states(o)]==list(want),f'tools {[btn(s) for s in states(o)]} want {list(want)}')

# ---- pasting
sc('v-pen',held(CLIP()+"penhover d:400,300\n"+V+"state\n")+END,both(one(400,300),said('已贴上',0),lambda r,o:ex(sel(states(o)[0]),'not selected')),**two)
sc('v-mouse',held(CLIP()+"hover d:420,240\n"+V)+END,one(420,240),**two)
sc('v-file',held("clipfile a.png 120 80 #00aa00\nwait 100\npenhover d:400,300\n"+V)+END,one(400,300),**two)
sc('v-then-write',held(CLIP()+"penhover d:400,300\n"+V)+"pen d:200,380\nwait 300\nstate\npen d:200,360 d:260,390\n"+END,both(one(400,300),using('Pen','Pen'),lambda r,o:ex(len(inks(r))==1,f'{len(inks(r))} strokes want 1')),**two)
sc('v-marker',"toolclick M\nwait 200\n"+held(CLIP()+"penhover d:400,300\n"+V)+"pen d:200,380\nwait 300\n"+END,both(one(400,300),using('Marker'),no_ink),**two)
sc('v-drag',held(CLIP()+"penhover d:400,300\n"+V)+"pen d:400,300 d:440,270 d:500,200\nwait 300\n"+END,both(one(500,200,t=12),no_ink),**two)
sc('v-esc',held(CLIP()+"penhover d:400,300\n"+V)+"key Esc\nwait 200\n"+END,both(one(400,300),using('Pen'),no_ink),**two)
sc('v-eraser',"fire tool.eraser\nwait 200\n"+held(CLIP()+"penhover d:400,300\n"+V)+"pen d:200,380\nwait 300\n"+END,both(one(400,300),using('Pen'),no_ink),**two)
sc('v-away',held(CLIP()+"cursor 5 5\n"+V)+END,both(count(1),on_page),**two)
sc('v-big',held(CLIP(3000,2000)+"penhover d:700,200\n"+V)+END,both(count(1),on_page),**two)
sc('v-twice',held(CLIP()+"penhover d:300,120\n"+V+"penhover d:300,340\n"+V)+END,count(2),**two)
sc('v-text',"lineedit\n"+held(CLIP()+V)+"lineeditoff\n"+END,both(count(0),no_ink),**two)
sc('v-words',held("cliptext hello\nwait 100\npenhover d:400,300\n"+V)+END,both(count(0),no_ink,using('Pen')),**two)
sc('v-own',held(CLIP()+INK+COPY+"key Esc\nwait 100\n"+V)+END,count(0),**two)
sc('v-menu',held(CLIP()+"key F6 cs\nwait 200\npenhover d:400,300\nkey F5 cs\nwait 200\nmenu\nmenuclick paste\nwait 300\n")+END,both(one(400,300),said('已贴上')),**two)
sc('v-button',held(CLIP()+"toolclick I pen\nwait 300\n")+END,both(count(1),on_page,said('已贴上'),lambda r,o:ex(sel(states(o)[0]),'not selected')),**two)
sc('v-button-again',held(CLIP()+"toolclick I\nwait 300\nkey Esc\nwait 100\ntoolclick I\nwait 200\n")+END,both(count(1),said('Ctrl+V')),**two)
sc('v-button-none',held("cliptext hello\nwait 100\ntoolclick I\nwait 200\n")+END,both(count(0),said('剪贴板里没有图片')),**two)
sc('v-other-window',held(O2+tear('QaB',GL)+CLIP()+"use QaA\nwait 200\npenhover d:400,300\n"+V)+"snap end\n",one(400,300),**two)
sc('v-crop',held("key F7 cs\nwait 150\npen s:.3,.2 s:.4,.3\nwait 250\npen s:.5,.5\nwait 300\n")+END,both(count(1),using('Pen')),**two)   # the picture of key 1 still goes back to writing

# ---- tools that fold away
sc('d-start',"tools\n",opened(''),**two)
sc('d-click',"tools\ntoolclick B pen\nwait 400\ntools\nwait 5600\ntools\n",both(opened('','B',''),still('B')),**two)
sc('d-click-again',"toolclick B\nwait 400\ntools\ntoolclick B\nwait 400\ntools\n",both(opened('B',''),still('B')),**two)
sc('d-marker',"toolclick M\nwait 400\ntools\ntoolclick B\nwait 400\ntools\n",both(opened('M','B'),lambda r,o:ex([t['dash'][:2] for t in tools(o)]==[('M',True),('B',True)],f'switch {[t["dash"] for t in tools(o)]}')),**two)
sc('d-place',"tools\ntoolclick B\nwait 300\ntoolclick M\nwait 300\ntools\ntoolclick E\nwait 300\ntools\ntoolclick T\nwait 300\ntools\n",both(opened('','M','E','T'),still('B'),still('M'),lambda r,o:ex([t['E']['x'] for t in tools(o)][2:]==[tools(o)[0]['E']['x']]*2,'E not back')),**two)   # the row does not drift to the right
sc('d-eraser',"toolclick E\nwait 400\ntools\nfire tool.pen\nwait 400\ntools\n",opened('E',''),**two)
sc('d-key5',K+"wait 400\ntools\nstate\nwait 5600\ntools\n",both(opened('B',''),lambda r,o:ex(pc(states(o)[0])=='#ff0000','colour '+pc(states(o)[0]))),**two)
sc('d-key5-marker',K+K+"wait 400\ntools\n",opened('M'),**two)
sc('d-shortcut',"fire tool.marker\nwait 300\ntools\nfire tool.pen\nwait 300\ntools\nkey F6 cs\nwait 200\nkey F6 cs\nwait 300\ntools\n",opened('','',''),**two)
sc('d-tab',"open QaB.snb\ntab QaA\ntools\ntab QaB\ntools\n",opened('',''),**two)
sc('d-writing',"toolclick B\nwait 400\npen d:300,350 d:360,370\nwait 5600\ntools\n",both(opened(''),lambda r,o:[]),**two)
sc('d-hover',"toolclick B\nwait 3000\ntoolhover M\ntoolhover B\nwait 3000\ntools\nwait 2800\ntools\n",opened('B',''),**two)
sc('d-dash',"toolclick B\nwait 400\nhit PenDotDash\ntools\npen d:200,360 d:300,360 d:400,360\nwait 300\n"+END,both(lambda r,o:ex(tools(o)[0]['dash']==('B',True,True),f'switch {tools(o)[0]["dash"]}'),lambda r,o:ex(len(inks(r))>3,f'{len(inks(r))} strokes, not dashed')),**two)
sc('d-narrow',"win 100 100 900 900\nwait 300\ntools\ntoolclick B\nwait 400\ntools\nwait 5600\ntools\n",opened('','B',''),**two)
sc('d-half',O2+tear('QaB',GL)+"use QaA\nwait 200\ntools\ntoolclick B\nwait 400\ntools\ntoolclick B\nwait 400\ntools\n",both(opened('','B',''),still('B')),**two)
