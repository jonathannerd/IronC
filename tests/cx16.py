"""Test opt-in 16-byte atomic records on hosted x86-64."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

tests = Path(__file__).resolve().parent
cc = Path(sys.argv[1]).resolve()
darwin = sys.platform == 'darwin'
ref = tests.parent / 'scripts/clang-x86' if darwin else shutil.which('clang')
if not ref:
    sys.exit(77)
if sys.platform == 'linux' and 'cx16' not in Path('/proc/cpuinfo').read_text().split():
    sys.exit(77)

def run(*cmd, error=None):
    r = subprocess.run(cmd, cwd=work, capture_output=True, timeout=30)
    if error:
        assert r.returncode == 1 and not r.stdout and error in r.stderr, (cmd, r)
        assert (work / 'keep').read_bytes() == b'original' and not list(work.glob('keep.*'))
    else:
        assert (r.returncode, r.stdout, r.stderr) == (0, b'', b''), (cmd, r)

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    (work / 'keep').write_bytes(b'original')
    for options,source,error in [
        (['-mcx16','-mno-cx16'], 'struct P{long a,b;}; _Atomic(struct P) x;', b'require -mcx16'),
        (['-mcx16'], 'struct P{long a,b,c;}; _Atomic(struct P) x;', b'atomic type'),
        (['-mcx16'], 'struct P{long a,b;}; _Alignas(8) _Atomic(struct P) x;', b'alignment')]:
        (work / 'bad.c').write_text(source)
        run(cc, *options, '-c', 'bad.c', '-o', 'keep', error=error)

    # An external ABI partner keeps a live value in RBX across a call.
    prefix = '_' if darwin else ''
    guard = f""".text
.globl {prefix}main
{prefix}main:
    pushq %rbx
    movq $12345, %rbx
    leaq {prefix}global_pair(%rip), %rdi
    movq $1, %rsi
    movq $2, %rdx
    call {prefix}replace
    xorl %eax, %eax
    cmpq $12345, %rbx
    setne %al
    popq %rbx
    ret
"""
    if not darwin:
        guard += '.section .note.GNU-stack,"",@progbits\n'
    (work / 'guard.s').write_text(guard)
    run(ref, '-c', 'guard.s', '-o', 'guard.o')
    for level in ('-O0', '-O1'):
        ours = [cc, level, '-mcx16', '-fintegrated-as', '--verify-each']
        run(*ours, tests / 'atomic_pair.c', '-o', 'single')
        run(work / 'single')
        run(*ours, '-DTHREADED', '-c', tests / 'atomic_pair.c', '-o', 'thread.o')
        run(ref, '-pthread', tests / 'threads.c', 'thread.o', '-o', 'stress')
        run(work / 'stress')
        for a,b in (('caller','callee'), ('callee','caller')):
            run(*ours, '-c', tests / f'pair_{a}.c', '-o', 'ours.o')
            run(ref, level, '-mcx16', '-std=c17', '-c', tests / f'pair_{b}.c', '-o', 'other.o')
            run(cc, 'ours.o', 'other.o', '-o', 'mixed')
            run(work / 'mixed')
        run(cc, 'ours.o', 'guard.o', '-o', 'register')
        run(work / 'register')
    print('CX16 passed 10 executions at -O0 and -O1 including two-way Clang ABI, RBX and four threads, plus 3 rejections')
