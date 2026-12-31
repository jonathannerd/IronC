"""C99 through C17 type-generic dispatch and real/complex square roots."""
from pathlib import Path
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
root = Path(__file__).resolve().parents[1]
src = root/'tests/generic_math.c'
runtime = root/'runtime/math.c'
modes = ['-std=c99','-std=c11','-std=c17']


def run(*args):
    p = subprocess.run(args, cwd=work, capture_output=True, timeout=45)
    assert not p.returncode and not p.stderr, (args,p.returncode,p.stderr[:700])
    return p.stdout


with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    for mode in modes:
        exe = work/('ref'+mode)
        assert not run(ref,mode,'-DREPORT_COMPONENT','-fno-builtin',src,'-lm','-o',exe)
        component = float.fromhex(run(exe).decode().strip())
        if component != 2.0**-801:
            print(mode,'system csqrt imaginary component',component.hex(),'expected 0x1p-801')
        # Keep the reference discrepancy visible. The candidate test always
        # checks the analytically derived result, including on Darwin.
    for level in ('-O0','-O1'):
        for extra in ([],['-mlong-double-64']):
            flags = [cc,level,*extra,'--verify-each','-fintegrated-as']
            lib = work/('math'+level+''.join(extra)+'.o')
            assert not run(*flags,'-c',runtime,'-o',lib)
            for mode in modes:
                exe = work/('test'+mode+lib.stem)
                assert not run(*flags,mode,src,lib,'-o',exe)
                assert not run(exe)
    bad = work/'bad.c'
    out = work/'kept.o'
    for name in ['hypot','fmin','fmax','fdim','copysign','nextafter','nexttoward']:
        bad.write_text(f'#include <tgmath.h>\ndouble f(void){{return {name}(I,1.0);}}\n')
        out.write_bytes(b'preserved')
        p = subprocess.run([cc,'-fintegrated-as','-c',bad,'-o',out],
                           capture_output=True,timeout=15)
        assert p.returncode==1 and not p.stdout and b'no matching generic association' in p.stderr,(name,p)
        assert out.read_bytes()==b'preserved'
    print('12 runs across three language modes, two optimization levels and two long double formats, seven rejections passed')
