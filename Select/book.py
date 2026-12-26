from pathlib import Path
import sys,uuid,json,shutil
base=Path(__file__).resolve().parent
src=base.parent.parent/'SnBench-200-Lite.snb'
name=sys.argv[1]
assert name.startswith('BoardQA') and name.isalnum()
dst=base/(name+'.snb')
uid=lambda:str(uuid.uuid4())
d=json.loads((src/'document.json').read_text('utf8'))
p=json.loads((src/'pages'/(d['page_order'][0]+'.json')).read_text('utf8'))
order=[uid(),uid()]
d.update(name=name,notebook_id=uid(),page_order=order,page_count=2,page_metadata={k:dict(width=794,height=1123) for k in order})
(dst/'pages').mkdir(parents=True,exist_ok=False)
old=base.parent/'Board'/'BoardQA01.snb'
info=json.loads((old/'document.json').read_text('utf8'))
orig=json.loads((old/'pages'/(info['page_order'][1]+'.json')).read_text('utf8'))
pic=orig['objects'][0].copy()
pic.update(x=95.0,y=70.0,width=144.0,height=70.0,id=uid())
(dst/'assets'/'images').mkdir(parents=True)
shutil.copyfile(old/'assets'/'images'/pic['imagePath'],dst/'assets'/'images'/pic['imagePath'])
for n,k in enumerate(order):
 strokes=[dict(id=uid(),color='#ff145a9f',thickness=3.,points=[dict(x=310+40*i,y=120+(-1)**i*24+gap,p=.75) for i in range(5)]) for gap in (0,60+n*33)]
 p.update(uuid=k,objects=[] if n else [pic],layers=[dict(name='Layer 1',id=uid(),strokes=strokes)])
 (dst/'pages'/(k+'.json')).write_text(json.dumps(p),encoding='utf8')
(dst/'document.json').write_text(json.dumps(d),encoding='utf8')
(base/(name+'.origin')).write_text(json.dumps(order))
print(dst)

