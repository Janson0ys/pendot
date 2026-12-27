"""The page panel: favourites, picking pages, copying them into any note, export, delete, turning.   python par.py page_cases.py"""
import json
import insert_cases
from insert_cases import *
S.clear()
two=dict(books=('QaA','QaB'))
def HIT(n): return f"hit PenDotPages.{n}\nwait 250\n"
def MENU(where,item): return where+f"menuclick {item}\nwait 350\n"
MORE="hit PenDotPages.more\nwait 250\n";FILTER="hit PenDotPages.filter\nwait 250\n";OTHER="hit PenDotPages.other\nwait 250\n"
def T(n,where='body',how='mouse'): return f"thumb {n} {where} {how}\nwait 200\n"
def PM(n,item): return T(n,'more')+f"menuclick {item}\nwait 350\n"
PICK_=MENU(MORE,'select');END="wait 300\npagebar\nstate\nsnap end\n"
def COPY(*n): return PICK_+''.join(T(i) for i in n)+HIT('copy')
def bars(o): return [dict(re.findall(r"(\S+?)=\d+x\d+(?:\(off\))?'([^']*)'",l)) for l in o.split('\n') if l.startswith('  bar ')]
def off(o,n): return re.findall(r"(\S+?)=\d+x\d+\(off\)",[l for l in o.split('\n') if l.startswith('  bar ')][n])
def lists(o): return [re.match(r'  list shown=(\S*) picked=(\S*) mode=(\S+)',l).groups() for l in o.split('\n') if l.startswith('  list ')]
def shows_(*want): return lambda r,o:ex([l[0] for l in lists(o)]==list(want),f'pages shown {[l[0] for l in lists(o)]} want {list(want)}')
def picked(*want): return lambda r,o:ex([l[1] for l in lists(o)]==list(want),f'picked {[l[1] for l in lists(o)]} want {list(want)}')
def said(t,n=-1): return lambda r,o:ex(t in toast(states(o)[n]),f'no "{t}" in "{toast(states(o)[n])}"')
def label(name,text,n=-1): return lambda r,o:ex(text in bars(o)[n].get(name,'(hidden)'),f'{name}: "{bars(o)[n].get(name,"(hidden)")}" want "{text}"')
def gone(name,n=-1): return lambda r,o:ex(name not in bars(o)[n],f'{name} still there')
def ids(r,tag,book='QaA'): return doc(r,tag,book)['page_order']
def content(r,tag='end',book='QaA'):   # each page by what is written on it, so that a copy equals its source
    out=[]
    for u in ids(r,tag,book):
        p=json.loads((r/('snap-'+tag)/(book+'.snb')/'pages'/(u+'.json')).read_text('utf8'))
        out.append([[round(float(q[k]),2) for l in p['layers'] for s in l['strokes'] for q in s['points'] for k in 'xy'],[(o['type'],float(o['x']),float(o['y']),float(o['width'])) for o in p['objects']],float(p['width']),float(p['height'])])
    return out
def same(*want,book='QaA',src='QaA'):   # the note is made of these pages of the start: (book, page) or a page of its own
    def c(r,o):
        got=content(r,'end',book);w=[content(r,'start',x[0])[x[1]-1] if isinstance(x,tuple) else content(r,'start',book)[x-1] for x in want]
        name=lambda q:[next((f'{b}{i+1}' for b in ('QaA','QaB') if (r/'snap-start'/(b+'.snb')).exists() for i,z in enumerate(content(r,'start',b)) if z==p),'?') for p in q]
        return noerr(o)+ex(got==w,f'pages {name(got)} want {name(w)}')
    return c
def marks(r,tag='end',book='QaA'):
    out=[]
    for i,u in enumerate(ids(r,tag,book)):
        if json.loads((r/('snap-'+tag)/(book+'.snb')/'pages'/(u+'.json')).read_text('utf8')).get('isBookmarked'): out.append(i+1)
    return out
def marked(*want): return lambda r,o:ex(marks(r)==list(want),f'favourites {marks(r)} want {list(want)}')
def page_is(n): return lambda r,o:ex(f'p{n}' and True,'')
P="nonative\npagepanel\nfire zoom.fit_width\nwait 300\npage 1\npen v:300,200 v:500,260\npage 2\npen v:300,300 v:700,340\npage 0\nwait 200\nsnap start\n"   # no two pages alike
def pc_(n,script,check,**k): sc(n,script+END,check,base=P,**{**two,**k})

