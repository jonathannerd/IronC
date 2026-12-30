"""Exercise a self-built ELF compiler, assembler and linker on acceptance inputs.

This is a separate emulator harness. The original acceptance runner needs a
hosted platform. Every guest file and diagnostic is checked in memory.
"""
from pathlib import Path
import re
import sys
import tempfile
from elf_runner import emulate
from virtual_files import guest, VirtualFiles

root = Path(__file__).resolve().parents[1]
stage = Path(sys.argv[1]).resolve()
compiler, assembler, linker = [stage/name for name in ("ironc", "iron-as", "iron-ld")]
headers = {p.relative_to(root).as_posix():p.read_bytes() for directory in ("include","acceptance")
           for p in (root/directory).rglob("*.h")}
groups = {int(p.name[:2]): p for p in (root/"acceptance").glob("??_*")}
cases = [
    (1,"answer",42),(1,"another",117),(2,"arithmetic",0),(2,"calls",144),
    (2,"loops",120),(2,"scopes",100),(2,"short_circuit",7),(3,"pointers",0),
    (3,"queens",92),(3,"string",0),(3,"caller callee",0),(4,"board main",0),
    (4,"macros",42),(5,"dispatch",42),(5,"conversions",0),(5,"varargs",36),
    (5,"mixed",0),(6,"effects",0),(6,"fold",217)]
negative = [(1,"missing_semi"), (2,"unknown_name"), (2,"bad_break"), (5,"const_write")]

def source(level,name):
    f=groups[level]/(name+".c")
    path=f.relative_to(root).as_posix()
    return path,{**headers,path:f.read_bytes()}

def check(level,names,expected,level_flag):
    parts={"start.o":(stage/"start.o").read_bytes()}
    for name in names.split():
        path,files=source(level,name)
        flags=[level_flag,"--verify-each",path]
        obj=guest(compiler,["-c",*flags,"-o","unit.o"],files,"unit.o")
        asm=guest(compiler,["-S",*flags,"-o","unit.s"],files,"unit.s")
        external=guest(assembler,["unit.s","-o","unit.o"],{"unit.s":asm},"unit.o")
        assert obj==external,(name,"integrated vs standalone")
        parts[name+".o"]=external
    parts["libiron.a"]=(stage/"libiron.a").read_bytes()
    data=guest(linker,[*parts,"-o","demo"],parts,"demo")
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        exe=Path(tmp)/"demo"
        exe.write_bytes(data)
        fs=VirtualFiles({})
        rc=emulate(exe,["demo"],fs=fs)
        output=b"IronC\n" if names=="string" else b""
        assert (rc,fs.stdout,fs.stderr)==(expected,output,b""),(names,level_flag,rc,fs.stdout,fs.stderr)

for level_flag in ("-O0","-O1"):
    for group,names,want in cases:
        check(group,names,want,level_flag)
    for group,name in negative:
        path,files=source(group,name)
        fs=VirtualFiles({**files,"kept.o":b"original"})
        before={k:bytes(v) for k,v in fs.files.items()}
        rc=emulate(compiler,["ironc",level_flag,"-c",path,"-o","kept.o"],fs=fs)
        assert rc==1 and not fs.stdout and re.search(rb":\d+:\d+: error:",fs.stderr),fs.stderr
        assert fs.files==before and not fs.dirs and not fs.fd
    print(stage.name,level_flag,len(cases),"ELF runs,",len(negative),"diagnostics with preserved output",flush=True)
