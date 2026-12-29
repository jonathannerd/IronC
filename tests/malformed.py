"""Detect internal failures on damaged inputs. A mutation may still be valid C."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import random
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("compiler", type=Path)
parser.add_argument("count", type=int, nargs="?", default=256)
parser.add_argument("--advanced", action="store_true",
                    help="mutate independently written programs and validate ELF output")
parser.add_argument("--seed", type=int, default=0)
parser.add_argument("--jobs", type=int, default=4)
args = parser.parse_args()
compiler = args.compiler.resolve()
edits = ['', '(', ')', '[', '}', '=', '*', ';', ',', '"', "'", '...', 'sizeof ', 'int ',
         '&', '0', '/*', '#', '\n', '++']
flags = ['--verify-each', '-O1']
if args.advanced:
    fixtures = ['atomic_records', 'atomic_real', 'atomic_widths', 'characters', 'complex',
                'conversion', 'extended', 'identifiers', 'noreturn', 'spelling', 'tls_local', 'vla']
    sources = [(root/'tests'/f'{name}.c').read_text() for name in fixtures]
    edits += ['_Complex ', '_Atomic ', '_Noreturn ', '_Thread_local ', 'inline ', 'volatile ',
              '[:', '##', '%:', '??/', r'\u', 'λ', '0x1p-16445L', 'long double ', 'const ']
    flags += ['--target=x86_64-linux-gnu', '-fintegrated-as', '-c']
else:
    sources = [p.read_text() for p in sorted((root/'acceptance').glob('*/*.c'))
               if '#include "' not in p.read_text()]
    flags.append('-S')


def exercise(seed):
    rng = random.Random(seed)
    data = rng.choice(sources)
    index = rng.randrange(len(data))
    change = rng.choice(edits)
    text = data[:index] + change + data[index+rng.randint(0,9):]
    with tempfile.TemporaryDirectory() as td:
        path = Path(td)/'mutation.c'
        path.write_text(text)
        output = Path(td)/('out.o' if args.advanced else 'out.s')
        prior = b'previous contents'
        output.write_bytes(prior)
        try:
            r = subprocess.run([compiler, *flags, path, '-o', output], capture_output=True, timeout=8)
            data = output.read_bytes() if output.exists() else b''
            clean = not r.stdout and set(Path(td).iterdir()) == {path,output}
            valid = data.startswith(b'\x7fELF\x02\x01') if args.advanced else bool(data and data!=prior)
            if clean and valid and not r.returncode and not r.stderr:
                return 'accepted'
            if (clean and data == prior and r.returncode == 1 and
                    re.search(rb':\d+:\d+: error:', r.stderr) and b'Sanitizer' not in r.stderr):
                return 'diagnosed'
            msg = (f'status {r.returncode}, clean={clean}, preserved={data == prior}\n'
                   + r.stderr.decode(errors='replace'))
        except subprocess.TimeoutExpired:
            msg = 'timeout'
        dest = compiler.parent/('malformed-advanced' if args.advanced else 'malformed')
        dest.mkdir(exist_ok=True)
        (dest/f'{seed}.c').write_text(text)
        (dest/f'{seed}.txt').write_text(f'{compiler} {" ".join(flags)}\n{msg}')
        print(seed,msg[:150],flush=True)
        return 'unexpected'


with ThreadPoolExecutor(max_workers=args.jobs) as pool:
    results = Counter(pool.map(exercise, range(args.seed, args.seed+args.count)))
print(results)
sys.exit(bool(results['unexpected']))
