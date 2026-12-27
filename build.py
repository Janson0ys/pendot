"""build.py [out.dll]      compile the plugin, by default into build/plugins/generic/snpendot.dll
build.py --install        put that DLL into plugins/ and make the launcher again
build.py --pack VERSION   zip what other people need into build/PenDot-VERSION-win-x64.zip
The launcher only accepts the DLL it was made for, so the two always change together."""
import hashlib,os,pathlib,subprocess,sys,zipfile
P=pathlib.Path(__file__).resolve().parent;D=P/'sdk'/'clang64';I=D/'include'/'qt6'
LL=next(p for p in (P/'sdk').glob('llvm-mingw-*') if p.is_dir())/'bin'
ENV=dict(os.environ,PATH=os.pathsep.join([str(P.parent/'v2.0.0-alpha1'/'{app}'),str(LL),os.environ['PATH']]))   # moc needs the Qt DLLs of SpeedyNote
INC=[f'-I{I}']+[f'-I{I/m}{x}' for m in ('QtCore','QtGui','QtWidgets') for x in ('',r'\6.12.1',r'\6.12.1'+'\\'+m)]
FLAGS='-std=c++20 -Wall -Wextra -Wno-ignored-attributes -O2 -DQT_NO_DEBUG -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -fno-exceptions -fno-rtti -Wl,-s'.split()
CSC=r'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
BUILT=P/'build'/'plugins'/'generic'/'snpendot.dll'
def compile_plugin(out):
    out.parent.mkdir(parents=True,exist_ok=True)
    for f in [*P.glob('*.h'),P/'pendot.cpp']:
        if 'Q_OBJECT' in f.read_text('utf8'):
            subprocess.run([D/'share/qt6/bin/moc.exe',*INC,f.name,'-o',f.stem+'.moc'],cwd=P,env=ENV,check=True)
    subprocess.run([LL/'clang++.exe',*FLAGS,'-shared',*INC,'pendot.cpp',f"-L{D/'lib'}",'-lQt6Widgets','-lQt6Gui','-lQt6Core','-luser32','-lgdi32','-o',str(out)],cwd=P,env=ENV,check=True)
    print('built',out,out.stat().st_size)
LAUNCHER='SpeedyNote 圆点试用.exe'
DLL=P/'plugins'/'generic'/'snpendot.dll'
def source(data):
    src=(P/'StartDot.cs').read_text('utf-8-sig')
    if src.count('PIN_HASH')!=1: sys.exit('StartDot.cs must name PIN_HASH once')
    return b'\xef\xbb\xbf'+src.replace('PIN_HASH',hashlib.sha256(data).hexdigest().upper()).encode('utf8')
def install():
    data=BUILT.read_bytes();cs=P/'StartDot.build.cs';new=P/'build'/'launcher.exe';cs.write_bytes(source(data))
    subprocess.run([CSC,'/nologo','/target:winexe','/platform:x64','/codepage:65001','/optimize+','/r:System.Windows.Forms.dll','/r:System.Drawing.dll',
                    f'/win32icon:{P/"SpeedyNote.ico"}',f'/out:{new}',str(cs)],check=True)
    if not DLL.exists() or DLL.read_bytes()!=data: DLL.write_bytes(data)   # a running SpeedyNote keeps it locked
    os.replace(new,P/LAUNCHER)
    print('installed',hashlib.sha256(data).hexdigest().upper()[:12])
def pack(version):
    if (P/'StartDot.build.cs').read_bytes()!=source(DLL.read_bytes()) or (P/LAUNCHER).stat().st_mtime<(P/'StartDot.build.cs').stat().st_mtime:
        sys.exit('launcher, plugin and StartDot.cs do not match: run build.py --install first')
    out=P/'build'/f'PenDot-{version}-win-x64.zip'
    with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
        for f in (LAUNCHER,'先看这里.txt','使用说明.md','LICENSE','THIRD_PARTY.md','plugins/generic/snpendot.dll'):
            z.write(P/f,f'PenDot/{f}')
    print('packed',out,out.stat().st_size)
if sys.argv[1:]==['--install']: install()
elif sys.argv[1:2]==['--pack']: pack(sys.argv[2])
else: compile_plugin(pathlib.Path(sys.argv[1]).resolve() if sys.argv[1:] else BUILT)
