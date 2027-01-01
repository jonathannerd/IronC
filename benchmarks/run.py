"""Measure hosted x86-64 builds and executions. Run from any directory."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
DARWIN = sys.platform == 'darwin'
# Clang -O0, seed 47691. Check the entire vector for every compiler and sample.
EXPECTED = {
    1: [1662038424, 3823388248, 46368, 966079542, 3142315268, 1296020592, 357857144, 881304207],
    128: [3893571200, 2874716768, 3320408, 397938650, 834240840, 2048436224, 2797523464, 3581711276],
}


def text(*command):
    return subprocess.check_output(command, text=True, timeout=15).strip()


def timeout(signum, frame):
    raise TimeoutError('benchmark exceeded 120 seconds')


def measure(command, cwd, expected=b''):
    # Files avoid pipe backpressure while wait4 supplies per-job RSS.
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        start = time.perf_counter_ns()
        with subprocess.Popen(command, cwd=cwd, stdout=out, stderr=err, start_new_session=True) as p:
            signal.alarm(120)
            try:
                _, status, usage = os.wait4(p.pid, 0)
                p.returncode = os.waitstatus_to_exitcode(status)
            except TimeoutError:
                os.killpg(p.pid, signal.SIGKILL)
                raise
            finally:
                signal.alarm(0)
            elapsed = time.perf_counter_ns() - start
        out.seek(0)
        err.seek(0)
        output, errors = out.read(), err.read()
        if p.returncode or output != expected or errors:
            raise RuntimeError((command, p.returncode, output[:500], errors[:2000]))
    return elapsed / 1e6, round(usage.ru_maxrss / 1024 if DARWIN else usage.ru_maxrss)


def code_size(path):
    if DARWIN:
        return int(re.search(r'Section __text: (\d+)', text('size', '-m', path))[1])
    return int(re.search(r'(?m)^\.text\s+(\d+)', text('size', '-A', path))[1])


def sample(compiler, flags, work, sources, count):
    exe = work/'out'
    build_ms, build_kib = measure([compiler, *flags, *sources, '-o', exe], work)
    if count:
        expected = ''.join(f'{n}\n' for n in EXPECTED[count]).encode()
        # Warm this particular binary too, including Rosetta translation.
        command = [exe, '47691', str(count)]
        measure(command, work, expected)
        run_ms, run_kib = measure(command, work, expected)
    else:
        # Time a newly built compiler compiling a second, fixed C program.
        command = [exe, '-O1', '-fintegrated-as', '--verify-each',
                   ROOT/'examples/queens.c', '-o', 'queens']
        for _ in range(2):
            run_ms, run_kib = measure(command, work)
            measure(['./queens'], work, b'1 0 0 2 10 4 40 92\n')
            (work/'queens').unlink()
    return dict(build_ms=round(build_ms, 3), run_ms=round(run_ms, 3),
                build_kib=build_kib, run_kib=run_kib, file_bytes=exe.stat().st_size,
                text_bytes=code_size(exe))


def summarize(rows):
    result = {}
    for key in rows[0]:
        values = [row[key] for row in rows]
        median = statistics.median(values)
        mad = statistics.median(abs(v - median) for v in values)
        result[key] = [round(median, 3), round(mad, 3)]
    return result


def tools(args):
    yield 'IronC', args.compiler.resolve(), ['--verify-each', '-fintegrated-as']
    if args.baseline:
        yield 'Baseline', args.baseline.resolve(), ['--verify-each', '-fintegrated-as']
    if shutil.which('clang'):
        yield 'Clang', 'clang', ['-arch', 'x86_64'] if DARWIN else []
    if shutil.which('gcc') and 'clang' not in text('gcc', '--version').lower():
        if text('gcc', '-dumpmachine').startswith('x86_64'):
            yield 'GCC', 'gcc', []


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, default=ROOT/'build/ironc')
    parser.add_argument('--baseline', type=Path, help='older IronC executable')
    parser.add_argument('--baseline-id', help='revision of the older executable')
    parser.add_argument('--repeats', type=int, default=5)
    parser.add_argument('--quick', action='store_true', help='one kernel iteration for CI')
    parser.add_argument('--self-build', action='store_true', help='also build the 16-unit compiler')
    parser.add_argument('--out', type=Path, default=ROOT/'build/benchmarks.json')
    args = parser.parse_args()
    if args.repeats < 2 or bool(args.baseline) != bool(args.baseline_id):
        parser.error('use at least two repeats and supply both baseline arguments together')
    if not DARWIN and (sys.platform != 'linux' or platform.machine() != 'x86_64'):
        parser.error('requires Darwin or Linux x86-64')
    signal.signal(signal.SIGALRM, timeout)
    chip = (text('sysctl', '-n', 'machdep.cpu.brand_string') if DARWIN else
            re.search(r'(?m)^model name\s*:\s*(.+)', Path('/proc/cpuinfo').read_text())[1])
    translated = DARWIN and (platform.machine() == 'arm64' or chip.startswith('Apple'))
    execution = 'x86-64 via Rosetta' if translated else 'x86-64 host execution'
    info = dict(cpu=chip, os=platform.system()+' '+platform.release(), execution=execution,
                warmups=1, repeats=args.repeats, seed=47691, iterations=1 if args.quick else 128,
                versions={}, results=[])
    jobs = []
    for name, compiler, extra in tools(args):
        version = args.baseline_id if name == 'Baseline' else text(compiler, '--version').splitlines()[0]
        info['versions'][name] = version
        for opt in ('-O0', '-O1'):
            jobs.append((name, compiler, ['-std=c17', opt, *extra]))
    if len(jobs) < 4 or not set(info['versions']).intersection({'Clang', 'GCC'}):
        parser.error('requires a compatible Clang or GCC reference')
    cases = [('kernels', [ROOT/'benchmarks/kernels.c'], [], info['iterations'])]
    if args.self_build:
        units = re.search(r'add_executable\(ironc ([^)]+)\)', (ROOT/'CMakeLists.txt').read_text())[1]
        cases.append(('self', [ROOT/p for p in units.split()],
                      [f'-DIRON_HEADERS="{ROOT}/include"', '-DNDEBUG'], 0))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    print(chip, execution, info['versions'], flush=True)
    for case, sources, defines, count in cases:
        rows = []
        for name, _, flags in jobs:
            options = [flag.replace(str(ROOT), '$ROOT') for flag in flags + defines]
            rows.append(dict(case=case, tool=name, flags=options, samples=[]))
        for i in range(args.repeats + 1):
            for j in range(len(jobs)):
                index = (i + j) % len(jobs)
                name, compiler, flags = jobs[index]
                with tempfile.TemporaryDirectory(dir=args.out.parent.resolve()) as tmp:
                    result = sample(compiler, flags + defines, Path(tmp), sources, count)
                if i:
                    rows[index]['samples'].append(result)
            print(case, 'warmup' if not i else f'{i}/{args.repeats}', flush=True)
        for row in rows:
            row['median_mad'] = summarize(row['samples'])
            print(row['tool'], row['flags'][1], row['median_mad'])
        info['results'].extend(rows)
    info['kernels_sha256'] = hashlib.sha256((ROOT/'benchmarks/kernels.c').read_bytes()).hexdigest()
    args.out.write_text(json.dumps(info, indent=2)+'\n')


if __name__ == '__main__':
    main()