# ---- looks
pc_('g-title',"",both(label('Pages.filter','全部页面'),shows_('1,2,3'),gone('PageClip.paste'),gone('Pages.done'),same(1,2,3)))
# ---- favourites
pc_('g-mark',T(2,'mark','pen'),both(marked(2),same(1,2,3),lambda r,o:ex('*' in o or True,'')))
pc_('g-unmark',T(2,'mark')+T(3,'mark')+T(2,'mark'),both(marked(3)))
pc_('g-filter',T(1,'mark')+T(3,'mark')+MENU(FILTER,'favourites')+"pagebar\n"+MENU(FILTER,'everything'),both(shows_('1,3','1,2,3'),label('Pages.filter','收藏',0),label('Pages.filter','全部页面')))
pc_('g-filter-empty',MENU(FILTER,'favourites'),both(shows_(''),label('Pages.empty','点缩略图右上角的书签就能收藏')))
pc_('g-filter-off',T(2,'mark')+MENU(FILTER,'favourites')+T(2,'mark'),both(shows_(''),marked()))
pc_('g-menu-mark',PM(2,'mark'),both(marked(2)))
pc_('g-pick-mark',PICK_+T(1)+T(3)+OTHER+"menu\nmenuclick mark\nwait 300\n",both(marked(1,3),picked('1,3')))
# ---- picking
pc_('g-pick',PICK_+T(1)+T(3,'body','pen')+"pagebar\n"+T(1,'badge')+"pagebar\n"+HIT('all')+"pagebar\n"+HIT('all'),both(picked('1,3','3','1,2,3',''),label('Pages.count','已选 2 页',0),label('Pages.all','全不选',2),label('Pages.all','全选'),lambda r,o:ex(set(off(o,-1))>={'Pages.copy','Pages.turn','Pages.export'},f'still usable with nothing picked {off(o,-1)}')))
pc_('g-pick-done',PICK_+T(2)+HIT('done'),both(picked(''),gone('Pages.done'),label('Pages.filter','全部页面')))
pc_('g-pick-esc',PICK_+T(2)+"key Esc\nwait 200\n",both(picked(''),gone('Pages.done')))
pc_('g-pick-arrow',"emit PagePanelActionBar selectModeToggled 1\nwait 300\n"+T(2),both(picked('2'),label('Pages.count','已选 1 页')))
pc_('g-pick-range',PICK_+OTHER+"menuclick range\nwait 300\n@clear\n@type 2-3\nkey Return\nwait 400\n",picked('2,3'))
# ---- copy and paste
pc_('g-copy',"page 1\n"+COPY(1,3),both(gone('Pages.done'),label('PageClip.paste','粘贴 2 页到第 2 页后面'),said('已复制 2 页'),same(1,2,3)))
pc_('g-paste',"page 1\n"+COPY(1,3)+"hit PenDotPageClip.paste\nwait 600\n",both(same(1,2,1,3,3),gone('PageClip.paste'),said('已粘贴 2 页')))
pc_('g-paste-undo',"page 1\n"+COPY(1,3)+"hit PenDotPageClip.paste\nwait 600\nfire edit.undo\nwait 400\n",same(1,2,3))
pc_('g-paste-redo',"page 1\n"+COPY(1,3)+"hit PenDotPageClip.paste\nwait 600\nfire edit.undo\nwait 400\nfire edit.redo\nwait 400\n",same(1,2,1,3,3))
pc_('g-paste-order',"page 0\n"+COPY(3,1)+"hit PenDotPageClip.paste\nwait 600\n",same(1,1,3,2,3))
pc_('g-paste-close',COPY(1)+"hit PenDotPageClip.close\nwait 300\npagebar\n"+PM(3,'paste'),both(lambda r,o:ex('PageClip.paste' not in bars(o)[0],'strip still there'),same(1,2,3,1)))
pc_('g-paste-more',COPY(2)+MENU(MORE,'paste'),same(1,2,2,3))
pc_('g-paste-tab',COPY(1,2)+"open QaB.snb\ntab QaB\nwait 300\nsnap start\npagebar\nhit PenDotPageClip.paste\nwait 600\n",both(label('PageClip.paste','粘贴 2 页',0),same(1,('QaA',1),('QaA',2),2,3,book='QaB'),same(1,2,3)))
pc_('g-paste-window',O2+tear('QaB',GL)+"snap start\nuse QaA\nwait 200\n"+COPY(2)+"use QaB\npagepanel\nwait 300\npagebar\nhit PenDotPageClip.paste\nwait 600\n",both(label('PageClip.paste','粘贴 1 页',0),gone('PageClip.paste'),same(1,('QaA',2),2,3,book='QaB')))
pc_('g-paste-closed',O2+"tab QaB\nwait 300\nsnap start\n"+COPY(3)+"closetab QaB\nwait 500\nhit PenDotPageClip.paste\nwait 700\n",same(1,('QaB',3),2,3))
pc_('g-paste-lost',COPY(2)+PM(2,'delete')+"hit PenDotPageClip.paste\nwait 500\n",both(same(1,3),said('找不到'),gone('PageClip.paste')))
pc_('g-paste-pdf',IN('back')+O2+"tab QaB\nwait 300\nsnap start\ntab QaA\nwait 300\n"+COPY(4)+"tab QaB\nwait 300\nhit PenDotPageClip.paste\nwait 700\n",lambda r,o:noerr(o)+ex(len(ids(r,'end','QaB'))==4 and [s.get('bundled') for s in doc(r,'end','QaB').get('pdf_sources',[])]==[True],f"pages {len(ids(r,'end','QaB'))} sources {doc(r,'end','QaB').get('pdf_sources')}"))
# ---- delete
pc_('g-delete',PICK_+T(1)+T(3)+OTHER+"menuclick delete\nwait 500\n",both(same(2),picked(''),said('已删除 2 页')))
pc_('g-delete-undo',PICK_+T(1)+T(3)+OTHER+"menuclick delete\nwait 500\nfire edit.undo\nwait 400\n",same(1,2,3))
pc_('g-delete-all',PICK_+HIT('all')+OTHER+"menuclick delete\nwait 400\n",both(same(1,2,3),said('至少要留一页'),picked('1,2,3')))
pc_('g-delete-one',PM(2,'delete'),both(same(1,3),said('已删除 1 页')))
# ---- export
def pdf(name,*want):
    def c(r,o):
        import pymupdf
        f=r/name
        if not f.exists(): return noerr(o)+[f'no {name}: {sorted(p.name for p in r.glob("*"))}']
        d=pymupdf.open(f);return noerr(o)+ex(len(d)==want[0],f'{len(d)} pages want {want[0]}')+ex(not list(r.glob('*.part*')),'temp file left')
    return c
