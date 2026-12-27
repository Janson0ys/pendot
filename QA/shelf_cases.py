"""python QA/par.py QA/shelf_cases.py [names] : the shelf. Every run gets its own library in runs/<name>/lib."""
import cases
from cases import *
S=cases.S;S.clear()
OPEN="fire navigation.launcher\nwait 900\n"
T0='2026-12-%02dT10:00:00'
L={'电路/实验一':dict(last_modified=T0%5),'电路/期末/复习':dict(last_modified=T0%4),'数学/':None,'随手记':dict(last_modified=T0%20),'清单':dict(last_modified=T0%10)}
HOME=['recent:QaA','folder:电路','folder:数学','note:随手记','note:清单']
DISK=['数学','清单.snb','电路','电路/实验一.snb','电路/期末','电路/期末/复习.snb','随手记.snb']
DRAW="fire zoom.fit_width\nwait 250\npen d:300,400 d:340,410\nwait 200\n";SAVE="fire file.save\nwait 700\n"
def sh(n,script,*checks,lib=L,first='',**k): S[n]=dict(script=first+OPEN+script,check=lambda r,o:noerr(o)+sum([c(r,o) for c in checks],[]),plug=PLUG,lib=lib,**k)
def said(o,what): return [l[len(what)+3:] for l in o.split('\n') if l.startswith('  '+what+' ')]
def items(*want): return lambda r,o:(lambda g:ex(g==list(want),f'items {g} want {list(want)}'))([x.split('|') if x else [] for x in said(o,'items')])
def last(want): return lambda r,o:(lambda g:ex(g[-1:]==[want],f'items {g[-1:]} want {want}'))([x.split('|') if x else [] for x in said(o,'items')])
def disk(*want):
    def f(r,o):
        d=r/'lib';g=sorted(p.relative_to(d).as_posix() for p in d.rglob('*') if p.is_dir() and '.pendot' not in p.parts and not any(q.suffix=='.snb' for q in p.relative_to(d).parents))
        return ex(g==sorted(want),f'on disk {g}')
    return f
def swap(old,new): return disk(*[new if x==old else x for x in DISK])
def ink_(path,*want):   # strokes per page, read from the note itself; None where the page file is gone
    def f(r,o):
        d=r/(path+'.snb');m=json.loads((d/'document.json').read_text('utf8'));g=[]
        for u in m['page_order']:
            p=d/'pages'/(u+'.json');g.append(sum(len(l['strokes']) for l in json.loads(p.read_text('utf8'))['layers']) if p.exists() else None)
        return ex(g==list(want),f'{path} strokes {g} want {list(want)}')
    return f
def doc(path,test,msg='document'): return lambda r,o:(lambda m:ex(test(m),f'{msg} {path} '+str({k:v for k,v in m.items() if k not in("page_order",)})[:700]))(json.loads((r/(path+'.snb')/'document.json').read_text('utf8')))
def toasted(text,at=-1): return lambda r,o:(lambda g:ex(text in g,f'toast {g!r}'))((re.findall(r'toast\[(.*?)\] focus',o) or ['none'])[at])
def modal(*want): return lambda r,o:(lambda g:ex(g==list(want),f'modal {g}'))(re.findall(r'modal\[(.*?)\]',o))
def opened(*want,at=-1): return lambda r,o:(lambda s:ex([w['tabs'] for w in s['win']]==list(want) and not s['shelf'],f"windows {s}"))(wsets(o)[at])
def says(what,test): return lambda r,o:ex(test(said(o,what)),f'{what} {said(o,what)}')
def table(test): return lambda r,o:(lambda c:ex(test(c),'catalog '+json.dumps(c,ensure_ascii=False)[:600]))(json.loads((r/'lib'/'.pendot'/'catalog.json').read_text('utf8')))
def pdfok(path):   # both ways to the PDF are right
    def f(r,o):
        d=r/(path+'.snb');m=json.loads((d/'document.json').read_text('utf8'))
        return ex(os.path.normcase(os.path.abspath(m['pdf_path']))==os.path.normcase(str(d/'source.pdf')) and m['pdf_relative_path']=='source.pdf' and (d/'source.pdf').exists(),f"pdf {m['pdf_path']} {m['pdf_relative_path']}")
    return f
