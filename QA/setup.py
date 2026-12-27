"""setup.py : copy SpeedyNote, make renamed copies for testing, build the probe.   setup.py clean : remove all of that again.
The copies share neither the single-instance key nor the settings with the real program."""
import os,re,sys,pathlib,shutil,subprocess,winreg
from guard import COPY
Q=pathlib.Path(__file__).resolve().parent;P=Q.parent;app=Q/'app'
def wipe(path):
    assert path.startswith('Software\\'+COPY)
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,path) as g: subs=[winreg.EnumKey(g,i) for i in range(winreg.QueryInfoKey(g)[0])]
    except OSError: return
    for x in subs: wipe(path+'\\'+x)
    winreg.DeleteKey(winreg.HKEY_CURRENT_USER,path)
def clean():
    for n in range(1,8):
        wipe('Software\\%s%d'%(COPY,n))
        for v in ('APPDATA','LOCALAPPDATA'):
            d=pathlib.Path(os.environ[v])/f'{COPY}{n}'
            if d.exists(): shutil.rmtree(d)
    for d in ('app','runs','probe','__pycache__'):
        if (Q/d).exists(): shutil.rmtree(Q/d)
def copies():
    shutil.copytree(P.parent/'v2.0.0-alpha1'/'{app}',app)
    b=(app/'speedynote.exe').read_bytes();u='SpeedyNote'.encode('utf-16le')
    for n in range(1,8):
        t=f'{COPY}{n}'
        c=b.replace(b'\0SpeedyNote_SingleInstance\0',b'\0'+t.encode()+b'_SingleInstance\0');assert c!=b
        # Every whole-word name counts, whatever byte stands before it: two of them follow numeric constants.
        # Missing those made the copies write into the real program's settings.
        c=re.sub(rb'(?<![A-Za-z0-9_.])SpeedyNote(?=\0)',t.encode(),c)
        c=re.sub(rb'(?<![A-Za-z0-9_.]\0)'+re.escape(u)+rb'(?=\0\0)',t.encode('utf-16le'),c);assert len(c)==len(b)
        left=[m.start() for m in re.finditer(rb'SpeedyNote\0|'+re.escape(u)+rb'\0\0',c)]
        assert not left,('real name still in the copy',[c[i-24:i+24] for i in left])
        if n==7:   # this one takes "is Windows dark" from its own settings
            k=rb'HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize';assert k in c
            c=c.replace(k,(rb'HKEY_CURRENT_USER\Software\%s7\App\Dark'%COPY.encode()).ljust(len(k),b'x'))
        (app/('sn%d.exe'%n)).write_bytes(c)
def probe():
    D=P/'sdk'/'clang64';I=D/'include'/'qt6';o=Q/'probe'/'generic';o.mkdir(parents=True)
    ll=next((P/'sdk').glob('llvm-mingw-*'))/'bin'
    e=dict(os.environ,PATH=f"{app};{ll};{os.environ['PATH']}")
    inc=[f'-I{I}']+[f'-I{I/m}{x}' for m in ('QtCore','QtGui','QtWidgets') for x in ('',r'\6.12.1',r'\6.12.1'+'\\'+m)]
    subprocess.run([D/'share/qt6/bin/moc.exe',*inc,'probe.cpp','-o',Q/'probe'/'probe.moc'],cwd=Q,env=e,check=True)
    subprocess.run([ll/'clang++.exe','-std=c++20','-w','-O2','-DQT_NO_DEBUG','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00','-fno-exceptions','-fno-rtti','-Wl,-s','-shared',*inc,f"-I{Q/'probe'}",'probe.cpp',f"-L{D/'lib'}",'-lQt6Widgets','-lQt6Gui','-lQt6Core','-luser32','-lgdi32','-o',o/'qaprobe.dll'],cwd=Q,env=e,check=True)
if sys.argv[1:]==['probe']: shutil.rmtree(Q/'probe',True);probe()
else:
    clean()
    if sys.argv[1:]!=['clean']: copies();probe();print('ready')