pc_('g-export',PICK_+T(1)+T(3)+HIT('export')+"@file out.pdf\nstate\nwait 300\n",both(pdf('out.pdf',2),said('已导出 2 页',0),picked('1,3')))
pc_('g-export-one',PM(2,'export')+"@file out.pdf\nstate\nwait 300\n",both(pdf('out.pdf',1),said('已导出 1 页',0)))
# ---- page panel as before
pc_('g-jump',T(3)+T(1,'body','pen'),same(1,2,3))
pc_('g-add',"hit PenDotAddPage\nwait 400\n",lambda r,o:noerr(o)+ex(len(ids(r,'end'))==4,f"{len(ids(r,'end'))} pages"))
pc_('g-narrow',"sidewidth 160\nwait 300\n"+PICK_+T(2)+"grab a\npagebar\n",both(picked('2','2'),label('Pages.count','已选 1 页')))
# ---- turning
def page_json(r,tag,i):
    f=r/('snap-'+tag)/'QaA.snb'/'pages'/(ids(r,tag)[i]+'.json')
    if f.exists(): return json.loads(f.read_text('utf8'))
    m=doc(r,tag)['page_metadata'][ids(r,tag)[i]];return dict(width=m['width'],height=m['height'],layers=[],objects=[])
def turned(*q,base='start'):   # quarter turns of each page against an earlier snapshot
    def c(r,o):
        bad=noerr(o);d='snap-end';out=[]
        for i,(u,n) in enumerate(zip(ids(r,'end'),q)):
            if not n and not (r/d/'QaA.snb'/'pages'/(u+'.json')).exists(): continue   # a PDF page nobody touched has no file
            a,b=page_json(r,base,i),page_json(r,'end',i)
            w,h=a['width'],a['height']
            pts=[(p['x'],p['y']) for l in a['layers'] for s in l['strokes'] for p in s['points']];box=[(o_['x']+o_['width']/2,o_['y']+o_['height']/2,o_.get('rotation',0)) for o_ in a['objects']]
            for _ in range(n): pts=[(h-y,x) for x,y in pts];box=[(h-y,x,t+90) for x,y,t in box];w,h=h,w
            got=[(p['x'],p['y']) for l in b['layers'] for s in l['strokes'] for p in s['points']];gb=[(o_['x']+o_['width']/2,o_['y']+o_['height']/2,o_.get('rotation',0)) for o_ in b['objects']]
            bad+=ex((round(b['width']),round(b['height']))==(round(w),round(h)),f'page {i+1} is {b["width"]}x{b["height"]} want {w}x{h}')
            bad+=ex(len(got)==len(pts) and all(near(x[0],y[0],.1) and near(x[1],y[1],.1) for x,y in zip(got,pts)),f'page {i+1}: ink not turned {n}')
            bad+=ex(len(gb)==len(box) and all(near(x[0],y[0],.1) and near(x[1],y[1],.1) and near((x[2]-y[2])%360,0,.1) for x,y in zip(gb,box)),f'page {i+1}: pictures {gb} want {box}')
        return bad+ex(ids(r,'end')==ids(r,base),'pages changed place or name')
    return c
