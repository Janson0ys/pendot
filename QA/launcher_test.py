"""launcher_test.py : the launcher as other people meet it, on an invisible desktop, with a renamed SpeedyNote (run setup.py first).
It is compiled from StartDot.cs with other names in it, so the installed SpeedyNote, its settings and a running one stay out of it."""
import ctypes as C,ctypes.wintypes as W,hashlib,os,pathlib,shutil,subprocess,sys,time,winreg
from guard import COPY
Q=pathlib.Path(__file__).resolve().parent;P=Q.parent;R=Q/'runs'/'launcher';NAME=COPY+'1'
KEY=r'Software\Microsoft\Windows\CurrentVersion\Uninstall'+f'\\{NAME}_is1'
u=C.WinDLL('user32',use_last_error=True);g=C.WinDLL('gdi32');k=C.WinDLL('kernel32',use_last_error=True);ps=C.WinDLL('psapi')
u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_void_p,C.c_void_p];u.PostMessageW.argtypes=[W.HWND,W.UINT,C.c_void_p,C.c_void_p]
for f in (u.GetDC,g.CreateCompatibleDC,g.CreateCompatibleBitmap,k.OpenProcess): f.restype=C.c_void_p
PROC=C.WINFUNCTYPE(W.BOOL,W.HWND,C.c_void_p)

def text(h):
    b=C.create_unicode_buffer(4000);u.SendMessageW(h,0x0D,4000,C.addressof(b));return b.value
def cls(h):
    b=C.create_unicode_buffer(200);u.GetClassNameW(h,b,200);return b.value
def children(h):
    out=[];u.EnumChildWindows(W.HWND(h),PROC(lambda c,_:out.append(c) or True),None);return out
def windows(pid):
    out=[]
    def each(h,_):
        p=W.DWORD();u.GetWindowThreadProcessId(W.HWND(h),C.byref(p))
        if p.value==pid and u.IsWindowVisible(W.HWND(h)) and cls(h)!='IME': out.append(h)
        return True
    def area(h): r=W.RECT();u.GetWindowRect(W.HWND(h),C.byref(r));return (r.right-r.left)*(r.bottom-r.top)
    u.EnumWindows(PROC(each),None);return sorted((h for h in out if area(h)>20000),key=area,reverse=True)   # without the little system ones
def words(pid): return ' '.join(' | '.join([text(h),*filter(None,map(text,children(h)))]) for h in windows(pid)).replace('\n',' ')
def wait(ready,seconds=12):
    end=time.time()+seconds
    while time.time()<end:
        x=ready()
        if x: return x
        time.sleep(.1)
def press(pid,label):
    for h in windows(pid):
        for c in children(h):
            if text(c)==label: u.PostMessageW(c,0xF5,None,None);return
    raise AssertionError('no button '+label)
def answer(pid,button):   # 4 retry, 2 cancel
    box=next(h for h in windows(pid) if cls(h)=='#32770');key=next(c for c in children(box) if cls(c)=='Button' and u.GetDlgCtrlID(W.HWND(c))==button)
    u.PostMessageW(key,0xF5,None,None)
def shot(h,name):
    from PIL import Image
    r=W.RECT();u.GetWindowRect(W.HWND(h),C.byref(r));w,t=r.right-r.left,r.bottom-r.top;s=u.GetDC(None)
    d=g.CreateCompatibleDC(C.c_void_p(s));b=g.CreateCompatibleBitmap(C.c_void_p(s),w,t);g.SelectObject(C.c_void_p(d),C.c_void_p(b));u.PrintWindow(W.HWND(h),C.c_void_p(d),2)
    head=(C.c_int32*10)(40,w,-t,1|32<<16);bits=C.create_string_buffer(w*t*4);g.GetDIBits(C.c_void_p(d),C.c_void_p(b),0,t,bits,head,0)
    Image.frombuffer('RGB',(w,t),bits,'raw','BGRX',0,1).save(R/(name+'.png'))