def drag(a,b,how='drag'): return f"@{how} {a} -> {b}\n@shelf\n@items\n"
def pick(item,*entry): return f"@menu {item}\n@choose {' > '.join(entry)}\n"
UNDO="@tap PenDotShelf.undo\nwait 400\n@items\n"
# looking and opening
sh('sh-home',"@items\n@shelf\n@grab a\n",items(HOME),says('shelf',lambda g:g[0].startswith('open on[') and 'nav.all' in g[0]))
sh('sh-empty',"@items\n@grab a\n",items(['recent:QaA']),lib={},books=('QaA',))
sh('sh-open',"@tap note:随手记\nwait 800\nwindows\n",opened('QaA|*随手记'),disk(*DISK))
sh('sh-open-pen',"@pentap note:随手记\nwait 800\nwindows\n"+DRAW+SAVE,opened('QaA|*随手记'),ink_('lib/随手记',3,2,2))
sh('sh-open-recent',"@tap recent:QaA\nwait 800\nwindows\n",opened('*QaA'))
sh('sh-folders',"@tap folder:电路\n@items\n@tap folder:期末\n@items\n@tap PenDotShelf.crumb.1\n@items\nkey Left a\n@items\nkey Right a\n@items\n@tap PenDotShelf.crumb.0\n@items\n@tap tree:电路\n@items\n@tap PenDotShelf.nav.all\n@items\n",
    items(['folder:期末','note:实验一'],['note:复习'],['folder:期末','note:实验一'],['note:复习'],['folder:期末','note:实验一'],HOME,['folder:期末','note:实验一'],HOME))
