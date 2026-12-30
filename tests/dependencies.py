"""Exercise the preprocessor's Make rules and a real incremental two-unit build."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
make = shutil.which("make")

def run(*args, status=0, quiet=True):
    result = subprocess.run(args, capture_output=True, cwd=work, timeout=30)
    assert result.returncode == status, (args,result)
    if status:
        assert result.stderr and not result.stdout, (args,result)
    else:
        assert not result.stderr, (args,result.stderr)
        assert not quiet or not result.stdout, (args,result.stdout)
    return result.stdout

def reject(*args):
    previous = {p:p.read_bytes() for p in work.rglob('*') if p.is_file()}
    run(cc,*args,status=1)
    assert previous == {p:p.read_bytes() for p in work.rglob('*') if p.is_file()}
    assert not list(work.rglob('.ironc.*'))

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    src = work/'src'
    inc = work/'header files'
    src.mkdir()
    inc.mkdir()
    (src/'unit.c').write_text('''#line 70 "invented.c"
#include "one.h"
#include "one.h"
#define SECOND <extra.h>
#include SECOND
#if ENABLED
#include "variant.h"
#else
#include "absent.h"
#endif
#include <stddef.h>
int partner(void);
int main(void) {return FIRST + SECOND_VALUE + EXTRA + partner();}
''')
    (src/'one.h').write_text('#pragma once\n#include "nested.h"\n#define FIRST 10\n')
    (src/'nested.h').write_text('#define SECOND_VALUE 15\n')
    (src/'variant.h').write_text('#define ACTIVE 1\n')
    (inc/'extra.h').write_text('#include "cost$#1.h"\n')
    special = inc/'cost$#1.h'
    special.write_text('#define EXTRA 5\n')
    (src/'peer.c').write_text('#include "peer.h"\nint partner(void){return VALUE;}\n')
    (src/'peer.h').write_text('#define VALUE 12\n')
    flags = ['-Iheader files','-DENABLED=1']
    prerequisites = (b'src/unit.c src/one.h src/nested.h header\\ files/extra.h '
                     b'header\\ files/cost$$\\#1.h src/variant.h')
    expected = b'unit.o: '+prerequisites+b'\n'
    assert run(cc,*flags,'-MM','src/unit.c',quiet=False) == expected
    assert run(cc,*flags,'-MM','-MF-','src/unit.c',quiet=False) == expected
    full = run(cc,*flags,'-M','src/unit.c',quiet=False)
    assert full.startswith(expected[:-1]+b' ') and full.endswith(b'/stddef.h\n'),full
    run(cc,*flags,'-MM','-MT','$(OBJDIR)/first.o','-MQsecond $#.o','src/unit.c','-o','target.d')
    assert (work/'target.d').read_bytes() == (b'$(OBJDIR)/first.o second\\ $$\\#.o: '+
                                               prerequisites+b'\n')
    (src/'alias.h').symlink_to('one.h')
    (src/'invalid.c').write_text('#include "one.h"\n#include "alias.h"\nnot C syntax!\n')
    assert run(cc,'-MM','src/invalid.c',quiet=False) == (
        b'invalid.o: src/invalid.c src/one.h src/nested.h src/alias.h\n')
    # Only active physical files are dependencies. #line names never enter the rule.
    run(cc,*flags,'-MM','-MP','-MF','unit.d','src/unit.c')
    assert (work/'unit.d').read_bytes()==expected+(
        b'src/one.h:\nsrc/nested.h:\nheader\\ files/extra.h:\n'
        b'header\\ files/cost$$\\#1.h:\nsrc/variant.h:\n')
    run(cc,'-MM','-MP','-MFpeer.d','src/peer.c')
    for dest in ['src/unit.c','src/nested.h','src/alias.h','src/../src/one.h']:
        reject(*flags,'-MM','src/unit.c','-MF',dest)
    reject('-MM','src/unit.c','-MF','unit.d')
    reject('-MM','src/unit.c','-MF')
    reject('-MT','bad','src/peer.c')
    reject('-MM','-c','src/peer.c')
    reject('-MM','-MFpeer.d','-o','out','src/peer.c')
    reject('-MM','src/unit.c','src/peer.c')
    print('Physical includes, aliases, quoted targets and ten preserved-output diagnostics passed')
    compile_flags=['-c','-O1','-fintegrated-as','--verify-each',*flags]
    run(cc,*compile_flags,'src/unit.c','-o','plain.o')
    run(cc,*compile_flags,'-MMD','src/unit.c','-o','copy one.o')
    assert (work/'copy one.o').read_bytes()==(work/'plain.o').read_bytes()
    assert (work/'copy one.d').read_bytes()==b'copy\\ one.o: '+prerequisites+b'\n'
    run(cc,*flags,'-S','-MD','-MFfull.d','-MT','asm','src/unit.c','-o','unit.s')
    assert (work/'full.d').read_bytes()==full.replace(b'unit.o:',b'asm:',1)
    run(cc,*compile_flags,'-MMD','-MF','full.d','-MQ','new target.o','src/unit.c','-o','plain.o')
    assert (work/'full.d').read_bytes()==b'new\\ target.o: '+prerequisites+b'\n'
    # Include a failure after committing the .d file. A directory cannot
    # be replaced by the object, and the first rename must be rolled back.
    (work/'blocked').mkdir()
    for obj,dep in [('blocked','full.d'),('blocked','new.d'),('plain.o','blocked'),
                    ('plain.o','src/nested.h'),('plain.o','src/unit.c'),
                    ('plain.o','src/../plain.o'),('fresh.o','src/../fresh.o'),
                    ('plain.o','absent/file.d')]:
        reject(*compile_flags,'-MMD','-MF',dep,'src/unit.c','-o',obj)
    reject(*compile_flags,'-MMD','-MFfull.d','src/invalid.c','-o','plain.o')
    reject(*compile_flags,'-MM','-MD','src/unit.c')
    reject('-MMD','src/peer.c')
    print('Dependency side outputs matched standalone compilation, 11 pair failures preserved files')
    if make:
        (work/'Makefile').write_text('''all: program
include unit.d peer.d
program: unit.o peer.o
\t@"$(CC)" unit.o peer.o -o program
unit.o peer.o:
\t@echo "$@"
\t@"$(CC)" -O1 --verify-each -fintegrated-as "-Iheader files" -DENABLED=1 -MMD -MP -c src/$*.c -o "$@"
''')
        def build(*args):
            return run(make,'-s','CC='+str(cc),*args,quiet=False).splitlines()
        assert build()==[b'unit.o',b'peer.o']
        p=subprocess.run([work/'program'],cwd=work,capture_output=True,timeout=10)
        assert (p.returncode,p.stdout,p.stderr)==(42,b'',b''),p
        assert build()==[]
        assert build('-W','src/nested.h')==[b'unit.o']
        assert build('-W','header files/cost$#1.h')==[b'unit.o']
        assert build('-W','src/peer.h')==[b'peer.o']
        (src/'peer.h').write_text('#include "later.h"\n')
        (src/'later.h').write_text('#define VALUE 12\n')
        assert build('-W','src/peer.h')==[b'peer.o']
        assert b'src/later.h' in (work/'peer.d').read_bytes()
        assert build('-W','src/later.h')==[b'peer.o']
        assert build()==[]
        print('Make linked status 42, skipped a clean rebuild and rebuilt just the affected objects')
    else:
        print('Make execution unavailable')
