"""Use the hosted compiler for real CMake probes, builds and incremental updates."""
from pathlib import Path
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
cc = Path(sys.argv[1]).resolve()
cmake = sys.argv[2]
if not shutil.which('make'):
    sys.exit(77)

def run(*cmd, status=0):
    result = subprocess.run(cmd, cwd=work, env=env, capture_output=True, timeout=60)
    assert result.returncode == status, (cmd, result)
    return result

def build():
    run(cmake, '--build', 'out', '--parallel', '2', '--verbose')
    return {p.name: p.stat().st_mtime_ns for p in out.rglob('*.c.o')}

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    out = work/'out'
    env = {k:v for k,v in os.environ.items() if k not in
           ('CC','CFLAGS','LDFLAGS','MAKEFLAGS','MAKEFILES','MFLAGS','CMAKE_GENERATOR')}
    (work/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.20)
project(example C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Expected an LP64 target")
endif()
add_executable(example main.c library.c)
target_compile_definitions(example PRIVATE BASE=12)
target_include_directories(example PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/headers")
''')
    (work/'headers').mkdir()
    (work/'main.c').write_text('''#ifndef __IRONC__
#error expected_IronC
#endif
int answer(void);
int main(void){return BASE+answer();}
''')
    (work/'library.c').write_text('''#define CONFIG <settings.h>
#include CONFIG
int answer(void){return EXTRA;}
''')
    header = work/'headers'/'settings.h'
    header.write_text('#define EXTRA 30\n')
    run(cmake, '-G', 'Unix Makefiles', '-S', '.', '-B', 'out',
        '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON', '-DCMAKE_C_COMPILER='+str(cc),
        '-DCMAKE_TOOLCHAIN_FILE='+str(root/'cmake/IronC.cmake'))
    manifest = json.loads((out/'compile_commands.json').read_text())
    assert len(manifest)==2
    for unit in manifest:
        argv = shlex.split(unit['command'])
        assert Path(argv[0]).resolve()==cc and '-fintegrated-as' in argv, argv
    first = build()
    assert set(first)=={'main.c.o','library.c.o'}, first
    dep = next(out.rglob('library.c.o.d'))
    assert str(header) in dep.read_text(), dep.read_text()
    run(out/'example', status=42)
    assert build()==first
    # Some Make versions compare timestamps using whole seconds.
    # Place the edit after the newest initial build product.
    # The initial link may itself have crossed a second boundary.
    latest = max((out/'example').stat().st_mtime_ns, *first.values())
    after = latest // 1_000_000_000 + 1
    time.sleep(max(0, after - time.time() + 0.02))
    header.write_text('#define EXTRA 105\n')
    changed = build()
    assert changed['main.c.o']==first['main.c.o'] and changed['library.c.o']>first['library.c.o'], (first,changed)
    run(out/'example', status=117)
    assert build()==changed
    for flags in [['-arch','arm64'],['-arch','x86_64','--target=x86_64-linux-gnu'],
                  ['-Wl,-search_paths_first'], ['-Wl,-headerpad_max_install_names'],
                  ['-Wl,-unsupported']]:
        p = run(cc, *flags, '-c', 'main.c', '-DBASE=12', '-o', 'invalid.o', status=1)
        assert p.stderr and not p.stdout and not (work/'invalid.o').exists()
    print('CMake LP64 probe, two-unit builds returning 42 and 117, clean rebuilds, five diagnostics passed')
