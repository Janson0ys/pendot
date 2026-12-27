"""Adding a page under the thumbnails, and putting a PDF into the open note.   python par.py insert_cases.py"""
import json,re
import cases
from cases import *
S.clear()
B="nonative\npagepanel\nfire zoom.fit_width\nwait 300\nsnap start\n"
BAR="emit PagePanelActionBar addPdfPagesClicked\nwait 300\n";PICK="@file handout.pdf\n"
def GO(where): return f"hit PenDotInsertPdf.{where}\nwait 900\n"
def IN(where,file='handout.pdf'): return BAR+f"@file {file}\n"+GO(where)
def wide(r,o):   # as wide as the thumbnails: one column, or both
    return sum((ex(abs(t["button"][0]+t["button"][2]/2-(t["list"][0]+t["list"][2]/2))<14 and t["button"][2]<=t["list"][2]-20,f"not in line {t}") for t in th(o)),[])
END="wait 200\nstate\nthumbs\nnative\nsnap end\n"
def doc(r,tag,book='QaA'): return json.loads((r/('snap-'+tag)/(book+'.snb')/'document.json').read_text('utf8'))
def order(r,tag='end',book='QaA'):
    """Pages by what they are: 1,2,3 the note's own, P1.. pages of a PDF, - a new blank one."""
    own={x:str(i+1) for i,x in enumerate(doc(r,'start',book)['page_order'])};d=doc(r,tag,book)
    out=[own.get(x) or ('P%d'%(d['page_metadata'][x]['pdf_page']+1) if 'pdf_page' in d['page_metadata'].get(x,{}) else '-') for x in d['page_order']]
    return ' '.join(out)
def pdfs(r,tag='end',book='QaA'): return sorted(p.name for p in (r/('snap-'+tag)/(book+'.snb')).glob('*.pdf'))
def ink_kept(r,tag='end',book='QaA'):   # every page of the note still has its two strokes
    a={p['uuid']:len(p['ink']) for p in pages(r,'start',book) if 'uuid' in p};b={p['uuid']:len(p['ink']) for p in pages(r,tag,book) if 'uuid' in p}
    return ex(all(b.get(u)==n for u,n in a.items()),f'handwriting lost: {a} -> {b}')
def is_(want,tag='end',book='QaA',copies=None):
    def c(r,o):
        got=order(r,tag,book);bad=noerr(o)+ex(got==want,f'{tag}: {got} want {want}')+ink_kept(r,tag,book)
        if copies is not None: bad+=ex(len(pdfs(r,tag,book))==copies,f'pdf files in the note: {pdfs(r,tag,book)}')
        return bad
    return c
def said(t,n=None): return lambda r,o:ex(any(t in toast(s) for s in (states(o) if n is None else [states(o)[n]])),f'no "{t}" in {[toast(s) for s in states(o)]}')
def box(o): return [l.strip()[4:] for l in o.split('\n') if l.startswith('  box ')]
def shows(*ts): return lambda r,o:[f'box lacks "{t}": {box(o)}' for t in ts if not any(t in b for b in box(o))]
def tabs(o,n=-1): return re.search(r'tabs\[([^\]]*)\]',states(o)[n]).group(1).split('|')
def one_tab(r,o): return ex(all(len(tabs(o,i))==1 for i in range(len(states(o)))),f'a new tab opened: {tabs(o)}')
def quiet(r,o): return ex('native dialogs 0' in o,'a hidden dialog was left behind')
def th(o): return [dict(rows=int(m[1]),now=int(m[2]),end=int(m[3]),list=[*map(int,m[4].split(','))],panel=[*map(int,m[5].split(','))],at=int(m[6]),max=int(m[7]),button=m[8] if m[8] in('none','hidden') else [*map(int,m[8].split(','))])
    for m in re.finditer(r'thumbs rows=(\d+) now=(-?\d+) end=(-?\d+) list=(\S+) panel=(\S+) scroll=(\d+)/(\d+) button=(\S+)',o)]