def running():
    """pid and path of the renamed SpeedyNote"""
    a=(W.DWORD*8192)();n=W.DWORD();ps.EnumProcesses(a,C.sizeof(a),C.byref(n))
    for pid in a[:n.value//4]:
        h=k.OpenProcess(0x1000,False,pid)
        if not h: continue
        b=C.create_unicode_buffer(1000);l=W.DWORD(1000);k.QueryFullProcessImageNameW(C.c_void_p(h),0,b,C.byref(l));k.CloseHandle(C.c_void_p(h))
        if b.value.lower().endswith('\\sn1.exe'): return pid,b.value
def plugin(pid):
    h=C.c_void_p(k.OpenProcess(0x410,False,pid));m=(C.c_void_p*1024)();n=W.DWORD();ps.EnumProcessModules(h,m,C.sizeof(m),C.byref(n));found=''
    for x in m[:n.value//8]:
        b=C.create_unicode_buffer(1000);ps.GetModuleFileNameExW(h,C.c_void_p(x),b,1000)
        if b.value.lower().endswith('snpendot.dll'): found=b.value
    k.CloseHandle(h);return found
def stop():
    while running():
        h=C.c_void_p(k.OpenProcess(0x100001,False,running()[0]));k.TerminateProcess(h,0);k.WaitForSingleObject(h,4000);k.CloseHandle(h)
def register(folder):
    if folder is None:
        try: winreg.DeleteKey(winreg.HKEY_CURRENT_USER,KEY)
        except OSError: pass
    else:
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER,KEY) as key: winreg.SetValueEx(key,'InstallLocation',0,winreg.REG_SZ,str(folder)+'\\')

def build(folder):
    s=(P/'StartDot.cs').read_text('utf8');sha=lambda f:hashlib.sha256(f.read_bytes()).hexdigest().upper()
    host=s[s.index('HostHash="')+10:][:64]
    for a,b in (('PIN_HASH',sha(P/'plugins/generic/snpendot.dll')),(host,sha(Q/'app'/'sn1.exe')),('"speedynote"','"sn1"'),('speedynote.exe','sn1.exe'),
                ('SpeedyNote_is1',NAME+'_is1'),('Path.Combine(folder,"SpeedyNote")',f'Path.Combine(folder,"{NAME}")'),(r'Programs\SpeedyNote',rf'Programs\{NAME}'),('LocalApplicationData),"PenDot"',f'LocalApplicationData),"{NAME}"')):
        assert a in s,a
        s=s.replace(a,b)
    (R/'t.cs').write_text(s,'utf-8-sig');(folder/'plugins'/'generic').mkdir(parents=True);shutil.copy(P/'plugins/generic/snpendot.dll',folder/'plugins/generic')
    subprocess.run([r'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe','/nologo','/target:winexe','/platform:x64','/codepage:65001','/r:System.Windows.Forms.dll','/r:System.Drawing.dll',f'/win32icon:{P/"SpeedyNote.ico"}',f'/out:{folder/"start.exe"}',str(R/'t.cs')],check=True)
def install(folder,exe):
    folder.mkdir(parents=True)
    for f in (Q/'app').rglob('*'):
        if f.is_file() and f.suffix!='.exe':
            to=folder/f.relative_to(Q/'app');to.parent.mkdir(parents=True,exist_ok=True);os.link(f,to)
    shutil.copy(exe,folder/'sn1.exe')

def tests():
    bad=[];own=pathlib.Path(os.environ['LOCALAPPDATA'])/NAME
    def check(name,ok,seen=''):
        print('ok  ' if ok else 'FAIL',name,'' if ok else '\n     - '+str(seen),flush=True)
        if not ok: bad.append(name)
    def start(folder,*args):
        p=subprocess.Popen([folder/'start.exe',*map(str,args)]);wait(lambda:p.poll() is not None or windows(p.pid) or running(),15);time.sleep(.3);return p
    def opened(name,folder,where):
        got=wait(running);dll=wait(lambda:plugin(got[0]),8) if got else ''
        check(name,got and pathlib.Path(got[1])==where/'sn1.exe' and pathlib.Path(dll or '.')==folder/'plugins'/'generic'/'snpendot.dll',(got,dll))
        return got and got[0]
    A=R/'下载 测试'/'PenDot';A.mkdir(parents=True);build(A);good=R/'我的 软件'/'SpeedyNote';old=R/'old';install(good,Q/'app'/'sn1.exe');install(old,P.parent/'v1.6.3'/'{app}'/'speedynote.exe')
    alone=R/'alone';alone.mkdir();shutil.copy(A/'start.exe',alone)
    p=start(alone);check('only the exe was unpacked','解压' in words(p.pid),words(p.pid));p.kill()
    mixed=R/'mixed';shutil.copytree(A,mixed);(mixed/'plugins/generic/snpendot.dll').write_bytes(b'x')
    p=start(mixed);check('exe and plugin from different downloads','不是同一版' in words(p.pid),words(p.pid));p.kill()

    p=start(A);check('nothing installed',all(x in words(p.pid) for x in ('没找到 SpeedyNote 2.0.0-alpha1','去下载','再找一次','自己选位置')),words(p.pid));shot(windows(p.pid)[0],'none')
    register(old);press(p.pid,'装好了，再找一次');time.sleep(.6)
    check('another version installed','是 1.6.3' in words(p.pid) and str(old) in words(p.pid),words(p.pid));shot(windows(p.pid)[0],'old')
    register(good);plain=subprocess.Popen([good/'sn1.exe']);wait(running);time.sleep(1)
    press(p.pid,'装好了，再找一次');wait(lambda:'已在运行' in words(p.pid))
    check('installed, and the installer opened the plain one','已在运行' in words(p.pid) and not plugin(plain.pid),words(p.pid));shot(windows(p.pid)[0],'busy')
    plain.kill();plain.wait();answer(p.pid,4);pid=opened('starts after retry',A,good)
    wait(lambda:windows(pid),10);time.sleep(2.5);shot(windows(pid)[0],'shelf')
    q=start(A);check('second double-click','已在运行' in words(q.pid),words(q.pid));answer(q.pid,2);check('cancel leaves it alone',wait(lambda:q.poll() is not None) and q.returncode==2 and running(),q.returncode);stop()

    note=R/'样例 笔记.snb';shutil.copytree(Q/'sample',note)
    p=start(A,note);pid=opened('a note dropped on the launcher',A,good)
    title=wait(lambda:next((text(h) for h in windows(pid) if 'BoardQA01' in text(h) or '样例' in text(h)),None),12);check('that note is open',title,words(pid))
    time.sleep(2);shot(windows(pid)[0],'note');stop()

    register(None);p=start(A);check('uninstalled again','没找到' in words(p.pid),words(p.pid));u.PostMessageW(windows(p.pid)[0],0x10,None,None)
    check('closing the window is not an error',wait(lambda:p.poll() is not None) and p.returncode==3 and not running(),p.returncode)
    def pick(p,file):
        press(p.pid,'自己选位置…');dlg=wait(lambda:next((h for h in windows(p.pid) if cls(h)=='#32770'),None));time.sleep(1)
        edit=next(c for c in children(dlg) if cls(c)=='Edit' and u.GetDlgCtrlID(W.HWND(u.GetParent(W.HWND(u.GetParent(W.HWND(c))))))==1148)
        b=C.create_unicode_buffer(str(file));u.SendMessageW(edit,0x0C,None,C.addressof(b));u.PostMessageW(dlg,0x111,1,None);time.sleep(1.2)
    p=start(A);pick(p,old/'sn1.exe');check('picked another version','是 1.6.3' in words(p.pid),words(p.pid))
    pick(p,good/'sn1.exe');opened('picked by hand',A,good);stop()
    start(A);opened('the choice is remembered',A,good);stop()
    moved=R/'moved';good.rename(moved);register(moved);start(A);opened('remembered place gone, installed place used',A,moved);stop()
    register('C:\\a|b<');(A/'speedynote-path.txt').write_text('?*|\n','utf8');p=start(A);check('nonsense in the registry is no crash','没找到' in words(p.pid),words(p.pid));p.kill()

    locked=R/'只读'/'PenDot';shutil.copytree(A,locked)
    for f in ('last-canvas.txt','speedynote-path.txt'): (locked/f).unlink(missing_ok=True)
    (locked/'preferences.ini').write_text('[draw]\nhold=false\n','utf8');register(moved)
    subprocess.run(['icacls',locked,'/deny','*S-1-1-0:(WD,AD)'],check=True,capture_output=True)
    start(locked);opened('launcher in a folder that takes no files',locked,moved);wait(lambda:(own/'last-canvas.txt').exists())
    check('settings kept in the own folder instead','hold=false' in (own/'preferences.ini').read_text('utf8') and not (locked/'last-canvas.txt').exists(),list(own.glob('*')));stop()
    subprocess.run(['icacls',locked,'/remove:d','*S-1-1-0'],check=True,capture_output=True)

    register(None);(A/'speedynote-path.txt').unlink();beside=A.parent/'v2.0.0-alpha1'/'{app}';beside.parent.mkdir();moved.rename(beside);start(A);opened('SpeedyNote unpacked beside it',A,beside);stop()
    print('FAILED: '+', '.join(bad) if bad else 'all passed',flush=True)

if sys.argv[1:]==['inside']:
    u.SetProcessDPIAware()
    sys.stdout=sys.stderr=open(R/'log.txt','w',encoding='utf8')
    try: tests()
    except BaseException as e:
        import traceback;traceback.print_exc();print('FAILED')
        subprocess.run(['taskkill','/F','/IM','start.exe'],capture_output=True)
    finally: stop();register(None);print('DONE',flush=True)
else:
    sys.stdout.reconfigure(encoding='utf8')
    if R.exists(): shutil.rmtree(R)
    (R/'lib').mkdir(parents=True);desk='pendot%d'%os.getpid()   # .NET shows no window on an invisible window station, a second desktop will do
    u.CreateDesktopW.restype=C.c_void_p;hold=u.CreateDesktopW(desk,None,None,0,0x1FF,None);assert hold
    class SI(C.Structure): _fields_=[('cb',W.DWORD),('r',W.LPWSTR),('desk',W.LPWSTR),('t',W.LPWSTR),('n',W.DWORD*8),('w',W.WORD*2),('p',C.c_void_p*4)]
    s=SI();s.cb=C.sizeof(SI);s.desk='winsta0\\'+desk;pi=(C.c_void_p*4)()
    os.environ.update(SN_PENDOT_APP=NAME,SN_PENDOT_LIBRARY=str(R/'lib'))
    if not k.CreateProcessW(None,C.create_unicode_buffer(f'"{sys.executable}" -X utf8 "{__file__}" inside'),None,None,False,0x08000000,None,str(Q),C.byref(s),C.byref(pi)): raise C.WinError(C.get_last_error())
    end=time.time()+110;log=R/'log.txt'
    while time.time()<end and not (log.exists() and log.read_text('utf8').endswith('DONE\n')): time.sleep(.3)
    k.TerminateProcess(C.c_void_p(pi[0]),0);out=log.read_text('utf8') if log.exists() else 'nothing ran';print(out);sys.exit('all passed' not in out)
