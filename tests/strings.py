"""Compare complete string-operation results with the external platform library."""
from pathlib import Path
import platform
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
cc = Path(sys.argv[3]).resolve() if len(sys.argv)>3 else build/'ironc'
if platform.system()=='Linux' and platform.machine()=='x86_64':
    prefix=[]
elif shutil.which('qemu-x86_64'):
    prefix=['qemu-x86_64']
elif (root/'build/emulator/unicorn').is_dir():
    prefix=[sys.executable,root/'scripts/elf_runner.py','--large']
else:
    sys.exit(77)

def run(*cmd,output=False):
    p=subprocess.run(cmd,cwd=work,timeout=60,capture_output=True)
    assert p.returncode==0 and not p.stderr,(cmd,p.returncode,p.stderr[:800])
    assert output or not p.stdout,(cmd,p.stdout[:120])
    return p.stdout

def compare(actual):
    assert len(actual)==len(expected),(len(actual),len(expected))
    if actual!=expected:
        i=next(i for i,(a,b) in enumerate(zip(actual,expected)) if a!=b)//4
        values=[struct.unpack_from('<i',buf,4*i)[0] for buf in (actual,expected)]
        raise AssertionError(('row and column', divmod(i,272), 'actual and reference',values))

with tempfile.TemporaryDirectory(dir=build) as folder:
    work = Path(folder)
    for name,size in (('string_ops',0), ('string_compare',512*272*4)):
        source=root/'tests'/(name+'.c')
        run(ref,'-std=c17','-fno-builtin',source,'-o','reference')
        expected=run(work/'reference',output=True)
        assert len(expected)==size
        for opt in ('-O0','-O1'):
            flags=[cc,'--verify-each','-fintegrated-as',opt,source]
            run(*flags,root/'runtime/string.c','-o','host')
            compare(run(work/'host',output=True))
            run(*flags,'--linux-static','--ld='+str(build/'iron-ld'),build/'libiron.a','-o','linux')
            compare(run(*prefix,work/'linux',output=True))
            print(opt,name,len(expected),'bytes matched hosted and ELF with platform reference')