sh('sh-back',"@tap PenDotShelf.back\nwait 700\nwindows\n",opened('*QaA'))
sh('sh-esc',"key F c\n@type 清\n@items\nkey Escape\nwait 300\n@items\n@hold note:清单\n@picked\nkey Escape\n@picked\nkey Escape\nwait 800\nwindows\n",items(['note:清单'],HOME),says('picked',lambda g:g==['note:清单','']),opened('*QaA'))
sh('sh-search',"key F c\n@type 实验\n@items\n@shelf\n@clear\n@type 电路\n@items\n@clear\n@type 没有这本\n@items\n@grab a\n",items(['note:实验一'],['folder:电路'],[]))
sh('sh-keys',"@tap folder:电路\nkey Right\nkey Right\nkey Return\nwait 900\nwindows\n",lambda r,o:ex('实验一' in str(wsets(o)[-1]['win']) or '复习' in str(wsets(o)[-1]['win']) or not wsets(o)[-1]['win'],'keys '+str(wsets(o))))
# in two windows: an open note comes to the front, another one opens where the shelf was opened
W2="@tap note:随手记\nwait 800\n"+tear('随手记',GL)+"use QaA\n"+OPEN+"use -\n"
sh('sh-win-open',W2+"@tap note:随手记\nwait 900\nwindows\n",lay(('*随手记',0,.5),('*QaA',.5,1)),act('*随手记'))
sh('sh-win-new',W2+"@tap note:清单\nwait 900\nwindows\n",lay(('*随手记',0,.5),('QaA|*清单',.5,1)),act('QaA|*清单'))
sh('sh-win-move',W2+drag('note:随手记','folder:电路')+"@tap folder:电路\n@tap note:随手记\nwait 900\nwindows\n"+DRAW+SAVE,swap('随手记.snb','电路/随手记.snb'),toasted('关闭'),opened('QaA|*随手记'),ink_('lib/电路/随手记',3,2,2))
# moving
IN=[x for x in HOME if x!='note:随手记']
sh('sh-drag',drag('note:随手记','folder:电路')+UNDO,items(IN,HOME),disk(*DISK),toasted('撤销'),ink_('lib/随手记',2,2,2))
sh('sh-drag-pen',drag('note:随手记','folder:电路','pendrag'),items(IN),swap('随手记.snb','电路/随手记.snb'))
sh('sh-drag-tree',drag('note:随手记','tree:数学')+"@tap folder:电路\n"+drag('note:实验一','PenDotShelf.nav.all')+"@tap PenDotShelf.nav.all\n@items\n",last(['recent:QaA','folder:电路','folder:数学','note:清单','note:实验一']),disk('数学','数学/随手记.snb','实验一.snb','清单.snb','电路','电路/期末','电路/期末/复习.snb'))
sh('sh-drag-up',"@tap folder:电路\n@tap folder:期末\n"+drag('note:复习','PenDotShelf.crumb.1'),swap('电路/期末/复习.snb','电路/复习.snb'))
sh('sh-drag-folder',drag('folder:电路','folder:数学'),last(['recent:QaA','folder:数学','note:随手记','note:清单']),disk('数学','数学/电路','数学/电路/实验一.snb','数学/电路/期末','数学/电路/期末/复习.snb','清单.snb','随手记.snb'))
sh('sh-drag-into-itself',"@tap folder:电路\n@items\n"+"@drag folder:期末 -> tree:期末\n@items\n@tap PenDotShelf.nav.all\n@drag folder:电路 -> tree:期末\n@items\n",last(HOME),disk(*DISK))
sh('sh-drag-esc',"@drag note:随手记 -> folder:电路 !\n@grab a\nkey Escape\n@release folder:电路\nwait 300\n@items\n@drag note:随手记 -> at:.97,.97\n@items\n",items(HOME,HOME),disk(*DISK))
sh('sh-move-open',"@tap note:随手记\nwait 800\n"+DRAW+OPEN+drag('note:随手记','folder:电路')+"windows\n@tap folder:电路\n@tap note:随手记\nwait 900\nwindows\n"+DRAW+SAVE,swap('随手记.snb','电路/随手记.snb'),toasted('关闭'),opened('QaA|*随手记'),ink_('lib/电路/随手记',4,2,2))
sh('sh-move-last',"wait 200\n"+drag('note:随手记','folder:电路')+"@tap folder:电路\n@tap note:随手记\nwait 1200\nwindows\n"+DRAW+SAVE,swap('随手记.snb','电路/随手记.snb'),opened('*随手记'),ink_('lib/电路/随手记',4,2,2),first=DRAW,books=(),args=['lib/随手记'])
sh('sh-move-folder-open',"@tap folder:电路\n@tap note:实验一\nwait 800\n"+DRAW+OPEN+"@tap PenDotShelf.nav.all\n"+drag('folder:电路','folder:数学'),disk('数学','数学/电路','数学/电路/实验一.snb','数学/电路/期末','数学/电路/期末/复习.snb','清单.snb','随手记.snb'),ink_('lib/数学/电路/实验一',3,2,2),toasted('关闭'))
sh('sh-move-split',drag('note:随手记','folder:电路')+"windows\n",swap('随手记.snb','电路/随手记.snb'),toasted('关闭'),ink_('lib/电路/随手记',3,2,2),first="open lib/随手记.snb\nwait 500\nsplit 随手记\nwait 600\nview 1\n"+DRAW)
sh('sh-save-fails',"@tap note:随手记\nwait 800\n"+DRAW+OPEN+"readonly lib/随手记 1\n@drag note:随手记 -> folder:电路\n@shelf\ndialog OK\nwait 500\n@shelf\nreadonly lib/随手记 0\n@tap note:随手记\nwait 800\nwindows\n"+SAVE,disk(*DISK),toasted('没能保存'),ink_('lib/随手记',3,2,2),opened('QaA|*随手记'))
sh('sh-move-dialog',pick('note:随手记','移动到…')+"@shelf\n@grab a\n@tap PenDotMove.ok\nwait 300\n@menu note:随手记\n@entries\nmenuclose\n",modal('PenDotMove'),lambda r,o:ex(len(said(o,'entries'))==1 and all(x in said(o,'entries')[0] for x in ('打开','收藏','重命名…','移动到…','创建副本','书脊颜色','导出','在文件管理器中显示','删除')),str(said(o,'entries'))),disk(*DISK))
# names, copies
RN="@clear\n@type %s\n@tap PenDotName.ok\nwait 400\n"
sh('sh-rename',pick('note:随手记','重命名…')+"@grab a\n"+RN%'电路笔记'+"@items\n@shelf\n",items([x.replace('随手记','电路笔记') for x in HOME]),swap('随手记.snb','电路笔记.snb'),doc('lib/电路笔记',lambda m:m['name']=='电路笔记' and m['last_modified']==T0%20),modal(''))
sh('sh-rename-bad',pick('note:随手记','重命名…')+RN%'a/b'+"@shelf\n"+RN%'清单'+"@shelf\n@grab a\n"+RN%'CON'+"@shelf\nkey Escape\nwait 200\n@shelf\n",disk(*DISK),modal('PenDotName','PenDotName','PenDotName',''))
sh('sh-rename-open',"@tap note:随手记\nwait 800\n"+DRAW+OPEN+pick('note:随手记','重命名…')+RN%'新名字'+"@shelf\n@tap note:新名字\nwait 900\nwindows\n"+DRAW+SAVE,swap('随手记.snb','新名字.snb'),opened('QaA|*新名字'),ink_('lib/新名字',4,2,2))
sh('sh-rename-folder',pick('folder:电路','重命名…')+RN%'模电'+"@items\n@tap folder:模电\n@items\n",items([x.replace('电路','模电') for x in HOME],['folder:期末','note:实验一']))
sh('sh-new-folder',"@tap PenDotShelf.newFolder\nwait 200\n@grab a\n@type 英语\n@tap PenDotName.ok\nwait 400\n@items\n@tap folder:数学\n@tap PenDotShelf.newFolder\nwait 200\n@type 线代\n@tap PenDotName.ok\nwait 400\n@items\n",items(['recent:QaA','folder:电路','folder:数学','folder:英语','note:随手记','note:清单'],['folder:线代']),disk(*DISK,'英语','数学/线代'))
def twoids(a,b): return lambda r,o:ex(*(lambda x,y:(x!=y,'same id'))(*[json.loads((r/(p+'.snb')/'document.json').read_text('utf8'))['notebook_id'] for p in (a,b)]))
sh('sh-copy',pick('note:随手记','创建副本')+"wait 700\n@shelf\n@items\n@tap note:随手记\nwait 800\n"+OPEN+"@tap note:随手记 副本\nwait 800\nwindows\n"+DRAW+SAVE,disk(*DISK,'随手记 副本.snb'),twoids('lib/随手记','lib/随手记 副本'),opened('QaA|随手记|*随手记 副本'),ink_('lib/随手记',2,2,2),ink_('lib/随手记 副本',3,2,2))
sh('sh-copy-open',"@tap note:随手记\nwait 800\n"+DRAW+OPEN+pick('note:随手记','创建副本')+"wait 700\n@shelf\n@tap note:随手记 副本\nwait 800\n"+OPEN+"@tap note:随手记\nwait 800\nwindows\n"+DRAW+SAVE,opened('QaA|*随手记|随手记 副本'),ink_('lib/随手记',4,2,2),ink_('lib/随手记 副本',3,2,2),twoids('lib/随手记','lib/随手记 副本'))
sh('sh-twins',"@tap note:甲\nwait 800\n"+DRAW+SAVE+OPEN+"@tap note:乙\nwait 800\nwindows\n"+DRAW+SAVE,opened('QaA|甲|*乙'),ink_('lib/甲',3,2,2),ink_('lib/乙',3,2,2),twoids('lib/甲','lib/乙'),lib={'甲':dict(notebook_id='11111111-aaaa-4aaa-8aaa-111111111111'),'乙':dict(notebook_id='11111111-aaaa-4aaa-8aaa-111111111111')})
# deleting
def bin_(n): return lambda r,o:(lambda g:ex(len(g)==n,f'trash {g}'))([p.as_posix() for p in (r/'lib'/'.pendot'/'trash').rglob('document.json')])
sh('sh-delete',pick('note:随手记','删除')+"wait 300\n@shelf\n@items\n"+UNDO,items(IN,HOME),disk(*DISK),modal(''),ink_('lib/随手记',2,2,2),bin_(0))
sh('sh-delete-open',"@tap note:随手记\nwait 800\n"+DRAW+OPEN+pick('note:随手记','删除')+"wait 300\n@items\n"+UNDO+"@tap note:随手记\nwait 800\nwindows\n",items(['recent:QaA','folder:电路','folder:数学','note:清单'],['recent:随手记','recent:QaA']+HOME[1:]),opened('QaA|*随手记'),ink_('lib/随手记',3,2,2))
sh('sh-delete-folder',pick('folder:电路','删除')+"@shelf\n@grab a\nkey Escape\nwait 200\n@items\n"+pick('folder:电路','删除')+"@tap PenDotAsk.ok\nwait 400\n@items\n@tap PenDotShelf.nav.trash\n@items\n@grab b\n"+pick('trash:电路','还原')+"wait 300\n@items\n@tap PenDotShelf.nav.all\n@items\n",items(HOME,[x for x in HOME if '电路' not in x],['trash:电路'],[],HOME),disk(*DISK),modal('PenDotAsk'))
sh('sh-purge',pick('note:随手记','删除')+"wait 300\n@tap PenDotShelf.nav.trash\n"+pick('trash:随手记','彻底删除…')+"@shelf\nkey Return\nwait 300\n@items\n"+pick('trash:随手记','彻底删除…')+"@tap PenDotAsk.ok\nwait 300\n@items\n",items(['trash:随手记'],[]),bin_(0),modal('PenDotAsk'),disk(*[x for x in DISK if x!='随手记.snb']))
sh('sh-empty-trash',pick('note:随手记','删除')+pick('note:清单','删除')+"wait 300\n@tap PenDotShelf.nav.trash\n@items\n@tap PenDotShelf.emptyTrash\n@shelf\n@tap PenDotAsk.ok\nwait 300\n@items\n",items(['trash:清单','trash:随手记'],[]),bin_(0),modal('PenDotAsk'))
# new notes and imports
NEW="@tap PenDotShelf.newNote\nwait 200\n"
sh('sh-new',"@tap folder:数学\n"+NEW+"@grab a\n@type 作业一\n@tap PenDotNewNote.grid\n@tap PenDotNewNote.landscape\n@tap PenDotNewNote.create\nwait 1200\nwindows\n"+DRAW+SAVE,opened('QaA|*作业一'),disk(*DISK,'数学/作业一.snb'),ink_('lib/数学/作业一',1),doc('lib/数学/作业一',lambda m:m['default_background']['type']=='grid' and [(v['width'],v['height']) for v in m['page_metadata'].values()]==[(1123,794)] and m['name']=='作业一'))
sh('sh-new-plain',NEW+"@tap PenDotNewNote.create\nwait 1200\nwindows\n"+OPEN+NEW+"@tap PenDotNewNote.create\nwait 1200\nwindows\n",opened('QaA|未命名|*未命名 (2)'),disk(*DISK,'未命名.snb','未命名 (2).snb'),doc('lib/未命名',lambda m:m['default_background']['type']=='lines' and [(v['width'],v['height']) for v in m['page_metadata'].values()]==[(794,1123)]))
sh('sh-new-canvas',NEW+"@type 草稿\n@tap PenDotNewNote.canvas\n@tap PenDotNewNote.create\nwait 1200\nwindows\npen v:300,400 v:500,410\nwait 200\n"+SAVE+OPEN+"@items\n@grab a\n",opened('QaA|*草稿'),doc('lib/草稿',lambda m:m['mode']=='edgeless' and len(m['tile_index'])>0))
PDFIN="nonative\n@tap PenDotShelf.import\n@choose PDF…\n@file handout.pdf\n"
sh('sh-pdf',PDFIN+"wait 700\nwindows\ngrab a\n"+DRAW+SAVE+OPEN+drag('note:handout','folder:电路')+"@tap folder:电路\n@grab b\n@tap note:handout\nwait 900\nwindows\ngrab c\n",opened('QaA|*handout'),disk(*DISK,'电路/handout.snb'),pdfok('lib/电路/handout'),doc('lib/电路/handout',lambda m:len(m['page_order'])==3),lambda r,o:ex((r/'handout.pdf').exists(),'the original PDF is gone'))
sh('sh-pdf-drop',"@tap folder:数学\n@drop handout.pdf\nwait 700\nwindows\n",opened('QaA|*handout'),pdfok('lib/数学/handout'))
sh('sh-pdf-nav',"@tap PenDotShelf.nav.pdf\n@items\n@grab a\n",items(['note:讲义']),lib={**L,'电路/讲义':dict(pdf=1)})
# Closing with a PDF cover drawn: the PDF reader has to be gone before the process ends, or it crashes there.
for n,then in dict(shelf='',back='@tap PenDotShelf.back\nwait 500\n',note='@tap note:讲义\nwait 900\n').items():
    sh('sh-quit-'+n,"@tap folder:电路\nwait 1200\n@items\n"+then+"quit\nwait 9000\n",last(['note:讲义','note:讲义二']),lib={'电路/讲义':dict(pdf=1),'电路/讲义二':dict(pdf=1)},ends='EXIT 0')
