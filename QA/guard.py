"""Fingerprint of the real SpeedyNote's settings and library, to prove that a test run left them alone."""
import hashlib,os,pathlib,winreg
COPY='SpeedyNQB' if '.claude' in pathlib.Path(__file__).resolve().parts else 'SpeedyNQA'   # worktrees test beside the main folder
def real():
    out={}
    def walk(path):
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,path) as g:
            i=0
            while True:
                try: n,v,t=winreg.EnumValue(g,i)
                except OSError: break
                out[path+'\\'+n]=repr((t,v));i+=1
            subs=[winreg.EnumKey(g,i) for i in range(winreg.QueryInfoKey(g)[0])]
        for x in subs: walk(path+'\\'+x)
    try: walk('Software\\SpeedyNote')
    except OSError: pass
    for v in ('APPDATA','LOCALAPPDATA'):
        for p in (pathlib.Path(os.environ[v])/'SpeedyNote').rglob('*'):
            if p.is_file(): out[str(p)]=hashlib.sha256(p.read_bytes()).hexdigest()
    return out
def check(before):
    now=real();bad=[k for k in sorted(set(before)|set(now)) if before.get(k)!=now.get(k)]
    if bad: print('FAIL real SpeedyNote settings changed (by this run, or by you using it meanwhile):',*bad[:12],sep='\n     - ')
    else: print('real settings untouched')
    return not bad
