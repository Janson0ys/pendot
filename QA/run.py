"""run.py <slot 1-6> <name> [scriptfile] : run one scripted scenario in a renamed SpeedyNote on an invisible window station."""
import ctypes as C,ctypes.wintypes as W,sys,os,time,json,uuid,shutil,pathlib,subprocess
Q=pathlib.Path(__file__).resolve().parent;SRC=Q.parent
from guard import COPY
from shelflib import library
u=C.WinDLL('user32',use_last_error=True);k=C.WinDLL('kernel32',use_last_error=True)
u.CreateWindowStationW.restype=C.c_void_p;u.CreateWindowStationW.argtypes=[W.LPCWSTR,W.DWORD,W.DWORD,C.c_void_p]
u.CreateDesktopW.restype=C.c_void_p;u.CreateDesktopW.argtypes=[W.LPCWSTR,C.c_void_p,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p]
u.GetProcessWindowStation.restype=C.c_void_p;u.SetProcessWindowStation.argtypes=[C.c_void_p]
u.GetUserObjectInformationW.argtypes=[C.c_void_p,C.c_int,C.c_void_p,W.DWORD,C.POINTER(W.DWORD)]
def station():
    old=u.GetProcessWindowStation()
    h=u.CreateWindowStationW(None,0,0x37F,None)
    if not h: raise C.WinError(C.get_last_error())
    n=C.create_unicode_buffer(256);u.GetUserObjectInformationW(h,2,n,512,None)
    u.SetProcessWindowStation(h)
    dname='qa%d'%os.getpid();d=u.CreateDesktopW(dname,None,None,0,0x1FF,None)
    if not d: raise C.WinError(C.get_last_error())
    u.SetProcessWindowStation(old);return n.value+'\\'+dname,h,d
uid=lambda:str(uuid.uuid4())
def book(dst,name,pages=3,image=True,lines=True,mode='paged'):
    src=Q/'sample';d=json.loads((src/'document.json').read_text('utf8'))
    p=json.loads((src/'pages'/(d['page_order'][-1]+'.json')).read_text('utf8'))
    orig=json.loads((src/'pages'/(d['page_order'][1]+'.json')).read_text('utf8'))['objects'][0]
    order=[uid() for _ in range(pages)]
    d.update(name=name,notebook_id=uid(),page_order=order,page_count=pages,last_accessed_page=0,page_metadata={x:dict(width=794,height=1123) for x in order})
    (dst/'pages').mkdir(parents=True);(dst/'assets'/'images').mkdir(parents=True);(dst/'.snb_marker').write_bytes(b'')
    shutil.copyfile(src/'assets'/'images'/orig['imagePath'],dst/'assets'/'images'/orig['imagePath'])
    for n,x in enumerate(order):
        st=[dict(id=uid(),color='#ff145a9f',thickness=3.,points=[dict(x=310+40*i,y=120+(-1)**i*24+g,p=.75) for i in range(5)]) for g in (0,70)] if lines else []
        o=[dict(orig,x=95.,y=70.,width=144.,height=48.,id=uid(),originalAspectRatio=3.)] if image and n==0 else []
        p.update(uuid=x,pageIndex=n,objects=o,layers=[dict(name='Layer 1',id=uid(),strokes=st)])
        (dst/'pages'/(x+'.json')).write_text(json.dumps(p),'utf8')
    (dst/'document.json').write_text(json.dumps(d),'utf8')
