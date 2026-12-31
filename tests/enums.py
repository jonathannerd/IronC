"""Check enum identity, arithmetic conversions, diagnostics and ABI interoperability."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = Path(sys.argv[2]).resolve() if '/' in sys.argv[2] else sys.argv[2]
unit = Path(__file__).resolve().with_suffix('.c')


def run(*args):
    p = subprocess.run(args, capture_output=True, cwd=work, timeout=30)
    if (p.returncode, p.stdout, p.stderr) != (0, b'', b''):
        raise RuntimeError((args, p.returncode, p.stdout[:200], p.stderr[:600]))


bad = [
    'enum A { a }; enum B { b }; enum A *p; enum B *p;',
    'enum A { a }; enum B { b }; int f(enum A); int f(enum B);',
    'enum A { a }; enum B { b }; enum A *f(enum B *x){ return x; }',
    'enum A { a }; enum B { b }; enum A x; enum B x;',
    'enum A { a }; int f(enum A); int f(int);',
    'enum A { a=-1 }; int f(enum A); int f(unsigned);',
    'enum A { a }; int x = _Generic(0U, enum A: 0, unsigned: 1);',
    'enum A { a }; enum B { b }; int x = _Generic(0U, enum A: 0, enum B: 1);',
    'enum A { a = sizeof(enum A) };',
    'enum A { a }; enum A { b };',
]

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    run(ref, '-std=c17', '-pedantic-errors', unit, '-o', 'reference')
    run(work/'reference')
    for level in ('-O0', '-O1'):
        iron = [cc, level, '--verify-each', '-fintegrated-as']
        partner = [ref, '-std=c17', level]
        run(*iron, unit, '-o', 'program')
        run(work/'program')
        for caller, callee in ((iron, partner), (partner, iron)):
            run(*caller, '-DCALLER_ONLY', '-c', unit, '-o', 'caller.o')
            run(*callee, '-DCALLEE_ONLY', '-c', unit, '-o', 'callee.o')
            run(cc, 'caller.o', 'callee.o', '-o', 'pair')
            run(work/'pair')
    for case in bad:
        (work/'bad.c').write_text(case+'\n')
        (work/'previous.o').write_bytes(b'old')
        p = subprocess.run([*iron, '-c', 'bad.c', '-o', 'previous.o'], capture_output=True,
                           cwd=work, timeout=15)
        assert p.returncode == 1 and not p.stdout and re.search(rb'bad.c:1:\d+: error:', p.stderr), (case, p)
        assert (work/'previous.o').read_bytes() == b'old'
    print('Enum layout, promotions, six runs with both ABI directions and', len(bad), 'diagnostics passed')
