"""Only remap tablet key 3 and pen buttons in the existing SpeedyNote application profile."""
import sys, runpy, hashlib
from pathlib import Path
root=Path(__file__).resolve().parent
study=root.parent.parent
lib=runpy.run_path(str(study.parent/'B830-ink-20261226-01'/'profile'/'huion_profile.py'))
check,read,encode,compare=(lib[k] for k in ('check','read','encode','compare'))
orig=(root/'backup'/'before.dt').read_bytes()
check(hashlib.sha256(orig).hexdigest()=='d06a6cabe187d290c2af07de81b0599be98f6e0608373959f4eebabfb3d42e1a','baseline changed')
data=read(orig)
device=data['HUION_T22B']
old=encode(device).encode()
matches=[app for app in device['Apps'] if app['AppPath']==(study/'v2.0.0-alpha1'/'{app}'/'speedynote.exe').as_posix().lower()]
check(len(matches)==1,'profile not unique')
keys=matches[0]['KeyGroup']['0']['HKeys']
check(keys['key2']['Keys']==[162,76],'expected Ctrl+L')
lib['shortcut'](keys['key2'],(4,[164,9]))
pens=device['DPens']['PenID_0']['speedynote']['Keys']
for key,exe,code in [('key1','PenEraser.exe',116),('key2','PenLasso.exe',117)]:
    b=pens[key]
    check(b['EKFunc']==8 and b['AppPath'].endswith('/'+exe),'pen mapping changed')
    b['EKFunc']=1
    b['AppPath']=''
    lib['shortcut'](b,(3,[162,160,code]))
check(orig.count(old)==1,'serialization changed')
new=orig.replace(old,encode(device).encode(),1)
compare(data,read(new))
candidate=root/'buttons.dt'
if sys.argv[1]=='prepare':
    with candidate.open('xb') as f:f.write(new)
compare(data,read(candidate.read_bytes()))
if sys.argv[1]=='verify':
    compare(data,read(lib['LIVE'].read_bytes()))
    print('verified entire live driver database; only SpeedyNote board key 3 and both pen actions changed')
print('SHA256',hashlib.sha256(new).hexdigest())
for n in range(6):print(n+1,keys['key'+str(n)]['Keys'])

print("pen",pens["key1"]["Keys"],pens["key2"]["Keys"])

