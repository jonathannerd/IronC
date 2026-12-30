"""Exercise ordered command-line macros and header lookup at both optimization levels."""
from pathlib import Path
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]

def run(*cmd, status=0):
    p = subprocess.run(cmd, cwd=work, timeout=30, capture_output=True)
    assert p.returncode==status and not p.stdout and not p.stderr, (cmd,p)

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    for directory in ('src','quotes','ordinary','system','empty'):
        (work/directory).mkdir()
    (work/'defs.h').write_text('''#if SEED != 7 || defined(GONE)
#error wrong_option_order
#endif
#include "more.h"
#define SCALE(x) DOUBLE(x)
this text must not reach the C parser
''')
    (work/'more.h').write_text('#define OFFSET 1\n')
    (work/'config.h').write_text('''#pragma once
#ifndef SCALE
#error macro_file_must_be_first
#endif
typedef int number;
enum { initial = SCALE(SEED) + OFFSET };
''')
    (work/'quotes'/'later.h').write_text('static number carry(void) { return initial; }\n')
    wrong = '#error incorrect_header_selected\n'
    (work/'src'/'config.h').write_text(wrong)
    (work/'src'/'local.h').write_text('#define LOCAL 2\n')
    (work/'quotes'/'local.h').write_text(wrong)
    (work/'ordinary'/'local.h').write_text(wrong)
    (work/'quotes'/'chosen.h').write_text('#define CHOSEN 3\n')
    (work/'ordinary'/'chosen.h').write_text(wrong)
    (work/'quotes'/'public.h').write_text(wrong)
    (work/'ordinary'/'public.h').write_text('#define PUBLIC 5\n')
    (work/'system'/'public.h').write_text(wrong)
    (work/'system'/'vendor.h').write_text('#include "detail.h"\n')
    (work/'system'/'detail.h').write_text('#define VENDOR 6\n')
    (work/'src'/'main.c').write_text('''#include "local.h"
#include "chosen.h"
#include <public.h>
#include <vendor.h>
#include "../config.h"
#undef SEED
int peer(void);
int main(void){return LOCAL+CHOSEN+PUBLIC+VENDOR+carry()+peer();}
''')
    (work/'src'/'peer.c').write_text('''#if SEED != 7
#error macros_should_reset
#endif
int peer(void){return carry()-4;}
''')
    flags = ['-nostdinc','-include','config.h','-include','later.h',
             '-DSEED=1','-U','SEED','-DGONE','-UGONE','-D','SEED=7',
             '-DDOUBLE(x)=((x)*2)','-isystem','system','-Iempty','-I','ordinary',
             '-iquotequotes','-imacros','defs.h']
    for opt in ('-O0','-O1'):
        for compiler,options in ((ref,['-std=c17']), (cc,['--verify-each','-fintegrated-as'])):
            run(compiler,*options,opt,*flags,'src/main.c','src/peer.c','-o','test')
            run(work/'test',status=42)
    run(cc,'-MMD','-c','-fintegrated-as',*flags,'src/main.c','-o','main.o')
    deps = ('main.o: src/main.c defs.h more.h config.h quotes/later.h src/local.h '
            'quotes/chosen.h ordinary/public.h')
    assert (work/'main.d').read_text()==deps+' src/../config.h\n',(work/'main.d').read_text()
    run(cc,'-M',*flags,'src/main.c','-MF','full.d')
    assert (work/'full.d').read_text()==deps+' system/vendor.h system/detail.h src/../config.h\n'
    (work/'simple.c').write_text('int x;\n')
    (work/'standard.c').write_text('#include <stddef.h>\nsize_t count;\n')
    run(cc,'-isystemsystem','-iquote','quotes','-include','vendor.h','-E','simple.c','-o','simple.i')
    assert (work/'simple.i').read_text()=='int x ;\n'
    invalid = [['-nostdinc','standard.c'],['-include','missing.h','simple.c'],
               ['-imacros','missing.h','simple.c'],['-U0','simple.c'],
               ['-U__FILE__','simple.c'],['-D__TIME__=5','simple.c'],
               ['-UFOO=7','simple.c'],['-UFOO+BAR','simple.c'],
               ['-DNAME+X=1','simple.c'],['-DF(x)junk=1','simple.c'],['-include','','simple.c'],
               ['-iquote','', 'simple.c'],['simple.c','-U'],['simple.c','-isystem'],
               ['simple.c','-include'],['simple.c','-imacros'],['simple.c','-iquote']]
    saved = {p:p.read_bytes() for p in work.rglob('*') if p.is_file()}
    for args in invalid:
        p = subprocess.run([cc,'-c','-MMD','-o','main.o',*args], cwd=work, timeout=10,
                           capture_output=True)
        assert p.returncode==1 and p.stderr and not p.stdout,(args,p)
        assert saved=={p:p.read_bytes() for p in work.rglob('*') if p.is_file()}
        assert not list(work.glob('.ironc.*'))
    for path in ('config.h','src/../defs.h','more.h','quotes/later.h','system/detail.h'):
        p = subprocess.run([cc,'-E',*flags,'src/main.c','-o',path],cwd=work,timeout=10,
                           capture_output=True)
        assert p.returncode==1 and b'output matches input' in p.stderr and not p.stdout,(path,p)
        assert saved=={p:p.read_bytes() for p in work.rglob('*') if p.is_file()}
    print('Two-unit forced includes and macro ordering matched at both levels,',
          len(invalid)+5,'rejections and system dependency filtering passed')
