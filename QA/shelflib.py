"""Test libraries: {'folder/note': options, 'empty folder/': None}. Options: pages, image, pdf, broken, or any field of document.json."""
import json,uuid
def pdf(path,sizes=((595,842),(842,595),(612,792))):
    """A PDF written by hand: every page has its number in large type and a red bar."""
    n=len(sizes);body=[b'<</Type/Catalog/Pages 2 0 R>>',b'<</Type/Pages/Count %d/Kids[%s]>>'%(n,b' '.join(b'%d 0 R'%(4+2*i) for i in range(n))),b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>']
    for i,(w,h) in enumerate(sizes):
        draw=b'BT /F 90 Tf 60 %d Td (PAGE %d) Tj ET 0.8 0 0 rg 60 %d %d 30 re f'%(h-160,i+1,h-230,w-120)
        body+=[b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 %d %d]/Resources<</Font<</F 3 0 R>>>>/Contents %d 0 R>>'%(w,h,5+2*i),b'<</Length %d>>stream\n%s\nendstream'%(len(draw),draw)]
    out=b'%PDF-1.4\n';at=[]
    for i,b in enumerate(body): at.append(len(out));out+=b'%d 0 obj%s endobj\n'%(i+1,b)
    path.write_bytes(out+b'xref\n0 %d\n0000000000 65535 f \n'%(len(body)+1)+b''.join(b'%010d 00000 n \n'%a for a in at)+b'trailer<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF'%(len(body)+1,len(out)))
def library(root,lib,book):
    root.mkdir(exist_ok=True);pdf(root.parent/'handout.pdf');pdf(root.parent/'other.pdf',((500,700),)*2)
    for p,o in (lib or {}).items():
        d=root/(p.rstrip('/')+('' if p.endswith('/') else '.snb'));o=dict(o or {});d.parent.mkdir(parents=True,exist_ok=True)
        if p.endswith('/'): d.mkdir(exist_ok=True);continue
        if o.pop('broken',0): d.mkdir();(d/'.snb_marker').write_bytes(b'');(d/'document.json').write_text('{');continue
        if o.pop('pdf',0):
            d.mkdir();(d/'.snb_marker').write_bytes(b'');pdf(d/'source.pdf');u=[str(uuid.uuid4()) for _ in range(3)]
            m=dict(bundle_format_version=3,name=d.stem,notebook_id=str(uuid.uuid4()),author='',mode='paged',created='2026-12-01T10:00:00',last_modified='2026-12-01T10:00:00',last_accessed_page=0,page_count=3,page_order=u,page_metadata={x:dict(width=w,height=h,pdf_page=i) for i,(x,(w,h)) in enumerate(zip(u,((793,1123),(1123,793),(816,1056))))},pdf_path=str(d/'source.pdf').replace('\\','/'),pdf_relative_path='source.pdf',default_background=dict(type='none',color='#ffffffff',grid_color='#80b3e2',grid_spacing=32,line_spacing=32,page_width=794,page_height=1123))
        else: book(d,d.stem,**{k:o.pop(k) for k in ('pages','image') if k in o});m=json.loads((d/'document.json').read_text('utf8'))
        (d/'document.json').write_text(json.dumps({**m,**o}),'utf8')