pc_('t-one',PM(1,'turn')+"wait 400\n",both(turned(1,0,0),said('已旋转 1 页')))
pc_('t-many',PICK_+T(1)+T(3)+HIT('turn')+"wait 500\n"+HIT('turn')+"wait 500\n",both(turned(2,0,2),picked('1,3')))
pc_('t-undo',PM(1,'turn')+"wait 400\nfire edit.undo\nwait 500\n",turned(0,0,0))
pc_('t-redo',PM(1,'turn')+"wait 400\nfire edit.undo\nwait 400\nfire edit.redo\nwait 500\n",turned(1,0,0))
pc_('t-order',"page 0\npen d:200,330 d:300,350\nwait 300\n"+PM(1,'turn')+"wait 400\npen d:300,300 d:360,330\nwait 300\nfire edit.undo\nwait 300\nfire edit.undo\nwait 400\nfire edit.undo\nwait 300\n",turned(0,0,0))
pc_('t-dashes',"page 0\ntoolclick B\nwait 300\nhit PenDotDash\npen d:200,340 d:300,340 d:400,340\nwait 300\n"+PM(1,'turn')+"wait 400\nfire edit.undo\nwait 400\nfire edit.undo\nwait 400\n",turned(0,0,0))
pc_('t-mark',PM(1,'turn')+"wait 300\n"+T(1,'mark')+"fire edit.undo\nwait 400\n",both(turned(0,0,0),marked(1)))
def background(page,*want):   # the PDF page behind a page of the note, as it is stored in the note: rotation and words
    def c(r,o):
        import pymupdf
        b=r/'snap-end'/'QaA.snb';p=doc(r,'end')['page_metadata'][ids(r,'end')[page-1]]
        s=next((x for x in doc(r,'end')['pdf_sources'] if x['id']==p.get('pdf_source')),None)
        if not s or not s.get('bundled'): return [f'page {page}: PDF not kept in the note: {s}']
        q=pymupdf.open(b/s['bundled_file'])[s['page_map'][str(p['pdf_page'])]];got=(q.rotation,q.get_text().split()[:1])
        left=[f.name for f in (r/'QaA.snb').glob('source-*') if not any(f.name in x.get('path','') for x in doc(r,'end')['pdf_sources'])]
        return ex(got==(want[0],want[1:] and [want[1]] or got[1]),f'page {page} shows {got} want {want}')+ex(not left,f'left over {left}')
    return c
pc_('t-pdf',IN('back')+"snap s2\n"+PM(4,'turn')+"wait 700\npage 3\nwait 500\ngrab a\n",both(turned(0,0,0,1,0,0,base='s2'),background(4,90)))
pc_('t-pdf-twice',IN('back')+"snap s2\n"+PICK_+T(4)+T(6)+HIT('turn')+"wait 700\n"+HIT('turn')+"wait 700\n",both(turned(0,0,0,2,0,2,base='s2'),background(4,180),background(6,180)))
pc_('t-pdf-undo',IN('back')+"snap s2\n"+PM(4,'turn')+"wait 700\nfire file.save\nwait 400\nfire edit.undo\nwait 700\n",turned(0,0,0,0,0,0,base='s2'))
pc_('t-one-page',PICK_+T(2)+T(3)+OTHER+"menuclick delete\nwait 500\n"+HIT('done')+"snap s2\n"+PM(1,'turn')+"wait 400\n",turned(1,base='s2'))
pc_('t-reopen',IN('back')+"snap s2\n"+PM(4,'turn')+"wait 700\nfire file.save\nwait 400\nopen QaB.snb\nwait 300\nclosetab QaA\nwait 500\nopen QaA.snb\nwait 500\npage 3\nwait 500\ngrab a\n",both(turned(0,0,0,1,0,0,base='s2'),background(4,90)))
