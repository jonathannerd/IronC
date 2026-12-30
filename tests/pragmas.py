"""Check file identity, pragma expansion and translation-unit isolation."""
from pathlib import Path
import subprocess
import sys
import tempfile

compiler = Path(sys.argv[1]).resolve()
def run(*cmd, status=0, error=None):
    p = subprocess.run(cmd,cwd=work,capture_output=True,timeout=30)
    assert p.returncode==status and not p.stdout,(cmd,p)
    if error:
        assert error in p.stderr and b'broken.c:' in p.stderr,(cmd,p)
        assert (work/'keep').read_bytes()==b'old' and not list(work.glob('keep.*'))
    else:
        assert not p.stderr,(cmd,p)

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    (work/'include').mkdir()
    (work/'include/value.h').write_text('''#line 200 "generated/schema.h"
#pragma once
#include "value.h"
struct Value { int payload; };
''')
    (work/'alias.h').symlink_to('include/value.h')
    (work/'include/macro.h').write_text('''#define DO_PRAGMA(x) _Pragma(#x)
DO_PRAGMA(once)
struct Pair { int first, second; };
''')
    (work/'first.c').write_text('''#include "include/value.h"
#include "include/../alias.h"
#include "value.h"
#include "macro.h"
#include "./include/macro.h"
int read_value(struct Value *);
int main(void){
    struct Pair p={19,23};
    struct Value v={p.first+p.second};
    return read_value(&v);
}
''')
    (work/'second.c').write_text('''#include "alias.h"
#include "include/./value.h"
int read_value(struct Value *v) { return v->payload; }
''')
    (work/'plain.h').write_text('''#if 0
#pragma once
#endif
#ifdef FIRST
#define SECOND 1
#else
#define FIRST 1
#endif
''')
    (work/'plain.c').write_text('''#include "plain.h"
#include "plain.h"
#ifndef SECOND
#error unintended header suppression
#endif
#define DISABLE "STDC FP_CONTRACT OFF"
_Pragma(DISABLE)
#pragma STDC FP_CONTRACT DEFAULT
_Pragma(L"STDC FENV_ACCESS OFF")
#pragma STDC CX_LIMITED_RANGE OFF
int main(void){return 42;}
''')
    for level in ('-O0','-O1'):
        flags=[compiler,'-Iinclude',level,'-fintegrated-as','--verify-each']
        run(*flags,'first.c','second.c','-o','main')
        run(work/'main',status=42)
        run(*flags,'plain.c','-o','plain')
        run(work/'plain',status=42)
    (work/'keep').write_bytes(b'old')
    for text,error in [('_Pragma(42)',b'string'),('_Pragma("once"',b'unterminated'),
                       ('_Pragma "x"',b'expected'),('_Pragma("pack(1)")',b'unsupported pragma'),
                       ('#pragma once extra',b'unsupported pragma'),
                       ('#pragma STDC FENV_ACCESS ON',b'floating environment')]:
        (work/'broken.c').write_text(text+'\nint value;\n')
        run(compiler,'-c','broken.c','-o','keep',status=1,error=error)
    print('4 pragma executions and 6 output-preserving diagnostics passed')
