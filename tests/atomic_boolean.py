"""Check normalized atomic boolean writes against an independent conversion model."""
from pathlib import Path
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = Path(sys.argv[2]).resolve() if '/' in sys.argv[2] else sys.argv[2]
unit = Path(__file__).resolve().with_suffix('.c')
expected = bytearray()
for a in (0, 1):
    for b in range(-128, 128):
        divisor = b or 1
        # Only zero/nonzero survives. Integer division truncates toward zero.
        values = (a+b, a-b, a*b, a//abs(divisor), a%abs(divisor), a&b, a|b, a^b,
                  a << (b%8), a >> (b%8), a+b/2, a-b/2)
        expected.extend(x != 0 for x in values)


def run(*cmd, want=b''):
    p = subprocess.run(cmd, capture_output=True, cwd=work, timeout=40)
    if p.returncode or p.stdout != want or p.stderr:
        offset = next((i for i, (x, y) in enumerate(zip(p.stdout, want)) if x != y), None)
        raise RuntimeError((cmd, p.returncode, p.stderr[:500], len(p.stdout), offset))


with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    # The single-thread reference uses ordinary _Bool. Apple Clang 21
    # truncates a true atomic value plus one to its low bit instead.
    run(ref, '-std=c17', '-DPLAIN', '-DREPORT', unit, '-o', 'plain')
    run(work/'plain', want=expected)
    for level in ('-O0', '-O1'):
        flags = [cc, level, '--verify-each', '-fintegrated-as']
        run(*flags, '-DREPORT', unit, '-o', 'atomic')
        run(work/'atomic', want=expected)
        run(*flags, '-DTHREADED', '-c', unit, '-o', 'worker.o')
        run(ref, '-pthread', unit.with_name('threads.c'), 'worker.o', '-o', 'threads')
        run(work/'threads')
        run(*flags, '-S', unit, '-o', 'boolean.s')
        asm = (work/'boolean.s').read_text()
        assert asm.count('lock cmpxchgb') >= 12 and 'lock xaddb' not in asm
        print(level, len(expected), 'boolean updates, normalized storage and 24000 threaded toggles passed')