def under(t):   # the button is whole, inside the panel and below the last thumbnail
    b,p=t['button'],t['panel']
    if isinstance(b,str): return ['button '+b]
    return ex(b[0]>=p[0] and b[0]+b[2]<=p[0]+p[2] and b[1]>=p[1] and b[1]+b[3]<=p[1]+p[3],f'outside the panel {b} in {p}')+ex(b[3]>=36,f'too low {b}')+ex(abs(b[1]-t['end']-5)<=4 or p[1]+p[3]-b[1]-b[3]<=14,f'neither under the last page nor at the bottom: {b}, thumbnails end at {t["end"]}')+ex(t['at']<t['max'] or b[1]>t['end'],f'covers the last thumbnail: button {b}, thumbnails end at {t["end"]}')
def allunder(r,o): return sum((under(t) for t in th(o)),[]) or ex(bool(th(o)),'nothing measured')
OWN=lambda n:' '.join(['1 2 3']+['-']*n)
# add a page
ADD="onbutton PenDotAddPage {} {}\nwait 500\n"
sc('add-one',"thumbs\ngrab a\n"+ADD.format('mouse',1)+"grab b\n"+END,both(is_(OWN(1)),allunder,lambda r,o:ex(th(o)[-1]['rows']==4 and th(o)[-1]['now']==0,f'{th(o)[-1]}')),base=B)
sc('add-pen',ADD.format('pen',1)+END,both(is_(OWN(1)),allunder),base=B)
sc('add-many',ADD.format('mouse',9)+"grab a\nthumbs\npage 11\nwait 400\ngrab b\n"+END,both(is_(OWN(9)),allunder,lambda r,o:ex(th(o)[0]['at']==th(o)[0]['max']>0,f'list not at its end {th(o)[0]}')),base=B)
sc('add-dark',"thumbs\n"+ADD.format('mouse',1)+"grab a\n"+END,both(is_(OWN(1)),allunder),base="scheme dark\n"+B,dark=True)
sc('add-stay',"page 1\nwait 300\nstate\n"+ADD.format('mouse',2)+END,both(is_(OWN(2)),lambda r,o:ex(re.search('pan=(\\S+)',states(o)[0]).group(1)==re.search('pan=(\\S+)',states(o)[-1]).group(1),'the sheet moved')),base=B)
sc('add-select',"thumbs\nemit PagePanelActionBar selectModeToggled 1\nwait 200\nthumbs\nemit PagePanelActionBar selectModeToggled 0\nwait 200\nthumbs\n",lambda r,o:ex([isinstance(t["button"],str) for t in th(o)]==[False,True,False],f"{[t['button'] for t in th(o)]}"),base=B)
sc('add-small',"win 40 40 1100 560\nwait 500\nthumbs\ngrab a\n"+ADD.format('mouse',1)+END,both(is_(OWN(1)),allunder),base=B)
sc('add-tab',"open QaB.snb\nwait 900\nthumbs\n"+ADD.format('mouse',1)+"tab QaA\nwait 500\nthumbs\n"+END,both(is_('1 2 3'),lambda r,o:ex([t['rows'] for t in th(o)][:2]==[4,3] or [t['rows'] for t in th(o)][:2]==[3,3],f"{[t['rows'] for t in th(o)]}"),allunder),base=B,**two)
sc('add-canvas',"fire file.new_edgeless\nwait 900\nthumbs\nstate\n",lambda r,o:ex(not th(o) or isinstance(th(o)[-1]['button'],str),f'button on a canvas {th(o)}'),base=B)
# where the PDF goes
sc('pdf-after',"page 1\n"+BAR+PICK+"insertbox\ngrab a\n"+GO('after')+"grab b\n"+END,both(is_('1 2 P1 P2 P3 3',copies=1),shows('handout.pdf','第 2 页后面'),said('已插入 3 页',-1),quiet,one_tab),base=B)
sc('pdf-front',"page 1\n"+IN('front')+END,both(is_('P1 P2 P3 1 2 3',copies=1),quiet,lambda r,o:ex(th(o)[-1]['now']==0,f"now at {th(o)[-1]['now']}")),base=B)
sc('pdf-back',"page 0\n"+IN('back')+END,both(is_('1 2 3 P1 P2 P3',copies=1),quiet,lambda r,o:ex(th(o)[-1]['now']==3,f"now at {th(o)[-1]['now']}")),base=B)
sc('pdf-enter',"page 0\n"+BAR+PICK+"key Enter\nwait 900\n"+END,both(is_('1 P1 P2 P3 2 3'),quiet),base=B)
sc('pdf-last',"page 2\n"+BAR+PICK+"insertbox\ngrab a\n"+GO('after')+END,both(is_('1 2 3 P1 P2 P3'),shows('第 3 页后面'),lambda r,o:ex('back=' not in box(o)[0],'two ways to say the same: '+box(o)[0])),base=B)
sc('pdf-pen',"page 0\n"+BAR+PICK+"onbutton PenDotInsertPdf.back pen\nwait 900\n"+END,both(is_('1 2 3 P1 P2 P3',copies=1),quiet),base=B)
sc('pdf-dark',"page 1\n"+BAR+PICK+"grab a\n"+GO('after')+END,is_('1 2 P1 P2 P3 3'),base="scheme dark\n"+B,dark=True)
# cancel: nothing changes, nothing is left in the note
sc('pdf-cancel',BAR+PICK+GO('cancel')+END,both(is_('1 2 3',copies=0),quiet,one_tab),base=B)
sc('pdf-esc',BAR+PICK+"key Escape\nwait 500\n"+END,both(is_('1 2 3',copies=0),quiet),base=B)
sc('pdf-nofile',BAR+"dialog Cancel\nwait 400\n"+END,both(lambda r,o:ex(order(r)=='1 2 3','changed'),quiet),base=B)
# which pages
def T(t): return f"focusname PenDotInsertPdf.pages\n@clear\n@type {t}\n"
sc('pdf-range',"page 0\n"+BAR+PICK+T('2-3')+GO('after')+END,both(is_('1 P2 P3 2 3'),said('已插入 2 页',-1)),base=B)
sc('pdf-range-zh',"page 0\n"+BAR+PICK+T('3，1')+GO('front')+END,is_('P1 P3 1 2 3'),base=B)
sc('pdf-range-bad',"page 0\n"+BAR+PICK+T('15')+GO('after')+"insertbox\ngrab a\n"+T('2x')+GO('back')+"insertbox\n"+T('2')+GO('after')+END,both(is_('1 P2 2 3',copies=1),shows('没有第 15 页','3-7, 12')),base=B)
# undo
sc('pdf-undo',"page 1\n"+IN('front')+"snap in\nkey Z c\nwait 500\nsnap out\nkey Y c\nwait 500\n"+END,both(is_('P1 P2 P3 1 2 3','in'),is_('1 2 3','out'),is_('P1 P2 P3 1 2 3')),base=B)
sc('pdf-undo-ink',"page 0\npen d:400,300 d:450,320\nwait 200\n"+IN('back')+"key Z c\nwait 500\nsnap out\nkey Z c\nwait 300\n"+END,both(is_('1 2 3'),lambda r,o:ex(len(pages(r,'out')[0]['ink'])==3 and len(pages(r,'end')[0]['ink'])==2,'strokes')),base=B)
# the note's own pages survive any number of undos
UN="key Z c\nwait 400\nkey Z c\nwait 400\n"
sc('undo-insert',"page 2\n"+IN('after')+"page 0\nfire document.insert_page\nwait 400\n"+UN+END,both(is_('1 - 2 3 P1 P2 P3'),said('不能再撤销')),base=B)
sc('undo-key4',"page 2\n"+IN('after')+"page 0\nkey F8 cs\nwait 400\n"+UN+END,is_('1 - 2 3 P1 P2 P3'),base=B)
sc('undo-bar',"page 0\n"+IN('front')+"page 0\nemit PagePanelActionBar insertPageClicked\nwait 400\n"+UN+END,is_('P1 - P2 P3 1 2 3'),base=B)
sc('undo-move',"page 2\n"+IN('after')+"movepage 5 0\nwait 400\n"+UN+END,is_('P3 1 2 3 P1 P2'),base=B)
sc('undo-append',"page 0\n"+IN('after')+ADD.format('mouse',1)+"key Z c\nwait 400\n"+END,is_('1 2 3 -'),base=B)
sc('undo-plain',"page 1\npen d:400,300 d:450,320\nwait 200\npage 1\nfire document.insert_page\nwait 400\nkey Z c\nwait 300\n"+END,is_('1 2 - 3'),base=B)
# every way in asks the same question
sc('way-menu',"page 0\nemit NavigationBar addClicked\nwait 400\n@entries\ngrab a\n@choose 插入 PDF…\nwait 300\n"+PICK+"insertbox\n"+GO('after')+END,both(is_('1 P1 P2 P3 2 3'),one_tab,lambda r,o:ex('插入 PDF…' in o.split('entries ')[1].split('\n')[0],'menu')),base=B)
sc('way-ctrlo',"page 0\nfire file.open_pdf\nwait 300\n"+PICK+"insertbox\n"+GO('back')+END,both(is_('1 2 3 P1 P2 P3'),one_tab),base=B)
sc('way-drop',"page 1\nfiledrop .6,.5 handout.pdf\nwait 700\ninsertbox\n"+GO('after')+END,both(is_('1 2 P1 P2 P3 3',copies=1),one_tab),base=B)
sc('way-drop-panel',"page 1\nfiledrop .06,.3 handout.pdf\nwait 700\n"+GO('back')+END,both(is_('1 2 3 P1 P2 P3'),one_tab),base=B)
sc('way-drop-two',"page 0\nfiledrop .6,.5 handout.pdf other.pdf\nwait 700\ninsertbox\n"+GO('after')+"insertbox\n"+GO('after')+END,both(is_('1 P1 P2 P3 P1 P2 2 3',copies=2),one_tab,shows('第 1 页后面','第 4 页后面')),base=B)
sc('way-drop-note',"page 0\nfiledrop .6,.5 QaB.snb\nwait 1200\nstate\n",lambda r,o:noerr(o)+ex(len(tabs(o))==2,'the other note did not open'),base=B,**two)
sc('way-drop-mixed',"page 0\nfiledrop .6,.5 QaB.snb handout.pdf\nwait 1200\ninsertbox\nhit PenDotInsertPdf.cancel\nwait 700\nstate\n",lambda r,o:noerr(o)+ex(len(tabs(o))==2,f'{tabs(o)}'),base=B,**two)
sc('way-split',"open QaB.snb\nwait 900\nsnap start\nsplit QaB\nwait 700\nfire view.focus_left_pane\nwait 200\nfiledrop .85,.5 handout.pdf\nwait 700\ninsertbox\n"+GO('front')+END,both(is_('1 2 3'),is_('P1 P2 P3 1 2 3',book='QaB',copies=1)),base=B,**two)
# where it cannot go
sc('no-canvas',"fire file.new_edgeless\nwait 900\nstate\nfiledrop .6,.5 handout.pdf\nwait 700\nstate\nfire file.open_pdf\nwait 500\nstate\nemit NavigationBar addClicked\nwait 400\n@entries\nmenuclose\n",
   lambda r,o:noerr(o)+ex([len(tabs(o,i)) for i in range(3)]==[2,2,2] and all('modal' not in s for s in states(o)),f'{states(o)}')+said('放不进 PDF')(r,o)+ex('插入 PDF…(off)' in o,'menu'),base=B)
