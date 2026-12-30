"""Build the real compiler with its own dependency rules in a disposable tree."""
from pathlib import Path
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1]).resolve()
cc=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/'ironc'
make=shutil.which('make')
if not make:
    sys.exit(77)
manifest=json.loads((build/'compile_commands.json').read_text())
units={Path(row['file']).relative_to(root).as_posix():
       [a for a in shlex.split(row['command']) if a.startswith(('-D','-I'))]
       for row in manifest if 'CMakeFiles/ironc.dir/' in row['command']}
objects={path:Path(path).stem+'.o' for path in units}
assert units and len(set(objects.values()))==len(units)
flags=['-O1','-fintegrated-as','--verify-each']

def command(*args):
    return '\t@'+shlex.join(map(str,args)).replace('$','$$')+'\n'

def run(*args,status=0):
    env={k:v for k,v in os.environ.items() if k not in ('MAKEFLAGS','MAKEFILES','MFLAGS')}
    p=subprocess.run(args,cwd=work,env=env,timeout=90,capture_output=True)
    assert p.returncode==status and not p.stderr,(args,p)
    return p.stdout.decode().splitlines()

def rebuild(expected,*options):
    lines=run(make,'-s','-j2',*options)
    assert sorted(lines)==sorted(expected),(expected,lines)
    assert not list(work.glob('.ironc.*'))

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work=Path(tmp)
    shutil.copytree(root/'src',work/'src')
    script='.SUFFIXES:\nironc: '+' '.join(objects.values())+'\n'
    script+=command(cc,*objects.values(),'-o','ironc')
    for path,obj in objects.items():
        script+=f'{obj}: {path}\n\t@echo {obj}\n'
        script+=command(cc,*flags,'-MMD','-MP',*units[path],'-c',path,'-o',obj)
    script+='-include '+' '.join(Path(obj).stem+'.d' for obj in objects.values())+'\n'
    (work/'Makefile').write_text(script)
    rebuild(objects.values())
    baseline={p.name:p.read_bytes() for p in work.iterdir() if p.is_file()}
    rebuild([])
    affected=[obj for path,obj in objects.items() if '#include "object.h"' in (work/path).read_text()]
    assert affected and len(affected)<len(units)
    rebuild(affected,'-W','src/object.h')
    rebuild(objects.values(),'-W','src/iron.h')
    rebuild([])
    for name,data in baseline.items():
        assert (work/name).read_bytes()==data,name
    compiler=work/'ironc'
    assert not run(compiler,*flags,'-MMD','-MP','-c',root/'acceptance/03_memory/queens.c',
                   '-o','queens.o')
    assert (work/'queens.d').read_text().startswith('queens.o: ')
    assert not run(compiler,'queens.o','-o','queens')
    assert not run(work/'queens',status=92)
    print(len(units),'compiler units, clean rebuilds skipped, object.h rebuilt',len(affected),
          'units, iron.h rebuilt all, identical outputs and rebuilt compiler queens 92')