sh('sh-pdf-folder',drag('folder:电路','folder:数学')+"@tap folder:数学\n@tap folder:电路\n@tap note:讲义\nwait 900\ngrab a\n",pdfok('lib/数学/电路/讲义'),lib={**L,'电路/讲义':dict(pdf=1)})
# stars, sorting, choosing several
sh('sh-star',pick('note:清单','收藏')+"@tap PenDotShelf.nav.starred\n@items\n@grab a\n@tap star:清单\nwait 200\n@items\n",items(['note:清单'],[]))
sh('sh-star-kept',pick('note:清单','收藏')+pick('note:清单','重命名…')+RN%'清单二'+drag('note:清单二','folder:电路')+"@tap PenDotShelf.nav.starred\n@items\n",last(['note:清单二']),table(lambda c:[n['path'] for n in c['notes'] if n.get('starred')]==['电路/清单二.snb']))
sh('sh-moved-outside',pick('note:清单','收藏')+pick('folder:电路','颜色')+"menuclose\n@tap PenDotShelf.back\nwait 700\n@disk lib/清单.snb -> lib/数学/清单.snb\n"+OPEN+"@items\n@tap PenDotShelf.nav.starred\n@items\n",items([x for x in HOME if x!='note:清单'],['note:清单']),table(lambda c:[n['path'] for n in c['notes'] if n.get('starred')]==['数学/清单.snb']))
sh('sh-added',"@disk lib/清单.snb -> 清单.snb\n@activate\n@items\n@disk 清单.snb -> lib/清单.snb\n@activate\n@items\n",items([x for x in HOME if x!='note:清单'],HOME))
SO="@tap PenDotShelf.sort\n@choose %s\n@items\n"
sh('sh-sort',SO%'名字'+SO%'名字'+SO%'页数'+SO%'修改时间',lambda r,o:(lambda g:ex(g[0]!=g[1] and g[1]==['recent:QaA']+g[0][1:][::-1] and g[0].index('note:乙2')<g[0].index('note:乙10') and g[2][1:]==['note:乙10','note:甲','note:乙2'] and g[3][1:]==['note:甲','note:乙2','note:乙10'],str(g)))([x.split('|') for x in said(o,'items')]),lib={'乙2':dict(pages=1,last_modified=T0%12),'乙10':dict(pages=5,last_modified=T0%11),'甲':dict(pages=3,last_modified=T0%13)})
sh('sh-many',"@tap PenDotShelf.select\n@tap note:随手记\n@tap note:清单\n@picked\n@grab a\n@tap PenDotShelf.batch.move\nwait 200\n@shelf\n@grab b\nkey Escape\nwait 200\n@drag note:清单 -> folder:数学\n@items\n"+UNDO,says('picked',lambda g:set(g[0].split('|'))=={'note:随手记','note:清单'}),items(['recent:QaA','folder:电路','folder:数学'],HOME),disk(*DISK))
sh('sh-many-delete',"@hold note:随手记\n@tap folder:电路\n@picked\n@tap PenDotShelf.batch.remove\nwait 300\n@shelf\n@tap PenDotAsk.ok\nwait 400\n@items\n"+UNDO,items(['recent:QaA','folder:数学','note:清单'],HOME),disk(*DISK),modal('PenDotAsk'))
sh('sh-many-star',"@tap PenDotShelf.select\n@tap PenDotShelf.batch.all\n@picked\n@tap PenDotShelf.batch.star\n@tap PenDotShelf.batch.done\n@picked\n@tap PenDotShelf.nav.starred\n@items\n",last(['note:随手记','note:清单']))
sh('sh-ctrl',"@ctrl note:随手记\n@ctrl note:清单\n@ctrl note:随手记\n@picked\n",says('picked',lambda g:g==['note:清单']))
sh('sh-list',"@tap PenDotShelf.list\n@items\n@grab a\n@tap note:清单\nwait 800\nwindows\n"+OPEN+"@items\n@tap PenDotShelf.grid\n@items\n",opened('QaA|*清单'),lambda r,o:ex([x for x in said(o,'items')[0].split('|') if x[0]!='r']==HOME[1:],'list '+said(o,'items')[0]))
sh('sh-export',pick('note:随手记','导出','PDF…')+"@shelf\n@grab a\nkey Escape\nwait 300\n"+pick('note:随手记','导出','SNBX 笔记包…')+"@shelf\nkey Escape\n",modal('BatchExportDialog','BatchExportDialog'))
sh('sh-broken',"@items\n@grab a\n@tap note:坏的\nwait 500\nwindows\n@menu note:坏的\n@entries\n",items(['recent:QaA','note:随手记','note:坏的']),lambda r,o:ex(wsets(o)[-1]['shelf'],'a damaged note was opened')+ex('打开(off)' in said(o,'entries')[0] or '打开|' not in said(o,'entries')[0]+'|','entries '+said(o,'entries')[0]),lib={'随手记':dict(last_modified='2099-01-01T10:00:00'),'坏的':dict(broken=1)})
# outside the library, the old shelf, a library that is not there
sh('sh-adopt',"@tap PenDotShelf.nav.outside\n@items\n@grab a\n"+pick('note:QaA','移进书库…')+"@tap PenDotMove.ok\nwait 700\n@shelf\n@tap PenDotShelf.nav.all\n@items\n@tap note:QaA\nwait 900\nwindows\n",says('items',lambda g:g[0]=='note:QaA' and 'note:QaA' in g[1].split('|')),disk(*DISK,'QaA.snb'),opened('*QaA'),ink_('lib/QaA',3,2,2),lambda r,o:ex(not (r/'QaA.snb').exists(),'still at the old place'),first=DRAW)
# the pen's lower button and key 2 of the tablet send shortcuts, not clicks
sh('sh-side',"@point note:清单\nkey F5 cs\nwait 200\n@entries\n@shelf\n@grab a\nkey F5 cs\nwait 200\n@shelf\n@point at:0.6,0.95\nkey F5 cs\nwait 200\n@entries\nkey Escape\n",says('entries',lambda g:'重命名…' in g[0] and '新建文件夹…' in g[1]),says('shelf',lambda g:'popup[Q' in g[0].replace('popup[Shelf','popup[Q') and 'popup[]' in g[1]))
sh('sh-undo-key',drag('note:随手记','folder:电路')+"key Z c\nwait 900\n@shelf\n@items\n",disk(*DISK),items(['recent:QaA','folder:电路','folder:数学','note:清单'],HOME),toasted('已撤销'))
# order and view stay as they were left
sh('sh-remember',SO%'名字'+"@tap PenDotShelf.list\n",lambda r,o:(lambda t:ex(all(x in t for x in ('list=true','sort=2','descending=false')),'kept '+repr(t)))((r/'preferences.ini').read_text('utf8')))
sh('sh-remembered',"@items\n@grab a\n",items(HOME[:3]+['note:清单','note:随手记']),prefs='[shelf]\nlist=true\nsort=2\ndescending=false\n')
sh('sh-clear',"@see PenDotShelf.clear\nkey F c\n@type 清单\nwait 200\n@items\n@see PenDotShelf.clear\n@grab a\n@pentap PenDotShelf.clear\n@items\n@see PenDotShelf.clear\n",items(['note:清单'],HOME),says('see',lambda g:[x.split('=')[1][0] for x in g]==['0','1','0']))
sh('sh-native',"@tap PenDotShelf.root\n@choose 换回原来的书架\nwait 400\n@shelf\n@grab a\n@tap PenDotShelfBack\nwait 500\n@shelf\n@items\n",items(HOME),says('shelf',lambda g:g[0].startswith('hidden') or g[0].startswith('none')),says('shelf',lambda g:g[1].startswith('open')))
def real(): return sorted((os.path.join(d,f),os.stat(os.path.join(d,f)).st_mtime_ns) for d,_,fs in os.walk('D:/SpeedyNotes') for f in fs)
REAL=real()   # the user's own library, if there is one
sh('sh-missing',"@shelf\n@items\n@grab a\n",lambda r,o:ex(not (r/'nowhere').exists(),'made a folder in place of the missing library')+ex(real()==REAL,'changed the real library'),env=dict(SN_PENDOT_LIBRARY=None),prefs='[shelf]\nroot=%s\n'%(cases.Q.replace('\\','/')+'/runs/sh-missing/nowhere'))
gone=lambda *n:lambda r,o:ex(not any((r/x).exists() for x in n),'made a new library where the old one was')+ex(real()==REAL,'changed the real library')
sh('sh-unplugged',"@disk lib -> away\n@tap PenDotShelf.newFolder\nwait 200\n@shelf\n@activate\n@items\n@grab a\n@disk away -> lib\n@activate\n@items\n",gone('away'),toasted('找不到书库'),items([],HOME),disk(*DISK),modal(''),env=dict(SN_PENDOT_LIBRARY=None),prefs='[shelf]\nroot=%s\n'%(cases.Q.replace('\\','/')+'/runs/sh-unplugged/lib'))
# opened without a note, the shelf is the first thing on the screen
S['sh-start']=dict(script="wait 1200\n@items\n@see PenDotShelf.back\n@grab a\n@size 1400 1000\n@tap note:随手记\nwait 1500\nwindows\n"+DRAW+SAVE,check=lambda r,o:noerr(o)+items(HOME[1:])(r,o)+says('see',lambda g:g[0].startswith('PenDotShelf.back=0'))(r,o)+opened('*随手记')(r,o)+ink_('lib/随手记',3,2,2)(r,o),plug=PLUG,lib=L,books=(),args=[],nowait=True)
sh('sh-package',"nonative\n@tap folder:数学\n@tap PenDotShelf.import\n@choose SNBX 笔记包…\n@shelf\n@fields\nkey Escape\n",modal('BatchImportDialog'),lambda r,o:ex(any(os.path.normcase(os.path.abspath(x))==os.path.normcase(str(r/'lib'/'数学')) for x in said(o,'field')),'goes to '+str(said(o,'field'))))
sh('sh-drop-note',"@drop QaB.snb\nwait 700\nwindows\n",opened('QaA|*QaB'),**two)
sh('sh-new-enter',"key Return\n@tap PenDotShelf.newNote\nwait 200\n@type 作业二\nkey Return\nwait 1200\nwindows\n",opened('QaA|*作业二'),disk(*DISK,'作业二.snb'))
# how it feels and looks
MANY={**{f'笔记{i:03}':dict(pages=1,image=False) for i in range(240)},**{f'批次{i%6}/第{i}本':dict(pages=1,image=False) for i in range(60)}}
def under(what,ms): return lambda r,o:(lambda g:ex(g and max(map(int,g))<=ms,f'{what} {g} ms, at most {ms}'))(said(o,what))
S['sh-speed']=dict(script="@first\n@items\n@roll\n@grab a\n",check=lambda r,o:noerr(o)+under('first paint',150)(r,o)+under('worst gap',60)(r,o)+ex(len(said(o,'items')[0].split('|'))==247,said(o,'items')[0][:200]),plug=PLUG,lib=MANY)
sh('sh-pan',"@items\n@pendrag at:.985,.9 -> at:.985,.3\nwait 300\n@grab a\n",items(['recent:QaA']+['note:本%02d'%i for i in range(40)]),lib={'本%02d'%i:dict(pages=1,image=False) for i in range(40)})
sh('sh-dark',"@items\n@grab a\n"+NEW+"@grab b\nkey Escape\n@menu note:随手记\n@grab c\n",items(HOME),first="scheme dark\n",dark=True)
sh('sh-live-dark',"@grab a\nscheme dark\nwait 300\n@grab b\nscheme light\nwait 300\n@grab c\n",dark=True)
sh('sh-narrow',"@size 1000 760\n@grab a\n@size 720 760\n@grab b\n@tap folder:电路\n@items\n",items(['folder:期末','note:实验一']))
