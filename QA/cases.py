import sys,os,re
Q=os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,Q)
from chk import *
PLUG=os.environ.get('PLUG',os.path.join(os.path.dirname(Q),'plugins'));S={};B="fire zoom.fit_width\nwait 250\n"
def sc(n,script,check,base=B,**k):
    if "F7" in script or "clip " in script: script="lock\n"+script+"unlock\n"
    S[n]=dict(script=base+script,check=check,plug=PLUG,**k)
def btn(s): m=re.search(r'btn\[([^\]]*)\]',s);return m.group(1).split(' (')[0] if m else ''
def pc(s): m=re.search(r'pen=(\S+)',s);return m.group(1) if m else ''
def toast(s): m=re.search(r'toast=(.*?) tabs\[',s);return m.group(1) if m else ''
def sel(s): return 'obj=1' in s
def ex(cond,msg): return [] if cond else [msg]
def imgs(r,tag='end',book='QaA',page=0): return [q for q in pages(r,tag,book)[page]['obj'] if not(near(q['x'],95) and near(q['y'],70))]
def inks(r,tag='end',book='QaA',page=0): return [q for q in pages(r,tag,book)[page]['ink'] if not(near(q['x0'],310) and (near(q['y0'],96) or near(q['y0'],166)))]
def img(x,y,page=0,book='QaA',tag='end'):   # top-left
    def c(r,o): q=imgs(r,tag,book,page);return noerr(o)+ex(len(q)==1 and near(q[0]['x'],x,4) and near(q[0]['y'],y,4),f'image {[(round(a["x"]),round(a["y"])) for a in q]} want {(x,y)}')
    return c
def ink(x,y,n=1,page=0,book='QaA',tag='end'):   # centre
    def c(r,o):
        q=inks(r,tag,book,page);
        if len(q)!=n: return noerr(o)+[f'{len(q)} new strokes want {n}']
        cx=(min(a['x0'] for a in q)+max(a['x1'] for a in q))/2;cy=(min(a['y0'] for a in q)+max(a['y1'] for a in q))/2
        return noerr(o)+ex(near(cx,x,4) and near(cy,y,4),f'ink centre {cx:.0f},{cy:.0f} want {x},{y}')
    return c
def shot(x,y,page=0,book='QaA'):   # centre
    def c(r,o): q=imgs(r,'end',book,page);return noerr(o)+ex(len(q)==1 and near(q[0]['cx'],x,4) and near(q[0]['cy'],y,4),f'shot {[(round(a["cx"]),round(a["cy"])) for a in q]} want {(x,y)}')+ex(btn(states(o)[-1])=='Pen Tool','tool '+btn(states(o)[-1]))
    return c
