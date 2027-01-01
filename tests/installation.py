"""Smoke test the installed tools from outside the checkout, after a move."""
from pathlib import Path
import subprocess
import sys
import tempfile

build = Path(sys.argv[1]).resolve()


def run(*cmd):
    return subprocess.run(cmd, cwd=work, text=True, capture_output=True, check=True, timeout=30)


with tempfile.TemporaryDirectory() as d:
    work = Path(d)
    run(sys.argv[2], '--install', build, '--prefix', work/'install')
    dest = work/'moved tools'
    (work/'install').rename(dest)
    cc = dest/'bin/ironc'
    assert run(cc, '--version').stdout.strip() == 'IronC 0.1.0 (x86-64)'
    assert '--dump-tokens' in run(cc, '--help').stdout
    (work/'demo.c').write_text('#define N 42\nint main(void){return N-42;}\n')
    tokens = run(cc, '--dump-tokens', 'demo.c').stdout
    assert '\tnumber\t42\n' in tokens and '\tidentifier\tN\n' not in tokens
    for kind, old in [('ast','--emit-ast'), ('ir','--emit-ir'), ('cfg','--emit-cfg'), ('asm','-S')]:
        results = []
        for mode, report in [(old, '--opt-report'), ('--dump-'+kind, '--optimization-report')]:
            result = run(cc, '-O1', mode, report, 'demo.c', '-o', 'dump')
            results.append(((work/'dump').read_text(), result.stderr))
        assert results[0] == results[1] and results[0][0], kind
    (work/'demo.c').write_text('#include <stddef.h>\nint main(void){return sizeof(size_t)!=8;}\n')
    assert 'share/ironc/include/stddef.h' in run(cc, '-M', 'demo.c').stdout
    run(cc, '-fintegrated-as', '-O1', 'demo.c', '-o', 'host')
    run('./host')
    run(dest/'bin/iron-as', dest/'share/ironc/runtime/start.s', '-o', 'start.o')
    run(cc, '-fintegrated-as', '--linux-static', '--ld='+str(dest/'bin/iron-ld'), 'demo.c', '-o', 'linux')
    assert (work/'linux').read_bytes()[:4] == b'\x7fELF'
    if (build/'libiron.a').exists():
        assert (dest/'lib/libiron.a').read_bytes() == (build/'libiron.a').read_bytes()
