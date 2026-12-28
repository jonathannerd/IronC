"""Use the CMake translation-unit manifest. No object is reused across runs."""
import argparse
import json
import platform
import shlex
import subprocess
import tempfile
import sys
from pathlib import Path

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser()
parser.add_argument('build', type=Path, nargs='?', default=Path('build'))
parser.add_argument('--mixed', nargs='+', help='replace selected units only, by stem')
parser.add_argument('--stages', type=int, default=3)
parser.add_argument('--flag', action='append', default=[])
parser.add_argument('--verify',action='store_true')
args=parser.parse_args()
if args.verify and (args.mixed or args.stages!=3):
    parser.error('--verify requires a full three-stage build')
build=args.build.resolve()
commands=json.loads((build/'compile_commands.json').read_text())
units=[(Path(row['file']),[a for a in shlex.split(row['command']) if a.startswith(('-I','-D'))])
       for row in commands if 'CMakeFiles/ironc.dir/' in row['command']]
assert units and len(set(f.stem for f,_ in units))==len(units)
if args.mixed:
    assert set(args.mixed) <= {f.stem for f,_ in units}
dest=Path(tempfile.mkdtemp(prefix='bootstrap-',dir=build))
print(dest,flush=True)
log=(dest/'commands.log').open('w')
def run(*cmd):
    cmd=list(map(str,cmd))
    print(shlex.join(cmd),file=log,flush=True)
    return subprocess.run(cmd,cwd=root,timeout=60).returncode==0

compiler=build/'ironc'
for n in range(1,2 if args.mixed else args.stages+1):
    stage=dest/('mixed' if args.mixed else f'stage{n}')
    stage.mkdir()
    objects=[]
    passed=attempted=0
    for file,flags in units:
        obj=stage/(file.stem+'.o')
        if args.mixed and file.stem not in args.mixed:
            tool=[root/'scripts/clang-x86' if platform.system()=='Darwin' else 'cc','-std=c17']
        else:
            tool=[compiler,*args.flag]
            attempted+=1
        if run(*tool,*flags,'-c',file,'-o',obj) and obj.stat().st_size:
            objects.append(obj)
            if tool[0]==compiler:
                passed+=1
    print(f'{stage.name}: {passed}/{attempted} IronC objects, manifest {len(units)}',flush=True)
    if len(objects)!=len(units) or not run(compiler,*objects,'-o',stage/'ironc'):
        raise SystemExit(1)
    compiler=stage/'ironc'
    if not run(compiler,*args.flag,'acceptance/03_memory/queens.c','-o',stage/'queens'):
        raise SystemExit(1)
    result=subprocess.run([stage/'queens'],capture_output=True,timeout=10)
    assert (result.returncode,result.stdout,result.stderr)==(92,b'',b''),result
    print(f'{stage.name}: queens 92',flush=True)
print(dest)

if args.verify:
    subprocess.run([sys.executable,root/'scripts/verify.py',dest],check=True)