def seq(f,want): return lambda r,o:noerr(o)+ex([f(x) for x in states(o)]==want,f'got {[f(x) for x in states(o)]}')
def both(*cs): return lambda r,o:sum([c(r,o) for c in cs],[])
IMG="key F6 cs\npenrect 85 60 165 70\nwait 200\n";INK="key F6 cs\npenrect 290 70 200 90\nwait 200\n"
COPY="key F5 cs\nmenuclick copy\nwait 120\n";CUT="key F5 cs\nmenuclick cut\nwait 120\n";END="wait 250\nstate\nsnap end\n";FIT="fire zoom.fit\nwait 250\n"
CROP="key F7 cs\nwait 150\npen s:.3,.2 s:.4,.3\nwait 250\n";two=dict(books=('QaA','QaB'))
W="wait 600\nstate\n";K="key F9 cs\n"
# key 5
sc('k5-colors',K+W+K+W+K+K+W+K+W+K+W+K+K+W+K+W,seq(lambda s:(btn(s).split()[0],pc(s)),[('Pen','#ff0000'),('Pen','#000000'),('Marker','#000000'),('Pen','#000000'),('Pen','#ff0000'),('Marker','#ff0000'),('Pen','#ff0000')]))
sc('k5-hold',K+K.replace('cs','cs auto')*3+W,seq(pc,['#ff0000']))
sc('k5-write',K+"pen d:400,300 d:450,320\n"+K+W,seq(lambda s:(btn(s).split()[0],pc(s)),[('Pen','#000000')]))
# key 1
sc('k1-pen',CROP+"pen d:400,250\n"+END,shot(400,250)); sc('k1-mouse',CROP.replace('pen','mouse')+"mouse d:400,250\n"+END,shot(400,250))
sc('k1-half',"win 1281 30 1277 1361\nfire zoom.fit_width\nwait 300\n"+CROP+"pen d:400,250\n"+END,shot(400,250))
sc('k1-fit',FIT+CROP+"pen d:400,700\n"+END,shot(400,700)); sc('k1-lasso',"key F6 cs\npen d:150,95\nwait 200\n"+CROP+"pen d:400,250\n"+END,shot(400,250))
sc('k1-marker',"fire tool.marker\n"+CROP+"pen d:400,250\n"+END,shot(400,250)); sc('k1-big',FIT+"key F7 cs\nwait 150\npen s:.02,.02 s:.98,.98\nwait 300\npen d:400,560\n"+END,shot(400,560))
sc('k1-page2',"page 1\n"+CROP+"pen d:400,1343\n"+END,shot(400,200,1))
sc('k1-slip',"key F7 cs\nwait 150\npen s:.3,.2\nwait 150\nstate\npen s:.3,.2 s:.4,.3\nwait 250\npen d:400,250\n"+END,both(shot(400,250),lambda r,o:ex('PenDotCrop' in states(o)[0],'a tap ended the crop')))
sc('k1-cancel',"key F7 cs\nwait 150\nkey F7 cs\nstate\nkey F7 cs\nwait 150\nkey Escape\nstate\nkey F7 cs\nwait 150\npenright s:.3,.3\nwait 100\nstate\nsnap end\n",both(seq(lambda s:'GrabLayer' in s,[False]*3),lambda r,o:ex(not imgs(r),'image')))
sc('k1-undo',CROP+"pen d:400,250\nwait 300\nsnap mid\nkey Z c\nwait 200\nsnap end\n",lambda r,o:noerr(o)+ex(len(imgs(r,'mid'))==1 and not imgs(r),'undo'))
sc('k1-text',"lineedit\nkey F7 cs\nstate\nkey F9 cs\nkey F6 cs\nstate\nlineeditoff\n",seq(lambda s:('GrabLayer' in s,btn(s),pc(s)),[(False,'Pen Tool','#000000')]*2))
# key 4
def pg(n,at): return lambda r,o:noerr(o)+ex(len(pages(r,'end'))==n and [i for i,q in enumerate(pages(r,'end')) if not q['ink'] and not q['obj']]==at,str([(len(q['obj']),len(q['ink'])) for q in pages(r,'end')]))
sc('k4-one',"key F8 cs\n"+END,pg(4,[1])); sc('k4-last',"page 2\nkey F8 cs\n"+END,pg(4,[3])); sc('k4-hold',"key F8 cs\nkey F8 cs auto\nkey F8 cs auto\n"+END,pg(4,[1])); sc('k4-lasso',INK+"key F8 cs\n"+END,pg(4,[1]))
sc('k4-canvas',"fire file.new_edgeless\nwait 900\nkey F8 cs\nstate\n",lambda r,o:noerr(o)+ex('请打开分页笔记' in o,'no hint'))
# selection
sc('img-copy',IMG+COPY+"pen d:400,300\n"+END,img(400,300)); sc('img-tap',"key F6 cs\npen d:150,95\nwait 200\n"+COPY+"pen d:400,300\n"+END,img(400,300))
sc('img-mouse',IMG.replace('penrect','rect')+"right d:167,95\nwait 100\nmenuclick copy\nwait 100\nmouse d:400,300\n"+END,img(400,300))
sc('ink-copy',INK+COPY+"pen d:400,300\n"+END,ink(400,300)); sc('ink-copy2',"key F6 cs\npenrect 290 80 200 145\nwait 200\n"+COPY+"pen d:400,350\n"+END,ink(400,350,2))
U="key Z c\nwait 150\nkey Z c\nwait 150\nsnap undo\n"
sc('img-cut',IMG+CUT+"pen d:400,300\n"+END+U,both(img(400,300),lambda r,o:ex(len(pages(r,'end')[0]['obj'])==1 and not imgs(r,'undo') and len(pages(r,'undo')[0]['obj'])==1,'undo')))
sc('ink-cut',INK+CUT+"pen d:400,300\n"+END+U,both(ink(400,300),lambda r,o:ex(len(pages(r,'end')[0]['ink'])==2 and not inks(r,'undo') and len(pages(r,'undo')[0]['ink'])==2,'undo')))
sc('cut-esc',IMG+CUT+"key Escape\npen d:400,300\nwait 200\nkey Z c\nwait 200\nsnap end\n",lambda r,o:noerr(o)+ex(len(pages(r,'end')[0]['obj'])==1 and not imgs(r),'cancel'))
sc('again',IMG+COPY+"pen d:400,300\nwait 250\nkey F5 cs\nmenuclick paste\nwait 100\npen d:600,350\n"+END,lambda r,o:noerr(o)+ex(sorted((round(q['x']),round(q['y'])) for q in imgs(r))==[(400,300),(600,350)],str(imgs(r))))
sc('stale-clip',IMG+"clip 70 50 yellow\n"+COPY+"clip 90 60 green\npen d:400,300\n"+END,both(img(400,300),lambda r,o:ex(near(imgs(r)[0]['w'],144),'wrong picture')))
sc('img-drag',IMG+"pen d:167,94 d:300,300\nwait 200\nsnap end\nkey Z c\nwait 200\nsnap undo\n",lambda r,o:noerr(o)+ex(len(imgs(r))==1 and near(imgs(r)[0]['cx'],300) and not imgs(r,'undo'),'drag '+str(imgs(r))))
sc('ink-drag',INK+"pen d:390,120 d:390,300\nwait 200\nkey F6 cs\nwait 150\nsnap end\nkey Z c\nwait 200\nsnap undo\n",both(ink(390,300),lambda r,o:ex(not inks(r,'undo'),'undo')))
sc('img-del',IMG+"key F5 cs\nmenuclick delete\nwait 120\nsnap end\nkey Z c\nwait 200\nsnap undo\n",lambda r,o:noerr(o)+ex(not pages(r,'end')[0]['obj'] and len(pages(r,'undo')[0]['obj'])==1,'delete'))
MIX="key F6 cs\npenrect 80 50 410 120\nwait 250\n"
sc('mixed',MIX+"key F5 cs\nmenuclick image\nwait 250\nstate\n"+COPY+"pen d:400,300\n"+END,img(400,300))
sc('mixed-drag',MIX+"pen d:390,120 d:390,260\nwait 300\nkey F5 cs\nmenuclick image\nwait 300\nstate\n",seq(sel,[True]))
sc('mixed-zoom',MIX+FIT+"key F5 cs\nmenuclick image\nwait 300\nstate\n",seq(sel,[True]))
sc('mixed-newloop',MIX+"penrect 290 150 200 90\nwait 250\nkey F5 cs\nmenuclick image\nwait 300\nstate\n",seq(sel,[False]))
sc('off',"include 0\nkey F6 cs\npen d:150,95\nwait 200\nstate\npenrect 85 60 165 70\nwait 200\nstate\n",seq(lambda s:(btn(s),sel(s)),[('Lasso Selection Tool',False)]*2))
sc('back',"fire tool.marker\nkey F6 cs\nkey F6 cs\nstate\nkey F5 cs\nstate\nkey F5 cs\nstate\nkey F5 cs\nkey F6 cs\nstate\nkey F6 cs\nstate\n",seq(lambda s:btn(s).split()[0],['Marker','Eraser','Marker','Lasso','Marker']))
sc('menu-keys',"key F6 cs\nkey F5 cs\nstate\nkey F5 cs\nstate\nkey F5 cs\nstate\nkey F6 cs\nstate\n",seq(lambda s:('popup=' in s,btn(s).split()[0]),[(True,'Lasso'),(False,'Lasso'),(True,'Lasso'),(False,'Pen')]))
# where it lands
OUT=lambda n:lambda r,o:ex('纸外' in o,'no message')
sc('off-img',FIT+IMG+COPY+"pen f:.03,.5\nwait 250\nstate\nsnap mid\npen d:400,300\n"+END,both(img(400,300),OUT(1),lambda r,o:ex(not imgs(r,'mid'),'landed at '+str([(q['x'],q['y']) for q in imgs(r,'mid')]))))
sc('off-ink',FIT+INK+COPY+"pen f:.03,.5\nwait 250\nstate\nsnap mid\npen d:400,300\n"+END,both(ink(400,300),OUT(1),lambda r,o:ex(not inks(r,'mid'),'landed at '+str([(q['x0'],q['y0']) for q in inks(r,'mid')]))))
sc('off-draw',FIT+IMG+COPY+"pen f:.03,.5\nwait 250\nkey F6 cs\npen d:400,500 d:450,520\nwait 150\nsnap end\nhover d:300,300\nstate\n",lambda r,o:noerr(o)+ex(not imgs(r) and len(inks(r))==1 and 'cur=24' in states(o)[-1],'after cancel '+states(o)[-1][:200]))
P2="page 1\nfire zoom.fit\nwait 200\n";SEL0="page 0\nkey F6 cs\npen d:150,95\nwait 200\n"
for y in (1124,1128): sc(f'gap-{y}',SEL0+COPY+P2+f"pen d:300,{y}\n"+END,lambda r,o:noerr(o)+ex(len(imgs(r))==1 and imgs(r)[0]['y']>1050,'page1 '+str([(q['x'],q['y']) for q in imgs(r)])+' page2 '+str([(q['x'],q['y']) for q in imgs(r,page=1)])))
sc('gap-1133',SEL0+COPY+P2+"pen d:300,1133\n"+END,lambda r,o:noerr(o)+OUT(1)(r,o)+ex(not imgs(r) and not imgs(r,page=1),'landed'))
sc('gap-1140',SEL0+COPY+P2+"pen d:300,1140\n"+END,img(300,5,1))
sc('page2-img',IMG+COPY+"page 1\npen d:300,1333\n"+END,img(300,190,1)); sc('page2-ink',INK+COPY+"page 1\npen d:300,1333\n"+END,ink(300,190,1,1))
sc('edge-img',IMG+COPY+"pen d:780,350\n"+END,img(650,350)); sc('low-zoom',FIT+"fire zoom.out\nfire zoom.out\nfire zoom.out\nwait 200\n"+IMG+COPY+"pen d:400,300\n"+END,img(400,300))
sc('canvas',"fire file.new_edgeless\nwait 900\n"+CROP+"pen f:.5,.5\nwait 300\nkey F6 cs\npen f:.5,.5\nwait 200\nstate\n"+COPY+"pen f:.3,.3\nwait 300\nstate\n",both(seq(sel,[True,True]),lambda r,o:ex('已粘贴' in states(o)[-1],'toast')))
# two notebooks
SP="open QaB.snb\nwait 500\nsplit QaB\nfire view.focus_left_pane\nwait 100\nview 0\n"
sc('tab-img',IMG+COPY+"open QaB.snb\nwait 500\nfire zoom.fit_width\nwait 250\nkey F6 cs\nkey F5 cs\nmenuclick paste\nwait 100\npen d:400,300\n"+END,img(400,300,0,'QaB'),**two)
sc('split-img',SP+IMG+COPY+"view 1\npen d:300,300\n"+END,both(img(300,300,0,'QaB'),lambda r,o:ex(not imgs(r),'left changed')),**two)
sc('split-ink',SP+INK+COPY+"view 1\npen d:300,300\n"+END,both(ink(300,300,1,0,'QaB'),lambda r,o:ex(not inks(r),'left changed')),**two)
sc('split-back',"open QaB.snb\nwait 500\nsplit QaB\nwait 100\nview 1\n"+IMG+COPY+"view 0\nmouse d:300,300\n"+END,img(300,300,0,'QaA'),**two)
sc('split-same',SP+IMG+COPY+"pen d:300,300\n"+END,img(300,300),**two)
sc('split-cancel',SP+IMG+COPY+"key F6 cs\nview 1\nfire view.focus_right_pane\nfire tool.pen\npen d:300,300 d:340,320\nwait 200\nsnap end\n",lambda r,o:noerr(o)+ex(not imgs(r,'end','QaB') and len(inks(r,'end','QaB'))==1,'right pane '+str(pages(r,'end','QaB')[0])[:300]),**two)
sc('split-shot',"open QaB.snb\nwait 500\nsplit QaB\nwait 100\nview 1\n"+CROP+"pen d:300,400\n"+END,shot(300,400,0,'QaB'),**two)
sc('split-key4',SP+"fire view.focus_right_pane\nkey F8 cs\n"+END,lambda r,o:noerr(o)+ex(len(pages(r,'end','QaB'))==4 and len(pages(r,'end'))==3,'pages'),**two)
# window, language
sc('zh',K+W+K+K+W+"key F6 cs\nstate\n",both(seq(lambda s:re.search(r'\((.)\)\]',s).group(1),['B','M','L']),lambda r,o:ex('include=1' in o and '包含图片' in '包含图片','switch')),reg={'useSystemLanguage':'false','languageOverride':'zh'})
sc('win-geo',"wait 300\nstate\nmin\nwait 300\nnormal\nwait 500\nstate\n",seq(lambda s:re.search(r'win=(.*)$',s).group(1),['1281,0 1277x1361']*2),base='',prefs='[window]\nmaximized=false\nfull=false\nclient=@Rect(1281 30 1277 1361)\n')
sc('win-gone',"wait 300\nstate\n",lambda r,o:noerr(o)+ex('win=5281' not in o,'off screen'),base='',prefs='[window]\nmaximized=false\nfull=false\nclient=@Rect(5281 30 1277 1361)\n')
# drag a tab: it becomes a window of its own. Two notes inside one window only through SpeedyNote's own menu ("split")
O2="open QaB.snb\nwait 500\n";O3=O2+"open QaC.snb\nwait 500\n";three=dict(books=('QaA','QaB','QaC'))
IN2=O2+"split QaA\nwait 300\nfire view.focus_left_pane\nwait 100\nstate\n"   # QaB left and active, QaA right
def tb(s): return ' '.join(re.findall(r'tabs\[([^\]]*)\]',s))+(' '+m.group(1) if (m:=re.search(r' active=([LR])\b',s)) else '')
def tabs(*want): return both(seq(tb,list(want)),lambda r,o:ex(' drop ' not in states(o)[-1],'overlay left behind'))
def wd(s): return [(round(int(w)/2278,2),round(float(p))) for w,p in re.findall(r'v\d\*?\(tool=\d* uni=\d (\d+)x\d+ pan=(\S+?),',s)]   # share of the window, left margin
# cells of the layout bar at the top of the screen: L/R half, big and small; 3 = one note window, 4 = two of them and the whole cell
# The pen as Windows reports it. A pen that slid into the other window used to keep an arrow, even while writing.
def ink(n,y='.4'): return f"ptr down {n}:.5,{y}\n"+"".join(f"ptr drag {n}:.{50+i},{y}\n" for i in range(1,6))+f"ptr up {n}:.55,{y}\n"
def slide(a,b,leavefirst): return "border\n"+"".join([f"ptr leave {a}:.0,.4\n",f"ptr enter {b}:.95,.4\n"][::1 if leavefirst else -1])+f"ptr move {b}:.9,.4 60\nshown\nborder\nptr move {b}:.8,.4 60\nshown\n"
def shown(*want): return lambda r,o:(lambda g:ex(g==list(want),f'pointers {g} want {list(want)}'))([l.split()[1] for l in o.split('\n') if l.startswith('  shown ')])
GL,GR,GBL,GSR,GSL,GBR=[f'G:{x},61' for x in (1101,1168,1256,1322,1379,1445)]
HL,HR,HBL,HSR,HSL,HBR,HALL=[f'G:{x},61' for x in (1029,1096,1184,1250,1307,1373,1494)]
def tear(tab,to,kind='pen'): return f"{kind} t:{tab} {to}\nwait 900\nwindows\n"
def name(to,kind='pen'): return f"{kind} n: {to}\nwait 900\nwindows\n"
def wsets(o):   # one list of windows for every "windows" command
    out=[]
    for part in o.split('> windows')[1:]:
        part=part.split('\n> ')[0];l=[]
        for m in re.finditer(r'  win (-?\d+),(-?\d+) (\d+)x(\d+)( max)?( full)? tabs\[(.*?)\]( .*)?',part):
            t=(m.group(8) or '');l.append(dict(x=int(m[1]),y=int(m[2]),w=int(m[3]),h=int(m[4]),max=bool(m[5]),full=bool(m[6]),tabs=m[7].replace('* ',''),pen=pc(t),merge=' merge' in t,active=t.endswith('active')))
        out.append(dict(win=sorted(l,key=lambda w:(w['x'],w['tabs'])),hidden=re.findall(r'  hidden tabs\[(.*?)\]',part),shelf='launcher visible=1' in part,screen=tuple(map(int,re.search(r'screen (-?\d+),(-?\d+) (\d+)x(\d+)',part).groups()))))
    return out