sc('no-broken',BAR+"@file QaA.snb/document.json\nwait 500\nstate\n"+END,both(is_('1 2 3',copies=0),said('打不开'),quiet),base=B)
sc('again-same',"page 2\n"+IN('after')+"page 0\n"+IN('after')+END,is_('1 P1 P2 P3 2 3 P1 P2 P3',copies=1),base=B)
sc('move-away',"page 0\n"+IN('after')+"snap mid\n@disk handout.pdf -> gone.pdf\nwait 200\nfire file.save\nwait 400\n"+END,both(is_('1 P1 P2 P3 2 3',copies=1),lambda r,o:ex(doc(r,'end')['pdf_sources'][0]['relative_path']==pdfs(r)[0],f"{doc(r,'end')['pdf_sources']}")),base=B)
# the way it is mostly used: the page list closed
C="nonative\nfire zoom.fit_width\nwait 300\nsnap start\n";O="fire file.open_pdf\nwait 300\n"
sc('shut-after',"page 1\n"+O+PICK+"insertbox\n"+GO('after')+END,both(is_('1 2 P1 P2 P3 3',copies=1),shows('第 2 页后面'),quiet),base=C)
sc('shut-front',"page 2\n"+O+PICK+GO('front')+END,both(is_('P1 P2 P3 1 2 3',copies=1),quiet),base=C)
sc('shut-back',"page 1\n"+O+PICK+GO('back')+END,both(is_('1 2 3 P1 P2 P3',copies=1),quiet),base=C)
sc('shut-undo',"page 2\n"+O+PICK+GO('after')+"page 0\nkey F8 cs\nwait 400\n"+UN+END,is_('1 - 2 3 P1 P2 P3'),base=C)
sc('shut-tab',"open QaB.snb\nwait 900\nsnap start\npage 1\n"+O+PICK+"insertbox\n"+GO('after')+END,both(is_('1 2 3'),is_('1 2 P1 P2 P3 3',book='QaB',copies=1)),base=C,**two)
# side bar widths, a new note, two windows, long names, another note opened from outside meanwhile
PAINT="grab a\nwait 150\n"   # an unseen window is only painted for a picture, and the button follows what is painted
sc('add-wide',"".join(f"sidewidth {w}\nwait 300\n{PAINT}thumbs\n" for w in (180,330,470,200))+"sidewidth 470\nwait 400\n"+ADD.format('mouse',8)+PAINT+"thumbs\n"+END,both(is_(OWN(8)),allunder,wide),base=B)
sc('pdf-unsaved',"fire file.new_paged\nwait 900\n"+O+PICK+GO('after')+"state\nthumbs\n",lambda r,o:noerr(o)+said('已插入 3 页')(r,o)+ex(th(o)[-1]['rows']==4,f'{th(o)}'),base=B)
sc('pdf-windows',O2+tear('QaB',GL)+"snap start\n"+O+PICK+GO('front')+"snap mid\nuse QaA\nwait 300\n"+O+PICK+"insertbox\n"+GO('back')+"wait 200\nwindows\nsnap end\n",both(is_('1 2 3 P1 P2 P3',copies=1),is_('P1 P2 P3 1 2 3','mid','QaB',copies=1)),base=C,**two)
LONG='ELEC2134_2026_Week05_Transient_Circuits_Lecture_Notes_Annotated_Final_Version.pdf'
sc('pdf-long',"@disk handout.pdf -> "+LONG+"\n"+O+"@file "+LONG+"\ninsertbox\ngrab a\n"+GO('after')+END,both(is_('1 P1 P2 P3 2 3'),shows('ELEC2134','.pdf')),base=B)
sc('pdf-meanwhile',"page 0\n"+O+PICK+"open QaB.snb\nwait 900\n"+GO('after')+"wait 300\nstate\nsnap end\n",is_('1 P1 P2 P3 2 3',copies=1),base=B,**two)
sc('pdf-twice',"page 0\n"+O+"fire file.open_pdf\nemit PagePanelActionBar addPdfPagesClicked\nwait 300\n"+PICK+"insertbox\n"+GO('cancel')+"insertbox\n"+END,both(is_('1 2 3',copies=0),lambda r,o:ex(box(o)[-1].startswith('none'),'a second dialog')),base=B)
sc('add-scroll',ADD.format('mouse',9)+"wait 700\nthumbs\ngrab a\n"+END,both(is_(OWN(9)),lambda r,o:ex(th(o)[0]['at']==th(o)[0]['max']>0,f'list jumped away {th(o)[0]}')),base=B)
