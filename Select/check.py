from pathlib import Path
import sys,json
base=Path(__file__).resolve().parent
name=sys.argv[1]
folder=base/(name+'.snb')
d=json.loads((folder/'document.json').read_text(encoding='utf8'))
prev=json.loads((base/(name+'.origin')).read_text())
order=d['page_order']
print("order", [prev.index(i)+1 if i in prev else "NEW" for i in order])
for k in order:
 page=json.loads((folder/'pages'/(k+'.json')).read_text(encoding='utf8'))
 print(k[:6],list(page),str(page.get('background',''))[:120],str(d.get('page_metadata',{}).get(k,''))[:140])
 for o in page.get('objects',[]):print(str(o)[:480])
 for layer in page['layers']:
  print('strokes',[(item.get('color'),item.get('tool'),len(item['points'])) for item in layer['strokes']][:18])
print('assets',[(f.name,f.stat().st_size) for f in folder.rglob('*') if f.suffix.lower() in ('.png','.jpg','.webp')])
