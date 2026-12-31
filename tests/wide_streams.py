"""Run the same oriented stream operations in libSystem/libc and libiron."""
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
cc = Path(sys.argv[3]).resolve() if len(sys.argv)>3 else build/'ironc'
if platform.system()=='Linux' and platform.machine()=='x86_64':
    prefix = []
elif shutil.which('qemu-x86_64'):
    prefix = ['qemu-x86_64']
elif (root/'build/emulator/unicorn').is_dir():
    prefix = [sys.executable,root/'scripts/elf_runner.py','--files']
else:
    sys.exit(77)

def run(*args, expected=b''):
    r = subprocess.run(args,cwd=work,timeout=30,capture_output=True)
    assert (r.returncode,r.stdout,r.stderr)==(0,expected,b''),(args,r.returncode,r.stdout[:200],r.stderr[:400])

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work = Path(tmp)
    exe = work/'streams'
    for name,expected in [('wide_streams',b''), ('wide_file_format',b'[42]\n')]:
        source = root/'tests'/(name+'.c')
        run(ref,'-std=c17','-pedantic-errors',source,'-o',exe)
        run(exe,expected=expected)
        for level in ('-O0','-O1'):
            flags = [cc,level,'--verify-each','-fintegrated-as']
            run(*flags,source,'-o',exe)
            run(exe,expected=expected)
            run(*flags,'-DTEST_ASCII','--linux-static','--ld='+str(build/'iron-ld'),source,
                build/'libiron.a','-o',exe)
            run(*prefix,exe,expected=expected)
            print(level,name,'hosted and Linux checks passed')
