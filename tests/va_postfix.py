"""Variadic pointer, callback and aggregate expressions across the SysV ABI."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
src = Path(__file__).resolve().with_suffix('.c')


def run(*cmd):
    p = subprocess.run(cmd,cwd=work,capture_output=True,timeout=25)
    assert p.returncode==0 and not p.stdout and not p.stderr,(cmd,p.returncode,p.stdout[:100],p.stderr[:700])


with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    for level in ('-O0','-O1'):
        flags = [cc,level,'-fintegrated-as','--verify-each']
        reference = [ref,level,'-std=c17','-pedantic-errors']
        for tool,args in [('ref',reference),('iron',flags)]:
            for part in ('caller','callee'):
                run(*args,'-D'+part.upper()+'_ONLY','-c',src,'-o',tool+part+level+'.o')
        for left,right in [('ref','ref'),('ref','iron'),('iron','ref'),('iron','iron')]:
            exe = work/(left+right+level)
            run(*(reference if left==right=='ref' else flags),left+'caller'+level+'.o',
                right+'callee'+level+'.o','-o',exe)
            run(exe)
        print(level,'24 calls each in the reference, IronC and both mixed directions')

    invalid=['va_arg(ap, Item).key=3','&va_arg(ap, Item).key','va_arg(ap, Item).key++',
             'va_arg(ap, Item)->key','va_arg(ap, int)(1)','va_arg(ap, double)[1]']
    bad=work/'bad.c'
    out=work/'kept.o'
    for expr in invalid:
        bad.write_text('#include <stdarg.h>\ntypedef struct { int key; } Item;\n'
                       'void f(va_list ap){'+expr+';}\n')
        out.write_bytes(b'untouched')
        p=subprocess.run([*flags,'-c',bad,'-o',out],cwd=work,capture_output=True,timeout=15)
        assert p.returncode==1 and not p.stdout and re.search(rb'bad.c:3:\d+: error:',p.stderr),(expr,p)
        assert out.read_bytes()==b'untouched'
    print('Six candidate runs including both mixed directions and six output-preserving diagnostics passed')
