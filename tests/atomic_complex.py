"""Atomic complex operands, representation comparisons, and contended pair updates."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from reference import is_gcc

cc = Path(sys.argv[1]).resolve()
ref = Path(sys.argv[2]).resolve() if '/' in sys.argv[2] else sys.argv[2]
tests = Path(__file__).resolve().parent
unit = tests/'atomic_complex.c'
cx16 = sys.platform != 'linux' or 'cx16' in Path('/proc/cpuinfo').read_text().split()


def run(*args):
    p = subprocess.run(args, cwd=work, capture_output=True, timeout=40)
    if p.returncode or p.stdout or p.stderr:
        raise RuntimeError((args, p.returncode, p.stdout[:200], p.stderr[:600]))


with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    gcc = is_gcc(ref)
    for level in ('-O0', '-O1'):
        flags = [cc, level, '--verify-each', '-fintegrated-as']
        # GCC uses libatomic's __atomic_feraiseexcept for these RMWs.
        for tool, libs in ((flags, []), ([ref, level, '-std=c17'], ['-latomic'] if gcc else [])):
            run(*tool, tests/'atomic_operand.c', *libs, '-lm', '-o', 'scalar')
            run(work/'scalar')
        for wide in (False, True):
            if wide and not cx16:
                print('16-byte hosted execution skipped, CPU lacks CX16')
                continue
            options = ['-mcx16', '-DWIDE'] if wide else []
            iron = flags + options
            partner = [ref, level, '-std=c17', *options]
            run(*iron, unit, '-o', 'single')
            run(work/'single')
            for caller, callee in ((iron, partner), (partner, iron)):
                run(*caller, '-DCALLER_ONLY', '-c', unit, '-o', 'caller.o')
                run(*callee, '-DCALLEE_ONLY', '-c', unit, '-o', 'callee.o')
                # GNU atomic operations may call libatomic for 16-byte
                # transfers and libm for floating environment helpers.
                if gcc:
                    run(ref, 'caller.o', 'callee.o', '-latomic', '-lm', '-o', 'mixed')
                else:
                    run(cc, 'caller.o', 'callee.o', '-o', 'mixed')
                run(work/'mixed')
            run(*iron, '-DTHREADED', '-c', unit, '-o', 'worker.o')
            run(ref, '-pthread', tests/'threads.c', 'worker.o', '-o', 'threads')
            run(work/'threads')
            run(*iron, '-DTHREADED', '-S', unit, '-o', 'pair.s')
            op = 'lock cmpxchg16b' if wide else 'lock cmpxchgq'
            assert op in (work/'pair.s').read_text()
            print(level, 16 if wide else 8, 'bytes, arithmetic, both ABI directions and 24000 updates passed')
    for options, text in [([], '_Atomic(double _Complex) x;'),
                          (['-mcx16'], '_Atomic(long double _Complex) x;'),
                          ([], '_Atomic(float _Complex) x; int f(void){return x & 3;}'),
                          ([], '#include <stdatomic.h>\n_Atomic(float _Complex) x; void f(void){atomic_fetch_add(&x,1);}')]:
        (work/'bad.c').write_text(text+'\n')
        (work/'old.o').write_bytes(b'previous')
        p = subprocess.run([*flags,*options,'-c','bad.c','-o','old.o'], cwd=work, timeout=20, capture_output=True)
        assert p.returncode == 1 and not p.stdout and re.search(rb'bad.c:\d+:\d+: error:',p.stderr),(text,p)
        assert (work/'old.o').read_bytes()==b'previous'
    print('Atomic complex operands passed at both levels with four preserved-output rejections')
