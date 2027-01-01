"""Build an offline, read-only snapshot. Run only the repository examples."""
import argparse
import json
from pathlib import Path
import platform
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
assets = root/'explorer'
# file stem, display title, expected stdout, reading tip
examples = [
    ('mix', 'Integer optimization', '187\n',
     'Follow the constant branch into the CFG. In assembly, find the multiply by 33 and the immediate XOR.'),
    ('factorial', 'Recursion', '7! = 5040\n',
     'Find the recursive call and the branch that reaches the base case.'),
    ('pointers', 'Pointer traversal', 'sum = 42\n',
     'Trace the load through p and the four-byte step to the next int.'),
    ('points', 'Structure returns', '(3.75, 4.00)\n',
     'Look for the two SSE registers carrying the Point across the call.'),
    ('dispatch', 'Function pointers', '13\n42\n',
     'Trace the table lookup and the indirect call through fn.'),
    ('sort', 'Insertion sort', '1 2 3 7 9\n',
     'In the CFG, follow the short-circuit test that guards a[j - 1].'),
    ('matrix', 'Matrix product', '2 5\n6 11\n',
     'Check how the macro N expands in the tokens and find the three loop back edges.'),
    ('diagnostic', 'Rejected assignment', None,
     'The assignment tries to modify a const object. Look at the original diagnostic and its position.'),
]


def capture(compiler, source, title, tip, expected, curated):
    item = dict(name=source.name, title=title, tip=tip, source=source.read_text(), levels=[])
    for opt in ('-O0', '-O1'):
        view = dict(diagnostics='', output=None)
        item['levels'].append(view)
        flags = [compiler, opt, '--verify-each']
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp)/'result'
            modes = ['tokens', 'ast', 'ir', 'cfg', 'asm']
            if opt == '-O1':
                modes.append('ssa')
            for key in modes:
                mode = '--emit-ssa' if key == 'ssa' else '--dump-'+key
                cmd = [*flags, mode, source.name, '-o', dest]
                if key == 'ir':
                    cmd.append('--optimization-report')
                run = subprocess.run(cmd, cwd=source.parent, capture_output=True, timeout=20)
                error = run.stderr.decode(errors='replace')
                view['diagnostics'] += error
                if run.returncode:
                    if run.returncode < 0 or (curated and (expected is not None or
                            key != 'ast' or 'expected modifiable lvalue' not in error)):
                        raise RuntimeError((cmd, error, run.returncode))
                    view['rejected'] = True
                    break
                view[key] = dest.read_text(errors='replace')
                dest.unlink()
            else:
                if curated:
                    if expected is None:
                        raise RuntimeError('diagnostic fixture compiled successfully')
                    subprocess.run([*flags, '-fintegrated-as', source.name, '-o', dest],
                                   cwd=source.parent, check=True, timeout=20)
                    run = subprocess.run([dest], cwd=tmp, capture_output=True, timeout=5)
                    if (run.returncode, run.stdout, run.stderr) != (0, expected.encode(), b''):
                        raise RuntimeError((source, opt, run))
                    view['output'] = run.stdout.decode()
    return item


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, nargs='?', help='inspect a custom file without running it')
    parser.add_argument('--compiler', type=Path, default=root/'build/ironc')
    parser.add_argument('-o', type=Path, default=root/'build/explorer.html')
    args = parser.parse_args()
    cc = args.compiler.resolve()
    if args.source:
        items = [capture(cc, args.source.resolve(), args.source.name,
                         'Custom snapshot. Source was compiled for inspection only.', None, False)]
    else:
        items = [capture(cc, assets/'examples'/(stem+'.c'), title, tip, output, True)
                 for stem, title, output, tip in examples]
    version = subprocess.check_output([cc, '--version'], text=True, timeout=10).strip()
    data = json.dumps(dict(version=version, host=platform.system(), items=items), ensure_ascii=True)
    page = (assets/'index.html').read_text().replace('/*STYLE*/', (assets/'style.css').read_text())
    page = page.replace('/*APP*/', (assets/'app.js').read_text())
    page = page.replace('/*DATA*/', data.replace('<', r'\u003c'))
    args.o.parent.mkdir(parents=True, exist_ok=True)
    args.o.write_text(page)
    print(f'{args.o} · {version} · {len(items)} examples')


if __name__ == '__main__':
    main()
