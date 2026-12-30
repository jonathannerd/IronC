"""Build a freestanding Linux library and verify its C components on the host."""
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else root/'build'
cc=build/'ironc'
assembler=build/'iron-as'
ld=build/'iron-ld'
runner=shutil.which('qemu-x86_64')
prefix=[runner] if runner else []
if not runner and (root/'build/emulator/unicorn').is_dir():
    runner='Unicorn CPU emulation with write/exit/memory hooks'
    prefix=[sys.executable,root/'scripts/elf_runner.py']
linux=platform.system()=='Linux' and platform.machine()=='x86_64'
def run(*cmd,output=b''):
    r=subprocess.run(cmd,cwd=work,capture_output=True,timeout=30)
    assert (r.returncode,r.stdout,r.stderr)==(0,output,b''),(cmd,r)

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work=Path(tmp)
    lib=work/'libiron.a'
    flags=['-fintegrated-as','-O1','--verify-each']
    parts=[root/'runtime/string.c',root/'runtime/io.c',root/'runtime/sort.c']
    for part in parts+[root/'runtime/heap.c',root/'runtime/math.c',root/'runtime/format.c',root/'runtime/files.c',root/'runtime/convert.c',root/'runtime/exit.c',root/'runtime/calendar.c',root/'runtime/process.c',root/'runtime/scan.c']:
        extra=['-DIRON_ASM_STRING'] if part.name=='string.c' else []
        run(cc,*flags,*extra,'--target=x86_64-linux-gnu','-c',part,'-o',part.stem+'.o')
    run(assembler,root/'runtime/linux.s','-o','system.o')
    run(assembler,root/'runtime/memory.s','-o','memory.o')
    run(ld,'--archive','system.o','memory.o','string.o','io.o','heap.o','math.o','format.o','files.o','convert.o','exit.o','sort.o','calendar.o','process.o','scan.o','-o',lib)
    for source,expected in [('tests/format.c',b'4294967295 00AB test -19\n'),('tests/heap.c',b'heap ok\n'),('tests/runtime.c',b'hello\n'),('examples/queens.c',b'1 0 0 2 10 4 40 92\n'),
                            ('acceptance/03_memory/string.c',b'IronC\n'),('tests/characters.c',b''),('tests/byteops.c',b''),('tests/widths.c',b''),('tests/context.c',b''),('tests/sorting.c',b'')]:
        path=root/source
        demo=work/path.stem
        elf=work/(path.stem+'-linux')
        run(cc,*flags,path,*parts,'-o',demo)
        run(demo,output=expected)
        run(cc,*flags,'--linux-static',f'--ld={ld}',path,lib,'-o',elf)
        assert elf.read_bytes()[:7]==b'\x7fELF\2\1\1'
        if linux or runner:
            run(*([] if linux else prefix),elf,output=expected)
        if path.stem=='queens':
            os.replace(demo,build/'queens-demo')
            os.replace(elf,build/'queens-demo-linux')
    os.replace(lib,build/'libiron.a')
print('Ten host runs and ten standalone Linux links passed')
if not linux and not runner:
    print('Linux runtime execution blocked')

else:
    print('Executed 10 runtime ELF programs via','native Linux' if linux else runner)
