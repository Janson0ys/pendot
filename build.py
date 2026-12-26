"""build.py [out.dll]      compile the plugin, by default into build/plugins/generic/snpendot.dll
build.py --install        put that DLL into plugins/ and Select/plugins/ and make the launchers again
The launcher only accepts the DLL it was made for, so the two always change together."""
import hashlib,os,pathlib,subprocess,sys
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
    subprocess.run([LL/'clang++.exe',*FLAGS,'-shared',*INC,'pendot.cpp',f"-L{D/'lib'}",'-lQt6Widgets','-lQt6Gui','-lQt6Core','-luser32','-o',str(out)],cwd=P,env=ENV,check=True)
    print('built',out,out.stat().st_size)
def install():
    data=BUILT.read_bytes();pin=hashlib.sha256(data).hexdigest().upper()
    for root in (P,P/'Select'):
        (root/'plugins'/'generic'/'snpendot.dll').write_bytes(data)
        src=(root/'StartDot.cs').read_text('utf-8-sig');assert src.count('PIN_HASH')==1
        cs=root/'StartDot.build.cs';cs.write_bytes(b'\xef\xbb\xbf'+src.replace('PIN_HASH',pin).encode('utf8'))
        subprocess.run([CSC,'/nologo','/target:winexe','/platform:x64','/codepage:65001','/optimize+','/r:System.Windows.Forms.dll',
                        f'/win32icon:{root/"SpeedyNote.ico"}',f'/out:{root/"SpeedyNote 圆点试用.exe"}',str(cs)],check=True)
        print('installed',root,pin[:12])
if sys.argv[1:]==['--install']: install()
else: compile_plugin(pathlib.Path(sys.argv[1]).resolve() if sys.argv[1:] else BUILT)
