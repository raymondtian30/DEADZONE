"""R02 link probe: link build/tests with chosen objects removed and list the undefined symbols per object.

Run from the repo root after `make build/tests`:
  python3 -I docs/ogre/R02-link-probe.py noray                 # all objects, raylib not linked
  python3 -I docs/ogre/R02-link-probe.py drop gfx/World3D.o ...  # raylib linked, listed objects removed
Objects are taken from src/**/*.cpp (minus main.cpp), so stale objects in build/obj are ignored.
The probe writes its trial binary to $TMPDIR and changes no tracked file.
"""
import os
import subprocess,glob,re,collections,sys,json
fw=sum([['-framework',f] for f in 'OpenGL Cocoa IOKit CoreVideo QuartzCore CoreAudio AudioToolbox'.split()],[])
ray=subprocess.run(['brew','--prefix','raylib'],capture_output=True,text=True).stdout.strip()+'/lib/libraylib.a'
lib=sorted('build/obj/'+s[4:-4]+'.o' for s in glob.glob('src/**/*.cpp',recursive=True) if not s.endswith('/main.cpp'))
def link(objs,with_ray):
    r=subprocess.run(['c++','-o',os.path.join(os.environ.get('TMPDIR','/tmp'),'r02-probe')]+objs+['build/obj/tests/test_main.o']+([ray] if with_ray else [])+fw,capture_output=True,text=True)
    t=r.stderr
    blocks=re.findall(r'  "([^"]+)", referenced from:\n((?:      .*\n)+)',t)
    by=collections.defaultdict(set)
    for sym,refs in blocks:
        for m in re.findall(r'in (\S+?\.o)',refs): by[m].add(subprocess.run(['c++filt',sym.lstrip('_') if sym.startswith('__Z') else sym],capture_output=True,text=True).stdout.strip()[:110] if sym.startswith('__Z') else sym.lstrip('_'))
    return r.returncode,by,len(blocks)
mode=sys.argv[1]
if mode=='noray':
    rc,by,n=link(lib,False)
else:
    drop=set(sys.argv[2:])
    rc,by,n=link([o for o in lib if not any(o.endswith(d) for d in drop)],True)
print('rc',rc,'undefined',n)
for o,s in sorted(by.items()): print('##',o,len(s)); [print('   ',x) for x in sorted(s)]