def run(slot,name,script,books=('QaA',),plug=None,timeout=75,prefs=None,env=None,nowait=False,args=None,keep=False,reg=None,lib=None):
    r=Q/'runs'/name
    if r.exists() and not keep: shutil.rmtree(r)
    r.mkdir(parents=True,exist_ok=True)
    if not keep:
        for b in books: book(r/(b+'.snb'),b)
        library(r/'lib',lib,book)
    else: (r/'log.txt').unlink(missing_ok=True)
    (r/'script.txt').write_text(script,'utf8')
    if prefs is not None:(r/'preferences.ini').write_text(prefs,'utf8')
    exe=Q/'app'/('sn%d.exe'%slot);e=dict(os.environ)
    pdir=plug or (SRC/'plugins')
    e.update(QT_PLUGIN_PATH=f"{pdir};{Q/'probe'}",QT_QPA_GENERIC_PLUGINS='snpendot,qaprobe',SN_PENDOT_HOST=str(exe),SN_PENDOT_STATUS=str(r/'last-canvas.txt'),QA_DIR=str(r).replace('\\','/'),SN_PENDOT_APP=f'{COPY}{slot}',SN_PENDOT_LIBRARY=str(r/'lib'))
    if nowait:e['QA_NOWAIT']='1'
    e.update(env or {});e={a:b for a,b in e.items() if b is not None}
    if not keep:
        import winreg
        def wipe(path):
            assert path.startswith('Software\\'+COPY)
            try:
                with winreg.OpenKey(winreg.HKEY_CURRENT_USER,path) as g: subs=[winreg.EnumKey(g,i) for i in range(winreg.QueryInfoKey(g)[0])]
            except OSError: return
            for x in subs: wipe(path+'\\'+x)
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER,path)
        wipe(f'Software\\{COPY}{slot}')
        (pathlib.Path(os.environ['APPDATA'])/f'{COPY}{slot}'/'App'/'notebook_library.json').unlink(missing_ok=True)
        mine={}   # start from the real settings, read only, without the recent list and the last session
        def read(path,rel=''):
            try: g=winreg.OpenKey(winreg.HKEY_CURRENT_USER,path)
            except OSError: return
            with g:
                for i in range(winreg.QueryInfoKey(g)[1]): n,v,t=winreg.EnumValue(g,i);mine[rel+n]=(v,t)
                subs=[winreg.EnumKey(g,i) for i in range(winreg.QueryInfoKey(g)[0])]
            for x in subs:
                if x!='session': read(path+'\\'+x,rel+x+'\\')
        read('Software\\SpeedyNote\\App');mine.pop('RecentDocuments',None)
        if slot==7: mine['Dark'.ljust(36,'x')+'\\AppsUseLightTheme']=0   # the path setup.py wrote into this copy
        for q,v in {**mine,"pen\\selectedColor":2,**(reg or {})}.items():
            v,t=v if isinstance(v,tuple) else (v,winreg.REG_DWORD if isinstance(v,int) else winreg.REG_SZ)
            sub,_,name=q.rpartition('\\')
            with winreg.CreateKey(winreg.HKEY_CURRENT_USER,f'Software\\{COPY}{slot}\\App'+('\\'+sub if sub else '')) as g: winreg.SetValueEx(g,name,0,t,v)
    desk,h,d=station();si=subprocess.STARTUPINFO();
    class SI(C.Structure):
        _fields_=[('cb',W.DWORD),('r',W.LPWSTR),('desk',W.LPWSTR),('t',W.LPWSTR),*[(x,W.DWORD) for x in 'x y xs ys xc yc fa fl'.split()],('sw',W.WORD),('cr2',W.WORD),('r2',C.c_void_p),('i',W.HANDLE),('o',W.HANDLE),('e',W.HANDLE)]
    class PI(C.Structure): _fields_=[('p',W.HANDLE),('t',W.HANDLE),('pid',W.DWORD),('tid',W.DWORD)]
    s=SI();s.cb=C.sizeof(SI);s.desk=desk;pi=PI()
    cmd=C.create_unicode_buffer(f'"{exe}" '+' '.join(f'"{r/(b+".snb")}"' for b in (args if args is not None else books[:1])))
    block=C.create_unicode_buffer('\0'.join(f'{a}={b}' for a,b in sorted(e.items(),key=lambda t:t[0].upper()))+'\0\0')
    if not k.CreateProcessW(str(exe),cmd,None,None,False,0x400|0x4000,block,str(Q/'app'),C.byref(s),C.byref(pi)): raise C.WinError(C.get_last_error())
    t=time.time();log=r/'log.txt';end='TIMEOUT'
    while time.time()-t<timeout:
        time.sleep(.2)
        if k.WaitForSingleObject(pi.p,0)==0:
            c=W.DWORD();k.GetExitCodeProcess(pi.p,C.byref(c));end='EXIT %x'%c.value;break
        if log.exists() and log.read_text('utf8','replace').rstrip().endswith('DONE'):end='ok';break
    # On a busy computer this takes seconds, and the next run in this slot would find "one is open already" and quit.
    t1=time.time();k.TerminateProcess(pi.p,0);gone=k.WaitForSingleObject(pi.p,30000)==0
    if time.time()-t1>2 or not gone: end+=f' (gone after {time.time()-t1:.1f} s)' if gone else ' (still there)'
    return end,round(time.time()-t,1),(log.read_text('utf8','replace') if log.exists() else '')
if __name__=='__main__':
    sys.stdout.reconfigure(encoding='utf8')
    import guard;before=guard.real()
    a,b,c=run(int(sys.argv[1]),sys.argv[2],open(sys.argv[3],encoding='utf8').read(),books=sys.argv[4].split(',') if len(sys.argv)>4 else ('QaA',))
    print(a,b);print(c);guard.check(before)
