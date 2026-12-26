
import json,re
def pages(r,tag,book='QaA'):
    d=r/('snap-'+tag)/(book+'.snb');m=json.loads((d/'document.json').read_text('utf8'));out=[]
    for x in m['page_order']:
        f=d/'pages'/(x+'.json')
        if not f.exists(): out.append(dict(obj=[],ink=[]));continue
        p=json.loads(f.read_text('utf8'))
        o=[dict(t=q['type'],x=q['x'],y=q['y'],w=q['width'],h=q['height'],cx=q['x']+q['width']/2,cy=q['y']+q['height']/2,img=q.get('imagePath')) for q in p.get('objects',[])]
        k=[]
        for l in p['layers']:
            for s in l['strokes']:
                xs=[a['x'] for a in s['points']];ys=[a['y'] for a in s['points']]
                k.append(dict(c=s['color'],n=len(xs),x0=min(xs),x1=max(xs),y0=min(ys),y1=max(ys),cx=(min(xs)+max(xs))/2,cy=(min(ys)+max(ys))/2,xy=list(zip(xs,ys)),p=[a.get('p',1) for a in s['points']]))
        out.append(dict(obj=o,ink=k,uuid=x))
    return out
def states(log): return [l[8:] for l in log.split('\n') if l.startswith('  state ')]
def tool(s): m=re.search(r'v\d\*\(tool=(\d*)',s);return m and m.group(1)
def near(a,b,t=3): return abs(a-b)<=t
def noerr(log): return [l.strip() for l in log.split('\n') if re.match(r'\s+(ERR|FAIL)|ABORT',l)]
