"""Only remap three HKeys in the existing SpeedyNote application profile."""
import sys, runpy, hashlib
from pathlib import Path
root=Path(__file__).resolve().parent
study=root.parent.parent
lib=runpy.run_path(str(study.parent/'B830-ink-20261226-01'/'profile'/'huion_profile.py'))
check,read,encode,compare=(lib[k] for k in ('check','read','encode','compare'))
orig=(root/'backup'/'before.dt').read_bytes()
check(hashlib.sha256(orig).hexdigest()=='50c24355ebf32bee41a1412b408b3bd2cbbb7cd8506bff437d30977adcd56889','baseline changed')
data=read(orig)
device=data['HUION_T22B']
old=encode(device).encode()
matches=[app for app in device['Apps'] if app['AppPath']==(study/'v2.0.0-alpha1'/'{app}'/'speedynote.exe').as_posix().lower()]
check(len(matches)==1,'profile not unique')
keys=matches[0]['KeyGroup']['0']['HKeys']
for n,prior,code in [(0,[160,83],118),(3,[162,160,65],119),(4,[67],120)]:
    key=keys['key'+str(n)]
    check(key['Keys']==prior,'unexpected key '+str(n))
    lib['shortcut'](key,(3,[162,160,code]))
check(orig.count(old)==1,'serialization changed')
new=orig.replace(old,encode(device).encode(),1)
compare(data,read(new))
candidate=root/'buttons.dt'
if sys.argv[1]=='prepare':
    with candidate.open('xb') as f:f.write(new)
compare(data,read(candidate.read_bytes()))
if sys.argv[1]=='verify':
    compare(data,read(lib['LIVE'].read_bytes()))
    print('verified entire live driver database; only SpeedyNote board keys 1, 4 and 5 changed')
print('SHA256',hashlib.sha256(new).hexdigest())
for n in range(6):print(n+1,keys['key'+str(n)]['Keys'])

