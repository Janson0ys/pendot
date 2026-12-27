"""par.py <scenarios.py>: run a dict S of scenarios, each in its own process, 6 at a time."""
import re,sys,subprocess,pathlib,time,json,runpy,tempfile
Q=pathlib.Path(__file__).resolve().parent;sys.stdout.reconfigure(encoding='utf8')
if len(sys.argv)<2 or not sys.argv[1].endswith('.py'):sys.argv.insert(1,str(Q/'cases.py'))
ns=runpy.run_path(sys.argv[1]);S=ns['S'];a2=[a for a in sys.argv[2:] if a[0]!='-'];only=a2[0].split(',') if a2 else None
N=6;S={n:S[n] for n in sorted(S,key=lambda n:-('lock' in str(S[n]))) };todo=[x for x in S if not only or any(x.startswith(o) for o in only)];slots=list(range(1,N+1));night=[7];live={};out={}
import guard;before=guard.real()
t0=time.time()
one='''import sys,json;sys.path.insert(0,%r);from run import run;j=json.loads(sys.stdin.buffer.read().decode('utf8'));sys.stdout.reconfigure(encoding='utf8')
r=run(j.pop('slot'),j.pop('name'),j.pop('script'),**j);print(r[0],r[1]);print(r[2])'''%str(Q)
while todo or live:
    while True:
        n=next((n for n in todo if (night if isinstance(S[n],dict) and S[n].get('dark') else slots)),None)
        if n is None: break
        todo.remove(n);v=S[n];v=dict(script=v) if isinstance(v,str) else dict(v)
        v.pop('check',None);v.pop('ends',None);v.update(slot=(night if v.pop('dark',False) else slots).pop(0),name=n);sl=v['slot']
        f=tempfile.TemporaryFile()   # a pipe would fill up with a long log and hang
        p=subprocess.Popen([sys.executable,'-c',one],stdin=subprocess.PIPE,stdout=f,stderr=subprocess.STDOUT);p.stdin.write(json.dumps(v).encode());p.stdin.close();live[n]=(p,sl,f)
    for n,(p,sl,f) in list(live.items()):
        if p.poll() is not None:
            f.seek(0);out[n]=f.read().decode('utf8','replace');(night if sl==7 else slots).append(sl);del live[n]
    time.sleep(.1)
quiet='-q' in sys.argv
for n in S:
    if n not in out: continue
    v=S[n];o=out[n].replace('\r','');bad=[]
    if isinstance(v,dict) and v.get('check'):
        try: bad=v['check'](Q/'runs'/n,o) or []
        except Exception as ex: bad=['check error '+repr(ex)]
    if not o.startswith(v.get('ends','ok') if isinstance(v,dict) else 'ok'): bad.append('run ended: '+o.split('\n')[0])
    print('NOTE' if 'note' in bad and not any(re.match('ERR|FAIL|ABORT|run ended',b) for b in bad) else 'PASS' if not bad else 'FAIL',n,o.split('\n')[0])
    for b in bad: print('     -',b)
    if '-v' in sys.argv or (bad and '-l' in sys.argv): print(o)
guard.check(before)
print('total',round(time.time()-t0,1),'s')