def lay(*want,at=-1):   # (tabs, from, to) as shares of the screen width; None: only the tabs count; 'max'
    def f(r,o):
        s=wsets(o)[at];X,Y,W,H=s['screen'];g=s['win'];bad=[]
        if [w['tabs'] for w in g]!=[w[0] for w in want]: return [f"windows {[w['tabs'] for w in g]} want {[w[0] for w in want]}"]
        for w,q in zip(g,want):
            if q[1:]==('max',): bad+=ex(w['max'] and not w['full'],f"{q[0]} is not maximised")
            elif len(q)==3: bad+=ex(near(w['x'],X+q[1]*W,14) and near(w['x']+w['w'],X+q[2]*W,20) and near(w['y'],Y,12) and w['h']>H-60 and w['h']<=H and not w['full'] and not w['max'],f"{q[0]} at {w['x']},{w['y']} {w['w']}x{w['h']}")
        return bad+ex(not s['hidden'],'hidden windows '+str(s['hidden']))+ex(not s['shelf'],'the shelf is open')
    return lambda r,o:noerr(o)+f(r,o)
def act(want,at=-1): return lambda r,o:(lambda a:ex(a==[want],f'active {a}'))([w['tabs'] for w in wsets(o)[at]['win'] if w['active']])
sc('tear-left',O2+tear('QaB',GL),both(lay(('*QaB',0,.5),('*QaA',.5,1)),act('*QaB')),**two); sc('tear-right',O2+tear('QaB',GR),lay(('*QaA',0,.5),('*QaB',.5,1)),**two)
sc('tear-other',O2+tear('QaA',GL),lay(('*QaA',0,.5),('*QaB',.5,1)),**two); sc('tear-mouse',O2+tear('QaB',GL,'mouse'),lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
sc('tear-ink-only',"penmouse 0\n"+O2+tear('QaB',GL),lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
sc('tear-big-left',O2+tear('QaB',GBL),lay(('*QaB',0,2/3),('*QaA',2/3,1)),**two); sc('tear-small-left',O2+tear('QaB',GSL),lay(('*QaB',0,1/3),('*QaA',1/3,1)),**two)
sc('tear-small-right',O2+tear('QaB',GSR),lay(('*QaA',0,2/3),('*QaB',2/3,1)),**two); sc('tear-big-right',O2+tear('QaB',GBR),lay(('*QaA',0,1/3),('*QaB',1/3,1)),**two)
sc('tear-full',O2+"fire view.fullscreen\nwait 500\n"+tear('QaB','G:60,800'),lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
sc('tear-full-right',O2+"fire view.fullscreen\nwait 500\n"+tear('QaB','G:2500,800'),lay(('*QaA',0,.5),('*QaB',.5,1)),**two)
sc('tear-full-middle',O2+"fire view.fullscreen\nwait 500\n"+tear('QaB','G:1280,800'),lambda r,o:noerr(o)+ex([(w['tabs'],w['full']) for w in wsets(o)[-1]['win']]==[('QaA|*QaB',True)],str(wsets(o)[-1]['win'])),**two)
RIGHT="win 1280 31 1280 1361\nwait 200\n"
sc('tear-over',O2+RIGHT+tear('QaB','G:500,700'),lay(('*QaB',0,.5),('*QaA',.5,1)),**two)   # onto whatever other program is on the left
sc('tear-over-rest',O2+"win 1707 31 853 1361\nwait 200\n"+tear('QaB','G:700,700'),lay(('*QaB',0,2/3),('*QaA',2/3,1)),**two)
sc('tear-over-free',O2+"win 1500 300 800 700\nwait 200\nwindows\n"+tear('QaB','G:300,700'),both(lay(('*QaB',0,.5),('*QaA',)),lambda r,o:ex([(w['x'],w['w'],w['h']) for w in wsets(o)[0]['win']]==[(w['x'],w['w'],w['h']) for w in wsets(o)[-1]['win'] if w['tabs']=='*QaA'],'the first window moved')),**two)
sc('tear-cancel',O2+RIGHT+tear('QaB','G:1900,700'),lay(('QaA|*QaB',.5,1)),**two)
def stay(*want): return lambda r,o:noerr(o)+ex([w['tabs'] for w in wsets(o)[-1]['win']]==list(want),str([w['tabs'] for w in wsets(o)[-1]['win']]))
# a tab nudged along its own strip stays, however near the edge of the screen that strip is
sc('tear-nudge',O2+"max\nwait 300\npen t:QaA W:200,60\nwait 900\nwindows\n",stay('*QaA|QaB'),**two); sc('tear-nudge-full',O2+"fire view.fullscreen\nwait 500\npen t:QaB W:30,58\nwait 900\nwindows\n",stay('QaA|*QaB'),**two)
sc('tear-nudge-name',O2+"max\nwait 300\npen n: W:600,24\nwait 900\nwindows\n",stay('QaA|*QaB'),**two)
sc('tear-max-edge',O2+"max\nwait 300\n"+tear('QaB','G:60,800'),lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
sc('tear-esc',O2+f"pendown t:QaB\npendrag {GL}\nkey Escape\npenup {GL}\nwait 500\nwindows\n",lay(('QaA|*QaB',)),**two)
sc('tear-tap',O2+"pen t:QaA\nwait 300\nstate\npen t:QaB W:1595,64\nwait 300\nstate\n",tabs('*QaA|QaB','QaA|*QaB'),**two)
sc('tear-close-button',O2+f"pen W:1125,60 {GL}\nwait 300\nstate\n",tabs('QaA|*QaB'),**two); sc('tear-close-click',O2+"pen W:1125,60\nwait 500\nstate\n",tabs('*QaB'),**two)
sc('tear-right-button',O2+f"right t:QaB {GL}\nwait 300\nmenuclose\nstate\n",tabs('QaA|*QaB'),**two)
sc('tear-hold',O2+"pendown t:QaB\nwait 700\npenup t:QaB\nwait 200\nstate\nmenuclose\nstate\n",lambda r,o:noerr(o)+ex(['popup=' in s for s in states(o)]==[True,False],'the long-press menu'),**two)
sc('tear-hold-move',O2+f"pendown t:QaB\nwait 700\npendrag {GL}\npenup {GL}\nwait 900\nwindows\n",lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
# the only note: its name in the top bar moves the window and leaves the other half to another program
sc('tear-one',name(GR),lay(('*QaA',.5,1))); sc('tear-one-mouse',name(GL,'mouse'),lay(('*QaA',0,.5)))
sc('tear-one-full',"fire view.fullscreen\nwait 500\n"+name('G:2500,800'),lay(('*QaA',.5,1))); sc('tear-name-click',"click QaA\nwait 300\nstate\nclick QaA\nwait 300\nstate\n",tabs('*QaA','*QaA'))
sc('tear-name-two',O2+name(GL),lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
sc('tear-three',O3+tear('QaC',GL)+"use QaA\n"+"windows\n",lay(('*QaC',0,.5),('QaA|*QaB',.5,1)),**three)
# back together
AB=O2+tear('QaB',GL)   # QaB left, QaA right
sc('join',AB+"use QaB\n"+name('G:1900,700'),both(lay(('QaA|*QaB','max')),act('QaA|*QaB')),**two); sc('join-other',AB+"use QaA\n"+name('G:600,700'),lay(('QaB|*QaA','max')),**two)
sc('join-whole',AB+"use QaB\n"+name(HALL),lambda r,o:lay((wsets(o)[-1]['win'][0]['tabs'],'max'))(r,o)+ex(sorted(wsets(o)[-1]['win'][0]['tabs'].split('|'))==['*QaB','QaA'],'tabs'),**two)
sc('join-free',AB+"use QaB\nwin 100 200 700 600\nwait 200\n"+name('G:1900,700'),lay(('QaA|*QaB',.5,1)),**two)
sc('join-tab',O3+tear('QaC',GL)+"use QaB\n"+tear('QaB','G:600,700'),lay(('QaC|*QaB',0,.5),('*QaA',.5,1)),**three)
# what is in front counts, not what lies behind it
sc('join-behind',AB+"use QaB\nwin 1500 200 800 700\nwait 200\n"+name('G:1900,600'),lay(('*QaA',.5,1),('*QaB',)),**two)
sc('join-covered',O3+tear('QaC',GL)+"cover 0 0 1280 1392\nuse QaB\n"+tear('QaB','G:600,700'),stay('*QaB','*QaA','*QaC'),**three)
sc('swap',AB+"use QaB\n"+name(HR),lay(('*QaA',0,.5),('*QaB',.5,1)),**two); sc('resize',AB+"use QaB\n"+name(HBL),lay(('*QaB',0,2/3),('*QaA',2/3,1)),**two)
sc('tear-again',O2+(tear('QaB',GL)+"use QaB\n"+name('G:1900,700'))*4,lay(('QaA|*QaB','max')),**two)
# a whole window goes back by its title bar or the grey bar, dropped on the top of the other one
def bar(to,kind='pen'): return f"{kind} W:300,20 {to}\nwait 900\nwindows\n"
def title(to,more=''): return f"title {to}{more}\nwait 900\nwindows\n"
def merges(*want): return lambda r,o:(lambda g:ex(g==list(want),str(g)))([(w['tabs'],w['merge']) for w in wsets(o)[-1]['win']])
BEHIND=O2+tear('QaB',GR)+"use QaA\nmax\nwait 400\nuse QaB\nwait 200\n"   # QaB on the right half, QaA maximised behind it
sc('merge-bar',AB+"use QaB\n"+bar('G:1900,20'),both(lay(('QaA|*QaB','max')),act('QaA|*QaB')),**two); sc('merge-bar-mouse',AB+"use QaB\n"+bar('G:1900,20','mouse'),lay(('QaA|*QaB','max')),**two)
sc('merge-title',AB+"use QaB\n"+title('G:1900,20'),lay(('QaA|*QaB','max')),**two); sc('merge-title-left',AB+"use QaA\n"+title('G:500,60'),lay(('QaB|*QaA','max')),**two)
sc('merge-behind',BEHIND+title('G:600,30'),lay(('QaA|*QaB','max')),**two); sc('merge-behind-bar',BEHIND+bar('G:600,30'),lay(('QaA|*QaB','max')),**two)
sc('merge-tabs',O3+tear('QaA',GL)+"use QaB\n"+title('G:500,30'),lay(('QaA|*QaB|QaC','max')),**three)   # every tab of the window goes along
sc('merge-not-body',AB+"use QaB\n"+title('G:1900,700'),stay('*QaB','*QaA'),**two); sc('merge-not-own',AB+"use QaB\n"+title('G:700,40'),stay('*QaB','*QaA'),**two)
sc('merge-esc',AB+"use QaB\n"+title('G:1900,20',' esc'),lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
sc('merge-nudge',BEHIND+title('G:1700,20',' nudge'),lambda r,o:noerr(o)+ex(sorted(w['tabs'] for w in wsets(o)[-1]['win'])==['*QaA','*QaB'],str(wsets(o)[-1]['win'])),**two); sc('merge-nudge-bar',BEHIND+"pen W:300,20 W:313,25\nwait 900\nwindows\n",stay('*QaA','*QaB'),**two)   # a shaky click right above the other window's top bar
sc('merge-not-size',AB+"use QaB\n"+title('G:1900,20',' size'),lambda r,o:noerr(o)+ex(sorted(w['tabs'] for w in wsets(o)[-1]['win'])==['*QaA','*QaB'],str(wsets(o)[-1]['win'])),**two)
sc('merge-covered',AB+"cover 1280 0 1280 1392\nuse QaB\n"+title('G:1900,20'),stay('*QaB','*QaA'),**two); sc('merge-single',"win 300 200 900 700\nwait 200\n"+title('G:1500,300'),stay('*QaA'))
sc('merge-look',AB+"use QaB\npendown W:300,20\npendrag G:1900,20\nwait 200\nstate\nscreen a\npendrag G:1900,700\nwait 100\nstate\npenup G:1900,700\nwait 500\nwindows\n",lambda r,o:noerr(o)+ex([' drop ' in s for s in states(o)]==[True,False],'the preview')+stay('*QaA','*QaB')(r,o),**two)
sc('merge-free',O3+tear('QaC',GL)+"use QaC\nwin 100 300 700 600\nwait 200\n"+title('G:1900,20'),lay(('QaA|QaB|*QaC',.5,1)),**three)   # not side by side before: the other window keeps its place
# or by one click on the button that is there while two windows are open
sc('merge-button',AB+"use QaB\nwindows\nhit PenDotMerge\nwait 900\nwindows\n",both(lambda r,o:ex([w['merge'] for w in wsets(o)[-2]['win']]==[True,True],'no button on both'),lay(('*QaB|QaA','max')),merges(('*QaB|QaA',False))),**two)
sc('merge-button-other',BEHIND+"use QaA\nhit PenDotMerge\nwait 900\nwindows\n",lay(('*QaA|QaB','max')),**two); sc('merge-button-alone',"windows\n",merges(('*QaA',False)))
sc('merge-button-three',O3+tear('QaC',GL)+"use QaA\n"+tear('QaA',HBR)+"use QaC\nhit PenDotMerge\nwait 1200\nwindows\n",lambda r,o:noerr(o)+(lambda g:ex(len(g)==1 and sorted(g[0]['tabs'].split('|'))==['*QaC','QaA','QaB'] and not g[0]['merge'],str(g)))(wsets(o)[-1]['win']),**three)
sc('merge-button-shelf',AB+"use QaA\nfire navigation.launcher\nwait 900\nuse -\nshelfback\nuse QaA\nhit PenDotMerge\nwait 900\nwindows\n",lay(('*QaA|QaB','max')),**two)
# nothing gets lost on the way
FITW="fire zoom.fit_width\nwait 200\n"
def at0(r,tag,book): return sorted(round(q['x0'],-1) for q in inks(r,tag,book))
sc('tear-ink',FITW+O2+FITW+"pen d:400,300 d:440,310\nwait 150\n"+tear('QaB',GL)+"use QaB\n"+FITW+"pen d:300,400 d:340,410\nuse QaA\n"+FITW+"pen d:500,400 d:540,410\nwait 150\nsnap a\nuse QaB\nsnap b\n",both(lay(('*QaB',0,.5),('*QaA',.5,1)),lambda r,o:ex(at0(r,'b','QaB')==[300,400] and at0(r,'b','QaA')==[500],f"QaB {at0(r,'b','QaB')} QaA {at0(r,'b','QaA')}")),**two)
sc('join-ink',AB+"use QaB\n"+FITW+"pen d:300,400 d:340,410\nwait 150\n"+name('G:1900,700')+FITW+"pen d:300,300 d:340,310\nwait 150\nsnap a\n",both(lay(('QaA|*QaB','max')),lambda r,o:ex([round(q['y0'],-1) for q in inks(r,'a','QaB')]==[400,300] and not inks(r,'a','QaA'),str(inks(r,'a','QaB'))[:200])),**two)
# whatever goes wrong, the note is open once, in the window it came from
def kept(xs,*want): return lambda r,o:ex([w['tabs'] for w in wsets(o)[-1]['win']]==list(want),str([w['tabs'] for w in wsets(o)[-1]['win']]))+ex(not wsets(o)[-1]['hidden'],'hidden window')+ex(at0(r,'a','QaB')==xs,f"ink {at0(r,'a','QaB')}")
INKB=O2+FITW+"pen d:300,400 d:340,410\nwait 150\n"
MINK=AB+"use QaB\n"+FITW+"pen d:300,300 d:340,310\nuse QaA\n"+FITW+"pen d:500,300 d:540,310\nwait 150\n"
def mink(r,o): return ex(at0(r,'b','QaB')==[300] and at0(r,'b','QaA')==[500],f"QaB {at0(r,'b','QaB')} QaA {at0(r,'b','QaA')}")
sc('merge-ink',MINK+"use QaB\n"+title('G:1900,20')+"fire file.save\nwait 400\nsnap b\n",both(lay(('QaA|*QaB','max')),lambda r,o:ex(at0(r,'b','QaB')==[300],str(at0(r,'b','QaB')))),**two)
sc('merge-button-ink',MINK+"use QaA\nhit PenDotMerge\nwait 900\nwindows\nfire file.save\nwait 400\nsnap b\n",both(lay(('*QaA|QaB','max')),mink),**two)
for n,go in (('title',"use QaB\n"+title('G:1900,20')),('button',"use QaA\nhit PenDotMerge\nwait 900\n")): sc('merge-readonly-'+n,MINK+"readonly QaB 1\n"+go+"state\ndialog OK\nwait 500\nreadonly QaB 0\nwindows\nuse QaB\nfire file.save\nwait 400\nuse QaA\nfire file.save\nwait 400\nsnap b\n",both(lay(('*QaB',0,.5),('*QaA',.5,1)),mink),**two)
sc('tear-readonly',INKB+f"readonly QaB 1\npen t:QaB {GL}\nwait 900\nstate\ndialog OK\nwait 500\nreadonly QaB 0\nwindows\nfire file.save\nwait 400\nsnap a\n",kept([300],'QaA|*QaB'),**two)
sc('tear-fail',INKB+"failopen QaB\n"+tear('QaB',GL)+"wait 500\nwindows\nstate\npen d:500,300 d:540,310\nwait 150\nfire file.save\nwait 400\nsnap a\n",both(kept([300,500],'QaA|*QaB'),lambda r,o:ex('放回原窗口' in o,'nothing said')),**two)
sc('tear-gone',O2+"vanish QaB\n"+tear('QaB',GL)+"wait 900\nwindows\nstate\n",lambda r,o:ex([w['tabs'] for w in wsets(o)[-1]['win']]==['*QaA'],str(wsets(o)[-1]['win']))+ex('未能全部恢复' in o,'nothing said'),**two)
sc('tear-pens',AB+"use QaB\npencolor 0\nuse QaA\npencolor 1\nfire tool.marker\nuse QaB\nwindows\nstate\n",lambda r,o:noerr(o)+ex([(w['tabs'],w['pen']) for w in wsets(o)[-1]['win']]==[('*QaB','#ff0000'),('*QaA','#0000ff')] and btn(states(o)[-1])=='Pen Tool',str([(w['tabs'],w['pen']) for w in wsets(o)[-1]['win']])),**two)
sc('tear-page',O2+"page 2\nwait 300\n"+tear('QaB',GL)+"use QaB\nstate\n",lambda r,o:noerr(o)+ex(float(re.search(r'pan=\S+?,(\S+)',states(o)[-1]).group(1))>1900,'lost the page: '+states(o)[-1][:160]),**two)
sc('tear-canvas',"fire file.new_edgeless\nwait 900\nnonative\npen w:.3,.5 w:.5,.55\nwait 200\n"+f"pen n: {GL}\nwait 900\ndialogtext QaZ.snb\ndialog Save\nwait 900\nwindows\n",lay(('*QaZ',0,.5),('*QaA',.5,1)))
sc('tear-new-cancel',"fire file.new_paged\nwait 900\nnonative\nwindows\n"+f"pen n: {GL}\nwait 900\nstate\ndialog Cancel\nwait 500\nwindows\n",lambda r,o:noerr(o)+ex('modal=QFileDialog' in states(o)[0],'no save dialog')+ex(len(wsets(o)[-1]['win'])==1 and wsets(o)[0]['win'][0]['tabs']==wsets(o)[-1]['win'][0]['tabs'],str(wsets(o)[-1]['win'])))
sc('tear-copy',AB+"use QaA\n"+FITW+IMG+COPY+"use QaB\n"+FITW+"pen d:300,300\nwait 250\nsnap a\n",img(300,300,0,'QaB','a'),**two)
sc('tear-shot',AB+"use QaB\n"+FITW+CROP+"pen d:300,400\n"+END,shot(300,400,0,'QaB'),**two)
sc('tear-keys',AB+"use QaA\nkey F6 cs\nwait 100\nuse QaB\nwait 100\nstate\nkey F8 cs\nwait 300\nsnap a\n",lambda r,o:noerr(o)+ex(btn(states(o)[-1])=='Pen Tool' and len(pages(r,'a','QaB'))==4 and len(pages(r,'a','QaA'))==3,'a key reached the other window'),**two)
# one note, one window
sc('shelf-open',AB+"use QaA\nfire navigation.launcher\nwait 900\nuse -\npick QaB\nwindows\n",both(lay(('*QaB',0,.5),('*QaA',.5,1)),act('*QaB')),**two)
sc('shelf-new',O3+"use QaC\nfire file.close_tab\nwait 500\n"+tear('QaB',GL)+"use QaA\nfire navigation.launcher\nwait 900\nuse -\npick QaC\nwindows\n",both(lay(('*QaB',0,.5),('QaA|*QaC',.5,1)),act('QaA|*QaC')),**three)
sc('shelf-back',AB+"use QaA\nfire navigation.launcher\nwait 900\nuse -\nshelfback\nwindows\n",both(lay(('*QaB',0,.5),('*QaA',.5,1)),act('*QaA')),**two)
sc('shelf-back-left',AB+"use QaB\nfire navigation.launcher\nwait 900\nuse -\nshelfback\nwindows\n",both(lay(('*QaB',0,.5),('*QaA',.5,1)),act('*QaB')),**two)
sc('shelf-alone',O2+"fire navigation.launcher\nwait 900\nuse -\npick QaA\nwindows\n",lay(('*QaA|QaB',)),**two)
for w in 'AB': sc('open-again-'+w,AB+f"use Qa{w}\nopen QaA.snb\nopen QaB.snb\nwait 300\nwindows\n",lay(('*QaB',0,.5),('*QaA',.5,1)),**two)
sc('close-one',O3+"use QaC\nfire file.close_tab\nwait 500\n"+tear('QaB',GL)+"use QaB\nclosewin\nwait 600\nuse -\nopen QaC.snb\nwait 300\nwindows\n",lay(('QaA|*QaC',.5,1)),**three)
sc('close-other',O3+"use QaC\nfire file.close_tab\nwait 500\n"+tear('QaB',GL)+"use QaA\nclosewin\nwait 600\nuse -\nopen QaC.snb\nwait 300\nwindows\n",lay(('QaB|*QaC',0,.5)),**three)
# the grey bar moves the window, out of full screen too
sc('bar-full',"fire view.fullscreen\nwait 500\nmouse W:400,20 W:600,320\nwait 500\nwindows\n",lambda r,o:noerr(o)+(lambda w:ex(not w['full'] and w['w']<2500,str(w)))(wsets(o)[-1]['win'][0]))
sc('bar-click',"fire view.fullscreen\nwait 500\nmouse W:400,20\npen W:400,20\nwait 300\nwindows\n",lambda r,o:noerr(o)+ex(wsets(o)[-1]['win'][0]['full'],'a click left full screen'))
# a side key pressed while writing waits for the end of the stroke; nothing is cut off
for k,t in (('F5','Eraser'),('F6','Lasso')):
    sc('mid-'+k,f"pendown d:300,300\npendrag d:330,310\npendrag d:360,320\nkey {k} cs\nstate\npendrag d:400,330\npendrag d:420,340\npenup d:420,340\nwait 200\nstate\nsnap end\n",both(seq(lambda s:btn(s).split()[0],['Pen',t]),lambda r,o:ex(len(inks(r))==1 and near(inks(r)[0]['x1'],420),'stroke '+str(inks(r)))))
sc('mid-loop',"key F6 cs\npendown d:85,60\npendrag d:250,60\npendrag d:250,130\nkey F5 cs\npendrag d:85,130\npendrag d:85,64\npenup d:85,64\nwait 300\nstate\nmenuclose\n",lambda r,o:noerr(o)+ex('popup=PenDotEdit' in states(o)[-1] and sel(states(o)[-1]),'no menu'))
sc('wait-close',O2+IMG+COPY+"fire file.close_tab\nwait 300\nstate\n",lambda r,o:noerr(o)+ex('点一下放' not in states(o)[-1],'stale prompt'),**two)
sc('launcher',"fire navigation.launcher\nwait 900\nkey F7 cs\nkey F8 cs\nkey F9 cs\nkey F5 cs\nkey F6 cs\nwait 300\nshow\nwait 500\nstate\nkey F9 cs\nkey F6 cs\nstate\n",lambda r,o:noerr(o)+ex([btn(s).split()[0] for s in states(o)[-2:]]==['Pen','Lasso'],str(len(states(o)))))
sc('close-left',O2+"split QaB\nwait 400\nstate\n"+"fire view.focus_left_pane\nfire file.close_tab\nwait 600\nstate\nkey F6 cs\nstate\n",lambda r,o:noerr(o)+ex([tb(s) for s in states(o)]==['*QaA *QaB R','*QaB','*QaB'] and btn(states(o)[-1]).startswith('Lasso'),str([tb(s) for s in states(o)])),**two)
# dashed ink: every dash is a stroke, undo and redo take the whole line
D="click 实线\nwait 100\n";DP="d:200,300 d:260,305 d:320,300 d:380,310 d:440,300";U="fire edit.undo\nwait 100\n";RE="fire edit.redo\nwait 100\n"
def count(want,page=0,book='QaA'): return lambda r,o:noerr(o)+ex({t:len(inks(r,t,book,page)) for t in want}==want,'strokes '+str({t:len(inks(r,t,book,page)) for t in want})+' want '+str(want))
def gaps(tag,n): return lambda r,o:(lambda q:ex(len(q)==n and near(q[0]['x0'],200) and all(7<b['x0']-a['x1']<13 for a,b in zip(q,q[1:])),'dashes '+str([(round(a['x0']),round(a['x1'])) for a in q])))(sorted(inks(r,tag),key=lambda q:q['x0']))
sc('dash-free',D+f"pen {DP}\nwait 100\nsnap a\n"+U+"snap b\n"+RE+"snap c\n",both(count(dict(a=12,b=0,c=12)),gaps('a',12)))
sc('dash-mouse',D+f"mouse {DP}\nwait 100\nsnap a\n"+U+"snap b\n",count(dict(a=12,b=0)))
sc('dash-marker',D+f"fire tool.marker\npen {DP}\nwait 100\nsnap a\n"+U+"snap b\n",count(dict(a=6,b=0)))
sc('dash-off',f"pen {DP}\n"+D+f"pen d:200,200 d:300,200\nclick 虚线\npen d:200,250 d:300,250\nwait 100\nsnap a\n"+U+U+"snap b\n"+U+"snap c\n"+RE+RE+"snap d\n",count(dict(a=7,b=1,c=0,d=6)))
sc('dash-line',D+"click Straight\npendown d:200,300\npendrag d:300,320\npendrag d:500,400\npenup d:500,400\nwait 100\nsnap a\n"+U+"snap b\n",both(count(dict(a=16,b=0)),gaps('a',16),lambda r,o:ex(near(max(q['x1'] for q in inks(r,'a')),500),'end missing')))
sc('dash-line-tap',D+"click Straight\npen d:200,300\nwait 100\nsnap a\n",count(dict(a=0)))
sc('dash-dot',D+"pen d:200,300\nwait 100\nsnap a\n"+U+"snap b\n",count(dict(a=1,b=0)))
sc('dash-edge',D+"state\npen d:700,300 d:760,300 d:830,300 d:900,310 d:780,330 d:700,340\nwait 100\nstate\nsnap a\n"+U+"snap b\n",both(count(dict(a=10,b=0)),lambda r,o:ex(wd(states(o)[0])==wd(states(o)[-1]),'the view moved')))
sc('dash-pan',D+"state\npen d:805,300 d:850,300\nwait 100\nsnap a\npen d:200,300 d:300,300\nwait 100\nsnap b\n",count(dict(a=0,b=5)))
sc('dash-side',D+"pendown d:200,300\npendrag d:213,300\nkey F6 cs\npendrag d:300,300\npendrag d:400,300\nstate\npenup d:400,300\nwait 200\nstate\nsnap a\n",both(count(dict(a=10)),seq(lambda s:btn(s).split()[0],['Pen','Lasso'])))
FAR="fire zoom.fit\n"+"fire zoom.out\n"*4+"wait 200\n"
sc('dash-insert',FAR+D+"pen d:100,200 d:160,200\npen d:200,1445 d:300,1445\npen d:100,400\nwait 100\nkey F8 cs\nwait 400\nsnap a\n"+U+U+"snap b\n",both(count(dict(a=4,b=0)),count(dict(a=5,b=5),2)))
sc('dash-pages',FAR+D+"pen d:300,1060 d:300,1240\nwait 100\nsnap a\n"+U+"snap b\n",both(count(dict(a=4,b=0)),count(dict(a=5,b=0),1)))
sc('dash-image',"fire zoom.fit\nwait 200\n"+D+"pen d:200,500 d:300,500\nfire tool.lasso\nwait 100\npen d:167,95\nwait 300\n"+COPY+"pen d:400,600\nwait 250\nsnap a\n"+U+"snap b\n"+U+"snap c\n",both(count(dict(a=5,b=5,c=0)),lambda r,o:ex([len(imgs(r,t)) for t in 'abc']==[1,0,0],'pictures')))
sc('dash-canvas',"fire file.new_edgeless\nwait 900\n"+D+"pen w:.2,.5 w:.7,.55\nwait 200\ngrab a\n"+U+"wait 100\ngrab b\n",lambda r,o:noerr(o)+ex(dark(r/'a.png')>300 and dark(r/'b.png')<20,f"ink {dark(r/'a.png')} then {dark(r/'b.png')}"))
sc('dash-split',IN2+"view 0\n"+D+"pen d:200,300 d:260,300\nview 1\npen d:200,300 d:300,300\nwait 100\nsnap a\nfire view.focus_left_pane\nsnap a2\nfire view.focus_right_pane\nwait 60\n"+U+"snap b\nfire view.focus_left_pane\nsnap b2\n"+U+"snap c2\n",both(count(dict(a=5,b=0)),count(dict(a2=3,b2=3,c2=0),0,'QaB')),**two)
sc('dash-narrow',"win 60 60 760 900\nwait 200\ngrab a\nwin 60 60 900 900\nwait 200\n"+D+"click 虚线\nclick 实线\n",lambda r,o:noerr(o))
# colours
def px(f,x,y): from_=__import__('PIL.Image').Image.open(f).convert('RGB');return '#%02x%02x%02x'%from_.getpixel((x,y))
def dark(f): i=__import__('PIL.Image').Image.open(f).convert('L');w,h=i.size;return sum(1 for v in i.crop((int(w*.19),int(h*.45),int(w*.71),int(h*.62))).getdata() if v<90)
def look(bar,line): return lambda r,o:(lambda got:noerr(o)+ex(got==(bar,bar,line),str(got)))((px(r/'a.png',400,20),px(r/'b.png',1500,90),px(r/'b.png',60,181)))
LK=O2+"grab a\n"+IN2[len(O2):]+"wait 1500\ngrab b\n"
sc('look-light',LK,look('#d9dce1','#1a73e8'),**two); sc('look-dark',"scheme dark\n"+LK,look('#141517','#8ab4f8'),dark=True,**two)
sc('dark-write',"scheme dark\n"+B+D+f"pen {DP}\n"+K+W+"snap a\n",both(count(dict(a=12)),seq(pc,['#ff7755'])),dark=True)
# shapes: the mode
import math
SH="hit PenDotShape\nwait 150\n";PICK=lambda k:SH+f"hit PenDotShape.{k}\nwait 100\n"
def boxed(tag,x0,y0,x1,y1,n=1,t=1.6): return lambda r,o:(lambda q:noerr(o)+ex(len(q)==n and near(min(a['x0'] for a in q),x0,t) and near(max(a['x1'] for a in q),x1,t) and near(min(a['y0'] for a in q),y0,t) and near(max(a['y1'] for a in q),y1,t),f'{tag}: '+str([(round(a['x0'],1),round(a['y0'],1),round(a['x1'],1),round(a['y1'],1)) for a in q])))(inks(r,tag))
def oval(tag,cx,cy,rx,ry,t=1.2): return lambda r,o:(lambda q:ex(len(q)==1 and q[0]['n']>40 and near(math.dist(q[0]['xy'][0],q[0]['xy'][-1]),0,.6) and all(abs(math.hypot((x-cx)/rx,(y-cy)/ry)-1)*min(rx,ry)<t for x,y in q[0]['xy']),tag+' is not the ellipse '+str([(a['n'],round(a['x0']),round(a['y0']),round(a['x1']),round(a['y1'])) for a in q])))(inks(r,tag))
def corner(tag,*pts): return lambda r,o:(lambda xy:ex(all(any(math.dist(p,q)<1.3 for q in xy) for p in pts),f'{tag}: corners missing '+str([p for p in pts if not any(math.dist(p,q)<1.3 for q in xy)])))([p for q in inks(r,tag) for p in q['xy']])
URU="wait 100\nsnap a\n"+U+"snap b\n"+RE+"snap c\n"
sc('shape-ellipse',PICK('ellipse')+"pen d:200,300 d:300,320 d:420,400\n"+URU,both(boxed('a',200,300,420,400),oval('a',310,350,110,50),count(dict(a=1,b=0,c=1))))
sc('shape-circle',PICK('circle')+"pen d:200,300 d:300,360\n"+URU,both(oval('a',250,350,50,50),count(dict(a=1,b=0,c=1))))
sc('shape-circle-up',PICK('circle')+"pen d:300,400 d:200,340\nwait 100\nsnap a\n",oval('a',250,350,50,50))
sc('shape-rect',PICK('rect')+"pen d:420,400 d:200,300\n"+URU,both(boxed('a',200,300,420,400),corner('a',(200,300),(420,300),(420,400),(200,400)),count(dict(a=1,b=0,c=1))))
sc('shape-triangle',PICK('triangle')+"pen d:200,300 d:400,400\n"+URU,both(corner('a',(300,300),(200,400),(400,400)),count(dict(a=1,b=0,c=1))))
sc('shape-line',PICK('line')+"pen d:200,300 d:250,380 d:400,400\n"+URU,both(corner('a',(200,300),(400,400)),count(dict(a=1,b=0,c=1)),lambda r,o:ex(all(abs((x-200)*100-(y-300)*200)<300 for x,y in inks(r,'a')[0]['xy']),'bent')))
sc('shape-arrow',PICK('arrow')+"pen d:200,300 d:400,300\n"+URU,both(corner('a',(200,300),(400,300)),count(dict(a=2,b=0,c=2))))
sc('shape-mouse',PICK('rect')+"mouse d:200,300 d:300,400\n"+URU,both(boxed('a',200,300,300,400),count(dict(a=1,b=0,c=1))))
sc('shape-pressure',PICK('rect')+"pen d:200,300 d:300,400\nwait 100\nsnap a\n",lambda r,o:ex(len({round(p,2) for p in inks(r,'a')[0]['p']})==1 and near(inks(r,'a')[0]['p'][0],.6,.06),'pressure '+str(sorted({round(p,2) for p in inks(r,'a')[0]['p']}))))
sc('shape-tap',PICK('rect')+"pen d:200,300\npen d:200,300 d:201,301\nwait 100\nsnap a\nstate\n",both(count(dict(a=0)),lambda r,o:ex('shape=1' in states(o)[-1],'left the mode')))
sc('shape-two',PICK('rect')+"pen d:200,300 d:300,350\nhit PenDotShape.circle\npen d:350,300 d:400,350\n"+SH+"pen d:200,400 d:260,410 d:320,400\nwait 100\nstate\nsnap a\n"+U+"snap b\n"+U+"snap c\n"+U+"snap d\n",both(count(dict(a=3,b=2,c=1,d=0)),lambda r,o:ex('shape=0' in states(o)[-1] and 'bar=' not in states(o)[-1],'the mode did not end')))
sc('shape-marker',"fire tool.marker\n"+PICK('rect')+"state\npen d:200,300 d:300,350\nwait 100\nsnap a\n",both(boxed('a',200,300,300,350),seq(lambda s:btn(s).split()[0],['Marker'])))
sc('shape-lasso',"fire tool.lasso\nwait 100\n"+PICK('rect')+"state\npen d:200,300 d:300,350\nwait 100\nsnap a\n",both(boxed('a',200,300,300,350),seq(lambda s:btn(s).split()[0],['Pen'])))
sc('shape-ruler',"click Straight\nwait 100\n"+PICK('ellipse')+"pen d:200,300 d:420,400\nwait 100\nsnap a\nclick Straight\nwait 100\nstate\n",both(oval('a',310,350,110,50),lambda r,o:ex('shape=0' in states(o)[-1],'both modes on')))
sc('shape-leave',PICK('rect')+"state\nfire tool.eraser\nwait 100\nstate\n"+SH+"state\nkey Escape\nwait 100\nstate\n",seq(lambda s:('shape=1' in s,'bar=' in s),[(True,True),(False,False),(True,True),(False,False)]))
sc('shape-cancel',PICK('rect')+"pendown d:200,300\npendrag d:300,400\nkey Escape\npendrag d:320,420\npenup d:320,420\nwait 100\nsnap a\n",count(dict(a=0)))
sc('shape-dash',D+PICK('rect')+"pen d:200,300 d:400,400\n"+URU,lambda r,o:noerr(o)+ex(len(inks(r,'a'))>15 and not inks(r,'b') and len(inks(r,'c'))==len(inks(r,'a')),str([len(inks(r,t)) for t in 'abc'])))
sc('shape-dash-arrow',D+PICK('arrow')+"pen d:200,300 d:400,300\n"+URU,lambda r,o:noerr(o)+ex(len(inks(r,'a'))>6 and not inks(r,'b') and len(inks(r,'c'))==len(inks(r,'a')),str([len(inks(r,t)) for t in 'abc'])))
sc('shape-edge',PICK('ellipse')+"state\npen d:700,300 d:860,400\nwait 100\nstate\nsnap a\n",both(count(dict(a=1)),lambda r,o:ex(wd(states(o)[0])==wd(states(o)[-1]),'the view moved')))
sc('shape-pages',FAR+PICK('rect')+"pen d:300,1060 d:400,1240\nwait 100\nsnap a\n"+U+"snap b\n",both(boxed('a',300,1060,400,1240,1,4),count(dict(a=1,b=0))))
sc('shape-split',IN2+PICK('rect')+"view 1\npen d:200,300 d:300,400\nwait 100\nstate\nsnap a\n",both(boxed('a',200,300,300,400),lambda r,o:ex('active=R' in states(o)[-1],'the other half is active')),**two)
sc('shape-canvas',"fire file.new_edgeless\nwait 900\n"+PICK('rect')+"pen w:.25,.47 w:.65,.6\nwait 200\ngrab a\n"+U+"wait 100\ngrab b\n",lambda r,o:noerr(o)+ex(dark(r/'a.png')>300 and dark(r/'b.png')<20,f"ink {dark(r/'a.png')} then {dark(r/'b.png')}"))
sc('shape-narrow',"win 60 60 760 900\nwait 300\nstate\ngrab a\n",lambda r,o:noerr(o)+ex('shape=0' in states(o)[-1] and 'shape=0(hidden)' not in states(o)[-1],'no room for the shape button at 760'))
sc('shape-side',PICK('rect')+"pendown d:200,300\npendrag d:300,400\nkey F6 cs\npendrag d:320,420\npenup d:320,420\nwait 250\nstate\nsnap a\n",both(boxed('a',200,300,320,420),seq(lambda s:(btn(s).split()[0],'shape=0' in s),[('Lasso',True)])))
def drawn(p,n=4):   # what SpeedyNote paints: its own Catmull-Rom pass over the stored points
    out=[p[0]]
    for i in range(len(p)-1):
        a,b,c,d=p[max(0,i-1)],p[i],p[i+1],p[min(len(p)-1,i+2)]
        for t in (k/n for k in range(1,n+1)): out.append(tuple(.5*(2*b[k]+(c[k]-a[k])*t+(2*a[k]-5*b[k]+4*c[k]-d[k])*t*t+(3*b[k]-a[k]-3*c[k]+d[k])*t**3) for k in (0,1)))
    return out
def off(p,a,b): u=max(0,min(1,((p[0]-a[0])*(b[0]-a[0])+(p[1]-a[1])*(b[1]-a[1]))/math.dist(a,b)**2));return math.dist(p,(a[0]+u*(b[0]-a[0]),a[1]+u*(b[1]-a[1])))
def sharp(tag,*ways): return lambda r,o:(lambda q:ex(len(q)==len(ways),f'{len(q)} strokes')+[f'{tag}: painted {m:.2f} off the straight sides' for k in q for m in [min(max(min(off(p,a,b) for a,b in zip(w,w[1:])) for p in drawn(k['xy'])) for w in ways)] if m>.3])(inks(r,tag))
sc('shape-sharp-rect',FIT+PICK('rect')+"pen d:200,300 d:420,400\nwait 100\nsnap a\n",sharp('a',((200,300),(420,300),(420,400),(200,400),(200,300))))
sc('shape-sharp-triangle',FIT+PICK('triangle')+"pen d:200,300 d:400,400\nwait 100\nsnap a\n",sharp('a',((300,300),(400,400),(200,400),(300,300))))
def tip(r,o):   # the arms are 28 screen pixels long, so their ends depend on the zoom
    q=inks(r,'a');h=[k['xy'] for k in q if math.dist(k['xy'][0],(200,300))>5]
    if len(q)!=2 or len(h)!=1: return [f'{len(q)} strokes']
    a,b=h[0][0],h[0][-1];ang=[abs(math.degrees(math.atan2(p[1]-300,400-p[0]))) for p in (a,b)]
    return ex(all(near(g,26,.5) for g in ang) and near(math.dist(a,(400,300)),math.dist(b,(400,300)),.3),f'arms at {ang}')+sharp('a',((200,300),(400,300)),(a,(400,300),b))(r,o)
sc('shape-sharp-arrow',FIT+PICK('arrow')+"pen d:200,300 d:400,300\nwait 100\nsnap a\n",tip)
MANY="gap 8\n"+''.join(f"pen d:{180+(i%12)*30},{640+i//12*30} d:{195+(i%12)*30},{640+i//12*30}\n" for i in range(104))+"gap 60\nwait 200\n"
sc('shape-full',FIT+MANY+PICK('rect')+"pen d:200,300 d:300,400\n"+URU,both(count(dict(a=105,b=104,c=105)),lambda r,o:ex(not any(q['y0']<600 for q in inks(r,'b')),'the wrong stroke went')))
HOVER=O2+tear('QaB',GL)+"wait 300\nptr enter QaA:.5,.4\nptr move QaA:.5,.4\nptr move QaA:.5,.41 200\nshown\n"+ink('QaA')+"ptr move QaA:.4,.4 60\nshown\n"
for k in (0,1): sc(f'pen-cross{k}',HOVER+slide('QaA','QaB',k)+ink('QaB')+"shown\n"+slide('QaB','QaA',1-k)+"snap end\n",shown(*['dot']*7),**two)
sc('pen-bar',HOVER+"ptr move QaA:.4,-.03 60\nshown\nptr move QaA:.4,.1 60\nshown\nborder\nptr move QaA:.4,.2 60\nshown\n",shown('dot','dot','arrow','dot','dot'),**two)
sc('pen-eraser',HOVER+"use QaA\nwait 200\nfire tool.eraser\nwait 200\nptr move QaA:.4,.3 60\nshown\nfire tool.pen\nwait 200\nptr move QaA:.4,.35 60\nshown\n",lambda r,o:(lambda g:ex(g[2]!='dot' and g[3]=='dot',f'pointers {g}'))([l.split()[1] for l in o.split('\n') if l.startswith('  shown ')]),**two)

SY="pencursor 1\npenmouse 1\n"
sc('shape-synth',SY+PICK('rect')+"pen d:200,300 d:300,400\n"+URU,both(boxed('a',200,300,300,400),count(dict(a=1,b=0,c=1))))
# shapes: hold still
def way(f,n=40): return ' '.join('d:%.1f,%.1f'%f(i/n) for i in range(n+1))
wob=lambda i,k=0:2.2*math.sin(17.3*i+k)+1.4*math.sin(41.1*i+k*2)
RING=way(lambda t:(300+(70+wob(t))*math.cos(6.35*t-1.5),350+(70+wob(t,1))*math.sin(6.35*t-1.5)))
BENT=way(lambda t:(200+220*t,300+90*t+wob(t)));WAVE=way(lambda t:(180+400*t,350+45*math.sin(4*math.pi*t)+wob(t)))
def box4(t): s=t*4;k=int(min(s,3.999));u=s-k;return [(200+220*u,300+wob(t)),(420+wob(t),300+120*u),(420-220*u,420+wob(t)),(200+wob(t),420-116*u)][k]
BOX=way(box4,48);last=lambda p:p.split()[-1]
def hold(p,ms=1200,cmd='pen',tail=''): return f"{cmd}draw {p}\nwait {ms}\n{tail}"+{'pen':'penup ','m':'mup '}[cmd]+last(p)+"\nwait 120\n"
sc('hold-circle',hold(RING)+URU,both(oval('a',300,350,70,70,4),count(dict(a=1,b=0,c=1)),lambda r,o:(lambda q:ex(near(q['x1']-q['x0'],q['y1']-q['y0'],1.5),'not round'))(inks(r,'a')[0])))
sc('hold-line',hold(BENT)+URU,both(count(dict(a=1,b=0,c=1)),lambda r,o:(lambda q:ex(max(abs((x-q[0][0])*(q[-1][1]-q[0][1])-(y-q[0][1])*(q[-1][0]-q[0][0]))/math.dist(q[0],q[-1]) for x,y in q)<.8,'not straight'))(inks(r,'a')[0]['xy'])))
def turns(q): d=[b[1]-a[1] for a,b in zip(q,q[1:]) if abs(b[1]-a[1])>.02];return sum(a*b<0 for a,b in zip(d,d[1:]))
sc('hold-wave',hold(WAVE)+URU,both(count(dict(a=1,b=0,c=1)),lambda r,o:(lambda q:ex(turns(q)==4 and near(max(y for _,y in q),395,5) and near(min(y for _,y in q),305,5),f'{turns(q)} turns, {min(y for _,y in q):.0f} to {max(y for _,y in q):.0f}'))(inks(r,'a')[0]['xy'])))
sc('hold-rect',hold(BOX)+URU,both(count(dict(a=1,b=0,c=1)),boxed('a',200,300,420,420,1,4),lambda r,o:(lambda q:ex(all(min(abs(x-q['x0']),abs(x-q['x1']),abs(y-q['y0']),abs(y-q['y1']))<.8 for x,y in q['xy']),'not a level box'))(inks(r,'a')[0])))
sc('hold-pause',f"pendraw {BENT}\nwait 650\npendrag d:470,386\npendrag d:520,380\npenup d:520,380\nwait 100\nsnap a\n",lambda r,o:ex(len(inks(r,'a'))==1 and max(abs((x-200)*90-(y-300)*220)/237.7 for x,y in inks(r,'a')[0]['xy'] if x<418)>1.5,'a short pause changed the ink'))
sc('hold-write',hold(BENT,1200,'pen',"pendrag d:500,300\npendrag d:520,250\n")+"snap a\n",both(count(dict(a=1)),lambda r,o:ex(inks(r,'a')[0]['x1']<424,'ink went on after the change')))
sc('hold-jitter',f"pendraw {RING}\n"+''.join(f"pendrag d:{300+70*math.cos(4.85)+d:.1f},{350+70*math.sin(4.85)-d:.1f}\nwait 90\n" for d in (0,.6,-.5,.7,-.6,.5,0,.6,-.6,.4,-.5,.6,0))+f"penup {last(RING)}\nwait 100\nsnap a\n",oval('a',300,350,70,70,4))
sc('hold-dot',"pen d:200,300 d:300,300\npendown d:400,300\nwait 1300\npenup d:400,300\nwait 100\nsnap a\n"+U+"snap b\n",count(dict(a=2,b=1)))
sc('hold-keep',"pen d:200,200 d:300,210 d:400,200\n"+hold(RING)+"snap a\n"+U+"snap b\n"+U+"snap c\n"+RE+RE+"snap d\n",both(count(dict(a=2,b=1,c=0,d=2)),boxed('b',200,200,400,210)))
sc('hold-off',SH+"hit PenDotHold\nwait 60\n"+SH+hold(RING)+"snap a\n",lambda r,o:noerr(o)+ex(len(inks(r,'a'))==1 and not near(math.dist(inks(r,'a')[0]['xy'][0],inks(r,'a')[0]['xy'][-1]),0,.6),'changed although it is off'))
sc('hold-mouse',hold(RING,1200,'m')+URU,both(oval('a',300,350,70,70,4),count(dict(a=1,b=0,c=1))))
sc('hold-marker',"fire tool.marker\n"+hold(RING)+URU,both(oval('a',300,350,70,70,4),count(dict(a=1,b=0,c=1))))
sc('hold-ruler',"click Straight\nwait 60\n"+hold(BENT)+"snap a\n"+U+"snap b\n",count(dict(a=1,b=0)))
sc('hold-dash',D+hold(RING)+URU,lambda r,o:noerr(o)+ex(len(inks(r,'a'))>12 and not inks(r,'b') and len(inks(r,'c'))==len(inks(r,'a')) and all(abs(math.hypot(x-300,y-350)-70)<4 for q in inks(r,'a') for x,y in q['xy']),str([len(inks(r,t)) for t in 'abc'])))
sc('hold-side',f"pendraw {RING}\nwait 1200\nkey F6 cs\nwait 60\npenup {last(RING)}\nwait 250\nstate\nsnap a\n",both(oval('a',300,350,70,70,4),seq(lambda s:btn(s).split()[0],['Lasso'])))
sc('hold-pages',FAR+hold(way(lambda t:(300+80*math.cos(6.35*t),1080+80*math.sin(6.35*t))))+"snap a\n"+U+"snap b\n",count(dict(a=1,b=0)))
sc('hold-split',IN2+"view 1\n"+hold(RING)+"snap a\n",oval('a',300,350,70,70,4),**two)
sc('hold-lasso',"key F6 cs\npendraw d:290,70 d:490,70 d:490,160 d:290,160 d:290,75\nwait 1300\npenup d:290,75\nwait 250\nstate\nsnap a\n",both(count(dict(a=0)),seq(lambda s:btn(s).split()[0],['Lasso'])))
sc('hold-canvas',"fire file.new_edgeless\nwait 900\npendraw "+' '.join('w:%.4f,%.4f'%(.45+.12*math.cos(6.3*i/40),.53+.05*math.sin(6.3*i/40)) for i in range(41))+"\nwait 1200\npenup w:.57,.53\nwait 100\ngrab a\n"+U+"wait 100\ngrab b\n",lambda r,o:noerr(o)+ex(dark(r/'a.png')>300 and dark(r/'b.png')<20,f"ink {dark(r/'a.png')} then {dark(r/'b.png')}"))
sc('hold-sharp',FIT+hold(BOX)+"snap a\n",lambda r,o:(lambda q:sharp('a',((q['x0'],q['y0']),(q['x1'],q['y0']),(q['x1'],q['y1']),(q['x0'],q['y1']),(q['x0'],q['y0'])))(r,o))(inks(r,'a')[0]))
sc('hold-full',FIT+MANY+hold(RING)+URU,both(count(dict(a=105,b=104,c=105)),lambda r,o:ex(not any(q['y0']<600 for q in inks(r,'b')),'the wrong stroke went')))
sc('hold-synth',SY+hold(RING)+URU,both(oval('a',300,350,70,70,4),count(dict(a=1,b=0,c=1))))
# shapes: the strip gives way
def bar(s): m=re.search(r'bar=(\d+),(\d+),(\d+)x(\d+)',s);return m and tuple(map(int,m.groups()))
sc('shape-bar-drag',O2+SH+"state\npendown t:QaB\npendrag G:900,180\nwait 150\nstate\npenup G:1140,800\nwait 400\nstate\n",lambda r,o:noerr(o)+ex([(bool(bar(s)),'shape=1' in s) for s in states(o)][-3:]==[(True,True),(False,True),(True,True)],str([(bar(s),'shape=1' in s) for s in states(o)])),**two)
sc('shape-bar-gap',O2+SH+"state\n"+SH+IN2[len(O2):]+SH+"state\n",lambda r,o:(lambda a,b:noerr(o)+ex(a and b and b[1]-a[1]==3 and a[2:]==b[2:]==(298,42),f'{a} then {b}'))(*[bar(s) for s in states(o) if 'shape=1' in s]),**two)
# shapes: the page moves under the pen
sc('hold-scroll',f"pendraw {RING}\nwait 450\nwheel -240\nwait 1200\npenup {last(RING)}\nwait 150\nsnap a\n",boxed('a',230,277,369,421,1,4))
sc('hold-scroll-early',f"pendraw {RING}\nwait 100\nwheel -240\nwait 1300\npenup {last(RING)}\nwait 150\nsnap a\n",boxed('a',230,277,369,421,1,4))
sc('shape-scroll',PICK('rect')+"pendown d:200,300\npendrag d:260,360\nwheel -240\npendrag d:300,400\npenup d:300,400\nwait 150\nsnap a\n",boxed('a',200,300,300,400))
sc('shape-steps',PICK('rect')+"pendown d:200,300\npendrag d:260,360\npendrag d:300,400\npenup d:300,400\nwait 150\nsnap a\n",boxed('a',200,300,300,400))
# shapes: after the change, still holding, the pen pulls the shape bigger or smaller
RE_=last(RING);AT=lambda x,y:f'd:{x:.1f},{y:.1f}'
def pull(p,*to,cmd='pen',ms=1200,tail=''):   # hold, then drag in small steps through the points
    q=[tuple(map(float,last(p)[2:].split(',')))]+list(to);m={'pen':'pendrag','m':'mdrag'}[cmd];u={'pen':'penup','m':'mup'}[cmd]
    return f"{cmd}draw {p}\nwait {ms}\ngap 25\n"+''.join(f"{m} {AT(a[0]+(b[0]-a[0])*k/6,a[1]+(b[1]-a[1])*k/6)}\n" for a,b in zip(q,q[1:]) for k in range(1,7))+tail+f"{u} {AT(*q[-1])}\ngap 60\nwait 120\n"
RX,RY=map(float,RE_[2:].split(','));BX,BY=map(float,last(BOX)[2:].split(','));LX,LY=map(float,last(BENT)[2:].split(','))
one=lambda r,t='a':inks(r,t)[0]
def ring(tag,cy,rad,t=5): return lambda r,o:noerr(o)+(lambda q:ex(len(q)==1 and near(q[0]['x1']-q[0]['x0'],2*rad,t) and near(q[0]['y1']-q[0]['y0'],2*rad,t) and near((q[0]['y0']+q[0]['y1'])/2,cy,t),f'{tag}: '+str([[round(k[v]) for v in ('x0','y0','x1','y1')] for k in q])))(inks(r,tag))
sc('pull-grow',pull(RING,(RX,RY-70))+URU,both(ring('a',313,105),count(dict(a=1,b=0,c=1))))
sc('pull-shrink',pull(RING,(RX,RY+70))+URU,both(ring('a',383,35),count(dict(a=1,b=0,c=1))))
sc('pull-back',pull(RING,(RX,RY-70),(RX,RY))+URU,both(ring('a',348,70,3),count(dict(a=1,b=0,c=1))))
sc('pull-shake',FIT+pull(RING,(RX+3,RY-3),(RX-3,RY+3),(RX,RY-4))+URU,both(ring('a',348,70,2),count(dict(a=1,b=0,c=1))))
sc('pull-min',FIT+pull(RING,(RX,RY+300))+URU,both(count(dict(a=1,b=0,c=1)),lambda r,o:(lambda q:ex(near(q['y1'],418,4) and 5<q['y1']-q['y0']<30,str([round(q[v]) for v in ('x0','y0','x1','y1')])))(one(r))))
sc('pull-rect',pull(BOX,(BX-44,BY-24))+URU,both(count(dict(a=1,b=0,c=1)),lambda r,o:(lambda q:ex(near(q['x1'],420,4) and near(q['y1'],420,4) and near((q['x1']-q['x0'])/(q['y1']-q['y0']),220/120,.06) and q['x1']-q['x0']>250,str([round(q[v]) for v in ('x0','y0','x1','y1')])))(one(r))))
sc('pull-rect-sharp',FIT+pull(BOX,(BX-44,BY-24))+"snap a\n",lambda r,o:(lambda q:sharp('a',((q['x0'],q['y0']),(q['x1'],q['y0']),(q['x1'],q['y1']),(q['x0'],q['y1']),(q['x0'],q['y0'])))(r,o))(one(r)))
sc('pull-line',pull(BENT,(LX+60,LY-140))+URU,both(count(dict(a=1,b=0,c=1)),lambda r,o:(lambda q:ex(near(math.dist(q[0],(200,300)),0,5) and near(math.dist(q[-1],(LX+60,LY-140)),0,5) and max(off(p,q[0],q[-1]) for p in q)<.8,f'{q[0]} to {q[-1]}'))(one(r)['xy'])))
sc('pull-level',pull(BENT,(LX+60,302))+"snap a\n",lambda r,o:(lambda q:ex(near(q[0][1],q[-1][1],.3),f'{q[0]} to {q[-1]}'))(one(r)['xy']))
sc('pull-curve',pull(WAVE,(480,250))+URU,both(count(dict(a=1,b=0,c=1)),lambda r,o:(lambda q:ex(near(math.dist(q[0],(180,350)),0,6) and near(math.dist(q[-1],(480,250)),0,6),f'{q[0]} to {q[-1]}'))(one(r)['xy'])))
sc('pull-smooth',pull(RING,(RX,RY-180))+"snap a\n",lambda r,o:(lambda q:ex(max(math.dist(a,b) for a,b in zip(q,q[1:]))<3 and max(abs(math.dist(p,((one(r)['x0']+one(r)['x1'])/2,(one(r)['y0']+one(r)['y1'])/2))-(one(r)['x1']-one(r)['x0'])/2) for p in q)<1,'coarse after growing'))(one(r)['xy']))
sc('pull-esc',f"pendraw {RING}\nwait 1200\npendrag {AT(RX,RY-30)}\npendrag {AT(RX,RY-70)}\nkey Escape\npendrag {AT(RX,RY-90)}\npenup {AT(RX,RY-90)}\nwait 120\n"+URU,both(ring('a',348,70,3),count(dict(a=1,b=0,c=1))))
sc('pull-scroll',f"pendraw {RING}\nwait 1200\npendrag {AT(RX,RY-30)}\npendrag {AT(RX,RY-70)}\nwheel -240\nwait 100\npendrag {AT(RX,RY-90)}\npenup {AT(RX,RY-90)}\nwait 120\n"+URU,both(ring('a',348,70,3),count(dict(a=1,b=0,c=1))))
sc('pull-leave',f"pendraw {RING}\nwait 1200\npendrag {AT(RX,RY-30)}\npendrag {AT(RX,RY-70)}\nmin\nwait 200\nactivate\nmax\nwait 300\npenup {AT(RX,RY-70)}\nwait 200\nsnap a\n",count(dict(a=1)))
sc('pull-side',f"pendraw {RING}\nwait 1200\npendrag {AT(RX,RY-30)}\npendrag {AT(RX,RY-70)}\nkey F6 cs\nwait 60\npenup {AT(RX,RY-70)}\nwait 250\nstate\nsnap a\n",both(count(dict(a=1)),seq(lambda s:btn(s).split()[0],['Lasso'])))
sc('pull-mouse',pull(RING,(RX,RY-70),cmd='m')+URU,both(ring('a',313,105),count(dict(a=1,b=0,c=1))))
sc('pull-synth',SY+pull(RING,(RX,RY-70))+URU,both(ring('a',313,105),count(dict(a=1,b=0,c=1))))
sc('pull-dash',D+pull(RING,(RX,RY-70))+URU,lambda r,o:noerr(o)+ex(len(inks(r,'a'))>18 and not inks(r,'b') and len(inks(r,'c'))==len(inks(r,'a')) and near(max(q['x1'] for q in inks(r,'a'))-min(q['x0'] for q in inks(r,'a')),210,7),str([len(inks(r,t)) for t in 'abc'])))
sc('pull-full',FIT+MANY+pull(RING,(RX,RY-70))+URU,both(count(dict(a=105,b=104,c=105)),lambda r,o:ex(not any(q['y0']<600 for q in inks(r,'b')),'the wrong stroke went')))
sc('pull-split',IN2+"view 1\n"+pull(RING,(RX,RY-70))+"snap a\n",ring('a',313,105),**two)
sc('pull-off',FIT+pull(RING,(RX,RY-70),(RX,-60))+URU,lambda r,o:noerr(o)+ex(len(inks(r,'a'))==1 and not inks(r,'b') and len(inks(r,'c'))==1,str([len(inks(r,t)) for t in 'abc'])))
sc('pull-next',pull(RING,(RX,RY-70))+"pen d:450,370 d:500,375 d:560,370\nwait 100\nsnap a\n"+U+"snap b\n",both(count(dict(a=2,b=1)),ring('b',313,105)))
sc('pull-look',f"pendraw {RING}\nwait 1200\npendrag {AT(RX,RY-30)}\npendrag {AT(RX,RY-70)}\nwait 80\ngrab a\npenup {AT(RX,RY-70)}\nwait 120\ngrab b\n",lambda r,o:noerr(o)+ex(abs(dark(r/'a.png')-dark(r/'b.png'))<.12*dark(r/'b.png'),f"ink {dark(r/'a.png')} while pulling, {dark(r/'b.png')} after"))
sc('pull-lift',f"pendraw {RING}\nwait 1200\npenup {AT(RX+6,RY-7)}\nwait 120\n"+URU,both(ring('a',348,70,2),count(dict(a=1,b=0,c=1))))
def same(r,o):   # while pulling and after lifting: the same picture inside the shape, and as much ink on its line
    from PIL import Image,ImageChops,ImageStat
    a,b=[Image.open(r/f'{n}.png').convert('RGB') for n in 'ab'];d=ImageChops.difference(a,b).convert('L')
    x0,y0,x1,y1=d.point(lambda v:255*(v>10)).getbbox() or (0,0,99,99);w,h=(x1-x0)*.16,(y1-y0)*.16
    n=sum(d.crop((int(x0+w),int(y0+h),int(x1-w),int(y1-h))).histogram()[40:]);p,q=[255-ImageStat.Stat(i.crop((x0,y0,x1,y1)).convert('L')).mean[0] for i in (a,b)]
    return noerr(o)+ex(n<9,f'{n} pixels inside the shape change on lifting')+ex(abs(p-q)<.04*q+.05,f'ink {p:.2f} while pulling, {q:.2f} after')
PULLED=lambda p,x,y:f"pendraw {p}\nwait 1200\npendrag {AT(x,y+30)}\npendrag {AT(x,y)}\nwait 80\ngrab a\npenup {AT(x,y)}\nwait 200\ngrab b\n"
CROSS="pen d:180,330 d:420,372\npen d:240,440 d:360,260\n"
sc('pull-same',FIT+CROSS+PULLED(RING,RX,RY-90),same)
sc('pull-same-marker',FIT+"fire tool.marker\n"+CROSS+PULLED(RING,RX,RY-90),same)
sc('pull-same-dash',FIT+CROSS+D+PULLED(RING,RX,RY-90),same)
sc('pull-same-dark',"scheme dark\n"+FIT+CROSS+PULLED(BOX,BX-60,BY-60),same,dark=True)