path,files=source(6,"fold")
before=guest(compiler,["--emit-ir","-O0",path,"-o","before"],files,"before")
after=guest(compiler,["--emit-ir","-O1",path,"-o","after"],files,"after")
assert b"*.i32" in before and b"999" in before
assert b"*.i32" not in after and b"999" not in after and b"const.i32 200" in after
print("ELF compiler IR fold and branch elimination passed")
for epoch,expected in [("0", b"Jan  1 1970"), ("2147483648", b"Jan 19 2038"), ("-1", None)]:
    fs=VirtualFiles({"time.c":b'char date[] = __DATE__;\n', "result":b"original"})
    rc=emulate(compiler,["ironc","-E","time.c","-o","result"],fs=fs,
               env={"SOURCE_DATE_EPOCH":epoch})
    assert not fs.fd and not fs.dirs and not fs.stdout
    result=fs.files["/work/result"]
    if expected:
        assert rc==0 and expected in result and not fs.stderr,(rc,result,fs.stderr)
    else:
        assert rc==1 and b"SOURCE_DATE_EPOCH" in fs.stderr and result==b"original"
print("ELF compiler SOURCE_DATE_EPOCH passed two dates and one rejection")

# The freestanding driver must stage both outputs and release
# every handle, including when replacing a pre-existing dependency file.
dep_inputs={**headers,'src/a.c':b'#include "item.h"\n#include <stddef.h>\nint main(void){return ITEM;}\n',
            'src/item.h':b'#pragma once\n#define ITEM 42\n'}
expected=b'unit.o: src/a.c src/item.h\nsrc/item.h:\n'
assert guest(compiler,['-MM','-MP','-MT','unit.o','-MF','rule.d','src/a.c'],
             dep_inputs,'rule.d')==expected
obj=guest(compiler,['-c','-O1','src/a.c','-o','unit.o'],dep_inputs,'unit.o')
for previous in ({},{'unit.o':b'old object','unit.d':b'old rule'}):
    fs=VirtualFiles({**dep_inputs,**previous})
    rc=emulate(compiler,['ironc','-O1','-c','-MMD','-MP','src/a.c','-o','unit.o'],fs=fs)
    assert not rc and not fs.stdout and not fs.stderr,(rc,fs.stderr)
    assert not fs.fd and not fs.dirs
    final=VirtualFiles({**dep_inputs,'unit.o':obj,'unit.d':expected})
    assert fs.files==final.files,fs.files.keys()
fs=VirtualFiles({**dep_inputs,'unit.o':b'old object','unit.d':b'old rule',
                 'src/item.h':b'#define ITEM !!!\n'})
before={k:bytes(v) for k,v in fs.files.items()}
rc=emulate(compiler,['ironc','-c','-MD','src/a.c','-o','unit.o'],fs=fs)
assert rc==1 and fs.stderr and not fs.stdout
assert fs.files==before and not fs.fd and not fs.dirs
print("ELF Make rules, fresh and replaced dependency pairs and failed compilation passed")

# Use every search group in a freestanding compile, including an
# explicitly supplied system header while bundled headers are disabled.
option_inputs={
    'src/main.c':b'#include "a.h"\n#include <b.h>\n#include <c.h>\nint main(void){return RESULT;}\n',
    'conf.h':b'#if X != 10\n#error wrong\n#endif\n#define SUM (X+A+B+C)\nnot c syntax\n',
    'force.h':b'#define RESULT SUM\n',
    'q/a.h':b'#define A 10\n',
    'inc/b.h':b'#define B 20\n',
    'sys/c.h':b'#define C 2\n'}
args=['-nostdinc','-include','force.h','-imacros','conf.h','-DX=9','-UX','-DX=10',
      '-iquote','q','-isystem','sys','-Iinc','src/main.c']
assert guest(compiler,['-MM',*args,'-o','rule.d'],option_inputs,'rule.d')==(
    b'main.o: src/main.c conf.h force.h q/a.h inc/b.h\n')
for level in ('-O0','-O1'):
    flags=[level,'--verify-each','-c']
    obj=guest(compiler,[*flags,*args,'-o','t.o'],option_inputs,'t.o')
    direct={'src/main.c':b'int main(void){return (10+10+20+2);}\n'}
    assert obj==guest(compiler,[*flags,'src/main.c','-o','t.o'],direct,'t.o')
print('ELF forced includes, macro order and filtered dependencies passed at both levels')
